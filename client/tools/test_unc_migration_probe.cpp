// Exercise the production packet handler with in-memory datagrams and a controlled clock.
#include <windows.h>
#include <cassert>
#include <cstring>
typedef unsigned char uchar;
typedef unsigned short ushort;
typedef unsigned int uint;
typedef unsigned long long ulong64;
struct bdSecurityID { uchar ab[8]; };
struct netadr_t { struct { uint inaddr; } field0_0x0; ushort port; };
struct ClientInfo { bool registered; ulong64 xuid; netadr_t addr; };
struct SessionData { struct { ClientInfo users[18]; struct { bdSecurityID sessionID; } sessionInfo; } dyn; };
struct PartyData_s {
    SessionData *session;
    bool inParty;
    struct { bool isDedicated; int hostNum; netadr_t addr; } currentHost;
    struct { int status; } partyMembers[18];
} g_lobbyData;
struct { ulong64 xuid; } s_winUserData[1];
volatile LONG g_uncDirectHostRating = -1;
static uint nowMs = 1000;
static bool relay = false;
static uchar capture[19];
static int sent = 0;
#define timeGetTime() nowMs
static bool matchmaking = true, uncLobby = true;
static const char *NETDIRECT_GAME_MODE = "mp";
static bool CL_Matchmaking_IsActive() { return matchmaking; }
static bool NetDirect_UncLobby() { return uncLobby; }
static ushort NetDirectSock_Port() { return 4976; }
static int Session_FindRegisteredUser(SessionData *, ulong64) { return 0; }
static bool NET_IsDirectAdr_NotRetail(netadr_t *addr) { return addr->port != 0; }
static bool UNCVoice_IsRelay(uint, ushort) { return relay; }
static void NetDirectSock_Send(uint, ushort, const uchar *data, int length) {
    assert(length == sizeof(capture));
    memcpy(capture, data, sizeof(capture));
    ++sent;
}
#include "../Game/Client/Executable/modules/net_direct_pc/net_direct_migration_probe.inc"
int main() {
    SessionData s = {};
    g_lobbyData.session = &s;
    g_lobbyData.inParty = true;
    s_winUserData[0].xuid = 101;
    s.dyn.users[0] = { true, 101, {{1}, 4976} };
    s.dyn.users[1] = { true, 102, {{2}, 4977} };
    g_lobbyData.currentHost.addr = s.dyn.users[0].addr;
    s.dyn.sessionInfo.sessionID.ab[0] = 77;
    UNC_MigrationProbeFrame(&g_lobbyData, 0);
    assert(sent == 1 && g_uncDirectHostRating == 0);
    uchar ack[19];
    memcpy(ack, capture, sizeof(ack));
    ack[12] = 1; ack[13] = 0; ack[14] = 1;
    nowMs += 25;
    assert(takeMigrationProbe(3, htons(4977), ack, sizeof(ack)));
    assert(migrationPeers[1].ping == 0);
    ++ack[15];
    takeMigrationProbe(2, htons(4977), ack, sizeof(ack));
    assert(migrationPeers[1].ping == 0);
    --ack[15];
    takeMigrationProbe(2, htons(4977), ack, sizeof(ack));
    nowMs += 1100;
    UNC_MigrationProbeFrame(&g_lobbyData, 0);
    assert(g_uncDirectHostRating == 65535 - 25);
    relay = true;
    nowMs += 1100;
    UNC_MigrationProbeFrame(&g_lobbyData, 0);
    assert(g_uncDirectHostRating == 0 && sent == 1);
    g_lobbyData.inParty = false;
    nowMs += 1100;
    UNC_MigrationProbeFrame(&g_lobbyData, 0);
    assert(g_uncDirectHostRating == -1);
    g_lobbyData.inParty = true;
    matchmaking = false;
    nowMs += 1100;
    UNC_MigrationProbeFrame(&g_lobbyData, 0);
    assert(g_uncDirectHostRating == 0); // Ordinary UNC MP also probes for a host.
    NETDIRECT_GAME_MODE = "zm";
    nowMs += 1100;
    UNC_MigrationProbeFrame(&g_lobbyData, 0);
    assert(g_uncDirectHostRating == 0);
    uncLobby = false;
    nowMs += 1100;
    UNC_MigrationProbeFrame(&g_lobbyData, 0);
    assert(g_uncDirectHostRating == -1);
}
