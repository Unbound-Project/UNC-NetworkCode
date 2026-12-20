// Direct-only RTT probes for UNC matchmaking. The game thread publishes a bounded
// roster. Socket readers only use the published endpoints and outstanding tokens.
#include "unc_migration_rating.h"
extern volatile LONG g_uncDirectHostRating;
namespace {
struct MigrationProbePeer {
    bool registered;
    ulong64 xuid;
    uint ip;
    ushort port;
    uint outstanding, sent, observed, replied;
    int ping;
};
MigrationProbePeer migrationPeers[18];
bdSecurityID migrationSession;
int migrationSelf = -1;
uint migrationSequence, migrationNextFrame;
volatile LONG migrationProbeLock;
struct MigrationProbeGuard {
    MigrationProbeGuard() {
        while (InterlockedCompareExchange((LONG *)&migrationProbeLock, 1, 0)) Sleep(0);
    }
    ~MigrationProbeGuard() { InterlockedExchange((LONG *)&migrationProbeLock, 0); }
};
bool sameMigrationSession(const uchar *id) {
    for (unsigned i = 0; i < sizeof(migrationSession.ab); ++i)
        if (id[i] != migrationSession.ab[i]) return false;
    return true;
}
// UMR1, eight-byte session ID, sender slot, recipient slot, type, four-byte LE token.
void sendMigrationProbe(const MigrationProbePeer &peer, int from, int to, bool ack, uint token) {
    uchar packet[19] = {'U','M','R','1'};
    memcpy(packet + 4, migrationSession.ab, 8);
    packet[12] = (uchar)from;
    packet[13] = (uchar)to;
    packet[14] = ack ? 1 : 0;
    for (int i = 0; i < 4; ++i) packet[15+i] = (uchar)(token >> (8*i));
    NetDirectSock_Send(peer.ip, htons(peer.port), packet, sizeof(packet));
}
bool takeMigrationProbe(uint ip, ushort networkPort, const uchar *data, int length) {
    if (length < 4 || data[0]!='U' || data[1]!='M' || data[2]!='R' || data[3]!='1') return false;
    if (length != 19 || data[12] >= 18 || data[13] >= 18 || data[14] > 1) return true;
    MigrationProbeGuard lock;
    if (data[13] != migrationSelf || data[12] == migrationSelf || !sameMigrationSession(data + 4)) return true;
    MigrationProbePeer &peer = migrationPeers[data[12]];
    if (!peer.registered || !peer.port || peer.ip != ip || peer.port != ntohs(networkPort)) return true;
    uint token = 0;
    for (int i = 0; i < 4; ++i) token |= (uint)data[15+i] << (8*i);
    if (!token) return true;
    const uint now = timeGetTime();
    if (!data[14]) {
        if (!peer.replied || now - peer.replied >= 1000) {
            peer.replied = now;
            sendMigrationProbe(peer, migrationSelf, data[12], true, token);
        }
    } else if (token == peer.outstanding) {
        peer.outstanding = 0;
        uint rtt = now - peer.sent;
        if (rtt <= 5000) {
            if (!rtt) rtt = 1;
            peer.ping = peer.ping && now - peer.observed <= 30000 ? (peer.ping * 3 + (int)rtt + 2)/4 : (int)rtt;
            peer.observed = now;
        }
    }
    return true;
}
}
extern "C" void UNC_MigrationProbeFrame(PartyData_s *party, int controller) {
    if (party != &g_lobbyData || controller != 0) return;
    uint now = timeGetTime();
    if (migrationNextFrame && (int)(now - migrationNextFrame) < 0) return;
    migrationNextFrame = now + 1000;
    SessionData *s = party->session;
    const bool eligible = party->inParty && !party->currentHost.isDedicated && s && NetDirectSock_Port() &&
        // ANDROIDHOST-20261217: every UNC lobby, as the Android build (SoldadoGhost-fixes r205) does; ToeKnee's
        // patch probed only Zombies UNC lobbies, so a PC peer never answered an Android peer's probes in an MP
        // lobby and the two rated the lobby's best host on different scales.
        (CL_Matchmaking_IsActive() || NetDirect_UncLobby());
    int self = -1;
    if (eligible && s_winUserData[0].xuid)
        self = (int)Session_FindRegisteredUser(s, s_winUserData[0].xuid);
    MigrationProbeGuard lock;
    if ((unsigned)self >= 18 || !sameMigrationSession(s->dyn.sessionInfo.sessionID.ab) || self != migrationSelf)
        memset((uchar *)migrationPeers, 0, sizeof(migrationPeers));
    migrationSelf = self;
    if ((unsigned)self >= 18) {
        InterlockedExchange((LONG *)&g_uncDirectHostRating, eligible ? 0 : -1);
        return;
    }
    migrationSession = s->dyn.sessionInfo.sessionID;
    bool complete = true;
    for (int i = 0; i < 18; ++i) {
        MigrationProbePeer &p = migrationPeers[i];
        const ClientInfo &member = s->dyn.users[i];
        netadr_t addr = i == party->currentHost.hostNum ? party->currentHost.addr : member.addr;
        bool direct = NET_IsDirectAdr_NotRetail(&addr) && !UNCVoice_IsRelay(addr.field0_0x0.inaddr, addr.port);
        // Refuse to rate a partial roster, including players whose address was omitted.
        if (party->partyMembers[i].status >= 3 && (!member.registered || !member.xuid)) complete = false;
        if (!member.registered || !member.xuid) { p = MigrationProbePeer{}; continue; }
        uint ip = direct ? addr.field0_0x0.inaddr : 0;
        ushort port = direct ? addr.port : 0;
        if (p.xuid != member.xuid || p.ip != ip || p.port != port) {
            p = MigrationProbePeer{};
            p.xuid = member.xuid; p.ip = ip; p.port = port;
        }
        p.registered = true;
        if (i == self) continue;
        if (!port || !ip) { complete = false; continue; }
        if (now - p.observed > 30000) p.ping = 0;
        if (!p.sent || now - p.sent >= 10000) {
            p.sent = now;
            if (!++migrationSequence) ++migrationSequence;
            p.outstanding = migrationSequence;
            sendMigrationProbe(p, self, i, false, p.outstanding);
        }
    }
    int ping = complete ? UNC_MeanPeerRTT(migrationPeers, migrationPeers, 18, self) : -1;
    InterlockedExchange((LONG *)&g_uncDirectHostRating, ping < 0 ? 0 : 65535 - ping);
}
