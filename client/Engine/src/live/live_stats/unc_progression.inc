#ifndef BO2_NOT_RETAIL
#define BO2_NOT_RETAIL 1
#endif
#if BO2_NOT_RETAIL && defined(_WIN32) && !defined(T6_NX)
// Only the desktop client sets this while it owns the native stats buffer.
bool g_uncLocalStatsMounted;
bool g_uncLocalStatsMatch;
bool g_uncLocalStatsEarned;
void (*g_uncPersistEarnedStats)();
// NOT RETAIL (2026-12-14): o nivel/prestigio do perfil earned em disco, ligado pelo cliente. O
// userinfo (uncRank) e o placar leem por aqui para nao depender do buffer montado, que pode estar
// zerado quando o userinfo e' montado. Fica nulo no servidor dedicado.
bool (*g_uncEarnedProgress_NotRetail)(int *rank, int *prestige, int *xp);
// NOT RETAIL (2026-12-08): a clan tag em players\t6r_clantag.dat, ligada em
// LUI_T6R_InstallKeyboardHooks (lui_cod_t1_seam_client.cpp). Ler/gravar a tag nao depende
// do perfil montado, que offline pode nem estar carregado quando o Barracks desenha.
bool (*g_uncClanTagRead_NotRetail)(char *out,int size);
void (*g_uncClanTagWrite_NotRetail)(const char *tag);

UNCMPCareer::Summary UNCMPCareer::g_uncLastMatch = {};
bool UNCMPCareer::g_uncLastMatchValid = false;
UNCMPAAR::Board UNCMPAAR::g_board = {};

// NOT RETAIL (2026-12-12): a tabela das doze estatisticas de cada jogador da partida (o cabecalho
// unc_zm_match_stats.h explica o caminho: servidor -> "T unczmstat" -> cliente -> placar do AAR).
UNCZMMatchStats::Table UNCZMMatchStats::g_table = {};

void UNCZMMatchStats::Reset()
{
  for (int player = 0; player < kPlayers; ++player) g_table.players[player].count = 0;
  g_table.logged = 0;
}

// As palavras do GSC mudam de mapa para mapa ("bullets_fired", "total_shots", ...), entao o bloco sai
// da palavra que o nome carrega. "headshot" vem antes de "shot" e "grenade" antes de "kill".
int UNCZMMatchStats::BlockForName(const char *name)
{
  if (name == (const char *)0 || name[0] == '\0') return 0;
  char lower[kNameLength] = {};
  int index = 0;
  for (; name[index] != '\0' && index + 1 < kNameLength; ++index) {
    const char letter = name[index];
    lower[index] = (letter >= 'A' && letter <= 'Z') ? (char)(letter - 'A' + 'a') : letter;
  }
  lower[index] = '\0';
  struct Token {
    const char *text;
    Block block;
  };
  const Token tokens[] = {
      {"headshot", Headshots}, {"grenade", GrenadeKills}, {"revive", Revives}, {"down", Downs},
      {"gib", Gibs},           {"perk", Perks},          {"door", Doors},
      {"distance", Distance},  {"mile", Distance},       {"travel", Distance},
      {"shot", Shots},         {"bullet", Shots},        {"hit", Hits},
      {"death", Deaths},       {"kill", Kills},
  };
  for (const Token &token : tokens) {
    int length = 0;
    while (token.text[length] != '\0') ++length;
    for (int start = 0; lower[start] != '\0'; ++start) {
      int offset = 0;
      while (offset < length && lower[start + offset] == token.text[offset]) ++offset;
      if (offset == length) return token.block;
    }
  }
  return 0;
}

void UNCZMMatchStats::Add(int player, const char *name, int delta)
{
  if (player < 0 || player >= kPlayers || name == (const char *)0 || name[0] == '\0') return;
  Player &row = g_table.players[player];
  for (int index = 0; index < row.count; ++index) {
    if (I_strcmp(row.entries[index].name, (char *)name) != 0) continue;
    const long long next = (long long)row.entries[index].value + delta;
    row.entries[index].value = next <= 0 ? 0 : (next > 0x7fffffff ? 0x7fffffff : (int)next);
    return;
  }
  if (row.count >= kNames) return;
  Entry &entry = row.entries[row.count++];
  int copied = 0;
  for (; name[copied] != '\0' && copied + 1 < kNameLength; ++copied) entry.name[copied] = name[copied];
  entry.name[copied] = '\0';
  entry.value = delta <= 0 ? 0 : (delta > 0x7fffffff ? 0x7fffffff : delta);
  // O nome real de cada estatistica do GSC fica no log uma vez, para conferir o mapeamento.
  if (g_table.logged < 64) {
    ++g_table.logged;
    Com_Printf(0, (char *)"[unc-zm] stat \"%s\" = %d (player %d)\n", name, delta, player);
  }
}

int UNCZMMatchStats::Value(int player, int block)
{
  if (player < 0 || player >= kPlayers || block < Kills || block > BlockCount) return 0;
  const Player &row = g_table.players[player];
  int total = 0;
  for (int index = 0; index < row.count; ++index) {
    if (BlockForName(row.entries[index].name) != block) continue;
    const long long next = (long long)total + row.entries[index].value;
    total = next > 0x7fffffff ? 0x7fffffff : (int)next;
  }
  return total;
}

/* NOT RETAIL (2026-12-06): guarda o placar da partida para a aba SCOREBOARD do AAR.

   Chamada a cada snapshot, logo depois de CG_UpdateMatchScoreboard: as linhas validas do placar do
   cliente (nome, cla, time, patente, pontos e as colunas do jogo) sao copiadas para g_board, porque o
   relatorio abre depois da partida, quando matchScoreBoardData pode ja' ter sido limpo. */
static void LiveStats_CopyUNCAARName(char *to, int size, const char *from)
{
  int index = 0;
  if (from != (const char *)0) {
    for (; index + 1 < size && from[index] != '\0'; ++index) to[index] = from[index];
  }
  to[index] = '\0';
}

void __cdecl LiveStats_CaptureUNCAARScoreboard()
{
  const matchScoreBoardData_t *board = &matchScoreBoardData[0];
  UNCMPAAR::Board captured = {};
  for (int column = 0; column < UNCMPAAR::kColumns; ++column)
    captured.columnTypes[column] = (int)board->scoreboardColumnTypes[column];
  int localClientNum = -1;
  if (cgArray != (cg_t *)0) localClientNum = (int)(cgArray->predictedPlayerState).clientNum;
  int count = board->numClients;
  if (count < 0) count = 0;
  if (count > UNCMPAAR::kMaxRows) count = UNCMPAAR::kMaxRows;
  for (int index = 0; index < count; ++index) {
    const matchClientScoreData_t *from = &board->matchClientScoreData[index];
    UNCMPAAR::Row *row = &captured.rows[index];
    LiveStats_CopyUNCAARName(row->name, (int)sizeof(row->name), from->name);
    LiveStats_CopyUNCAARName(row->clanAbbrev, (int)sizeof(row->clanAbbrev), from->clanAbbrev);
    row->clientNum = (int)from->clientNum;
    row->team = (int)from->team;
    row->rank = from->rank;
    row->prestige = from->prestige;
    row->ping = from->score.ping;
    row->score = from->score.score;
    row->kills = from->score.kills;
    row->deaths = from->score.deaths;
    row->assists = from->score.assists;
    row->headshots = from->score.headshots;
    for (int column = 0; column < UNCMPAAR::kColumns; ++column)
      row->columns[column] = from->score.scoreboardColumns[column];
    row->isSelf = row->clientNum == localClientNum;
  }
  captured.count = count;
  captured.valid = count > 0;
  UNCMPAAR::g_board = captured;
}

// NOT RETAIL (2026-12-05): progression runs in any online or system-link multiplayer session, not
// only in system link. The fork's matchmaking returns to an online lobby (session mode 2), so the
// system-link-only test refused every match played through Find Match: no XP was ever sent back.
static bool LiveStats_UNCMPProgressionSession()
{
  const int modes = (1 << SESSIONMODE_ONLINE) | (1 << SESSIONMODE_SYSTEMLINK);
  return (sSessionModeState & modes) != 0 && (sSessionModeState & (1 << SESSIONMODE_ZOMBIES)) == 0;
}

static bool LiveStats_WriteUNCPlayerStat(uchar *stats, const char *name, uint value)
{
  ddlState_t state = {};
  return DDL_MoveTo(&g_statsPlayerState, &state, 2, name, "StatValue") &&
         DDL_SetUInt(&state, value, stats);
}

static struct {
  UNCRankAward::Id match;
  uint xp;
  bool complete;
} uncMatchReport;

// NOT RETAIL (2026-12-05): estado do award local de XP quando o host nao da' award (as funcoes
// estao junto de LiveStats_AddUNCRankXP, no fim deste bloco). O host-version vem do cliente por
// ponteiro porque o servidor dedicado nao tem essa dependencia.
extern "C" { unsigned (*g_uncNetHostVersion_NotRetail)() = 0; }

static UNCRankAward::Id uncLocalRankMatch;
static unsigned uncLocalRankSequence;
static int uncLocalRankScore;
// NOT RETAIL (2026-12-15): slot do jogador local da partida atual; quando muda, o primeiro placar
// vira baseline (nao credita) para nunca transformar o placar de outro slot em XP.
static int uncLocalRankLocalNum = -1;
static bool uncLocalRankReportDone;
static bool uncServerRankAwardSeen;  // o host ja' mandou award nesta partida

// NOT RETAIL (2026-12-06): o ultimo placar que o host mandou para o jogador local, guardado para o
// placar/carreira do AAR quando o host nao manda `T unccareer` (build antiga).
struct UNCLocalCareerState {
  int score, kills, deaths, assists, headshots, team, teamScore, opponentScore;
  bool valid;
};
static UNCLocalCareerState uncLocalCareer;
static bool uncCareerFromServer;  // o host mandou `T unccareer` nesta partida

static unsigned LiveStats_UNCCareerCounter(int value)
{
  if (value <= 0) return 0;
  return value > 65535 ? 65535u : (unsigned)value;
}

static void LiveStats_AddUNCCareerValue(ddlState_t &state, uchar *stats, unsigned delta)
{
  if (!delta || !state.member || state.member->arraySize != 1) return;
  const bool isSigned = state.member->type == DDL_INT_TYPE;
  if (!isSigned && state.member->type != DDL_UINT_TYPE) return;
  const int bits = state.member->size - (isSigned ? 1 : 0);
  if (bits < 1 || bits > 32) return;
  const unsigned limit = bits == 32 ? ~0u : (1u << bits) - 1;
  if (isSigned) {
    const int current = DDL_GetInt(&state, stats);
    DDL_SetInt(&state, static_cast<int>(UNCZombieStats::Accumulate(current > 0 ? current : 0, delta, limit)), stats);
  } else {
    DDL_SetUInt(&state, UNCZombieStats::Accumulate(DDL_GetUInt(&state, stats), delta, limit), stats);
  }
}

// NOT RETAIL (2026-12-06): "K/D LAST 5 GAMES" no AAR.
//
// The ring reads `gameHistory.PUBLICMATCH.matchHistory`: for the current index and the four before
// it, `startingTime` (the slot is skipped while it is 0), `kills` and `deaths`
// (AfterActionReportMenu.luadec, GetKDGraphWidget). Retail fills the ring on the server, which
// initializes and finalizes one slot per match; a host of another build never writes the client's,
// so every slot stayed 0 and the graph was empty. The client writes the slot it just finished here,
// with the same keys LiveStats_GameHistory_InitializeMatchHistory / _FinishMatch use, before the
// career counters are persisted.
static void LiveStats_WriteUNCMatchHistory(const UNCMPCareer::Summary &summary)
{
  uchar *stats = controllerNetworkData[0].playerStats.statsBuffer;
  ddlState_t history = {}, indexState = {}, array = {}, entry = {}, field = {};
  if (!stats || !DDL_MoveTo(&g_statsRootState, &history, 2, "gameHistory", "PUBLICMATCH") ||
      !DDL_MoveTo(&history, &indexState, 1, "currentMatchHistoryIndex") ||
      !DDL_MoveTo(&history, &array, 1, "matchHistory") ||
      !array.member || array.member->arraySize == 0) {
    Com_Printf(0, (char *)"[unc-aar-history] not written: no PUBLICMATCH history in the stats buffer\n");
    return;
  }
  const uint index = (DDL_GetUInt(&indexState, stats) + 1) % (uint)array.member->arraySize;
  if (!DDL_SetUInt(&indexState, index, stats)) return;
  if (!DDL_MoveToIndex(&array, &entry, (int)index)) return;
  const uint now = LiveStorage_GetUTC();
  const struct { const char *name; uint value; } fields[] = {
      {"startingTime", now}, {"endingTime", now}, {"gameType", summary.mode},
      {"score", summary.score}, {"kills", summary.kills}, {"deaths", summary.deaths},
      {"scoreboardPosition", 0}, {"quitType", 0}, {"forgiven", 0},
  };
  bool written = true;
  for (const auto &f : fields) {
    written = DDL_MoveTo(&entry, &field, 1, f.name) && DDL_SetUInt(&field, f.value, stats) && written;
  }
  if (DDL_MoveTo(&entry, &field, 1, "teamScoreRatio")) {
    written = DDL_SetFloat(&field, 0.0f, stats) && written;
  }
  Com_Printf(0, (char *)"[unc-aar-history] %s slot %u of %d: mode %u score %u kills %u deaths %u\n",
             written ? "written" : "partial", index, array.member->arraySize, summary.mode,
             summary.score, summary.kills, summary.deaths);
}

void LiveStats_CommitUNCMPCareer(UNCRankAward::Id match, const UNCMPCareer::Summary &summary)
{
  if (!match || !UNCMPCareer::IsValid(summary) ||
      !g_uncLocalStatsMatch || !g_uncLocalStatsMounted || !g_uncLocalStatsEarned ||
      !LiveStats_UNCMPProgressionSession() ||
      (sGameModeState & (1 << GAMEMODE_LEAGUE_MATCH)) ||
      !clientConnections || clientConnections[0].hostCompromised ||
      summary.mode >= static_cast<unsigned>(s_gameTypesTable.numGameTypes)) return;
  static UNCRankAward::Id recent[32];
  static unsigned next;
  for (const auto &known : recent) if (known == match) return;
  char *mode = LiveStats_GetGameTypeName(summary.mode);
  if (!mode || !*mode) return;
  recent[next++ % (sizeof(recent) / sizeof(recent[0]))] = match;
  UNCMPCareer::g_uncLastMatch = summary;
  UNCMPCareer::g_uncLastMatchValid = true;
  // NOT RETAIL (2026-12-06): the AAR's K/D ring reads the same match history the stock server
  // writes; record this match before the counters are persisted.
  LiveStats_WriteUNCMatchHistory(summary);
  uchar *stats = controllerNetworkData[0].playerStats.statsBuffer;
  const struct { const char *name; unsigned delta; } counters[] = {
      {"score", summary.score}, {"CAREER_SCORE", summary.score}, {"kills", summary.kills},
      {"deaths", summary.deaths}, {"assists", summary.assists}, {"headshots", summary.headshots},
      {"wins", summary.outcome == UNCMPCareer::Win}, {"losses", summary.outcome == UNCMPCareer::Loss},
      {"ties", summary.outcome == UNCMPCareer::Tie},
  };
  for (const auto &counter : counters) {
    if (!counter.delta) continue;
    ddlState_t state = {};
    if (DDL_MoveTo(&g_statsPlayerState, &state, 2, counter.name, "StatValue"))
      LiveStats_AddUNCCareerValue(state, stats, counter.delta);
    if (I_stricmp((char *)counter.name, (char *)"CAREER_SCORE") &&
        DDL_MoveTo(&g_statsGametypeState, &state, 3, mode, counter.name, "StatValue"))
      LiveStats_AddUNCCareerValue(state, stats, counter.delta);
  }
  if (g_uncPersistEarnedStats) g_uncPersistEarnedStats();
}

void __cdecl LiveStats_CompleteUNCMatchReport(UNCRankAward::Id match)
{
  if (!match || !g_uncLocalStatsMatch || !g_uncLocalStatsMounted || !g_uncLocalStatsEarned ||
      (uncMatchReport.match == match && uncMatchReport.complete)) return;

  uchar *const stats = controllerNetworkData[0].playerStats.statsBuffer;
  ddlState_t report = {}, earned = {}, bonus = {}, misc = {}, valid = {}, popup = {};
  if (!DDL_Lookup_MoveTo(&g_statsRootState, "AfterActionReportStats", &report) ||
      !DDL_Lookup_MoveTo(&report, "xpEarned", &earned) ||
      !DDL_Lookup_MoveTo(&report, "matchBonus", &bonus) ||
      !DDL_Lookup_MoveTo(&report, "miscBonus", &misc) ||
      !DDL_Lookup_MoveTo(&report, "valid", &valid) ||
      !DDL_Lookup_MoveTo(&report, "lobbyPopup", &popup)) return;

  const uint xp = uncMatchReport.match == match ? uncMatchReport.xp : 0;
  // The stock Lua summary subtracts the stable XP baseline from current XP.
  // A migration reconnect can refresh that buffer midway through this match.
  if (!s_stableStatsBufferInitialized[0]) LiveStats_MakeStableStatsBuffer(CONTROLLER_INDEX_0);
  const uint currentXP = LiveStats_GetIntPlayerStatFromBuffer((char *)"RANKXP", stats);
  uchar *const stable = controllerNetworkData[0].stableStatsBuffer.statsBuffer;
  if (currentXP < xp || !LiveStats_WriteUNCPlayerStat(stable, "RANKXP", currentXP - xp) ||
      !LiveStats_WriteUNCPlayerStat(stable, "RANK", CL_GetRankForXp(currentXP - xp))) return;
  // NOT RETAIL (2026-12-06): o AAR imprime headshots junto do placar; um host antigo nao manda o
  // campo, entao o placar local preenche.
  ddlState_t headShots = {};
  if (uncLocalCareer.valid && DDL_Lookup_MoveTo(&report, "headShots", &headShots))
    DDL_SetUInt(&headShots, LiveStats_UNCCareerCounter(uncLocalCareer.headshots), stats);
  // The accepted rank gains already include any bonuses actually credited.
  if (DDL_SetUInt(&earned, xp, stats) && DDL_SetUInt(&bonus, 0, stats) &&
      DDL_SetUInt(&misc, 0, stats) && DDL_SetUInt(&valid, 1, stats) &&
      DDL_WriteStringValueInternal(&popup, popup.absoluteOffset, (char *)"summary", stats)) {
    uncMatchReport = {match, xp, true};
  }
}

extern "C" bool __cdecl LiveStats_UNCPrestige(bool apply)
{
  if (!g_uncLocalStatsMounted || !g_uncLocalStatsEarned || !s_rankData.isValid ||
      (sSessionModeState & (1 << SESSIONMODE_ZOMBIES)) ||
      clientUIActives[0].connectionState >= CA_CONNECTING) return false;
  const int maxXP = CL_GetMaxXP();
  const int maxPrestige = CL_GetMaxPrestige() - 1;
  uchar *stats = controllerNetworkData[0].playerStats.statsBuffer;
  const uint xp = LiveStats_GetIntPlayerStatFromBuffer((char *)"RANKXP", stats);
  const uint prestige = LiveStats_GetIntPlayerStatFromBuffer((char *)"PLEVEL", stats);
  if (maxXP <= 0 || xp < (uint)maxXP || maxPrestige <= 0 || prestige >= (uint)maxPrestige) return false;
  if (!apply) return true;

  if (!LiveStats_WriteUNCPlayerStat(stats, "PLEVEL", prestige + 1)) return false;
  LiveStats_WriteUNCPlayerStat(stats, "RANKXP", 0);
  LiveStats_WriteUNCPlayerStat(stats, "RANK", 0);
  LiveStats_WriteUNCPlayerStat(stats, "MINXP", 0);
  LiveStats_WriteUNCPlayerStat(stats, "MAXXP", s_rankData.maxxp[0]);
  for (int item = 0; item < 256; ++item) {
    const itemInfo_t &info = s_unlockableItems.itemTable[item];
    if (info.isValid && !info.isNullItem) BG_UnlockablesSetItemPurchased(CONTROLLER_INDEX_0, item, false);
  }
  for (int slot = 0; slot < 20; ++slot) {
    ddlState_t tokenState = {};
    if (LiveStats_MoveToUnlockPath(&tokenState, slot)) DDL_SetUInt(&tokenState, 0, stats);
  }
  UNC_TokenRankSave(0);   // NOT RETAIL: o prestigio zera tokens e o marcador de credito junto
  LiveStats_PrestigeResetChallenges(CONTROLLER_INDEX_0);
  LiveStats_ClearCustomClassWarning(CONTROLLER_INDEX_0);
  if (prestige == 0) Live_GiveAchievement((char *)"MP_MISC_2");
  return true;
}

/* NOT RETAIL (2026-12-11): unlock tokens ("tokens" do Create a Class).

   O ganho sempre existiu na subida de nivel, mas so' para os niveis atravessados **naquele award**.
   Quem subiu antes de o award local existir (ou teve o perfil alterado) nunca recebeu os tokens
   daqueles niveis e ficava sem token nenhum no Create a Class. O gasto nao e' distinguivel do ganho
   dentro dos 20 contadores (comprar item diminui o contador), entao o que se guarda e' **ate' que
   rank os tokens ja' foram creditados**, num arquivo pequeno ao lado do perfil:
   `%LOCALAPPDATA%\UNC-BO2\<mp|zm>-tokens-v1.dat`. Na montagem do perfil o credito e' refeito de
   `marker` ate' o rank atual; a subida de nivel em partida credita o mesmo trecho e avanca o marker,
   entao nao ha' credito duplicado e um token gasto nao volta. O prestigio zera tokens e marker. */
static int s_uncTokenRank = -1;
static bool UNC_TokenRankSave(int rank);

extern "C" __declspec(dllimport) unsigned long __stdcall GetEnvironmentVariableA(const char *, char *,
                                                                                 unsigned long);

// Win32 e nao stdio: o CRT do engine nao tem o fopen do cliente, entao o arquivo nunca era gravado e
// cada abertura creditava os mesmos niveis. Dois lugares, nesta ordem: %LOCALAPPDATA%\UNC-BO2 (ao
// lado do perfil earned) e, se esse nao aceitar a gravacao, <instalacao>\players (a pasta dos
// outros t6r_). A leitura pega o MAIOR dos dois, entao um arquivo velho em um deles nao reabre o
// credito que o outro ja' registrou.
static void UNC_TokenRankPathAt(char *path, int size, const char *base, const char *tail)
{
  const char *mode = (sSessionModeState & (1 << SESSIONMODE_ZOMBIES)) ? "zm" : "mp";

  path[0] = 0;
  if (base == 0 || *base == 0 || size < 64) return;
  _snprintf(path, (uint)(size - 1), (char *)"%s%s%s-tokens-v1.dat", base, tail, mode);
  path[size - 1] = 0;
}

static void UNC_TokenRankPathLocal(char *path, int size)
{
  char base[700];
  unsigned long got = GetEnvironmentVariableA("LOCALAPPDATA", base, (unsigned long)sizeof(base));

  if (got == 0 || got >= (unsigned long)sizeof(base) || base[0] == 0) { path[0] = 0; return; }
  UNC_TokenRankPathAt(path, size, base, (char *)"\\UNC-BO2\\");
}

static void UNC_TokenRankPathInstall(char *path, int size)
{
  UNC_TokenRankPathAt(path, size, Sys_DefaultInstallPath(), (char *)"\\players\\");
}

// -1: sem arquivo ou valor fora da faixa.
static int UNC_TokenRankRead(const char *path)
{
  HANDLE file;
  int value = 0;
  DWORD got = 0;

  if (path[0] == 0) return -1;
  file = CreateFileA((LPCSTR__alt1)path, 0x80000000u, 1, (LPSECURITY_ATTRIBUTES__alt1)0x0, 3, 0, (HANDLE)0x0);
  if (file == (HANDLE)-1) return -1;
  if (!ReadFile(file, &value, (DWORD)sizeof(value), &got, (LPOVERLAPPED__alt1)0x0) || got != sizeof(value)) value = -1;
  CloseHandle(file);
  if (value < 0 || value >= 96) return -1;
  return value;
}

static bool UNC_TokenRankWrite(const char *path, int rank)
{
  char dir[900];
  HANDLE file;
  DWORD wrote = 0;
  const uchar *slash;
  int keep;
  int i;

  if (path[0] == 0) return false;
  slash = strrchr((uchar *)path, (uchar)'\\');
  keep = slash != 0 ? (int)(slash - (const uchar *)path) : 0;
  if (keep <= 0 || keep >= (int)sizeof(dir)) return false;
  for (i = 0; i < keep; ++i) dir[i] = path[i];
  dir[keep] = 0;
  CreateDirectoryA((LPCSTR__alt1)dir, (LPSECURITY_ATTRIBUTES__alt1)0x0);
  file = CreateFileA((LPCSTR__alt1)path, 0x40000000u, 0, (LPSECURITY_ATTRIBUTES__alt1)0x0, 2, 0x80, (HANDLE)0x0);
  if (file == (HANDLE)-1) {
    Com_PrintError(0, (char *)"[unc-tokens] could not write %s (error %u)\n", path, (unsigned)GetLastError());
    return false;
  }
  if (!WriteFile(file, &rank, (DWORD)sizeof(rank), &wrote, (LPOVERLAPPED__alt1)0x0) || wrote != sizeof(rank)) {
    CloseHandle(file);
    Com_PrintError(0, (char *)"[unc-tokens] could not write all of %s\n", path);
    return false;
  }
  CloseHandle(file);
  return true;
}

static int UNC_TokenRankLoad(void)
{
  char path[900];
  int value;

  if (s_uncTokenRank >= 0) return s_uncTokenRank;
  s_uncTokenRank = 0;
  UNC_TokenRankPathLocal(path, (int)sizeof(path));
  value = UNC_TokenRankRead(path);
  if (value > s_uncTokenRank) s_uncTokenRank = value;
  UNC_TokenRankPathInstall(path, (int)sizeof(path));
  value = UNC_TokenRankRead(path);
  if (value > s_uncTokenRank) s_uncTokenRank = value;
  return s_uncTokenRank;
}

// O credito so' vale se o marcador ficar gravado: sem ele a proxima abertura pagaria os mesmos
// niveis de novo, e o jogador ganharia tokens repetidos. Os dois lugares sao tentados; o log diz
// quando nenhum aceitou.
static bool UNC_TokenRankSave(int rank)
{
  char path[900];

  if (rank < 0) rank = 0;
  UNC_TokenRankPathLocal(path, (int)sizeof(path));
  if (!UNC_TokenRankWrite(path, rank)) {
    UNC_TokenRankPathInstall(path, (int)sizeof(path));
    if (!UNC_TokenRankWrite(path, rank)) {
      Com_PrintError(0, (char *)"[unc-tokens] the marker was not saved anywhere; the credit is held back\n");
      return false;
    }
  }
  s_uncTokenRank = rank;
  return true;
}

// Os tokens dos ranks em (oldRank, newRank] entram nos contadores do perfil montado, e o marker
// avanca para newRank. Sem perfil montado ou sem a tabela de ranks, nada acontece. Se o marcador
// nao gravar, o que esta chamada somou volta (-1) e nada e' pago, para nao creditar duas vezes.
static int UNC_AddUnlockTokensForRanks(int oldRank, int newRank)
{
  uchar *stats;
  int added = 0;

  if (!s_rankData.isValid || newRank <= oldRank || !g_uncLocalStatsMounted || !g_uncLocalStatsEarned) return 0;
  stats = controllerNetworkData[0].playerStats.statsBuffer;
  for (int row = 0; row <= s_rankData.topRow && row < 96; ++row) {
    const int rank = s_rankData.rankId[row];
    if (rank <= oldRank || rank > newRank) continue;
    for (int slot = 0; slot < 20; ++slot) {
      const unsigned tokens = s_rankData.unlocks[row][slot];
      ddlState_t tokenState = {};
      if (tokens && LiveStats_MoveToUnlockPath(&tokenState, slot)) {
        DDL_SetUInt(&tokenState, DDL_GetUInt(&tokenState, stats) + tokens, stats);
        added += tokens;
      }
    }
  }
  // NOT RETAIL (2026-12-12): grava o perfil antes do marcador. Antes o marcador avancava e o
  // credito ficava so' na memoria; quando o perfil nao era salvo, os tokens sumiam e o marcador
  // impedia o credito de novo (contador sempre em zero).
  if (added > 0 && g_uncPersistEarnedStats) g_uncPersistEarnedStats();
  if (newRank > UNC_TokenRankLoad() && !UNC_TokenRankSave(newRank)) {
    for (int row = 0; row <= s_rankData.topRow && row < 96; ++row) {
      const int rank = s_rankData.rankId[row];
      if (rank <= oldRank || rank > newRank) continue;
      for (int slot = 0; slot < 20; ++slot) {
        const unsigned tokens = s_rankData.unlocks[row][slot];
        ddlState_t tokenState = {};
        if (tokens && LiveStats_MoveToUnlockPath(&tokenState, slot)) {
          const unsigned now = DDL_GetUInt(&tokenState, stats);
          DDL_SetUInt(&tokenState, now > tokens ? now - tokens : 0, stats);
        }
      }
    }
    if (added > 0 && g_uncPersistEarnedStats) g_uncPersistEarnedStats();
    if (added > 0)
      Com_PrintError(0, (char *)"[unc-tokens] ranks %d..%d: %d token(s) NOT credited (no marker)\n", oldRank + 1,
                     newRank, added);
    return -1;
  }
  if (added > 0) Com_Printf(0, (char *)"[unc-tokens] ranks %d..%d: +%d unlock token(s)\n",
                            oldRank + 1, newRank, added);
  return added;
}

// Chamado quando o perfil earned e' montado (menus e inicio de partida): credita os tokens dos
// niveis que o arquivo do marker ainda nao cobria. A partida continua creditando na subida.
extern "C" void LiveStats_UNCReconcileUnlockTokens(void)
{
  // NOT RETAIL (2026-12-13): uma linha por chamada mostra por que o credito nao aconteceu (perfil
  // nao montado, tabela de rank ausente, marcador ja' no nivel ou nada a creditar).
  if (!g_uncLocalStatsMounted || !g_uncLocalStatsEarned || !s_rankData.isValid) {
    Com_Printf(0, (char *)"[unc-tokens] reconcile: mounted %d, earned %d, rank table %d, marker %d\n",
               (int)g_uncLocalStatsMounted, (int)g_uncLocalStatsEarned, (int)s_rankData.isValid,
               UNC_TokenRankLoad());
    return;
  }
  if (sSessionModeState & (1 << SESSIONMODE_ZOMBIES)) return;
  uchar *stats = controllerNetworkData[0].playerStats.statsBuffer;
  /* NOT RETAIL (2026-12-12): o perfil earned pode guardar o nivel em RANK e o RANKXP zerado (o
     Barracks mostra nivel 8 e todo lugar que calcula o nivel pelo XP mostra nivel 1). Quando o
     RANK aponta um nivel acima do XP, o XP sobe para o piso daquele nivel na tabela de ranks. */
  const int rankStat = (int)LiveStats_GetIntPlayerStatFromBuffer((char *)"RANK", stats);
  const int xpStored = (int)LiveStats_GetIntPlayerStatFromBuffer((char *)"RANKXP", stats);
  int rank = CL_GetRankForXp(xpStored);
  if (rankStat > rank && rankStat < 96) {
    int floorXp = 0;
    for (int row = 0; row <= s_rankData.topRow && row < 96; ++row) {
      if (s_rankData.rankId[row] == rankStat) {
        floorXp = s_rankData.minxp[row];
        break;
      }
    }
    if (floorXp > xpStored && LiveStats_WriteUNCPlayerStat(stats, "RANKXP", (uint)floorXp)) {
      Com_Printf(0, (char *)"[unc-tokens] RANKXP was %d with RANK %d: RANKXP set to %d\n", xpStored,
                 rankStat, floorXp);
      rank = CL_GetRankForXp(floorXp);
    }
  }
  // O nivel mudou (ou foi corrigido): publica pelo userinfo, senao placar e menus mostram o nivel
  // stock (1) ate' a proxima subida de nivel.
  g_dvar_modifiedFlags |= 2;
  int granted = UNC_TokenRankLoad();
  // NOT RETAIL (2026-12-12): marcador acima do rank = perfil recriado ou credito que nao gravou.
  // Os tokens desses niveis nao estao no perfil, entao o credito recomeca do zero.
  if (granted > rank) {
    Com_Printf(0, (char *)"[unc-tokens] marker %d is above rank %d: crediting from the first level\n",
               granted, rank);
    // NOT RETAIL (2026-12-16, JF-fixes c1a2749b): the saved marker goes back to zero too. Only the
    // local value was cleared before: the credit below added the tokens, but its save compares
    // newRank > the old marker (false), so the file stayed above the rank and every reconcile (each
    // menu read) paid the same levels again, and the token count kept climbing.
    if (!UNC_TokenRankSave(0)) return;
    granted = 0;
  }
  // NOT RETAIL (2026-12-13): a linha traz o que o credito leu. O perfil earned e' montado antes de o
  // jogo carregar o RANKXP (a montagem via RANKXP 0 e rank 1), entao o numero aqui diz em que
  // momento o credito viu o nivel de verdade.
  int counters = 0;
  for (int slot = 0; slot < 20; ++slot) {
    ddlState_t tokenState = {};
    if (LiveStats_MoveToUnlockPath(&tokenState, slot)) counters += (int)DDL_GetUInt(&tokenState, stats);
  }
  Com_Printf(0, (char *)"[unc-tokens] reconcile: RANK %d, RANKXP %d, rank %d, marker %d, counters %d\n",
             rankStat, xpStored, rank, granted, counters);
  if (rank <= granted) return;
  Com_Printf(0, (char *)"[unc-tokens] marker %d, rank %d: crediting the missing levels\n", granted, rank);
  UNC_AddUnlockTokensForRanks(granted, rank);
}

static uint LiveStats_UNCCreditRankXP(uchar *stats, uint amount);

void __cdecl LiveStats_AddUNCRankXP(ControllerIndex_t controller,
                                     const UNCRankAward::Stamp &award, int amount)
{
  /* NOT RETAIL (2026-12-05): qualquer award que nao veio do award local e' do host. A partir do
     primeiro deles nesta partida o award local nao credita mais nada, entao um host que premia
     (mesmo sem anunciar a versao, como uma build anterior a do uncVer) nunca recebe XP dobrado. */
  if (!(award.match == uncLocalRankMatch)) uncServerRankAwardSeen = true;
  if (controller != CONTROLLER_INDEX_0 || !g_uncLocalStatsMatch ||
      !g_uncLocalStatsMounted || !g_uncLocalStatsEarned || !s_rankData.isValid || amount <= 0 ||
      !LiveStats_UNCMPProgressionSession() ||
      clientUIActives[0].connectionState < CA_PRIMED || clientConnections[0].hostCompromised) return;

  static UNCRankAward::Cursor cursor;
  if (!cursor.Accepts(award)) return;
  uchar *stats = controllerNetworkData[0].playerStats.statsBuffer;
  const uint oldXP = LiveStats_GetIntPlayerStatFromBuffer((char *)"RANKXP", stats);
  const int maxXP = CL_GetMaxXP();
  if (maxXP <= 0 || oldXP >= (uint)maxXP) return;
  const bool firstReportAward = !(uncMatchReport.match == award.match);
  if (firstReportAward) LiveStats_MakeStableStatsBuffer(controller);
  const uint gain = LiveStats_UNCCreditRankXP(stats, (uint)amount);
  if (gain == 0) return;
  cursor.Commit(award);
  // NOT RETAIL (2026-12-05): one line per accepted award. A kill that awards XP and a kill that does
  // not are told apart here, next to the client's own CL_CheckTimeout diagnostic.
  Com_Printf(0, (char *)"[unc-award] xp %u amount %d match %u:%u seq %u\n", oldXP + gain, amount,
             award.match.low, award.match.high, award.sequence);

  if (firstReportAward) uncMatchReport = {award.match, 0, false};
  uncMatchReport.xp += gain;
}

/* NOT RETAIL (2026-12-16): RANKXP plus amount (capped at the top rank) in the earned profile, and what a level-up
   brings: RANK, MINXP/MAXXP, the MP_MISC_1 achievement and the unlock tokens of every level crossed. Returns the XP
   added (0 when nothing was written). The host's awards (LiveStats_AddUNCRankXP) and the reward XP of a challenge
   the client completes (LiveStats_AddUNCWeaponStat) go through it. */
static uint LiveStats_UNCCreditRankXP(uchar *stats, uint amount)
{
  const uint oldXP = LiveStats_GetIntPlayerStatFromBuffer((char *)"RANKXP", stats);
  const int maxXP = CL_GetMaxXP();
  if (amount == 0 || maxXP <= 0 || oldXP >= (uint)maxXP) return 0;
  const uint gain = amount > (uint)maxXP - oldXP ? (uint)maxXP - oldXP : amount;
  const uint newXP = oldXP + gain;
  if (!LiveStats_WriteUNCPlayerStat(stats, "RANKXP", newXP)) return 0;

  const int oldRank = CL_GetRankForXp(oldXP);
  const int newRank = CL_GetRankForXp(newXP);
  if (newRank <= oldRank) return gain;

  g_dvar_modifiedFlags |= 2; // Publish the new displayed level through normal userinfo updates.
  LiveStats_WriteUNCPlayerStat(stats, "RANK", newRank);
  if (oldRank < 9 && newRank >= 9) Live_GiveAchievement((char *)"MP_MISC_1");
  for (int row = 0; row <= s_rankData.topRow && row < 96; ++row) {
    if (s_rankData.rankId[row] != newRank) continue;
    LiveStats_WriteUNCPlayerStat(stats, "MINXP", s_rankData.minxp[row]);
    LiveStats_WriteUNCPlayerStat(stats, "MAXXP", s_rankData.maxxp[row]);
    break;
  }
  // Os tokens de todos os niveis atravessados, com o marcador do credito avancado junto
  // (o credito na montagem do perfil usa o mesmo marcador, entao nada e' pago duas vezes).
  UNC_AddUnlockTokensForRanks(oldRank, newRank);
  return gain;
}

/* WEAPONLEVELS-20261216 (NOT RETAIL): weapon XP from the host (`T uncgunxp <item> <xp>`, g_scr_main.cpp), added
   to ItemStats.<item>.xp of the earned profile, the stat retail's weapon levels and attachment locks read. Capped
   at the weapon's top level (the last of its gun level rows), as retail's SetStatAddValueToChallengeMax. The same
   gates as rank XP: earned profile mounted, an MP progression session, a host that isn't compromised. */
void __cdecl LiveStats_AddUNCGunXP(ControllerIndex_t controller, int item, int amount)
{
  if (controller != CONTROLLER_INDEX_0 || !g_uncLocalStatsMatch || !g_uncLocalStatsMounted ||
      !g_uncLocalStatsEarned || amount <= 0 || amount > 100000 || !LiveStats_UNCMPProgressionSession() ||
      clientUIActives[0].connectionState < CA_PRIMED || clientConnections[0].hostCompromised) return;
  itemInfo_t *info = BG_UnlockablesGetItemInfo(item);
  if (info == (itemInfo_t *)0 || info->firstGunLevelRow == (gunLevelRow_t *)0) return;
  const gunLevelRow_t *row = info->firstGunLevelRow;
  uint cap = 0;
  int levels = 0;
  for (; row->itemIndex == (uchar)item && levels < 64; ++row, ++levels) {
    if (row->targetXP > cap) cap = row->targetXP;
  }
  if (cap == 0) return;
  uchar *stats = controllerNetworkData[0].playerStats.statsBuffer;
  ddlState_t state = {};
  if (!DDL_MoveTo(&g_statsRootState, &state, 3, "ItemStats", va("%d", item), "xp") ||
      !DDL_IsStateReadyForIO(&state)) return;
  const uint oldXP = DDL_ReadUIntValueInternal(&state, state.absoluteOffset, stats);
  if (oldXP >= cap) return;
  const uint newXP = oldXP + (uint)amount > cap ? cap : oldXP + (uint)amount;
  if (!DDL_SetUInt(&state, newXP, stats)) return;
  // The menus' row (t6mp 00949390): the first whose targetXP is above the XP, else the last one.
  for (row = info->firstGunLevelRow; row->itemIndex == (uchar)item && row->targetXP <= newXP; ++row) {}
  if (row->itemIndex != (uchar)item) --row;
  Com_Printf(0, (char *)"[unc-award] gun item %d xp %u (+%d) row rank %d of %d rows\n", item, newXP, amount,
             (int)row->rankID, levels);
}

/* CAMOCHALLENGES-20261216 (NOT RETAIL): the weapon, group and attachment challenges (camos, Gold, Diamond, weapon
   mastery, attachment challenges) on the player's own earned profile. The host reports each weapon stat its scripts
   count (`T uncwstat`, script_gscr_weapon.cpp) and this client runs retail's rules on its profile, so the host
   never holds or writes the player's progress, like rank XP and weapon XP. The rules are the server's
   GScr_AddWeaponStatInternal (t6mp 005c2260) and what it calls -- GScr_AddWeaponStatMoreInternal 005c1c50,
   GScr_AddGroupStatInternal 005c18b0, GScr_AddAttachmentStatInternal 005c1640, GScr_AddSpecialWeaponStatInternal
   005c1f60, GScr_CallChallengeCallback 005beac0, GScr_AddChallengeStat 005be970, GScr_CheckWeaponMastery 005bff00,
   CheckPrerequisiteChallengeComplete 005be640, IsChallengeCompleted 005be7a0 -- reading and writing this buffer
   in place of the host's copy, with this player's own rank and prestige (the host's copy has neither in UNC).
   Differences: the wildcard (bonus card) stats and the player and gametype challenge stats a completed row may add
   are counted (statValue) without their own challenge checks; the reward XP of a completed challenge goes through
   the same credit as the host's awards (LiveStats_UNCCreditRankXP), unscaled. A completed challenge shows the
   stock in-game popup (the luinotifyevent of codecallback_challengecomplete, cl_ui_client.cpp). */
extern "C" void CL_UNCChallengeComplete_NotRetail(int controller, const int *data, int count);
namespace UNCWeaponChallenges {
struct Context {
  uchar *stats;
  int rank;
  int pLevel;
  int controller;
  bool challenges;
  int depth;
  int completed;
  uint rewardXP;
};

// GScr_AddStatFromState for the integer stat types (byte, short, uint: unsigned; int: signed); false for any other
// type or a non-leaf member. The old and new values are what retail compares with the challenge rows. Like retail's
// statAddValue_t.varType, type is DDL_UINT_TYPE (2) for byte, short and uint and DDL_INT_TYPE (3) for int:
// CheckChallengeForStatValue looks for completed rows only for those two, and challengeValue is a short.
static bool AddValue(Context &c, ddlState_t &state, int add, uint &oldValue, uint &newValue, int &type)
{
  if (state.member == (ddlMemberDef_t *)0 || !DDL_IsStateReadyForIO(&state) ||
      (state.member->arraySize > 1 && state.arrayIndex == -1)) return false;
  type = state.member->type;
  if (type < 0 || type > 3) return false;
  if (type != 3) type = 2;
  if (type == 3) {
    const int current = DDL_GetInt(&state, c.stats);
    oldValue = (uint)current;
    newValue = (uint)(current + add);
    return DDL_SetInt(&state, current + add, c.stats) != 0;
  }
  oldValue = DDL_GetUInt(&state, c.stats);
  newValue = oldValue + (uint)add;
  return DDL_SetUInt(&state, newValue, c.stats) != 0;
}

static bool Unlocked(const Context &c, const challengeTableRow_t *row)
{
  return row != (challengeTableRow_t *)0 &&
         ((int)row->unlockPLevel < c.pLevel || ((int)row->unlockPLevel == c.pLevel && (int)row->unlockLevel <= c.rank));
}

static challengeTableRow_t *NextCompleted(const Context &c, challengeTableRow_t *row, uint oldValue, uint newValue,
                                          int index)
{
  return FindNextCompletedChallenge(row, row->statNameHash, (int)oldValue, (int)newValue, c.rank, c.pLevel, index);
}

// CheckPrerequisiteChallengeComplete (005be640): the prerequisite row's stat for this index, by the row's type.
static bool PrerequisiteComplete(Context &c, int index, challengeTableRow_t *row)
{
  const ushort prerequisite = row->prerequisite;
  if (prerequisite == 0 || prerequisite >= 0x400) return true;
  const short at = s_challengeTableInfo.challengeRowIndices[prerequisite];
  if (at == -1) return true;
  challengeTableRow_t *required = s_challengeTableInfo.challengeTable + at;
  char *statName = CL_GetChallengeStatName(required, index);
  if (statName == (char *)0 || statName[0] == '\0') return true;
  char *leaf = required->isLifeTime ? (char *)"statValue" : (char *)"challengeValue";
  ddlState_t state = {};
  int found = 0;
  switch (row->type) {
  case 0: found = LiveStats_MoveToPlayerStatPath(&state, statName, leaf); break;
  case 1: found = LiveStats_MoveToWeaponStatPath(&state, index, statName, leaf); break;
  case 2: found = LiveStats_MoveToCurrentGameTypeStatPath(&state, statName, leaf, false); break;
  case 3: found = LiveStats_MoveToGroupStatPath(&state, index, statName, leaf); break;
  case 4: found = LiveStats_MoveToAttachmentStatPath(&state, index, statName, leaf); break;
  default: return true;
  }
  return found == 0 || !DDL_IsStateReadyForIO(&state) || DDL_GetUInt(&state, c.stats) >= required->maxVal;
}

// IsChallengeCompleted (005be7a0): no row left above the stored value. Expert rows never complete.
static bool Completed(Context &c, ddlState_t &state, challengeTableRow_t *row, int index)
{
  if (row->isExpert) return false;
  const uint value = DDL_IsStateReadyForIO(&state) ? DDL_GetUInt(&state, c.stats) : 0;
  return FindNextCompletedChallenge(row, row->statNameHash, (int)value, 0x7fffffff, c.rank, c.pLevel, index) ==
         (challengeTableRow_t *)0;
}

static int WeaponStat(Context &c, int item, char *statNameInput, int hash, int value, challengeTableRow_t *row);
static void GroupStat(Context &c, int group, char *statNameInput, int hash, int value);
static void AttachmentStat(Context &c, int attachment, char *statNameInput, int hash, int value);

// GScr_AddChallengeStat (005be970): a completed row adds 1 to its own challenge stat, which is how Gold and
// Diamond count the challenges done below them.
static int ChallengeStat(Context &c, int index, challengeTableRow_t *row)
{
  if (row->challengeStatName == (char *)0 || (!row->setGlobalStat && (uchar)row->type >= 5)) return 0;
  const int hash = Com_HashString(row->challengeStatName, 0);
  ddlState_t state = {};
  uint oldValue, newValue;
  int type;
  switch (row->type) {
  case 1: return WeaponStat(c, index, row->challengeStatName, hash, 1, (challengeTableRow_t *)0);
  case 3: GroupStat(c, index, row->challengeStatName, hash, 1); return 0;
  case 4: AttachmentStat(c, index, row->challengeStatName, hash, 1); return 0;
  case 2:
    if (LiveStats_MoveToCurrentGameTypeStatPath(&state, row->challengeStatName, (char *)"statValue", false))
      AddValue(c, state, 1, oldValue, newValue, type);
    return 0;
  default:
    if (LiveStats_MoveToPlayerStatPath(&state, row->challengeStatName, (char *)"statValue"))
      AddValue(c, state, 1, oldValue, newValue, type);
    return 0;
  }
}

// GScr_CallChallengeCallback (005beac0).
static int Complete(Context &c, int index, challengeTableRow_t *row)
{
  ++c.completed;
  c.rewardXP += row->rewardXP;
  Com_Printf(0, (char *)"[unc-challenge] complete: challenge %d type %d index %d row %d max %u xp %d\n",
             (int)row->index, (int)row->type, index, (int)row->row, row->maxVal, (int)row->rewardXP);
  const int data[7] = {(int)row->index, index, (int)row->type, (int)row->tableNumber, (int)row->row, (int)row->maxVal,
                       (int)row->rewardXP};
  CL_UNCChallengeComplete_NotRetail(c.controller, data, 7);
  if (row->isMastery || c.depth >= 8) return 1;
  ++c.depth;
  const int more = ChallengeStat(c, index, row);
  --c.depth;
  return more + 1;
}

// GScr_AddWeaponStatMoreInternal (005c1c50).
static int WeaponStat(Context &c, int item, char *statNameInput, int hash, int value, challengeTableRow_t *row)
{
  if (item <= 0 || item >= 0x100 || !s_unlockableItems.itemTable[item].isValid) return 0;
  const int group = (int)s_unlockableItems.itemTable[item].group;
  char *statName = CL_GetChallengeStatNameByName(statNameInput, item, s_challengeTableInfo.itemHashNames,
                                                 &s_challengeTableInfo.weaponChallengeHashLookup);
  if (statName == (char *)0) return 0;
  ddlState_t state = {};
  uint oldValue, newValue;
  int type;
  if (LiveStats_MoveToWeaponStatPath(&state, item, statName, (char *)"statValue"))
    AddValue(c, state, value, oldValue, newValue, type);
  if (!c.challenges || group == (int)ITEMGROUP_INVALID) return 0;
  int completed = 0;
  if (row == (challengeTableRow_t *)0) row = CL_FindFirstWeaponChallengeRow(hash, item);
  if (row != (challengeTableRow_t *)0 && Unlocked(c, row) && PrerequisiteComplete(c, item, row) &&
      LiveStats_MoveToWeaponStatPath(&state, item, statName, (char *)"challengeValue") &&
      !Completed(c, state, row, item) && AddValue(c, state, value, oldValue, newValue, type) &&
      (type == 2 || type == 3)) {
    challengeTableRow_t *done = NextCompleted(c, row, oldValue, newValue, item);
    while (done != (challengeTableRow_t *)0 && PrerequisiteComplete(c, item, done)) {
      completed += Complete(c, item, done);
      done = NextCompleted(c, row, done->maxVal, newValue, item);
    }
  }
  if (BG_UnlockablesGetItemDLCIndex(item) == 0) GroupStat(c, group, statNameInput, hash, value);
  return completed;
}

// GScr_AddGroupStatInternal (005c18b0): the group's lifetime rows on statValue, then its challenge on challengeValue.
static void GroupStat(Context &c, int group, char *statNameInput, int hash, int value)
{
  char *statName = CL_GetChallengeStatNameByName(statNameInput, group, s_challengeTableInfo.groupHashNames,
                                                 &s_challengeTableInfo.weaponChallengeHashLookup);
  ddlState_t state = {};
  if (statName == (char *)0 || statName[0] == '\0' ||
      !LiveStats_MoveToGroupStatPath(&state, group, statName, (char *)"statValue")) return;
  uint oldValue, newValue;
  int type;
  if (AddValue(c, state, value, oldValue, newValue, type) && (type == 2 || type == 3)) {
    char lifetime[96];
    _snprintf(lifetime, sizeof(lifetime) - 1, (char *)"lifetime_%s", statNameInput);
    lifetime[sizeof(lifetime) - 1] = '\0';
    challengeTableRow_t *row = CL_FindFirstChallengeRow(3, Com_HashString(lifetime, 0), group);
    if (Unlocked(c, row)) {
      challengeTableRow_t *done = NextCompleted(c, row, oldValue, newValue, group);
      while (done != (challengeTableRow_t *)0) {
        Complete(c, 0, done);
        done = NextCompleted(c, row, done->maxVal, newValue, group);
      }
    }
  }
  if (!c.challenges) return;
  challengeTableRow_t *row = CL_FindFirstChallengeRow(3, hash, group);
  if (!Unlocked(c, row) || !PrerequisiteComplete(c, group, row) ||
      !LiveStats_MoveToGroupStatPath(&state, group, statName, (char *)"challengeValue") ||
      Completed(c, state, row, group) || !AddValue(c, state, value, oldValue, newValue, type) ||
      (type != 2 && type != 3)) return;
  challengeTableRow_t *done = NextCompleted(c, row, oldValue, newValue, group);
  while (done != (challengeTableRow_t *)0 && PrerequisiteComplete(c, group, done)) {
    Complete(c, group, done);
    done = NextCompleted(c, row, done->maxVal, newValue, group);
  }
}

// GScr_AddAttachmentStatInternal (005c1640).
static void AttachmentStat(Context &c, int attachment, char *statNameInput, int hash, int value)
{
  char *statName = CL_GetChallengeStatNameByName(statNameInput, attachment, s_challengeTableInfo.attachmentHashNames,
                                                 &s_challengeTableInfo.weaponChallengeHashLookup);
  if (statName == (char *)0 || statName[0] == '\0') return;
  ddlState_t state = {};
  uint oldValue, newValue;
  int type;
  if (LiveStats_MoveToAttachmentStatPath(&state, attachment, statName, (char *)"statValue"))
    AddValue(c, state, value, oldValue, newValue, type);
  if (!c.challenges) return;
  challengeTableRow_t *row = CL_FindFirstChallengeRow(4, hash, attachment);
  if (!Unlocked(c, row) || !PrerequisiteComplete(c, attachment, row) ||
      !LiveStats_MoveToAttachmentStatPath(&state, attachment, statName, (char *)"challengeValue") ||
      Completed(c, state, row, attachment) || !AddValue(c, state, value, oldValue, newValue, type) ||
      (type != 2 && type != 3)) return;
  challengeTableRow_t *done = NextCompleted(c, row, oldValue, newValue, attachment);
  while (done != (challengeTableRow_t *)0 && PrerequisiteComplete(c, attachment, done)) {
    Complete(c, attachment, done);
    done = NextCompleted(c, row, done->maxVal, newValue, attachment);
  }
}

// GScr_AddSpecialWeaponStat (005c2080) / Internal (005c1f60): "kills" also counts as <prefix>kills.
static int SpecialWeaponStat(Context &c, int item, char *statName, const char *prefix, int group, int value)
{
  if (I_stricmp(statName, (char *)"kills") != 0) return 0;
  char name[96];
  _snprintf(name, sizeof(name) - 1, (char *)"%s%s", prefix, statName);
  name[sizeof(name) - 1] = '\0';
  int hash = 0x1505;
  for (const char *p = name; *p != '\0'; ++p) hash = tolower((uchar)*p) + hash * 0x21;
  challengeTableRow_t *row = CL_FindFirstWeaponChallengeRow(hash, item);
  if (row == (challengeTableRow_t *)0) {
    if (BG_UnlockablesGetItemDLCIndex(item) != 0) return 0;
    if (c.challenges) GroupStat(c, group, name, hash, value);
    return 0;
  }
  return WeaponStat(c, item, name, hash, value, row);
}

// GScr_CheckWeaponMastery (005bff00). Retail passes the rank as the prestige too.
static void CheckMastery(Context &c, int item)
{
  int hash = 0x1505;
  for (const char *p = "mastery"; *p != '\0'; ++p) hash = tolower((uchar)*p) + hash * 0x21;
  challengeTableRow_t *row = CL_FindFirstWeaponChallengeRow(hash, item);
  if (row == (challengeTableRow_t *)0) return;
  row = FindNextCompletedChallenge(row, row->statNameHash, 0, 0x7fffffff, c.rank, c.rank, item);
  ddlState_t state = {};
  if (row == (challengeTableRow_t *)0 ||
      !LiveStats_MoveToWeaponStatPath(&state, item, row->challengeStatName, (char *)"challengeValue") ||
      !DDL_IsStateReadyForIO(&state) || DDL_GetUInt(&state, c.stats) < row->maxVal ||
      !BG_UnlockablesIsMaxLevelFromBuffer(c.stats, item)) return;
  Complete(c, item, row);
}

// The weapon's own attachment index for a global attachment, and whether its weapon level has unlocked it (the
// rule of retail's svs.clients[].unlockedAttachments mask; lui_unc_attachment_level_locked in the menus).
static bool AttachmentUnlocked(Context &c, int item, int attachment)
{
  itemInfo_t *info = BG_UnlockablesGetItemInfo(item);
  if (info == (itemInfo_t *)0) return false;
  for (int i = 1; i < (int)info->numAttachments[0]; ++i) {
    if ((int)BG_UnlockablesGetItemAttachment(item, i) != attachment) continue;
    return BG_UnlockablesGetGunXPFromBuffer(c.stats, item) >= BG_UnlockablesGetItemAttachmentXPInternal(info, i);
  }
  return false;
}
}  // namespace UNCWeaponChallenges

// GScr_AddWeaponStat / GScr_AddWeaponStatInternal (005c27a0 / 005c2260) for one reported event.
void __cdecl LiveStats_AddUNCWeaponStat(ControllerIndex_t controller, int item, unsigned attachments, unsigned flags,
                                        int value, const char *stat)
{
  using namespace UNCWeaponChallenges;
  if (controller != CONTROLLER_INDEX_0 || !g_uncLocalStatsMatch || !g_uncLocalStatsMounted ||
      !g_uncLocalStatsEarned || !s_rankData.isValid || value <= 0 || value > 1000000 || item <= 0 || item >= 0x100 ||
      stat == (const char *)0 || !LiveStats_UNCMPProgressionSession() ||
      clientUIActives[0].connectionState < CA_PRIMED || clientConnections[0].hostCompromised ||
      !s_unlockableItems.itemTable[item].isValid) return;
  char statName[48];
  size_t length = 0;
  while (stat[length] != '\0' && length < sizeof(statName)) ++length;
  if (length == 0 || length >= sizeof(statName)) return;
  for (size_t i = 0; i <= length; ++i) {
    const char ch = stat[i];
    if (i < length && !((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9') || ch == '_'))
      return;
    statName[i] = ch;
  }
  Context c = {};
  c.stats = controllerNetworkData[0].playerStats.statsBuffer;
  c.rank = CL_GetRankForXp((int)LiveStats_GetIntPlayerStatFromBuffer((char *)"RANKXP", c.stats));
  c.pLevel = (int)LiveStats_GetIntPlayerStatFromBuffer((char *)"PLEVEL", c.stats);
  c.controller = (int)controller;
  c.challenges = (flags & UNC_WSTAT_CHALLENGES) != 0;
  // IsItemLockedForChallenge: a weapon this player hasn't unlocked (picked up from someone else) counts nothing.
  if (BG_UnlockablesIsItemLockedForRank(c.pLevel, c.rank, item)) return;

  const int hash = Com_HashString(statName, 0);
  const int group = (int)s_unlockableItems.itemTable[item].group;
  int completed = WeaponStat(c, item, statName, hash, value, (challengeTableRow_t *)0);
  if (s_unlockableItems.itemTable[item].numAttachments[0] != 0) {
    const bool special = (flags & UNC_WSTAT_NO_ATTACHMENT_STATS) != 0;
    if (attachments == 0) {
      if (special) completed += SpecialWeaponStat(c, item, statName, "noAtt", group, value);
    } else {
      for (int attachment = 1; attachment < 0x1e; ++attachment) {
        if ((attachments & (1u << attachment)) != 0 && AttachmentUnlocked(c, item, attachment))
          AttachmentStat(c, attachment, statName, hash, value);
      }
    }
    if ((flags & UNC_WSTAT_ALT_SELECTFIRE) != 0 && AttachmentUnlocked(c, item, 0x16))
      AttachmentStat(c, 0x16, statName, hash, value);
    if (special && (flags & UNC_WSTAT_NO_PERKS) != 0)
      completed += SpecialWeaponStat(c, item, statName, "noPerk", group, value);
  }
  if (completed != 0) CheckMastery(c, item);
  if (c.rewardXP != 0) {
    const uint gain = LiveStats_UNCCreditRankXP(c.stats, c.rewardXP);
    Com_Printf(0, (char *)"[unc-challenge] %d completed, reward %u xp (%u credited)\n", c.completed, c.rewardXP, gain);
  }
}

/* NOT RETAIL (2026-12-05): XP numa partida cujo host nao da' award.

   O award e' do host: `GScr_AddRankXPToPlayerEnt` so' manda `T uncxp` nesta build, entao num host
   de build antiga (ou sem este fork) o cliente ficava em 0 XP e o AAR mostrava "Earned: 0 XP". Sem
   o host, o cliente deriva o award do proprio placar que o host manda: 1 XP por ponto de score do
   jogador local (o kill de TDM vale 100 la), creditado pelo mesmo `LiveStats_AddUNCRankXP` do
   caminho normal, com carimbos locais (o cursor so' precisa da sequencia crescente) e um id de
   partida novo quando o score volta a zero. O relatorio e' fechado pelo proprio cliente no
   EXE_MATCHENDED. Roda so' quando o host nao e' esta build: com host atual quem da' o award e' ele. */
// Host que nao e' esta build (logo nao tem award/career e nem a killcam) com a progressao pronta.
static bool LiveStats_UNCLocalProgressionEligible()
{
  return g_uncNetHostVersion_NotRetail != 0 &&
         UNCNet_VersionRelation(g_uncNetHostVersion_NotRetail()) != UNC_NET_VERSION_SAME &&
         g_uncLocalStatsMatch && g_uncLocalStatsMounted && g_uncLocalStatsEarned &&
         s_rankData.isValid && LiveStats_UNCMPProgressionSession() &&
         clientUIActives[0].connectionState >= CA_PRIMED &&
         !clientConnections[0].hostCompromised &&
         (sGameModeState & (1 << GAMEMODE_LEAGUE_MATCH)) == 0;
}

// NOT RETAIL (2026-12-15, SoldadoGhost 885a811c MODDED-XP-20261209): the local award never runs for a modded
// host: the host said so (`T uncmod`), the game directory it sent is a mod (fs_game), or the lobby index listed
// it as modded (net_direct_client.cpp sets the hook).
extern "C" { int (*g_uncNetHostModded_NotRetail)() = 0; }
static bool uncLocalMatchModded;
void __cdecl LiveStats_NoteUNCModdedMatch_NotRetail(void) { uncLocalMatchModded = true; }
static bool LiveStats_UNCLocalHostModded()
{
  dvar_t *game = Dvar_FindVar((char *)"fs_game");
  return uncLocalMatchModded || (game && Dvar_GetString(game)[0]) ||
         (g_uncNetHostModded_NotRetail && g_uncNetHostModded_NotRetail() == 1);
}

static bool LiveStats_UNCLocalRankXPEligible()
{
  return !uncServerRankAwardSeen && !LiveStats_UNCLocalHostModded() && LiveStats_UNCLocalProgressionEligible();
}

// NOT RETAIL: XP por ponto de placar, ajustavel sem recompilar (0 desliga o award local).
static int LiveStats_UNCLocalScoreXPRate()
{
  static dvar_t *rate;
  if (!rate) {
    rate = _Dvar_RegisterInt((char *)"unc_local_xp_per_score", 1, 0, 100, 0,
        (char *)"NOT RETAIL: XP credited per scoreboard point when the host does not award XP");
  }
  return rate ? Dvar_GetInt(rate) : 1;
}

void __cdecl LiveStats_AddUNCLocalScoreXP(int localNum, int score)
{
  if (score < 0) return;
  if (localNum != uncLocalRankLocalNum) {
    // Outro jogador local (ou o primeiro snapshot da partida): id novo, baseline no placar atual
    // e nenhum credito por ele; so' os deltas seguintes viram XP.
    const bool hadMatch = uncLocalRankLocalNum >= 0 || uncLocalRankMatch.low != 0;
    uncLocalRankLocalNum = localNum;
    if (hadMatch) {
      uncLocalRankMatch.low = 1;
      ++uncLocalRankMatch.high;
    }
    uncLocalRankSequence = 0;
    uncLocalRankScore = score;
    uncLocalRankReportDone = false;
    uncServerRankAwardSeen = false;
    uncCareerFromServer = false;
    uncLocalCareer = {};
    return;
  }
  if (score < uncLocalRankScore) {
    // O placar voltou a zero (partida nova): id novo para o relatorio e o host recomeca sem award.
    uncLocalRankMatch.low = 1;
    ++uncLocalRankMatch.high;
    uncLocalRankSequence = 0;
    uncLocalRankScore = 0;
    uncLocalRankReportDone = false;
    uncServerRankAwardSeen = false;
    uncLocalMatchModded = false;   // MODDED-XP: the next match says again whether it is modded
    uncCareerFromServer = false;
    uncLocalCareer = {};
  }
  if (score <= uncLocalRankScore) return;
  const int points = score - uncLocalRankScore;
  uncLocalRankScore = score;
  const int rate = LiveStats_UNCLocalScoreXPRate();
  if (rate <= 0 || !LiveStats_UNCLocalRankXPEligible()) return;
  if (!uncLocalRankMatch.low) uncLocalRankMatch = {1, 1};
  const int gain = points * rate;
  const UNCRankAward::Stamp stamp = {uncLocalRankMatch, uncLocalRankMatch, ++uncLocalRankSequence};
  LiveStats_AddUNCRankXP(CONTROLLER_INDEX_0, stamp, gain);
  Com_Printf(0, (char *)"[unc-xp-local] score %d (+%d points, rate %d, +%d xp) seq %u\n",
             score, points, rate, gain, uncLocalRankSequence);
}

/* NOT RETAIL (2026-12-06): o placar e a carreira do AAR quando o host nao manda `T unccareer`.

   O resumo da partida (`Engine.GetAARScoreboard` le `UNCMPCareer::g_uncLastMatch`) e a carreira saem
   do `T unccareer` do host. Num host de build antiga o comando nao existe e as abas STATS/SCOREBOARD
   ficavam vazias. O cliente ja' recebe o placar por snapshot: guarda o proprio e, no fim da partida,
   grava o mesmo resumo que o host gravaria -- uma linha de placar (score/kills/deaths/assists/
   headshots) com o resultado do TDM, e os contadores de carreira por modo (score, kills, deaths,
   assists, headshots, wins/losses/ties). O modo vem do `ui_gametype`, o mesmo dvar que o AAR usa
   para rotular a coluna, entao o rotulo e o historico concordam. Host desta build nao passa por
   aqui (ele manda o `T unccareer`), e `uncCareerFromServer` cobre um host que mande os dois. */

void __cdecl LiveStats_NoteUNCCareerFromServer()
{
  uncCareerFromServer = true;
}

void __cdecl LiveStats_UpdateUNCLocalCareer(int score, int kills, int deaths, int assists,
                                           int headshots, int team, int teamScore,
                                           int opponentScore)
{
  if (score < 0) return;
  if (!uncLocalRankMatch.low) {
    uncLocalRankMatch.low = 1;
    uncLocalRankMatch.high = 1;
  }
  uncLocalCareer = {score, kills, deaths, assists, headshots, team, teamScore, opponentScore, true};
}

void __cdecl LiveStats_CommitUNCLocalCareer()
{
  if (uncCareerFromServer) {
    Com_Printf(0, (char *)"[unc-aar-local] not written: the host sent T unccareer this match\n");
    return;
  }
  if (!uncLocalCareer.valid) {
    Com_Printf(0, (char *)"[unc-aar-local] not written: no snapshot carried the local scoreboard\n");
    return;
  }
  if (!LiveStats_UNCLocalProgressionEligible()) {
    Com_Printf(0,
               (char *)"[unc-aar-local] not written: progression not ready (host %u, this build %u)\n",
               g_uncNetHostVersion_NotRetail != 0 ? g_uncNetHostVersion_NotRetail() : 0u,
               (unsigned)UNC_NET_VERSION);
    return;
  }
  // NOT RETAIL (2026-12-06): o modo vem do gametype que o cliente recebeu do servidor (o gamestate
  // em `cgsArray->gametype`), nao do `ui_gametype` do menu.
  const char *ref = cgsArray != (cgs_t *)0 && cgsArray->gametype[0] ? cgsArray->gametype
                                                                   : (const char *)"tdm";
  const int mode = LiveStats_GetGameTypeIndexFromRef((char *)ref);
  if (mode < 0 || mode >= (int)s_gameTypesTable.numGameTypes) {
    Com_Printf(0, (char *)"[unc-aar-local] not written: unknown gametype from the server \"%s\"\n",
               ref);
    return;
  }
  UNCMPCareer::Summary summary = {};
  summary.mode = (unsigned)mode;
  if (uncLocalCareer.score > 0) summary.score = (unsigned)uncLocalCareer.score;
  summary.kills = LiveStats_UNCCareerCounter(uncLocalCareer.kills);
  summary.deaths = LiveStats_UNCCareerCounter(uncLocalCareer.deaths);
  summary.assists = LiveStats_UNCCareerCounter(uncLocalCareer.assists);
  summary.headshots = LiveStats_UNCCareerCounter(uncLocalCareer.headshots);
  summary.outcome = UNCMPCareer::Unknown;
  // Resultado so' no TDM de dois times, a mesma regra do resumo do servidor.
  if (I_stricmp((char *)ref, (char *)"tdm") == 0 &&
      (uncLocalCareer.team == TEAM_ALLIES || uncLocalCareer.team == TEAM_AXIS) &&
      (uncLocalCareer.teamScore || uncLocalCareer.opponentScore))
    summary.outcome =
        UNCMPCareer::TeamDeathmatchOutcome(uncLocalCareer.teamScore, uncLocalCareer.opponentScore);
  if (!UNCMPCareer::IsValid(summary)) {
    Com_Printf(0, (char *)"[unc-aar-local] not written: summary out of range (mode %d score %u)\n",
               mode, summary.score);
    return;
  }
  LiveStats_CommitUNCMPCareer(uncLocalRankMatch, summary);
  /* O caminho local so' vale se o resumo realmente virou o ultimo do AAR; `CommitUNCMPCareer` pode
     recusar em silencio (modo fora da tabela, nome do modo vazio, partida repetida). */
  const bool written = UNCMPCareer::g_uncLastMatchValid &&
                       UNCMPCareer::g_uncLastMatch.mode == summary.mode &&
                       UNCMPCareer::g_uncLastMatch.score == summary.score &&
                       UNCMPCareer::g_uncLastMatch.kills == summary.kills &&
                       UNCMPCareer::g_uncLastMatch.deaths == summary.deaths;
  Com_Printf(0, (char *)"[unc-aar-local] %s mode %d (%s) score %u kills %u deaths %u assists %u "
                    "headshots %u outcome %u\n",
             written ? "written" : "refused", mode, ref, summary.score, summary.kills,
             summary.deaths, summary.assists, summary.headshots, (unsigned)summary.outcome);
}

void __cdecl LiveStats_CompleteUNCLocalMatchReport()
{
  if (uncLocalRankReportDone || !uncLocalRankMatch || uncMatchReport.xp == 0 ||
      !(uncMatchReport.match == uncLocalRankMatch) || !LiveStats_UNCLocalRankXPEligible()) return;
  uncLocalRankReportDone = true;
  LiveStats_CompleteUNCMatchReport(uncLocalRankMatch);
  Com_Printf(0, (char *)"[unc-xp-local] report xp %u\n", uncMatchReport.xp);
}

void __cdecl LiveStats_AddUNCZombieStat(ControllerIndex_t controller, unsigned stat, int delta)
{
  const int session = (1 << SESSIONMODE_SYSTEMLINK) | (1 << SESSIONMODE_ZOMBIES);
  if (controller != CONTROLLER_INDEX_0 || !g_uncLocalStatsMatch ||
      !g_uncLocalStatsMounted || !g_uncLocalStatsEarned ||
      (sSessionModeState & session) != session ||
      clientUIActives[0].connectionState < CA_PRIMED || clientConnections[0].hostCompromised ||
      !UNCZombieStats::IsValidDelta(stat, delta)) return;

  uchar *stats = controllerNetworkData[0].playerStats.statsBuffer;
  ddlState_t state = {};
  if (!DDL_MoveTo(&g_statsPlayerState, &state, 2, UNCZombieStats::Names[stat], "StatValue") ||
      !state.member || state.member->arraySize != 1) return;

  const bool signedField = state.member->type == DDL_INT_TYPE;
  if (!signedField && state.member->type != DDL_UINT_TYPE) return;
  const int valueBits = state.member->size - (signedField ? 1 : 0);
  if (valueBits < 1 || valueBits > 32) return;
  const uint maximum = valueBits == 32 ? ~0u : (1u << valueBits) - 1;
  if (signedField) {
    const int current = DDL_GetInt(&state, stats);
    const uint next = UNCZombieStats::Accumulate(current < 0 ? 0u : (uint)current, delta, maximum);
    DDL_SetInt(&state, (int)next, stats);
  } else {
    DDL_SetUInt(&state, UNCZombieStats::Accumulate(DDL_GetUInt(&state, stats), delta, maximum), stats);
  }
}

void __cdecl LiveStats_AddUNCMPWin(ControllerIndex_t controller, int matchStart, int award)
{
  if (controller != CONTROLLER_INDEX_0 || !g_uncLocalStatsMatch ||
      !g_uncLocalStatsMounted || !g_uncLocalStatsEarned ||
      !LiveStats_UNCMPProgressionSession() ||
      (sGameModeState & (1 << GAMEMODE_LEAGUE_MATCH)) != 0 ||
      clientUIActives[0].connectionState < CA_PRIMED || clientConnections[0].hostCompromised) return;

  ulong64 session = 0;
  if (g_lobbyData.inParty && g_lobbyData.session)
    memcpy((uchar *)&session, g_lobbyData.session->dyn.sessionInfo.sessionID.ab, sizeof(session));
  const int connection = session ? 0 : clientConnections[0].connectTime;
  const int challenge = session ? 0 : clientConnections[0].challenge;
  struct WinCursor {
    ulong64 session;
    int connection;
    int challenge;
    int matchStart;
    bool valid;
  };
  static WinCursor recentWins[16];
  static unsigned nextWin;
  for (const auto &cursor : recentWins) {
    if (cursor.valid && cursor.session == session && cursor.connection == connection &&
        cursor.challenge == challenge && cursor.matchStart == matchStart) return;
  }

  ddlState_t state = {};
  const bool combatTraining = award == UNC_COMBAT_TRAINING_WIN;
  if (combatTraining) {
    if (!DDL_Lookup_MoveTo(&g_statsRootState, "combatTrainingWins", &state)) return;
  } else {
    if (award < 0 || award >= 32 || award >= s_gameTypesTable.numGameTypes ||
        !s_gameTypesTable.gameTypeRows[award].isParty) return;
    char *mode = LiveStats_GetGameTypeName(award);
    if (!mode || !DDL_MoveTo(&g_statsGametypeState, &state, 3, mode, "wins", "StatValue")) return;
  }
  if (!state.member) return;
  uchar *buffer = controllerNetworkData[0].playerStats.statsBuffer;
  ddlValue_t count = {};
  if (!DDL_GetValue(&state, &count, buffer) || count.intValue < 0 ||
      count.intValue >= 0x7fffffff) return;
  ++count.intValue;
  if (!DDL_SetValue(&state, count, buffer)) return;
  recentWins[nextWin++ % 16] = {session, connection, challenge, matchStart, true};
  LiveStats_CheckAchievements(controller);
}
#endif
