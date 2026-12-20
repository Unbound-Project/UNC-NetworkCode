// Headless matchmaking uses the same trusted remote catalog as Find Match.
// Only next-round selection refreshes it; the running map's ID/revision stays
// frozen so browser arrivals request exactly the rules that game started with.
static struct {
    char requested[64], id[16], name[64], revision[17], map[64], mode[64];
    bool valid, pending, starting, blocked;
    DWORD requestTime, pollTime, startingTime, errorTime;
    char error[160];
} s_dedicatedMM;

extern "C" bool NetDirect_DedicatedPrepareIndex(void);
extern "C" void SV_MapRotate_StartMatchmaking_NotRetail(const char *map, const char *mode);

static const char *CL_Dedicated_MatchmakingRequested()
{
    if (!s_clDedicated) return "";
    dvar_t *selector = Dvar_FindVar((char *)"sv_matchmakingPlaylist");
    return selector ? Dvar_GetString(selector) : "";
}

extern "C" bool CL_Dedicated_MatchmakingConfigured(void)
{
    return CL_Dedicated_MatchmakingRequested()[0] != 0;
}

static bool CL_Dedicated_MatchmakingClean()
{
    return !fs_gameDirVar || !Dvar_GetString(fs_gameDirVar)[0];
}

static void CL_Dedicated_MatchmakingError(const char *text)
{
    DWORD now = timeGetTime();
    if (I_strcmp(s_dedicatedMM.error, (char *)text) != 0 || now - s_dedicatedMM.errorTime >= 15000) {
        I_strncpyz(s_dedicatedMM.error, (char *)text, sizeof(s_dedicatedMM.error));
        s_dedicatedMM.errorTime = now;
        Com_PrintError(15, "[dedicated matchmaking] %s\n", text);
    }
}

static void CL_Dedicated_MatchmakingSync()
{
    const char *requested = CL_Dedicated_MatchmakingRequested();
    dvar_t *marker = Dvar_FindVar((char *)"net_matchmaking_playlist");
    if (!marker) marker = _Dvar_RegisterString("net_matchmaking_playlist", "", 0, "UNC session playlist");
    // Set before any map load, including +map and operator commands, to disable
    // both loose autoexec scripts and raw/map overrides in the shared loader.
    if (I_strcmp((char *)Dvar_GetString(marker), (char *)requested) != 0)
        Dvar_SetStringFromSource(marker, (char *)requested);
    if (I_strcmp(s_dedicatedMM.requested, (char *)requested) != 0) {
        memset((uchar *)&s_dedicatedMM, 0, sizeof(s_dedicatedMM));
        I_strncpyz(s_dedicatedMM.requested, (char *)requested, sizeof(s_dedicatedMM.requested));
        if (requested[0]) Com_Printf(15, "[dedicated matchmaking] selected remote playlist %s\n", requested);
    }
}

extern "C" bool CL_Dedicated_MatchmakingReady(void)
{
    return CL_Dedicated_MatchmakingConfigured() && CL_Dedicated_MatchmakingClean() && s_dedicatedMM.valid &&
        com_sv_running && Dvar_GetBool(com_sv_running) && level.finished != 3 &&
        sv_mapname && g_gametype && I_strcmp((char *)Dvar_GetString(sv_mapname), s_dedicatedMM.map) == 0 &&
        I_strcmp((char *)Dvar_GetString(g_gametype), s_dedicatedMM.mode) == 0;
}

extern "C" const char *CL_Dedicated_MatchmakingPlaylist(void) { return s_dedicatedMM.valid ? s_dedicatedMM.id : ""; }
extern "C" const char *CL_Dedicated_MatchmakingName(void) { return s_dedicatedMM.valid ? s_dedicatedMM.name : ""; }
extern "C" const char *CL_Dedicated_MatchmakingRevision(void) { return s_dedicatedMM.valid ? s_dedicatedMM.revision : ""; }

extern "C" void CL_Dedicated_MatchmakingRotate(void)
{
    CL_Dedicated_MatchmakingSync();
    if (!CL_Dedicated_MatchmakingConfigured()) return;
    if (!CL_Dedicated_MatchmakingClean()) {
        CL_Dedicated_MatchmakingError("fs_game must be empty; remove the active mod and restart this server.");
        return;
    }
    if ((sSessionModeState & 0x10) || !NetDirectIndex_ValidPlaylistId(CL_Dedicated_MatchmakingRequested())) {
        CL_Dedicated_MatchmakingError("sv_matchmakingPlaylist requires a valid Multiplayer playlist ID.");
        return;
    }
    if (s_dedicatedMM.pending || s_dedicatedMM.starting) return;
    s_dedicatedMM.pending = true;
    s_dedicatedMM.requestTime = timeGetTime();
    NetDirect_DedicatedPrepareIndex();
    NetDirectIndex_RefreshPlaylists();
    Com_Printf(15, "[dedicated matchmaking] requesting current catalog for the next round\n");
}

static int CL_Dedicated_MatchmakingTokens(const char *csv, char (*tokens)[64], int capacity, bool maps)
{
    int count = 0, n = 0;
    for (const char *p = csv;; ++p) {
        if (*p == ',' || !*p) {
            if (!n || count >= capacity) return 0;
            tokens[count][n] = 0;
            if (maps && I_strnicmp(tokens[count], "mp_", 3) != 0) return 0;
            ++count; n = 0;
            if (!*p) return count;
        } else {
            if (count >= capacity || n >= 63 || !((*p >= 'a' && *p <= 'z') ||
                (*p >= '0' && *p <= '9') || *p == '_')) return 0;
            tokens[count][n++] = *p;
        }
    }
}

static void CL_Dedicated_MatchmakingFrame()
{
    CL_Dedicated_MatchmakingSync();
    if (!CL_Dedicated_MatchmakingConfigured()) return;
    if (!CL_Dedicated_MatchmakingClean()) {
        CL_Dedicated_MatchmakingError("fs_game must be empty; remove the active mod and restart this server.");
        if (!s_dedicatedMM.blocked && com_sv_running && Dvar_GetBool(com_sv_running)) {
            s_dedicatedMM.blocked = true;
            Cbuf_AddText(LOCAL_CLIENT_0, "killserver\n");
        }
        return;
    }
    DWORD now = timeGetTime();
    if (s_dedicatedMM.starting) {
        if (CL_Dedicated_MatchmakingReady()) s_dedicatedMM.starting = false;
        else if (now - s_dedicatedMM.startingTime >= 15000) {
            s_dedicatedMM.starting = false;
            CL_Dedicated_MatchmakingError("the selected map did not start; retrying the current remote catalog.");
            CL_Dedicated_MatchmakingRotate();
        }
    }
    if (!s_dedicatedMM.pending || now - s_dedicatedMM.pollTime < 250) return;
    s_dedicatedMM.pollTime = now;
    NetDirect_DedicatedPrepareIndex();
    NetDirectIndex_ClientFrame();
    NetDirectIndex_RequestPlaylists();
    static NetDirectIndexPlaylist rows[NETDIRECT_INDEX_MAX_PLAYLISTS];
    char revision[17];
    int count = NetDirectIndex_CopyPlaylists(rows, NETDIRECT_INDEX_MAX_PLAYLISTS, revision, sizeof(revision));
    for (int r = 0; r < count; ++r) {
        if (I_strcmp(rows[r].id, s_dedicatedMM.requested) != 0) continue;
        static char maps[64][64], modes[32][64];
        int mapCount = CL_Dedicated_MatchmakingTokens(rows[r].maps, maps, 64, true);
        int modeCount = CL_Dedicated_MatchmakingTokens(rows[r].modes, modes, 32, false);
        if (!mapCount || !modeCount) { CL_Dedicated_MatchmakingError("the remote playlist has an invalid map/mode pool."); break; }
        int previous = -1;
        for (int m = 0; m < mapCount; ++m) for (int g = 0; g < modeCount; ++g)
            if (I_strcmp(maps[m], s_dedicatedMM.map) == 0 && I_strcmp(modes[g], s_dedicatedMM.mode) == 0) previous = m * modeCount + g;
        int entries = mapCount * modeCount;
        for (int offset = 1; offset <= entries; ++offset) {
            int next = (previous + offset) % entries;
            const char *map = maps[next / modeCount], *mode = modes[next % modeCount];
            if (!CL_Matchmaking_MapAvailable(map)) continue;
            I_strncpyz(s_dedicatedMM.id, rows[r].id, sizeof(s_dedicatedMM.id));
            I_strncpyz(s_dedicatedMM.name, rows[r].name, sizeof(s_dedicatedMM.name));
            I_strncpyz(s_dedicatedMM.revision, revision, sizeof(s_dedicatedMM.revision));
            I_strncpyz(s_dedicatedMM.map, (char *)map, sizeof(s_dedicatedMM.map));
            I_strncpyz(s_dedicatedMM.mode, (char *)mode, sizeof(s_dedicatedMM.mode));
            s_dedicatedMM.valid = s_dedicatedMM.starting = true;
            s_dedicatedMM.pending = false; s_dedicatedMM.startingTime = now; s_dedicatedMM.error[0] = 0;
            Com_Printf(15, "[dedicated matchmaking] %s revision %s: %s / %s\n", s_dedicatedMM.id, revision, map, mode);
            Com_GametypeSettings_SetGametype((char *)mode, true);
            SV_MapRotate_StartMatchmaking_NotRetail(map, mode);
            return;
        }
        CL_Dedicated_MatchmakingError("none of the playlist maps is installed; install one or change the selected playlist.");
        break;
    }
    if (count && !NetDirectIndex_HasPlaylist(s_dedicatedMM.requested))
        CL_Dedicated_MatchmakingError("the selected playlist was removed or disabled; waiting for a current available playlist.");
    if (now - s_dedicatedMM.requestTime >= 15000) {
        if (!count) CL_Dedicated_MatchmakingError("the current UNC catalog is unavailable; no stale round will be started.");
        s_dedicatedMM.requestTime = now;
        NetDirectIndex_RefreshPlaylists();
    }
}

extern "C" bool CL_Dedicated_MatchmakingAcceptMap(const char *map, const char *mode)
{
    CL_Dedicated_MatchmakingSync();
    if (!CL_Dedicated_MatchmakingConfigured()) return true;
    if (!CL_Dedicated_MatchmakingClean()) { CL_Dedicated_MatchmakingRotate(); return false; }
    if (s_dedicatedMM.valid && s_dedicatedMM.starting && I_strcmp((char *)map, s_dedicatedMM.map) == 0 &&
        I_strcmp((char *)mode, s_dedicatedMM.mode) == 0) return true;
    CL_Dedicated_MatchmakingError("map selection is controlled by the current remote playlist; requesting map_rotate.");
    CL_Dedicated_MatchmakingRotate();
    return false;
}
