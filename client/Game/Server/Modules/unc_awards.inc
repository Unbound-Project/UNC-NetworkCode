#ifndef BO2_NOT_RETAIL
#define BO2_NOT_RETAIL 1
#endif
#if BO2_NOT_RETAIL && defined(_WIN32) && !defined(T6_NX)
static UNCRankAward::Id uncRankMatch;
static UNCRankAward::Id uncRankAuthority;
static unsigned uncRankSequence[18];

bool SV_UNCFollowerStatsTestEnabled()
{
  auto *test = Dvar_FindVar("unc_test_follower_stats");
  return test && I_strcmp(Dvar_GetVariantString(test), "1") == 0 && SV_UsesUNCMPProgression();
}

void SV_LogUNCFollowerScore(unsigned slot, bool restored)
{
  if (!SV_UNCFollowerStatsTestEnabled() || !svs.clients || !level.clients || slot >= 18 ||
      slot >= static_cast<unsigned>(level.maxclients) || slot >= static_cast<unsigned>(svs.clientCount)) return;
  const auto &client = svs.clients[slot];
  if (!client.xuid || client.bIsTestClient ||
      (restored ? client.header.state < CS_CONNECTED : client.header.state != CS_ACTIVE)) return;
  const auto &state = level.clients[slot].sess.cs;
  const auto &score = state.score;
  const auto match = SV_GetUNCRankMatchId();
  struct Sample {
    UNCRankAward::Id match;
    ulong64 xuid;
    int score, kills, deaths, team, ffaTeam;
  };
  static Sample previous[18];
  auto &last = previous[slot];
  const Sample sample = {match, client.xuid, score.score, score.kills, score.deaths, state.team, state.ffaTeam};
  if (!restored && last.match == match && last.xuid == sample.xuid &&
      last.score == sample.score && last.kills == sample.kills && last.deaths == sample.deaths &&
      last.team == sample.team && last.ffaTeam == sample.ffaTeam) return;
  last = sample;
  extern void MT_DiagPrint_NotRetail(const char *);
  MT_DiagPrint_NotRetail(va("[unc-follower-stats] %s slot=%u match=%u:%u frame=%d team=%d ffaTeam=%d score=%d kills=%d deaths=%d\n",
                           restored ? "reseat" : "capture", slot, match.low, match.high, level.framenum,
                           sample.team, sample.ffaTeam, sample.score, sample.kills, sample.deaths));
}

void SV_ResetUNCRankAwards()
{
  uncRankMatch = {};
  uncRankAuthority = {};
  for (unsigned &sequence : uncRankSequence) sequence = 0;
}

static UNCRankAward::Id SV_NewUNCRankAuthority()
{
  UNCRankAward::Id id = {};
  bdGetRandomUChar8(reinterpret_cast<uchar *>(&id), sizeof(id));
  if (!id) {
    // Keep map restarts distinct if the system random provider is unavailable.
    static unsigned generation;
    memcpy(reinterpret_cast<uchar *>(&id), g_serverSession.dyn.sessionInfo.sessionID.ab, sizeof(id));
    id.low ^= static_cast<unsigned>(level.startTime);
    id.high ^= ++generation;
    if (!id) id.high = 1;
  }
  return id;
}

UNCRankAward::Id SV_GetUNCRankMatchId()
{
  if (!uncRankMatch) {
    uncRankAuthority = SV_NewUNCRankAuthority();
    uncRankMatch = uncRankAuthority;
  }
  return uncRankMatch;
}

void SV_RestoreUNCRankMatchId(UNCRankAward::Id match)
{
  SV_ResetUNCRankAwards();
  uncRankMatch = match;
}

bool SV_IsUNCMPMatchmaking()
{
  if ((sSessionModeState & (1 << SESSIONMODE_SYSTEMLINK)) == 0 ||
      (sSessionModeState & (1 << SESSIONMODE_ZOMBIES)) != 0) return false;
  dvar_t *playlist = Dvar_FindVar((char *)"net_matchmaking_playlist");
  dvar_t *dedicatedPlaylist = Dvar_FindVar((char *)"sv_matchmakingPlaylist");
  return (playlist && Dvar_GetString(playlist)[0]) ||
         (dedicatedPlaylist && Dvar_GetString(dedicatedPlaylist)[0]);
}

/* NOT RETAIL: what the game state advertises to the HUD (the uncMM key the in-game menus read,
   sv_client.cpp). A listen host's session mode can be private/online by the time the game state is
   written, when SV_IsUNCMPMatchmaking() refuses it, so the playlist the fork set counts by itself --
   those dvars are written only by the fork's matchmaking paths. Progression keeps the stricter
   SV_IsUNCMPMatchmaking(). */
bool SV_IsUNCMPMatchmakingUI()
{
  if (SV_IsUNCMPMatchmaking()) return true;
  dvar_t *playlist = Dvar_FindVar((char *)"net_matchmaking_playlist");
  dvar_t *dedicatedPlaylist = Dvar_FindVar((char *)"sv_matchmakingPlaylist");
  return (playlist && Dvar_GetString(playlist)[0]) ||
         (dedicatedPlaylist && Dvar_GetString(dedicatedPlaylist)[0]);
}

// NOT RETAIL (2026-12-05): a lobby awards progression when it is a plain online/system-link
// multiplayer match: not zombies, not league, and with no mod or loose script running. The old test
// was SV_IsUNCMPMatchmaking(), which needs the system-link bit and a playlist, so a match played
// through the fork's own matchmaking (an online lobby, mode 2) never awarded anything.
// NOT RETAIL (2026-12-15, SoldadoGhost 885a811c MODDED-XP-20261209): a match seen modded stays modded for its
// whole match id. The host tells every active player (`T uncmod <match>`); a successor after host migration keeps
// the same match id (SV_RestoreUNCRankMatchId), so it keeps refusing awards even without the old host's scripts.
static UNCRankAward::Id s_uncModdedMatch;
static UNCRankAward::Id s_uncModdedSent[18];

extern "C" void SV_NoteUNCModdedMatch_NotRetail(unsigned low, unsigned high)
{
  s_uncModdedMatch = {low, high};
}

static void SV_SendUNCModdedMatch()
{
  if (!svs.clients) return;
  const UNCRankAward::Id match = SV_GetUNCRankMatchId();
  s_uncModdedMatch = match;
  for (int slot = 0; slot < 18 && slot < level.maxclients; ++slot) {
    client_t &client = svs.clients[slot];
    if (client.header.state != CS_ACTIVE || client.bIsTestClient || s_uncModdedSent[slot] == match) continue;
    s_uncModdedSent[slot] = match;
    ((void (__cdecl *)(client_t *, svscmd_type, char *, ...))&SV_SendServerCommand)
        (&client, SV_CMD_RELIABLE, (char *)"T uncmod %u %u", match.low, match.high);
  }
}

// PRIVATEXP-20261215: a private UNC lobby (Server Browser, with a PIN) awards no progression either. It takes
// the modded path: the same "T uncmod" tells the players' local award to stop, the Zombies stats stop, and a
// successor after a migration keeps refusing for the same match id. Set by net_direct_client.cpp (null on a
// build without it).
extern "C" { bool (*g_uncHostPrivateLobby_NotRetail)() = 0; }

static bool SV_UNCMatchModded()
{
  dvar_t *game = Dvar_FindVar((char *)"fs_game");
  extern bool Scr_CustomScripts_HasLoaded_NotRetail(void);
  if ((game && Dvar_GetString(game)[0]) || Scr_CustomScripts_HasLoaded_NotRetail() ||
      (g_uncHostPrivateLobby_NotRetail && g_uncHostPrivateLobby_NotRetail())) {
    SV_SendUNCModdedMatch();
    return true;
  }
  return uncRankMatch && s_uncModdedMatch == uncRankMatch;
}

// MODDED-XP: the Zombies stat forwarding (script_gscr_player.cpp) asks too.
bool SV_UNCMatchModded_NotRetail() { return SV_UNCMatchModded(); }

bool SV_UsesUNCMPProgression()
{
  const int modes = (1 << SESSIONMODE_ONLINE) | (1 << SESSIONMODE_SYSTEMLINK);
  const bool modded = SV_UNCMatchModded();
  const bool allowed = (sSessionModeState & modes) != 0 &&
      (sSessionModeState & (1 << SESSIONMODE_ZOMBIES)) == 0 &&
      (sGameModeState & (1 << GAMEMODE_LEAGUE_MATCH)) == 0 && !modded;
  static int logged = -1;
  const int state = allowed ? 1 : (modded ? 2 : 0);
  if (state != logged) {
    logged = state;
    dvar_t *playlist = Dvar_FindVar((char *)"net_matchmaking_playlist");
    Com_Printf(0, "[unc-progression] %s this match (mode=%d playlist=%s%s)\n",
               allowed ? "awards" : modded ? "no awards: mod, scripts or private lobby" : "no awards",
               (int)(byte)sSessionModeState, playlist && Dvar_GetString(playlist)[0] ? Dvar_GetString(playlist) : "-",
               (sSessionModeState & (1 << SESSIONMODE_ZOMBIES)) ? " zombies" : "");
  }
  return allowed;
}

bool SV_GetUNCMPCareerSummary(unsigned slot, UNCMPCareer::Summary &summary)
{
  if (!SV_UsesUNCMPProgression() || !svs.clients || !level.clients ||
      (sGameModeState & (1 << GAMEMODE_LEAGUE_MATCH)) ||
      (scr_disableStatTracking && Dvar_GetBool(scr_disableStatTracking)) ||
      slot >= static_cast<unsigned>(level.maxclients) || slot >= 18 ||
      svs.clients[slot].header.state != CS_ACTIVE || svs.clients[slot].bIsTestClient) return false;
  const int mode = LiveStats_GetGameTypeIndexFromRef(sv.gametype);
  if (mode < 0 || mode >= s_gameTypesTable.numGameTypes) return false;
  const auto &state = level.clients[slot].sess.cs;
  if (state.team == TEAM_SPECTATOR) return false;
  const auto &score = state.score;
  summary = {static_cast<unsigned>(mode), score.score > 0 ? static_cast<unsigned>(score.score) : 0,
             static_cast<unsigned>(score.kills), static_cast<unsigned>(score.deaths),
             static_cast<unsigned>(score.assists), static_cast<unsigned>(score.headshots), UNCMPCareer::Unknown};
  // Keep outcomes scoped to the verified two-team winner rule.
  if (I_stricmp(sv.gametype, (char *)"tdm") == 0 &&
      (state.team == TEAM_ALLIES || state.team == TEAM_AXIS) &&
      (level.teamScores[TEAM_ALLIES] || level.teamScores[TEAM_AXIS])) {
    const auto opponent = state.team == TEAM_ALLIES ? TEAM_AXIS : TEAM_ALLIES;
    summary.outcome = UNCMPCareer::TeamDeathmatchOutcome(level.teamScores[state.team], level.teamScores[opponent]);
  }
  return UNCMPCareer::IsValid(summary) && (summary.outcome || summary.kills || summary.deaths ||
      summary.score || summary.assists || summary.headshots);
}

bool SV_ForwardUNCMPWin(unsigned clientNum, bool combatTraining)
{
  if (!SV_UsesUNCMPProgression() || (sGameModeState & (1 << GAMEMODE_LEAGUE_MATCH)) ||
      !svs.clients || clientNum >= 18 || clientNum >= (unsigned)level.maxclients) return false;

  const int gameType = LiveStats_GetGameTypeIndexFromRef(sv.gametype);
  if (gameType < 0 || gameType >= 32 || gameType >= s_gameTypesTable.numGameTypes) return false;
  const bool party = s_gameTypesTable.gameTypeRows[gameType].isParty != 0;
  if (combatTraining) {
    if (party || !bot_enemies || Dvar_GetInt(bot_enemies) <= 0 ||
        (sv_botsoak && Dvar_GetBool(sv_botsoak))) return false;
  } else if (!party) {
    return false;
  }

  client_t &recipient = svs.clients[clientNum];
  if (recipient.bIsTestClient || recipient.header.state != CS_ACTIVE) return false;
  struct WinCursor { int start; int server; bool sent; };
  static WinCursor recentWins[18];
  auto &cursor = recentWins[clientNum];
  if (cursor.sent && cursor.start == level.startTime && cursor.server == sv_serverId_value) return true;

  const int award = combatTraining ? UNC_COMBAT_TRAINING_WIN : gameType;
  ((void (__cdecl *)(client_t *, svscmd_type, char *, ...))&SV_SendServerCommand)
      (&recipient, SV_CMD_RELIABLE, (char *)"T uncwin %d %d", level.startTime, award);
  cursor = {level.startTime, sv_serverId_value, true};
  return true;
}

// WEAPONLEVELS-20261216: the weapon XP of a score event (GScr_AddRankXP, retail's isGunXP rule). The player's weapon
// levels live in their own earned profile, which this host never sees, so it sends only the amount; the client adds
// it, caps it at the weapon's top level and locks attachments by it. Bots get nothing. Older clients ignore the
// command (the 'T' handler returns on a name it doesn't know).
void SV_SendUNCGunXP(unsigned clientNum, int item, int xp)
{
  if (xp <= 0 || item <= 0 || !svs.clients || clientNum >= 18 || clientNum >= (unsigned)level.maxclients) return;
  if (scr_disableSetDStat && Dvar_GetBool(scr_disableSetDStat)) return;
  client_t &recipient = svs.clients[clientNum];
  if (recipient.bIsTestClient || recipient.header.state != CS_ACTIVE) return;
  ((void (__cdecl *)(client_t *, svscmd_type, char *, ...))&SV_SendServerCommand)
      (&recipient, SV_CMD_RELIABLE, (char *)"T uncgunxp %d %d", item, xp);
}

/* CAMOCHALLENGES-20261216: the weapon stats of the camo (and other weapon, group and attachment) challenges. Retail
   writes them into the stats each player uploaded at connect; in UNC the player's challenge progress lives in their
   own earned profile, which this host never sees and never writes. So the host only reports what the scripts
   counted (addweaponstat: the weapon, the stat, the value) plus what only it knows at that moment (the
   attachments that count with the player's ADS state, alt fire, perks, the challenge switch), and the client runs
   retail's challenge rules on its own profile (LiveStats_AddUNCWeaponStat). The scripts count "shots" on every
   bullet, so the events are summed per player and sent at most every 500 ms, several per command:
   "T uncwstat <item> <attachments> <flags> <value> <stat> [<item> ...]". Bots get nothing. Older clients ignore it
   (the 'T' handler returns on a name it doesn't know). */
namespace {
struct UNCWeaponStatEvent {
  int item;
  unsigned attachments;
  unsigned flags;
  int value;
  char stat[48];
};
struct UNCWeaponStatQueue {
  int startTime;
  int firstQueued;
  int count;
  UNCWeaponStatEvent events[24];
};
UNCWeaponStatQueue s_uncWeaponStats[18];

void SV_SendUNCWeaponStatQueue(unsigned clientNum)
{
  UNCWeaponStatQueue &queue = s_uncWeaponStats[clientNum];
  const int count = queue.count;
  queue.count = 0;
  if (count <= 0 || !svs.clients || clientNum >= (unsigned)level.maxclients) return;
  client_t &recipient = svs.clients[clientNum];
  if (recipient.bIsTestClient || recipient.header.state != CS_ACTIVE) return;
  char command[1000];
  int length = 0;
  int pending = 0;
  for (int i = 0; i <= count; ++i) {
    char entry[96];
    int entryLength = 0;
    if (i < count) {
      const UNCWeaponStatEvent &event = queue.events[i];
      entryLength = _snprintf(entry, sizeof(entry) - 1, (char *)" %d %u %u %d %s", event.item, event.attachments,
                              event.flags, event.value, event.stat);
      if (entryLength <= 0 || entryLength >= (int)sizeof(entry) - 1) continue;
      entry[entryLength] = '\0';
    }
    // Several events per reliable command, well inside the command limit.
    if (pending && (i == count || length + entryLength >= 900)) {
      ((void (__cdecl *)(client_t *, svscmd_type, char *, ...))&SV_SendServerCommand)
          (&recipient, SV_CMD_RELIABLE, (char *)"T uncwstat%s", command);
      length = 0;
      pending = 0;
    }
    if (i == count) break;
    for (int k = 0; k <= entryLength; ++k) command[length + k] = entry[k];
    length += entryLength;
    ++pending;
  }
}
}  // namespace

void SV_QueueUNCWeaponStat(unsigned clientNum, int item, unsigned attachments, unsigned flags, int value,
                           const char *stat)
{
  if (value <= 0 || item <= 0 || item >= 0x100 || !stat || !stat[0] || !svs.clients || clientNum >= 18 ||
      clientNum >= (unsigned)level.maxclients) return;
  if (scr_disableSetDStat && Dvar_GetBool(scr_disableSetDStat)) return;
  client_t &recipient = svs.clients[clientNum];
  if (recipient.bIsTestClient || recipient.header.state != CS_ACTIVE) return;
  size_t statLength = 0;
  while (stat[statLength] != '\0' && statLength < sizeof(UNCWeaponStatEvent::stat)) ++statLength;
  if (statLength >= sizeof(UNCWeaponStatEvent::stat)) return;
  for (size_t i = 0; i < statLength; ++i) {
    const char c = stat[i];
    if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_')) return;
  }
  UNCWeaponStatQueue &queue = s_uncWeaponStats[clientNum];
  if (queue.startTime != level.startTime) {
    queue.startTime = level.startTime;
    queue.count = 0;
  }
  for (int i = 0; i < queue.count; ++i) {
    UNCWeaponStatEvent &event = queue.events[i];
    if (event.item == item && event.attachments == attachments && event.flags == flags &&
        I_stricmp(event.stat, (char *)stat) == 0) {
      if (event.value <= 0x3fffffff - value) event.value += value;
      return;
    }
  }
  if (queue.count == (int)(sizeof(queue.events) / sizeof(queue.events[0]))) SV_SendUNCWeaponStatQueue(clientNum);
  if (queue.count == 0) queue.firstQueued = level.time;
  UNCWeaponStatEvent &event = queue.events[queue.count++];
  event.item = item;
  event.attachments = attachments;
  event.flags = flags;
  event.value = value;
  for (size_t k = 0; k < statLength; ++k) event.stat[k] = stat[k];
  event.stat[statLength] = '\0';
}

// Once per server frame (G_RunFrame): each player's events go out 500 ms after the first one was queued.
void SV_FlushUNCWeaponStats(int levelTime)
{
  for (unsigned clientNum = 0; clientNum < 18; ++clientNum) {
    UNCWeaponStatQueue &queue = s_uncWeaponStats[clientNum];
    if (queue.count <= 0) continue;
    if (queue.startTime != level.startTime) {
      queue.count = 0;
      continue;
    }
    if (levelTime - queue.firstQueued >= 500 || levelTime < queue.firstQueued) SV_SendUNCWeaponStatQueue(clientNum);
  }
}

/* AUTOBALANCE-20261216 (JF-fixes c4f88602, e0cddbbd): the stock team auto-balance is switched by the
   scr_teambalance dvar (_teams.gsc reads it into level.teambalance and re-reads it every second). A matchmaking
   host left it at 0, so the stock scripts never moved anyone. It is 1 on a matchmaking MP host (not a PIN
   lobby, not Zombies) and in Zombies Grief (zgrief, any session: JF reports a crash with uneven teams). Unlike
   JF's b8397e77 the other hosts keep their own value: the dvar goes back to what it was only when this code had
   changed it (a matchmaking match before a Server Browser one in the same process). */
static bool SV_UNCIsGriefMode()
{
  if (I_stricmp(sv.gametype, (char *)"zgrief") == 0) return true;
  dvar_t *gametype = Dvar_FindVar((char *)"g_gametype");
  return gametype && I_stricmp(Dvar_GetString(gametype), (char *)"zgrief") == 0;
}

static bool SV_UNCMPAutoBalanceWanted()
{
  if (SV_UNCIsGriefMode()) return true;
  if (sSessionModeState & (1 << SESSIONMODE_ZOMBIES)) return false;
  dvar_t *playlist = Dvar_FindVar((char *)"net_matchmaking_playlist");
  dvar_t *dedicatedPlaylist = Dvar_FindVar((char *)"sv_matchmakingPlaylist");
  if (playlist && I_stricmp(Dvar_GetString(playlist), (char *)"zm") == 0) return false;
  if (dedicatedPlaylist && I_stricmp(Dvar_GetString(dedicatedPlaylist), (char *)"zm") == 0) return false;
  dvar_t *pin = Dvar_FindVar((char *)"net_index_pin");   // a private Server Browser lobby is never matchmaking
  if (pin && Dvar_GetString(pin)[0] != '\0') return false;
  return SV_IsUNCMPMatchmakingUI();
}

static bool s_uncAutoBalanceOwned;        // scr_teambalance holds the 1 this code wrote
static char s_uncAutoBalancePrevious[16]; // the value it had before

static void SV_UNCApplyAutoBalance(bool wanted, const char *when)
{
  dvar_t *dvar = Dvar_FindVar((char *)"scr_teambalance");
  if (wanted) {
    if (dvar && Dvar_GetInt(dvar) == 1) return;
    if (!s_uncAutoBalanceOwned) {
      const char *previous = dvar ? Dvar_GetString(dvar) : "";
      int i = 0;
      for (; previous[i] != '\0' && i < (int)sizeof(s_uncAutoBalancePrevious) - 1; ++i)
        s_uncAutoBalancePrevious[i] = previous[i];
      s_uncAutoBalancePrevious[i] = '\0';
      s_uncAutoBalanceOwned = true;
    }
    Dvar_SetFromStringByName((char *)"scr_teambalance", (char *)"1");
    Com_Printf(0, (char *)"[unc-autobalance] scr_teambalance 1 (%s, %s)\n",
               SV_UNCIsGriefMode() ? "grief" : "matchmaking host", when);
    return;
  }
  if (!s_uncAutoBalanceOwned) return;   // the host's own value: left alone
  s_uncAutoBalanceOwned = false;
  Dvar_SetFromStringByName((char *)"scr_teambalance",
                           (char *)(s_uncAutoBalancePrevious[0] ? s_uncAutoBalancePrevious : "0"));
  Com_Printf(0, (char *)"[unc-autobalance] scr_teambalance back to '%s' (%s)\n", s_uncAutoBalancePrevious, when);
}

// G_InitGame, before GScr_LoadScripts: _teams.gsc init() reads the value.
void SV_UNCEnableMPAutoBalance()
{
  SV_UNCApplyAutoBalance(SV_UNCMPAutoBalanceWanted(), "init");
}

// G_RunFrame, once a second: a host migration or a script can clear it during a matchmaking match.
void SV_UNCAutoBalanceTick(int levelTime)
{
  static int s_lastCheck = -1;
  if (s_lastCheck >= 0 && levelTime - s_lastCheck < 1000 && levelTime >= s_lastCheck) return;
  s_lastCheck = levelTime;
  SV_UNCApplyAutoBalance(SV_UNCMPAutoBalanceWanted(), "frame");
}
#endif
