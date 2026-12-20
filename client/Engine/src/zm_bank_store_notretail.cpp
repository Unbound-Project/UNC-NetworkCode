// ============================================================================
// NOT RETAIL: the Zombies bank and weapon locker, saved on each player's own PC.
//
// Retail keeps both in the player's stats, on Demonware:
//   PlayerStatsByMap.<map>.depositBox
//   PlayerStatsByMap.<map>.weaponLocker.{name,lh_clip,clip,stock,alt_clip,alt_stock}
// and _zm_banking.gsc / _zm_weapon_locker.gsc only touch them when
// sessionmodeisonlinegame() is true: offline the balance starts at 0 on connect
// and the locker lives on the player entity, so both are gone after the match.
//
// Every lobby here is peer to peer (SOLO, system link, UNC), so a bank kept by the
// host would be lost with the host. While Zombies runs offline:
//
//   <install>\players\zm_bank_locker.txt belongs to the player: one "<xuid> <map>
//   <field> <value>" per line, for every mod and every lobby.
//
//   Connecting: the file travels in the unused tail of the stats the client
//   already sends (LiveStats_CompressStats -> ZmBankStore_AppendToStats), and the
//   server takes it out when the stats are complete (ZmBankStore_ReceivedStats).
//
//   Playing: the two scripts' online check answers true and their stat paths are
//   served from the server's table (GScr_GetDStat, GScr_SetDStat). A change goes
//   back to its owner as server command 'Q', and the client saves it. A client
//   without this code only prints "Unknown client game command".
//
// Permaperks (persistent upgrades, _zm_pers_upgrades*.gsc) the same way, since 2026-11-19: their progress is
// PlayerStatsList.pers_<name>.StatValue, read with getdstat and changed with addplayerstat /
// addplayerstatwithgametype (incpersstat). Offline getdstat answers 0 for every stat (System Link) and
// addplayerstat writes nothing (LiveStats_ShouldSetStats), so no permaperk could be earned or kept. Those
// stats are kept in the same table, map "_pers" ("<xuid> _pers pers_jugg 3"), but saved to their own file,
// <install>\players\zm_permaperks.txt; they travel to the host with the bank's lines.
//
// Since 2026-11-20 this applies to every Zombies session, UNC included: without Demonware a UNC lobby's
// "online" session has no real stats either (ZmBankStore_Active). Other stats and other scripts' online
// checks behave as before.
//
// Since 2026-12-16 the navcard and sidequest stats (_zm.gsc/_zm_utility.gsc and the Die Rise/Buried
// sidequest scripts) are kept the same way: PlayerStatsList.<name>.StatValue for navcard_held_*,
// navcard_applied_* and sq_* (getdstat/setdstat/adddstat). They are the progress of the navcards and
// easter eggs across maps, so offline they were always 0 and the card never appeared on the next map.
// They live in map "_sq", file <install>\players\zm_sidequests.txt.
// ============================================================================

#ifndef BO2_NOT_RETAIL
#define BO2_NOT_RETAIL 1   // same default as Game/Client/Executable/include/client_not_retail.h
#endif

#define ZMBANK_RELATIVE_FILE "players\\zm_bank_locker.txt"
#define ZMBANK_PERS_RELATIVE_FILE "players\\zm_permaperks.txt"   // the "_pers" lines (permaperks)
#define ZMBANK_SQ_RELATIVE_FILE "players\\zm_sidequests.txt"     // the "_sq" lines (navcards/sidequests)
#define ZMBANK_MAX_ENTRIES 512
#define ZMBANK_MAP_LEN 64
#define ZMBANK_FIELD_LEN 32   // permaperk stat names, up to "pers_last_man_standing_counter"
#define ZMBANK_VALUE_LEN 64
#define ZMBANK_LINE_LEN 180
#define ZMBANK_STATS_SIZE 0xc400
// Past the end of the profile and of both stats DDLs (the Zombies one is 42392 bytes).
#define ZMBANK_BLOB_OFFSET 0xb400
#define ZMBANK_BLOB_MAGIC "ZMBK"
#define ZMBANK_BLOB_TEXT_SIZE (ZMBANK_STATS_SIZE - ZMBANK_BLOB_OFFSET - 4)

struct ZmBankEntry {
    ulong64 xuid;
    char map[ZMBANK_MAP_LEN];
    char field[ZMBANK_FIELD_LEN];
    char value[ZMBANK_VALUE_LEN];
};

// The client's: this PC's file (client thread).
static ZmBankEntry s_zmBankClient[ZMBANK_MAX_ENTRIES];
static int s_zmBankClientCount;
static bool s_zmBankClientLoaded;
static char s_zmBankText[ZMBANK_MAX_ENTRIES * ZMBANK_LINE_LEN];
static uchar s_zmBankStatsWithBlob[ZMBANK_STATS_SIZE];

// The server's: what each connected client brought (server thread).
struct ZmBankServerEntry {
    int clientNum;
    ZmBankEntry entry;
};
static ZmBankServerEntry s_zmBankServer[ZMBANK_MAX_ENTRIES];
static int s_zmBankServerCount;

static uchar *s_zmBankScriptStart[2];
static int s_zmBankScriptLen[2];
static bool s_zmBankScriptReported[2];

extern void (__cdecl *g_mtDiagSink_NotRetail)(const char *line);   // cscr_memorytree.cpp

// The script thread's Com_Printf doesn't reach the log, the sink does.
static void ZmBankStore_ServerLog(const char *line)
{
    Com_Printf(0, "%s", line);
    if (g_mtDiagSink_NotRetail != 0) {
        g_mtDiagSink_NotRetail(line);
    }
}

// Every Zombies session (the user, 2026-11-20: "UNC is not truly online"). This build has no Demonware, so
// a UNC lobby's online session (sSessionModeState 4) has no real stats either: getdstat read the stats
// buffer the client sends, which nothing fills (every permaperk was active from the first spawn; the bank
// and locker read the same buffer). The bank, locker and permaperks are served from this table in SOLO,
// System Link and UNC alike; the file travels in the stats tail (ZmBankStore_AppendToStats).
static bool ZmBankStore_Active(void)
{
    return (sSessionModeState & 0x10) != 0;
}

static bool ZmBankStore_PersActive(void)
{
    return ZmBankStore_Active();
}

// "<xuid> <map> <field> <value>", in place. false: not such a line.
static bool ZmBankStore_ParseLine(char *line, ZmBankEntry *out)
{
    char *map;
    char *field;
    char *value;
    ulong64 xuid = 0;
    char *p;

    for (p = line; *p != '\0' && *p != ' '; ++p) {
        int digit;
        if (*p >= '0' && *p <= '9') {
            digit = *p - '0';
        } else if (*p >= 'a' && *p <= 'f') {
            digit = *p - 'a' + 10;
        } else {
            return false;
        }
        xuid = xuid * 16 + (ulong64)digit;
    }
    if (*p != ' ' || xuid == 0) {
        return false;
    }
    map = ++p;
    while (*p != '\0' && *p != ' ') {
        ++p;
    }
    if (*p != ' ') {
        return false;
    }
    *p = '\0';
    field = ++p;
    while (*p != '\0' && *p != ' ') {
        ++p;
    }
    if (*p != ' ') {
        return false;
    }
    *p = '\0';
    value = p + 1;
    out->xuid = xuid;
    I_strncpyz(out->map, map, ZMBANK_MAP_LEN);
    I_strncpyz(out->field, field, ZMBANK_FIELD_LEN);
    I_strncpyz(out->value, value, ZMBANK_VALUE_LEN);
    return true;
}

// ---------------------------------------------------------------------------
// The client: this PC's file
// ---------------------------------------------------------------------------

// "_pers" lines (permaperks) and "_sq" lines (navcards/sidequests) go to their own files, the rest
// (bank, locker) to the bank's.
static bool ZmBankStore_IsPersEntry(const ZmBankEntry *entry)
{
    return I_stricmp((char *)entry->map, (char *)"_pers") == 0;
}

static bool ZmBankStore_IsSqEntry(const ZmBankEntry *entry)
{
    return I_stricmp((char *)entry->map, (char *)"_sq") == 0;
}

// One of this PC's files, added to the table.
static void ZmBankStore_ClientLoadFile(const char *relative)
{
    char path[300] = {0};
    HANDLE file;
    DWORD size;
    DWORD got = 0;
    char *line;
    int before = s_zmBankClientCount;

    _snprintf(path, sizeof(path) - 1, "%s\\%s", Sys_DefaultInstallPath(), relative);
    file = CreateFileA((LPCSTR__alt1)path, 0x80000000u, 1, (LPSECURITY_ATTRIBUTES__alt1)0x0, 3, 0, (HANDLE)0x0);
    if (file == (HANDLE)-1) {
        Com_Printf(0, "[zm bank] no %s yet\n", path);
        return;
    }
    size = GetFileSize(file, (LPDWORD__alt1)0x0);
    if (size >= sizeof(s_zmBankText)) {
        size = sizeof(s_zmBankText) - 1;
    }
    if (!ReadFile(file, s_zmBankText, size, (LPDWORD__alt1)&got, (LPOVERLAPPED__alt1)0x0)) {
        got = 0;
    }
    CloseHandle(file);
    s_zmBankText[got] = '\0';
    line = s_zmBankText;
    while (*line != '\0') {
        char *end = line;
        char next;
        while (*end != '\0' && *end != '\n' && *end != '\r') {
            ++end;
        }
        next = *end;
        *end = '\0';
        if (s_zmBankClientCount < ZMBANK_MAX_ENTRIES && ZmBankStore_ParseLine(line, &s_zmBankClient[s_zmBankClientCount])) {
            ++s_zmBankClientCount;
        }
        line = next == '\0' ? end : end + 1;
    }
    Com_Printf(0, "[zm bank] %d saved value(s) from %s\n", s_zmBankClientCount - before, path);
}

static void ZmBankStore_ClientLoad(void)
{
    if (s_zmBankClientLoaded) {
        return;
    }
    s_zmBankClientLoaded = true;
    s_zmBankClientCount = 0;
    ZmBankStore_ClientLoadFile(ZMBANK_RELATIVE_FILE);
    ZmBankStore_ClientLoadFile(ZMBANK_PERS_RELATIVE_FILE);
    ZmBankStore_ClientLoadFile(ZMBANK_SQ_RELATIVE_FILE);
}

// The table as lines (which: 0 all, 1 the bank's file, 2 the permaperks' file, 3 the sidequests' file).
// The last line that doesn't fit `capacity` is left out.
static int ZmBankStore_ClientText(char *text, int capacity, int which)
{
    int length = 0;
    int i;

    for (i = 0; i < s_zmBankClientCount; ++i) {
        const ZmBankEntry *entry = &s_zmBankClient[i];
        int room = capacity - length;
        const bool isPers = ZmBankStore_IsPersEntry(entry);
        const bool isSq = ZmBankStore_IsSqEntry(entry);
        if ((which == 1 && (isPers || isSq)) || (which == 2 && !isPers) || (which == 3 && !isSq)) {
            continue;
        }
        int written = _snprintf(text + length, room > 0 ? room - 1 : 0, "%llx %s %s %s\n",
                                (unsigned long long)entry->xuid, entry->map, entry->field, entry->value);
        if (written <= 0 || written >= room - 1) {
            break;
        }
        length += written;
    }
    text[length] = '\0';
    return length;
}

static void ZmBankStore_ClientSaveFile(const char *relative, int which)
{
    char path[300] = {0};
    HANDLE file;
    DWORD wrote = 0;
    int length = ZmBankStore_ClientText(s_zmBankText, sizeof(s_zmBankText), which);

    _snprintf(path, sizeof(path) - 1, "%s\\players", Sys_DefaultInstallPath());
    CreateDirectoryA((LPCSTR__alt1)path, (LPSECURITY_ATTRIBUTES__alt1)0x0);
    _snprintf(path, sizeof(path) - 1, "%s\\%s", Sys_DefaultInstallPath(), relative);
    file = CreateFileA((LPCSTR__alt1)path, 0x40000000u, 0, (LPSECURITY_ATTRIBUTES__alt1)0x0, 2, 0x80, (HANDLE)0x0);
    if (file == (HANDLE)-1) {
        Com_PrintError(0, "[zm bank] could not write %s\n", path);
        return;
    }
    if (!WriteFile(file, s_zmBankText, (DWORD)length, (LPDWORD__alt1)&wrote, (LPOVERLAPPED__alt1)0x0) || wrote != (DWORD)length) {
        Com_PrintError(0, "[zm bank] could not write all of %s\n", path);
    }
    CloseHandle(file);
}

// The three files: the bank and locker, the permaperks and the sidequests (a "_pers"/"_sq" line an
// older build wrote into the bank's file moves to its own file here).
static void ZmBankStore_ClientSave(void)
{
    bool anyPers = false;
    bool anySq = false;
    int i;

    ZmBankStore_ClientSaveFile(ZMBANK_RELATIVE_FILE, 1);
    for (i = 0; i < s_zmBankClientCount; ++i) {
        anyPers = anyPers || ZmBankStore_IsPersEntry(&s_zmBankClient[i]);
        anySq = anySq || ZmBankStore_IsSqEntry(&s_zmBankClient[i]);
    }
    if (anyPers) {
        ZmBankStore_ClientSaveFile(ZMBANK_PERS_RELATIVE_FILE, 2);
    }
    if (anySq) {
        ZmBankStore_ClientSaveFile(ZMBANK_SQ_RELATIVE_FILE, 3);
    }
}

#ifdef T6_NX
// The Switch writes the file 10 s after the last change: every SD-card write stutters, and the
// bank takes deposits back to back. Leaving the match writes it at once (ZmBankStore_ClientFrame).
#define ZMBANK_SAVE_DELAY_MS 10000
static bool s_zmBankDirty;
static DWORD s_zmBankChangedAt;
#endif

// A change to this PC's file: saved now, or on the Switch a little later.
static void ZmBankStore_ClientChanged(void)
{
#ifdef T6_NX
    s_zmBankDirty = true;
    s_zmBankChangedAt = timeGetTime();
#else
    ZmBankStore_ClientSave();
#endif
}

// Every client frame: the Switch's pending save, once the changes stop or the match is left.
extern "C" void __cdecl ZmBankStore_ClientFrame(bool inMatch)
{
#ifdef T6_NX
    if (s_zmBankDirty && (!inMatch || timeGetTime() - s_zmBankChangedAt >= ZMBANK_SAVE_DELAY_MS)) {
        s_zmBankDirty = false;
        ZmBankStore_ClientSave();
    }
#else
    (void)inMatch;
#endif
}

// LiveStats_CompressStats: the stats to send, with this PC's file in their tail.
// Null: send them as they are.
uchar * __cdecl ZmBankStore_AppendToStats(const uchar *stats, int size, int *outSize)
{
    int length;

    // Offline: the profile's settings (shorter than the blob's offset). Online: the whole stats buffer
    // (ZMBANK_STATS_SIZE), whose tail past both stats DDLs is unused; the blob goes there in both.
    if (!ZmBankStore_PersActive() || (size > ZMBANK_BLOB_OFFSET && size != ZMBANK_STATS_SIZE)) {
        return (uchar *)0;
    }
    ZmBankStore_ClientLoad();
    if (s_zmBankClientCount == 0) {
        return (uchar *)0;
    }
    memset(s_zmBankStatsWithBlob, 0, sizeof(s_zmBankStatsWithBlob));
    memcpy(s_zmBankStatsWithBlob, (uchar *)stats, (ulong)(size < ZMBANK_BLOB_OFFSET ? size : ZMBANK_BLOB_OFFSET));
    memcpy(s_zmBankStatsWithBlob + ZMBANK_BLOB_OFFSET, (uchar *)ZMBANK_BLOB_MAGIC, 4);
    length = ZmBankStore_ClientText((char *)s_zmBankStatsWithBlob + ZMBANK_BLOB_OFFSET + 4, ZMBANK_BLOB_TEXT_SIZE, 0);
    *outSize = ZMBANK_BLOB_OFFSET + 4 + length + 1;
    return s_zmBankStatsWithBlob;
}

// The 'Q' server command, without its letter: "<xuid> <map> <field> <value>",
// value "-" for empty. Saves it to this PC's file (ZmBankStore_ClientChanged).
void __cdecl ZmBankStore_ClientApply(char *line)
{
    ZmBankEntry change;
    int i;

    if (!ZmBankStore_ParseLine(line, &change)) {
        return;
    }
    if (strcmp((uchar *)change.value, (uchar *)"-") == 0) {
        change.value[0] = '\0';
    }
    ZmBankStore_ClientLoad();
    for (i = 0; i < s_zmBankClientCount; ++i) {
        ZmBankEntry *entry = &s_zmBankClient[i];
        if (entry->xuid == change.xuid && I_stricmp(entry->map, change.map) == 0 && I_stricmp(entry->field, change.field) == 0) {
            if (strcmp((uchar *)entry->value, (uchar *)change.value) == 0) {
                return;
            }
            Com_Printf(0, "[zm bank] %s %s: '%s' -> '%s'\n", change.map, change.field, entry->value, change.value);
            *entry = change;
            ZmBankStore_ClientChanged();
            return;
        }
    }
    if (s_zmBankClientCount >= ZMBANK_MAX_ENTRIES) {
        Com_PrintError(0, "[zm bank] %s is full: %s not saved\n", ZMBANK_RELATIVE_FILE, change.field);
        return;
    }
    Com_Printf(0, "[zm bank] %s %s: new '%s'\n", change.map, change.field, change.value);
    s_zmBankClient[s_zmBankClientCount++] = change;
    ZmBankStore_ClientChanged();
}

// ---------------------------------------------------------------------------
// The server: what the connected clients brought
// ---------------------------------------------------------------------------

// SV_ReceiveStats: all of a client's stats are in. Its old values go, and the
// tail is cleared so nothing reads it as stats.
void __cdecl ZmBankStore_ReceivedStats(int clientNum, uchar *stats)
{
    char *line;
    int kept = 0;
    int taken = 0;
    int i;

    for (i = 0; i < 4; ++i) {
        if (stats[ZMBANK_BLOB_OFFSET + i] != (uchar)ZMBANK_BLOB_MAGIC[i]) {
            return;
        }
    }
    for (i = 0; i < s_zmBankServerCount; ++i) {
        if (s_zmBankServer[i].clientNum != clientNum) {
            s_zmBankServer[kept++] = s_zmBankServer[i];
        }
    }
    s_zmBankServerCount = kept;
    stats[ZMBANK_STATS_SIZE - 1] = 0;
    line = (char *)stats + ZMBANK_BLOB_OFFSET + 4;
    while (*line != '\0') {
        char *end = line;
        char next;
        while (*end != '\0' && *end != '\n') {
            ++end;
        }
        next = *end;
        *end = '\0';
        if (s_zmBankServerCount < ZMBANK_MAX_ENTRIES &&
            ZmBankStore_ParseLine(line, &s_zmBankServer[s_zmBankServerCount].entry)) {
            s_zmBankServer[s_zmBankServerCount].clientNum = clientNum;
            ++s_zmBankServerCount;
            ++taken;
        }
        line = next == '\0' ? end : end + 1;
    }
    memset(stats + ZMBANK_BLOB_OFFSET, 0, ZMBANK_STATS_SIZE - ZMBANK_BLOB_OFFSET);
    ZmBankStore_ServerLog(va((char *)"[zm bank] client %d brought %d saved value(s)\n", clientNum, taken));
}

// The script's own path of the two: PlayerStatsByMap, <map>, depositBox or
// PlayerStatsByMap, <map>, weaponLocker, <field>. Anything else stays retail's.
static bool ZmBankStore_ParsePath(uint count, char **map, char **field)
{
    static const char *const s_lockerFields[] = {"name", "lh_clip", "clip", "stock", "alt_clip", "alt_stock"};
    uint i;
    char *group;

    if (count != 3 && count != 4) {
        return false;
    }
    for (i = 0; i < count; ++i) {
        if (Scr_GetType(SCRIPTINSTANCE_SERVER, i) != 2) {
            return false;
        }
    }
    if (I_stricmp(Scr_GetString(SCRIPTINSTANCE_SERVER, 0), (char *)"PlayerStatsByMap") != 0) {
        return false;
    }
    *map = Scr_GetString(SCRIPTINSTANCE_SERVER, 1);
    group = Scr_GetString(SCRIPTINSTANCE_SERVER, 2);
    if (count == 3) {
        *field = (char *)"depositBox";
        return I_stricmp(group, *field) == 0;
    }
    if (I_stricmp(group, (char *)"weaponLocker") != 0) {
        return false;
    }
    *field = Scr_GetString(SCRIPTINSTANCE_SERVER, 3);
    for (i = 0; i < sizeof(s_lockerFields) / sizeof(s_lockerFields[0]); ++i) {
        if (I_stricmp(*field, (char *)s_lockerFields[i]) == 0) {
            return true;
        }
    }
    return false;
}

static ZmBankEntry *ZmBankStore_ServerFind(int clientNum, ulong64 xuid, const char *map, const char *field)
{
    int i;
    for (i = 0; i < s_zmBankServerCount; ++i) {
        ZmBankServerEntry *server = &s_zmBankServer[i];
        if (server->clientNum == clientNum && server->entry.xuid == xuid &&
            I_stricmp(server->entry.map, (char *)map) == 0 && I_stricmp(server->entry.field, (char *)field) == 0) {
            return &server->entry;
        }
    }
    return (ZmBankEntry *)0;
}

#define ZMBANK_PERS_MAP "_pers"
#define ZMBANK_SQ_MAP "_sq"
static bool s_zmBankPersReported;
static bool s_zmBankSqReported;

// A permaperk's progress stat: "pers_<name>", short enough for the table.
static bool ZmBankStore_IsPersStat(const char *name)
{
    return name != (const char *)0 && name[0] == 'p' && name[1] == 'e' && name[2] == 'r' && name[3] == 's' &&
           name[4] == '_' && name[5] != '\0' && strlen((uchar *)name) < ZMBANK_FIELD_LEN;
}

static bool ZmBankStore_HasPrefix(const char *name, const char *prefix)
{
    if (name == (const char *)0) {
        return false;
    }
    for (; *prefix != '\0'; ++name, ++prefix) {
        char letter = *name;
        if (letter >= 'A' && letter <= 'Z') {
            letter = (char)(letter - 'A' + 'a');
        }
        if (letter != *prefix) {
            return false;
        }
    }
    return true;
}

// A navcard/sidequest stat: navcard_held_zm_*, navcard_applied_zm_* or sq_* (Die Rise/Buried sidequests).
static bool ZmBankStore_IsSqStat(const char *name)
{
    return name != (const char *)0 && strlen((uchar *)name) < ZMBANK_FIELD_LEN &&
           (ZmBankStore_HasPrefix(name, "navcard_held_") || ZmBankStore_HasPrefix(name, "navcard_applied_") ||
            ZmBankStore_HasPrefix(name, "sq_"));
}

// PlayerStatsList, pers_<name> / navcard or sq stat, StatValue (the first `count` parameters, strings).
static bool ZmBankStore_ParseGlobalPath(uint count, char **field, const char **map)
{
    uint i;

    if (count != 3) {
        return false;
    }
    for (i = 0; i < 3; ++i) {
        if (Scr_GetType(SCRIPTINSTANCE_SERVER, i) != 2) {
            return false;
        }
    }
    if (I_stricmp(Scr_GetString(SCRIPTINSTANCE_SERVER, 0), (char *)"PlayerStatsList") != 0 ||
        I_stricmp(Scr_GetString(SCRIPTINSTANCE_SERVER, 2), (char *)"StatValue") != 0) {
        return false;
    }
    *field = Scr_GetString(SCRIPTINSTANCE_SERVER, 1);
    if (ZmBankStore_IsPersStat(*field)) {
        *map = ZMBANK_PERS_MAP;
        return true;
    }
    if (ZmBankStore_IsSqStat(*field)) {
        *map = ZMBANK_SQ_MAP;
        return true;
    }
    return false;
}

static void ZmBankStore_NotePers(void)
{
    if (!s_zmBankPersReported) {
        s_zmBankPersReported = true;
        ZmBankStore_ServerLog((sSessionModeState & 4) != 0 ? "[zm bank] saving permaperk progress (UNC session)\n"
                                                            : "[zm bank] saving permaperk progress offline\n");
    }
}

static void ZmBankStore_NoteSq(void)
{
    if (!s_zmBankSqReported) {
        s_zmBankSqReported = true;
        ZmBankStore_ServerLog((sSessionModeState & 4) != 0 ? "[zm bank] saving navcard/sidequest progress (UNC session)\n"
                                                            : "[zm bank] saving navcard/sidequest progress offline\n");
    }
}

static ZmBankEntry *ZmBankStore_ServerFind(int clientNum, ulong64 xuid, const char *map, const char *field);
static void ZmBankStore_ServerStore(int clientNum, ulong64 xuid, const char *map, const char *field, char *value);

// GScr_GetDStat: true when this was one of the two, and its value is on the stack.
bool __cdecl ZmBankStore_GetStat(int clientNum)
{
    char *map;
    char *field;
    const char *globalMap;
    const ZmBankEntry *entry;
    ulong64 xuid;

    if (!ZmBankStore_PersActive()) {
        return false;
    }
    if (ZmBankStore_ParseGlobalPath(gScrVmPub[0].outparamcount, &field, &globalMap)) {
        xuid = svs.xuids[clientNum];
        if (xuid == 0) {
            return false;
        }
        if (I_stricmp((char *)globalMap, (char *)ZMBANK_PERS_MAP) == 0) {
            ZmBankStore_NotePers();
        } else {
            ZmBankStore_NoteSq();
        }
        entry = ZmBankStore_ServerFind(clientNum, xuid, globalMap, field);
        Scr_AddInt(SCRIPTINSTANCE_SERVER, entry != (const ZmBankEntry *)0 ? atoi((char *)entry->value) : 0);
        return true;
    }
    if (!ZmBankStore_ParsePath(gScrVmPub[0].outparamcount, &map, &field)) {
        return false;
    }
    xuid = svs.xuids[clientNum];
    if (xuid == 0) {
        return false;
    }
    entry = ZmBankStore_ServerFind(clientNum, xuid, map, field);
    if (I_stricmp(field, (char *)"name") == 0) {
        Scr_AddString(SCRIPTINSTANCE_SERVER, entry != (const ZmBankEntry *)0 ? (char *)entry->value : (char *)"");
    } else {
        Scr_AddInt(SCRIPTINSTANCE_SERVER, entry != (const ZmBankEntry *)0 ? atoi((char *)entry->value) : 0);
    }
    return true;
}

// GScr_SetDStat: true when this was one of the two.
bool __cdecl ZmBankStore_SetStat(int clientNum)
{
    char *map;
    char *field;
    char value[ZMBANK_VALUE_LEN];
    uint valueIndex;
    int type;
    int i;
    ulong64 xuid;
    const char *globalMap;

    if (!ZmBankStore_PersActive() || gScrVmPub[0].outparamcount < 1) {
        return false;
    }
    valueIndex = gScrVmPub[0].outparamcount - 1;
    if (ZmBankStore_ParseGlobalPath(valueIndex, &field, &globalMap)) {
        map = (char *)globalMap;   // a permaperk's progress or a navcard/sidequest stat
        if (I_stricmp((char *)globalMap, (char *)ZMBANK_PERS_MAP) == 0) {
            ZmBankStore_NotePers();
        } else {
            ZmBankStore_NoteSq();
        }
    } else if (!ZmBankStore_ParsePath(valueIndex, &map, &field)) {
        return false;
    }
    xuid = svs.xuids[clientNum];
    if (xuid == 0) {
        return false;
    }
    type = Scr_GetType(SCRIPTINSTANCE_SERVER, valueIndex);
    if (type == 2) {
        I_strncpyz(value, Scr_GetString(SCRIPTINSTANCE_SERVER, valueIndex), sizeof(value));
    } else if (type == 6) {
        _snprintf(value, sizeof(value) - 1, "%d", (int)Scr_GetFloat(SCRIPTINSTANCE_SERVER, valueIndex));
        value[sizeof(value) - 1] = '\0';
    } else if (type == 7) {
        _snprintf(value, sizeof(value) - 1, "%d", Scr_GetInt(SCRIPTINSTANCE_SERVER, valueIndex));
        value[sizeof(value) - 1] = '\0';
    } else {
        // weapondata fields a weapon doesn't have
        I_strncpyz(value, (char *)"0", sizeof(value));
    }
    for (i = 0; value[i] != '\0'; ++i) {
        if (value[i] == ' ' || value[i] == '\n' || value[i] == '\r' || value[i] == '"' || value[i] == '%') {
            value[i] = '_';
        }
    }
    ZmBankStore_ServerStore(clientNum, xuid, map, field, value);
    return true;
}

// GScr_AddPlayerStat / GScr_AddPlayerStatWithGameType (the global stat): addplayerstat("pers_<name>", n), a
// permaperk's progress (incpersstat). true: added to the table; the retail path writes nothing offline.
bool __cdecl ZmBankStore_AddPlayerStat(int clientNum)
{
    const ZmBankEntry *entry;
    char *field;
    char value[ZMBANK_VALUE_LEN];
    int type;
    int add;
    ulong64 xuid;

    if (!ZmBankStore_PersActive() || gScrVmPub[0].outparamcount != 2 || Scr_GetType(SCRIPTINSTANCE_SERVER, 0) != 2) {
        return false;
    }
    field = Scr_GetString(SCRIPTINSTANCE_SERVER, 0);
    if (!ZmBankStore_IsPersStat(field)) {
        return false;
    }
    xuid = svs.xuids[clientNum];
    if (xuid == 0) {
        return false;
    }
    type = Scr_GetType(SCRIPTINSTANCE_SERVER, 1);
    if (type == 7) {
        add = Scr_GetInt(SCRIPTINSTANCE_SERVER, 1);
    } else if (type == 6) {
        add = (int)Scr_GetFloat(SCRIPTINSTANCE_SERVER, 1);
    } else {
        return false;
    }
    ZmBankStore_NotePers();
    entry = ZmBankStore_ServerFind(clientNum, xuid, ZMBANK_PERS_MAP, field);
    _snprintf(value, sizeof(value) - 1, "%d", (entry != (const ZmBankEntry *)0 ? atoi((char *)entry->value) : 0) + add);
    value[sizeof(value) - 1] = '\0';
    ZmBankStore_ServerStore(clientNum, xuid, ZMBANK_PERS_MAP, field, value);
    return true;
}

// GScr_AddDStat: add_global_stat("navcard/sq stat", n), a sidequest counter (map "_sq"). true: added
// to the table; the retail path writes nothing offline.
bool __cdecl ZmBankStore_AddDStat(int clientNum)
{
    const ZmBankEntry *entry;
    char *field;
    const char *map;
    char value[ZMBANK_VALUE_LEN];
    int type;
    int add;
    uint valueIndex;
    ulong64 xuid;

    if (!ZmBankStore_PersActive() || gScrVmPub[0].outparamcount < 2) {
        return false;
    }
    valueIndex = gScrVmPub[0].outparamcount - 1;
    if (!ZmBankStore_ParseGlobalPath(valueIndex, &field, &map) ||
        I_stricmp((char *)map, (char *)ZMBANK_SQ_MAP) != 0) {
        return false;
    }
    xuid = svs.xuids[clientNum];
    if (xuid == 0) {
        return false;
    }
    type = Scr_GetType(SCRIPTINSTANCE_SERVER, valueIndex);
    if (type == 7) {
        add = Scr_GetInt(SCRIPTINSTANCE_SERVER, valueIndex);
    } else if (type == 6) {
        add = (int)Scr_GetFloat(SCRIPTINSTANCE_SERVER, valueIndex);
    } else {
        return false;
    }
    ZmBankStore_NoteSq();
    entry = ZmBankStore_ServerFind(clientNum, xuid, ZMBANK_SQ_MAP, field);
    _snprintf(value, sizeof(value) - 1, "%d", (entry != (const ZmBankEntry *)0 ? atoi((char *)entry->value) : 0) + add);
    value[sizeof(value) - 1] = '\0';
    ZmBankStore_ServerStore(clientNum, xuid, ZMBANK_SQ_MAP, field, value);
    return true;
}

// A changed value: into the server's table, and back to its owner as server command 'Q'.
static void ZmBankStore_ServerStore(int clientNum, ulong64 xuid, const char *map, const char *field, char *value)
{
    char xuidText[32];
    ZmBankEntry *entry;

    entry = ZmBankStore_ServerFind(clientNum, xuid, map, field);
    if (entry == (ZmBankEntry *)0) {
        if (s_zmBankServerCount >= ZMBANK_MAX_ENTRIES) {
            ZmBankStore_ServerLog("[zm bank] the server's table is full\n");
            return;
        }
        s_zmBankServer[s_zmBankServerCount].clientNum = clientNum;
        entry = &s_zmBankServer[s_zmBankServerCount++].entry;
        entry->xuid = xuid;
        I_strncpyz(entry->map, (char *)map, ZMBANK_MAP_LEN);
        I_strncpyz(entry->field, (char *)field, ZMBANK_FIELD_LEN);
        entry->value[0] = '\0';
    } else if (strcmp((uchar *)entry->value, (uchar *)value) == 0) {
        return;
    }
    I_strncpyz(entry->value, value, ZMBANK_VALUE_LEN);
    _snprintf(xuidText, sizeof(xuidText) - 1, "%llx", (unsigned long long)xuid);
    xuidText[sizeof(xuidText) - 1] = '\0';
    ((void (__cdecl *)(client_t *, svscmd_type, char *, ...))&SV_SendServerCommand)
        (svs.clients + clientNum, SV_CMD_RELIABLE, (char *)"%c %s %s %s %s", 'Q', xuidText, map, field,
         value[0] != '\0' ? value : "-");
}

// Scr_LoadScriptInternal: where the two scripts' code is, for the check below.
void __cdecl ZmBankStore_NoteScript(scriptInstance_t inst, const char *assetName, uchar *code, int len)
{
    static const char *const s_names[2] = {"_zm_banking.gsc", "_zm_weapon_locker.gsc"};
    int nameLen;
    int i;

    if (inst != SCRIPTINSTANCE_SERVER) {
        return;
    }
    nameLen = (int)strlen((uchar *)assetName);
    for (i = 0; i < 2; ++i) {
        int suffixLen = (int)strlen((uchar *)s_names[i]);
        if (nameLen >= suffixLen && I_stricmp((char *)assetName + nameLen - suffixLen, (char *)s_names[i]) == 0) {
            s_zmBankScriptStart[i] = code;
            s_zmBankScriptLen[i] = len;
        }
    }
}

// Scr_SessionModeIsOnlineGame: is the script asking one of the two? The VM stores
// the caller's position in its frame before it calls a builtin.
bool __cdecl ZmBankStore_CallerWantsOnline(void)
{
    const uchar *pos;
    int i;

    if (!ZmBankStore_Active() || gScrVmPub[0].function_frame == (function_frame_t *)0) {
        return false;
    }
    pos = gScrVmPub[0].function_frame->fs.pos;
    for (i = 0; i < 2; ++i) {
        if (s_zmBankScriptStart[i] != (uchar *)0 && pos > s_zmBankScriptStart[i] &&
            pos <= s_zmBankScriptStart[i] + s_zmBankScriptLen[i]) {
            if (!s_zmBankScriptReported[i]) {
                s_zmBankScriptReported[i] = true;
                ZmBankStore_ServerLog(i == 0 ? "[zm bank] saving the bank offline\n" : "[zm bank] saving the weapon locker offline\n");
            }
            return true;
        }
    }
    return false;
}
