// ============================================================================
// NOT RETAIL: direct connections without Demonware (connect <host>[:port]).
//
// Retail PC BO2 joins a game only through the party: CL_ConnectFromParty
// (cl_main 004e2d20) gets the host's XSESSION_INFO, registers its Demonware
// endpoint (Xenon_RegisterRemoteXenon -> dwCommonAddrToNetadr) and starts the
// Quake 3 handshake on that endpoint. t6mp's console `connect` (CL_Connect_f
// 005bdba0) is not transcribed, and with Demonware offline there is no endpoint
// to give it anyway.
//
// The handshake itself is transport-neutral and fully present:
//   client CL_CheckForResend (CA_CONNECTING)  -> "getchallenge"
//   server SV_GetChallenge                    -> "challengeResponse <n>"
//   client CA_CHALLENGING                     -> connect "<userinfo>"
//   server SV_DirectConnect                   -> "connectResponse" (a client
//          outside the party takes any free slot, see "Not invited")
//   then stats and the gamestate.
// What the party adds is the map: the host's "go" tells the members the map and
// game type, and t6mp's CL_ConnectFromParty (0056a3xx) marks the level as
// preloaded (clientUIActives flags bit 3) and preloads it (00579ee0) before the
// gamestate, whose first check reads configStrings_<map>.csv out of it.
// So this file supplies the carrier, the question and the entry point:
//   * hooks for Sys_SendPacket / Sys_GetPacket (win_net.cpp) that move
//     "direct" addresses (NET_MakeDirectAdr_NotRetail) over the UDP socket of
//     net_direct_socket.cpp;
//   * `connect`: "getinfo <challenge>" to the server (SVC_Info answers with the
//     map, game type and start location), then CL_ConnectFromParty's work for
//     the local client minus the Demonware / XNADDR part, with the preload.
//
// The socket opens on the first `connect`, or when this game runs a server
// (hosting a lobby), on net_port (4976; 4977..4979 when taken). net_direct 0
// keeps it closed (retail behaviour). The Windows firewall asks once, on the
// first open; hosting needs "allow". Hosting checks it (net_direct_firewall.cpp)
// and `firewall` adds the rule.
// ============================================================================

#include "full_prelude.h"
#include "net_direct_socket.h"
#include "net_direct_nat.h"
#include "net_direct_firewall.h"
#include "net_direct_dht.h"
#include "net_direct_join.h"
#include "net_direct_index.h"
#include "net_direct_mod.h"
#include "unc_migration_listing.h"
#include "unc_net_version.h"
#include "migration_admission.h"
#include "client_content.h"
#include "../cl_party_pc/cl_matchmaking.h"

#if BO2_NOT_RETAIL // NOT RETAIL: direct UDP transport and `connect`

// Engine side (Engine/src/platform/win_net.cpp, cscr_memorytree.cpp).
extern int (__cdecl *g_netDirectRecv_NotRetail)(netadr_t *from, uchar *data, int maxsize);
extern int (__cdecl *g_netDirectSend_NotRetail)(netadr_t *to, uchar *data, int length);
bool NET_IsDirectAdr_NotRetail(netadr_t *adr);
void NET_MakeDirectAdr_NotRetail(netadr_t *adr, uint ip, ushort port, netsrc_t localNetID);
void MT_DiagPrint_NotRetail(const char *line);

/* NOT RETAIL (2026-12-05, host migration groundwork): the build the host advertised in its
   game-state info string (sv_client.cpp, key uncVer). Zero when the host never sent one -- a
   retail host or a fork build older than this handshake. The migration gate below is the
   caller that must never guess: a restore replays this build's own checkpoint layout. */
unsigned UNC_NetHostVersion()
{
    if (!cls.gameState.stringData) return 0;
    char *systemInfo = cls.gameState.stringData + cls.gameState.stringOffsets[1];
    if (!systemInfo[0]) return 0;
    const char *text = Info_ValueForKey(systemInfo, (char *)UNC_NET_VERSION_INFO_KEY);
    unsigned version = 0;
    for (const char *c = text; c && *c; ++c) {
        if (*c < '0' || *c > '9') return 0;
        version = version * 10 + (unsigned)(*c - '0');
        if (version > 100000000u) return 0;
    }
    return version;
}

// ANDROIDHOST-20261217: see unc_net_version.h.
bool UNC_NetHostIsAndroidFork()
{
    if (!cls.gameState.stringData) return false;
    char *systemInfo = cls.gameState.stringData + cls.gameState.stringOffsets[1];
    if (!systemInfo[0]) return false;
    const char *version = Info_ValueForKey(systemInfo, (char *)UNC_NET_VERSION_INFO_KEY);
    if (version && version[0]) return false;
    const char *unlock = Info_ValueForKey(systemInfo, (char *)"uncUnlock");
    return unlock && unlock[0];
}

unsigned UNC_NetHostVersionForChecks()
{
    const unsigned version = UNC_NetHostVersion();
    return !version && UNC_NetHostIsAndroidFork() ? UNC_NET_VERSION : version;
}

bool UNC_NetHostVersionCurrent()
{
    return UNCNet_VersionRelation(UNC_NetHostVersionForChecks()) == UNC_NET_VERSION_SAME;
}

void UNC_NetAnnounceHostVersion()
{
    static unsigned reported = ~0u;
    const unsigned version = UNC_NetHostVersion();
    if (reported == version) return;
    reported = version;
    char line[128];
    if (!version && UNC_NetHostIsAndroidFork())   // ANDROIDHOST-20261217
        Com_sprintf(line, sizeof(line), "[unc-version] host is an Android build (no uncVer): treated as this build %u\n",
                    UNC_NET_VERSION);
    else
        Com_sprintf(line, sizeof(line), "[unc-version] host build %u is %s (this build %u)\n",
                    version, UNCNet_VersionRelationText(version), UNC_NET_VERSION);
    Com_Printf(0, (char *)"%s", line);
    MT_DiagPrint_NotRetail(line);
}

static dvar_t *netdirect_enabled;
static cmd_function_s netdirect_connectCmd;
static cmd_function_s netdirect_disconnectCmd;
static volatile int netdirect_reported;   // 1 = open reported, 2 = failure reported

static int NetDirect_Cmd_Argc(void)
{
    // Inlined Cmd_Argc, as content_pc/content_client.cpp reads it.
    CmdArgs *args = *(CmdArgs **)(*(int *)(*(int *)ThreadLocalStoragePointer + 0x14) + 0x10);
    return args->argc[args->nesting];
}

static bool NetDirect_ServerRunning(void)
{
    return com_sv_running != (dvar_t *)0 && Dvar_GetBool(com_sv_running);
}

// A game lobby this game hosts (the party, before and between matches): others
// join it with `join` (ONLINE_ROADMAP.md O2).
static bool NetDirect_HostingLobby(void)
{
    return g_lobbyData.party_systemActive == 1 && g_lobbyData.areWeHost != 0 && g_lobbyData.inParty != 0;
}

// The SPLIT-SCREEN button's OFFLINE lobby and match (splitscreen_match without splitscreen_online,
// lui_pc/lui_inject_local_match.cpp). Its two players share this device, so it is neither listed on UNC
// nor open to joins from elsewhere (no socket, invite code, UPnP or join keys), and it reports no
// presence. SPLIT-SCREEN > ONLINE (splitscreen_online) is a UNC lobby like any other.
static bool NetDirect_SplitScreenMatch(void)
{
    static dvar_t *s_splitMatch;
    static dvar_t *s_splitOnline;
    if (s_splitMatch == (dvar_t *)0) {
        s_splitMatch = Dvar_FindVar((char *)"splitscreen_match");
    }
    if (s_splitOnline == (dvar_t *)0) {
        s_splitOnline = Dvar_FindVar((char *)"splitscreen_online");
    }
    return s_splitMatch != (dvar_t *)0 && Dvar_GetBool(s_splitMatch) &&
           !(s_splitOnline != (dvar_t *)0 && Dvar_GetBool(s_splitOnline));
}

// A server or a lobby that can take players from elsewhere: running, and its
// lobby has room for more than one (the SOLO button sets party_maxplayers 1).
static bool NetDirect_PersistentHost(void);

static bool NetDirect_HostingForOthers(void)
{
    return !NetDirect_SplitScreenMatch() &&
           (NetDirect_ServerRunning() || NetDirect_HostingLobby() || NetDirect_PersistentHost()) && party_maxplayers != (dvar_t *)0 &&
           Dvar_GetInt(party_maxplayers) > 1;
}

// ---------------------------------------------------------------------------
// The server indexer (SERVER_INDEXER_DESIGN.md, net_direct_index.cpp): a host
// with net_index_publish 1 lists its lobby; `servers` shows the list and
// `joinserver <#>` joins through the indexer, which asks the host to punch the
// way open (and gives a relay port when the direct way stays shut).
// ---------------------------------------------------------------------------
#define NETDIRECT_SERVERS_CMD "_netdirect_servers"
#define NETDIRECT_JOINSERVER_CMD "_netdirect_joinserver"
#define NETDIRECT_QUERY_TRIES_INDEX 8   // seconds of getinfo once the indexer asked the host to punch
#define NETDIRECT_JOIN_RETRIES_INDEX 8  // seconds of joinParty, the same
#define NETDIRECT_INDEX_POLL_MS 500
#define NETDIRECT_INDEX_PING_MS 4000 // hidden-host setup excluded from the measured RTT

// The list filter and the heartbeat's mode: the build, since the session-mode
// bits are not set yet at the main menu, where the browser runs.
#if BO2_ZM
#define NETDIRECT_GAME_MODE "zm"
#else
#define NETDIRECT_GAME_MODE "mp"
#endif

// The device this build reports to the indexer (its player and server counts by device). The T6_NX
// guest serves both Android and the Switch, so a port's build names itself, e.g.
// -DT6_INDEX_PLATFORM="\"android\"" or "\"switch\""; net_index_platform overrides it at run time.
#if defined(T6_INDEX_PLATFORM)
#define NETDIRECT_PLATFORM T6_INDEX_PLATFORM
#elif defined(T6_NX)
#define NETDIRECT_PLATFORM "nx"
#else
#define NETDIRECT_PLATFORM "pc"
#endif

// The protocol this build presents in the heartbeat and the list filter. The Wii U-host
// crossplay gate (CROSSPLAY_DIRECT_PATH_PLAN.md), when present, defines it in full_prelude.h.
#ifndef BO2_NET_PROTOCOL
#define BO2_NET_PROTOCOL 0x82b
#endif

// What the SERVER BROWSER menu shows (lui_pc/lui_inject_server_browser.cpp):
// the generation bumps whenever a list arrives or a request fails.
static int netdirect_uiGen;
static bool netdirect_uiBusy;
static char netdirect_uiError[128];
static char netdirect_uiJoin[192];

static void NetDirect_UiJoinText(const char *text)
{
    I_strncpyz(netdirect_uiJoin, (char *)text, (int)sizeof(netdirect_uiJoin));
}

#ifdef T6_NX
static dvar_t *netdirect_lanOnly; // Session state, never archived; ONLINE restores UNC.
#endif
static bool NetDirect_LanOnly(void)
{
#ifdef T6_NX
    return netdirect_lanOnly != 0 && Dvar_GetBool(netdirect_lanOnly);
#else
    return false;
#endif
}
static dvar_t *netdirect_index;          // the indexer, "host[:port]"
static dvar_t *netdirect_indexPublish;   // list this game's lobby while it hosts one
static dvar_t *netdirect_indexName;      // the lobby's name in the list
static dvar_t *netdirect_indexPin;       // a private lobby's PIN (4 digits; "" = public)
static dvar_t *netdirect_indexShowIp;    // let the list show this host's address (dedicated servers)
static dvar_t *netdirect_matchmakingPlaylist; // empty for ordinary hosted sessions
static dvar_t *netdirect_indexMenuHost;  // the SERVER BROWSER's HOST SERVER LOBBY: list the lobby it opened
static dvar_t *netdirect_indexUid;       // this install's player id (random, saved): bans and unique counts
static dvar_t *netdirect_indexPlatform;  // the device reported to the indexer (NETDIRECT_PLATFORM)
static dvar_t *netdirect_indexPresence;  // tell the indexer this game is online (its player counts)
static dvar_t *netdirect_wwwBaseUrl;     // sv_wwwBaseURL: where players without this host's mod download it
static volatile LONG netdirect_indexPollTime;
// The server this game joined through `joinserver`, for presence; dropped once the game has been
// back in the menus for NETDIRECT_INDEX_LEFT_MS (a join takes a few seconds to leave the menus).
#define NETDIRECT_INDEX_LEFT_MS 15000
static char netdirect_indexServer[8];
static LONG netdirect_indexServerMenuSince;
// HOST SERVER LOBBY lists only the lobby it opened: once that lobby has been
// hosted and then not for NETDIRECT_INDEX_MENUHOST_END_MS (the host left it),
// net_index_menuhost goes back to 0, so a later CREATE GAME stays unlisted. The
// grace period covers the lobby-to-match hand-over.
#define NETDIRECT_INDEX_MENUHOST_END_MS 10000
static bool netdirect_indexMenuHostSeen;
static LONG netdirect_indexMenuHostIdleSince;
// The transferred listing belongs to this match. The player's archived host
// settings still apply the next time they choose to host their own game.
static UNC_MigrationListing netdirect_migratedListing;
static bool netdirect_listingOverride;
static bool netdirect_listingWasHosting;
static unsigned netdirect_listingRevision;
static volatile LONG netdirect_listingLock;
struct NetDirectListingGuard {
    NetDirectListingGuard() { while (InterlockedCompareExchange((LONG *)&netdirect_listingLock, 1, 0)) {} }
    ~NetDirectListingGuard() { InterlockedExchange((LONG *)&netdirect_listingLock, 0); }
};

static bool NetDirect_ListingOverride(UNC_MigrationListing &listing, unsigned *revision = nullptr)
{
    NetDirectListingGuard guard;
    if (revision) *revision = netdirect_listingRevision;
    if (netdirect_listingOverride) listing = netdirect_migratedListing;
    return netdirect_listingOverride;
}

static bool NetDirect_WantsListing()
{
    NetDirectListingGuard guard;
    if (netdirect_listingOverride) return netdirect_migratedListing.advertised;
    return (netdirect_indexMenuHost && Dvar_GetBool(netdirect_indexMenuHost)) ||
           (netdirect_indexPublish && Dvar_GetBool(netdirect_indexPublish));
}

// Sleeping is the normal lobby state during map load/unload. Keep the same
// UNC registration until the host actually leaves the party, including full lobbies.
static bool NetDirect_PersistentHost(void)
{
    return !NetDirect_SplitScreenMatch() && g_lobbyData.inParty != 0 && g_lobbyData.areWeHost != 0 &&
           NetDirect_WantsListing();
}

static bool NetDirect_UncLobby(void)
{
    return !NetDirect_LanOnly() && g_lobbyData.inParty != 0 &&
           (NetDirect_PersistentHost() || (g_lobbyData.areWeHost == 0 && netdirect_indexServer[0] != '\0'));
}

static void NetDirect_ReadyCounts(int *ready, int *total)
{
    *ready = *total = 0;
    for (int i = 0; i < 18; ++i) {
        PartyMember *member = &g_lobbyData.partyMembers[i];
        if (member->status < 2) continue;
        ++*total;
        bool readyState = Live_XUIDIsLocalPlayer(member->player) ? g_lobbyData.ready : member->isReady;
        if (member->status > 2 && readyState) ++*ready;
    }
}

// Sys_Milliseconds, the clock gameStartTime counts in (the engine inlines it; cl_party_join_client.cpp).
static int NetDirect_PartyMilliseconds(void)
{
    if (initialized__029e8da4 == 0) {
        sys_timeBase = timeGetTime();
        initialized__029e8da4 = 1;
    }
    return (int)(timeGetTime() - (DWORD)sys_timeBase);
}

// The match is starting. Only the host clears readyToStart and gameStartTime (cl_party_frame.cpp):
// a party client keeps the host's last values, so after a countdown (or a match) they stay set
// there and its READY UP stayed disabled. A client counts as starting only while the host's
// countdown is still running.
static bool NetDirect_LobbyStarting(void)
{
    if (g_lobbyData.areWeHost != 0) return g_lobbyData.hostData.readyToStart || g_lobbyData.gameStartTime != 0;
    return g_lobbyData.gameStartTime != 0 && g_lobbyData.gameStartTime - NetDirect_PartyMilliseconds() >= 0;
}

static const char *NetDirect_LobbyPhase(void)
{
    if (NetDirect_ServerRunning()) return "play";
    if (NetDirect_LobbyStarting()) return "start";
    if (g_lobbyData.party_systemActive == 0 && g_lobbyData.inParty != 0) return "return";
    int ready, total;
    NetDirect_ReadyCounts(&ready, &total);
    if (NETDIRECT_GAME_MODE[0] == 'z' && NetDirect_UncLobby() && total > 0 && ready == total) return "ready";
    return "wait";
}

extern "C" const char *NetDirect_Ui_LobbyStatus(int *ready, int *total, int *mine, int *canStart)
{
    NetDirect_ReadyCounts(ready, total);
    *mine = g_lobbyData.ready ? 1 : 0;
    *canStart = 1; // Readiness is advisory; native lobby rules control starting.
    return NetDirect_LobbyPhase();
}

static void NetDirect_ReadySelectionFrame(void)
{
    static char previous[192];
    static bool tracked;
    if (NETDIRECT_GAME_MODE[0] != 'z' || !NetDirect_UncLobby()) { tracked = false; return; }
    char selection[192];
    Com_sprintf(selection, (int)sizeof(selection), (char *)"%s/%s/%s",
                ui_mapname ? Dvar_GetString(ui_mapname) : "",
                ui_gametype ? Dvar_GetString(ui_gametype) : "",
                ui_zm_mapstartlocation ? Dvar_GetString(ui_zm_mapstartlocation) : "");
    if (tracked && I_strcmp(previous, selection) != 0) g_lobbyData.ready = false;
    I_strncpyz(previous, selection, (int)sizeof(previous));
    tracked = true;
}

extern "C" int NetDirect_Ui_ToggleReady(void)
{
    NetDirect_ReadySelectionFrame();
    if (NETDIRECT_GAME_MODE[0] != 'z' || !NetDirect_UncLobby() ||
        g_lobbyData.party_systemActive == 0 || NetDirect_ServerRunning() || NetDirect_LobbyStarting()) return 0;
    // Party_UpdateLocalClient copies this into the native replicated member.isReady field.
    g_lobbyData.ready = !g_lobbyData.ready;
    return 1;
}

static int NetDirect_PlayerSlot(const char *text)
{
    if (text == 0 || text[0] == '\0') return -1;
    unsigned long long xuid = 0;
    bool negative = text[0] == '-'; // retail formats XUIDs as signed %lld strings
    int start = negative ? 1 : 0;
    if (text[start] == '\0') return -1;
    for (int i = start; text[i]; ++i) {
        if (i - start >= 20 || text[i] < '0' || text[i] > '9') return -1;
        unsigned digit = (unsigned)(text[i] - '0');
        if (xuid > (~0ULL - digit) / 10) return -1;
        xuid = xuid * 10 + digit;
    }
    if (negative) {
        if (xuid > (1ULL << 63)) return -1;
        xuid = 0ULL - xuid;
    }
    for (int i = 0; i < 18; ++i) {
        if (g_lobbyData.partyMembers[i].status > 1 && g_lobbyData.partyMembers[i].player == xuid) return i;
    }
    return -1;
}

static bool NetDirect_MatchmakingSelected(void);

// MIGRATION-ROUTE-20261209 (SoldadoGhost): the hosted session's own origin (not the live index heartbeat, which
// the handoff retires): a Server Browser lobby wants a listing, a Matchmaking lobby has matchmaking selected.
extern "C" bool NetDirect_HostSessionIsOnline(void)
{
    return NetDirect_WantsListing() || NetDirect_MatchmakingSelected();
}

extern "C" bool NetDirect_MatchmakingBlocksHostKick(void)
{
    return !Com_IsDedicatedBuild_desc() && NetDirect_MatchmakingSelected();
}

extern "C" int NetDirect_Ui_Player(const char *xuid, int *ready, int *canKick)
{
    *ready = *canKick = 0;
    int slot = NetDirect_PlayerSlot(xuid);
    if (!NetDirect_UncLobby() || slot < 0) return 0;
    *ready = (Live_XUIDIsLocalPlayer(g_lobbyData.partyMembers[slot].player) ?
              g_lobbyData.ready : g_lobbyData.partyMembers[slot].isReady) ? 1 : 0;
    *canKick = NetDirect_HostingLobby() && !NetDirect_MatchmakingBlocksHostKick() && !NetDirect_ServerRunning() &&
               !g_lobbyData.hostData.readyToStart && g_lobbyData.gameStartTime == 0 &&
               !Live_XUIDIsLocalPlayer(g_lobbyData.partyMembers[slot].player);
    return 1;
}

extern "C" int NetDirect_Ui_Kick(const char *xuid)
{
    int ready, canKick;
    if (!NetDirect_Ui_Player(xuid, &ready, &canKick) || !canKick) return 0;
    int slot = NetDirect_PlayerSlot(xuid); // re-resolve identity; never act on a stale UI slot
    if (slot < 0) return 0;
    PartyHost_KickPlayer(&g_lobbyData, (ClientNum_t)slot, (char *)"EXE_PLAYERKICKED");
    return 1;
}

// The join `joinserver` started: `connect` / `join` run with launching set,
// and a direct way that never opens falls back to the relay once.
static struct {
    bool active;
    bool launching;
    bool relay;
    char id[8];
    char pin[8];             // a private lobby's PIN, as the player entered it ("" none)
    char target[64];
    netadr_t endpoint;
    char playlistRevision[17];
    bool playlistChecked;
    bool modChecked;
    bool autoGo;
    bool policyListRequested;
    DWORD playlistWait;
} netdirect_ixjoin;

// Keep the indexed destination while the normal match-end cleanup runs. If
// it removes our local party, rejoin the host's reopened lobby with the saved
// PIN and relay choice.
// The engine owns this optional callback, so dedicated/retail builds need no client dependency.
extern "C" void (*g_netDirectDisconnect_NotRetail)(const char *reason);
// NOT RETAIL: a versao do host para o award local de XP (live_stats.cpp), sem dependencia dedicada.
extern "C" unsigned (*g_uncNetHostVersion_NotRetail)();
extern "C" bool (*g_uncHostPrivateLobby_NotRetail)();   // PRIVATEXP-20261215: g_scr_main.cpp
extern "C" bool (*g_uncLobbyUnlockAllHost_NotRetail)();   // LOBBYUNLOCK-20261215: party.cpp
extern "C" int (*g_uncNetHostModded_NotRetail)();   // NOT RETAIL (2026-12-15, SoldadoGhost MODDED-XP): live_stats
extern "C" int CL_SplitGuest_HostBringsGuest_NotRetail(void);   // cl_splitscreen_guest.cpp: the lobby's own guest
static LONG netdirect_returnUntil;
static LONG netdirect_returnNext;
static bool netdirect_returnWaiting;
static void NetDirect_StartIndexJoin(const char *id, bool relay, const char *pin, bool modChecked = true, bool autoGo = false);
static void NetDirect_JoinStaleFrame(LONG now);
static bool NetDirect_FromOurServer(netadr_t *from);

static void NetDirect_MatchDisconnect(const char *reason)
{
    netdirect_returnUntil = 0;
    netdirect_returnWaiting = false;
    if (reason != (const char *)0 && I_stricmp((char *)reason, (char *)"EXE_MATCHENDED") == 0 &&
        netdirect_indexServer[0] != '\0' &&
        I_strcmp(netdirect_indexServer, netdirect_ixjoin.id) == 0 &&
        NetDirect_FromOurServer(&netdirect_ixjoin.endpoint)) {
        LONG now = (LONG)timeGetTime();
        netdirect_returnUntil = now + 60000;
        netdirect_returnNext = now + 2000;
        NetDirect_UiJoinText("Match finished; waiting for the host's lobby ...");
    }
}

static void NetDirect_ReturnFrame(LONG now)
{
    if (netdirect_returnUntil == 0) return;
    if (now - netdirect_returnUntil >= 0) {
        netdirect_returnUntil = 0;
        netdirect_returnWaiting = false;
        netdirect_ixjoin.active = false;
        NetDirect_UiJoinText("The host did not reopen its lobby. Select a lobby to join.");
        return;
    }
    if (com_errorEntered || !cls.uiStarted || NetDirect_ServerRunning() ||
        clientUIActives[0].connectionState != CA_DISCONNECTED ||
        netdirect_returnWaiting || now - netdirect_returnNext < 0) return;
    if (g_lobbyData.inParty != 0 && g_lobbyData.areWeHost == 0) {
        netdirect_returnUntil = 0;
        return;
    }
    // Local copies: StartIndexJoin writes the join record before sending it.
    char id[8], pin[8];
    I_strncpyz(id, netdirect_ixjoin.id, (int)sizeof(id));
    I_strncpyz(pin, netdirect_ixjoin.pin, (int)sizeof(pin));
    netdirect_returnWaiting = true;
    NetDirect_StartIndexJoin(id, netdirect_ixjoin.relay, pin);
}

// Connect_f / Join_f: true when `joinserver` launched this one (no DHT, short wait).
static bool NetDirect_IndexTakeLaunch(void)
{
    bool fromIndex = netdirect_ixjoin.launching;

    netdirect_ixjoin.launching = false;
    if (!fromIndex) {
        netdirect_returnUntil = 0;
        netdirect_indexServer[0] = '\0';
        netdirect_ixjoin.active = false;   // a manual connect / join replaces it
    }
    return fromIndex;
}

// An index join whose direct way got no answer: once more through the relay.
// True when it took over (the caller stops its own failure report).
static bool NetDirect_IndexFallback(const char *what)
{
    if (!netdirect_ixjoin.active) {
        return false;
    }
    if (netdirect_ixjoin.relay) {
        netdirect_ixjoin.active = false;
        Com_PrintError(0, (char *)"^1%s: %s did not answer through the relay either (the lobby may have just closed)\n",
                       what, netdirect_ixjoin.target);
        NetDirect_UiJoinText("No answer from the host, directly or through the relay. The lobby may have closed.");
        return true;
    }
    netdirect_ixjoin.relay = true;
    NetDirect_UiJoinText("The direct way did not open; trying through the relay ...");
    Com_Printf(0, (char *)"[index] %s: the direct way to %s did not open; trying through the indexer's relay\n", what,
               netdirect_ixjoin.target);
    MT_DiagPrint_NotRetail(va("[index] %s %s: direct failed, relay fallback\n", what, netdirect_ixjoin.target));
    NetDirectIndex_RequestJoin(netdirect_ixjoin.id, 1, netdirect_ixjoin.pin);
    netdirect_ixjoin.playlistChecked = false;
    netdirect_ixjoin.policyListRequested = false;
    Cbuf_AddText(LOCAL_CLIENT_0, (char *)"wait; " NETDIRECT_JOINSERVER_CMD "\n");
    return true;
}

#if !defined(T6_NX) || NX_DIAG
// The first packets each way, for the connection diagnostics in mt_diag.log.
// The console/log cost: every traced packet also prints its `sendto` result, so a join or a lobby
// return used to dump 1200 lines in a few seconds. The trace is for reading the handshake, so it keeps
// the first packets of the session and then only a handful per second per direction.
#define NETDIRECT_TRACE_PACKETS 400     // per direction, for the whole session
#define NETDIRECT_TRACE_PER_SECOND 6    // ... and no more than this many per second, per direction
static volatile LONG netdirect_traceSent;
static volatile LONG netdirect_traceRecv;
static volatile LONG netdirect_lastRecvTime;   // tick of the last packet from the wire (join diagnostics)
static volatile LONG netdirect_lastSendTime;   // ... and to it
static volatile LONG netdirect_traceWindowTick[2];    // 0 = sent, 1 = received
static volatile LONG netdirect_traceWindowCount[2];

// True when this packet was written to the trace (the caller prints its sendto result only then).
static bool NetDirect_TracePacket(volatile LONG *counter, const char *what, netadr_t *adr, uchar *data, int length)
{
    const int dir = what[0] == 's' ? 0 : 1;
    LONG now = (LONG)timeGetTime();

    if (dir == 0) {
        netdirect_lastSendTime = now != 0 ? now : 1;
    } else {
        netdirect_lastRecvTime = now != 0 ? now : 1;
    }
    if (InterlockedIncrement((LONG *)counter) > NETDIRECT_TRACE_PACKETS) {
        return false;
    }
    if (now - netdirect_traceWindowTick[dir] >= 1000) {
        netdirect_traceWindowTick[dir] = now;
        netdirect_traceWindowCount[dir] = 0;
    }
    if (InterlockedIncrement((LONG *)&netdirect_traceWindowCount[dir]) > NETDIRECT_TRACE_PER_SECOND) {
        return false;
    }
    // data: serverID short, localNetID byte (target << 4 | source), payload; an
    // out-of-band payload starts ffffffff then the command text.
    const char *text = (length > 7 && *(int *)(data + 3) == -1) ? (char *)(data + 7) : "";
    if (length >= 15 && I_strnicmp(const_cast<char *>(text), (char *)"connect ", 8) == 0) text = "connect";
    MT_DiagPrint_NotRetail(va("[netdirect] %s %d bytes %s %s, header %02x, text '%.24s'\n", what, length,
                              what[0] == 's' ? "to" : "from", NET_AdrToString(*adr),
                              length > 2 ? (int)data[2] : -1, text));
    return true;
}

// The first packet from each address, on the console too: the trace above stops
// after 40 packets, and "did not answer" alone cannot tell whether the packets
// reached this game. A race between the two reading threads only repeats a line.
#define NETDIRECT_SEEN_SOURCES 64
static unsigned __int64 netdirect_seen[NETDIRECT_SEEN_SOURCES];
static volatile LONG netdirect_seenCount;

static void NetDirect_NoteSource(netadr_t *from, uchar *data, int length)
{
    unsigned __int64 key = ((unsigned __int64)(from->field0_0x0).inaddr << 16) | from->port;
    LONG count = netdirect_seenCount;
    LONG slot;
    LONG i;
    char *line;

    for (i = 0; i < count && i < NETDIRECT_SEEN_SOURCES; ++i) {
        if (netdirect_seen[i] == key) {
            return;
        }
    }
    slot = InterlockedIncrement((LONG *)&netdirect_seenCount) - 1;
    if (slot >= NETDIRECT_SEEN_SOURCES) {
        return;
    }
    netdirect_seen[slot] = key;
    // Userinfo can carry a migration proof. Only log the OOB command word.
    unsigned commandLength = 0;
    const char *command = "";
    if (length > 7 && *(int *)(data + 3) == -1) {
        command = reinterpret_cast<const char *>(data + 7);
        while (commandLength < 24 && commandLength < static_cast<unsigned>(length - 7) &&
               static_cast<unsigned char>(command[commandLength]) > ' ' &&
               command[commandLength] != '"' && command[commandLength] != '\\')
            ++commandLength;
    }
    line = va("[netdirect] first packet from %s (%d bytes, '%.*s')\n", NET_AdrToString(*from), length,
              static_cast<int>(commandLength), command);
    Com_Printf(0, (char *)"%s", line);
    MT_DiagPrint_NotRetail(line);
}
#endif

// Opens the socket on net_port (or reports why not). Returns the bound port, 0 if closed.
static int NetDirect_Open(void)
{
    dvar_t *portVar;
    int basePort;
    int bound;
    char *line;

    bound = NetDirectSock_Port();
    if (bound != 0) {
        return bound;
    }
    if (netdirect_enabled != (dvar_t *)0 && !Dvar_GetBool(netdirect_enabled)) {
        return 0;
    }
    portVar = Dvar_FindVar((char *)"net_port");
    // net_port is latched (flags 0x20): `net_port 4990` in the console only sets
    // the latched value, which retail applies on the next start. The socket opens
    // later than that (first `connect` or hosting), so it takes the latched one.
    basePort = portVar != (dvar_t *)0 ? portVar->latched.integer : NETDIRECT_DEFAULT_PORT;
    bound = NetDirectSock_Open(basePort);
    if (bound!=0) NetDirectIndex_SocketChanged();
    if (bound != 0 && netdirect_reported != 1) {
        netdirect_reported = 1;
        line = va("[netdirect] UDP socket open on port %d%s\n", bound,
                  bound != basePort ? " (net_port was taken)" : "");
        Com_Printf(0, (char *)"%s", line);
        MT_DiagPrint_NotRetail(line);
    } else if (bound == 0 && netdirect_reported == 0) {
        netdirect_reported = 2;
        line = va("^1[netdirect] no UDP socket on ports %d..%d: %s\n", basePort,
                  basePort + NETDIRECT_PORT_TRIES - 1, NetDirectSock_LastError());
        Com_PrintError(0, (char *)"%s", line);
        MT_DiagPrint_NotRetail(line);
    }
    return bound;
}

// ---------------------------------------------------------------------------
// The server query of `connect`: "getinfo <challenge>" -> "infoResponse\n<info>"
// (SVC_Info). A party member is told the map and game type by the host before it
// connects and preloads the level (t6mp CL_ConnectFromParty 0056a48f ->
// 00579ee0); a direct client asks the server for them the Quake 3 way.
// ---------------------------------------------------------------------------
#define NETDIRECT_QUERY_TRIES 4
#define NETDIRECT_QUERY_TRIES_DHT 45   // with a join request out: the host needs a DHT lookup to see it
#define NETDIRECT_QUERY_INTERVAL_MS 1000
#define NETDIRECT_QUERY_CMD "_netdirect_query"

enum {
    NETDIRECT_QUERY_IDLE = 0,
    NETDIRECT_QUERY_WAITING = 1,
    NETDIRECT_QUERY_ANSWERED = 2,
};

static struct {
    volatile LONG state;
    netadr_t adr;
    char target[256];
    char challenge[16];
    int tries;
    int lastSend;
    // No port given: the host may have bound net_port + 1..3 (its net_port was
    // taken, e.g. by a game that crashed and still holds it), so each try asks
    // all of NETDIRECT_DEFAULT_PORT .. + NETDIRECT_PORT_TRIES - 1 and the first
    // answer picks the port.
    bool scanPorts;
    unsigned short skipPort;   // this game's own socket on 127.x (not asked)
    bool viaDht;               // a join request is out for the host (net_direct_join.cpp)
    int maxTries;
    char response[1024];   // the info string after "infoResponse\n"
} netdirect_query;
static cmd_function_s netdirect_queryCmd;

// Recv hook side: keeps the answer to the pending query (any thread that reads
// packets) and tells the hook to drop it, so the engine's own infoResponse
// handling (the system-link browser) never sees it.
static bool NetDirect_TakeInfoResponse(netadr_t *from, uchar *data, int len)
{
    static const char prefix[] = "infoResponse\n";
    const char *text;
    int textLen;
    int i;

    // data: serverID short, localNetID byte, ffffffff, text, Sys_Checksum short.
    if (netdirect_query.state != NETDIRECT_QUERY_WAITING || len < 7 + (int)sizeof(prefix) + 2 ||
        *(int *)(data + 3) != -1) {
        return false;
    }
    if ((from->field0_0x0).inaddr != (netdirect_query.adr.field0_0x0).inaddr) {
        return false;
    }
    if (netdirect_query.scanPorts) {
        if (from->port < NETDIRECT_DEFAULT_PORT || from->port >= NETDIRECT_DEFAULT_PORT + NETDIRECT_PORT_TRIES) {
            return false;
        }
    } else if (from->port != netdirect_query.adr.port) {
        return false;
    }
    text = (const char *)(data + 7);
    textLen = len - 7 - 2;
    for (i = 0; prefix[i] != '\0'; ++i) {
        if (text[i] != prefix[i]) {
            return false;
        }
    }
    text += i;
    textLen -= i;
    if (textLen >= (int)sizeof(netdirect_query.response)) {
        textLen = (int)sizeof(netdirect_query.response) - 1;
    }
    for (i = 0; i < textLen && text[i] != '\0'; ++i) {
        netdirect_query.response[i] = text[i];
    }
    netdirect_query.response[i] = '\0';
    netdirect_query.adr.port = from->port;   // the port that answered (a scan picks it here)
    InterlockedExchange((LONG *)&netdirect_query.state, NETDIRECT_QUERY_ANSWERED);
    return true;
}

static void NetDirect_SendQuery(void)
{
    netadr_t adr;
    int i;

    netdirect_query.tries = netdirect_query.tries + 1;
    netdirect_query.lastSend = (int)timeGetTime();
    if (!netdirect_query.scanPorts) {
        NET_OutOfBandPrint(NS_CLIENT1, netdirect_query.adr, va("getinfo %s", netdirect_query.challenge));
        return;
    }
    for (i = 0; i < NETDIRECT_PORT_TRIES; ++i) {
        adr = netdirect_query.adr;
        adr.port = (ushort)(NETDIRECT_DEFAULT_PORT + i);
        if (adr.port != netdirect_query.skipPort) {
            NET_OutOfBandPrint(NS_CLIENT1, adr, va("getinfo %s", netdirect_query.challenge));
        }
    }
}

// ---------------------------------------------------------------------------
// `lan` (network plan phase 3): the matches on the local networks. Quake 3's
// localservers: "getinfo <challenge>" broadcast to net_port .. + 3 on every
// interface (a directed broadcast each, so a VPN adapter such as Radmin's
// 26.0.0.0/8 is asked too; 255.255.255.255 alone leaves on one interface only)
// and to 127.0.0.1 (two games on this PC); every infoResponse with the challenge
// is kept for NETDIRECT_LAN_WAIT_MS, then listed with the `connect` to type.
// ---------------------------------------------------------------------------
#define NETDIRECT_LAN_CMD "_netdirect_lan"
#define NETDIRECT_LAN_WAIT_MS 1500
#define NETDIRECT_LAN_RESEND_MS 600     // one more round, in case a broadcast was lost
#define NETDIRECT_LAN_MAX 32
#define NETDIRECT_LAN_IFACES 16

static struct {
    volatile LONG active;
    volatile LONG lock;   // the client and server threads both read packets
    char challenge[16];
    int start;
    bool resent;
    unsigned int localAddrs[NETDIRECT_LAN_IFACES];
    unsigned int broadcasts[NETDIRECT_LAN_IFACES];
    int ifaceCount;
    int count;
    struct {
        unsigned int ip;      // network order; this PC's own addresses become 127.0.0.1
        unsigned short port;  // host order
        char info[1024];
    } found[NETDIRECT_LAN_MAX];
} netdirect_lan;
static cmd_function_s netdirect_lanCmd;
static cmd_function_s netdirect_lanPollCmd;

static bool NetDirect_LanIsLocalAddr(unsigned int ip)
{
    int i;

    if ((ip & 0xffu) == 127u) {   // 127.x.x.x, network order
        return true;
    }
    for (i = 0; i < netdirect_lan.ifaceCount; ++i) {
        if (netdirect_lan.localAddrs[i] == ip) {
            return true;
        }
    }
    return false;
}

// Recv hook side: keeps an answer to the scan. The challenge is checked when
// the list is printed (main thread; Info_ValueForKey is not thread safe).
static bool NetDirect_TakeLanResponse(netadr_t *from, uchar *data, int len)
{
    static const char prefix[] = "infoResponse\n";
    const char *text;
    int textLen;
    unsigned int ip;
    int i;
    int slot;

    if (netdirect_lan.active == 0 || len < 7 + (int)sizeof(prefix) + 2 || *(int *)(data + 3) != -1) {
        return false;
    }
    text = (const char *)(data + 7);
    textLen = len - 7 - 2;
    for (i = 0; prefix[i] != '\0'; ++i) {
        if (text[i] != prefix[i]) {
            return false;
        }
    }
    text += i;
    textLen -= i;
    ip = (unsigned int)(from->field0_0x0).inaddr;
    if (NetDirect_LanIsLocalAddr(ip)) {
        if (from->port == (unsigned short)NetDirectSock_Port()) {
            return true;   // this game's own server answering its own broadcast
        }
        ip = 0x0100007fu;   // 127.0.0.1: one entry per local game, however it was reached
    }
    while (InterlockedCompareExchange((LONG *)&netdirect_lan.lock, 1, 0) != 0) {
        Sleep(0);
    }
    slot = -1;
    for (i = 0; i < netdirect_lan.count; ++i) {
        if (netdirect_lan.found[i].ip == ip && netdirect_lan.found[i].port == from->port) {
            break;
        }
    }
    if (i == netdirect_lan.count && netdirect_lan.count < NETDIRECT_LAN_MAX) {
        slot = netdirect_lan.count;
    }
    if (slot >= 0) {
        if (textLen >= (int)sizeof(netdirect_lan.found[0].info)) {
            textLen = (int)sizeof(netdirect_lan.found[0].info) - 1;
        }
        for (i = 0; i < textLen && text[i] != '\0'; ++i) {
            netdirect_lan.found[slot].info[i] = text[i];
        }
        netdirect_lan.found[slot].info[i] = '\0';
        netdirect_lan.found[slot].ip = ip;
        netdirect_lan.found[slot].port = from->port;
        netdirect_lan.count = slot + 1;
    }
    InterlockedExchange((LONG *)&netdirect_lan.lock, 0);
    return true;
}

static void NetDirect_LanSend(void)
{
    netadr_t adr;
    char text[64];   // not va(): every send's trace (NetDirect_SendHook) reuses va's buffers
    int i;
    int port;
    int ownPort = NetDirectSock_Port();

    Com_sprintf(text, (int)sizeof(text), (char *)"getinfo %s", netdirect_lan.challenge);
    for (port = NETDIRECT_DEFAULT_PORT; port < NETDIRECT_DEFAULT_PORT + NETDIRECT_PORT_TRIES; ++port) {
        NET_MakeDirectAdr_NotRetail(&adr, 0xffffffffu, (ushort)port, NS_SERVER);
        NET_OutOfBandPrint(NS_CLIENT1, adr, text);
        for (i = 0; i < netdirect_lan.ifaceCount; ++i) {
            if (netdirect_lan.broadcasts[i] != 0 && netdirect_lan.broadcasts[i] != 0xffffffffu) {
                NET_MakeDirectAdr_NotRetail(&adr, netdirect_lan.broadcasts[i], (ushort)port, NS_SERVER);
                NET_OutOfBandPrint(NS_CLIENT1, adr, text);
            }
        }
        if (port != ownPort) {
            NET_MakeDirectAdr_NotRetail(&adr, 0x0100007fu, (ushort)port, NS_SERVER);
            NET_OutOfBandPrint(NS_CLIENT1, adr, text);
        }
    }
}

// `lan`, second half: polled through the command buffer, then the list.
static void __cdecl NetDirect_LanPoll_f(void)
{
    char *info;
    char hostname[128];
    char mapname[64];
    char gametype[64];
    int clients;
    int maxClients;
    bool inGame;
    bool sameVersion;
    int elapsed;
    int i;
    int shown;
    unsigned char *ip;

    if (netdirect_lan.active == 0) {
        return;
    }
    elapsed = (int)timeGetTime() - netdirect_lan.start;
    if (elapsed < NETDIRECT_LAN_WAIT_MS) {
        if (!netdirect_lan.resent && elapsed >= NETDIRECT_LAN_RESEND_MS) {
            netdirect_lan.resent = true;
            NetDirect_LanSend();
        }
        Cbuf_AddText(LOCAL_CLIENT_0, (char *)"wait; " NETDIRECT_LAN_CMD "\n");
        return;
    }
    InterlockedExchange((LONG *)&netdirect_lan.active, 0);
    while (InterlockedCompareExchange((LONG *)&netdirect_lan.lock, 1, 0) != 0) {
        Sleep(0);
    }
    InterlockedExchange((LONG *)&netdirect_lan.lock, 0);   // a recv that was storing has finished
    shown = 0;
    for (i = 0; i < netdirect_lan.count; ++i) {
        info = netdirect_lan.found[i].info;
        if (I_strcmp(Info_ValueForKey(info, (char *)"challenge"), netdirect_lan.challenge) != 0 ||
            atoi(Info_ValueForKey(info, (char *)"sessionmode")) != (int)((sSessionModeState & 0x10) != 0)) {
            continue;
        }
        // Info_ValueForKey hands back a buffer the next call reuses: copy each value first.
        I_strncpyz(hostname, Info_ValueForKey(info, (char *)"hostname"), (int)sizeof(hostname));
        I_strncpyz(mapname, Info_ValueForKey(info, (char *)"mapname"), (int)sizeof(mapname));
        I_strncpyz(gametype, Info_ValueForKey(info, (char *)"gametype"), (int)sizeof(gametype));
        clients = atoi(Info_ValueForKey(info, (char *)"clients"));
        maxClients = atoi(Info_ValueForKey(info, (char *)"com_maxclients"));
        inGame = atoi(Info_ValueForKey(info, (char *)"isInGame")) != 0;
        sameVersion = atoi(Info_ValueForKey(info, (char *)"protocol")) == 0x82b;
        sameVersion = sameVersion && atoi(Info_ValueForKey(info, (char *)"netfieldchk")) == msg_NetFieldChecksum;
        ip = (unsigned char *)&netdirect_lan.found[i].ip;
        Com_Printf(0, (char *)"  %d. \"%s\" %s %s, %d/%d players%s%s\n     connect %u.%u.%u.%u:%d\n", shown + 1, hostname,
                   mapname, gametype, clients, maxClients, inGame ? "" : ", no match running",
                   sameVersion ? "" : ", ^1different game version^7", (uint)ip[0], (uint)ip[1], (uint)ip[2],
                   (uint)ip[3], (int)netdirect_lan.found[i].port);
        ++shown;
    }
    if (shown == 0) {
        Com_Printf(0, (char *)"lan: no match found on the local networks (%d interface%s asked)\n", netdirect_lan.ifaceCount,
                   netdirect_lan.ifaceCount == 1 ? "" : "s");
    } else {
        Com_Printf(0, (char *)"lan: %d match%s found; type the connect line to join\n", shown, shown == 1 ? "" : "es");
    }
}

static void __cdecl NetDirect_Lan_f(void)
{
    if (netdirect_enabled != (dvar_t *)0 && !Dvar_GetBool(netdirect_enabled)) {
        Com_PrintError(0, (char *)"^1lan: direct connections are off (net_direct 0)\n");
        return;
    }
    if (NetDirect_Open() == 0) {
        return;
    }
    if (netdirect_lan.active != 0) {
        Com_Printf(0, (char *)"lan: already searching\n");
        return;
    }
    netdirect_lan.ifaceCount = NetDirectSock_Interfaces(netdirect_lan.localAddrs, netdirect_lan.broadcasts,
                                                        NETDIRECT_LAN_IFACES);
    Com_sprintf(netdirect_lan.challenge, (int)sizeof(netdirect_lan.challenge), (char *)"%u",
                (uint)(int)timeGetTime() * 2246822519u ^ (uint)GetTickCount());
    netdirect_lan.count = 0;
    netdirect_lan.resent = false;
    netdirect_lan.start = (int)timeGetTime();
    InterlockedExchange((LONG *)&netdirect_lan.active, 1);
    Com_Printf(0, (char *)"lan: searching %d network%s, ports %d..%d ...\n", netdirect_lan.ifaceCount,
               netdirect_lan.ifaceCount == 1 ? "" : "s", NETDIRECT_DEFAULT_PORT,
               NETDIRECT_DEFAULT_PORT + NETDIRECT_PORT_TRIES - 1);
    NetDirect_LanSend();
    Cbuf_AddText(LOCAL_CLIENT_0, (char *)"wait; " NETDIRECT_LAN_CMD "\n");
}

// ---------------------------------------------------------------------------
// What the internet may send (network plan phase 2). Every packet from a direct
// address comes through NetDirect_RecvHook, so the checks sit there:
//   * a budget per IP and second: any packet, and a tighter one for
//     connectionless packets, which cost the server work and are the
//     reflection vector (a 27-byte getinfo is answered with ~220 bytes), plus
//     one for all IPs together;
//   * a connectionless packet must carry a command this transport uses (the
//     handshake in the file comment). The rest is dropped: rcon, steamAuth,
//     the party, migration and voice traffic, which direct players do not use
//     yet (Demonware carries it in retail);
//   * the answers a client acts on come only from the server it is
//     connecting to: CL_DispatchConnectionlessPacket takes a challengeResponse
//     from anyone while CA_CONNECTING and makes the sender the server.
// net_direct_filter 0 turns it off (diagnostics); drops go to mt_diag.log.
// ---------------------------------------------------------------------------
#define NETDIRECT_RATE_SLOTS 64        // power of two
#define NETDIRECT_RATE_PROBE 8
#define NETDIRECT_RATE_PACKETS 400     // per IP per second, any packet
#define NETDIRECT_RATE_OOB 16          // per IP per second, connectionless (the port scan sends 4)
#define NETDIRECT_RATE_OOB_TOTAL 120   // all IPs per second, connectionless
#define NETDIRECT_DROP_LOG 40
#define NETDIRECT_READS_PER_CALL 64    // datagrams one NetDirect_RecvHook call may read and drop

static struct {
    unsigned int ip;
    int second;
    int packets;
    int oob;
} netdirect_rate[NETDIRECT_RATE_SLOTS];
static int netdirect_rateOobSecond;
static int netdirect_rateOobTotal;
static volatile LONG netdirect_rateLock;   // the client and server threads both read packets
static volatile LONG netdirect_dropLogged;
static dvar_t *netdirect_filter;

extern bool UNCVoice_Receive(netadr_t *from, uchar *data, int len);
// Retain all learned relay endpoints for this process. If the bounded table
// fills, voice fails closed rather than forgetting an endpoint and sending audio.
static unsigned int voiceRelayIp[256];
static unsigned short voiceRelayPort[256];
static volatile LONG voiceRelayLock;
struct VoiceRelayGuard {
    VoiceRelayGuard() { while (InterlockedCompareExchange((LONG *)&voiceRelayLock, 1, 0) != 0) {} }
    ~VoiceRelayGuard() { InterlockedExchange((LONG *)&voiceRelayLock, 0); }
};
static int voiceRelayCount;
static bool voiceRelayOverflow;
static void NetDirect_NoteVoiceRelay(unsigned int ip, unsigned short port) {
    VoiceRelayGuard guard;
    for (int i = 0; i < voiceRelayCount; ++i)
        if (voiceRelayIp[i] == ip && voiceRelayPort[i] == port) return;
    if (voiceRelayCount == 256) { voiceRelayOverflow = true; return; }
    voiceRelayIp[voiceRelayCount] = ip; voiceRelayPort[voiceRelayCount++] = port;
}
bool UNCVoice_IsRelay(unsigned int ip, unsigned short hostPort) {
    VoiceRelayGuard guard;
    if (voiceRelayOverflow) return true;
    for (int i = 0; i < voiceRelayCount; ++i)
        if (voiceRelayIp[i] == ip && voiceRelayPort[i] == hostPort) return true;
    return false;
}

#include "net_direct_migration_probe.inc"
#if defined(_WIN32) && !defined(T6_NX) && !defined(__ANDROID__)
#include "net_direct_standby.inc"
#endif

// Connectionless commands by receiver: SV_ConnectionlessPacket / CL_DispatchConnectionlessPacket.
static const char *const netdirect_toServer[] = {
    "getinfo", "getstatus", "getchallenge", "connect", "stats", "disconnect",
};
static const char *const netdirect_toClient[] = {
    "challengeResponse", "connectResponse", "statresponse", "requeststats", "print", "error",
    "disconnect", "loadingnewmap", "fastrestart",
};

static void NetDirect_LogDrop(netadr_t *from, const char *why, const char *command)
{
    if (InterlockedIncrement((LONG *)&netdirect_dropLogged) > NETDIRECT_DROP_LOG) {
        return;
    }
    MT_DiagPrint_NotRetail(va("[netdirect] dropped a packet from %s: %s%s%s\n", NET_AdrToString(*from), why,
                              command[0] != '\0' ? " " : "", command));
}

// False when ip is over its budget for this second.
static bool NetDirect_RateAllows(unsigned int ip, bool oob)
{
    int second = (int)(timeGetTime() / 1000u);
    unsigned int hash = ((ip ^ (ip >> 16)) * 2654435761u) >> 26;
    int slot = -1;
    int oldest = -1;
    int i;
    int j;
    bool allowed;

    while (InterlockedCompareExchange((LONG *)&netdirect_rateLock, 1, 0) != 0) {
        Sleep(0);
    }
    for (i = 0; i < NETDIRECT_RATE_PROBE; ++i) {
        j = (int)((hash + (unsigned int)i) & (NETDIRECT_RATE_SLOTS - 1));
        if (netdirect_rate[j].ip == ip) {
            slot = j;
            break;
        }
        if (oldest < 0 || netdirect_rate[j].second < netdirect_rate[oldest].second) {
            oldest = j;
        }
    }
    if (slot < 0) {
        slot = oldest;
        netdirect_rate[slot].ip = ip;
        netdirect_rate[slot].second = -1;
    }
    if (netdirect_rate[slot].second != second) {
        netdirect_rate[slot].second = second;
        netdirect_rate[slot].packets = 0;
        netdirect_rate[slot].oob = 0;
    }
    allowed = ++netdirect_rate[slot].packets <= NETDIRECT_RATE_PACKETS;
    if (allowed && oob) {
        if (netdirect_rateOobSecond != second) {
            netdirect_rateOobSecond = second;
            netdirect_rateOobTotal = 0;
        }
        allowed = ++netdirect_rate[slot].oob <= NETDIRECT_RATE_OOB && ++netdirect_rateOobTotal <= NETDIRECT_RATE_OOB_TOTAL;
    }
    InterlockedExchange((LONG *)&netdirect_rateLock, 0);
    return allowed;
}

static bool NetDirect_CommandIn(const char *command, const char *const *list, int count)
{
    int i;

    for (i = 0; i < count; ++i) {
        if (I_stricmp((char *)command, (char *)list[i]) == 0) {
            return true;
        }
    }
    return false;
}

// The server this game's client connects or is connected to (NetDirect_StartConnection).
static bool NetDirect_FromOurServer(netadr_t *from)
{
    if (!clientConnections) return false;
    netadr_t *server = &clientConnections->serverAddress;

    return NET_IsDirectAdr_NotRetail(server) && (server->field0_0x0).inaddr == (from->field0_0x0).inaddr &&
           server->port == from->port;
}

// PINGSTATUS-20261216: the scoreboard's pings from a host that sends no "t6ping" (dvar_cmds.cpp). Every 3 s in a
// match this client asks its host "getstatus"; the answer (any host build answers it) is kept here until the main
// thread takes it. Packets arrive on more than one thread, so a small lock guards the copy.
extern "C" const char *(*g_t6StatusTake_NotRetail)(void);
extern "C" bool T6_ServerSendsPing(void);
static char netdirect_statusText[4096];
static char netdirect_statusTaken[4096];
static LONG netdirect_statusLock;
static LONG netdirect_statusPending;
static LONG netdirect_statusSent;

static void NetDirect_StatusLock(void)
{
    while (InterlockedCompareExchange(&netdirect_statusLock, 1, 0) != 0) Sleep(0);
}

static void NetDirect_KeepStatus(const unsigned char *data, int len)
{
    int textLen = len - 7 - 2;   // header, ffffffff, text, Sys_Checksum short
    if (textLen <= 0) return;
    if (textLen >= (int)sizeof(netdirect_statusText)) textLen = (int)sizeof(netdirect_statusText) - 1;
    NetDirect_StatusLock();
    memcpy((uchar *)netdirect_statusText, (uchar *)(data + 7), (ulong)textLen);
    netdirect_statusText[textLen] = '\0';
    InterlockedExchange(&netdirect_statusPending, 1);
    InterlockedExchange(&netdirect_statusLock, 0);
}

static const char *NetDirect_TakeStatus(void)
{
    if (InterlockedCompareExchange(&netdirect_statusPending, 0, 1) != 1) return (const char *)0;
    NetDirect_StatusLock();
    memcpy((uchar *)netdirect_statusTaken, (uchar *)netdirect_statusText, (ulong)sizeof(netdirect_statusTaken));
    InterlockedExchange(&netdirect_statusLock, 0);
    return netdirect_statusTaken;
}

static void NetDirect_StatusPingFrame(LONG now, bool hosting)
{
    if (hosting || !clientConnections || clientUIActives[0].connectionState != CA_ACTIVE || T6_ServerSendsPing() ||
        !NET_IsDirectAdr_NotRetail(&clientConnections->serverAddress)) return;
    if (now - netdirect_statusSent < 3000 && now - netdirect_statusSent >= 0) return;
    netdirect_statusSent = now;
    NET_OutOfBandPrint(NS_CLIENT1, clientConnections->serverAddress, (char *)"getstatus");
}

// A party message (ONLINE_ROADMAP.md O2): the party id digit (0 game lobby,
// 1 private party, 2 any) and the message name, "0joinParty", "0memberJoin",
// "2partyaccept", "0ph", "0pha", ... (Party_HandlePacket / PartyHost_HandlePacket
// / PartyProber_HandlePacket split it the same way). Those handlers check the
// sender themselves (the party's host, a member, the prober's target).
static bool NetDirect_IsPartyCommand(const char *command)
{
    return command[0] >= '0' && command[0] <= '2' &&
           ((command[1] >= 'a' && command[1] <= 'z') || (command[1] >= 'A' && command[1] <= 'Z'));
}

// The rate limiter's key: the address, except that players through the
// indexer's relay all arrive from its address, one port each, and must not
// share one budget.
static unsigned int NetDirect_RateKey(netadr_t *from)
{
    unsigned int ip = (unsigned int)(from->field0_0x0).inaddr;

    return NetDirectIndex_IsIndexer(ip) ? ip ^ ((unsigned int)from->port * 2654435761u) : ip;
}

// True to pass the datagram on, false to drop it. The answer to `connect`'s query
// is taken out of the stream (false) whether or not the filter is on.
static bool NetDirect_FilterPacket(netadr_t *from, uchar *data, int len)
{
    if (UNCVoice_Receive(from, data, len)) return false;
    char command[32];
    const char *text;
    int textLen;
    int i;
    bool oob;
    bool toServer;
    bool party;

    if (len < 3) {   // shorter than the serverID + localNetID header Sys_GetPacket reads
        NetDirect_LogDrop(from, "runt", "");
        return false;
    }
    oob = len >= 7 + 2 && *(int *)(data + 3) == -1;
    if (netdirect_filter != (dvar_t *)0 && !Dvar_GetBool(netdirect_filter)) {
        return !NetDirect_TakeInfoResponse(from, data, len) && !NetDirect_TakeLanResponse(from, data, len);
    }
    // The command word, as Cmd_TokenizeString splits it (data: header, ffffffff,
    // text, Sys_Checksum short).
    command[0] = '\0';
    if (oob) {
        text = (const char *)(data + 7);
        textLen = len - 7 - 2;
        for (i = 0; i < textLen && i < (int)sizeof(command) - 1 && (unsigned char)text[i] > ' '; ++i) {
            command[i] = text[i];
        }
        command[i] = '\0';
    }
    party = oob && NetDirect_IsPartyCommand(command);
    // Not the server this client joined: during the map load nothing reads the
    // socket, and the backlog read at once afterwards looked like a flood, so
    // the client dropped its own host's snapshots and gamestate ("over its
    // rate", 2026-10-14) and a first join often failed. A lobby's heartbeats,
    // states and member updates go past the connectionless budget, so party
    // messages count against the packet budget only.
    if (!NetDirect_FromOurServer(from) &&
        !NetDirect_RateAllows(NetDirect_RateKey(from), oob && !party)) {
        NetDirect_LogDrop(from, "over its rate", "");
        return false;
    }
    if (!oob) {
        return true;   // netchan traffic: CL / SV match it against their connections
    }
    if (party) {
        return true;
    }
    toServer = (data[2] >> 4) == NS_SERVER;
    if (toServer) {
        if (NetDirect_CommandIn(command, netdirect_toServer, (int)(sizeof(netdirect_toServer) / sizeof(netdirect_toServer[0])))) {
            return true;
        }
        NetDirect_LogDrop(from, "connectionless to the server:", command);
        return false;
    }
    if (I_stricmp(command, (char *)"statusResponse") == 0) {
        if (NetDirect_FromOurServer(from)) NetDirect_KeepStatus(data, len);   // PINGSTATUS: kept, not dispatched
        return false;
    }
    if (I_stricmp(command, (char *)"infoResponse") == 0) {
        if (!NetDirect_TakeInfoResponse(from, data, len) && !NetDirect_TakeLanResponse(from, data, len)) {
            NetDirect_LogDrop(from, "unasked", command);
        }
        return false;
    }
    if (I_stricmp(command, (char *)"connectResponseMigration") == 0) {
        return clientUIActives[0].migrationState == CMSTATE_NEWHOSTCONNECT &&
               clientUIActives[0].connectionState == CA_CHALLENGING && NetDirect_FromOurServer(from);
    }
    if (!NetDirect_CommandIn(command, netdirect_toClient, (int)(sizeof(netdirect_toClient) / sizeof(netdirect_toClient[0])))) {
        NetDirect_LogDrop(from, "connectionless to the client:", command);
        return false;
    }
    if (!NetDirect_FromOurServer(from)) {
        NetDirect_LogDrop(from, "not from our server:", command);
        return false;
    }
    return true;
}

// ---------------------------------------------------------------------------
// The internet without a VPN (network plan phase 4, net_direct_nat.cpp): this
// game's public address (STUN), a forwarded port (UPnP, when hosting), an
// invite code for the address and hole punching.
//
// Invite code: the public IPv4 address and port (6 bytes) and a 12-bit check,
// 60 bits written as 12 Crockford base-32 characters, "XXXX-XXXX-XXXX". Not a
// secret: a way to pass an address over chat without typos. `connect` and
// `punch` take it in place of an address.
// ---------------------------------------------------------------------------
static const char netdirect_codeAlphabet[] = "0123456789ABCDEFGHJKMNPQRSTVWXYZ";
static dvar_t *netdirect_stun;
static dvar_t *netdirect_upnp;
static dvar_t *netdirect_dht;
static volatile LONG netdirect_natHostRun;   // the NAT run in progress was started by hosting
static volatile LONG netdirect_fwHostRun;    // the firewall check in progress was started by hosting
static volatile LONG netdirect_wasHosting;   // NetDirect_HostingForOthers at the last recv hook call

static unsigned int NetDirect_CodeCheck(const unsigned char *bytes)
{
    unsigned int hash = 2166136261u;   // FNV-1a
    int i;

    for (i = 0; i < 6; ++i) {
        hash = (hash ^ bytes[i]) * 16777619u;
    }
    return hash >> 20;
}

// ip network order, port host order; out holds 15 characters.
static void NetDirect_MakeInviteCode(unsigned int ip, unsigned short port, char *out)
{
    unsigned char bytes[6];
    unsigned __int64 value = 0;
    char chars[12];
    int i;
    int j;

    for (i = 0; i < 4; ++i) {
        bytes[i] = ((const unsigned char *)&ip)[i];
    }
    bytes[4] = (unsigned char)(port >> 8);
    bytes[5] = (unsigned char)port;
    for (i = 0; i < 6; ++i) {
        value = (value << 8) | bytes[i];
    }
    value = (value << 12) | NetDirect_CodeCheck(bytes);
    for (i = 11; i >= 0; --i) {
        chars[i] = netdirect_codeAlphabet[(int)(value & 31)];
        value >>= 5;
    }
    for (i = 0, j = 0; i < 12; ++i) {
        if (i == 4 || i == 8) {
            out[j++] = '-';
        }
        out[j++] = chars[i];
    }
    out[j] = '\0';
}

// Case and dashes do not matter; O reads as 0 and I / L as 1 (Crockford).
static bool NetDirect_ParseInviteCode(const char *text, unsigned int *ip, unsigned short *port)
{
    unsigned __int64 value = 0;
    unsigned char bytes[6];
    int count = 0;
    int digit;
    int i;
    char c;

    for (; *text != '\0'; ++text) {
        c = *text;
        if (c == '-' || c == ' ') {
            continue;
        }
        if (c >= 'a' && c <= 'z') {
            c = (char)(c - 'a' + 'A');
        }
        if (c == 'O') {
            c = '0';
        } else if (c == 'I' || c == 'L') {
            c = '1';
        }
        for (digit = 0; digit < 32 && netdirect_codeAlphabet[digit] != c; ++digit) {
        }
        if (digit == 32 || count == 12) {
            return false;
        }
        value = (value << 5) | (unsigned int)digit;
        ++count;
    }
    if (count != 12) {
        return false;
    }
    for (i = 0; i < 6; ++i) {
        bytes[i] = (unsigned char)((value >> (12 + 8 * (5 - i))) & 0xff);
    }
    if (NetDirect_CodeCheck(bytes) != (unsigned int)(value & 0xfff)) {
        return false;
    }
    for (i = 0; i < 4; ++i) {
        ((unsigned char *)ip)[i] = bytes[i];
    }
    *port = (unsigned short)((bytes[4] << 8) | bytes[5]);
    return *port != 0 && *ip != 0;
}

// ---------------------------------------------------------------------------
// NOT RETAIL: what the in-game System Link popups show (the INVITE / JOIN
// windows, hks_lib_package.cpp; read through lui_cod_register.cpp). The same
// outcomes the console prints for `invite`, `join` and `connect`, kept as a
// state and one short line, so the menus never parse console text.
// ---------------------------------------------------------------------------
enum {
    NETDIRECT_UI_IDLE = 0,
    NETDIRECT_UI_JOINING = 1,          // `join`: asking the host for a place in its lobby
    NETDIRECT_UI_IN_LOBBY = 2,         // `join`: in the host's lobby
    NETDIRECT_UI_JOIN_FAILED = 3,      // `join`: no lobby answered
    NETDIRECT_UI_CONNECTING = 4,       // `connect`: asking the host for its match
    NETDIRECT_UI_CONNECTED = 5,        // `connect`: the host answered; loading its match
    NETDIRECT_UI_CONNECT_FAILED = 6,   // `connect`: no match answered
    NETDIRECT_UI_ERROR = 7             // the command refused the address or code
};
static char *NetDirect_IpPort(unsigned int ip, unsigned short port);   // below
static volatile LONG netdirect_uiState;
static char netdirect_uiText[192];
static volatile LONG netdirect_uiCodeState;   // 0 none, 1 asking the internet, 2 ready, 3 no address
static char netdirect_uiCode[16];
static char netdirect_uiLan[32];

static void NetDirect_UiSet(int state, const char *text)
{
    I_strncpyz(netdirect_uiText, (char *)text, (int)sizeof(netdirect_uiText));
    InterlockedExchange((LONG *)&netdirect_uiState, (LONG)state);
}

extern "C" int NetDirect_UiStatus_NotRetail(char *text, int size)
{
    I_strncpyz(text, netdirect_uiText, size);
    return (int)netdirect_uiState;
}

extern "C" void NetDirect_UiReset_NotRetail(void)
{
    NetDirect_UiSet(NETDIRECT_UI_IDLE, "");
}

// 0 nothing asked, 1 asking, 2 code in `code` (LAN address in `lan` when known), 3 no internet address.
extern "C" int NetDirect_UiInviteCode_NotRetail(char *code, int codeSize, char *lan, int lanSize)
{
    I_strncpyz(code, netdirect_uiCode, codeSize);
    I_strncpyz(lan, netdirect_uiLan, lanSize);
    return (int)netdirect_uiCodeState;
}

// The menus' text fields (the System Link JOIN window; the SERVER BROWSER's UNC LOBBY name and PIN):
// while one is open, the characters the keyboard sends (WM_CHAR -> CL_CharEvent, the Android
// keyboard) are kept here instead of being dropped by the menus. Backspace deletes; Enter only closes
// the keyboard (the key itself still reaches the focused menu button). What a field takes:
//   NETDIRECT_UITEXT_CODE    an invite code or an address: no spaces (the JOIN window)
//   NETDIRECT_UITEXT_LINE    a lobby name: spaces, no \ " ; % (info strings and commands use them)
//   NETDIRECT_UITEXT_DIGITS  a PIN: 4 digits; Enter keeps the field open (the PIN window closes it)
#ifdef T6_NX
extern "C" void NX_TextInput_NotRetail(int on);   // android/guest/src/nx_stubs.cpp (host slot 92)
#endif
#define NETDIRECT_UITEXT_CODE 0
#define NETDIRECT_UITEXT_LINE 1
#define NETDIRECT_UITEXT_DIGITS 2
static volatile LONG netdirect_uiTextActive;
static volatile LONG netdirect_uiTextKeyboard;   // the on-screen keyboard is open (T6_NX)
static int netdirect_uiTextMode;
static char netdirect_uiTextBuf[48];

// corpus_prototypes.h (22630) declares the recovered `uint __cdecl strlen(uchar *)`,
// which hides the CRT's strlen for this TU, so `strlen(char *)` does not compile
// here. Count in place, bounded by the buffer: the field holds 48 bytes and the
// loop cannot read past it even if the terminator were lost.
static size_t NetDirect_UiTextLen(void)
{
    size_t n = 0;

    while (n < sizeof(netdirect_uiTextBuf) && netdirect_uiTextBuf[n] != '\0') {
        ++n;
    }
    return n;
}

static size_t NetDirect_UiTextMax(void)
{
    return netdirect_uiTextMode == NETDIRECT_UITEXT_DIGITS ? 4 : netdirect_uiTextMode == NETDIRECT_UITEXT_LINE ? 31
                                                                                                            : sizeof(netdirect_uiTextBuf) - 1;
}

static bool NetDirect_UiTextTakes(int key)
{
    if (netdirect_uiTextMode == NETDIRECT_UITEXT_DIGITS) {
        return key >= '0' && key <= '9';
    }
    if (netdirect_uiTextMode == NETDIRECT_UITEXT_LINE) {
        return key >= 0x20 && key < 0x7f && key != '\\' && key != '"' && key != ';' && key != '%';
    }
    return key > 0x20 && key < 0x7f;   // no spaces: a code or an address has none
}

static void NetDirect_UiTextKeyboard(int on)
{
    if (InterlockedExchange((LONG *)&netdirect_uiTextKeyboard, on) != on) {
#ifdef T6_NX
        NX_TextInput_NotRetail(on);
#endif
    }
}

extern "C" void NetDirect_UiTextBegin_NotRetail(int clear)
{
    if (clear) {
        netdirect_uiTextBuf[0] = '\0';
    }
    netdirect_uiTextMode = NETDIRECT_UITEXT_CODE;
    InterlockedExchange((LONG *)&netdirect_uiTextActive, 1);
    NetDirect_UiTextKeyboard(1);
}

// A field of the given mode, starting with initial (as much of it as the mode takes); keyboard 1 opens
// the on-screen keyboard as well.
extern "C" void NetDirect_UiTextBeginMode_NotRetail(int mode, const char *initial, int keyboard)
{
    size_t n = 0;

    netdirect_uiTextMode = mode;
    for (; initial != (const char *)0 && *initial != '\0' && n < NetDirect_UiTextMax(); ++initial) {
        if (NetDirect_UiTextTakes((unsigned char)*initial)) {
            netdirect_uiTextBuf[n++] = *initial;
        }
    }
    netdirect_uiTextBuf[n] = '\0';
    InterlockedExchange((LONG *)&netdirect_uiTextActive, 1);
    NetDirect_UiTextKeyboard(keyboard != 0 ? 1 : 0);
}

extern "C" void NetDirect_UiTextEnd_NotRetail(void)
{
    InterlockedExchange((LONG *)&netdirect_uiTextActive, 0);
    NetDirect_UiTextKeyboard(0);
}

extern "C" const char *NetDirect_UiText_NotRetail(void)
{
    return netdirect_uiTextBuf;
}

// CL_CharEvent (cl_keys.obj): true when an open field took the character.
extern "C" int NetDirect_UiTextChar_NotRetail(int key)
{
    size_t n;

    if (netdirect_uiTextActive == 0) {
        return 0;
    }
    n = NetDirect_UiTextLen();
    if (key == 8) {
        if (n > 0) {
            netdirect_uiTextBuf[n - 1] = '\0';
        }
    } else if (key == 13 || key == 10) {
        if (netdirect_uiTextMode == NETDIRECT_UITEXT_DIGITS) {
            NetDirect_UiTextKeyboard(0);
        } else {
            NetDirect_UiTextEnd_NotRetail();
        }
    } else if (NetDirect_UiTextTakes(key) && n < NetDirect_UiTextMax()) {
        netdirect_uiTextBuf[n] = (char)key;
        netdirect_uiTextBuf[n + 1] = '\0';
    }
    return 1;
}

static void NetDirect_PrintNat(const NetDirectNatResult *r, bool hosting)
{
    const unsigned char *b;
    const unsigned char *m;
    const unsigned char *l;
    unsigned int ip = 0;
    unsigned short port = 0;
    bool forwarded = false;
    char code[16];

    if (r->stunAnswers > 0) {
        b = (const unsigned char *)&r->stunIp;
        Com_Printf(0, (char *)"[netdirect] this game on the internet (STUN): %u.%u.%u.%u:%d\n", (uint)b[0], (uint)b[1],
                   (uint)b[2], (uint)b[3], (int)r->stunPort);
    } else {
        Com_Printf(0, (char *)"^3[netdirect] no STUN server answered: UDP to the internet may be blocked (firewall)\n");
    }
    b = (const unsigned char *)&r->upnpExtIp;
    switch (r->upnp) {
    case NETDIRECT_UPNP_OK:
        if (r->upnpVerified < 0) {
            m = (const unsigned char *)&r->upnpMappedIp;
            l = (const unsigned char *)&r->localIp;
            Com_Printf(0, (char *)"^3[netdirect] UPnP: the router took the request, but it maps UDP port %d to "
                                  "%u.%u.%u.%u:%d, not to this PC (%u.%u.%u.%u:%d): remove that mapping in the router, "
                                  "or forward the port by hand\n",
                       (int)r->upnpExtPort, (uint)m[0], (uint)m[1], (uint)m[2], (uint)m[3], (int)r->upnpMappedPort,
                       (uint)l[0], (uint)l[1], (uint)l[2], (uint)l[3], NetDirectSock_Port());
            break;
        }
        Com_Printf(0, (char *)"[netdirect] UPnP: the router %s UDP port %d to this game (internet address %u.%u.%u.%u)\n",
                   r->upnpVerified > 0 ? "forwards" : "says it forwards (it could not confirm where)",
                   (int)r->upnpExtPort, (uint)b[0], (uint)b[1], (uint)b[2], (uint)b[3]);
        ip = r->upnpExtIp;
        port = r->upnpExtPort;
        forwarded = true;
        break;
    case NETDIRECT_UPNP_NOROUTER:
        Com_Printf(0, (char *)"[netdirect] UPnP: no router answered (UPnP is off on the router, or there is none)\n");
        break;
    case NETDIRECT_UPNP_FAILED:
        Com_Printf(0, (char *)"^3[netdirect] UPnP failed: %s\n", r->upnpDetail);
        break;
    case NETDIRECT_UPNP_DOUBLENAT:
        Com_Printf(0, (char *)"^3[netdirect] UPnP: the router forwarded the port, but its own internet address (%u.%u.%u.%u) "
                              "is private (CGNAT or a second router): the internet cannot reach it that way\n",
                   (uint)b[0], (uint)b[1], (uint)b[2], (uint)b[3]);
        break;
    default:
        break;
    }
    if (ip == 0 && r->stunAnswers > 0) {
        ip = r->stunIp;
        port = r->stunPort;
    }
    if (r->localIp != 0) {
        I_strncpyz(netdirect_uiLan, (char *)NetDirect_IpPort(r->localIp, (unsigned short)NetDirectSock_Port()),
                   (int)sizeof(netdirect_uiLan));
    }
    if (ip == 0) {
        Com_Printf(0, (char *)"^3[netdirect] no invite code: this game's internet address is unknown\n");
        InterlockedExchange((LONG *)&netdirect_uiCodeState, 3);
        return;
    }
    NetDirect_MakeInviteCode(ip, port, code);
    I_strncpyz(netdirect_uiCode, code, (int)sizeof(netdirect_uiCode));
    InterlockedExchange((LONG *)&netdirect_uiCodeState, 2);
    if (hosting) {
        Com_Printf(0, (char *)"[netdirect] ^2invite code: %s^7   (friends type:  connect %s)\n", code, code);
        if (!forwarded) {
            Com_Printf(0, (char *)"[netdirect] no forwarded port: before a friend connects, type  punch <their invite code>  "
                                  "(they get it with  invite )\n");
        } else {
            // A router can take the UPnP mapping and still drop packets from
            // anyone this PC has not sent to (seen 2026-10-14: a friend got in
            // only right after the host had contacted them).
            Com_Printf(0, (char *)"[netdirect] if a friend still gets \"did not answer\", the router is not letting strangers in: "
                                  "type  punch <their invite code>  and they connect within 20 s, or forward UDP port %d by hand\n",
                       NetDirectSock_Port());
        }
    } else {
        Com_Printf(0, (char *)"[netdirect] ^2invite code: %s^7   (to join a host without a forwarded port, send it to the "
                              "host, who types  punch %s , then connect to the host's code)\n",
                   code, code);
    }
    if (r->stunSymmetric && !forwarded) {
        Com_Printf(0, (char *)"^3[netdirect] this router changes the port for every destination (symmetric NAT): punching "
                              "will not work; forward UDP port %d on the router, or use a VPN such as Radmin\n",
                   NetDirectSock_Port());
    }
}

// The PC's own firewall (net_direct_firewall.cpp), which UPnP does not open. It
// only matters to a host: a client's packets come back as answers. verbose:
// also the lines that say nothing is in the way (invite, firewall).
static void NetDirect_PrintFirewall(const NetDirectFirewallResult *r, bool verbose)
{
    MT_DiagPrint_NotRetail(va("[netdirect] firewall: state %d, rule '%s', other products '%s', fix %d (code %u)%s%s\n",
                              r->state, r->ruleName, r->thirdParty, r->fix, r->fixCode, r->error[0] != '\0' ? ", " : "",
                              r->error));
    switch (r->state) {
    case NETDIRECT_FW_OFF:
        if (verbose) {
            Com_Printf(0, (char *)"[netdirect] Windows Firewall: off on this network\n");
        }
        break;
    case NETDIRECT_FW_ALLOWED:
        if (verbose && r->ruleName[0] != '\0') {
            Com_Printf(0, (char *)"[netdirect] Windows Firewall: lets this game in (rule \"%s\")\n", r->ruleName);
        } else if (verbose) {
            Com_Printf(0, (char *)"[netdirect] Windows Firewall: lets programs in on this network by default\n");
        }
        break;
    case NETDIRECT_FW_BLOCKED:
        Com_Printf(0, (char *)"^3[netdirect] Windows Firewall blocks this game (rule \"%s\"): players you did not contact "
                              "first cannot get in. Type  firewall  to fix it (Windows asks for permission)\n",
                   r->ruleName);
        break;
    case NETDIRECT_FW_NORULE:
        Com_Printf(0, (char *)"^3[netdirect] Windows Firewall has no rule letting this game in: players you did not "
                              "contact first cannot get in. Type  firewall  to add one (Windows asks for permission)\n");
        break;
    case NETDIRECT_FW_BLOCKALL:
        Com_Printf(0, (char *)"^3[netdirect] Windows Firewall blocks all incoming connections on this network, and no rule "
                              "changes that: turn off \"Block all incoming connections\" in its settings\n");
        break;
    default:
        if (verbose) {
            Com_Printf(0, (char *)"^3[netdirect] could not read the Windows Firewall settings: %s\n", r->error);
        }
        break;
    }
    if (r->thirdParty[0] != '\0') {
        Com_Printf(0, (char *)"^3[netdirect] the firewall of %s is on and may keep players out too: allow blackops2_zm.exe "
                              "in it (the game cannot change it)\n",
                   r->thirdParty);
    }
}

#define NETDIRECT_KEEPALIVE_MS 15000   // under the shortest common NAT UDP timeout (30 s)
static volatile LONG netdirect_keepAliveTime;

// The address the invite code shows (NetDirect_PrintNat): the forwarded port
// when UPnP has one that does not go elsewhere, else the STUN mapping.
static bool NetDirect_InviteAddress(const NetDirectNatResult *r, unsigned int *ip, unsigned short *port)
{
    if (r->upnp == NETDIRECT_UPNP_OK && r->upnpVerified >= 0) {
        *ip = r->upnpExtIp;
        *port = r->upnpExtPort;
    } else if (r->stunAnswers > 0) {
        *ip = r->stunIp;
        *port = r->stunPort;
    } else {
        return false;
    }
    return *ip != 0 && *port != 0;
}

static char *NetDirect_IpPort(unsigned int ip, unsigned short port)
{
    const unsigned char *b = (const unsigned char *)&ip;

    return va("%u.%u.%u.%u:%d", (uint)b[0], (uint)b[1], (uint)b[2], (uint)b[3], (int)port);
}

// Host side of the join requests (net_direct_join.cpp) and the punches'
// outcome, for the console and mt_diag.
static void NetDirect_PollJoin(bool hosting)
{
    static const char *const drops[] = {"", "not an internet address", "a port below 1024", "this host's own address",
                                        "too long in the join queue"};
    NetDirectNatResult result;
    NetDirectJoinEvent event;
    unsigned int ip = 0;
    unsigned short port = 0;
    bool known;

    NetDirectNat_GetResult(&result);
    known = hosting && netdirect_natHostRun == 0 && result.generation > 0 && NetDirect_InviteAddress(&result, &ip, &port);
    NetDirectJoin_HostFrame(known && (netdirect_dht == (dvar_t *)0 || Dvar_GetBool(netdirect_dht)), ip, port);
    while (NetDirectJoin_TakeEvent(&event)) {
        if (event.type == NETDIRECT_JOIN_EV_PUNCH) {
            Com_Printf(0, (char *)"[netdirect] join request from %s: opening the way (%d new this minute, waited %d ms, "
                              "%d in the join queue)\n",
                       NetDirect_IpPort(event.ip, event.port), event.value, event.waitMs, event.depth);
            MT_DiagPrint_NotRetail(va("[join] punch %s: waited %d ms, %d in the join queue, %d new this minute\n",
                                      NetDirect_IpPort(event.ip, event.port), event.waitMs, event.depth, event.value));
        } else if (event.type == NETDIRECT_JOIN_EV_FILTERED) {
            MT_DiagPrint_NotRetail(va("[netdirect] join request from %s dropped: %s (waited %d ms, %d in the join queue)\n",
                                      NetDirect_IpPort(event.ip, event.port),
                                      drops[event.value >= 0 && event.value <= 4 ? event.value : 0], event.waitMs,
                                      event.depth));
        } else if (event.type == NETDIRECT_JOIN_EV_KEY) {
            unsigned int hIp = 0;
            unsigned short hPort = 0;

            NetDirect_InviteAddress(&result, &hIp, &hPort);
            MT_DiagPrint_NotRetail(va("[netdirect] join key of minute %u at %s: %d nodes keep it\n", event.ip,
                                      NetDirect_IpPort(hIp, hPort), event.value));
        } else if (event.type == NETDIRECT_JOIN_EV_QUEUE) {
            MT_DiagPrint_NotRetail(va("[join] join queue: peak %d, longest wait %d ms, %d waiting now\n",
                                      event.value, event.waitMs, event.depth));
        }
    }
    while (NetDirectNat_TakePunchDone(&ip, &port, &event.value)) {
        NetDirectJoin_NotePunchResult(ip, port, event.value >= 0);
        if (event.value >= 0) {
            Com_Printf(0, (char *)"[netdirect] punch to %s: answered in %.1f s, the way is open\n", NetDirect_IpPort(ip, port),
                       (float)event.value / 1000.0f);
        } else {
            Com_Printf(0, (char *)"^3[netdirect] punch to %s: no answer in 20 s\n", NetDirect_IpPort(ip, port));
        }
    }
}

// NOT RETAIL: names the step the join dies at. While the handshake runs (getchallenge ->
// connect -> connectResponse -> stats -> gamestate) the game only says "connecting"; this
// line, once a second in mt_diag.log, gives the client's connection state, how long the
// host has been silent, how many connect packets were sent and whether this side is still
// sending/receiving - so a silent relay, a missing connectResponse and a client that gave
// up are told apart without the other player's log.
static volatile LONG netdirect_joinPhaseTime;
static void NetDirect_LogJoinPhase(void)
{
    clientConnection_t *clc = clientConnections;
    LONG now = (LONG)timeGetTime();
    LONG last = netdirect_joinPhaseTime;
    int state = (int)clientUIActives[0].connectionState;
    int silence;

    if (state < (int)CA_CONNECTING || clc == (clientConnection_t *)0 || now - last < 1000 ||
        InterlockedCompareExchange((LONG *)&netdirect_joinPhaseTime, now, last) != last) {
        return;
    }
    silence = clc->lastPacketTime > 0 ? (int)(cls.realtime - clc->lastPacketTime) : -1;
    MT_DiagPrint_NotRetail(va("[join] state %d (%s) host silent %d ms, connect tries %d, timeout %d, "
                              "query %d/%d dht %d, sent %d recv %d, last recv %d ms ago, last send %d ms ago\n",
                              state,
                              state >= (int)CA_ACTIVE       ? "active"
                              : state >= (int)CA_CONNECTED  ? "connected"
                              : state >= (int)CA_CHALLENGING ? "challenging"
                                                            : "connecting",
                              silence, clc->connectPacketCount, clients != (clientActive_t *)0 ? clients->timeoutcount : -1,
                              netdirect_query.tries, netdirect_query.maxTries, netdirect_query.viaDht ? 1 : 0,
                              netdirect_traceSent, netdirect_traceRecv,
                              netdirect_lastRecvTime != 0 ? now - netdirect_lastRecvTime : -1,
                              netdirect_lastSendTime != 0 ? now - netdirect_lastSendTime : -1));
}

// Recv hook side: punches from new peers, the end of a NAT run started by
// hosting, and (hosting) the STUN keepalive that holds the router's mapping
// open between players: idle, it expired and the invite code stopped answering
// until a new run, so a friend got "did not answer" for minutes.
static void NetDirect_PollNat(bool hosting)
{
    NetDirectNatResult result;
    NetDirectFirewallResult fwResult;
    unsigned int ip;
    unsigned short port;
    const unsigned char *b;
    LONG now;
    LONG last;

    if (NetDirectNat_TakePunchNotice(&ip, &port)) {
        b = (const unsigned char *)&ip;
        Com_Printf(0, (char *)"[netdirect] punch received from %u.%u.%u.%u:%d: the way from that player is open\n",
                   (uint)b[0], (uint)b[1], (uint)b[2], (uint)b[3], (int)port);
    }
    if (netdirect_natHostRun != 0 && !NetDirectNat_Busy() &&
        InterlockedCompareExchange((LONG *)&netdirect_natHostRun, 0, 1) == 1) {
        NetDirectNat_GetResult(&result);
        NetDirect_PrintNat(&result, true);
    }
    if (netdirect_fwHostRun != 0 && !NetDirectFw_Busy() &&
        InterlockedCompareExchange((LONG *)&netdirect_fwHostRun, 0, 1) == 1) {
        NetDirectFw_GetResult(&fwResult);
        NetDirect_PrintFirewall(&fwResult, false);
    }
    NetDirect_PollJoin(hosting);
    NetDirect_LogJoinPhase();
    if (NetDirect_LanOnly()) return;
    if (!hosting || netdirect_natHostRun != 0 || (netdirect_stun != (dvar_t *)0 && !Dvar_GetBool(netdirect_stun))) {
        return;
    }
    now = (LONG)timeGetTime();
    last = netdirect_keepAliveTime;
    if (now - last < NETDIRECT_KEEPALIVE_MS ||
        InterlockedCompareExchange((LONG *)&netdirect_keepAliveTime, now, last) != last) {
        return;   // not yet, or the other thread's recv hook took this one
    }
    if (NetDirectNat_KeepAlive()) {
        NetDirectNat_GetResult(&result);
        if (result.upnp != NETDIRECT_UPNP_OK) {   // a forwarded port does not move
            Com_Printf(0, (char *)"^3[netdirect] the router moved this game's internet port; the old invite code no longer works\n");
            NetDirect_PrintNat(&result, true);
        }
    }
}

// An info-string value for the indexer: printable ASCII, no backslash.
static void NetDirect_IndexValue(char *out, int size, const char *in)
{
    int i = 0;
    unsigned char c;

    for (; in != (const char *)0 && *in != '\0' && i < size - 1; ++in) {
        c = (unsigned char)*in;
        if (c >= 0x20 && c < 0x7f && c != '\\' && c != '"' && c != ';') {
            out[i++] = (char)c;
        }
    }
    out[i] = '\0';
}

// What the browsers see of this router: "sym" sends joining players to the
// relay at once (hole punching cannot work there).
static const char *NetDirect_IndexNat(void)
{
    NetDirectNatResult r;

    NetDirectNat_GetResult(&r);
    if (r.generation == 0) {
        return "unknown";
    }
    if (r.upnp == NETDIRECT_UPNP_OK && r.upnpVerified >= 0) {
        return "open";
    }
    if (r.stunSymmetric) {
        return "sym";
    }
    return r.stunAnswers > 0 ? "cone" : "unknown";
}

// The player's name as the lobby shows it: the gamertag (Live_UserGetName, t6mp 004fcb00). This
// rebuild takes it from playername.txt or the Steam name (cl_live_signin.cpp), the Switch/Android
// guest from its own name file; the name dvar stays empty, so it is no use here.
static const char *NetDirect_PlayerName(void)
{
    static char name[32];

    Live_UserGetName(CONTROLLER_INDEX_FIRST, name, (int)sizeof(name));
    return name;
}

// ---------------------------------------------------------------------------
// Mods (net_direct_mod.cpp). A host running a mod lists it with the hash of its
// folder's file list, and sends the indexer that list with its FastDL link:
// sv_wwwBaseURL, the dvar Plutonium servers use (an http:// web folder holding a
// copy of the game's mods folder). joinserver checks this game's mod against a
// lobby's first (NetDirect_ModGate).
// ---------------------------------------------------------------------------

// The client's asset requirement is separate from the fact the host is modded.
// Unknown/scanning folders retain the existing gate until positively classified.
static const char *NetDirect_ClientModName(void)
{
    const char *mod = Content_GetModName();
    if (!mod[0] || !NetDirectMod_ValidName(mod)) return "";
    char dir[300], hash[NETDIRECT_MOD_HASH], error[128];
    static char lines[NETDIRECT_MOD_LIST];
    NetDirectMod_Dir(Sys_DefaultInstallPath(), mod, dir, sizeof(dir));
    NetDirectMod_Scan(dir, hash, lines, sizeof(lines), error, sizeof(error));
    return NetDirectMod_ServerOnly(dir) ? "" : mod;
}

extern bool Scr_CustomScripts_HasLoose_NotRetail(const char *mapName, const char *mode);
extern bool Scr_CustomScripts_HasLoaded_NotRetail(void);

static bool NetDirect_HasFsGame(void)
{
    return fs_gameDirVar && Dvar_GetString(fs_gameDirVar)[0] != '\0';
}

static bool NetDirect_MatchmakingSelected(void)
{
    UNC_MigrationListing listing;
    if (NetDirect_ListingOverride(listing)) return listing.playlist[0] != 0;
    const char *p = netdirect_matchmakingPlaylist ? Dvar_GetString(netdirect_matchmakingPlaylist) : "";
    return I_strcmp((char *)p, (char *)"zm") == 0 || NetDirectIndex_ValidPlaylistId(p);
}

static bool NetDirect_InfoModded(const char *info)
{
    if (Info_ValueForKey((char *)info, (char *)"mod")[0]) return true;
    if (I_strcmp(Info_ValueForKey((char *)info, (char *)"modded"), (char *)"1") == 0) return true;
    const char *name = Info_ValueForKey((char *)info, (char *)"hostname");
    int n = (int)strlen((uchar *)name);
    return n >= 9 && I_strcmp((char *)name + n - 9, (char *)" [MODDED]") == 0;
}

static bool NetDirect_LobbyUnlockAllHost(void);   // LOBBYUNLOCK-20261215 (below)
static bool s_lobbyUnlockAll;

static bool NetDirect_HostIsModded(const char *map, bool match)
{
    if (NetDirect_MatchmakingSelected()) return false; // loose scripts are suppressed for this session
    if (Content_GetModName()[0]) return true;
    if (s_lobbyUnlockAll && NetDirect_LobbyUnlockAllHost()) return true;   // LOBBYUNLOCK-20261215: UNLOCK ALL lists the lobby as modded
    static char key[160];
    static LONG next;
    static bool loose;
    char current[160];
    Com_sprintf(current, sizeof(current), "%s/%s/%d", NETDIRECT_GAME_MODE, map, (int)match);
    LONG now = (LONG)timeGetTime();
    if (I_strcmp(key, current) != 0 || now - next >= 0) {
        I_strncpyz(key, current, sizeof(key));
        next = now + 5000;
        loose = match ? Scr_CustomScripts_HasLoaded_NotRetail() :
                        Scr_CustomScripts_HasLoose_NotRetail(map, NETDIRECT_GAME_MODE);
    }
    return loose;
}

static int NetDirect_OwnMod(const char **mod, char *hash, char *lines, int linesSize)
{
    static char s_reported[48];
    char dir[300];
    char error[128];
    int state;

    *mod = NetDirect_ClientModName();
    if ((*mod)[0] == '\0' || !NetDirectMod_ValidName(*mod)) {
        *mod = "";
        return NETDIRECT_MOD_IDLE;
    }
    NetDirectMod_Dir(Sys_DefaultInstallPath(), *mod, dir, (int)sizeof(dir));
    state = NetDirectMod_Scan(dir, hash, lines, linesSize, error, (int)sizeof(error));
    if (state == NETDIRECT_MOD_FAILED && I_stricmp(s_reported, (char *)*mod) != 0) {
        I_strncpyz(s_reported, (char *)*mod, (int)sizeof(s_reported));
        Com_PrintError(0, (char *)"^1[index] mod %s: %s; lobbies list it without a file list (no downloads)\n", *mod, error);
    }
    return state;
}

// Host, while publishing: the mod's file list and link to the indexer, and once per link a word on the
// console about what players without the mod get.
static void NetDirect_HostModFiles(void)
{
    static char s_modFiles[NETDIRECT_MOD_LIST];
    static char s_told[NETDIRECT_MOD_URL + 64];
    char hash[NETDIRECT_MOD_HASH];
    char said[NETDIRECT_MOD_URL + 64];
    const char *mod;
    const char *url;
    const char *problem;

    if (NetDirect_OwnMod(&mod, hash, s_modFiles, (int)sizeof(s_modFiles)) != NETDIRECT_MOD_DONE) {
        return;
    }
    url = netdirect_wwwBaseUrl != (dvar_t *)0 ? Dvar_GetString(netdirect_wwwBaseUrl) : "";
    problem = NetDirectMod_UrlProblem(url);
    Com_sprintf(said, (int)sizeof(said), (char *)"%s %s", mod, url);
    if (I_strcmp(said, s_told) != 0) {
        I_strncpyz(s_told, said, (int)sizeof(s_told));
        if (problem[0] == '\0') {
            Com_Printf(0, (char *)"[index] this lobby runs the mod %s; players without it download it from %smods/%s/\n", mod,
                       url, mod);
        } else {
            Com_Printf(0, (char *)"[index] this lobby runs the mod %s; players without it cannot download it: %s. Set "
                                  "sv_wwwBaseURL to an http:// web folder holding a copy of your mods folder.\n",
                       mod, problem);
        }
        if (!NetDirectIndex_HostMod(url, s_modFiles)) {
            Com_PrintError(0, (char *)"^1[index] mod %s: its file list and link do not fit one indexer message (fewer "
                                      "files, or a shorter sv_wwwBaseURL)\n", mod);
        }
        return;
    }
    NetDirectIndex_HostMod(url, s_modFiles);
}

// This lobby's name on the server list: net_index_name, else sv_hostname when the player set one (not
// retail's default "BlackOpsPublic", nor the gamertag SV_SpawnServer copies into it at each map), else
// "<name>'s lobby".
static const char *NetDirect_MatchmakingPlaylist(void)
{
    if (Com_IsDedicatedBuild_desc()) return CL_Dedicated_MatchmakingReady() ? CL_Dedicated_MatchmakingPlaylist() : "";
    const char *p = netdirect_matchmakingPlaylist ? Dvar_GetString(netdirect_matchmakingPlaylist) : "";
    if (NETDIRECT_GAME_MODE[0] == 'z') return I_strcmp((char *)p,(char *)"zm")==0 ? p : "";
    return NetDirectIndex_ValidPlaylistId(p) && CL_Matchmaking_IsActive() ? p : "";
}

static void NetDirect_LobbyName(char *out, int size)
{
    UNC_MigrationListing listing;
    if (NetDirect_ListingOverride(listing) && listing.advertised) {
        NetDirect_IndexValue(out, size, listing.name);
        return;
    }
    const char *playlist = NetDirect_MatchmakingPlaylist();
    if (playlist[0] != '\0') {
        const char *name = CL_Matchmaking_GetPlaylistName();
        Com_sprintf(out, size, (char *)"Matchmaking Lobby - %s", name);
        return;
    }
    char player[40];

    NetDirect_IndexValue(out, size, netdirect_indexName != (dvar_t *)0 ? Dvar_GetString(netdirect_indexName) : "");
    if (out[0] != '\0') {
        return;
    }
    NetDirect_IndexValue(player, (int)sizeof(player), NetDirect_PlayerName());
    if (sv_hostname != (dvar_t *)0) {
        NetDirect_IndexValue(out, size, Dvar_GetString(sv_hostname));
        if (out[0] != '\0' && I_stricmp(out, (char *)"BlackOpsPublic") != 0 && I_stricmp(out, player) != 0) {
            return;
        }
    }
    I_strncpyz(out, player, size - 10 > 0 ? size - 10 : size);
    I_strncat(out, size, (char *)(out[0] != '\0' ? "'s lobby" : "Server Lobby"));
}

// The PIN this lobby lists with when it is private: net_index_pin when it is 4 digits, else "" (public).
static const char *NetDirect_IndexPin(void)
{
    const char *pin = netdirect_indexPin != (dvar_t *)0 ? Dvar_GetString(netdirect_indexPin) : "";
    int i;

    for (i = 0; pin[i] >= '0' && pin[i] <= '9'; ++i) {
    }
    return i == 4 && pin[4] == '\0' ? pin : "";
}

// PRIVATEXP-20261215: this host's lobby is private: listed on the Server Browser with a PIN, not Matchmaking (a
// successor after a migration reads the listing it took over). g_scr_main.cpp then awards no progression.
static bool NetDirect_HostLobbyPrivate(void)
{
    UNC_MigrationListing listing;
    if (NetDirect_ListingOverride(listing)) return listing.advertised && listing.pin[0] != '\0' && listing.playlist[0] == '\0';
    return NetDirect_WantsListing() && NetDirect_IndexPin()[0] != '\0' && !NetDirect_MatchmakingSelected();
}

// LOBBYUNLOCK-20261215: the UNC LOBBY's UNLOCK ALL (UNC LOBBY window, host only). Not a dvar: nobody can type it.
// While on, everyone in this host's lobby and match has every weapon, attachment and Create a Class unlocked
// (LUI_CoD_LocalSeam_UnlockAll_NotRetail), the listing says modded and nothing awards progression.
// SYSLINKUNLOCK-20261216: true System Link (the main menu's SYSTEM LINK: a System Link lobby or match that is not a
// listed UNC lobby) always has it on, as retail's System Link has everything unlocked. Not listed, so not modded.
static bool NetDirect_TrueSystemLinkHost(void)
{
    return ((uchar)sSessionModeState & 2) != 0 && !NetDirect_WantsListing() &&
           ((g_lobbyData.inParty != 0 && g_lobbyData.areWeHost != 0) || NetDirect_ServerRunning());
}

static bool NetDirect_HostingUncLobby(void)
{
    return g_lobbyData.inParty != 0 && g_lobbyData.areWeHost != 0 && NetDirect_WantsListing() &&
           !NetDirect_MatchmakingSelected();
}

// The host's own setting (party.cpp marks the host's member with it, sv_client.cpp the game state). Chosen in the
// UNC LOBBY window before or while hosting; it ends with that hosted lobby, or when this player joins another.
static bool NetDirect_LobbyUnlockAllHost(void)
{
#if BO2_ZM
    return false;   // Multiplayer only: Zombies has nothing to unlock
#endif
    static bool hosted;
    if (NetDirect_HostingUncLobby() || NetDirect_ServerRunning()) {
        hosted = true;
    } else if (hosted || (g_lobbyData.inParty != 0 && g_lobbyData.areWeHost == 0)) {
        hosted = false;
        s_lobbyUnlockAll = false;
    }
    if (NetDirect_TrueSystemLinkHost()) return true;   // SYSLINKUNLOCK-20261216
    return s_lobbyUnlockAll && (NetDirect_HostingUncLobby() || NetDirect_ServerRunning());
}

static bool NetDirect_CanSetLobbyUnlockAll(void)
{
#if BO2_ZM
    return false;
#endif
    return !NetDirect_ServerRunning() && !(g_lobbyData.inParty != 0 && g_lobbyData.areWeHost == 0) &&
           !NetDirect_TrueSystemLinkHost();   // SYSLINKUNLOCK: always on there
}

// No progression in this host's match: a private lobby, or UNLOCK ALL.
static bool NetDirect_HostNoProgression(void)
{
    return NetDirect_HostLobbyPrivate() || NetDirect_LobbyUnlockAllHost();
}

extern "C" bool NetDirect_LobbyUnlockAll(void);

extern "C" bool NetDirect_Ui_LobbyUnlockAll(int *canChange)
{
    NetDirect_LobbyUnlockAllHost();
    *canChange = NetDirect_CanSetLobbyUnlockAll() ? 1 : 0;
    if (g_lobbyData.inParty != 0 && g_lobbyData.areWeHost == 0) return NetDirect_LobbyUnlockAll();   // the host's
    return s_lobbyUnlockAll || NetDirect_TrueSystemLinkHost();
}

extern "C" int NetDirect_Ui_SetLobbyUnlockAll(int on)
{
    NetDirect_LobbyUnlockAllHost();
    if (!NetDirect_CanSetLobbyUnlockAll()) return 0;
    if (s_lobbyUnlockAll != (on != 0)) {
        s_lobbyUnlockAll = on != 0;
        Com_Printf(0, "[unc-lobby] UNLOCK ALL %s (modded: no progression)\n", s_lobbyUnlockAll ? "on" : "off");
    }
    return 1;
}

// What this client plays with: its own setting when it hosts; in a match the host's game state (uncUnlock);
// in a lobby the host's member flag (0x80).
extern "C" bool NetDirect_LobbyUnlockAll(void)
{
#if BO2_ZM
    return false;
#endif
    if (g_lobbyData.inParty != 0 && g_lobbyData.areWeHost != 0) return NetDirect_LobbyUnlockAllHost();
    if (clientUIActives[0].connectionState >= CA_PRIMED && !NetDirect_ServerRunning() && cls.gameState.stringData) {
        char *systemInfo = cls.gameState.stringData + cls.gameState.stringOffsets[1];
        const char *value = Info_ValueForKey(systemInfo, (char *)"uncUnlock");
        if (value[0] != '\0') return value[0] == '1';
    }
    // SYSLINKUNLOCK-20261216: any lobby, a true System Link one too (retail and older hosts never set 0x80).
    if (g_lobbyData.inParty == 0) return false;
    const int host = (int)g_lobbyData.currentHost.hostNum;
    if (host < 0 || host >= 18 || g_lobbyData.partyMembers[host].status < 2) return false;
    return (g_lobbyData.partyMembers[host].specialFlags & 0x80) != 0;
}

bool UNC_DirectMigrationCaptureListing(UNC_MigrationListing &listing)
{
    listing = {};
    NetDirectIndexHostStatus status = {};
    NetDirectIndex_GetHostStatus(&status);
    if (NetDirect_LanOnly() || !NetDirect_WantsListing() || !status.listed || status.error[0]) return true;
    if (!NetDirect_ListingOverride(listing)) {
        const char *pin = netdirect_indexPin ? Dvar_GetString(netdirect_indexPin) : "";
        if (*pin && !*NetDirect_IndexPin()) return false;
        listing.advertised = true;
        NetDirect_LobbyName(listing.name, sizeof(listing.name));
        I_strncpyz(listing.pin, (char *)pin, sizeof(listing.pin));
        const char *playlist = NetDirect_MatchmakingPlaylist();
        if (strlen((uchar *)playlist) >= sizeof(listing.playlist)) return false;
        I_strncpyz(listing.playlist, (char *)playlist, sizeof(listing.playlist));
    }
    return UNC_MigrationListingCodec::IsValid(listing);
}

void UNC_DirectMigrationRetireListing()
{
    {
        NetDirectListingGuard guard;
        netdirect_listingOverride = true;
        netdirect_listingWasHosting = NetDirect_ServerRunning();
        netdirect_migratedListing = {};
        ++netdirect_listingRevision;
        NetDirectIndex_HostFrame(0, "");
    }
}

bool UNC_DirectMigrationApplyListing(const UNC_MigrationListing &listing)
{
    if (!NetDirect_ServerRunning() || !UNC_MigrationListingCodec::IsValid(listing)) return false;
    {
        NetDirectListingGuard guard;
        netdirect_migratedListing = listing;
        netdirect_listingWasHosting = true;
        netdirect_listingOverride = true;
        ++netdirect_listingRevision;
    }
    netdirect_indexServer[0] = '\0';
    InterlockedExchange((LONG *)&netdirect_indexPollTime, (LONG)timeGetTime() - NETDIRECT_INDEX_POLL_MS);
    return true;
}

// This lobby, as the heartbeat carries it.
#if defined(_WIN32) && !defined(T6_NX)
void UNC_DirectMigrationNotifyFollowersOfListing()
{
    struct Delivery {
        ulong64 xuid;
        int challenge;
        unsigned revision;
        char listingId[8];
    };
    static Delivery delivered[18] = {};
    static unsigned lastPoll;
    const unsigned now = timeGetTime();
    if (now - lastPoll < 500 || !svs.clients || sv.state != SS_GAME) return;
    lastPoll = now;
    UNC_MigrationListing listing = {};
    unsigned revision;
    if (!NetDirect_ListingOverride(listing, &revision) || !listing.advertised) return;
    NetDirectIndexHostStatus status = {};
    NetDirectIndex_GetHostStatus(&status);
    if (!status.listed || status.error[0] || status.id[6] != '\0') return;
    for (unsigned i = 0; i < 6; ++i) {
        const char ch = status.id[i];
        if (!(ch >= 'A' && ch <= 'Z') && !(ch >= '0' && ch <= '9')) return;
    }
    for (int slot = 0; slot < svs.clientCount && slot < 18; ++slot) {
        const auto &cl = svs.clients[slot];
        if (cl.header.state != CS_ACTIVE || UNC_DirectMigrationAdmittedFamily(slot, cl.xuid) != 2 ||
            !StandbyCanQueueReliable(slot, 1)) continue;
        auto &sent = delivered[slot];
        if (sent.xuid == cl.xuid && sent.challenge == cl.challenge && sent.revision == revision &&
            I_strcmp(sent.listingId, status.id) == 0) continue;
        SV_GameSendServerCommand(slot, SV_CMD_RELIABLE, va("T uncmigl %s", status.id));
        sent.xuid = cl.xuid;
        sent.challenge = cl.challenge;
        sent.revision = revision;
        I_strncpyz(sent.listingId, status.id, sizeof(sent.listingId));
        Com_Printf(0, "[migration] notified follower slot %d of successor listing %s\n", slot, status.id);
    }
}
#endif

static void NetDirect_IndexInfo(char *info, int size, const UNC_MigrationListing *listing = nullptr)
{
    static char s_modLines[NETDIRECT_MOD_LIST];
    char name[64];
    char mapname[48];
    char gametype[24];
    char location[32];
    char laddr[32];
    char platform[12];
    char uid[36];
    char modKeys[112];
    char modHash[NETDIRECT_MOD_HASH];
    const char *mod;
    const char *pin;
    unsigned int localIp = 0;
    bool zombies = NETDIRECT_GAME_MODE[0] == 'z';
    bool match = NetDirect_ServerRunning();
    int players;
    int maxPlayers;
    int bound = NetDirectSock_Port();
    const unsigned char *b;

    if (listing) NetDirect_IndexValue(name, sizeof(name), listing->name);
    else NetDirect_LobbyName(name, (int)sizeof(name));
    if (Com_IsDedicatedBuild_desc() || (listing && match)) {
        // A successor may still have the previous menu selection on this device.
        // The authoritative server owns the loaded map and mode.
        NetDirect_IndexValue(mapname, (int)sizeof(mapname), sv_mapname != (dvar_t *)0 ? Dvar_GetString(sv_mapname) : "");
        NetDirect_IndexValue(gametype, (int)sizeof(gametype), g_gametype != (dvar_t *)0 ? Dvar_GetString(g_gametype) : "");
    } else {
        NetDirect_IndexValue(mapname, (int)sizeof(mapname), Dvar_GetString(ui_mapname));
        NetDirect_IndexValue(gametype, (int)sizeof(gametype), Dvar_GetString(ui_gametype));
    }
    NetDirect_IndexValue(location, (int)sizeof(location), zombies ? Dvar_GetString(ui_zm_mapstartlocation) : "");
    players = match ? G_MigrationListingOccupancy() : Party_CountMembersEvenIfInactive(&g_lobbyData);
    // The lobby: this host's own split-screen guest is not a party member; it counts (the match counts it
    // among its clients).
    if (!match) {
        players += CL_SplitGuest_HostBringsGuest_NotRetail();
    }
    maxPlayers = match ? G_MigrationAdmissionCapacity() :
                 party_maxplayers != (dvar_t *)0 ? Dvar_GetInt(party_maxplayers) : 0;
    laddr[0] = '\0';
    if (NetDirectIndex_GetAddress((unsigned int *)0, (unsigned short *)0, &localIp) && localIp != 0 && bound != 0) {
        b = (const unsigned char *)&localIp;
        Com_sprintf(laddr, (int)sizeof(laddr), (char *)"\\laddr\\%u.%u.%u.%u:%d", (uint)b[0], (uint)b[1], (uint)b[2],
                    (uint)b[3], bound);
    }
    NetDirect_IndexValue(platform, (int)sizeof(platform),
                         netdirect_indexPlatform != (dvar_t *)0 ? Dvar_GetString(netdirect_indexPlatform) : NETDIRECT_PLATFORM);
    NetDirect_IndexValue(uid, (int)sizeof(uid), netdirect_indexUid != (dvar_t *)0 ? Dvar_GetString(netdirect_indexUid) : "");
    // The mod at once; its list hash once the folder is read (the heartbeat goes again when it changes).
    modKeys[0] = '\0';
    if (NetDirect_OwnMod(&mod, modHash, s_modLines, (int)sizeof(s_modLines)) == NETDIRECT_MOD_DONE) {
        Com_sprintf(modKeys, (int)sizeof(modKeys), (char *)"\\mod\\%s\\modhash\\%s", mod, modHash);
    } else if (mod[0] != '\0') {
        Com_sprintf(modKeys, (int)sizeof(modKeys), (char *)"\\mod\\%s", mod);
    }
    bool hostModded = NetDirect_HostIsModded(mapname, match);
    if (hostModded) I_strncat(modKeys, sizeof(modKeys), (char *)"\\modded\\1");
    // Only the wire copy gets the fallback badge. Both old indexers and old
    // browsers can show script hosts without inventing a client mod requirement.
    NetDirectMod_HostName(name, hostModded && mod[0] == '\0', name, sizeof(name));
    // A private lobby: the indexer keeps the PIN to itself and lists the lobby locked.
    pin = listing ? listing->pin : NetDirect_IndexPin();
    Com_sprintf(info, size,
                (char *)"\\hostname\\%s\\mapname\\%s\\gametype\\%s%s%s\\players\\%d\\max\\%d\\state\\%s\\protocol\\%d"
                        "\\netfieldchk\\%u\\mode\\%s\\nat\\%s\\showip\\%d\\plat\\%s\\uid\\%s%s%s%s%s\\phase\\%s",
                name, mapname, gametype, location[0] != '\0' ? "\\zmloc\\" : "", location, players, maxPlayers,
                match ? "match" : "lobby", BO2_NET_PROTOCOL, msg_NetFieldChecksum, NETDIRECT_GAME_MODE,
                NetDirect_IndexNat(), netdirect_indexShowIp != (dvar_t *)0 && Dvar_GetBool(netdirect_indexShowIp) ? 1 : 0,
                platform, uid, laddr, modKeys, pin[0] != '\0' ? "\\pin\\" : "", pin, NetDirect_LobbyPhase());
    const char *playlist = listing ? listing->playlist : NetDirect_MatchmakingPlaylist();
    if (playlist[0] != '\0') {
        I_strncat(info, size, (char *)"\\mm\\");
        I_strncat(info, size, (char *)playlist);
        const char *revision=CL_Matchmaking_GetConfigRevision();
        if(revision[0]) { I_strncat(info,size,(char *)"\\mmrev\\"); I_strncat(info,size,(char *)revision); }
        if(NETDIRECT_GAME_MODE[0]=='z') {
            const char *keys[]={"ui_zm_gamemodegroup"};
            const char *wire[]={"\\zmgroup\\"};
            for(int i=0;i<1;++i) {
                dvar_t *v=Dvar_FindVar((char *)keys[i]);
                if(v) { char value[32]; NetDirect_IndexValue(value,sizeof(value),Dvar_GetString(v));
                    I_strncat(info,size,(char *)wire[i]); I_strncat(info,size,value); }
            }
        }
    }
}

// Presence: where this game is, for the indexer's player counts and admin page.
static const char *NetDirect_PresenceState(bool hosting)
{
    if (hosting) {
        return "host";
    }
    if ((int)clientUIActives[0].connectionState >= (int)CA_CONNECTED) {
        return "play";
    }
    return Party_CountMembersEvenIfInactive(&g_lobbyData) > 1 ? "lobby" : "menu";
}

// Wii U consoles (the Unbound PC-connect mod) ask a host for its info with a "ub_" challenge before
// they join from the same address; PC clients' challenges are numbers. The host remembers those
// addresses, so its roster can name their device.
#define NETDIRECT_WIIU_PEERS 32
static struct {
    unsigned int ip;          // network order
    unsigned short port;      // host order
} netdirect_wiiuPeers[NETDIRECT_WIIU_PEERS];
static volatile LONG netdirect_wiiuNext;

static bool NetDirect_IsWiiUPeer(unsigned int ip, unsigned short port)
{
    int i;

    for (i = 0; i < NETDIRECT_WIIU_PEERS; ++i) {
        if (netdirect_wiiuPeers[i].ip == ip && netdirect_wiiuPeers[i].port == port && ip != 0) {
            return true;
        }
    }
    return false;
}

// Recv hook: data is the raw datagram (serverID, localNetID, then ffffffff and the text when out of band).
static void NetDirect_NoteWiiUQuery(unsigned int ip, unsigned short port, const uchar *data, int len)
{
    static const char marker[] = "\xff\xff\xff\xffgetinfo ub_";
    int n = (int)sizeof(marker) - 1;
    int i;

    if (len < 3 + n || NetDirect_IsWiiUPeer(ip, ntohs(port))) {
        return;
    }
    for (i = 0; i < n; ++i) {
        if (data[3 + i] != (uchar)marker[i]) {
            return;
        }
    }
    i = (int)((unsigned long)InterlockedIncrement((LONG *)&netdirect_wiiuNext) % NETDIRECT_WIIU_PEERS);
    netdirect_wiiuPeers[i].ip = ip;
    netdirect_wiiuPeers[i].port = ntohs(port);
}

// One roster line, "<ip>:<port> <plat|-> <name>": the address as this host sees it.
static int NetDirect_RosterLine(char *out, int size, int used, netadr_t *adr, const char *name)
{
    char clean[40];
    char line[96];
    const unsigned char *b = (const unsigned char *)&(adr->field0_0x0).inaddr;
    int n;

    NetDirect_IndexValue(clean, (int)sizeof(clean), name);
    n = Com_sprintf(line, (int)sizeof(line), (char *)"%u.%u.%u.%u:%u %s %s\n", (uint)b[0], (uint)b[1], (uint)b[2],
                    (uint)b[3], (uint)adr->port,
                    NetDirect_IsWiiUPeer((adr->field0_0x0).inaddr, adr->port) ? "wiiu" : "-",
                    clean[0] != '\0' ? clean : "-");
    if (n <= 0 || used + n >= size) {
        return used;
    }
    I_strncpyz(out + used, line, size - used);
    return used + n;
}

// Who is in this match (svs.clients) or lobby (g_lobbyData) besides the host itself: the remote
// players on the direct transport (the host's own slot is local, bots have no address).
static void NetDirect_IndexRoster(char *out, int size)
{
    int used = 0;
    int count;
    int i;

    out[0] = '\0';
    if (NetDirect_ServerRunning() && svs.clients != (client_t *)0) {
        count = com_maxclients != (dvar_t *)0 ? Dvar_GetInt(com_maxclients) : 0;
        for (i = 0; i < count && i < 64; ++i) {
            client_t *cl = &svs.clients[i];
            if ((cl->header).state > 4 && NET_IsDirectAdr_NotRetail(&(cl->header).netchan.remoteAddress)) {
                used = NetDirect_RosterLine(out, size, used, &(cl->header).netchan.remoteAddress, cl->name);
            }
        }
        return;
    }
    for (i = 0; i < 19; ++i) {
        PartyMember *member = &g_lobbyData.partyMembers[i];
        if (member->status != 0 && NET_IsDirectAdr_NotRetail(&(member->platformAddr).netAddr)) {
            used = NetDirect_RosterLine(out, size, used, &(member->platformAddr).netAddr, member->gamertag);
        }
    }
}

extern "C" bool LUI_CoD_LocalSeam_UnlockAll_NotRetail(void);   // lui_cod_pc/lui_cod_local_seam_client.cpp

// Recv hook side, twice a second: the heartbeat while this game hosts a lobby
// with net_index_publish 1 (a bye when it stops), and the host's reports.
#if defined(T6_NX) && NX_DIAG
extern "C" bool NX_LobbyDiagEnabled(void);
extern "C" void NX_LobbyDiagSection(const char *name,unsigned int ms);
struct NX_LobbyNetworkTimer {
    bool active;DWORD start;
    NX_LobbyNetworkTimer():active(NX_LobbyDiagEnabled()),start(active ? timeGetTime() : 0) {}
    ~NX_LobbyNetworkTimer() { if(active) NX_LobbyDiagSection("UNC index/presence",timeGetTime()-start); }
};
#endif
static void NetDirect_PollIndex(bool hosting)
{
#if defined(T6_NX) && NX_DIAG
    NX_LobbyNetworkTimer lobbyTiming;
#endif
    char info[1024];
    char roster[1200];
    char notice[96];
    NetDirectIndexHostStatus status;
    const char *address;
    const char *state;
    const char *server;
    unsigned int ip;
    unsigned short port;
    int type;
    int value;
    bool publish;
    LONG now = (LONG)timeGetTime();
    LONG last = netdirect_indexPollTime;

    if (netdirect_index == (dvar_t *)0 || now - last < NETDIRECT_INDEX_POLL_MS ||
        InterlockedCompareExchange((LONG *)&netdirect_indexPollTime, now, last) != last) {
        return;
    }
    NetDirect_StatusPingFrame(now, hosting);   // PINGSTATUS-20261216
    if (NetDirect_LanOnly()) {
        // Clear the resolved indexer and pending UNC state, but retain the LAN UDP socket.
        NetDirectIndex_SetAddress("");
        NetDirectIndex_HostFrame(0,"");
        NetDirectIndex_PresenceFrame(0,NETDIRECT_GAME_MODE,"","");
        netdirect_ixjoin.active=false;
        netdirect_returnUntil=0;
        netdirect_indexServer[0]='\0';
        if (hosting) LUI_CoD_LocalSeam_UnlockAll_NotRetail();
        return;
    }
    address = Dvar_GetString(netdirect_index);
    NetDirect_ReadySelectionFrame();
    NetDirect_JoinStaleFrame(now);
    NetDirect_ReturnFrame(now);
    if (hosting) {
        // A host's own server accepts every unlocked class, DLC weapons too (ui_unlockAll).
        LUI_CoD_LocalSeam_UnlockAll_NotRetail();
    }
    NetDirectIndex_SetAddress(address);
    NetDirectIndex_SetIdentity(netdirect_indexUid != (dvar_t *)0 ? Dvar_GetString(netdirect_indexUid) : "",
                               netdirect_indexPlatform != (dvar_t *)0 ? Dvar_GetString(netdirect_indexPlatform) : NETDIRECT_PLATFORM,
                               NetDirect_PlayerName());
    if (netdirect_indexMenuHost != (dvar_t *)0 && Dvar_GetBool(netdirect_indexMenuHost)) {
        if (hosting) {
            netdirect_indexMenuHostSeen = true;
            netdirect_indexMenuHostIdleSince = 0;
        } else if (netdirect_indexMenuHostSeen) {
            if (netdirect_indexMenuHostIdleSince == 0) {
                netdirect_indexMenuHostIdleSince = now | 1;
            } else if (now - netdirect_indexMenuHostIdleSince >= NETDIRECT_INDEX_MENUHOST_END_MS) {
                Dvar_SetBoolFromSource(netdirect_indexMenuHost, false, DVAR_SOURCE_INTERNAL);
                netdirect_indexMenuHostSeen = false;
                netdirect_indexMenuHostIdleSince = 0;
                Dvar_SetStringFromSource(netdirect_matchmakingPlaylist, (char *)"");
                Com_Printf(0, (char *)"[index] the Server Lobby closed; later lobbies are not listed unless hosted from the SERVER BROWSER\n");
            }
        }
    }
    if (!hosting && !NetDirect_ServerRunning() && !NetDirect_HostingLobby()) {
        NetDirectListingGuard guard;
        if (netdirect_listingWasHosting) {
            netdirect_listingOverride = false;
            netdirect_listingWasHosting = false;
            netdirect_migratedListing = {};
            ++netdirect_listingRevision;
        }
    }
    UNC_MigrationListing listing = {};
    unsigned listingRevision;
    const bool transferred = NetDirect_ListingOverride(listing, &listingRevision);
    publish = hosting && address[0] != '\0' && (transferred ? listing.advertised : NetDirect_WantsListing());
    // Frontend entry normally restarts clean first; manual dvar/console paths
    // must not advertise a matchmaking host while any fs_game remains active.
    if (NetDirect_MatchmakingSelected() && NetDirect_HasFsGame()) publish = false;
    if (Com_IsDedicatedBuild_desc() && CL_Dedicated_MatchmakingConfigured() && !CL_Dedicated_MatchmakingReady()) publish = false;
    bool waitForModInventory = false;
    if (publish) {
        NetDirectIndex_GetHostStatus(&status);
        if (!status.publishing) {
            const char *mod;
            char hash[NETDIRECT_MOD_HASH];
            static char lines[NETDIRECT_MOD_LIST];
            waitForModInventory = NetDirect_OwnMod(&mod, hash, lines, sizeof(lines)) == NETDIRECT_MOD_BUSY;
        }
    }
#ifdef T6_NX
    {
        // Why a hosted lobby is or is not on the list, once per change.
        static int s_hostState = -1;
        const bool menuHost = netdirect_indexMenuHost != (dvar_t *)0 && Dvar_GetBool(netdirect_indexMenuHost);
        const int hostState = (hosting ? 1 : 0) | (menuHost ? 2 : 0) | (publish ? 4 : 0) | (waitForModInventory ? 8 : 0) |
                              (NetDirect_HasFsGame() ? 16 : 0) | (NetDirect_MatchmakingSelected() ? 32 : 0);
        if (hostState != s_hostState) {
            s_hostState = hostState;
            MT_DiagPrint_NotRetail(va("[index] host state: hosting %d, listed from the menu %d, publish %d, waiting for mod list %d, "
                                      "fs_game %d, matchmaking %d, indexer '%s'\n", (int)hosting, (int)menuHost, (int)publish,
                                      (int)waitForModInventory, (int)NetDirect_HasFsGame(),
                                      (int)NetDirect_MatchmakingSelected(), address));
        }
    }
#endif
    // A cold loose-only folder must never first appear as a required download.
    // Hold only its initial publication; an existing listing keeps its heartbeat.
    if (publish && !waitForModInventory) {
        // Retail's SV_SpawnServer names the server after the host's gamertag at each map: a listed lobby
        // keeps the name its host gave it (UNC LOBBY settings) in the game's own server info too.
        if (!transferred && sv_hostname != (dvar_t *)0 && netdirect_indexName != (dvar_t *)0 && Dvar_GetString(netdirect_indexName)[0] != '\0') {
            NetDirect_IndexValue(info, 32, Dvar_GetString(netdirect_indexName));
            if (info[0] != '\0' && I_strcmp(Dvar_GetString(sv_hostname), info) != 0) {
                Dvar_SetStringFromSource(sv_hostname, info);
            }
        }
        NetDirect_IndexInfo(info, (int)sizeof(info), transferred ? &listing : nullptr);
        {
            NetDirectListingGuard guard;
            if (listingRevision != netdirect_listingRevision) return;
            NetDirectIndex_HostFrame(1, info);
        }
        NetDirect_IndexRoster(roster, (int)sizeof(roster));
        NetDirectIndex_HostRoster(roster);
        NetDirect_HostModFiles();
    } else if (!publish) {
        NetDirectIndex_HostFrame(0, "");
    }
    // Presence: the hosted lobby's id, or the server joined through the browser.
    state = NetDirect_PresenceState(hosting);
    if (hosting) {
        NetDirectIndex_GetHostStatus(&status);
        server = status.listed ? status.id : "";
    } else {
        if (state[0] != 'm' || netdirect_returnUntil != 0) {
            netdirect_indexServerMenuSince = 0;
        } else if (netdirect_indexServerMenuSince == 0) {
            netdirect_indexServerMenuSince = now | 1;
        } else if (now - netdirect_indexServerMenuSince >= NETDIRECT_INDEX_LEFT_MS) {
            netdirect_indexServer[0] = '\0';
        }
        server = netdirect_indexServer;
    }
    NetDirectIndex_PresenceFrame(address[0] != '\0' && !NetDirect_SplitScreenMatch() &&
                                 (netdirect_indexPresence == (dvar_t *)0 || Dvar_GetBool(netdirect_indexPresence)),
                                 NETDIRECT_GAME_MODE, state, server);
    while (NetDirectIndex_TakeHostEvent(&type, &ip, &port, &value)) {
        NetDirectIndex_GetHostStatus(&status);
        if (type == NETDIRECT_INDEX_EV_LISTED) {
            Com_Printf(0, (char *)"[index] this lobby is on the server list as %s (%s); players find it with  servers\n",
                       status.id, address);
            MT_DiagPrint_NotRetail(va("[index] listed as %s on %s\n", status.id, address));
        } else if (type == NETDIRECT_INDEX_EV_PUNCH) {
            if (value != 0) NetDirect_NoteVoiceRelay(ip, (unsigned short)port);
            Com_Printf(0, (char *)"[index] a player is joining%s: opening the way to %s\n",
                       value != 0 ? " through the relay" : "", NetDirect_IpPort(ip, port));
            MT_DiagPrint_NotRetail(va("[index] punch request: %s%s\n", NetDirect_IpPort(ip, port), value != 0 ? " (relay)" : ""));
        } else if (type == NETDIRECT_INDEX_EV_ERROR) {
            Com_PrintError(0, (char *)"^1[index] the indexer refused this lobby: %s\n", status.error);
            MT_DiagPrint_NotRetail(va("[index] the indexer refused this lobby: %s\n", status.error));
        } else if (type == NETDIRECT_INDEX_EV_UNLISTED) {
            Com_Printf(0, (char *)"[index] this lobby is off the server list\n");
        } else if (type == NETDIRECT_INDEX_EV_KICKED) {
            // The server admins removed this player: leave. The host drops this game's packets
            // as well (block), so a lobby it stays in times it out.
            NetDirectIndex_GetNotice(notice, (int)sizeof(notice));
            Com_PrintError(0, (char *)"^1[index] the server admins removed you from this game: %s\n", notice);
            MT_DiagPrint_NotRetail(va("[index] kicked by the server admins: %s\n", notice));
            NetDirect_UiJoinText(va("Removed by the server admins: %s", notice));
            netdirect_ixjoin.active = false;
            netdirect_returnUntil = 0;
            netdirect_indexServer[0] = '\0';
            Cbuf_AddText(LOCAL_CLIENT_0, (char *)"disconnect\n");
        } else if (type == NETDIRECT_INDEX_EV_STOPPED) {
            NetDirectIndex_GetNotice(notice, (int)sizeof(notice));
            Com_PrintError(0, (char *)"^1[index] the server admins took this lobby off the list: %s\n", notice);
            MT_DiagPrint_NotRetail(va("[index] lobby stopped by the server admins: %s\n", notice));
        } else if (type == NETDIRECT_INDEX_EV_BLOCKED) {
            Com_Printf(0, (char *)"[index] the server admins kicked %s from this lobby; dropping it for %d min\n",
                       NetDirect_IpPort(ip, port), (value + 59) / 60);
            MT_DiagPrint_NotRetail(va("[index] admin kick: blocking %s for %d s\n", NetDirect_IpPort(ip, port), value));
        }
    }
}

// ---------------------------------------------------------------------------
// `join <code>` behind the host's own router (2026-10-20, two phones on one
// Wi-Fi). The code names the host's internet address; a client behind the same
// NAT sends there and the router does not loop it back to the host (the probe
// came back to the client itself), and the host drops the DHT request from its
// own public address (NETDIRECT_JOIN_DROP_SELF). So a code join also asks the
// local network: a raw datagram "T6RLAN?" + the code's ip:port, broadcast to
// net_port .. + 3. Only the host whose invite address that is answers
// "T6RLAN!" + the same ip:port, and the join goes on through the answering LAN
// address, the path `join <LAN ip>` already uses. Raw datagrams (not OOB text),
// taken in the recv hook like STUN and DHT answers, so the engine never sees them.
// ---------------------------------------------------------------------------
static bool NetDirect_IsLanAddress(unsigned int ip);
#define NETDIRECT_LANPROBE_LEN 13                  // 7-byte tag + ip (4, network order) + port (2, network order)
#define NETDIRECT_LANPROBE_SECONDS 20
static const unsigned char netdirect_lanAskTag[7] = {'T', '6', 'R', 'L', 'A', 'N', '?'};
static const unsigned char netdirect_lanHereTag[7] = {'T', '6', 'R', 'L', 'A', 'N', '!'};
static volatile LONG netdirect_lanProbeIp;        // the code's ip while a code join asks the LAN, 0 when not
static volatile LONG netdirect_lanProbePort;      // its port, host order
static volatile LONG netdirect_lanFoundIp;        // the LAN address that answered, 0 until one does
static volatile LONG netdirect_lanFoundPort;      // host order

static bool NetDirect_LanTagIs(const unsigned char *data, const unsigned char *tag)
{
    int i;

    for (i = 0; i < 7 && data[i] == tag[i]; ++i) {
    }
    return i == 7;
}

static void NetDirect_LanProbeFill(unsigned char *packet, const unsigned char *tag, unsigned int ip, unsigned short port)
{
    memcpy((uchar *)packet, (uchar *)tag, 7);
    memcpy((uchar *)packet + 7, (uchar *)&ip, 4);
    packet[11] = (unsigned char)(port >> 8);
    packet[12] = (unsigned char)port;
}

// Client: one round of the question, every interface's broadcast and net_port .. + 3.
static void NetDirect_LanProbeSend(void)
{
    unsigned int addrs[NETDIRECT_LAN_IFACES];
    unsigned int broadcasts[NETDIRECT_LAN_IFACES];
    unsigned char packet[NETDIRECT_LANPROBE_LEN];
    int count;
    int i;
    int p;

    NetDirect_LanProbeFill(packet, netdirect_lanAskTag, (unsigned int)netdirect_lanProbeIp,
                           (unsigned short)netdirect_lanProbePort);
    count = NetDirectSock_Interfaces(addrs, broadcasts, NETDIRECT_LAN_IFACES);
    if (count <= 0) {
        broadcasts[0] = 0xffffffffu;
        count = 1;
    }
    for (i = 0; i < count; ++i) {
        for (p = 0; p < NETDIRECT_PORT_TRIES; ++p) {
            NetDirectSock_Send(broadcasts[i], htons((unsigned short)(NETDIRECT_DEFAULT_PORT + p)), packet, (int)sizeof(packet));
        }
    }
}

// Recv hook: true when the datagram was a LAN probe (either way), which never goes on.
static bool NetDirect_TakeLanProbe(unsigned int ip, unsigned short port, const unsigned char *data, int len, bool hosting)
{
    NetDirectNatResult result;
    unsigned int codeIp;
    unsigned short codePort;
    unsigned int ownIp = 0;
    unsigned short ownPort = 0;
    unsigned char answer[NETDIRECT_LANPROBE_LEN];

    if (len != NETDIRECT_LANPROBE_LEN) {
        return false;
    }
    memcpy((uchar *)&codeIp, (uchar *)(data + 7), 4);
    codePort = (unsigned short)((data[11] << 8) | data[12]);
    if (NetDirect_LanTagIs(data, netdirect_lanAskTag)) {
        // Host: answer only for this game's own invite address, and only to the local network.
        NetDirectNat_GetResult(&result);
        if (hosting && NetDirect_IsLanAddress(ip) && NetDirect_InviteAddress(&result, &ownIp, &ownPort) &&
            ownIp == codeIp && ownPort == codePort) {
            NetDirect_LanProbeFill(answer, netdirect_lanHereTag, codeIp, codePort);
            NetDirectSock_Send(ip, port, answer, (int)sizeof(answer));
            MT_DiagPrint_NotRetail(va("[netdirect] code join from the local network: %s asked for this lobby\n",
                                      NetDirect_IpPort(ip, ntohs(port))));
        }
        return true;
    }
    if (NetDirect_LanTagIs(data, netdirect_lanHereTag)) {
        // Client: the host of the code being joined answered from the local network.
        if (netdirect_lanProbeIp != 0 && (unsigned int)netdirect_lanProbeIp == codeIp &&
            (unsigned short)netdirect_lanProbePort == codePort && NetDirect_IsLanAddress(ip) && netdirect_lanFoundIp == 0) {
            InterlockedExchange((LONG *)&netdirect_lanFoundPort, (LONG)ntohs(port));
            InterlockedExchange((LONG *)&netdirect_lanFoundIp, (LONG)ip);
        }
        return true;
    }
    return false;
}

// ---------------------------------------------------------------------------
// NOT RETAIL: the SYSTEM LINK GAMES list (the server list behind JOIN; Lua in
// hks_pc/hks_lib_package.cpp). The `lan` scan above only finds matches (a
// server answers getinfo); a host still in its lobby runs no server. So the
// list asks the local network the way a code join does: a raw datagram
// "T6RLAN*" + a 4-byte nonce, broadcast to net_port .. + 3, and every game that
// is hosting (lobby or match) answers "T6RLAN=" + the nonce + an info string
// (host name, map, mode, players, whether a match runs). The address to join is
// the answer's source.
// ---------------------------------------------------------------------------
#define NETDIRECT_LIST_MAX 16
#define NETDIRECT_LIST_ASK_LEN 11
static const unsigned char netdirect_listAskTag[7] = {'T', '6', 'R', 'L', 'A', 'N', '*'};
static const unsigned char netdirect_listHereTag[7] = {'T', '6', 'R', 'L', 'A', 'N', '='};
static struct {
    volatile LONG lock;   // the client and server threads both read packets
    unsigned int nonce;
    int start;
    int sends;
    int count;
    bool noLan;   // no local-network address (no Wi-Fi): the menu says so
    struct {
        unsigned int ip;      // network order
        unsigned short port;  // host order
        char info[256];
    } found[NETDIRECT_LIST_MAX];
} netdirect_list;

static void NetDirect_ListLock(void)
{
    while (InterlockedCompareExchange((LONG *)&netdirect_list.lock, 1, 0) != 0) {
    }
}

static void NetDirect_ListUnlock(void)
{
    InterlockedExchange((LONG *)&netdirect_list.lock, 0);
}

static void NetDirect_ListSend(void)
{
    unsigned int addrs[NETDIRECT_LAN_IFACES];
    unsigned int broadcasts[NETDIRECT_LAN_IFACES];
    unsigned char packet[NETDIRECT_LIST_ASK_LEN];
    int count;
    int i;
    int p;

    memcpy((uchar *)packet, (uchar *)netdirect_listAskTag, 7);
    memcpy((uchar *)packet + 7, (uchar *)&netdirect_list.nonce, 4);
    count = NetDirectSock_Interfaces(addrs, broadcasts, NETDIRECT_LAN_IFACES);
    if (count <= 0) {
        broadcasts[0] = 0xffffffffu;
        count = 1;
    }
    for (i = 0; i < count; ++i) {
        for (p = 0; p < NETDIRECT_PORT_TRIES; ++p) {
            NetDirectSock_Send(broadcasts[i], htons((unsigned short)(NETDIRECT_DEFAULT_PORT + p)), packet, (int)sizeof(packet));
        }
    }
    ++netdirect_list.sends;
}

// Engine.ServerListRefreshServers: a new search; the list empties.
extern "C" void NetDirect_ServerListRefresh_NotRetail(void)
{
    if (netdirect_enabled != (dvar_t *)0 && !Dvar_GetBool(netdirect_enabled)) {
        return;
    }
    if (NetDirect_Open() == 0) {
        return;
    }
    {
        unsigned int addrs[NETDIRECT_LAN_IFACES];
        unsigned int broadcasts[NETDIRECT_LAN_IFACES];
        netdirect_list.noLan = NetDirectSock_Interfaces(addrs, broadcasts, NETDIRECT_LAN_IFACES) <= 0 ||
                               !NetDirect_IsLanAddress(addrs[0]);
    }
    NetDirect_ListLock();
    netdirect_list.count = 0;
    netdirect_list.nonce = (uint)(int)timeGetTime() * 2654435761u ^ (uint)GetTickCount();
    netdirect_list.start = (int)timeGetTime();
    netdirect_list.sends = 0;
    NetDirect_ListUnlock();
    NetDirect_ListSend();
}

// The games found so far, or -1 when this device has no local-network address (no Wi-Fi). Asks twice
// more in the first 3 s, in case a broadcast was lost.
extern "C" int NetDirect_ServerListCount_NotRetail(void)
{
    int elapsed = (int)timeGetTime() - netdirect_list.start;

    if (netdirect_list.noLan && netdirect_list.count == 0) {
        return -1;
    }

    if (netdirect_list.sends > 0 && netdirect_list.sends < 3 && elapsed >= 700 * netdirect_list.sends && elapsed < 3000) {
        NetDirect_ListSend();
    }
    return netdirect_list.count;
}

// Entry i for the menu, display names already resolved on this side.
extern "C" int NetDirect_ServerListEntry_NotRetail(int index, char *host, int hostSize, char *map, int mapSize, char *mode,
                                                   int modeSize, char *addr, int addrSize, int *clients, int *inGame)
{
    char info[256];
    char value[64];
    unsigned int ip;
    unsigned short port;

    NetDirect_ListLock();
    if (index < 0 || index >= netdirect_list.count) {
        NetDirect_ListUnlock();
        return 0;
    }
    I_strncpyz(info, netdirect_list.found[index].info, (int)sizeof(info));
    ip = netdirect_list.found[index].ip;
    port = netdirect_list.found[index].port;
    NetDirect_ListUnlock();
    // Info_ValueForKey hands back a buffer the next call reuses: copy each value first.
    I_strncpyz(host, Info_ValueForKey(info, (char *)"hostname"), hostSize);
    I_strncpyz(value, Info_ValueForKey(info, (char *)"mapname"), (int)sizeof(value));
    I_strncpyz(map, value[0] != '\0' ? UI_GetMapDisplayName(value) : (char *)"", mapSize);
    I_strncpyz(value, Info_ValueForKey(info, (char *)"gametype"), (int)sizeof(value));
    I_strncpyz(mode, value[0] != '\0' ? UI_GetGameTypeDisplayName(value, (char *)0) : (char *)"", modeSize);
    *clients = atoi(Info_ValueForKey(info, (char *)"clients"));
    *inGame = atoi(Info_ValueForKey(info, (char *)"ingame"));
    I_strncpyz(addr, NetDirect_IpPort(ip, port), addrSize);
    return 1;
}

// Recv hook: the list question (a host answers) or an answer (a client keeps it).
static bool NetDirect_TakeListPacket(unsigned int ip, unsigned short port, const unsigned char *data, int len, bool hosting)
{
    unsigned char answer[7 + 4 + 200];
    unsigned int nonce;
    dvar_t *name;
    const char *hostName;
    int textLen;
    int i;
    int slot;

    if (len < NETDIRECT_LIST_ASK_LEN) {
        return false;
    }
    if (len == NETDIRECT_LIST_ASK_LEN && NetDirect_LanTagIs(data, netdirect_listAskTag)) {
        if (hosting && NetDirect_IsLanAddress(ip)) {
#ifdef T6_NX
            name = (dvar_t *)0;   // the name dvar stays empty here; the lobby's name is playername.txt's
            hostName = nx_player_name();   // nx_guest_prefix.h
#else
            name = Dvar_FindVar((char *)"name");
            hostName = name != (dvar_t *)0 ? Dvar_GetString(name) : "";
#endif
            memcpy((uchar *)answer, (uchar *)netdirect_listHereTag, 7);
            memcpy((uchar *)answer + 7, (uchar *)(data + 7), 4);
            Com_sprintf((char *)answer + 11, 200, (char *)"@hostname@%s@mapname@%s@gametype@%s@clients@%d@ingame@%d",
                        hostName, Dvar_GetString(ui_mapname),
                        Dvar_GetString(ui_gametype), Party_CountMembersEvenIfInactive(&g_lobbyData),
                        NetDirect_ServerRunning() ? 1 : 0);
            for (i = 11; answer[i] != '\0'; ++i) {
                if (answer[i] == '@') {
                    answer[i] = (unsigned char)'\\';   // an info string, as getinfo's
                }
            }
            NetDirectSock_Send(ip, port, answer, i);
        }
        return true;
    }
    if (!NetDirect_LanTagIs(data, netdirect_listHereTag)) {
        return false;
    }
    memcpy((uchar *)&nonce, (uchar *)(data + 7), 4);
    if (nonce != netdirect_list.nonce || netdirect_list.sends == 0 || !NetDirect_IsLanAddress(ip)) {
        return true;
    }
    textLen = len - 11;
    if (textLen >= (int)sizeof(netdirect_list.found[0].info)) {
        textLen = (int)sizeof(netdirect_list.found[0].info) - 1;
    }
    NetDirect_ListLock();
    slot = netdirect_list.count;
    for (i = 0; i < netdirect_list.count; ++i) {
        if (netdirect_list.found[i].ip == ip && netdirect_list.found[i].port == ntohs(port)) {
            slot = i;
        }
    }
    if (slot < NETDIRECT_LIST_MAX) {
        memcpy((uchar *)netdirect_list.found[slot].info, (uchar *)(data + 11), textLen);
        netdirect_list.found[slot].info[textLen] = '\0';
        netdirect_list.found[slot].ip = ip;
        netdirect_list.found[slot].port = ntohs(port);
        if (slot == netdirect_list.count) {
            netdirect_list.count = slot + 1;
        }
    }
    NetDirect_ListUnlock();
    return true;
}

// Sys_GetPacket hook: one raw datagram (retail framing) or 0. Sys_GetPacket
// fills localNetID / targetLocalNetID from the header and keeps the mark.
static int __cdecl NetDirect_RecvHook(netadr_t *from, uchar *data, int maxsize)
{
    unsigned int ip;
    unsigned short port;
    int len;
    int bound;
    int tries;
    char *line;
    bool hosting;

    hosting = NetDirect_HostingForOthers();
    if (NetDirectSock_Port() == 0) {
        // A client only listens after `connect`; a host as soon as its lobby
        // has room for others (never in SOLO).
        if (!hosting || NetDirect_Open() == 0) {
            return 0;
        }
    }
    // Each time this game starts hosting, not only when the socket opens: the
    // socket stays open after a `connect`, `lan` or an earlier match, and the
    // invite code was then never shown again.
    if (!hosting) {
        InterlockedExchange((LONG *)&netdirect_wasHosting, 0);
    } else if (InterlockedCompareExchange((LONG *)&netdirect_wasHosting, 1, 0) == 0) {
        bound = NetDirectSock_Port();
        // The command the others type (`connect <ip>` alone also finds
        // net_port + 1..3, see netdirect_query.scanPorts).
        line = va("[netdirect] hosting %s on UDP port %d: others join with  %s <your IP>%s  (or the code of  invite )\n",
                  NetDirect_ServerRunning() ? "a match" : "a lobby", bound, NetDirect_ServerRunning() ? "connect" : "join",
                  bound != NETDIRECT_DEFAULT_PORT ? va(":%d", bound) : "");
        Com_Printf(0, (char *)"%s", line);
        MT_DiagPrint_NotRetail(line);
        // The internet address, an invite code and (net_upnp) a forwarded port.
        if (!NetDirect_LanOnly() && (netdirect_stun == (dvar_t *)0 || Dvar_GetBool(netdirect_stun)) &&
            NetDirectNat_Start(bound, netdirect_upnp == (dvar_t *)0 || Dvar_GetBool(netdirect_upnp))) {
            InterlockedExchange((LONG *)&netdirect_natHostRun, 1);
        }
        // And whether this PC's firewall lets the players in at all.
        if (!NetDirect_LanOnly() && NetDirectFw_StartCheck(bound)) {
            InterlockedExchange((LONG *)&netdirect_fwHostRun, 1);
        }
    }
    NetDirect_PollNat(hosting);
    NetDirect_PollIndex(hosting);
    // A dropped datagram must not end the caller's read loop (Sys_GetPacket
    // until 0), or a flood would let one packet through per frame: read on, up
    // to a cap that keeps a flood from holding the frame.
    for (tries = 0; tries < NETDIRECT_READS_PER_CALL; ++tries) {
        len = NetDirectSock_Recv(&ip, &port, (unsigned char *)data, maxsize);
#if UNC_CLIENT_TIMING
        if (len < 0) continue;
        if (len == 0) {
#else
        if (len <= 0) {
#endif
            return 0;
        }
#if defined(_WIN32) && !defined(T6_NX) && !defined(__ANDROID__)
        if (TakeStandby(ip, port, data, len)) continue;
#endif
        NetDirectNat_NoteFrom(ip, port);   // confirms a punch to that peer
        if (NetDirectNat_TakePacket(ip, port, (const unsigned char *)data, len)) {
            continue;   // a STUN answer or a punch, not for the engine
        }
        if (NetDirectDht_TakePacket(ip, port, (const unsigned char *)data, len)) {
            continue;   // a DHT node's answer
        }
        if (!NetDirect_LanOnly() && NetDirectIndex_TakePacket(ip, port, (const unsigned char *)data, len)) {
            continue;   // the indexer, or a browser's ping
        }
        if (!NetDirect_LanOnly() && NetDirectIndex_IsBlocked(ip, port)) {
            continue;   // a player the server admins kicked from this lobby
        }
        if (takeMigrationProbe(ip, port, data, len)) continue;
        NetDirect_NoteWiiUQuery(ip, port, (const uchar *)data, len);   // the roster's Wii U marks
        if (NetDirect_TakeLanProbe(ip, port, (const unsigned char *)data, len, hosting)) {
            continue;   // a code join asking the local network, or the host's answer
        }
        if (NetDirect_TakeListPacket(ip, port, (const unsigned char *)data, len, hosting)) {
            continue;   // the SYSTEM LINK GAMES list asking, or a host's answer
        }
        NET_MakeDirectAdr_NotRetail(from, (uint)ip, ntohs(port), NS_CLIENT1);
#if !defined(T6_NX) || NX_DIAG
        (void)NetDirect_TracePacket(&netdirect_traceRecv, "recv", from, data, len);
        NetDirect_NoteSource(from, data, len);
#endif
        if (NetDirect_FilterPacket(from, data, len)) {
            return len;
        }
    }
    return 0;
}

#if defined(_WIN32) && !defined(T6_NX) && !defined(__ANDROID__)
// NOT RETAIL (2026-12-15): the LAN donor fences its server before the Offer (SV_FenceUNCMigrationDonor). From
// then on SV_Frame returns early, SV_FrameInternal never sets sv.allowNetPackets again, and the server thread
// stops reading this socket (SV_RunEventLoop -> Com_ServerPacketEvent -> Sys_GetPacket -> NetDirect_RecvHook).
// The successor's Ready then never reached TakeStandby and the old host sat on the migration screen for the whole
// 45 s wait. While CL_ApplyDirectListenLeave waits for Ready, the main thread reads the socket here and keeps the
// standby packets; anything else is dropped, as the fenced SV_PacketEvent would drop it.
void NetDirect_PumpFencedDonorStandby()
{
    static unsigned char data[0x10000];   // main thread only
    static bool logged;
    unsigned int ip;
    unsigned short port;
    int standbyPackets = 0;

    if (NetDirectSock_Port() == 0) return;
    for (int tries = 0; tries < NETDIRECT_READS_PER_CALL; ++tries) {
        const int len = NetDirectSock_Recv(&ip, &port, data, (int)sizeof(data));
#if UNC_CLIENT_TIMING
        if (len < 0) continue;
        if (len == 0) break;
#else
        if (len <= 0) break;
#endif
        if (TakeStandby(ip, port, data, len)) ++standbyPackets;
    }
    if (standbyPackets && !logged) {
        logged = true;
        Com_Printf(0, "[migration] LAN donor: reading standby packets on the main thread while its server is fenced\n");
    }
}
#endif

// Sys_SendPacket hook: the framed packet to a direct address (or broadcast).
static int __cdecl NetDirect_SendHook(netadr_t *to, uchar *data, int length)
{
    unsigned int ip;
    int sent;
#if !defined(T6_NX) || NX_DIAG
    bool traced;
#endif

    if (NetDirect_Open() == 0) {
        return -1;
    }
    ip = to->type == NA_BROADCAST ? 0xffffffffu : (unsigned int)(to->field0_0x0).inaddr;
#if !defined(T6_NX) || NX_DIAG
    traced = NetDirect_TracePacket(&netdirect_traceSent, "send", to, data, length);
#endif
    sent = NetDirectSock_Send(ip, htons(to->port), (const unsigned char *)data, length);
#if !defined(T6_NX) || NX_DIAG
    if (traced) {
        MT_DiagPrint_NotRetail(va("[netdirect]   sendto(%08x, port %04x) = %d %s\n", ip, (unsigned int)(unsigned short)to->port,
                                  sent, sent < 0 ? NetDirectSock_LastError() : ""));
    }
#endif
    return sent;
}

// "host", "host:port", "a.b.c.d", "a.b.c.d:port". IPv4 only (netadr_t has no IPv6).
// *portGiven: false when the port was left out (NETDIRECT_DEFAULT_PORT in adr).
static bool NetDirect_ParseAddress(const char *text, netadr_t *adr, bool *portGiven)
{
    char host[256];
    const char *colon = (const char *)0;
    const char *p;
    int hostLen;
    int i;
    int port = NETDIRECT_DEFAULT_PORT;
    unsigned int ip;

    for (p = text; *p != '\0'; ++p) {
        if (*p == ':') {
            colon = p;
        }
    }
    hostLen = colon != (const char *)0 ? (int)(colon - text) : (int)(p - text);
    if (hostLen <= 0 || hostLen >= (int)sizeof(host)) {
        return false;
    }
    for (i = 0; i < hostLen; ++i) {
        host[i] = text[i];
    }
    host[hostLen] = '\0';
    *portGiven = colon != (const char *)0;
    if (colon != (const char *)0) {
        port = 0;
        for (p = colon + 1; *p >= '0' && *p <= '9' && port <= 0xffff; ++p) {
            port = port * 10 + (*p - '0');
        }
        if (*p != '\0' || port <= 0 || port > 0xffff) {
            return false;
        }
    }
    if (!NetDirectSock_Resolve(host, &ip)) {
        return false;
    }
    // The server's socket is the target (Sys_SendPacket writes localNetID as
    // the target nibble); SV_GetChallenge answers to the client's own socket.
    NET_MakeDirectAdr_NotRetail(adr, (uint)ip, (ushort)port, NS_SERVER);
    return true;
}

// An invite code (no '.' or ':' in it) or an address.
static bool NetDirect_ParseTarget(const char *text, netadr_t *adr, bool *portGiven)
{
    const char *p;
    unsigned int ip;
    unsigned short port;

    for (p = text; *p != '\0' && *p != '.' && *p != ':'; ++p) {
    }
    if (*p == '\0' && NetDirect_ParseInviteCode(text, &ip, &port)) {
        NET_MakeDirectAdr_NotRetail(adr, (uint)ip, (ushort)port, NS_SERVER);
        *portGiven = true;
        return true;
    }
    return NetDirect_ParseAddress(text, adr, portGiven);
}

#define NETDIRECT_INVITE_CMD "_netdirect_invite"
static cmd_function_s netdirect_inviteCmd;
static cmd_function_s netdirect_invitePollCmd;
static cmd_function_s netdirect_punchCmd;
static cmd_function_s netdirect_hudElemsCmd;

// HUDELEMS-20261216: "hudelems" prints the script HUD elements of this client's latest snapshot (the hit marker is
// one: material damage_feedback). Only when typed; to tell a host that never sends it from one that does.
static void NetDirect_PrintHudElems(const char *list, const hudelem_s *elems)
{
    for (int i = 0; i < 31 && elems[i].type != 0; ++i) {
        const hudelem_s *e = &elems[i];
        const char *material = "";
        if (e->materialIndex != 0 && cls.gameState.stringData) {
            material = cls.gameState.stringData + cls.gameState.stringOffsets[e->materialIndex + 0x82a];
        }
        Com_Printf(0, "  %s %2d type %d material %d '%s' x %.0f y %.0f w %d h %d alpha %d from %d fade %d at %d (%d ms ago) flags 0x%x\n",
                   list, i, (int)e->type, (int)e->materialIndex, material, e->x, e->y, (int)e->width, (int)e->height,
                   (int)e->color.a, (int)e->fromColor.a, (int)e->fadeTime, e->fadeStartTime,
                   cgArray ? cgArray->time - e->fadeStartTime : 0, e->flags);
    }
}

static void NetDirect_HudElems_f(void)
{
    if (cgArray == (cg_t *)0 || cgArray->nextSnap == (snapshot_s *)0) {
        Com_Printf(0, "hudelems: not in a match\n");
        return;
    }
    Com_Printf(0, "hudelems: time %d, server %s\n", cgArray->time, NetDirect_ServerRunning() ? "this game" : "remote");
    NetDirect_PrintHudElems("current", cgArray->nextSnap->ps.hud.current);
    NetDirect_PrintHudElems("archival", cgArray->nextSnap->ps.hud.archival);
}
static bool netdirect_fwInviteRun;   // `invite` started the firewall check in progress

static void __cdecl NetDirect_InvitePoll_f(void)
{
    NetDirectNatResult result;
    NetDirectFirewallResult fwResult;

    if (NetDirectNat_Busy() || (netdirect_fwInviteRun && NetDirectFw_Busy())) {
        Cbuf_AddText(LOCAL_CLIENT_0, (char *)"wait; " NETDIRECT_INVITE_CMD "\n");
        return;
    }
    NetDirectNat_GetResult(&result);
    NetDirect_PrintNat(&result, NetDirect_HostingForOthers());
    if (netdirect_fwInviteRun) {
        netdirect_fwInviteRun = false;
        NetDirectFw_GetResult(&fwResult);
        NetDirect_PrintFirewall(&fwResult, true);
    }
}

// `invite`: this game's internet address as an invite code (STUN; and UPnP when hosting).
static void __cdecl NetDirect_Invite_f(void)
{
    int port;
    bool hosting = NetDirect_HostingForOthers();

    if (netdirect_enabled != (dvar_t *)0 && !Dvar_GetBool(netdirect_enabled)) {
        Com_PrintError(0, (char *)"^1invite: direct connections are off (net_direct 0)\n");
        return;
    }
    port = NetDirect_Open();
    if (port == 0) {
        return;
    }
    NetDirectNat_Start(port, hosting && (netdirect_upnp == (dvar_t *)0 || Dvar_GetBool(netdirect_upnp)));
    netdirect_fwInviteRun = hosting && NetDirectFw_StartCheck(port);
    InterlockedExchange((LONG *)&netdirect_uiCodeState, 1);
    Com_Printf(0, (char *)"invite: asking the internet for this game's address%s ...\n",
               hosting ? " and the router for a forwarded port" : "");
    Cbuf_AddText(LOCAL_CLIENT_0, (char *)"wait; " NETDIRECT_INVITE_CMD "\n");
}

// `punch <code | ip:port>`: open this side's NAT for that player for 20 s.
static void __cdecl NetDirect_Punch_f(void)
{
    char *target;
    netadr_t adr;
    bool portGiven;

    if (NetDirect_Cmd_Argc() != 2) {
        Com_Printf(0, (char *)"usage: punch <invite code | ip:port>   (lets that player's packets through your router)\n");
        return;
    }
    target = Cmd_Argv(1);
    if (!NetDirect_ParseTarget(target, &adr, &portGiven)) {
        Com_PrintError(0, (char *)"^1punch: '%s' is not an invite code or an address\n", target);
        return;
    }
    if (NetDirect_Open() == 0) {
        return;
    }
    NetDirectNat_Punch((unsigned int)(adr.field0_0x0).inaddr, adr.port);
    Com_Printf(0, (char *)"punch: sending to %s for 20 s; the other player can connect now\n", NET_AdrToString(adr));
}

#define NETDIRECT_FIREWALL_CMD "_netdirect_firewall"
static cmd_function_s netdirect_firewallCmd;
static cmd_function_s netdirect_firewallPollCmd;
enum {
    NETDIRECT_FWSTEP_IDLE,
    NETDIRECT_FWSTEP_STATUS,   // `firewall status`: check, show
    NETDIRECT_FWSTEP_CHECK,    // `firewall`: check, then fix when something is in the way
    NETDIRECT_FWSTEP_FIX,      // the elevated netsh is running
};
static int netdirect_fwStep;

static int NetDirect_FirewallPort(void)
{
    int port = NetDirectSock_Port();

    return port != 0 ? port : NETDIRECT_DEFAULT_PORT;
}

static void __cdecl NetDirect_FirewallPoll_f(void)
{
    NetDirectFirewallResult r;
    int step = netdirect_fwStep;

    if (NetDirectFw_Busy()) {
        Cbuf_AddText(LOCAL_CLIENT_0, (char *)"wait; " NETDIRECT_FIREWALL_CMD "\n");
        return;
    }
    netdirect_fwStep = NETDIRECT_FWSTEP_IDLE;
    NetDirectFw_GetResult(&r);
    if (step == NETDIRECT_FWSTEP_FIX) {
        if (r.fix == NETDIRECT_FWFIX_DONE) {
            Com_Printf(0, r.remove ? (char *)"firewall: the rule \"T6-Rebuild (UDP in)\" was removed\n"
                                   : (char *)"firewall: done, Windows Firewall now lets this game's UDP in on every network\n");
        } else if (r.fix == NETDIRECT_FWFIX_DENIED) {
            Com_Printf(0, (char *)"^3firewall: Windows did not get permission (the prompt was refused); nothing changed\n");
        } else if (r.remove && r.fixCode == 1) {
            Com_Printf(0, (char *)"firewall: there was no \"T6-Rebuild (UDP in)\" rule to remove\n");
        } else {
            Com_PrintError(0, (char *)"^1firewall: netsh failed (code %u)\n", r.fixCode);
        }
        NetDirect_PrintFirewall(&r, true);
        return;
    }
    if (step == NETDIRECT_FWSTEP_CHECK &&
        (r.state == NETDIRECT_FW_BLOCKED || r.state == NETDIRECT_FW_NORULE || r.state == NETDIRECT_FW_UNKNOWN)) {
        if (r.state == NETDIRECT_FW_BLOCKED) {
            Com_Printf(0, (char *)"firewall: the rule \"%s\" blocks this game", r.ruleName);
        } else if (r.state == NETDIRECT_FW_NORULE) {
            Com_Printf(0, (char *)"firewall: no rule lets this game in");
        } else {
            Com_Printf(0, (char *)"firewall: the settings could not be read (%s)", r.error);
        }
        if (!NetDirectFw_StartFix(0, NetDirect_FirewallPort())) {
            Com_PrintError(0, (char *)"^1; the fix could not start\n");
            return;
        }
        // The prompt takes the screen; a fullscreen game may minimize.
        Com_Printf(0, (char *)"; asking Windows for permission to let it in (answer the prompt) ...\n");
        netdirect_fwStep = NETDIRECT_FWSTEP_FIX;
        Cbuf_AddText(LOCAL_CLIENT_0, (char *)"wait; " NETDIRECT_FIREWALL_CMD "\n");
        return;
    }
    NetDirect_PrintFirewall(&r, true);
    if (step == NETDIRECT_FWSTEP_CHECK && r.state != NETDIRECT_FW_BLOCKALL) {
        Com_Printf(0, (char *)"firewall: nothing to change in Windows Firewall\n");
    }
}

// `firewall [status | remove]`: whether this PC's firewall lets players in, and
// (no argument) let this game in through it.
static void __cdecl NetDirect_Firewall_f(void)
{
    const char *mode = NetDirect_Cmd_Argc() >= 2 ? Cmd_Argv(1) : "";
    int started;

    if (netdirect_fwStep != NETDIRECT_FWSTEP_IDLE || NetDirectFw_Busy()) {
        Com_Printf(0, (char *)"firewall: a check is already running\n");
        return;
    }
    if (mode[0] == '\0') {
        started = NetDirectFw_StartCheck(NetDirect_FirewallPort());
        netdirect_fwStep = NETDIRECT_FWSTEP_CHECK;
    } else if (I_stricmp((char *)mode, (char *)"status") == 0) {
        started = NetDirectFw_StartCheck(NetDirect_FirewallPort());
        netdirect_fwStep = NETDIRECT_FWSTEP_STATUS;
    } else if (I_stricmp((char *)mode, (char *)"remove") == 0) {
        started = NetDirectFw_StartFix(1, NetDirect_FirewallPort());
        netdirect_fwStep = NETDIRECT_FWSTEP_FIX;
        if (started) {
            Com_Printf(0, (char *)"firewall: asking Windows for permission to remove the rule (answer the prompt) ...\n");
        }
    } else {
        Com_Printf(0, (char *)"usage: firewall [status | remove]   (no argument: let this game in through Windows Firewall)\n");
        return;
    }
    if (!started) {
        netdirect_fwStep = NETDIRECT_FWSTEP_IDLE;
        Com_PrintError(0, (char *)"^1firewall: the check could not start\n");
        return;
    }
    Cbuf_AddText(LOCAL_CLIENT_0, (char *)"wait; " NETDIRECT_FIREWALL_CMD "\n");
}

#define NETDIRECT_DHTTEST_CMD "_netdirect_dhttest"
static cmd_function_s netdirect_dhtTestCmd;
static cmd_function_s netdirect_dhtTestPollCmd;

static void __cdecl NetDirect_DhtTestPoll_f(void)
{
    NetDirectDhtResult r;
    const unsigned char *b;
    int i;

    if (NetDirectDht_Busy()) {
        Cbuf_AddText(LOCAL_CLIENT_0, (char *)"wait; " NETDIRECT_DHTTEST_CMD "\n");
        return;
    }
    NetDirectDht_GetResult(&r);
    MT_DiagPrint_NotRetail(va("[netdirect] dht lookup: %d routers resolved, %d cached, %d asked, %d answered, %d of %d "
                              "closest, %d peers, %d ms, cache %d%s%s\n",
                              r.resolved, r.cached, r.queried, r.answered, r.closest, 8, r.peers, r.elapsedMs,
                              r.cacheNodes, r.error[0] != '\0' ? ", " : "", r.error));
    if (r.error[0] != '\0') {
        Com_PrintError(0, (char *)"^1dhttest: %s\n", r.error);
        return;
    }
    if (r.answered == 0) {
        Com_PrintError(0, (char *)"^1dhttest: no DHT node answered in %d ms (UDP to the internet blocked?)\n", r.elapsedMs);
        return;
    }
    Com_Printf(0, (char *)"dhttest: %d of %d nodes answered, %d of the 8 closest, %d peers, %.1f s (cache: %d nodes)\n",
               r.answered, r.queried, r.closest, r.peers, (float)r.elapsedMs / 1000.0f, r.cacheNodes);
    for (i = 0; i < r.peers && i < 4; ++i) {
        b = (const unsigned char *)&r.peerIp[i];
        Com_Printf(0, (char *)"dhttest:   peer %u.%u.%u.%u:%d\n", (uint)b[0], (uint)b[1], (uint)b[2], (uint)b[3],
                   (int)r.peerPort[i]);
    }
}

static int NetDirect_HexDigit(char c)
{
    if (c >= '0' && c <= '9') {
        return c - '0';
    }
    if (c >= 'a' && c <= 'f') {
        return c - 'a' + 10;
    }
    if (c >= 'A' && c <= 'F') {
        return c - 'A' + 10;
    }
    return -1;
}

// `dhttest [info hash]`: one DHT lookup (a random target, or a torrent's 40
// hex digit info hash to also list its peers), to see the DHT works here.
static void __cdecl NetDirect_DhtTest_f(void)
{
    unsigned char target[20];
    const char *hex;
    int i;

    if (netdirect_dht != (dvar_t *)0 && !Dvar_GetBool(netdirect_dht)) {
        Com_PrintError(0, (char *)"^1dhttest: the DHT is off (net_dht 0)\n");
        return;
    }
    if (NetDirect_Cmd_Argc() >= 2) {
        hex = Cmd_Argv(1);
        for (i = 0; i < 40 && NetDirect_HexDigit(hex[i]) >= 0; ++i) {
        }
        if (i != 40 || hex[40] != '\0') {
            Com_Printf(0, (char *)"usage: dhttest [40 hex digit info hash]\n");
            return;
        }
        for (i = 0; i < 20; ++i) {
            target[i] = (unsigned char)(NetDirect_HexDigit(hex[2 * i]) << 4 | NetDirect_HexDigit(hex[2 * i + 1]));
        }
    } else {
        NetDirectDht_RandomId(target);
    }
    if (NetDirect_Open() == 0) {
        return;
    }
    if (!NetDirectDht_Lookup(target, 0, 0)) {
        Com_Printf(0, (char *)"dhttest: a lookup is already running\n");
        return;
    }
    Com_Printf(0, (char *)"dhttest: asking the DHT (up to 10 s) ...\n");
    Cbuf_AddText(LOCAL_CLIENT_0, (char *)"wait; " NETDIRECT_DHTTEST_CMD "\n");
}

extern "C" void CL_Client_JoinLevelPreload_desc(const char *mapname, const char *gametype);   // t6mp 00579ee0 (cl_main_pc/cl_map_client.cpp)
extern "C" void LUI_CoD_MPSeam_SessionModeSetMode(int mode, bool value);

static void NetDirect_PrepareMatchSession(void)
{
    // Match-in-progress joins bypass CL_PartyJoin_StartDirect_S12. Apply its
    // direct-play session setup before loading: ONLINE would make the connect
    // screen resolve a nonexistent playlist entry instead of the host's gametype.
    LUI_CoD_MPSeam_SessionModeSetMode(2, false);
    LUI_CoD_MPSeam_SessionModeSetMode(1, true);
    Com_GameMode_SetMode(GAMEMODE_PRIVATE_MATCH, true);
}

// The lobby dvars a party member has from the host's party state; the level
// load reads them (so_<ui_zm_gamemodegroup>_<map>, the load screen
// loadscreen_<map>_<ui_gametype>_<ui_zm_mapstartlocation>).
static void NetDirect_SetLobbyDvars(const char *mapname, const char *gametype, const char *location)
{
    const char *group;

    if (I_stricmp((char *)gametype, (char *)"zclassic") == 0) {
        group = "zclassic";
    } else if (I_stricmp((char *)gametype, (char *)"zstandard") == 0) {
        group = "zsurvival";
    } else {
        group = "zencounter";
    }
    Dvar_SetFromStringFromSource(ui_mapname, (char *)mapname, DVAR_SOURCE_INTERNAL);
    Dvar_SetFromStringFromSource(ui_gametype, (char *)gametype, DVAR_SOURCE_INTERNAL);
    Dvar_SetFromStringFromSource(ui_zm_gamemodegroup, (char *)group, DVAR_SOURCE_INTERNAL);
    if (location[0] != '\0') {
        Dvar_SetFromStringFromSource(ui_zm_mapstartlocation, (char *)location, DVAR_SOURCE_INTERNAL);
    }
}

// CL_ConnectFromParty for the local client, without the XSESSION_INFO part:
// the engine's body (cl_main 004e2d20, the dedicated compile) plus the client
// arm of t6mp's (0056a3xx..0056a494): clientUIActives[0].flags bit 3 = "the
// level is preloaded" and, last, the join preload (00579ee0).
static void NetDirect_StartConnection(netadr_t *adr, const char *serverName, const char *mapname,
                                      const char *gametype)
{
    SndCommand *cmd;
    clientConnection_t *clc;

    NetDirect_PrepareMatchSession();
    Com_LocalClients_CompressClients();
    clientGameStates[0].uiContextIndex = UI_CONTEXT_FRONTEND;
    CL_LocalClients_SetAllUsedActive();
    if (g_snd.init != 0) {
        cmd = SND_GetNewCommand();
        if (cmd != (SndCommand *)0) {
            cmd->type = SND_COMMAND_STOP_SOUNDS;
            (cmd->context).play.alias = 0;
            SND_CommandPush(cmd);
        }
        SND_UpdateWait();
    }
    Com_UnloadFrontEnd();
    if (NetDirect_ServerRunning()) {
        sv.killServer = true;
    }
    cl_serverLoadingMap = false;
    SV_Frame(0);
    CL_AllocatePerLocalClientMemory(2);
    Con_Close(LOCAL_CLIENT_0);
    I_strncpyz(cls.servername, (char *)serverName, 0x100);
    if ((clientUIActives[0].flags & 1U) == 0) {
        Com_PrintError(0, (char *)"^1connect: the local client is not active; nothing was started\n");
        UI_CloseAll(LOCAL_CLIENT_0);
        return;
    }
    CL_Disconnect(LOCAL_CLIENT_0, false);
    if ((clientUIActives[0].flags & 1U) == 0) {
        clientUIActives[0].flags = clientUIActives[0].flags | 1;
        Dvar_SetIntFromSource(splitscreen_playerCount, 1, DVAR_SOURCE_INTERNAL);
    }
    clc = clientConnections;
    CL_SetLocalClientConnectionState(LOCAL_CLIENT_0, CA_CONNECTING);
    clc->qport = g_qport;
    clc->serverAddress = *adr;
    UI_CloseAll(LOCAL_CLIENT_0);
    UI_ClearErrors();
    clientUIActives[0].keyCatchers = clientUIActives[0].keyCatchers & 1;
    clientUIActives[0].flags = clientUIActives[0].flags | 8;   // t6mp 0056a451: preloaded
    clc->connectTime = -99999;   // CL_CheckForResend sends getchallenge on the next frame
    clc->connectPacketCount = 0;
    if (0 < cl_maxLocalClients) {
        clients->timeoutcount = 0;
    }
    UI_CloseAll(LOCAL_CLIENT_0);
    CL_Client_JoinLevelPreload_desc(mapname, gametype);                         // t6mp 0056a48f
}

// A private, CGNAT, link-local or game VPN (Hamachi 25/8, Radmin 26/8)
// address: reached directly, no join request needed. Network order.
static bool NetDirect_IsLanAddress(unsigned int ip)
{
    const unsigned char *b = (const unsigned char *)&ip;

    return b[0] == 10 || b[0] == 26 || (b[0] == 172 && (b[1] & 0xf0) == 16) || (b[0] == 192 && b[1] == 168) ||
           (b[0] == 100 && (b[1] & 0xc0) == 64) || (b[0] == 169 && b[1] == 254) || b[0] == 127 || b[0] == 25;
}

// While a join request is out (net_direct_join.cpp), every 5 s.
static void NetDirect_PrintJoinProgress(void)
{
    NetDirectJoinClientStatus status;

    NetDirectJoin_GetClientStatus(&status);
    if (status.announces == 0) {
        Com_Printf(0, (char *)"connect: no answer yet; asking the host through the DHT to open the way (%d s) ...\n",
                   netdirect_query.tries);
    } else if (status.acked > 0) {
        Com_Printf(0, (char *)"connect: waiting for the host to open the way (%d s; the request is on %d DHT nodes)\n",
                   netdirect_query.tries, status.acked);
    } else {
        Com_Printf(0, (char *)"connect: waiting (%d s); the DHT did not take the request yet%s%s\n", netdirect_query.tries,
                   status.error[0] != '\0' ? ": " : "", status.error);
    }
}

// The end of a wait with a join request out: the most likely reason, then the
// manual way.
static void NetDirect_PrintJoinFailure(void)
{
    NetDirectJoinClientStatus status;

    NetDirectJoin_GetClientStatus(&status);
    NetDirectJoin_ClientStop();
    netdirect_query.viaDht = false;
    MT_DiagPrint_NotRetail(va("[netdirect] join request to %s: %d announces, %d nodes took the last, %d reached%s%s\n",
                              netdirect_query.target, status.announces, status.acked, status.nodes,
                              status.error[0] != '\0' ? ", " : "", status.error));
    Com_PrintError(0, (char *)"^1connect: %s did not answer in %d s\n", netdirect_query.target, netdirect_query.tries);
    NetDirect_UiSet(NETDIRECT_UI_CONNECT_FAILED, va("No match answered at %s.", netdirect_query.target));
    if (status.acked == 0) {
        Com_Printf(0, (char *)"connect: the DHT could not be reached from here (UDP to the internet blocked?), so the host "
                              "never heard of you\n");
    } else {
        Com_Printf(0, (char *)"connect: the request reached the DHT, but the host did not open the way: no match there, the "
                              "host runs an older build, or the host's firewall / antivirus drops you (host: type  firewall )\n");
    }
    Com_Printf(0, (char *)"connect: the manual way: type  invite , send your code to the host, who types  punch <your code> ; "
                          "then connect again within 20 s\n");
}

// `connect`, second half: polled through the command buffer until the server
// answers the query (or does not).
static void __cdecl NetDirect_Query_f(void)
{
    char *info;
    char mapname[64];
    char gametype[64];
    char location[64];
    char hostname[128];
    int clients;
    int maxClients;

    if (netdirect_query.viaDht) {
        NetDirectJoin_ClientFrame();
    }
    if (netdirect_query.state == NETDIRECT_QUERY_WAITING && netdirect_lanProbeIp != 0 &&
        (unsigned int)netdirect_lanProbeIp == (unsigned int)(netdirect_query.adr.field0_0x0).inaddr) {
        if (netdirect_lanFoundIp != 0) {
            // LANFIRST-20261209 (SoldadoGhost, connect): the host answered from this network; ask it there.
            const unsigned int lanIp = (unsigned int)netdirect_lanFoundIp;
            const unsigned short lanPort = (unsigned short)netdirect_lanFoundPort;
            InterlockedExchange((LONG *)&netdirect_lanProbeIp, 0);
            Com_Printf(0, (char *)"[netdirect] connect: the host of %s is on this local network (%s); connecting there\n",
                       netdirect_query.target, NetDirect_IpPort(lanIp, lanPort));
            NET_MakeDirectAdr_NotRetail(&netdirect_query.adr, lanIp, lanPort, netdirect_query.adr.localNetID);
            if (netdirect_query.viaDht) {
                netdirect_query.viaDht = false;
                NetDirectJoin_ClientStop();
            }
            netdirect_query.scanPorts = false;
            netdirect_query.tries = 0;
            netdirect_query.maxTries = NETDIRECT_QUERY_TRIES;
            NetDirect_SendQuery();
        } else if (netdirect_query.tries < 3) {
            NetDirect_LanProbeSend();
        } else {
            InterlockedExchange((LONG *)&netdirect_lanProbeIp, 0);
        }
    }
    if (netdirect_query.state == NETDIRECT_QUERY_WAITING) {
        if ((int)timeGetTime() - netdirect_query.lastSend >= NETDIRECT_QUERY_INTERVAL_MS) {
            if (netdirect_query.viaDht && netdirect_query.tries > 0 && netdirect_query.tries % 5 == 0 &&
                netdirect_query.tries < netdirect_query.maxTries) {
                NetDirect_PrintJoinProgress();
            }
            if (netdirect_query.tries >= netdirect_query.maxTries) {
                netdirect_query.state = NETDIRECT_QUERY_IDLE;
                if (netdirect_query.viaDht) {
                    NetDirect_PrintJoinFailure();
                    return;
                }
                if (NetDirect_IndexFallback("connect")) {
                    return;
                }
                NetDirect_UiSet(NETDIRECT_UI_CONNECT_FAILED, va("No match answered at %s.", netdirect_query.target));
                if (netdirect_query.scanPorts) {
                    Com_PrintError(0, (char *)"^1connect: %s did not answer on ports %d..%d (no server there, or a firewall in the way)\n",
                                   netdirect_query.target, NETDIRECT_DEFAULT_PORT,
                                   NETDIRECT_DEFAULT_PORT + NETDIRECT_PORT_TRIES - 1);
                } else {
                    Com_PrintError(0, (char *)"^1connect: %s did not answer (no server there, or a firewall in the way)\n",
                                   netdirect_query.target);
                }
                // The usual cause over the internet: the host's router only lets
                // in players the host has sent to (also with UPnP on some routers).
                Com_Printf(0, (char *)"connect: if the match is open, the host's router may be keeping you out: type  invite , "
                                      "send your code to the host, who types  punch <your code> ; then connect again within 20 s\n");
                return;
            }
            NetDirect_SendQuery();
        }
        Cbuf_AddText(LOCAL_CLIENT_0, (char *)"wait; " NETDIRECT_QUERY_CMD "\n");
        return;
    }
    if (netdirect_query.state != NETDIRECT_QUERY_ANSWERED) {
        return;
    }
    netdirect_query.state = NETDIRECT_QUERY_IDLE;
    NetDirect_UiSet(NETDIRECT_UI_CONNECTED, "The host answered. Loading its match...");
    if (netdirect_query.viaDht) {
        netdirect_query.viaDht = false;
        NetDirectJoin_ClientStop();
        MT_DiagPrint_NotRetail(va("[netdirect] the host answered after %d s with a join request out\n", netdirect_query.tries));
    }
    info = netdirect_query.response;
    if (netdirect_query.scanPorts) {
        // From here on (messages, cls.servername) the target names the port that answered.
        Com_sprintf(hostname, (int)sizeof(hostname), (char *)"%s:%d", netdirect_query.target, (int)netdirect_query.adr.port);
        I_strncpyz(netdirect_query.target, hostname, (int)sizeof(netdirect_query.target));
        netdirect_query.scanPorts = false;
    }
    MT_DiagPrint_NotRetail(va("[netdirect] infoResponse from %s: %s\n", netdirect_query.target, info));
    if (I_strcmp(Info_ValueForKey(info, (char *)"challenge"), netdirect_query.challenge) != 0) {
        Com_PrintError(0, (char *)"^1connect: %s answered with the wrong challenge\n", netdirect_query.target);
        return;
    }
    if (atoi(Info_ValueForKey(info, (char *)"protocol")) != 0x82b ||
        atoi(Info_ValueForKey(info, (char *)"netfieldchk")) != msg_NetFieldChecksum) {
        Com_PrintError(0, (char *)"^1connect: %s runs a different game version\n", netdirect_query.target);
        return;
    }
    I_strncpyz(mapname, Info_ValueForKey(info, (char *)"mapname"), (int)sizeof(mapname));
    I_strncpyz(gametype, Info_ValueForKey(info, (char *)"gametype"), (int)sizeof(gametype));
    I_strncpyz(location, Info_ValueForKey(info, (char *)"zmlocation"), (int)sizeof(location));
    I_strncpyz(hostname, Info_ValueForKey(info, (char *)"hostname"), (int)sizeof(hostname));
    // NOT RETAIL: o mapa e o sessionmode do servidor dizem o modo dele; o bit 4 (zombies) e' do
    // executavel (o cliente ZM liga o bit no inicio, client_main.cpp). Um bit preso de um estado
    // de party antigo recusava todo servidor MP ("is not a zombies server"); por isso um servidor
    // MP limpa o bit preso e entra. No executavel de Zombies o bit nunca e' limpo aqui (as zonas
    // ja' carregaram em _zm) e um servidor MP e' recusado como tal.
    {
        const bool buildZombies = NETDIRECT_GAME_MODE[0] == 'z';
        bool serverZombies = I_strnicmp(mapname, (char *)"zm_", 3) == 0 ||
                             atoi(Info_ValueForKey(info, (char *)"sessionmode")) != 0;
        bool localZombies = buildZombies || (sSessionModeState & 0x10) != 0;
        if (serverZombies != localZombies) {
            if (buildZombies) {
                Com_PrintError(0, (char *)"^1connect: %s is a multiplayer server and this game is Zombies\n",
                               netdirect_query.target);
                return;
            }
            if (serverZombies) {
                Com_PrintError(0, (char *)"^1connect: %s is a zombies server and this game is in multiplayer\n",
                               netdirect_query.target);
                return;
            }
            LUI_CoD_MPSeam_SessionModeSetMode(4, false);
            Com_Printf(0, (char *)"[netdirect] %s is a multiplayer server; cleared the stale zombies mode\n",
                       netdirect_query.target);
        }
    }
    if (mapname[0] == '\0' || gametype[0] == '\0' || atoi(Info_ValueForKey(info, (char *)"isInGame")) == 0) {
        Com_PrintError(0, (char *)"^1connect: %s has no match running\n", netdirect_query.target);
        return;
    }
    // One Info_ValueForKey per statement: it hands back a buffer the next call reuses.
    clients = atoi(Info_ValueForKey(info, (char *)"clients"));
    maxClients = atoi(Info_ValueForKey(info, (char *)"com_maxclients"));
    Com_Printf(0, (char *)"[netdirect] %s: \"%s\" %s %s%s%s, %d/%d players\n", netdirect_query.target, hostname,
               mapname, gametype, location[0] != '\0' ? " " : "", location, clients, maxClients);
    if (netdirect_ixjoin.active) {
        NetDirect_UiJoinText(va("Connected to \"%s\"; loading the match ...", hostname));
    }
    netdirect_ixjoin.active = false;   // the way is open
    NetDirect_SetLobbyDvars(mapname, gametype, location);
    NetDirect_StartConnection(&netdirect_query.adr, netdirect_query.target, mapname, gametype);
}

static void __cdecl NetDirect_Connect_f(void)
{
    char *target;
    netadr_t adr;
    int ownPort;
    bool portGiven;
    bool loopback;
    bool fromIndex;

    if (NetDirect_Cmd_Argc() != 2) {
        Com_Printf(0, (char *)"usage: connect <host>[:port] | <invite code>   (ports %d..%d tried when omitted)\n",
                   NETDIRECT_DEFAULT_PORT, NETDIRECT_DEFAULT_PORT + NETDIRECT_PORT_TRIES - 1);
        return;
    }
    fromIndex = NetDirect_IndexTakeLaunch();
    target = Cmd_Argv(1);
    if (netdirect_enabled != (dvar_t *)0 && !Dvar_GetBool(netdirect_enabled)) {
        Com_PrintError(0, (char *)"^1connect: direct connections are off (net_direct 0)\n");
        return;
    }
    if (!NetDirect_ParseTarget(target, &adr, &portGiven)) {
        Com_PrintError(0, (char *)"^1connect: bad server address or invite code '%s' (%s)\n", target,
                       NetDirectSock_LastError());
        NetDirect_UiSet(NETDIRECT_UI_ERROR, "That is not a valid invite code or IP address.");
        return;
    }
    ownPort = NetDirect_Open();
    if (ownPort == 0) {
        return;
    }
    loopback = (adr.field0_0x0).ip[0] == 127;
    if (portGiven && (ushort)ownPort == adr.port && loopback) {
        Com_PrintError(0, (char *)"^1connect: %s is this game's own socket (no server there)\n", target);
        return;
    }
    if (netdirect_query.state == NETDIRECT_QUERY_WAITING) {
        Com_Printf(0, (char *)"connect: already asking %s; the new address replaces it\n", netdirect_query.target);
    }
    if (portGiven) {
        Com_Printf(0, (char *)"[netdirect] asking %s (%s) for its match\n", target, NET_AdrToString(adr));
    } else {
        Com_Printf(0, (char *)"[netdirect] asking %s (ports %d..%d) for its match\n", target, NETDIRECT_DEFAULT_PORT,
                   NETDIRECT_DEFAULT_PORT + NETDIRECT_PORT_TRIES - 1);
    }
    MT_DiagPrint_NotRetail(va("[netdirect] connect %s -> %s%s\n", target, NET_AdrToString(adr),
                              portGiven ? "" : " (port scan)"));
    netdirect_query.state = NETDIRECT_QUERY_IDLE;
    netdirect_query.adr = adr;
    netdirect_query.scanPorts = !portGiven;
    netdirect_query.skipPort = loopback ? (unsigned short)ownPort : 0;
    I_strncpyz(netdirect_query.target, target, (int)sizeof(netdirect_query.target));
    // Not a secret (phase 5 brings the real handshake); it pairs the answer with
    // this question.
    Com_sprintf(netdirect_query.challenge, (int)sizeof(netdirect_query.challenge), (char *)"%u",
                (uint)(int)timeGetTime() * 2654435761u ^ (uint)GetTickCount());
    netdirect_query.tries = 0;
    // An internet host with its port known (an invite code, or ip:port): a
    // join request goes out through the DHT at once, so a host whose router or
    // firewall only lets in peers it sent to can punch the way open
    // (REDE_ROADMAP.md part C). The wait grows to cover the host's lookup.
    // Through the indexer the host was already asked to punch: no DHT.
    netdirect_query.viaDht = !fromIndex && portGiven && !loopback &&
                             !NetDirect_IsLanAddress((unsigned int)(adr.field0_0x0).inaddr) &&
                             (netdirect_dht == (dvar_t *)0 || Dvar_GetBool(netdirect_dht));
    netdirect_query.maxTries = fromIndex                ? NETDIRECT_QUERY_TRIES_INDEX
                               : netdirect_query.viaDht ? NETDIRECT_QUERY_TRIES_DHT
                                                        : NETDIRECT_QUERY_TRIES;
    if (netdirect_query.viaDht) {
        NetDirectJoin_ClientStart((unsigned int)(adr.field0_0x0).inaddr, adr.port);
    } else {
        NetDirectJoin_ClientStop();
    }
    // LANFIRST-20261209 (SoldadoGhost, connect): like a code join, an internet address may be this router's own (the
    // host on this network, e.g. a Server Browser listing): ask the local network too and switch if the host answers.
    InterlockedExchange((LONG *)&netdirect_lanFoundIp, 0);
    InterlockedExchange((LONG *)&netdirect_lanProbeIp, 0);
    if (portGiven && !loopback && !NetDirect_IsLanAddress((unsigned int)(adr.field0_0x0).inaddr)) {
        InterlockedExchange((LONG *)&netdirect_lanProbePort, (LONG)adr.port);
        InterlockedExchange((LONG *)&netdirect_lanProbeIp, (LONG)(adr.field0_0x0).inaddr);
        NetDirect_LanProbeSend();
    }
    netdirect_query.state = NETDIRECT_QUERY_WAITING;
    NetDirect_UiSet(NETDIRECT_UI_CONNECTING, va("Asking %s for its match...", target));
    NetDirect_SendQuery();
    Cbuf_AddText(LOCAL_CLIENT_0, (char *)"wait; " NETDIRECT_QUERY_CMD "\n");
}

// ---------------------------------------------------------------------------
// `join <code | host[:port]>` (ONLINE_ROADMAP.md O2): into the host's LOBBY,
// the system-link party, before its match starts. The party's own join runs
// (cl_party_pc/cl_party_join_client.cpp: the prober's "joinParty", the host's
// "partyaccept", "memberJoin", the party state); this side starts it, sends
// the join request through the DHT so a host behind a strict router punches
// the way open, and reports. When the host starts, the party's "go" brings
// this client into the match (NetDirect_PartyConnect).
// ---------------------------------------------------------------------------
#define NETDIRECT_JOIN_CMD "_netdirect_join"
#define NETDIRECT_JOIN_RETRIES_DHT 45    // seconds of joinParty with a join request out
#define NETDIRECT_JOIN_RETRIES 5

extern "C" void CL_PartyJoin_StartDirect_S12(unsigned int ip, unsigned short port, int retries); // cl_party_join_client.cpp
extern "C" int CL_PartyJoin_ProberState_S12(void);

static struct {
    bool active;
    bool viaDht;
    char target[256];
    int start;
    int lastReport;
    int lanProbeSecond;   // the last second a LAN question went out
} netdirect_join;
static cmd_function_s netdirect_joinCmd;
static cmd_function_s netdirect_joinPollCmd;
// NOT RETAIL: when the join's poll last ran. The poll re-queues itself through the command buffer, and a
// Com_Error (EXE_HOSTUNREACH after a refused join) clears that buffer, so the poll stops with the join
// still active: SERVER BROWSER then showed its CONNECTING window for the dead join, and Find Match
// answered "already joining". NetDirect_JoinStaleFrame ends such a join.
static LONG netdirect_joinPollLast;

static void NetDirect_JoinStop(void)
{
    netdirect_join.active = false;
    InterlockedExchange((LONG *)&netdirect_lanProbeIp, 0);   // the LAN question ends with the join
    if (netdirect_join.viaDht) {
        netdirect_join.viaDht = false;
        NetDirectJoin_ClientStop();
    }
}

// NOT RETAIL: a join whose poll has not run for 5 s was ended by an error that cleared the command
// buffer (see netdirect_joinPollLast). End it here, with the index join it belongs to, so the browser and
// Find Match no longer wait for it. Called from the index frame (every NETDIRECT_INDEX_POLL_MS).
static void NetDirect_JoinStaleFrame(LONG now)
{
    if (!netdirect_join.active || now - netdirect_joinPollLast < 5000) return;
    Com_Printf(0, (char *)"[netdirect] join %s: its poll stopped %d s ago (an error ended it); the join is over\n",
               netdirect_join.target, (int)((now - netdirect_joinPollLast) / 1000));
    MT_DiagPrint_NotRetail(va("[netdirect] join %s: poll stopped, join ended\n", netdirect_join.target));
    NetDirect_JoinStop();
    if (netdirect_ixjoin.active) {
        netdirect_ixjoin.active = false;
        netdirect_ixjoin.launching = false;
    }
}

// Called before the prober turns an exhausted invite into Com_Error. That
// error clears deferred commands, so JoinPoll never got to request the relay.
// Only an active UNC join can use this path. Explicit host/PIN refusals still
// take their original error path; this hook handles unanswered invites only.
extern "C" bool NetDirect_PartyJoinTimeout_NotRetail(void)
{
    if (!netdirect_join.active || !netdirect_ixjoin.active) return false;
    PartyProber_Clear();
    NetDirect_JoinStop();
    return NetDirect_IndexFallback("join");
}

static void __cdecl NetDirect_JoinPoll_f(void)
{
    int state;
    int seconds;

    if (!netdirect_join.active) {
        return;
    }
    netdirect_joinPollLast = (LONG)timeGetTime();
    if (netdirect_join.viaDht) {
        NetDirectJoin_ClientFrame();
    }
    seconds = ((int)timeGetTime() - netdirect_join.start) / 1000;
    // The code's host answered from the local network: go on through that address.
    if (netdirect_lanProbeIp != 0 && netdirect_lanFoundIp != 0) {
        unsigned int lanIp = (unsigned int)netdirect_lanFoundIp;
        unsigned short lanPort = (unsigned short)netdirect_lanFoundPort;
        InterlockedExchange((LONG *)&netdirect_lanProbeIp, 0);
        Com_Printf(0, (char *)"[netdirect] join: the host of %s is on this local network (%s); joining it there\n",
                   netdirect_join.target, NetDirect_IpPort(lanIp, lanPort));
        MT_DiagPrint_NotRetail(va("[netdirect] join %s -> %s (local network)\n", netdirect_join.target,
                                  NetDirect_IpPort(lanIp, lanPort)));
        if (netdirect_join.viaDht) {
            netdirect_join.viaDht = false;
            NetDirectJoin_ClientStop();
        }
        CL_PartyJoin_StartDirect_S12(lanIp, lanPort, NETDIRECT_JOIN_RETRIES);
    } else if (netdirect_lanProbeIp != 0 && seconds != netdirect_join.lanProbeSecond) {
        if (seconds >= NETDIRECT_LANPROBE_SECONDS) {
            InterlockedExchange((LONG *)&netdirect_lanProbeIp, 0);
        } else {
            netdirect_join.lanProbeSecond = seconds;
            NetDirect_LanProbeSend();
        }
    }
    if (g_lobbyData.inParty != 0 && g_lobbyData.areWeHost == 0 && g_lobbyData.joiningAnotherParty == 0) {
        Com_Printf(0, (char *)"[netdirect] join: in the lobby of %s after %d s (%d players)\n", netdirect_join.target, seconds,
                   Party_CountMembersEvenIfInactive(&g_lobbyData));
        MT_DiagPrint_NotRetail(va("[netdirect] join %s: in the lobby after %d s\n", netdirect_join.target, seconds));
        if (netdirect_ixjoin.active) {
            NetDirect_UiJoinText(va("In the host's lobby (%d players); the match starts when the host starts it.",
                                    Party_CountMembersEvenIfInactive(&g_lobbyData)));
        }
        netdirect_ixjoin.active = false;
        NetDirect_UiSet(NETDIRECT_UI_IN_LOBBY, "In the host's lobby.");
        NetDirect_JoinStop();
        return;
    }
    state = CL_PartyJoin_ProberState_S12();
    if (state == STATE_IDLE && g_lobbyData.joiningAnotherParty == 0) {
        if (NetDirect_IndexFallback("join")) {
            NetDirect_JoinStop();
            return;
        }
        // The prober gave up or the join failed: the party code has shown its
        // error ("@XBOXLIVE_CANTJOINSESSION", "EXE_HOSTUNREACH", a refusal).
        MT_DiagPrint_NotRetail(va("[netdirect] join %s: ended after %d s without a lobby\n", netdirect_join.target, seconds));
        NetDirect_UiSet(NETDIRECT_UI_JOIN_FAILED, va("No lobby answered at %s.", netdirect_join.target));
        if (netdirect_join.viaDht) {
            NetDirectJoinClientStatus status;
            NetDirectJoin_GetClientStatus(&status);
            MT_DiagPrint_NotRetail(va("[netdirect] join request to %s: %d announces, %d nodes took the last, %d reached%s%s\n",
                                      netdirect_join.target, status.announces, status.acked, status.nodes,
                                      status.error[0] != '\0' ? ", " : "", status.error));
            if (status.acked == 0) {
                Com_Printf(0, (char *)"join: the DHT could not be reached from here (UDP to the internet blocked?), so the "
                                      "host never heard of you\n");
            } else {
                Com_Printf(0, (char *)"join: the request reached the DHT; the host did not answer: no lobby open there, an "
                                      "older build, or its firewall / antivirus drops you (host: type  firewall )\n");
            }
        }
        NetDirect_JoinStop();
        return;
    }
    if (seconds >= netdirect_join.lastReport + 5) {
        netdirect_join.lastReport = seconds;
        if (g_lobbyData.joiningAnotherParty != 0) {
            Com_Printf(0, (char *)"join: the host took the request; waiting for its lobby (%d s)\n", seconds);
        } else if (netdirect_join.viaDht) {
            NetDirectJoinClientStatus status;
            NetDirectJoin_GetClientStatus(&status);
            Com_Printf(0, (char *)"join: no answer yet (%d s; the request is on %d DHT nodes)\n", seconds, status.acked);
        } else {
            Com_Printf(0, (char *)"join: no answer yet (%d s)\n", seconds);
        }
    }
    Cbuf_AddText(LOCAL_CLIENT_0, (char *)"wait; " NETDIRECT_JOIN_CMD "\n");
}

static void __cdecl NetDirect_Join_f(void)
{
    char *target;
    netadr_t adr;
    int ownPort;
    bool portGiven;
    bool loopback;
    bool internet;
    bool fromIndex;

    if (NetDirect_Cmd_Argc() != 2) {
        Com_Printf(0, (char *)"usage: join <invite code> | <host>[:port]   (the host's lobby; port %d when omitted)\n",
                   NETDIRECT_DEFAULT_PORT);
        return;
    }
    fromIndex = NetDirect_IndexTakeLaunch();
    target = Cmd_Argv(1);
    if (netdirect_enabled != (dvar_t *)0 && !Dvar_GetBool(netdirect_enabled)) {
        Com_PrintError(0, (char *)"^1join: direct connections are off (net_direct 0)\n");
        return;
    }
    if (!NetDirect_ParseTarget(target, &adr, &portGiven)) {
        Com_PrintError(0, (char *)"^1join: bad host address or invite code '%s' (%s)\n", target, NetDirectSock_LastError());
        NetDirect_UiSet(NETDIRECT_UI_ERROR, "That is not a valid invite code or IP address.");
        return;
    }
    if (NetDirect_ServerRunning() || (int)clientUIActives[0].connectionState >= (int)CA_CONNECTING) {
        Com_PrintError(0, (char *)"^1join: leave the match first (join is for a host's lobby; connect joins a match)\n");
        NetDirect_UiSet(NETDIRECT_UI_ERROR, "Leave the current match first.");
        return;
    }
    ownPort = NetDirect_Open();
    if (ownPort == 0) {
        return;
    }
    loopback = (adr.field0_0x0).ip[0] == 127;
    if ((ushort)ownPort == adr.port && loopback) {
        Com_PrintError(0, (char *)"^1join: %s is this game's own socket\n", target);
        return;
    }
    NetDirect_JoinStop();
    internet = !loopback && !NetDirect_IsLanAddress((unsigned int)(adr.field0_0x0).inaddr);
    I_strncpyz(netdirect_join.target, target, (int)sizeof(netdirect_join.target));
    netdirect_join.viaDht = !fromIndex && internet && (netdirect_dht == (dvar_t *)0 || Dvar_GetBool(netdirect_dht));
    netdirect_join.active = true;
    netdirect_joinPollLast = (LONG)timeGetTime();
    netdirect_join.start = (int)timeGetTime();
    netdirect_join.lastReport = 0;
    if (netdirect_join.viaDht) {
        NetDirectJoin_ClientStart((unsigned int)(adr.field0_0x0).inaddr, adr.port);
    }
    // An internet address may be this router's own (the host on this Wi-Fi): ask the LAN too.
    InterlockedExchange((LONG *)&netdirect_lanFoundIp, 0);
    if (internet) {
        InterlockedExchange((LONG *)&netdirect_lanProbePort, (LONG)adr.port);
        InterlockedExchange((LONG *)&netdirect_lanProbeIp, (LONG)(adr.field0_0x0).inaddr);
        netdirect_join.lanProbeSecond = 0;
        NetDirect_LanProbeSend();
    }
    NetDirect_UiSet(NETDIRECT_UI_JOINING, va("Asking %s for a place in its lobby...", target));
    Com_Printf(0, (char *)"[netdirect] join: asking %s (%s) for a place in its lobby%s\n", target, NET_AdrToString(adr),
               netdirect_join.viaDht ? " (and asking it through the DHT to open the way)" : "");
    MT_DiagPrint_NotRetail(va("[netdirect] join %s -> %s%s\n", target, NET_AdrToString(adr), netdirect_join.viaDht ? " (dht)" : ""));
    CL_PartyJoin_StartDirect_S12((unsigned int)(adr.field0_0x0).inaddr, adr.port,
                                 fromIndex               ? NETDIRECT_JOIN_RETRIES_INDEX
                                 : netdirect_join.viaDht ? NETDIRECT_JOIN_RETRIES_DHT
                                                         : NETDIRECT_JOIN_RETRIES);
    Cbuf_AddText(LOCAL_CLIENT_0, (char *)"wait; " NETDIRECT_JOIN_CMD "\n");
}

// The party's "go" to a host on the direct transport (Game/Client/Modules/
// cl_main.obj CL_ConnectFromParty -> g_netDirectPartyConnect_NotRetail): the
// party state set ui_mapname / ui_gametype / ui_zm_mapstartlocation; the same
// connection and preload as `connect` (NetDirect_StartConnection).
extern void (__cdecl *g_netDirectPartyConnect_NotRetail)(ControllerIndex_t controllerIndex, netadr_t *addr);

static void __cdecl NetDirect_PartyConnect(ControllerIndex_t controllerIndex, netadr_t *addr)
{
    char mapname[64];
    char gametype[64];
    char location[64];
    netadr_t server = *addr;

    (void)controllerIndex;
    I_strncpyz(mapname, (char *)Dvar_GetString(ui_mapname), (int)sizeof(mapname));
    I_strncpyz(gametype, (char *)Dvar_GetString(ui_gametype), (int)sizeof(gametype));
    I_strncpyz(location, (char *)Dvar_GetString(ui_zm_mapstartlocation), (int)sizeof(location));
    server.localNetID = NS_SERVER;
    Com_Printf(0, (char *)"[netdirect] the host started the match: %s %s%s%s on %s\n", mapname, gametype,
               location[0] != '\0' ? " " : "", location, NET_AdrToString(server));
    MT_DiagPrint_NotRetail(va("[netdirect] party go: %s %s %s -> %s\n", mapname, gametype, location, NET_AdrToString(server)));
    NetDirect_SetLobbyDvars(mapname, gametype, location);
    NetDirect_StartConnection(&server, NET_AdrToString(server), mapname, gametype);
}

// ---------------------------------------------------------------------------
// The server browser on the console (the menu comes later, on the same calls):
//   servers [all]            the indexer's list for this build and mode, with ping
//   joinserver <#|id> [relay]  join one (lobby or match, whichever it is in)
//   indexstatus              the indexer address, and this host's listing
// ---------------------------------------------------------------------------
static NetDirectIndexEntry netdirect_browser[NETDIRECT_INDEX_MAX_ENTRIES];
static int netdirect_browserCount;
static int netdirect_browserTotal;
static int netdirect_browserPingStart;   // 0 while the list itself is coming
static bool netdirect_browserQuiet;      // servers quiet: no table on the console
static cmd_function_s netdirect_serversCmd;
static cmd_function_s netdirect_serversPollCmd;
static cmd_function_s netdirect_joinServerCmd;
static cmd_function_s netdirect_joinServerPollCmd;
static cmd_function_s netdirect_indexStatusCmd;

static const char *NetDirect_IndexAddress(void)
{
    return !NetDirect_LanOnly() && netdirect_index != (dvar_t *)0 ? Dvar_GetString(netdirect_index) : "";
}

extern "C" bool NetDirect_DedicatedPrepareIndex(void)
{
    const char *address = NetDirect_IndexAddress();
    if (!Com_IsDedicatedBuild_desc() || !address[0] || NetDirect_Open() == 0) return false;
    NetDirectIndex_SetAddress(address);
    return true;
}

// One Info_ValueForKey per call: it hands back a buffer the next call reuses.
static void NetDirect_InfoCopy(char *out, int size, const char *info, const char *key)
{
    I_strncpyz(out, Info_ValueForKey((char *)info, (char *)key), size);
}

static void NetDirect_PrintBrowser(void)
{
    char name[64];
    char mapname[48];
    char gametype[24];
    char state[8];
    char players[8];
    char maxPlayers[8];
    char ping[8];
    int i;

    if (netdirect_browserCount == 0) {
        Com_Printf(0, (char *)"[index] no servers listed for this game version right now (servers all: every version)\n");
        return;
    }
    Com_Printf(0, (char *)"[index] %d server%s%s:\n", netdirect_browserCount, netdirect_browserCount == 1 ? "" : "s",
               netdirect_browserTotal > netdirect_browserCount ? va(" (of %d)", netdirect_browserTotal) : "");
    Com_Printf(0, (char *)"   #  ID      PLAYERS  PING  STATE  MAP                   MODE     NAME\n");
    for (i = 0; i < netdirect_browserCount; ++i) {
        NetDirect_InfoCopy(name, (int)sizeof(name), netdirect_browser[i].info, "hostname");
        NetDirect_InfoCopy(mapname, (int)sizeof(mapname), netdirect_browser[i].info, "mapname");
        NetDirect_InfoCopy(gametype, (int)sizeof(gametype), netdirect_browser[i].info, "gametype");
        NetDirect_InfoCopy(state, (int)sizeof(state), netdirect_browser[i].info, "state");
        NetDirect_InfoCopy(players, (int)sizeof(players), netdirect_browser[i].info, "players");
        NetDirect_InfoCopy(maxPlayers, (int)sizeof(maxPlayers), netdirect_browser[i].info, "max");
        if (netdirect_browser[i].pingMs >= 0) {
            Com_sprintf(ping, (int)sizeof(ping), (char *)"%d", netdirect_browser[i].pingMs);
        } else {
            I_strncpyz(ping, (char *)"--", (int)sizeof(ping));
        }
        Com_Printf(0, (char *)"  %2d  %-6s  %3s/%-3s  %4s  %-5s  %-20s  %-7s  %s\n", i + 1, netdirect_browser[i].id, players,
                   maxPlayers, ping, state, mapname, gametype, name);
    }
    Com_Printf(0, (char *)"join one with  joinserver <#>   (joinserver <#> relay  goes through the indexer's relay)\n");
}

static void __cdecl NetDirect_ServersPoll_f(void)
{
    char error[96];
    int state;

    NetDirectIndex_ClientFrame();
    if (netdirect_browserPingStart == 0) {
        state = NetDirectIndex_ListState();
        if (state == NETDIRECT_INDEX_WAITING) {
            Cbuf_AddText(LOCAL_CLIENT_0, (char *)"wait; " NETDIRECT_SERVERS_CMD "\n");
            return;
        }
        if (state == NETDIRECT_INDEX_FAILED) {
            NetDirectIndex_GetListError(error, (int)sizeof(error));
            Com_PrintError(0, (char *)"^1servers: %s\n", error);
            I_strncpyz(netdirect_uiError, error, (int)sizeof(netdirect_uiError));
            netdirect_uiBusy = false;
            ++netdirect_uiGen;
            return;
        }
        if (state != NETDIRECT_INDEX_DONE) {
            netdirect_uiBusy = false;
            ++netdirect_uiGen;
            return;
        }
        // Ping the hosts that show their address; the others answer only once punched.
        NetDirectIndex_PingList();
        netdirect_browserPingStart = (int)timeGetTime() | 1;
        Cbuf_AddText(LOCAL_CLIENT_0, (char *)"wait; " NETDIRECT_SERVERS_CMD "\n");
        return;
    }
    if ((DWORD)timeGetTime() - (DWORD)netdirect_browserPingStart < NETDIRECT_INDEX_PING_MS) {
        Cbuf_AddText(LOCAL_CLIENT_0, (char *)"wait; " NETDIRECT_SERVERS_CMD "\n");
        return;
    }
    netdirect_browserCount = NetDirectIndex_GetList(netdirect_browser, NETDIRECT_INDEX_MAX_ENTRIES, &netdirect_browserTotal);
    netdirect_browserPingStart = 0;
    netdirect_uiBusy = false;
    netdirect_uiError[0] = '\0';
    ++netdirect_uiGen;
    if (!netdirect_browserQuiet) {
        NetDirect_PrintBrowser();
    }
}

static void __cdecl NetDirect_Servers_f(void)
{
    const char *address = NetDirect_IndexAddress();
    bool all = false;
    int i;

    // servers [all] [quiet]: all = every game version; quiet = no table on the console (the browser's
    // automatic refresh).
    netdirect_browserQuiet = false;
    for (i = 1; i < NetDirect_Cmd_Argc(); ++i) {
        if (I_stricmp(Cmd_Argv(i), (char *)"all") == 0) {
            all = true;
        } else if (I_stricmp(Cmd_Argv(i), (char *)"quiet") == 0) {
            netdirect_browserQuiet = true;
        }
    }

    if (address[0] == '\0') {
        Com_PrintError(0, (char *)"^1servers: no indexer set; type  net_index " NETDIRECT_INDEX_DEFAULT_HOST
                                  "  (or another host[:port]; port %d when omitted)\n",
                       NETDIRECT_INDEX_DEFAULT_PORT);
        I_strncpyz(netdirect_uiError, (char *)"No server indexer set: type  net_index " NETDIRECT_INDEX_DEFAULT_HOST "  in the console.",
                   (int)sizeof(netdirect_uiError));
        netdirect_uiBusy = false;
        ++netdirect_uiGen;
        return;
    }
    if (NetDirect_Open() == 0) {
        I_strncpyz(netdirect_uiError, (char *)"This game could not open its UDP port (see the console).",
                   (int)sizeof(netdirect_uiError));
        netdirect_uiBusy = false;
        ++netdirect_uiGen;
        return;
    }
    NetDirectIndex_SetAddress(address);
    NetDirectIndex_RequestList(all ? 0 : BO2_NET_PROTOCOL, msg_NetFieldChecksum, NETDIRECT_GAME_MODE);
    netdirect_uiBusy = true;
    netdirect_uiError[0] = '\0';
    netdirect_browserPingStart = 0;
    Com_Printf(0, (char *)"[index] asking %s for servers ...\n", address);
    Cbuf_AddText(LOCAL_CLIENT_0, (char *)"wait; " NETDIRECT_SERVERS_CMD "\n");
}

// A private lobby's PIN: the browser asks the player for it (NetDirect_Ui_PinAsk) when a join or a
// mod request of that lobby needs one, or the PIN was wrong; the console says how to give it.
static struct {
    bool pending;
    char id[8];
    char code[12];           // "locked" (no PIN yet), "badpin" (wrong)
} netdirect_pinAsk;

static void NetDirect_AskPin(const char *id, const char *code, const char *text)
{
    I_strncpyz(netdirect_pinAsk.id, (char *)id, (int)sizeof(netdirect_pinAsk.id));
    I_strncpyz(netdirect_pinAsk.code, (char *)code, (int)sizeof(netdirect_pinAsk.code));
    netdirect_pinAsk.pending = true;
    NetDirect_UiJoinText(text);
    Com_Printf(0, (char *)"[index] %s (console: joinserver %s <PIN>)\n", text, id);
}

// The indexer's refusal of a private lobby's join or mod request: true when it was one (the browser
// asks for the PIN again, or says to wait).
static bool NetDirect_PinRefused(const char *id, const char *code, const char *text)
{
    if (I_strcmp((char *)code, (char *)"locked") == 0) {
        NetDirect_AskPin(id, code, "This lobby is private: enter its PIN.");
        return true;
    }
    if (I_strcmp((char *)code, (char *)"badpin") == 0) {
        NetDirect_AskPin(id, code, va("Private lobby: %s. Enter the PIN again.", text));
        return true;
    }
    if (I_strcmp((char *)code, (char *)"pinlock") == 0) {
        NetDirect_UiJoinText(va("Private lobby: %s", text));
        Com_PrintError(0, (char *)"^1joinserver: %s\n", text);
        return true;
    }
    return false;
}

// ---------------------------------------------------------------------------
// The servers this game joined from the list, for the ONLINE lobby's RECENT: <install>\unc_recent.txt,
// newest first, NETDIRECT_RECENT_PER_MODE per mode (MP and ZM share the file), one line each:
//   <mp|zm> TAB <id> TAB <gametype> TAB <mapname> TAB <hostname>
// The id is the one the indexer gave the server when it was listed; a host that lists again gets a new
// one, so the menu finds a recent server on today's list by id, else by its name.
// ---------------------------------------------------------------------------
#define NETDIRECT_RECENT_PER_MODE 4
#define NETDIRECT_RECENT_MAX (2 * NETDIRECT_RECENT_PER_MODE)

typedef struct NetDirectRecent {
    char mode[4];
    char id[8];
    char gametype[24];
    char mapname[48];
    char hostname[64];
} NetDirectRecent;

static NetDirectRecent netdirect_recent[NETDIRECT_RECENT_MAX];
static int netdirect_recentCount = -1;   // -1: unc_recent.txt not read yet

// One TAB-separated field of a line; the cursor moves past its TAB.
static void NetDirect_RecentField(char *out, int size, const char **cursor)
{
    const char *p = *cursor;
    int n = 0;

    while (*p != '\0' && *p != '\t' && *p != '\r' && *p != '\n') {
        if (n < size - 1) {
            out[n++] = *p;
        }
        ++p;
    }
    out[n] = '\0';
    if (*p == '\t') {
        ++p;
    }
    *cursor = p;
}

static void NetDirect_RecentLoad(void)
{
    char path[300];
    char text[2048];
    const char *p;
    NetDirectRecent *r;

    if (netdirect_recentCount >= 0) {
        return;
    }
    netdirect_recentCount = 0;
    Com_sprintf(path, (int)sizeof(path), (char *)"%s\\unc_recent.txt", Sys_DefaultInstallPath());
    if (NetDirectMod_LoadText(path, text, (int)sizeof(text)) <= 0) {
        return;
    }
    for (p = text; *p != '\0' && netdirect_recentCount < NETDIRECT_RECENT_MAX;) {
        r = &netdirect_recent[netdirect_recentCount];
        NetDirect_RecentField(r->mode, (int)sizeof(r->mode), &p);
        NetDirect_RecentField(r->id, (int)sizeof(r->id), &p);
        NetDirect_RecentField(r->gametype, (int)sizeof(r->gametype), &p);
        NetDirect_RecentField(r->mapname, (int)sizeof(r->mapname), &p);
        NetDirect_RecentField(r->hostname, (int)sizeof(r->hostname), &p);
        while (*p != '\0' && *p != '\n') {
            ++p;
        }
        if (*p == '\n') {
            ++p;
        }
        if (r->hostname[0] != '\0' && (I_strcmp(r->mode, (char *)"mp") == 0 || I_strcmp(r->mode, (char *)"zm") == 0)) {
            ++netdirect_recentCount;
        }
    }
}

// A value from a list entry's info for a line of unc_recent.txt: no TABs or line breaks.
static void NetDirect_RecentValue(char *out, int size, const char *info, const char *key)
{
    char *c;

    NetDirect_InfoCopy(out, size, info, key);
    for (c = out; *c != '\0'; ++c) {
        if (*c == '\t' || *c == '\r' || *c == '\n') {
            *c = ' ';
        }
    }
}

// A join the indexer let through (the way to the host is known): that server goes first in RECENT.
static void NetDirect_RecentRemember(const char *id)
{
    NetDirectRecent kept[NETDIRECT_RECENT_MAX];
    NetDirectRecent entry;
    char path[300];
    char text[2048];
    int i;
    int n;
    int sameMode;
    int used;

    for (i = 0; i < netdirect_browserCount && I_strcmp(netdirect_browser[i].id, (char *)id) != 0; ++i) {
    }
    if (i == netdirect_browserCount) {
        return;   // a typed id the list did not have: no name to show
    }
    memset((uchar *)&entry, 0, (ulong)sizeof(entry));
    I_strncpyz(entry.mode, (char *)NETDIRECT_GAME_MODE, (int)sizeof(entry.mode));
    I_strncpyz(entry.id, (char *)id, (int)sizeof(entry.id));
    NetDirect_RecentValue(entry.gametype, (int)sizeof(entry.gametype), netdirect_browser[i].info, "gametype");
    NetDirect_RecentValue(entry.mapname, (int)sizeof(entry.mapname), netdirect_browser[i].info, "mapname");
    NetDirect_RecentValue(entry.hostname, (int)sizeof(entry.hostname), netdirect_browser[i].info, "hostname");
    if (entry.hostname[0] == '\0') {
        return;
    }
    NetDirect_RecentLoad();
    // The same server (mode and name) once; this mode's older ones up to the cap.
    kept[0] = entry;
    n = 1;
    sameMode = 1;
    for (i = 0; i < netdirect_recentCount && n < NETDIRECT_RECENT_MAX; ++i) {
        if (I_strcmp(netdirect_recent[i].mode, entry.mode) == 0) {
            if (I_strcmp(netdirect_recent[i].hostname, entry.hostname) == 0 || sameMode >= NETDIRECT_RECENT_PER_MODE) {
                continue;
            }
            ++sameMode;
        }
        kept[n++] = netdirect_recent[i];
    }
    for (i = 0; i < n; ++i) {
        netdirect_recent[i] = kept[i];
    }
    netdirect_recentCount = n;
    used = 0;
    text[0] = '\0';
    for (i = 0; i < n; ++i) {
        Com_sprintf(text + used, (int)sizeof(text) - used, (char *)"%s\t%s\t%s\t%s\t%s\n", netdirect_recent[i].mode,
                    netdirect_recent[i].id, netdirect_recent[i].gametype, netdirect_recent[i].mapname,
                    netdirect_recent[i].hostname);
        used += (int)strlen((uchar *)(text + used));
    }
    Com_sprintf(path, (int)sizeof(path), (char *)"%s\\unc_recent.txt", Sys_DefaultInstallPath());
    if (!NetDirectMod_SaveRejoin(path, text)) {
        Com_PrintError(0, (char *)"^1[index] could not write %s\n", path);
    }
}

static bool NetDirect_ModGate(int entry, const char *id, bool relay, bool autoGo, const char *pin);
static void NetDirect_RestartMatchmakingJoin(const char *id, bool relay, const char *pin);

static void __cdecl NetDirect_JoinServerPoll_f(void)
{
    char error[96];
    char code[12];
    unsigned int ip;
    unsigned short port;
    int lobby;
    int relay;
    int state;
    const unsigned char *b;

    NetDirectIndex_ClientFrame();
    state = NetDirectIndex_JoinState();
    if (state == NETDIRECT_INDEX_WAITING) {
        Cbuf_AddText(LOCAL_CLIENT_0, (char *)"wait; " NETDIRECT_JOINSERVER_CMD "\n");
        return;
    }
    if (!netdirect_ixjoin.active) {
        return;
    }
    if (state == NETDIRECT_INDEX_FAILED) {
        NetDirectIndex_GetJoinError(code, (int)sizeof(code), error, (int)sizeof(error));
        netdirect_ixjoin.active = false;
        if (netdirect_returnUntil != 0) {
            // Stop on refusals, including kicks/bans/PIN changes. Never bypass access checks.
            netdirect_returnUntil = 0;
            netdirect_returnWaiting = false;
        }
        if (NetDirect_PinRefused(netdirect_ixjoin.id, code, error)) {
            return;
        }
        Com_PrintError(0, (char *)"^1joinserver: %s\n", error);
        NetDirect_UiJoinText(va("Could not join: %s", error));
        return;
    }
    if (state != NETDIRECT_INDEX_DONE) {
        return;
    }
    if (!netdirect_ixjoin.playlistChecked) {
        char playlist[16], revision[17];
        bool metadata = NetDirectIndex_GetJoinMatchmaking(playlist,sizeof(playlist),revision,sizeof(revision)) != 0;
        int modded = NetDirectIndex_GetJoinModded();
        // Old indexers do not report mod policy with rendezvous. Refresh their
        // list rather than trusting a stale row before any mod download/start.
        if (!metadata || (playlist[0] && modded < 0)) {
            if (!netdirect_ixjoin.policyListRequested) {
                NetDirectIndex_RequestList(BO2_NET_PROTOCOL, msg_NetFieldChecksum, NETDIRECT_GAME_MODE);
                netdirect_ixjoin.policyListRequested = true;
            }
            int policyState = NetDirectIndex_ListState();
            if (policyState == NETDIRECT_INDEX_WAITING) {
                NetDirect_UiJoinText("Checking this lobby's current matchmaking rules...");
                Cbuf_AddText(LOCAL_CLIENT_0, (char *)"wait; " NETDIRECT_JOINSERVER_CMD "\n");
                return;
            }
            static NetDirectIndexEntry policyRows[NETDIRECT_INDEX_MAX_ENTRIES];
            int count = policyState == NETDIRECT_INDEX_DONE ? NetDirectIndex_GetList(policyRows, NETDIRECT_INDEX_MAX_ENTRIES, 0) : 0;
            int found = -1;
            for (int i = 0; i < count; ++i) if (I_stricmp(policyRows[i].id, netdirect_ixjoin.id) == 0) { found = i; break; }
            if (found < 0 || (metadata && I_strcmp((char *)Info_ValueForKey(policyRows[found].info, (char *)"mm"), playlist) != 0)) {
                netdirect_ixjoin.active = false;
                NetDirect_UiJoinText("This lobby's current rules could not be verified. Refresh the browser and retry.");
                return;
            }
            modded = NetDirect_InfoModded(policyRows[found].info) ? 1 : 0;
            if (!metadata) {
                NetDirect_InfoCopy(playlist, sizeof(playlist), policyRows[found].info, "mm");
                NetDirect_InfoCopy(revision, sizeof(revision), policyRows[found].info, "mmrev");
            }
        }
        if (playlist[0] && modded != 0) {
            netdirect_ixjoin.active = false;
            NetDirect_UiJoinText("Matchmaking uses the unmodified game. This modded host cannot be joined through matchmaking.");
            return;
        }
        if (playlist[0] && NetDirect_HasFsGame()) {
            char id[8], pin[8];
            I_strncpyz(id, netdirect_ixjoin.id, sizeof(id));
            I_strncpyz(pin, netdirect_ixjoin.pin, sizeof(pin));
            bool restartRelay = netdirect_ixjoin.relay;
            netdirect_ixjoin.active = false;
            NetDirect_RestartMatchmakingJoin(id, restartRelay, pin);
            return;
        }
        if (metadata || playlist[0]) {
            // Rendezvous metadata describes the host now, even if the browser
            // listed another session/revision under this same listing id.
            Dvar_SetStringFromSource(netdirect_matchmakingPlaylist,playlist);
            I_strncpyz(netdirect_ixjoin.playlistRevision,revision,sizeof(netdirect_ixjoin.playlistRevision));
            NetDirectIndex_SetPlaylistRevision(revision[0] ? revision : "legacy");
            CL_Matchmaking_ResetConfig();
            netdirect_ixjoin.playlistWait = GetTickCount();
        }
        netdirect_ixjoin.playlistChecked = true;
        // Rendezvous policy is checked before the ordinary mod gate. A stale
        // browser row must never start downloads for a matchmaking host.
        if (!netdirect_ixjoin.modChecked && !playlist[0]) {
            netdirect_ixjoin.modChecked = true;
            int entry = -1;
            for (int i = 0; i < netdirect_browserCount; ++i)
                if (I_stricmp(netdirect_browser[i].id, netdirect_ixjoin.id) == 0) { entry = i; break; }
            netdirect_ixjoin.active = false;
            if (NetDirect_ModGate(entry, netdirect_ixjoin.id, netdirect_ixjoin.relay, netdirect_ixjoin.autoGo, netdirect_ixjoin.pin)) return;
            netdirect_ixjoin.active = true;
        }
    }
    if(netdirect_ixjoin.playlistRevision[0]) {
        char revision[17];
        NetDirectIndex_RequestPlaylists(); NetDirectIndex_GetPlaylistRevision(revision,sizeof(revision));
        if(I_strcmp(revision,netdirect_ixjoin.playlistRevision)!=0) {
            if(GetTickCount()-netdirect_ixjoin.playlistWait>15000u) {
                netdirect_ixjoin.active=false;
                NetDirect_UiJoinText("Could not load this lobby's playlist configuration. Retry the join.");
            } else {
                NetDirect_UiJoinText("Loading the host's playlist configuration...");
                Cbuf_AddText(LOCAL_CLIENT_0,(char *)"wait; " NETDIRECT_JOINSERVER_CMD "\n");
            }
            return;
        }
        const char *playlist=Dvar_GetString(netdirect_matchmakingPlaylist);
        if (!NetDirectIndex_HasPlaylist(playlist)) {
            netdirect_ixjoin.active=false;
            NetDirect_UiJoinText("This lobby's playlist is missing from its configuration. Retry the join.");
            return;
        }
        CL_Matchmaking_ResetConfig(); netdirect_ixjoin.playlistRevision[0]=0;
    }
    NetDirectIndex_GetJoin(&ip, &port, &lobby, &relay);
    if (relay) NetDirect_NoteVoiceRelay(ip, (unsigned short)port);
    if (netdirect_returnUntil != 0) {
        netdirect_returnWaiting = false;
        if (!lobby) {
            // The previous heartbeat can still describe the finished match.
            netdirect_ixjoin.active = false;
            netdirect_returnNext = (LONG)timeGetTime() + 2000;
            return;
        }
        netdirect_returnUntil = 0;
    }
    netdirect_ixjoin.relay = relay != 0;
    NET_MakeDirectAdr_NotRetail(&netdirect_ixjoin.endpoint, ip, port, NS_SERVER);
    b = (const unsigned char *)&ip;
    Com_sprintf(netdirect_ixjoin.target, (int)sizeof(netdirect_ixjoin.target), (char *)"%u.%u.%u.%u:%d", (uint)b[0],
                (uint)b[1], (uint)b[2], (uint)b[3], (int)port);
    if (!relay) {
        // This side's router then lets the host's punches in as well.
        NetDirectNat_Punch(ip, port);
    }
    Com_Printf(0, (char *)"[index] %s: the host is %s; %s %s%s\n", netdirect_ixjoin.id,
               lobby ? "in its lobby" : "in a match", lobby ? "joining the lobby at" : "connecting to",
               netdirect_ixjoin.target, relay ? " (the indexer's relay)" : "");
    MT_DiagPrint_NotRetail(va("[index] joinserver %s -> %s %s%s\n", netdirect_ixjoin.id, lobby ? "join" : "connect",
                              netdirect_ixjoin.target, relay ? " (relay)" : ""));
    NetDirect_UiJoinText(lobby ? (relay ? "Host found; joining its lobby through the relay ..." : "Host found; joining its lobby ...")
                               : (relay ? "Host found; connecting to its match through the relay ..."
                                        : "Host found; connecting to its match ..."));
    netdirect_ixjoin.launching = true;
    I_strncpyz(netdirect_indexServer, netdirect_ixjoin.id, (int)sizeof(netdirect_indexServer));   // presence
    netdirect_indexServerMenuSince = 0;
    NetDirect_RecentRemember(netdirect_ixjoin.id);
    Cbuf_AddText(LOCAL_CLIENT_0, va("%s %s\n", lobby ? "join" : "connect", netdirect_ixjoin.target));
}

// The join itself: ask the indexer for the way to the host (NetDirect_JoinServerPoll_f takes it on).
static void NetDirect_StartIndexJoin(const char *id, bool relay, const char *pin, bool modChecked, bool autoGo)
{
    const char *address = NetDirect_IndexAddress();

    NetDirectIndex_SetAddress(address);
    netdirect_ixjoin.active = true;
    netdirect_ixjoin.playlistChecked = false;
    netdirect_ixjoin.modChecked = modChecked;
    netdirect_ixjoin.autoGo = autoGo;
    netdirect_ixjoin.policyListRequested = false;
    netdirect_ixjoin.playlistRevision[0]=0;
    for(int i=0;i<netdirect_browserCount;++i) if(I_strcmp(netdirect_browser[i].id,(char *)id)==0) {
        I_strncpyz(netdirect_ixjoin.playlistRevision,Info_ValueForKey(netdirect_browser[i].info,(char *)"mmrev"),17);
        break;
    }
    NetDirectIndex_SetPlaylistRevision(netdirect_ixjoin.playlistRevision[0] ? netdirect_ixjoin.playlistRevision : "legacy");
    CL_Matchmaking_ResetConfig();
    netdirect_ixjoin.playlistWait=GetTickCount();
    netdirect_ixjoin.launching = false;
    netdirect_ixjoin.relay = relay;
    I_strncpyz(netdirect_ixjoin.id, (char *)id, (int)sizeof(netdirect_ixjoin.id));
    I_strncpyz(netdirect_ixjoin.pin, (char *)pin, (int)sizeof(netdirect_ixjoin.pin));
    I_strncpyz(netdirect_ixjoin.target, netdirect_ixjoin.id, (int)sizeof(netdirect_ixjoin.target));
    NetDirectIndex_RequestJoin(netdirect_ixjoin.id, relay ? 1 : 0, netdirect_ixjoin.pin);
    NetDirect_UiJoinText(relay ? "Asking the indexer for a relay to this server ..." : "Asking the indexer to join this server ...");
    Com_Printf(0, (char *)"[index] asking %s to join %s%s ...\n", address, netdirect_ixjoin.id, relay ? " through the relay" : "");
    Cbuf_AddText(LOCAL_CLIENT_0, (char *)"wait; " NETDIRECT_JOINSERVER_CMD "\n");
}

// ---------------------------------------------------------------------------
// joinserver and mods. Before joining a lobby whose mod differs from this game's
// (or that runs none while this game runs one), the gate asks the indexer for the
// lobby's file list and FastDL link and compares this game's copy; then, on a
// second select of the lobby, it downloads what differs and restarts the game
// into the lobby's mod with loadmod / unloadmod (a mod is fixed for a run, as
// fs_game is write-protected). The join is saved to <install>\unc_rejoin.txt for
// the next run's first main menu (NetDirect_Ui_Rejoin). As Plutonium: a player
// joining a modded server gets its mod.
// ---------------------------------------------------------------------------
#define NETDIRECT_MOD_CMD "_netdirect_mod"
#define NETDIRECT_MOD_CONFIRM_MS 30000
#define NETDIRECT_MOD_PRINT_MS 2000

enum {
    NETDIRECT_MODGATE_IDLE = 0,
    NETDIRECT_MODGATE_ASK = 1,       // the indexer: the lobby's mod, file list and link
    NETDIRECT_MODGATE_CHECK = 2,     // this game's copy against the list
    NETDIRECT_MODGATE_CONFIRM = 3,   // a second select of the lobby does `action`
    NETDIRECT_MODGATE_DOWNLOAD = 4,
};

static struct {
    int stage;
    bool relay;
    bool autoGo;                     // the join a restart was for: no second select
    char action;                     // 'D' download, 'L' load the lobby's mod, 'U' drop this game's, 'V' drop it to update it
    LONG confirmUntil;
    LONG lastPrint;
    char id[8];
    char pin[8];                     // a private lobby's PIN ("" none)
    char mod[48];                    // the lobby's mod ("" none)
    char url[192];
    char lines[NETDIRECT_MOD_LIST];
    char dir[300];
} netdirect_modgate;
static cmd_function_s netdirect_modPollCmd;

static void NetDirect_ModGateSay(const char *text)
{
    NetDirect_UiJoinText(text);
    Com_Printf(0, (char *)"[index] %s\n", text);
}

static void NetDirect_ModGateFail(const char *text)
{
    NetDirect_UiJoinText(text);
    Com_PrintError(0, (char *)"^1joinserver: %s\n", text);
    netdirect_modgate.stage = NETDIRECT_MODGATE_IDLE;
}

static void NetDirect_ModGatePoll(void)
{
    Cbuf_AddText(LOCAL_CLIENT_0, (char *)"wait; " NETDIRECT_MOD_CMD "\n");
}

// Saves the join for the next run, then loadmod / unloadmod restarts the game. then: "modok" (join at
// once) or "auto" (the gate again, without a second select).
static void NetDirect_ModGateRestart(const char *command, const char *then)
{
    char line[96];
    char path[300];

    I_strncpyz(line, (char *)command, (int)sizeof(line));
    Com_sprintf(path, (int)sizeof(path), (char *)"%s\\unc_rejoin.txt", Sys_DefaultInstallPath());
    if (!NetDirectMod_SaveRejoin(path, va("%s %s %s%s%s", netdirect_modgate.id, netdirect_modgate.relay ? "relay" : "direct", then,
                                          netdirect_modgate.pin[0] != '\0' ? " " : "", netdirect_modgate.pin))) {
        NetDirect_ModGateFail(va("Could not write %s for the join after the restart.", path));
        return;
    }
    netdirect_modgate.stage = NETDIRECT_MODGATE_IDLE;
    NetDirect_ModGateSay("Restarting the game for this lobby's mod; it joins the lobby when it is back.");
    Cbuf_AddText(LOCAL_CLIENT_0, va("%s\n", line));
}

static void NetDirect_RestartMatchmakingJoin(const char *id, bool relay, const char *pin)
{
    char path[300];
    Com_sprintf(path, sizeof(path), "%s\\unc_rejoin.txt", Sys_DefaultInstallPath());
    if (!NetDirectMod_SaveRejoin(path, va("%s %s auto%s%s", id, relay ? "relay" : "direct", pin[0] ? " " : "", pin))) {
        NetDirect_UiJoinText("Could not save this matchmaking join before restarting without mods.");
        return;
    }
    NetDirect_UiJoinText("Restarting without mods for matchmaking; this lobby joins when the game returns.");
    if (!Content_RestartWithoutMod()) {
        DeleteFileA((LPCSTR__alt1)path);
        NetDirect_UiJoinText("Could not restart without mods. Disable the active mod and retry matchmaking.");
    }
}

static void NetDirect_ModGateAct(void)
{
    char command[96];

    netdirect_modgate.stage = NETDIRECT_MODGATE_IDLE;
    if (netdirect_modgate.action == 'D') {
        if (!NetDirectMod_Start(netdirect_modgate.mod, netdirect_modgate.dir, netdirect_modgate.url, netdirect_modgate.lines, 1)) {
            NetDirect_ModGateFail("The last download is still stopping; select the lobby again in a moment.");
            return;
        }
        netdirect_modgate.stage = NETDIRECT_MODGATE_DOWNLOAD;
        netdirect_modgate.lastPrint = 0;
        NetDirect_ModGateSay(va("Downloading the mod %s ...", netdirect_modgate.mod));
        NetDirect_ModGatePoll();
    } else if (netdirect_modgate.action == 'L') {
        Com_sprintf(command, (int)sizeof(command), (char *)"loadmod %s", netdirect_modgate.mod);
        NetDirect_ModGateRestart(command, "modok");
    } else if (netdirect_modgate.action == 'U') {
        NetDirect_ModGateRestart("unloadmod", "modok");
    } else if (netdirect_modgate.action == 'V') {
        NetDirect_ModGateRestart("unloadmod", "auto");
    }
}

// What a second select of the lobby will do (at once after a restart for this join).
static void NetDirect_ModGateConfirm(char action, const char *text)
{
    netdirect_modgate.action = action;
    if (netdirect_modgate.autoGo) {
        NetDirect_ModGateAct();
        return;
    }
    netdirect_modgate.stage = NETDIRECT_MODGATE_CONFIRM;
    netdirect_modgate.confirmUntil = (LONG)timeGetTime() + NETDIRECT_MOD_CONFIRM_MS;
    NetDirect_ModGateSay(text);
}

// The indexer answered with the lobby's mod.
static void NetDirect_ModGateAnswered(void)
{
    char hash[20];
    const char *own = NetDirect_ClientModName();

    NetDirectIndex_GetMod(netdirect_modgate.mod, (int)sizeof(netdirect_modgate.mod), hash, (int)sizeof(hash),
                          netdirect_modgate.url, (int)sizeof(netdirect_modgate.url), netdirect_modgate.lines,
                          (int)sizeof(netdirect_modgate.lines));
    if (netdirect_modgate.mod[0] == '\0') {
        if (own[0] == '\0') {
            netdirect_modgate.stage = NETDIRECT_MODGATE_IDLE;
            NetDirect_StartIndexJoin(netdirect_modgate.id, netdirect_modgate.relay, netdirect_modgate.pin);
            return;
        }
        NetDirect_ModGateConfirm('U', va("This lobby runs no mod. Select it again to restart the game without the mod %s and join.", own));
        return;
    }
    if (!NetDirectMod_ValidName(netdirect_modgate.mod)) {
        NetDirect_ModGateFail("This lobby's mod name cannot be a folder name here.");
        return;
    }
    NetDirectMod_Dir(Sys_DefaultInstallPath(), netdirect_modgate.mod, netdirect_modgate.dir, (int)sizeof(netdirect_modgate.dir));
    if (netdirect_modgate.lines[0] == '\0') {
        // No file list from its host (an older client, or the list is not read yet): nothing to compare.
        if (I_stricmp((char *)own, netdirect_modgate.mod) == 0) {
            netdirect_modgate.stage = NETDIRECT_MODGATE_IDLE;
            NetDirect_StartIndexJoin(netdirect_modgate.id, netdirect_modgate.relay, netdirect_modgate.pin);
        } else if (NetDirectMod_Installed(netdirect_modgate.dir)) {
            NetDirect_ModGateConfirm('L', va("This lobby runs the mod %s; its host sent no file list, so your copy cannot be checked. "
                                             "Select it again to restart with it and join.", netdirect_modgate.mod));
        } else {
            NetDirect_ModGateFail(va("This lobby needs the mod %s, and its host offers no download. Put the mod in mods\\%s to join.",
                                     netdirect_modgate.mod, netdirect_modgate.mod));
        }
        return;
    }
    if (!NetDirectMod_Loadable(netdirect_modgate.lines)) {
        NetDirect_ModGateFail(va("This lobby's mod %s has no mod.ff or mod_load.ff, so it cannot be loaded here.", netdirect_modgate.mod));
        return;
    }
    if (!NetDirectMod_Start(netdirect_modgate.mod, netdirect_modgate.dir, netdirect_modgate.url, netdirect_modgate.lines, 0)) {
        NetDirect_ModGateFail("The last download is still stopping; select the lobby again in a moment.");
        return;
    }
    netdirect_modgate.stage = NETDIRECT_MODGATE_CHECK;
    NetDirect_ModGateSay(va("Comparing your copy of the mod %s with the host's ...", netdirect_modgate.mod));
    NetDirect_ModGatePoll();
}

// The comparison is done: join, or say what a second select does.
static void NetDirect_ModGateChecked(const NetDirectModJob *job)
{
    const char *own = NetDirect_ClientModName();
    const char *problem;
    bool same = I_stricmp((char *)own, netdirect_modgate.mod) == 0;
    float mb = (float)(job->needBytes / 1048576.0);

    if (job->needFiles == 0) {
        if (same) {
            netdirect_modgate.stage = NETDIRECT_MODGATE_IDLE;
            NetDirect_StartIndexJoin(netdirect_modgate.id, netdirect_modgate.relay, netdirect_modgate.pin);
            return;
        }
        NetDirect_ModGateConfirm('L', va("This lobby runs the mod %s, which you have. Select it again to restart the game with it and join.",
                                         netdirect_modgate.mod));
        return;
    }
    problem = NetDirectMod_UrlProblem(netdirect_modgate.url);
    if (problem[0] != '\0') {
        NetDirect_ModGateFail(va("This lobby needs the mod %s (%.1f MB), but %s. Install it yourself to join.", netdirect_modgate.mod,
                                 mb, problem));
        return;
    }
    if (same) {
        NetDirect_ModGateConfirm('V', va("This lobby runs another version of %s (%.1f MB to download). Select it again to restart "
                                         "without it, update it and join.", netdirect_modgate.mod, mb));
        return;
    }
    NetDirect_ModGateConfirm('D', va("This lobby needs the mod %s: %d file%s, %.1f MB. Select it again to download it, restart and join.",
                                     netdirect_modgate.mod, job->needFiles, job->needFiles == 1 ? "" : "s", mb));
}

static void __cdecl NetDirect_ModPoll_f(void)
{
    NetDirectModJob job;
    char code[12];
    char error[96];
    int state;
    LONG now = (LONG)timeGetTime();

    if (netdirect_modgate.stage == NETDIRECT_MODGATE_ASK) {
        NetDirectIndex_ClientFrame();
        state = NetDirectIndex_ModState();
        if (state == NETDIRECT_INDEX_WAITING) {
            NetDirect_ModGatePoll();
        } else if (state == NETDIRECT_INDEX_DONE) {
            NetDirect_ModGateAnswered();
        } else {
            NetDirectIndex_GetModError(code, (int)sizeof(code), error, (int)sizeof(error));
            if (NetDirect_PinRefused(netdirect_modgate.id, code, error)) {
                netdirect_modgate.stage = NETDIRECT_MODGATE_IDLE;
            } else if (code[0] == '\0' && netdirect_modgate.mod[0] == '\0' && NetDirect_ClientModName()[0] == '\0') {
                // An indexer that predates mods does not answer: without a mod on either side, join as before.
                netdirect_modgate.stage = NETDIRECT_MODGATE_IDLE;
                NetDirect_StartIndexJoin(netdirect_modgate.id, netdirect_modgate.relay, netdirect_modgate.pin);
            } else {
                NetDirect_ModGateFail(va("Could not join: %s", error));
            }
        }
        return;
    }
    if (netdirect_modgate.stage != NETDIRECT_MODGATE_CHECK && netdirect_modgate.stage != NETDIRECT_MODGATE_DOWNLOAD) {
        return;
    }
    NetDirectMod_GetJob(&job);
    if (job.state == NETDIRECT_MOD_BUSY) {
        if (netdirect_modgate.stage == NETDIRECT_MODGATE_DOWNLOAD && job.needBytes > 0.0) {
            NetDirect_UiJoinText(va("Downloading the mod %s: %.1f of %.1f MB (%.1f MB/s). Cancel stops it.",
                                    netdirect_modgate.mod, (float)(job.doneBytes / 1048576.0), (float)(job.needBytes / 1048576.0),
                                    (float)(job.bytesPerSecond / 1048576.0)));
            if (now - netdirect_modgate.lastPrint >= NETDIRECT_MOD_PRINT_MS) {
                netdirect_modgate.lastPrint = now;
                Com_Printf(0, (char *)"[index] %s\n", netdirect_uiJoin);
            }
        }
        NetDirect_ModGatePoll();
        return;
    }
    if (job.state != NETDIRECT_MOD_DONE) {
        NetDirect_ModGateFail(va("%s the mod %s failed: %s", netdirect_modgate.stage == NETDIRECT_MODGATE_DOWNLOAD ? "Downloading" : "Checking",
                                 netdirect_modgate.mod, job.error));
        return;
    }
    if (netdirect_modgate.stage == NETDIRECT_MODGATE_CHECK) {
        NetDirect_ModGateChecked(&job);
        return;
    }
    Com_Printf(0, (char *)"[index] the mod %s is downloaded and checked (%d file%s)\n", netdirect_modgate.mod, job.doneFiles,
               job.doneFiles == 1 ? "" : "s");
    NetDirect_ModGateRestart(va("loadmod %s", netdirect_modgate.mod), "modok");
}

// A join joinserver started is on its way: the mod check talking to the indexer, comparing or
// downloading, or the join itself from the indexer's answer until the host's lobby or match opened
// (or the last way failed). The browser covers itself while it is (its CONNECTING window), and a
// second joinserver waits for it: a repeated select would start the join over, and the restarts
// ran out the direct tries into the relay.
static bool NetDirect_JoinBusy(void)
{
    if (netdirect_returnUntil != 0) return true;
    if (netdirect_modgate.stage == NETDIRECT_MODGATE_ASK || netdirect_modgate.stage == NETDIRECT_MODGATE_CHECK ||
        netdirect_modgate.stage == NETDIRECT_MODGATE_DOWNLOAD) {
        return true;
    }
    return netdirect_ixjoin.active && (!netdirect_ixjoin.playlistChecked || netdirect_ixjoin.playlistRevision[0] || netdirect_ixjoin.launching || NetDirectIndex_JoinState() == NETDIRECT_INDEX_WAITING ||
                                       netdirect_query.state == NETDIRECT_QUERY_WAITING || netdirect_join.active);
}

// joinserver cancel, and the CONNECTING window's CANCEL: stops the mod check or download and the join.
static void NetDirect_CancelJoin(void)
{
    bool busy = NetDirect_JoinBusy();
    netdirect_returnUntil = 0;
    netdirect_returnWaiting = false;

    if (netdirect_modgate.stage == NETDIRECT_MODGATE_CHECK || netdirect_modgate.stage == NETDIRECT_MODGATE_DOWNLOAD) {
        NetDirectMod_Cancel();
    }
    netdirect_modgate.stage = NETDIRECT_MODGATE_IDLE;
    if (netdirect_ixjoin.active) {
        netdirect_ixjoin.active = false;
        netdirect_ixjoin.launching = false;
        if (netdirect_query.state == NETDIRECT_QUERY_WAITING) {
            netdirect_query.state = NETDIRECT_QUERY_IDLE;
        }
        if (netdirect_query.viaDht) {
            netdirect_query.viaDht = false;
            NetDirectJoin_ClientStop();
        }
        NetDirect_JoinStop();
    }
    if (busy) {
        NetDirect_UiJoinText("Join cancelled.");
        Com_Printf(0, (char *)"[index] join cancelled\n");
    }
}

static void (__cdecl *netdirect_originalDisconnect)(void);
static void __cdecl NetDirect_Disconnect_f(void)
{
    NetDirect_CancelJoin();
    netdirect_indexServer[0] = '\0';
    if (netdirect_originalDisconnect != 0) {
        netdirect_originalDisconnect();
    } else {
        // The recovered dedicated command table has no client disconnect
        // handler. Use the normal client error/teardown path, not a process exit.
        Com_Error(ERR_DISCONNECT, (char *)"EXE_DISCONNECTED");
    }
}

// joinserver's mod check. False: the join goes ahead now. True: the gate took it over.
static bool NetDirect_ModGate(int entry, const char *id, bool relay, bool autoGo, const char *pin)
{
    static char s_ownLines[NETDIRECT_MOD_LIST];
    char hash[20];
    char ownHash[NETDIRECT_MOD_HASH];
    const char *own;
    int ownState;
    LONG now = (LONG)timeGetTime();

    if (I_stricmp(netdirect_modgate.id, (char *)id) == 0 && I_strcmp(netdirect_modgate.pin, (char *)pin) == 0) {
        if (netdirect_modgate.stage == NETDIRECT_MODGATE_CONFIRM && now - netdirect_modgate.confirmUntil < 0) {
            NetDirect_ModGateAct();
            return true;
        }
        if (netdirect_modgate.stage == NETDIRECT_MODGATE_ASK || netdirect_modgate.stage == NETDIRECT_MODGATE_CHECK ||
            netdirect_modgate.stage == NETDIRECT_MODGATE_DOWNLOAD) {
            return true;   // still on it; the status line says how far
        }
    } else if (netdirect_modgate.stage == NETDIRECT_MODGATE_CHECK || netdirect_modgate.stage == NETDIRECT_MODGATE_DOWNLOAD) {
        NetDirectMod_Cancel();   // another lobby replaces it
        Com_Printf(0, (char *)"[index] stopped the mod %s for another lobby\n", netdirect_modgate.mod);
    }
    memset((uchar *)&netdirect_modgate, 0, (ulong)sizeof(netdirect_modgate));
    I_strncpyz(netdirect_modgate.id, (char *)id, (int)sizeof(netdirect_modgate.id));
    I_strncpyz(netdirect_modgate.pin, (char *)pin, (int)sizeof(netdirect_modgate.pin));
    netdirect_modgate.relay = relay;
    netdirect_modgate.autoGo = autoGo;
    hash[0] = '\0';
    if (entry >= 0) {
        // The list says the lobby's mod: the same one as this game's (or none on both sides) joins at once.
        NetDirect_InfoCopy(netdirect_modgate.mod, (int)sizeof(netdirect_modgate.mod), netdirect_browser[entry].info, "mod");
        NetDirect_InfoCopy(hash, (int)sizeof(hash), netdirect_browser[entry].info, "modhash");
        ownState = NetDirect_OwnMod(&own, ownHash, s_ownLines, (int)sizeof(s_ownLines));
        if (I_stricmp((char *)own, netdirect_modgate.mod) == 0 &&
            (own[0] == '\0' || (ownState == NETDIRECT_MOD_DONE && I_strcmp(ownHash, hash) == 0))) {
            return false;
        }
    }
    NetDirectIndex_SetAddress(NetDirect_IndexAddress());
    NetDirectIndex_RequestMod(id, pin);
    netdirect_modgate.stage = NETDIRECT_MODGATE_ASK;
    NetDirect_ModGateSay("Checking this lobby's mod ...");
    NetDirect_ModGatePoll();
    return true;
}

static void __cdecl NetDirect_JoinServer_f(void)
{
    char nat[16];
    char lock[4];
    char id[8];
    char pin[8];
    const char *which;
    const char *word;
    const char *address = NetDirect_IndexAddress();
    int entry = -1;
    int i;
    int n;
    bool relay = false;
    bool modOk = false;
    bool autoGo = false;

    if (NetDirect_Cmd_Argc() < 2) {
        Com_Printf(0, (char *)"usage: joinserver <# from servers | server id> [relay] [<PIN of a private lobby>] | joinserver cancel\n");
        return;
    }
    if (I_stricmp(Cmd_Argv(1), (char *)"cancel") == 0) {
        NetDirect_CancelJoin();
        return;
    }
    if (address[0] == '\0') {
        Com_PrintError(0, (char *)"^1joinserver: no indexer set; type  net_index <host>[:port]\n");
        return;
    }
    which = Cmd_Argv(1);
    // Cancel its outstanding rendezvous too: a late reply must not launch the old match.
    if (netdirect_returnUntil != 0) NetDirect_CancelJoin();
    for (i = 0; which[i] >= '0' && which[i] <= '9'; ++i) {
    }
    if (which[i] == '\0' && i > 0 && i < 4) {
        entry = atoi((char *)which) - 1;
        if (entry < 0 || entry >= netdirect_browserCount) {
            Com_PrintError(0, (char *)"^1joinserver: no server #%s in the last list (type  servers )\n", which);
            return;
        }
    } else {
        for (i = 0; i < netdirect_browserCount; ++i) {
            if (I_stricmp(netdirect_browser[i].id, (char *)which) == 0) {
                entry = i;
                break;
            }
        }
        if (entry < 0 && strlen((uchar *)which) != 6) {
            Com_PrintError(0, (char *)"^1joinserver: '%s' is neither a # from  servers  nor a server id\n", which);
            return;
        }
    }
    // One join at a time: a second select of the same lobby while it is on its way would start it over.
    if (NetDirect_JoinBusy()) {
        const char *busyId = netdirect_modgate.stage != NETDIRECT_MODGATE_IDLE ? netdirect_modgate.id : netdirect_ixjoin.id;
        if (I_stricmp((char *)busyId, (char *)(entry >= 0 ? netdirect_browser[entry].id : which)) == 0) {
            Com_Printf(0, (char *)"[index] already joining %s; wait for it (joinserver cancel stops it)\n", busyId);
            // NOT RETAIL: what keeps it busy (a join left over by an error showed up here).
            Com_Printf(0, (char *)"[index]   busy: return %d modgate %d ixjoin %d playlistChecked %d revision '%s' launching %d "
                                  "index %d query %d join %d (poll %d ms ago)\n",
                       netdirect_returnUntil != 0, (int)netdirect_modgate.stage, netdirect_ixjoin.active,
                       netdirect_ixjoin.playlistChecked, netdirect_ixjoin.playlistRevision, netdirect_ixjoin.launching,
                       NetDirectIndex_JoinState(), (int)netdirect_query.state, netdirect_join.active,
                       (int)((LONG)timeGetTime() - netdirect_joinPollLast));
        } else {
            Com_PrintError(0, (char *)"^1joinserver: the join of %s is still on its way; joinserver cancel stops it\n", busyId);
        }
        return;
    }
    // [relay] goes through the indexer's relay; modok / auto come from the join a mod switch restarted
    // the game for (NetDirect_Ui_Rejoin): modok joins at once, auto checks again without a second select.
    // Four digits are a private lobby's PIN.
    pin[0] = '\0';
    for (i = 2; i < NetDirect_Cmd_Argc(); ++i) {
        word = Cmd_Argv(i);
        for (n = 0; word[n] >= '0' && word[n] <= '9'; ++n) {
        }
        if (I_stricmp((char *)word, (char *)"relay") == 0) {
            relay = true;
        } else if (I_stricmp((char *)word, (char *)"modok") == 0) {
            modOk = true;
        } else if (I_stricmp((char *)word, (char *)"auto") == 0) {
            autoGo = true;
        } else if (n == 4 && word[4] == '\0') {
            I_strncpyz(pin, (char *)word, (int)sizeof(pin));
        }
    }
    nat[0] = '\0';
    lock[0] = '\0';
    if (entry >= 0) {
        NetDirect_InfoCopy(nat, (int)sizeof(nat), netdirect_browser[entry].info, "nat");
        NetDirect_InfoCopy(lock, (int)sizeof(lock), netdirect_browser[entry].info, "lock");
    }
    netdirect_pinAsk.pending = false;
    if (lock[0] == '1' && pin[0] == '\0') {
        NetDirect_AskPin(netdirect_browser[entry].id, "locked", "This lobby is private: enter its PIN.");
        return;
    }
    if (!relay && I_strcmp(nat, (char *)"sym") == 0) {
        relay = true;
        Com_Printf(0, (char *)"[index] the host's router cannot be punched (symmetric NAT); going through the relay\n");
    }
    if (NetDirect_Open() == 0) {
        return;
    }
    I_strncpyz(id, (char *)(entry >= 0 ? netdirect_browser[entry].id : which), (int)sizeof(id));
    // Browser and Find Match joins use the same lobby front end. No extra host validation.
    const char *playlist = entry >= 0 ? Info_ValueForKey(netdirect_browser[entry].info, (char *)"mm") : "";
    Dvar_SetStringFromSource(netdirect_matchmakingPlaylist, (char *)playlist);
    NetDirect_StartIndexJoin(id, relay, pin, modOk, autoGo);
}

static void __cdecl NetDirect_IndexStatus_f(void)
{
    NetDirectIndexHostStatus status;
    char error[96];
    unsigned int ip;
    unsigned short port;
    unsigned int localIp;
    const char *address = NetDirect_IndexAddress();

    if (address[0] == '\0') {
        Com_Printf(0, (char *)"[index] no indexer set (net_index <host>[:port])\n");
        return;
    }
    NetDirectIndex_SetAddress(address);
    Com_Printf(0, (char *)"[index] this game: device %s, player id %s, presence %s\n",
               netdirect_indexPlatform != (dvar_t *)0 ? Dvar_GetString(netdirect_indexPlatform) : NETDIRECT_PLATFORM,
               netdirect_indexUid != (dvar_t *)0 ? Dvar_GetString(netdirect_indexUid) : "-",
               netdirect_indexPresence == (dvar_t *)0 || Dvar_GetBool(netdirect_indexPresence) ? "on" : "off (net_index_presence 0)");
    {
        static char s_modFiles[NETDIRECT_MOD_LIST];
        char hash[NETDIRECT_MOD_HASH];
        const char *mod;
        int state = NetDirect_OwnMod(&mod, hash, s_modFiles, (int)sizeof(s_modFiles));
        if (mod[0] != '\0') {
            Com_Printf(0, (char *)"[index] mod %s: file list %s; download link (sv_wwwBaseURL) %s\n", mod,
                       state == NETDIRECT_MOD_DONE ? hash : state == NETDIRECT_MOD_BUSY ? "being read" : "unavailable",
                       netdirect_wwwBaseUrl != (dvar_t *)0 && Dvar_GetString(netdirect_wwwBaseUrl)[0] != '\0'
                           ? Dvar_GetString(netdirect_wwwBaseUrl)
                           : "not set");
        }
    }
    if (NetDirectIndex_GetAddress(&ip, &port, &localIp)) {
        Com_Printf(0, (char *)"[index] indexer %s = %s (this PC on the way there: %s)\n", address, NetDirect_IpPort(ip, port),
                   NetDirect_IpPort(localIp, (unsigned short)NetDirectSock_Port()));
    } else {
        NetDirectIndex_GetAddressError(error, (int)sizeof(error));
        Com_Printf(0, (char *)"[index] indexer %s: %s\n", address, error[0] != '\0' ? error : "resolving ...");
    }
    {
        char name[64];
        NetDirect_LobbyName(name, (int)sizeof(name));
        Com_Printf(0, (char *)"[index] a lobby this game hosts is listed as \"%s\", %s\n", name,
                   NetDirect_IndexPin()[0] != '\0' ? "private (players need its PIN, net_index_pin)" : "public");
    }
    NetDirectIndex_GetHostStatus(&status);
    if (!status.publishing) {
        Com_Printf(0, (char *)"[index] not listing a lobby (%s)\n",
                   netdirect_indexPublish == (dvar_t *)0 || !Dvar_GetBool(netdirect_indexPublish)
                       ? "net_index_publish is 0"
                       : "not hosting a lobby with room for others");
        return;
    }
    if (status.listed) {
        Com_Printf(0, (char *)"[index] listed as %s; last heartbeat answered %.1f s ago; %d join request%s passed on\n",
                   status.id, (float)status.sinceOkMs / 1000.0f, status.punches, status.punches == 1 ? "" : "s");
    } else {
        Com_Printf(0, (char *)"[index] publishing, but the indexer has not answered%s%s\n",
                   status.error[0] != '\0' ? ": " : "", status.error);
    }
}

// For the SERVER BROWSER menu (lui_pc/lui_inject_server_browser.cpp), on the
// game thread like the commands: the list state, its entries and the join line.
extern "C" int NetDirect_Ui_BrowserStatus(int *busy, char *error, int errorSize)
{
    *busy = netdirect_uiBusy ? 1 : 0;
    I_strncpyz(error, netdirect_uiError, errorSize);
    return netdirect_uiGen;
}

extern "C" int NetDirect_Ui_BrowserCount(void)
{
    return netdirect_browserCount;
}

extern "C" const NetDirectIndexEntry *NetDirect_Ui_BrowserEntry(int index)
{
    return index >= 0 && index < netdirect_browserCount ? &netdirect_browser[index] : (const NetDirectIndexEntry *)0;
}

extern "C" void NetDirect_Ui_JoinText(char *out, int size)
{
    I_strncpyz(out, netdirect_uiJoin, size);
}

extern "C" void NetDirect_Ui_ClearJoinText(void)
{
    netdirect_uiJoin[0] = '\0';
}

// The browser's main-menu hook (pc_index_browser.lua), once per run: the joinserver line a mod switch
// restarted the game for (<install>\unc_rejoin.txt, NetDirect_ModGateRestart), or "".
extern "C" void NetDirect_Ui_Rejoin(char *out, int size)
{
    static bool s_taken;
    char path[300];
    char text[64];
    char words[4][8];
    int n = 0;
    int len;
    int i;

    out[0] = '\0';
    if (s_taken) {
        return;
    }
    s_taken = true;
    Com_sprintf(path, (int)sizeof(path), (char *)"%s\\unc_rejoin.txt", Sys_DefaultInstallPath());
    if (!NetDirectMod_TakeRejoin(path, text, (int)sizeof(text))) {
        return;
    }
    // "<server id> <relay|direct> <modok|auto> [<PIN>]"
    for (i = 0; text[i] != '\0' && n < 4;) {
        for (; text[i] == ' '; ++i) {
        }
        for (len = 0; text[i] != '\0' && text[i] != ' '; ++i) {
            if (len < 7) {
                words[n][len++] = text[i];
            }
        }
        words[n][len] = '\0';
        if (len > 0) {
            ++n;
        }
    }
    if (n < 3 || strlen((uchar *)words[0]) != 6 || (I_strcmp(words[2], (char *)"modok") != 0 && I_strcmp(words[2], (char *)"auto") != 0)) {
        return;
    }
    if (n == 4) {
        for (len = 0; words[3][len] >= '0' && words[3][len] <= '9'; ++len) {
        }
        if (len != 4 || words[3][4] != '\0') {
            words[3][0] = '\0';
        }
    } else {
        words[3][0] = '\0';
    }
    Com_sprintf(out, size, (char *)"joinserver %s%s %s%s%s", words[0], I_strcmp(words[1], (char *)"relay") == 0 ? " relay" : "",
                words[2], words[3][0] != '\0' ? " " : "", words[3]);
    Com_Printf(0, (char *)"[index] back after the mod switch: joinserver %s%s %s%s\n", words[0],
               I_strcmp(words[1], (char *)"relay") == 0 ? " relay" : "", words[2], words[3][0] != '\0' ? " (with the lobby's PIN)" : "");
}

// The ONLINE lobby's RECENT: this mode's index-th recent server (0 = the newest), from unc_recent.txt.
// 0 when there is none.
extern "C" int NetDirect_Ui_Recent(int index, char *id, int idSize, char *hostname, int hostnameSize, char *gametype,
                                   int gametypeSize, char *mapname, int mapnameSize)
{
    int i;

    NetDirect_RecentLoad();
    for (i = 0; i < netdirect_recentCount; ++i) {
        if (I_strcmp(netdirect_recent[i].mode, (char *)NETDIRECT_GAME_MODE) != 0 || index-- != 0) {
            continue;
        }
        I_strncpyz(id, netdirect_recent[i].id, idSize);
        I_strncpyz(hostname, netdirect_recent[i].hostname, hostnameSize);
        I_strncpyz(gametype, netdirect_recent[i].gametype, gametypeSize);
        I_strncpyz(mapname, netdirect_recent[i].mapname, mapnameSize);
        return 1;
    }
    return 0;
}

extern "C" int NetDirect_Ui_BrowserTotal(void)
{
    return netdirect_browserTotal;
}

// The CONNECTING window: 1 while a join is on its way (NetDirect_JoinBusy); its CANCEL stops it.
extern "C" int NetDirect_Ui_JoinBusy(void)
{
    return NetDirect_JoinBusy() ? 1 : 0;
}

extern "C" void NetDirect_Ui_CancelJoin(void)
{
    NetDirect_CancelJoin();
}

// The ONLINE screen's head count, polled by the screen: asks UNC every NETDIRECT_ONLINE_ASK_MS and
// answers with the last numbers it sent (players online, listed lobbies). 0 = none yet.
#define NETDIRECT_ONLINE_ASK_MS 15000
extern "C" int NetDirect_Ui_Online(int *online, int *lobbies)
{
    static LONG s_lastAsk;
    const char *address = NetDirect_IndexAddress();
    LONG now = (LONG)timeGetTime();

    *online = 0;
    *lobbies = 0;
    if (address[0] == '\0') {
        return 0;
    }
    if (s_lastAsk == 0 || now - s_lastAsk >= NETDIRECT_ONLINE_ASK_MS) {
        s_lastAsk = now | 1;
        if (NetDirect_Open() != 0) {
            NetDirectIndex_SetAddress(address);
            NetDirectIndex_RequestCount();
        }
    }
    NetDirectIndex_ClientFrame();
    return NetDirectIndex_GetCount(online, lobbies);
}

// The ONLINE button's first press (pc_index_browser.lua, T6Index.UncProbe): UNC must answer before
// the ONLINE lobby opens. restart 1 starts a probe (a head count request); then 0 while it waits,
// 1 once the indexer answered, -1 with why when it did not after NETDIRECT_PROBE_TRIES requests (the
// first can spend its time resolving the address).
#define NETDIRECT_PROBE_TRIES 3
extern "C" int NetDirect_Ui_UncProbe(int restart, char *why, int size)
{
    static int s_tries;
    const char *address = NetDirect_IndexAddress();

    why[0] = '\0';
    if (address[0] == '\0') {
        I_strncpyz(why, (char *)"No UNC server is set (net_index).", size);
        return -1;
    }
    if (restart) s_tries = 0;
    if (s_tries == 0 || (NetDirectIndex_CountState() == NETDIRECT_INDEX_FAILED && s_tries < NETDIRECT_PROBE_TRIES)) {
        if (NetDirect_Open() == 0) {
            I_strncpyz(why, (char *)"The network is unavailable.", size);
            return -1;
        }
        NetDirectIndex_SetAddress(address);
        NetDirectIndex_RequestCount();
        ++s_tries;
    }
    NetDirectIndex_ClientFrame();
    switch (NetDirectIndex_CountState()) {
    case NETDIRECT_INDEX_DONE:
        return 1;
    case NETDIRECT_INDEX_FAILED: {
        char addrError[96];
        NetDirectIndex_GetAddressError(addrError, (int)sizeof(addrError));
        Com_sprintf(why, size, (char *)"The UNC server %s did not answer%s%s.", address,
                    addrError[0] != '\0' ? ": " : "", addrError);
        return -1;
    }
    default:
        return 0;
    }
}

// A private lobby's PIN the browser should ask the player for: its server id and why ("locked": none
// given yet, "badpin": a wrong one), once per refusal. 0 = nothing to ask.
extern "C" int NetDirect_Ui_PinAsk(char *id, int idSize, char *code, int codeSize)
{
    if (!netdirect_pinAsk.pending) {
        return 0;
    }
    netdirect_pinAsk.pending = false;
    I_strncpyz(id, netdirect_pinAsk.id, idSize);
    I_strncpyz(code, netdirect_pinAsk.code, codeSize);
    return 1;
}

// The lobby the menus show, for its UNC LOBBY title and settings (pc_index_browser.lua): 1 this game
// hosts a lobby the indexer lists (HOST SERVER LOBBY, or net_index_publish), 2 it joined one through
// the SERVER BROWSER, 0 neither (System Link, unchanged). name: what the list calls this game's lobby;
// custom: net_index_name ("" = the default); pin: the PIN it lists with ("" = public).
extern "C" int NetDirect_Ui_Lobby(char *name, int nameSize, char *custom, int customSize, char *pin, int pinSize)
{
    UNC_MigrationListing listing;
    if (NetDirect_ListingOverride(listing)) {
        NetDirect_IndexValue(name, nameSize, listing.name);
        NetDirect_IndexValue(custom, customSize, listing.name);
        I_strncpyz(pin, listing.pin, pinSize);
        return listing.advertised && NetDirect_IndexAddress()[0] ? 1 : 0;
    }
    NetDirect_LobbyName(name, nameSize);
    NetDirect_IndexValue(custom, customSize, netdirect_indexName != (dvar_t *)0 ? Dvar_GetString(netdirect_indexName) : "");
    I_strncpyz(pin, (char *)NetDirect_IndexPin(), pinSize);
    if (NetDirect_IndexAddress()[0] == '\0') {
        return 0;
    }
    if (netdirect_indexMenuHost != (dvar_t *)0 && Dvar_GetBool(netdirect_indexMenuHost)) {
        return 1;
    }
    if (netdirect_indexPublish != (dvar_t *)0 && Dvar_GetBool(netdirect_indexPublish) &&
        (NetDirect_HostingLobby() || NetDirect_ServerRunning())) {
        return 1;
    }
    return netdirect_indexServer[0] != '\0' && g_lobbyData.areWeHost == 0 ? 2 : 0;
}

// The UNC LOBBY settings: the lobby's name (net_index_name, and sv_hostname, the name the game itself
// shows; "" = the default, "<name>'s lobby") and its PIN ("" = public; anything but 4 digits is
// refused). A null pointer leaves that one as it is. 0 = the PIN was refused.
extern "C" int NetDirect_Ui_SetLobby(const char *name, const char *pin)
{
    char clean[32];          // 31 characters, as the name field takes
    int start = 0;
    int end;
    int i;

    {
        NetDirectListingGuard guard;
        if (netdirect_listingOverride) {
            if (!netdirect_migratedListing.advertised) return 0;
            auto updated = netdirect_migratedListing;
            if (pin) {
                if (strlen((uchar *)pin) >= sizeof(updated.pin)) return 0;
                I_strncpyz(updated.pin, (char *)pin, sizeof(updated.pin));
            }
            if (name) {
                NetDirect_IndexValue(updated.name, sizeof(updated.name), name);
                if (!updated.name[0]) NetDirect_IndexValue(updated.name, sizeof(updated.name), NetDirect_PlayerName());
            }
            if (!UNC_MigrationListingCodec::IsValid(updated)) return 0;
            netdirect_migratedListing = updated;
            ++netdirect_listingRevision;
            return 1;
        }
    }
    if (name != (const char *)0 && netdirect_indexName != (dvar_t *)0) {
        NetDirect_IndexValue(clean, (int)sizeof(clean), name);
        for (end = 0; clean[end] != '\0'; ++end) {
        }
        for (; start < end && clean[start] == ' '; ++start) {
        }
        for (; end > start && clean[end - 1] == ' '; --end) {
        }
        clean[end] = '\0';
        Dvar_SetStringFromSource(netdirect_indexName, clean + start);
        if (sv_hostname != (dvar_t *)0) {
            Dvar_SetStringFromSource(sv_hostname, clean[start] != '\0' ? clean + start : (char *)NetDirect_PlayerName());
        }
        Com_Printf(0, (char *)"[index] lobby name: %s\n", clean[start] != '\0' ? clean + start : "the default (<name>'s lobby)");
    }
    if (pin != (const char *)0 && netdirect_indexPin != (dvar_t *)0) {
        for (i = 0; pin[i] >= '0' && pin[i] <= '9'; ++i) {
        }
        if (pin[0] != '\0' && (i != 4 || pin[4] != '\0')) {
            return 0;
        }
        Dvar_SetStringFromSource(netdirect_indexPin, (char *)pin);
        Com_Printf(0, (char *)"[index] the lobby is %s\n", pin[0] != '\0' ? "private: players need its PIN" : "public");
    }
    return 1;
}

static void NetDirect_AddCommand(cmd_function_s *cmd, const char *name, void (__cdecl *function)(void))
{
    if (Cmd_FindCommand((char *)name) != (cmd_function_s *)0) {
        return;
    }
    cmd->name = (char *)name;
    cmd->function = (_func___cdecl_void *)function;
    cmd->next = cmd_functions;
    cmd_functions = cmd;
}

// Called from CL_ComInit next to Content_RegisterCommands (client_com_init.cpp).
extern "C" void NetDirect_RegisterCommands(void)
{
    cmd_function_s *existing;

    netdirect_enabled = _Dvar_RegisterBool((char *)"net_direct", true, 1,
                                           (char *)"Direct UDP connections without Demonware (connect / hosting)");
    netdirect_filter = _Dvar_RegisterBool((char *)"net_direct_filter", true, 0,
                                          (char *)"Rate limit and command filter for packets from direct addresses");
    netdirect_stun = _Dvar_RegisterBool((char *)"net_stun", true, 1,
                                        (char *)"When hosting, ask public STUN servers for this game's internet address");
    netdirect_upnp = _Dvar_RegisterBool((char *)"net_upnp", true, 1,
                                        (char *)"When hosting, ask the router (UPnP) to forward the game port");
    netdirect_dht = _Dvar_RegisterBool((char *)"net_dht", true, 1,
                                       (char *)"Use the BitTorrent DHT to ask a host to open the way (join requests)");
    // Plutonium's dvar (games over plain UDP, no Demonware), which mod menus read:
    // Zombies Declassified's privategamelobby_project.lua reads Dvar.com_useRawUDP:get(), and a
    // missing dvar is a LUI error (UI error, game closed). This client is always raw UDP.
    _Dvar_RegisterBool((char *)"com_useRawUDP", true, 0,
                       (char *)"Plutonium compatibility: games use plain UDP, not Demonware (always true here)");
#ifdef T6_NX
    netdirect_lanOnly = _Dvar_RegisterBool((char *)"net_lan_only",false,0,
                                          (char *)"System Link: local network only, without UNC");
#endif
    netdirect_index = _Dvar_RegisterString((char *)"net_index", (char *)NETDIRECT_INDEX_DEFAULT_HOST, 1,
                                           (char *)"Server indexer, host[:port] (servers, joinserver, net_index_publish); "
                                                   "default: the public UNC server, \"\" = off");
    netdirect_indexPublish = _Dvar_RegisterBool((char *)"net_index_publish", false, 0,
                                                (char *)"List this game's lobby on the server indexer while it hosts one");
    netdirect_indexName = _Dvar_RegisterString((char *)"net_index_name", (char *)"", 1,
                                               (char *)"This lobby's name on the server list (empty: sv_hostname, or <name>'s lobby)");
    netdirect_indexPin = _Dvar_RegisterString((char *)"net_index_pin", (char *)"", 1,
                                              (char *)"A private Server Lobby: the 4-digit PIN players need to join it (empty: public)");
    netdirect_indexShowIp = _Dvar_RegisterBool((char *)"net_index_showip", false, 1,
                                               (char *)"Let the server list show this host's address (dedicated servers)");
    netdirect_matchmakingPlaylist = _Dvar_RegisterString((char *)"net_matchmaking_playlist", (char *)"", 0,
        (char *)"UNC matchmaking playlist for this session; empty for browser-hosted games");
    _Dvar_RegisterBool((char *)"tu7_usePCmatchmaking", false, 0,
        (char *)"Retail PC matchmaking service UI; UNC uses the stock party lobby instead");
    netdirect_indexMenuHost = _Dvar_RegisterBool((char *)"net_index_menuhost", false, 0,
                                                 (char *)"Set by the SERVER BROWSER's HOST SERVER LOBBY: list that lobby while it is hosted");
    // NOT RETAIL (2026-12-12): o popup FIND MATCH do Zombies liga esta marca enquanto procura e
    // entra num lobby. Fora dela o lobby local pode iniciar a partida normalmente.
    _Dvar_RegisterBool((char *)"ui_unc_zm_search", false, 0,
                       (char *)"Zombies FIND MATCH is searching or joining: hold the local lobby start");
    netdirect_indexUid = _Dvar_RegisterString((char *)"net_index_uid", (char *)"", 1,
                                              (char *)"This install's random player id for the server indexer (bans, player counts)");
    netdirect_indexPlatform = _Dvar_RegisterString((char *)"net_index_platform", (char *)NETDIRECT_PLATFORM, 0,
                                                   (char *)"The device reported to the server indexer: pc, switch, android, wiiu, ...");
    netdirect_indexPresence = _Dvar_RegisterBool((char *)"net_index_presence", true, 1,
                                                 (char *)"Tell the server indexer this game is online (its player counts and admin page)");
    netdirect_wwwBaseUrl = _Dvar_RegisterString((char *)"sv_wwwBaseURL", (char *)"", 1,
                                                 (char *)"Hosting a mod: the http:// web folder holding a copy of this game's mods "
                                                         "folder, where players without the mod download it (FastDL)");
    if (Dvar_GetString(netdirect_indexUid)[0] == '\0') {
        char uid[20];
        NetDirectIndex_MakeUid(uid, (int)sizeof(uid));
        Dvar_SetStringFromSource(netdirect_indexUid, uid);
    }
    NetDirect_AddCommand(&netdirect_serversCmd, "servers", NetDirect_Servers_f);
    NetDirect_AddCommand(&netdirect_serversPollCmd, NETDIRECT_SERVERS_CMD, NetDirect_ServersPoll_f);
    NetDirect_AddCommand(&netdirect_joinServerCmd, "joinserver", NetDirect_JoinServer_f);
    NetDirect_AddCommand(&netdirect_joinServerPollCmd, NETDIRECT_JOINSERVER_CMD, NetDirect_JoinServerPoll_f);
    NetDirect_AddCommand(&netdirect_indexStatusCmd, "indexstatus", NetDirect_IndexStatus_f);
    NetDirect_AddCommand(&netdirect_modPollCmd, NETDIRECT_MOD_CMD, NetDirect_ModPoll_f);
    g_netDirectRecv_NotRetail = NetDirect_RecvHook;
    g_netDirectSend_NotRetail = NetDirect_SendHook;
    g_netDirectPartyConnect_NotRetail = NetDirect_PartyConnect;
    g_netDirectDisconnect_NotRetail = NetDirect_MatchDisconnect;
    g_uncNetHostVersion_NotRetail = UNC_NetHostVersionForChecks;   // ANDROIDHOST-20261217: Android = this build
    g_uncNetHostModded_NotRetail = NetDirectIndex_GetJoinModded;   // MODDED-XP: the lobby index's mod flag
    g_uncHostPrivateLobby_NotRetail = NetDirect_HostNoProgression;   // PRIVATEXP / LOBBYUNLOCK: no progression
    g_uncLobbyUnlockAllHost_NotRetail = NetDirect_LobbyUnlockAllHost;   // LOBBYUNLOCK: the host's member flag
    g_t6StatusTake_NotRetail = NetDirect_TakeStatus;   // PINGSTATUS: the host's status answer for the scoreboard
    if (Cmd_FindCommand((char *)NETDIRECT_JOIN_CMD) == (cmd_function_s *)0) {
        netdirect_joinPollCmd.name = (char *)NETDIRECT_JOIN_CMD;
        netdirect_joinPollCmd.function = (_func___cdecl_void *)NetDirect_JoinPoll_f;
        netdirect_joinPollCmd.next = cmd_functions;
        cmd_functions = &netdirect_joinPollCmd;
    }
    if (Cmd_FindCommand((char *)"join") == (cmd_function_s *)0) {
        netdirect_joinCmd.name = (char *)"join";
        netdirect_joinCmd.function = (_func___cdecl_void *)NetDirect_Join_f;
        netdirect_joinCmd.next = cmd_functions;
        cmd_functions = &netdirect_joinCmd;
    }

    if (Cmd_FindCommand((char *)NETDIRECT_QUERY_CMD) == (cmd_function_s *)0) {
        netdirect_queryCmd.name = (char *)NETDIRECT_QUERY_CMD;
        netdirect_queryCmd.function = (_func___cdecl_void *)NetDirect_Query_f;
        netdirect_queryCmd.next = cmd_functions;
        cmd_functions = &netdirect_queryCmd;
    }
    if (Cmd_FindCommand((char *)NETDIRECT_LAN_CMD) == (cmd_function_s *)0) {
        netdirect_lanPollCmd.name = (char *)NETDIRECT_LAN_CMD;
        netdirect_lanPollCmd.function = (_func___cdecl_void *)NetDirect_LanPoll_f;
        netdirect_lanPollCmd.next = cmd_functions;
        cmd_functions = &netdirect_lanPollCmd;
    }
    if (Cmd_FindCommand((char *)"lan") == (cmd_function_s *)0) {
        netdirect_lanCmd.name = (char *)"lan";
        netdirect_lanCmd.function = (_func___cdecl_void *)NetDirect_Lan_f;
        netdirect_lanCmd.next = cmd_functions;
        cmd_functions = &netdirect_lanCmd;
    }
    if (Cmd_FindCommand((char *)NETDIRECT_INVITE_CMD) == (cmd_function_s *)0) {
        netdirect_invitePollCmd.name = (char *)NETDIRECT_INVITE_CMD;
        netdirect_invitePollCmd.function = (_func___cdecl_void *)NetDirect_InvitePoll_f;
        netdirect_invitePollCmd.next = cmd_functions;
        cmd_functions = &netdirect_invitePollCmd;
    }
    if (Cmd_FindCommand((char *)"invite") == (cmd_function_s *)0) {
        netdirect_inviteCmd.name = (char *)"invite";
        netdirect_inviteCmd.function = (_func___cdecl_void *)NetDirect_Invite_f;
        netdirect_inviteCmd.next = cmd_functions;
        cmd_functions = &netdirect_inviteCmd;
    }
    if (Cmd_FindCommand((char *)"hudelems") == (cmd_function_s *)0) {   // HUDELEMS-20261216
        netdirect_hudElemsCmd.name = (char *)"hudelems";
        netdirect_hudElemsCmd.function = (_func___cdecl_void *)NetDirect_HudElems_f;
        netdirect_hudElemsCmd.next = cmd_functions;
        cmd_functions = &netdirect_hudElemsCmd;
    }
    if (Cmd_FindCommand((char *)"punch") == (cmd_function_s *)0) {
        netdirect_punchCmd.name = (char *)"punch";
        netdirect_punchCmd.function = (_func___cdecl_void *)NetDirect_Punch_f;
        netdirect_punchCmd.next = cmd_functions;
        cmd_functions = &netdirect_punchCmd;
    }
    if (Cmd_FindCommand((char *)NETDIRECT_FIREWALL_CMD) == (cmd_function_s *)0) {
        netdirect_firewallPollCmd.name = (char *)NETDIRECT_FIREWALL_CMD;
        netdirect_firewallPollCmd.function = (_func___cdecl_void *)NetDirect_FirewallPoll_f;
        netdirect_firewallPollCmd.next = cmd_functions;
        cmd_functions = &netdirect_firewallPollCmd;
    }
    if (Cmd_FindCommand((char *)"firewall") == (cmd_function_s *)0) {
        netdirect_firewallCmd.name = (char *)"firewall";
        netdirect_firewallCmd.function = (_func___cdecl_void *)NetDirect_Firewall_f;
        netdirect_firewallCmd.next = cmd_functions;
        cmd_functions = &netdirect_firewallCmd;
    }
    if (Cmd_FindCommand((char *)NETDIRECT_DHTTEST_CMD) == (cmd_function_s *)0) {
        netdirect_dhtTestPollCmd.name = (char *)NETDIRECT_DHTTEST_CMD;
        netdirect_dhtTestPollCmd.function = (_func___cdecl_void *)NetDirect_DhtTestPoll_f;
        netdirect_dhtTestPollCmd.next = cmd_functions;
        cmd_functions = &netdirect_dhtTestPollCmd;
    }
    if (Cmd_FindCommand((char *)"dhttest") == (cmd_function_s *)0) {
        netdirect_dhtTestCmd.name = (char *)"dhttest";
        netdirect_dhtTestCmd.function = (_func___cdecl_void *)NetDirect_DhtTest_f;
        netdirect_dhtTestCmd.next = cmd_functions;
        cmd_functions = &netdirect_dhtTestCmd;
    }
    existing = Cmd_FindCommand((char *)"disconnect");
    if (existing == (cmd_function_s *)0) {
        netdirect_disconnectCmd.name = (char *)"disconnect";
        netdirect_disconnectCmd.function = (_func___cdecl_void *)NetDirect_Disconnect_f;
        netdirect_disconnectCmd.next = cmd_functions;
        cmd_functions = &netdirect_disconnectCmd;
    } else if (existing->function != (_func___cdecl_void *)NetDirect_Disconnect_f) {
        netdirect_originalDisconnect = (void (__cdecl *)(void))existing->function;
        existing->function = (_func___cdecl_void *)NetDirect_Disconnect_f;
    }
    existing = Cmd_FindCommand((char *)"connect");
    if (existing != (cmd_function_s *)0) {
        existing->function = (_func___cdecl_void *)NetDirect_Connect_f;
        return;
    }
    netdirect_connectCmd.name = (char *)"connect";
    netdirect_connectCmd.function = (_func___cdecl_void *)NetDirect_Connect_f;
    netdirect_connectCmd.next = cmd_functions;
    cmd_functions = &netdirect_connectCmd;
}

#endif
