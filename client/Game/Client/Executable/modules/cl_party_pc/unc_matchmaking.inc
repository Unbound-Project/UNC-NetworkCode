static bool CL_Matchmaking_CanOpenZone(char *path)
{
    // Use the fastfile reader so platform mounts and stream overrides apply.
    const int handle = DB_Reliable_FsOpen_ReadOnly(path);
    if (handle == -1) return false;
    Stream_CloseFile(handle);
    return true;
}

extern "C" bool CL_Matchmaking_MapAvailable(const char *map)
{
    if (!map || !*map) return false;
    for (const char *p = map; *p; ++p) {
        if (!((*p >= 'a' && *p <= 'z') || (*p >= '0' && *p <= '9') || *p == '_')) return false;
    }

    char path[256];
    if (Content_FindZoneFile(map, path, sizeof(path)) && CL_Matchmaking_CanOpenZone(path)) return true;
    Com_sprintf(path, sizeof(path), "%s\\zone\\all\\%s.ff", Sys_DefaultInstallPath(), map);
    if (CL_Matchmaking_CanOpenZone(path)) return true;
    Com_sprintf(path, sizeof(path), "%s\\zone\\%s\\%s.ff", Sys_DefaultInstallPath(), localization.language, map);
    return CL_Matchmaking_CanOpenZone(path);
}

// Local fallback replaces only the missing Demonware rotation. A complete
// remote roster is copied once per lobby; network refreshes cannot change a
// vote in progress. System-link continues to carry the chosen map and mode.
static const char *s_uncFallbackMaps[] = {
    "mp_raid", "mp_slums", "mp_hijacked", "mp_express", "mp_carrier",
    "mp_drone", "mp_meltdown", "mp_overflow", "mp_nightclub", "mp_la",
    "mp_socotra", "mp_turbine", "mp_village", "mp_dockside"
};
static const char *s_uncFallbackObjectives[] = {"dom", "hq", "koth", "sd", "dem", "ctf", "conf"};
static const char *s_uncFallbackPartyModes[] = {"gun", "shrp", "oic", "sas"};

enum { UNC_MAX_MAPS = 64, UNC_MAX_MODES = 32, UNC_TOKEN_SIZE = 64 };
struct UncPlaylistSnapshot {
    bool valid;
    bool bound;
    bool hostSessionPending;
    uchar sessionId[8];
    char id[16];
    char name[64];
    char revision[17];
    int mapCount;
    int modeCount;
    char maps[UNC_MAX_MAPS][UNC_TOKEN_SIZE];
    char modes[UNC_MAX_MODES][UNC_TOKEN_SIZE];
};
static UncPlaylistSnapshot s_uncPlaylist;
// The globe may create its party before it enables the ZM matchmaking marker.
static bool s_uncNeedsHostSetup;
static int s_uncVoteState; // 0 legacy, 1 authoritative, -1 invalid
static int s_uncPrevious, s_uncNext;
static bool s_uncInstalled[UNC_MAX_MAPS];
static char s_uncMissingMap[UNC_TOKEN_SIZE];


static bool CL_Matchmaking_Equals(const char *a, const char *b)
{
    return I_strcmp((char *)a, (char *)b) == 0;
}

static void CL_Matchmaking_Copy(char *out, int size, const char *value)
{
    int i = 0;
    if (size < 1) return;
    while (i + 1 < size && value[i]) { out[i] = value[i]; ++i; }
    out[i] = 0;
}

static const char *CL_Matchmaking_Playlist(void)
{
    dvar_t *playlist = Dvar_FindVar((char *)"net_matchmaking_playlist");
    return playlist ? Dvar_GetString(playlist) : "";
}

extern "C" bool CL_Matchmaking_IsZombies(void)
{
    return (sSessionModeState & 0x10) != 0 && CL_Matchmaking_Equals(CL_Matchmaking_Playlist(), "zm");
}

static UncPlaylistSnapshot *CL_Matchmaking_Pools(void);

extern "C" bool CL_Matchmaking_IsActive(void)
{
    if (Com_IsDedicatedBuild_desc()) return CL_Dedicated_MatchmakingConfigured();
    if ((sSessionModeState & 0x10) != 0) return CL_Matchmaking_IsZombies();
    const char *playlist = CL_Matchmaking_Playlist();
    if (CL_Matchmaking_Equals(playlist, "tdm") || CL_Matchmaking_Equals(playlist, "ffa") ||
        CL_Matchmaking_Equals(playlist, "objective") || CL_Matchmaking_Equals(playlist, "party")) return true;
    if (!NetDirectIndex_ValidPlaylistId(playlist)) return false;
    // Custom IDs have no legacy fallback. Bind only a complete validated roster.
    UncPlaylistSnapshot *pool = CL_Matchmaking_Pools();
    return pool->valid && pool->mapCount > 0 && pool->modeCount > 0;
}

// Reject malformed/truncated rosters as a whole. Tokens become native config
// asset names, so accept only simple identifiers, with mp_ required for maps.
static int CL_Matchmaking_ParseRoster(const char *csv, int csvSize,
                                      char (*out)[UNC_TOKEN_SIZE], int capacity, bool maps)
{
    int count = 0, pos = 0;
    while (pos < csvSize && csv[pos]) {
        if (count == capacity) return 0;
        int length = 0;
        while (pos < csvSize && csv[pos] && csv[pos] != ',') {
            const char c = csv[pos++];
            if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_') ||
                length + 1 >= UNC_TOKEN_SIZE) return 0;
            out[count][length++] = c;
        }
        if (!length || pos == csvSize) return 0;
        out[count][length] = 0;
        if (maps && (length < 4 || out[count][0] != 'm' || out[count][1] != 'p' || out[count][2] != '_')) return 0;
        for (int i = 0; i < count; ++i) {
            if (CL_Matchmaking_Equals(out[count], out[i])) return 0;
        }
        ++count;
        if (csv[pos] == ',') {
            if (++pos == csvSize || !csv[pos]) return 0;
        }
    }
    return pos < csvSize ? count : 0;
}

extern "C" void CL_Matchmaking_ResetConfig(void)
{
    s_uncVoteState = 0;
    s_uncMissingMap[0] = 0;
    s_uncNeedsHostSetup = true;
    s_uncPlaylist.valid = false;
    s_uncPlaylist.bound = false;
}

static void CL_Matchmaking_SelectChoices(UncPlaylistSnapshot *pool);

static UncPlaylistSnapshot *CL_Matchmaking_PublishPool(const UncPlaylistSnapshot &fresh)
{
    s_uncPlaylist = fresh;
    s_uncVoteState = 0;
    // The asynchronous native session creation replaces the bootstrap session
    // ID after SetupHost has already run. A new binding needs its own installed
    // choices immediately; the existing round phase/timers/veto must survive.
    // Clients instead wait for the authenticated host's new UCV1 suffix.
    if (g_lobbyData.inParty && g_lobbyData.areWeHost && (sSessionModeState & 0x10) == 0) {
        CL_Matchmaking_SelectChoices(&s_uncPlaylist);
        LUI_CoD_SystemNeedsUpdate((int)Com_ControllerIndexes_GetPrimary(), 1);
    }
    return &s_uncPlaylist;
}

static UncPlaylistSnapshot *CL_Matchmaking_Pools(void)
{
    const char *id = CL_Matchmaking_Playlist();
    const bool bound = g_lobbyData.inParty != 0 && g_lobbyData.session != 0;
    // Session_StartHost completes asynchronously. Its provisional ID and final
    // ID belong to the same lobby: keep the roster/revision and offered pair
    // frozen even if the indexer's cache changes while creation is pending.
    if (s_uncPlaylist.valid && s_uncPlaylist.hostSessionPending && bound &&
        g_lobbyData.areWeHost && g_lobbyData.session->dyn.sessionHandle &&
        CL_Matchmaking_Equals(s_uncPlaylist.id, id)) {
        for (int i = 0; i < 8; ++i) s_uncPlaylist.sessionId[i] = g_lobbyData.session->dyn.sessionInfo.sessionID.ab[i];
        s_uncPlaylist.bound = true;
        s_uncPlaylist.hostSessionPending = false;
        LUI_CoD_SystemNeedsUpdate((int)Com_ControllerIndexes_GetPrimary(), 1);
        return &s_uncPlaylist;
    }
    bool sameSession = bound && s_uncPlaylist.bound;
    if (sameSession) {
        for (int i = 0; i < 8; ++i) {
            if (s_uncPlaylist.sessionId[i] != g_lobbyData.session->dyn.sessionInfo.sessionID.ab[i]) sameSession = false;
        }
    }
    if (s_uncPlaylist.valid && sameSession && CL_Matchmaking_Equals(s_uncPlaylist.id, id)) return &s_uncPlaylist;

    UncPlaylistSnapshot fresh = {};
    fresh.valid = true;
    fresh.bound = bound;
    fresh.hostSessionPending = g_lobbyData.inParty && g_lobbyData.areWeHost &&
                              (!g_lobbyData.session || !g_lobbyData.session->dyn.sessionHandle);
    CL_Matchmaking_Copy(fresh.id, sizeof(fresh.id), id);
    if (bound) {
        for (int i = 0; i < 8; ++i) fresh.sessionId[i] = g_lobbyData.session->dyn.sessionInfo.sessionID.ab[i];
    }
    NetDirectIndexPlaylist rows[NETDIRECT_INDEX_MAX_PLAYLISTS];
    char revision[17];
    const int rowCount = NetDirectIndex_CopyPlaylists(rows, NETDIRECT_INDEX_MAX_PLAYLISTS, revision, sizeof(revision));
    for (int i = 0; i < rowCount; ++i) {
        NetDirectIndexPlaylist remote = rows[i];
        remote.id[sizeof(remote.id) - 1] = 0;
        if (!CL_Matchmaking_Equals(remote.id, id)) continue;
        remote.name[sizeof(remote.name) - 1] = 0;
        fresh.modeCount = CL_Matchmaking_ParseRoster(remote.modes, sizeof(remote.modes), fresh.modes, UNC_MAX_MODES, false);
        fresh.mapCount = CL_Matchmaking_ParseRoster(remote.maps, sizeof(remote.maps), fresh.maps, UNC_MAX_MAPS, true);
        if (!fresh.modeCount || !fresh.mapCount) break;
        CL_Matchmaking_Copy(fresh.name, sizeof(fresh.name), remote.name);
        CL_Matchmaking_Copy(fresh.revision, sizeof(fresh.revision), revision);
        fresh.revision[sizeof(fresh.revision) - 1] = 0;
        return CL_Matchmaking_PublishPool(fresh);
    }
    if (!CL_Matchmaking_Equals(id, "tdm") && !CL_Matchmaking_Equals(id, "ffa") &&
        !CL_Matchmaking_Equals(id, "objective") && !CL_Matchmaking_Equals(id, "party")) {
        fresh.valid = false;
        return CL_Matchmaking_PublishPool(fresh);
    }
    // No complete validated remote roster: retain the compatible base-game
    // fallback. Empty revision identifies this legacy roster in advertisements.
    fresh.revision[0] = 0;
    fresh.mapCount = (int)(sizeof(s_uncFallbackMaps) / sizeof(s_uncFallbackMaps[0]));
    for (int i = 0; i < fresh.mapCount; ++i) CL_Matchmaking_Copy(fresh.maps[i], UNC_TOKEN_SIZE, s_uncFallbackMaps[i]);
    const bool objective = CL_Matchmaking_Equals(id, "objective");
    const bool party = CL_Matchmaking_Equals(id, "party");
    fresh.modeCount = objective ? 7 : party ? 4 : 1;
    for (int i = 0; i < fresh.modeCount; ++i) {
        const char *mode = objective ? s_uncFallbackObjectives[i] : party ? s_uncFallbackPartyModes[i] :
                           CL_Matchmaking_Equals(id, "ffa") ? "dm" : "tdm";
        CL_Matchmaking_Copy(fresh.modes[i], UNC_TOKEN_SIZE, mode);
    }
    CL_Matchmaking_Copy(fresh.name, sizeof(fresh.name), objective ? "OBJECTIVE BASED" : party ? "PARTY MODES" :
                        CL_Matchmaking_Equals(id, "ffa") ? "FREE-FOR-ALL" : "TEAM DEATHMATCH");
    return CL_Matchmaking_PublishPool(fresh);
}

extern "C" const char *CL_Matchmaking_GetPlaylistName(void)
{
    if (Com_IsDedicatedBuild_desc()) return CL_Dedicated_MatchmakingName();
    return CL_Matchmaking_IsZombies() ? "ZOMBIES" : CL_Matchmaking_IsActive() ? CL_Matchmaking_Pools()->name : "";
}

extern "C" const char *CL_Matchmaking_GetConfigRevision(void)
{
    if (Com_IsDedicatedBuild_desc()) return CL_Dedicated_MatchmakingRevision();
    return CL_Matchmaking_IsActive() && !CL_Matchmaking_IsZombies() ? CL_Matchmaking_Pools()->revision : "";
}

static int CL_Matchmaking_EntryIndex(UncPlaylistSnapshot *pool)
{
    int map = 0, mode = 0;
    for (int i = 0; i < pool->mapCount; ++i) {
        if (CL_Matchmaking_Equals(Dvar_GetString(ui_mapname), pool->maps[i])) { map = i; break; }
    }
    for (int i = 0; i < pool->modeCount; ++i) {
        if (CL_Matchmaking_Equals(Dvar_GetString(ui_gametype), pool->modes[i])) { mode = i; break; }
    }
    return map * pool->modeCount + mode;
}

static void CL_Matchmaking_SelectChoices(UncPlaylistSnapshot *pool)
{
    if (!pool->valid || pool->mapCount < 1 || pool->modeCount < 1) {
        s_uncPrevious = s_uncNext = -1;
        s_uncVoteState = -1;
        return;
    }
    for (int i=0; i<pool->mapCount; ++i) s_uncInstalled[i]=CL_Matchmaking_MapAvailable(pool->maps[i]);
    int previous=CL_Matchmaking_EntryIndex(pool);
    if (!s_uncInstalled[previous/pool->modeCount]) previous=UncVoteChoices::NextInstalled(previous,
        pool->mapCount,pool->modeCount,s_uncInstalled,pool->revision[0]==0);
    s_uncPrevious=previous;
    s_uncNext=previous<0 ? -1 : UncVoteChoices::NextInstalled(previous,
        pool->mapCount,pool->modeCount,s_uncInstalled,pool->revision[0]==0);
    s_uncVoteState=previous>=0 && s_uncNext>=0 ? 1 : -1;
    int installed=0; for (int i=0; i<pool->mapCount; ++i) installed+=s_uncInstalled[i] ? 1 : 0;
    Com_Printf(0,(char *)"[matchmaking] host vote choices: %d of %d maps installed, %d modes, previous %d next %d (%s)\n",
               installed,pool->mapCount,pool->modeCount,previous,s_uncNext,s_uncVoteState==1 ? "ok" : "no choices");
}

static bool CL_Matchmaking_GetChoices(int &previous, int &next)
{
    UncPlaylistSnapshot *pool=CL_Matchmaking_Pools();
    // The host picks its choices in CL_Matchmaking_SetupHost, before the lobby session is bound;
    // binding rebuilds the snapshot (Pools) and resets the state to 0, which left the host with
    // "uncVoteInvalid" for the rest of the lobby. Pick them again from the rebuilt snapshot.
    if (s_uncVoteState==0 && g_lobbyData.areWeHost) CL_Matchmaking_SelectChoices(pool);
    if (s_uncVoteState<0) return false;
    if (s_uncVoteState==1) { previous=s_uncPrevious; next=s_uncNext; return true; }
    if (g_lobbyData.areWeHost) return false;
    // Old hosts use the full catalog successor. Never filter a client's UI by
    // its own installation: a missing candidate is allowed until final GO.
    previous=CL_Matchmaking_EntryIndex(pool);
    bool all[UNC_MAX_MAPS]; for (int i=0;i<pool->mapCount;++i) all[i]=true;
    next=UncVoteChoices::NextInstalled(previous,pool->mapCount,pool->modeCount,all,pool->revision[0]==0);
    return next>=0;
}

static const char *CL_Matchmaking_Map(int entry)
{
    UncPlaylistSnapshot *pool = CL_Matchmaking_Pools();
    return pool->maps[(entry / pool->modeCount) % pool->mapCount];
}

static const char *CL_Matchmaking_Mode(int entry)
{
    UncPlaylistSnapshot *pool = CL_Matchmaking_Pools();
    return pool->modes[entry % pool->modeCount];
}

static void CL_Matchmaking_ApplyEntry(int entry)
{
    Com_GametypeSettings_SetGametype((char *)CL_Matchmaking_Mode(entry), true);
    Dvar_SetStringFromSource(ui_gametype, (char *)CL_Matchmaking_Mode(entry));
    Dvar_SetStringFromSource(ui_mapname, (char *)CL_Matchmaking_Map(entry));
}

// Null engine callbacks keep dedicated and ordinary party traffic unchanged.
extern void (__cdecl *g_uncWriteVoteChoices_NotRetail)(PartyData_s *,msg_t *);
extern void (__cdecl *g_uncReadVoteChoices_NotRetail)(PartyData_s *,msg_t *,netadr_t);
extern bool (__cdecl *g_uncAcceptFinalMap_NotRetail)(PartyData_s *,const char *);
extern "C" void NetDirect_Ui_CancelJoin(void);

static void CL_Matchmaking_WriteChoices(PartyData_s *party,msg_t *msg)
{
    if (party!=&g_lobbyData || !party->inParty || !party->areWeHost ||
        !CL_Matchmaking_IsActive() || CL_Matchmaking_IsZombies() || msg->overflowed) return;
    UncPlaylistSnapshot *pool=CL_Matchmaking_Pools();
    if (s_uncVoteState!=1) return;
    unsigned char bytes[UncVoteChoices::Size];
    if (!UncVoteChoices::Encode(bytes,pool->revision,s_uncPrevious,s_uncNext,pool->mapCount*pool->modeCount)) return;
    if (msg->cursize<0 || msg->cursize>msg->maxsize-UncVoteChoices::Size) { msg->overflowed=1; return; }
    for (int i=0;i<UncVoteChoices::Size;++i) msg->data[msg->cursize++]=bytes[i];
}

static void CL_Matchmaking_ReadChoices(PartyData_s *party,msg_t *msg,netadr_t from)
{
    if (party!=&g_lobbyData || !party->inParty || party->areWeHost ||
        !CL_Matchmaking_IsActive() || CL_Matchmaking_IsZombies() || !Party_PacketIsFromHost(party,from)) return;
    UncPlaylistSnapshot *pool=CL_Matchmaking_Pools();
    s_uncVoteState=-1;
    if (msg->overflowed || msg->readcount<0 || msg->readcount>msg->cursize) return;
    s_uncVoteState=UncVoteChoices::Decode(msg->data+msg->readcount,msg->cursize-msg->readcount,
        pool->revision,pool->mapCount*pool->modeCount,s_uncPrevious,s_uncNext);
    if (s_uncVoteState==1) msg->readcount+=UncVoteChoices::Size;
}

static bool CL_Matchmaking_AcceptFinalMap(PartyData_s *party,const char *map)
{
    if (party!=&g_lobbyData || !CL_Matchmaking_IsActive() || CL_Matchmaking_IsZombies()) return true;
    if (CL_Matchmaking_MapAvailable(map)) return true;
    CL_Matchmaking_Copy(s_uncMissingMap,sizeof(s_uncMissingMap),map);
    return false; // no party mutation while the native packet parser is on-stack
}

static bool CL_Matchmaking_HasActiveMod()
{
    return fs_gameDirVar && Dvar_GetString(fs_gameDirVar)[0] != 0;
}

static void CL_Matchmaking_LeaveRejectedLobby()
{
    NetDirect_Ui_CancelJoin(); // also cancels post-match automatic re-rendezvous
    Party_StopParty3_S11(&g_lobbyData, false);
    dvar_t *playlist = Dvar_FindVar((char *)"net_matchmaking_playlist");
    if (playlist) Dvar_SetStringFromSource(playlist, (char *)"");
    CL_Matchmaking_ResetConfig();
}

static void CL_Matchmaking_FinishMissingMap(void)
{
    if (!s_uncMissingMap[0]) return;
    char map[UNC_TOKEN_SIZE];
    CL_Matchmaking_Copy(map, sizeof(map), s_uncMissingMap);
    CL_Matchmaking_LeaveRejectedLobby();
    Com_Error(ERR_DROP,"The host selected %s, which is not installed. Install the map or join another lobby.",map);
}

extern "C" void CL_Matchmaking_SetupHost(void)
{
    if (!CL_Matchmaking_IsActive() || !g_lobbyData.areWeHost || !g_lobbyData.inParty) return;
    if (CL_Matchmaking_HasActiveMod()) return;
    s_uncNeedsHostSetup = false;
    const bool zombies = CL_Matchmaking_IsZombies();
    // Zombies keeps the stock globe's exact map, location, game type and player limit.
    // Its chosen mode is never passed through the Multiplayer rotation pools.
    if (!zombies) {
        CL_Matchmaking_SelectChoices(CL_Matchmaking_Pools());
        if (s_uncVoteState<0) {
            CL_Matchmaking_Copy(s_uncMissingMap,sizeof(s_uncMissingMap),"playlist (no installed maps)");
            return;
        }
        CL_Matchmaking_ApplyEntry(s_uncPrevious);
    }
    Dvar_SetIntFromSource(party_minplayers, 2, DVAR_SOURCE_INTERNAL);
    if (!zombies) {
        Dvar_SetIntFromSource(party_maxplayers, CL_Matchmaking_Equals(CL_Matchmaking_Playlist(), "ffa") ||
                              CL_Matchmaking_Equals(CL_Matchmaking_Playlist(), "party") ? 8 : 12, DVAR_SOURCE_INTERNAL);
        // The party was started (CL_PartyHost_StartParty) with the party_maxplayers of that
        // moment, before this playlist limit: the session info the clients read
        // (currentHost slots, which they turn into their own party_maxplayers) still carried
        // the old count, so a client showed "13 Max" in a 12-player lobby. Keep it in step.
        const int slots = Dvar_GetInt(party_maxplayers) - g_lobbyData.currentHost.numPrivateSlots;
        if (slots > 0) {
            g_lobbyData.currentHost.numPublicSlots = slots;
            if (g_lobbyData.session != 0) {
                g_lobbyData.session->dyn.publicSlots = slots;
                g_lobbyData.session->dyn.actualPublicSlots = slots;
            }
        }
    }
    g_lobbyData.hostData.readyToStart = false;
    g_lobbyData.hostData.votePossible = zombies ? 0 : 1;
    g_lobbyData.veto = 0;
    g_lobbyData.gameStartTime = 0;
    g_lobbyData.interEndTime = 0;
    g_lobbyData.restartMatchmakingTimer = 0;
    g_lobbyData.lobbyFlags = (uchar)((g_lobbyData.lobbyFlags & 3) | 4);
    g_lobbyData.lastEntries[g_lobbyData.currentEntry & 7] = 0; // initialized sentinel, not a catalog index
    // Retail counts the replicated PartyMember::isReady flags through
    // Party_GetReadyCount / Party_EnoughClientsAreReady. A fraction just above
    // half is a strict majority for all 18 native slots: 2/2, 2/3, 3/4.
    // NOT RETAIL (2026-12-15): JF's 2026-12-12 change (no READY UP in Zombies, every player ready,
    // 0.0 here) is reverted at the user's request; the Zombies lobby needs a majority ready again.
    Dvar_SetFloatFromSource(party_readyPercentRequired, zombies ? 0.51f : 0.0f, DVAR_SOURCE_INTERNAL);
    PartyAwake_PartyHost_GamestateChanged(&g_lobbyData);
}

extern "C" void CL_Matchmaking_SendVoteEvent(int controllerIndex)
{
    if (!CL_Matchmaking_IsActive() || CL_Matchmaking_IsZombies()) return;
    int previous, next;
    if (!CL_Matchmaking_GetChoices(previous,next)) {
        if (LUI_BeginEvent(LUI_CoD_GetRootNameForController(controllerIndex),"map_vote_set_votes_and_maps",LUI_luaVM)) {
            LUI_SetTableInt("uncVoteInvalid",1,LUI_luaVM);
            LUI_EndEvent(LUI_luaVM);
        }
        return;
    }
    if (LUI_BeginEvent(LUI_CoD_GetRootNameForController(controllerIndex), "map_vote_set_votes_and_maps", LUI_luaVM)) {
        LUI_SetTableInt("selfVote", g_lobbyData.veto, LUI_luaVM);
        LUI_SetTableString("previousMapName", CL_Matchmaking_Map(previous), LUI_luaVM);
        LUI_SetTableString("previousGametype", CL_Matchmaking_Mode(previous), LUI_luaVM);
        LUI_SetTableString("nextMapName", CL_Matchmaking_Map(next), LUI_luaVM);
        LUI_SetTableString("nextGametype", CL_Matchmaking_Mode(next), LUI_luaVM);
        LUI_SetTableInt("previousMapVoteCount", Party_GetVetoCount(&g_lobbyData, VOTED_PREVIOUS_MAP), LUI_luaVM);
        // Stock MapVoter submits NEXT=1, PREV=2, RANDOM=3. The recovered
        // enum labels for 1/3 are reversed relative to the Lua button names.
        LUI_SetTableInt("nextMapVoteCount", Party_GetVetoCount(&g_lobbyData, (voteWinner_e)1), LUI_luaVM);
        LUI_SetTableInt("randomMapVoteCount", Party_GetVetoCount(&g_lobbyData, (voteWinner_e)3), LUI_luaVM);
        LUI_EndEvent(LUI_luaVM);
    }
}
