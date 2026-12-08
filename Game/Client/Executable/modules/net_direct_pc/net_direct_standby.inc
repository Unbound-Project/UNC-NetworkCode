// Native checkpoints stay on loopback. LAN test followers exchange control
// packets authenticated under the active roster and its source endpoints.
#include "unc_direct_migration.h"
#include "migration_checkpoint_validation.h"
#include "unc_migration_listing.h"

void NetDirectMod_Hmac16(const unsigned char *, const void *, unsigned, unsigned char *);
bool SV_UNCMigrationDonorFenced();
static bool NetDirect_IsWiiUPeer(unsigned int, unsigned short);
static bool TakeStandbyBootstrap(uint ip, ushort networkPort, const uchar *data, int length);

namespace {
constexpr unsigned StandbySlots = 18;
constexpr unsigned StandbyMask = (1u << StandbySlots) - 1;
constexpr unsigned ChunkBytes = 1024;
constexpr unsigned MaxCheckpoint = sizeof(g_migrationBuffer) + sizeof(SaveHeader);
// Family 1, little-endian native save, layout revision 1. The signature is
// CRC-32 of the nine little-endian Windows layout sizes in the shared vectors.
constexpr uchar WindowsPrefix[] = {'U','N','C','F',1,1,1,0,0x03,0x50,0xad,0xf0,0,0,0,0};
constexpr unsigned MaxTransportCheckpoint = MaxCheckpoint + sizeof(WindowsPrefix);
constexpr unsigned MaxChunks = (MaxTransportCheckpoint + ChunkBytes - 1) / ChunkBytes;
constexpr unsigned ControlInterval = 500;
constexpr unsigned AliveWindow = 5500;
constexpr unsigned CheckpointAge = 30000;
constexpr unsigned CaptureInterval = 5000;
constexpr unsigned ElectionWindow = 45000;
constexpr unsigned ClaimWindow = 10000;
constexpr unsigned DiscoveryWarmup = 20000;
constexpr unsigned DiscoveryDeadline = 25000;
constexpr unsigned LoopbackIp = 0x0100007fu;
enum StandbyHandoff { StandbyExit, StandbyManual, StandbyQuality };
enum StandbyOp : uchar {
    StandbyHello, StandbyChunk, StandbyAck, StandbyOffer, StandbyVote, StandbyReady,
    StandbyEcho, StandbyRetire, StandbyReach, StandbyClaim,
    // Loopback-only transport for the Windows plan. Wii U uses reliable game commands.
    StandbyPlan, StandbyPlanAck, StandbyCommit
};

#pragma pack(push, 1)
struct StandbyPacket {
    uchar magic[4];
    uchar session[8];
    uchar sender, recipient, op, candidate;
    unsigned serial, mask, total, offset;
    ulong64 xuid, candidateXuid;
};
#pragma pack(pop)
static_assert(sizeof(StandbyPacket) == 48, "UMS1 header size");

struct StandbyPeer {
    netadr_t address;
    ulong64 xuid;
    unsigned seen;
    unsigned received, checkpointAt;
    unsigned score, sentPing, pingAt, rttAt, rtt;
    unsigned pendingEcho, echoAt;
    unsigned lanIp, reachAt, reachMask, probeToken, probeSent, probeSeen, probeReplied, commitSequence;
    uchar role, family, token[16];
    int vote;
    unsigned voteMask;
};

struct StandbyRun {
    XSESSION_INFO session;
    UNC_MigrationListing listing;
    StandbyPeer peers[StandbySlots];
    int self, host, offered, vote, readyCandidate, qualityCandidate;
    unsigned participants, frozen, nextControl, nextChunks, nextCapture, rosterAt, rosterSerial;
    unsigned testEchoDelay;
    unsigned lastHost, lastComplete, electionSince, loggedSerial, loggedPublishSerial, qualitySince;
    unsigned publishSerial, publishSize, publishCursor, publishPeer, publishedAt, activeSerial, activeSize;
    unsigned inputSerial, inputSize, inputCount, inputBuffer;
    unsigned activeBuffer;
    unsigned candidates, electionEpoch, planAcks, claimAt, nextReach, nextProbe;
    unsigned bootstrapSent, planSent, commitSent;
    int first;
    bool lan, proposed, committed, claim;
    bool enabled, decision, ready, offer, stable, plannedQuality, loggedRoster, loggedBootstrap;
};
StandbyRun standby;
StandbyRun retiringStandby;
unsigned retiringAt;
uchar standbyCheckpoint[2][MaxTransportCheckpoint];
uchar standbyChunks[MaxChunks];
unsigned standbyListenPort, standbyListenSlot, standbyBootHostPort, standbyBootSerial;
unsigned standbyHostSerial;
struct StandbyDemotion {
    ulong64 xuid;
    unsigned ip;
    ushort port;
};
StandbyDemotion standbyDemoted[StandbySlots];
bool standbyDisarmed;
unsigned standbyBootRejectedSerial, standbyBootReportedSerial;
unsigned standbyBootSeenSerial, standbyBootSeenPort, standbyBootLoggedSerial;
const char *standbyBootRejectedReason;
ulong64 standbyListenXuid;

void StandbyCopy(void *dest, const void *source, unsigned size)
{
    memcpy(static_cast<uchar *>(dest), const_cast<uchar *>(static_cast<const uchar *>(source)), size);
}

bool StandbyEqual(const void *a, const void *b, unsigned size)
{
    const auto *first = static_cast<const uchar *>(a);
    const auto *second = static_cast<const uchar *>(b);
    for (unsigned i = 0; i < size; ++i) {
        if (first[i] != second[i]) return false;
    }
    return true;
}

bool StandbyRecent(unsigned now, unsigned seen, unsigned window = AliveWindow)
{
    return seen && now - seen <= window;
}

void ClearStandby()
{
    standby = {};
    standby.self = standby.host = standby.offered = standby.vote = standby.readyCandidate =
        standby.qualityCandidate = standby.first = -1;
    for (auto &peer : standby.peers) peer.vote = -1;
}

void ClearStandbyDemotions()
{
    for (auto &peer : standbyDemoted) peer = {};
}

// Only the characters through the terminator are serialized by the listing codec.
template <unsigned N>
bool StandbySameListingText(const char (&left)[N], const char (&right)[N])
{
    for (unsigned i = 0; i < N; ++i) {
        if (left[i] != right[i]) return false;
        if (!left[i]) return true;
    }
    return false;
}

bool StandbySameListing(const UNC_MigrationListing &left, const UNC_MigrationListing &right)
{
    return left.advertised == right.advertised &&
           StandbySameListingText(left.name, right.name) &&
           StandbySameListingText(left.pin, right.pin) &&
           StandbySameListingText(left.playlist, right.playlist);
}

bool StandbyValidate(const uchar *bytes, unsigned size, UNC_MigrationListing *listing = nullptr)
{
    if (!bytes || size <= sizeof(SaveHeader) || size > MaxCheckpoint) return false;
    if (bytes[__builtin_offsetof(SaveHeader, splitscreen)] ||
        bytes[__builtin_offsetof(SaveHeader, demoPlayback)]) return false;
    SaveHeader header;
    StandbyCopy(&header, bytes, sizeof(header));
    const unsigned bodySize = size - sizeof(header);
    UNC_MigrationListing decoded = {};
    if (header.saveVersion != MigrationCheckpoint::SaveVersion ||
        header.networkProtocol != MigrationCheckpoint::NetworkProtocol ||
        header.bodySize <= 0 || static_cast<unsigned>(header.bodySize) != bodySize ||
        !UNC_MigrationListingCodec::Decode(header.description, decoded) ||
        !MigrationCheckpoint::HasValidLocalCheckpoint(bytes + sizeof(header), bodySize, sizeof(g_migrationBuffer)))
        return false;
    if (listing) *listing = decoded;
    return true;
}

void SendStandbyFor(const StandbyRun &run, unsigned to, StandbyOp op, unsigned serial, unsigned mask,
                    unsigned candidate, unsigned total, unsigned offset, const uchar *payload, unsigned length)
{
    if (!(run.participants & (1u << to)) || static_cast<int>(to) == run.self) return;
    const auto &address = run.peers[to].address;
    if (!address.port) return;
    if (run.lan && !run.peers[to].role && op != StandbyRetire) return;
    if (op == StandbyChunk && address.field0_0x0.inaddr != LoopbackIp) return;
    uchar datagram[sizeof(StandbyPacket) + ChunkBytes + 16];
    StandbyPacket packet = {{'U', 'M', 'S', '1'}};
    StandbyCopy(packet.session, run.session.sessionID.ab, sizeof(packet.session));
    packet.sender = static_cast<uchar>(run.self);
    packet.recipient = static_cast<uchar>(to);
    packet.op = op;
    packet.candidate = static_cast<uchar>(candidate);
    packet.serial = serial;
    packet.mask = mask;
    packet.total = total;
    packet.offset = offset;
    packet.xuid = run.peers[run.self].xuid;
    if (candidate < StandbySlots) packet.candidateXuid = run.peers[candidate].xuid;
    StandbyCopy(datagram, &packet, sizeof(packet));
    if (length) StandbyCopy(datagram + sizeof(packet), payload, length);
    unsigned signedBytes = sizeof(packet) + length;
    NetDirectMod_Hmac16(run.session.keyExchangeKey.ab, datagram, signedBytes, datagram + signedBytes);
    NetDirectSock_Send(address.field0_0x0.inaddr, htons(address.port), datagram, signedBytes + 16);
}

void SendStandby(unsigned to, StandbyOp op, unsigned serial = 0, unsigned mask = 0,
                 unsigned candidate = 255, unsigned total = 0, unsigned offset = 0,
                 const uchar *payload = nullptr, unsigned length = 0)
{
    SendStandbyFor(standby, to, op, serial, mask, candidate, total, offset, payload, length);
}

void PreserveStandbySignals(unsigned now)
{
    if (!standby.decision || (!standby.ready && standby.vote < 0)) return;
    retiringStandby = standby;
    retiringStandby.nextControl = now;
    retiringAt = standby.lan ? standby.electionSince : now;
}

void RetryRetiringStandbySignals(unsigned now)
{
    auto &run = retiringStandby;
    if (!run.enabled) return;
    if (now - retiringAt >= ElectionWindow) {
        run = {};
        return;
    }
    if (static_cast<int>(now - run.nextControl) < 0) return;
    run.nextControl = now + ControlInterval;
    for (unsigned i = 0; i < StandbySlots; ++i) {
        if (run.vote >= 0)
            SendStandbyFor(run, i, StandbyVote, run.electionEpoch, run.frozen, run.vote, 0, 0, nullptr, 0);
        if (run.ready)
            SendStandbyFor(run, i, StandbyReady, run.lan ? run.electionEpoch : run.activeSerial,
                           run.frozen, run.self, 0, 0, nullptr, 0);
    }
}

unsigned StandbyCount(unsigned mask)
{
    unsigned count = 0;
    for (; mask; mask &= mask - 1) ++count;
    return count;
}

int StandbyBest(unsigned now)
{
    if (standby.lan) return standby.committed ? standby.first : -1;
    int best = -1;
    for (unsigned i = 0; i < StandbySlots; ++i) {
        if (!(standby.frozen & (1u << i))) continue;
        const auto &peer = standby.peers[i];
        if (static_cast<int>(i) == standby.self) {
            if (!StandbyRecent(now, standby.lastComplete, CheckpointAge)) continue;
        } else if (!StandbyRecent(now, peer.seen) || !StandbyRecent(now, peer.checkpointAt, CheckpointAge)) {
            continue;
        }
        if (best < 0 || peer.score > standby.peers[best].score ||
            (peer.score == standby.peers[best].score && peer.xuid < standby.peers[best].xuid)) best = i;
    }
    return best;
}

bool StandbyCertified(int candidate)
{
    if (candidate < 0 || !(standby.frozen & (1u << candidate))) return false;
    unsigned votes = 0;
    for (unsigned i = 0; i < StandbySlots; ++i) {
        if (!(standby.frozen & (1u << i))) continue;
        if (static_cast<int>(i) == standby.self) {
            if (standby.vote == candidate) ++votes;
        } else if (standby.peers[i].vote == candidate && standby.peers[i].voteMask == standby.frozen) {
            ++votes;
        }
    }
    return votes > StandbyCount(standby.frozen) / 2;
}

bool StandbyExpired(unsigned now)
{
    return standby.electionSince && (now - standby.electionSince >= ElectionWindow ||
           (standby.lan && standby.claimAt && now - standby.claimAt >= ClaimWindow));
}

unsigned StandbyNativePeers()
{
    unsigned mask = 0;
    for (unsigned i = 0; i < StandbySlots; ++i) {
        if (static_cast<int>(i) != standby.host && standby.peers[i].role == 3)
            mask |= 1u << i;
    }
    return mask;
}

unsigned StandbyTransferMask()
{
    return standby.lan && !standby.committed ? StandbyNativePeers() : standby.frozen;
}

void StandbyAcceptPlanAck(unsigned slot, unsigned rosterEpoch, unsigned electionEpoch)
{
    if (standby.lan && standby.enabled && standby.self == standby.host && standby.proposed &&
        slot < StandbySlots && (standby.frozen & (1u << slot)) &&
        standby.rosterSerial == rosterEpoch && standby.electionEpoch == electionEpoch)
        standby.planAcks |= 1u << slot;
}

unsigned StandbyEchoDelay(unsigned peer)
{
    if (!standby.testEchoDelay || StandbyCount(standby.participants) < 3) return 0;
    // The fixture starts with the slow connection in seat zero. The links
    // keep their delays after a handoff, just as the players keep their seats.
    if (peer != 0 && standby.self != 0) return 0;
    const unsigned client = peer == 0 ? standby.self : peer;
    const unsigned extra = 60 * client;
    return standby.testEchoDelay + (extra < 200 ? extra : 200);
}

void StandbyQueueEcho(unsigned peer, unsigned token, unsigned now)
{
    const unsigned delay = StandbyEchoDelay(peer);
    if (!delay) {
        SendStandby(peer, StandbyEcho, 0, 0, 255, 0, token);
        return;
    }
    auto &state = standby.peers[peer];
    if (!state.pendingEcho) {
        state.pendingEcho = token;
        state.echoAt = now + delay;
    }
}

void StandbyFlushEchoes(unsigned now)
{
    for (unsigned i = 0; i < StandbySlots; ++i) {
        auto &peer = standby.peers[i];
        if (!peer.pendingEcho || static_cast<int>(now - peer.echoAt) < 0) continue;
        SendStandby(i, StandbyEcho, 0, 0, 255, 0, peer.pendingEcho);
        peer.pendingEcho = 0;
    }
}

void StandbySendProbe(unsigned slot, bool reply, unsigned token)
{
    const auto &address = standby.peers[slot].address;
    uchar packet[19] = {'U','M','R','1'};
    StandbyCopy(packet + 4, standby.session.sessionID.ab, 8);
    packet[12] = static_cast<uchar>(standby.self);
    packet[13] = static_cast<uchar>(slot);
    packet[14] = reply;
    for (unsigned i = 0; i < 4; ++i) packet[15 + i] = static_cast<uchar>(token >> (8 * i));
    NetDirectSock_Send(address.field0_0x0.inaddr, htons(address.port), packet, sizeof(packet));
}

bool TakeStandbyProbe(uint ip, ushort networkPort, const uchar *data, int length)
{
    if (length != 19) return false;
    MigrationProbeGuard lock;
    if (!standby.enabled || !standby.lan || !StandbyEqual(data + 4, standby.session.sessionID.ab, 8))
        return false;
    const unsigned sender = data[12];
    if (sender >= StandbySlots || static_cast<int>(sender) == standby.self ||
        data[13] != standby.self || data[14] > 1 || !(standby.participants & (1u << sender))) return true;
    auto &peer = standby.peers[sender];
    if (!peer.role || peer.address.field0_0x0.inaddr != ip || peer.address.port != ntohs(networkPort))
        return true;
    unsigned token = 0;
    for (unsigned i = 0; i < 4; ++i) token |= static_cast<unsigned>(data[15 + i]) << (8 * i);
    if (!token) return true;
    const unsigned now = timeGetTime();
    if (!data[14]) {
        if (!peer.probeReplied || now - peer.probeReplied >= 1000) {
            peer.probeReplied = now;
            StandbySendProbe(sender, true, token);
        }
    } else if (token == peer.probeToken && now - peer.probeSent <= 5000) {
        peer.probeToken = 0;
        peer.probeSeen = now;
    }
    return true;
}

unsigned StandbyReachMask(unsigned now)
{
    unsigned mask = 0;
    for (unsigned i = 0; i < StandbySlots; ++i) {
        if (StandbyRecent(now, standby.peers[i].probeSeen, 30000)) mask |= 1u << i;
    }
    return mask;
}

bool TakeStandby(uint ip, ushort networkPort, const uchar *data, int length)
{
    if (length < 4) return false;
    if (StandbyEqual(data, "UMR1", 4)) return TakeStandbyProbe(ip, networkPort, data, length);
    if (StandbyEqual(data, "UMB1", 4)) return TakeStandbyBootstrap(ip, networkPort, data, length);
    if (StandbyEqual(data, "UMB2", 4)) return TakeStandbyBootstrap(ip, networkPort, data, length);
    if (!StandbyEqual(data, "UMS1", 4)) return false;
    if (length < static_cast<int>(sizeof(StandbyPacket) + 16) ||
        length > static_cast<int>(sizeof(StandbyPacket) + ChunkBytes + 16)) return true;
    StandbyPacket packet;
    StandbyCopy(&packet, data, sizeof(packet));
    if (packet.sender >= StandbySlots || packet.op > StandbyCommit ||
        (packet.mask & ~StandbyMask)) return true;
    MigrationProbeGuard lock;
    if (!standby.enabled || packet.recipient != standby.self || packet.sender == standby.self ||
        !(standby.participants & (1u << packet.sender)) ||
        !StandbyEqual(packet.session, standby.session.sessionID.ab, sizeof(packet.session))) return true;
    auto &peer = standby.peers[packet.sender];
    if (peer.xuid != packet.xuid || peer.address.field0_0x0.inaddr != ip ||
        peer.address.port != ntohs(networkPort)) return true;
    if ((!standby.lan && packet.op > StandbyRetire) || (standby.lan && !peer.role) ||
        (packet.op >= StandbyPlan && ip != LoopbackIp)) return true;
    const unsigned payloadSize = length - sizeof(packet) - 16;
    if ((packet.op == StandbyChunk) != (payloadSize != 0)) return true;
    uchar tag[16];
    NetDirectMod_Hmac16(standby.session.keyExchangeKey.ab, data, length - 16, tag);
    unsigned mismatch = 0;
    for (unsigned i = 0; i < sizeof(tag); ++i) mismatch |= tag[i] ^ data[length - 16 + i];
    if (mismatch) return true;

    const bool fromHost = packet.sender == standby.host;
    const unsigned now = timeGetTime();
    if (StandbyExpired(now) && !standby.decision) return true;
    peer.seen = now;
    if (packet.op == StandbyRetire) {
        if (fromHost && standby.vote < 0 && standby.offered < 0 && packet.serial == standby.rosterSerial) {
            if (standby.lan && standby.proposed) standbyDisarmed = true;
            ClearStandby();
        }
        return true;
    }
    if (packet.op == StandbyReach) {
        if (standby.self == standby.host && packet.serial == standby.rosterSerial &&
            packet.candidate == 255 && !packet.candidateXuid && !packet.total && !packet.offset &&
            !(packet.mask & ~standby.participants) && now - standby.rosterAt <= DiscoveryDeadline) {
            peer.reachAt = now;
            peer.reachMask = packet.mask;
        }
        return true;
    }
    if (packet.op == StandbyPlan) {
        if (!fromHost || packet.offset != standby.rosterSerial || !packet.serial ||
            packet.candidate >= StandbySlots || standby.peers[packet.candidate].role != 3 ||
            packet.candidateXuid != standby.peers[packet.candidate].xuid ||
            !(packet.mask & (1u << packet.candidate)) || (packet.mask & (1u << standby.host)) ||
            (packet.mask & ~standby.participants) || !packet.total || (packet.total & ~packet.mask) ||
            !(packet.total & (1u << packet.candidate))) return true;
        for (unsigned slot = 0; slot < StandbySlots; ++slot) {
            const unsigned bit = 1u << slot;
            if (((packet.mask & bit) && !standby.peers[slot].role) ||
                ((packet.total & bit) && standby.peers[slot].role != 3)) return true;
        }
        if (standby.proposed && (standby.electionEpoch != packet.serial || standby.frozen != packet.mask ||
            standby.first != packet.candidate || standby.candidates != packet.total)) return true;
        standby.proposed = true;
        standby.electionEpoch = packet.serial;
        standby.frozen = packet.mask;
        standby.first = packet.candidate;
        standby.candidates = packet.total;
        if (standby.frozen & (1u << standby.self))
            SendStandby(standby.host, StandbyPlanAck, packet.serial, 0, 255, 0, standby.rosterSerial);
        return true;
    }
    if (packet.op == StandbyPlanAck) {
        StandbyAcceptPlanAck(packet.sender, packet.offset, packet.serial);
        return true;
    }
    if (packet.op == StandbyCommit) {
        if (fromHost && standby.proposed && packet.offset == standby.rosterSerial &&
            packet.serial == standby.electionEpoch && packet.mask == standby.frozen &&
            packet.candidate == standby.first && packet.candidateXuid == standby.peers[standby.first].xuid)
            standby.committed = true;
        return true;
    }
    if (packet.op == StandbyEcho) {
        if (packet.offset && packet.offset == peer.sentPing && now - peer.pingAt <= AliveWindow) {
            const unsigned rtt = now - peer.pingAt;
            const unsigned sample = rtt ? rtt : 1;
            peer.rtt = peer.rtt ? (7 * peer.rtt + sample + 4) / 8 : sample;
            peer.rttAt = now;
            peer.sentPing = 0;
        }
        return true;
    }
    if (packet.op == StandbyHello) {
        if (packet.offset) StandbyQueueEcho(packet.sender, packet.offset, now);
        peer.score = packet.total <= 65535 ? packet.total : 0;
        if (!standby.lan) {
            if (packet.serial >= peer.received) peer.received = packet.serial;
            peer.checkpointAt = packet.serial ? now : 0;
        }
        if (fromHost && standby.lan) {
            standby.lastHost = now;
            if (standby.vote < 0 && standby.offered < 0) standby.electionSince = 0;
        } else if (fromHost && (!standby.frozen || standby.frozen == packet.mask) && !standby.electionSince) {
            standby.lastHost = now;
            if (!(packet.mask & (1u << standby.host)) && !(packet.mask & ~standby.participants))
                standby.frozen = packet.mask;
        }
        return true;
    }
    if (packet.op == StandbyAck && standby.self == standby.host) {
        if (ip == LoopbackIp && (!standby.lan || peer.role == 3) && packet.serial == standby.publishSerial) {
            peer.received = packet.serial;
            peer.checkpointAt = now;
        }
        return true;
    }
    if (packet.op == StandbyChunk && fromHost && !standby.electionSince) {
        const unsigned prefixSize = standby.lan ? sizeof(WindowsPrefix) : 0;
        const unsigned mask = StandbyTransferMask();
        if (ip != LoopbackIp || (standby.lan && (standby.peers[standby.self].role != 3 ||
                (standby.committed && !(standby.candidates & (1u << standby.self))))) ||
            packet.mask != mask || !(mask & (1u << standby.self)) ||
            !packet.serial || packet.total <= sizeof(SaveHeader) + prefixSize || packet.total > MaxCheckpoint + prefixSize ||
            packet.offset % ChunkBytes || packet.offset >= packet.total ||
            payloadSize != (packet.total - packet.offset > ChunkBytes ? ChunkBytes : packet.total - packet.offset)) return true;
        if (prefixSize && !packet.offset && !StandbyEqual(data + sizeof(packet), WindowsPrefix, prefixSize))
            return true;
        if (packet.serial == standby.activeSerial) {
            SendStandby(packet.sender, StandbyAck, standby.activeSerial);
            return true;
        }
        if (packet.serial < standby.inputSerial || packet.serial <= standby.activeSerial) return true;
        if (packet.serial != standby.inputSerial) {
            standby.inputSerial = packet.serial;
            standby.inputSize = packet.total;
            standby.inputCount = 0;
            standby.inputBuffer = 1 - standby.activeBuffer;
            memset(standbyChunks, 0, sizeof(standbyChunks));
        }
        if (packet.total != standby.inputSize) return true;
        const unsigned block = packet.offset / ChunkBytes;
        if (standbyChunks[block]) return true;
        standbyChunks[block] = 1;
        StandbyCopy(standbyCheckpoint[standby.inputBuffer] + packet.offset, data + sizeof(packet), payloadSize);
        if (++standby.inputCount == (packet.total + ChunkBytes - 1) / ChunkBytes &&
            StandbyValidate(standbyCheckpoint[standby.inputBuffer] + prefixSize, packet.total - prefixSize)) {
            standby.activeBuffer = standby.inputBuffer;
            standby.activeSize = packet.total - prefixSize;
            standby.activeSerial = packet.serial;
            standby.lastComplete = now;
            SendStandby(packet.sender, StandbyAck, packet.serial);
        }
        return true;
    }
    if (!standby.frozen || packet.mask != standby.frozen || packet.candidate >= StandbySlots ||
        !(packet.mask & (1u << packet.candidate)) ||
        packet.candidateXuid != standby.peers[packet.candidate].xuid) return true;
    if (standby.lan && (!standby.committed || packet.serial != standby.electionEpoch ||
        packet.candidate != standby.first || packet.offset || packet.total > (packet.op == StandbyOffer ? 1u : 0u)))
        return true;
    if (packet.op == StandbyOffer && fromHost && packet.total <= 1 && standby.vote < 0) {
        if (standby.lan && !(standby.frozen & (1u << standby.self))) return true;
        standby.plannedQuality = packet.total == 1;
        standby.offered = packet.candidate;
        if (!standby.electionSince) standby.electionSince = now;
    } else if (packet.op == StandbyVote && (packet.mask & (1u << packet.sender))) {
        if (peer.vote < 0 || peer.vote == packet.candidate) {
            peer.vote = packet.candidate;
            peer.voteMask = packet.mask;
        }
    } else if (standby.lan && packet.op == StandbyClaim && packet.sender == packet.candidate &&
               standby.electionSince && standby.vote == packet.candidate) {
        if (!standby.claimAt) standby.claimAt = now;
    } else if (packet.op == StandbyReady && packet.sender == packet.candidate) {
        if ((!standby.lan || (standby.electionSince && standby.vote == packet.candidate) ||
             (standby.self == standby.host && standby.offer)) && (StandbyCertified(packet.candidate) ||
            (standby.self == standby.host && standby.offer && standby.offered == packet.candidate))) {
            standby.readyCandidate = packet.candidate;
        }
    }
    return true;
}
}

namespace {
bool StandbyTestEnabled()
{
    dvar_t *enabled = Dvar_FindVar("unc_test_hostmigration");
    return enabled && StandbyEqual(Dvar_GetVariantString(enabled), "1", 2) &&
           (NetDirectSock_IsTestLoopback() || UNC_DirectMigrationLanTestEnabled());
}

bool StandbyCrashTestEnabled()
{
    auto *enabled = Dvar_FindVar("unc_test_hostmigration_crash");
    return enabled && StandbyEqual(Dvar_GetVariantString(enabled), "1", 2);
}

bool StandbyLanAddress(unsigned address)
{
    const unsigned ip = ntohl(address);
    return address == LoopbackIp || ip >> 24 == 10 || ip >> 20 == 0xac1 || ip >> 16 == 0xc0a8;
}

unsigned StandbyTestEchoDelay()
{
    dvar_t *setting = Dvar_FindVar("unc_test_migration_probe_delay_ms");
    if (!setting) return 0;
    unsigned delay = 0;
    for (const char *c = Dvar_GetVariantString(setting); *c; ++c) {
        if (*c < '0' || *c > '9') return 0;
        delay = delay * 10 + (*c - '0');
        if (delay > 200) return 0;
    }
    return delay;
}

#pragma pack(push, 1)
struct StandbyBootstrap {
    uchar magic[4];
    XSESSION_INFO session;
    uchar host, recipient;
    unsigned mask, serial;
    ulong64 xuids[StandbySlots];
    ushort ports[StandbySlots];
};
struct StandbyLanBootstrap {
    StandbyBootstrap base;
    unsigned ips[StandbySlots];
    uchar roles[StandbySlots], families[StandbySlots];
    uchar tokens[StandbySlots][16];
};
#pragma pack(pop)

bool StandbyBuildHostRoster(StandbyRun &run)
{
    if (!NetDirectSock_Port() || !g_lobbyData.areWeHost || g_lobbyData.currentHost.isDedicated ||
        sv.state != SS_GAME || !svs.clients || svs.clientCount > StandbySlots) return false;
    const unsigned host = clientConnections[0].clientNum;
    if (host >= static_cast<unsigned>(svs.clientCount) ||
        !UNC_DirectMigrationCaptureListing(run.listing)) return false;
    run.self = run.host = host;
    run.lan = UNC_DirectMigrationLanTestEnabled();
    run.session = standby.session;
    run.session.hostAddress = g_ourXnaddr;
    for (int i = 0; i < svs.clientCount; ++i) {
        const client_t &client = svs.clients[i];
        if (client.header.state != CS_ACTIVE || client.bIsTestClient) continue;
        if (!client.xuid || client.bIsSplitscreenClient || client.bIsSecondScreenClient) return false;
        auto &peer = run.peers[i];
        for (int prev = 0; prev < i; ++prev) {
            if (run.peers[prev].xuid == client.xuid) return false;
        }
        peer.xuid = client.xuid;
        peer.vote = -1;
        if (i == run.host) {
            NET_MakeDirectAdr_NotRetail(&peer.address, LoopbackIp, NetDirectSock_Port(), NS_CLIENT1);
            peer.role = 3;
            peer.family = 1;
        } else {
            peer.address = client.header.netchan.remoteAddress;
            const unsigned ip = peer.address.field0_0x0.inaddr;
            if (!NET_IsDirectAdr_NotRetail(&peer.address) || !peer.address.port ||
                UNCVoice_IsRelay(ip, peer.address.port)) return false;
            if (!run.lan && (ip != LoopbackIp || NetDirect_IsWiiUPeer(ip, peer.address.port))) return false;
            if (run.lan && !StandbyLanAddress(ip)) return false;
            peer.family = run.lan ? UNC_DirectMigrationAdmittedFamily(i, client.xuid) : 1;
            peer.role = run.lan ? UNC_DirectMigrationAdmittedRole(i, client.xuid) : 3;
            if (peer.family != 2 && ip != LoopbackIp) peer.role = 0;
            auto &demoted = standbyDemoted[i];
            if (demoted.xuid == peer.xuid && demoted.ip == ip && demoted.port == peer.address.port)
                peer.role = 0;
            else
                demoted = {};
        }
        run.participants |= 1u << i;
    }
    if (run.lan) {
        unsigned localAlias = LoopbackIp;
        for (const auto &peer : run.peers) {
            if (peer.family != 2 || peer.address.field0_0x0.inaddr == LoopbackIp) continue;
            const unsigned alias = NetDirectSock_RouteIp(peer.address.field0_0x0.inaddr);
            if (!alias || alias == LoopbackIp || !StandbyLanAddress(alias) ||
                (localAlias != LoopbackIp && localAlias != alias)) return false;
            localAlias = alias;
        }
        for (auto &peer : run.peers) {
            const unsigned ip = peer.address.field0_0x0.inaddr;
            peer.lanIp = ip == LoopbackIp && peer.family != 2 ? localAlias : ip;
        }
    }
    return (run.participants & (1u << host)) && StandbyCount(run.participants) >= 2;
}

void StandbyHex(char *out, const uchar *in, unsigned length)
{
    const char digits[] = "0123456789abcdef";
    for (unsigned i = 0; i < length; ++i) {
        *out++ = digits[in[i] >> 4];
        *out++ = digits[in[i] & 15];
    }
    *out = 0;
}

bool StandbyCanQueueReliable(unsigned slot, unsigned count)
{
    if (!svs.clients || slot >= static_cast<unsigned>(svs.clientCount)) return false;
    const auto &client = svs.clients[slot];
    // Leave room for normal commands while the remote acknowledges this batch.
    const unsigned pending = client.reliableSequence - client.reliableAcknowledge;
    return pending <= 96 - count;
}

void StandbySendWiiUBootstrap(unsigned slot)
{
    const unsigned bit = 1u << slot;
    if ((standby.bootstrapSent & bit) || !StandbyCanQueueReliable(slot, StandbyCount(standby.participants) + 3))
        return;
    standby.bootstrapSent |= bit;
    char session[17], key[33], token[33], command[128];
    StandbyHex(session, standby.session.sessionID.ab, 8);
    StandbyHex(key, standby.session.keyExchangeKey.ab, 16);
    StandbyHex(token, standby.peers[slot].token, 16);
    Com_sprintf(command, sizeof(command), "T uncmig 2 0 %s %s %d %u %x %u", session, key, standby.host,
                slot, standby.participants, standby.rosterSerial);
    SV_GameSendServerCommand(slot, SV_CMD_RELIABLE, command);
    for (unsigned i = 0; i < StandbySlots; ++i) {
        if (!(standby.participants & (1u << i))) continue;
        const auto &peer = standby.peers[i];
        char xuid[17];
        uchar bigEndian[8];
        for (unsigned byte = 0; byte < sizeof(bigEndian); ++byte)
            bigEndian[byte] = static_cast<uchar>(peer.xuid >> (56 - 8 * byte));
        StandbyHex(xuid, bigEndian, 8);
        const unsigned ip = ntohl(peer.lanIp);
        Com_sprintf(command, sizeof(command), "T uncmigs %u %u %s %u %u %u.%u.%u.%u %u",
                    standby.rosterSerial, i, xuid, peer.family, peer.role, ip >> 24, (ip >> 16) & 255,
                    (ip >> 8) & 255, ip & 255, peer.address.port);
        SV_GameSendServerCommand(slot, SV_CMD_RELIABLE, command);
    }
    Com_sprintf(command, sizeof(command), "T uncmige %u %u", standby.rosterSerial, StandbyCount(standby.participants));
    SV_GameSendServerCommand(slot, SV_CMD_RELIABLE, command);
    if (standby.peers[slot].role) {
        Com_sprintf(command, sizeof(command), "T uncmigt %u %u %s", standby.rosterSerial, slot, token);
        SV_GameSendServerCommand(slot, SV_CMD_RELIABLE, command);
    }
}

void StandbySendBootstrap()
{
    StandbyLanBootstrap extended = {};
    auto &packet = extended.base;
    StandbyCopy(packet.magic, standby.lan ? "UMB2" : "UMB1", 4);
    packet.session = standby.session;
    packet.host = static_cast<uchar>(standby.host);
    packet.mask = standby.participants;
    packet.serial = standby.rosterSerial;
    for (unsigned i = 0; i < StandbySlots; ++i) {
        packet.xuids[i] = standby.peers[i].xuid;
        packet.ports[i] = standby.peers[i].address.port;
        extended.ips[i] = standby.peers[i].address.field0_0x0.inaddr;
        extended.roles[i] = standby.peers[i].role;
        extended.families[i] = standby.peers[i].family;
        StandbyCopy(extended.tokens[i], standby.peers[i].token, 16);
    }
    for (unsigned i = 0; i < StandbySlots; ++i) {
        if (!(standby.participants & (1u << i)) || static_cast<int>(i) == standby.self) continue;
        const auto &peer = standby.peers[i];
        if (standby.lan && peer.family == 2) {
            StandbySendWiiUBootstrap(i);
            continue;
        }
        if (peer.address.field0_0x0.inaddr != LoopbackIp ||
            (standby.lan && (!peer.role || standby.proposed))) continue;
        packet.recipient = static_cast<uchar>(i);
        const int sent = NetDirectSock_Send(standby.peers[i].address.field0_0x0.inaddr, htons(packet.ports[i]),
                                            reinterpret_cast<const uchar *>(&extended),
                                            standby.lan ? sizeof(extended) : sizeof(packet));
        if (!standby.loggedBootstrap)
            Com_Printf(0, "[migration] standby bootstrap revision %u to slot %u port %u sent %d bytes\n",
                       packet.serial, i, packet.ports[i], sent);
    }
    standby.loggedBootstrap = true;
}

bool StandbySameRoster(const StandbyRun &fresh)
{
    if (!standby.enabled || standby.self != fresh.self || standby.host != fresh.host ||
        standby.participants != fresh.participants || standby.lan != fresh.lan ||
        !StandbySameListing(standby.listing, fresh.listing) ||
        !StandbyEqual(standby.session.sessionID.ab, fresh.session.sessionID.ab, sizeof(fresh.session.sessionID.ab)) ||
        !StandbyEqual(standby.session.keyExchangeKey.ab, fresh.session.keyExchangeKey.ab, sizeof(fresh.session.keyExchangeKey.ab))) return false;
    for (unsigned i = 0; i < StandbySlots; ++i) {
        const auto &a = standby.peers[i];
        const auto &b = fresh.peers[i];
        if (a.xuid != b.xuid || a.address.field0_0x0.inaddr != b.address.field0_0x0.inaddr ||
            a.address.port != b.address.port || a.role != b.role || a.family != b.family ||
            a.lanIp != b.lanIp) return false;
    }
    return true;
}

bool StandbyRandomSession(XSESSION_INFO &session)
{
    uchar secret[24];
    if (!NetDirectSock_TestRandom(secret, sizeof(secret))) return false;
    StandbyCopy(session.sessionID.ab, secret, sizeof(session.sessionID.ab));
    StandbyCopy(session.keyExchangeKey.ab, secret + sizeof(session.sessionID.ab), sizeof(session.keyExchangeKey.ab));
    return true;
}

void StandbyUseRoster(const StandbyRun &fresh, unsigned now)
{
    ClearStandby();
    standby.enabled = true;
    standby.self = fresh.self;
    standby.host = fresh.host;
    standby.session = fresh.session;
    standby.listing = fresh.listing;
    standby.participants = fresh.participants;
    standby.rosterAt = now;
    standby.rosterSerial = fresh.rosterSerial;
    standby.lan = fresh.lan;
    StandbyCopy(standby.peers, fresh.peers, sizeof(standby.peers));
    for (auto &peer : standby.peers) peer.vote = -1;
}

void StandbyRetireRoster()
{
    if (!standby.enabled || standby.self != standby.host) return;
    for (unsigned i = 0; i < StandbySlots; ++i) {
        if (standby.participants & (1u << i)) {
            for (unsigned repeat = 0; repeat < 3; ++repeat)
                SendStandby(i, StandbyRetire, standby.rosterSerial);
        }
    }
}

unsigned StandbyScore(unsigned now)
{
    unsigned count = 0, sum = 0;
    for (unsigned i = 0; i < StandbySlots; ++i) {
        if (!(standby.participants & (1u << i)) || static_cast<int>(i) == standby.self) continue;
        const auto &peer = standby.peers[i];
        if (standby.lan && !peer.role) continue;
        if (!StandbyRecent(now, peer.rttAt)) return 0;
        sum += peer.rtt;
        ++count;
    }
    return count ? 65535 - sum / count : 0;
}

bool StandbyNewHostRoster(StandbyRun &fresh, unsigned now)
{
    if (!StandbyRandomSession(fresh.session)) return false;
    if (fresh.lan) {
        for (auto &peer : fresh.peers) {
            if (peer.role && !NetDirectSock_TestRandom(peer.token, sizeof(peer.token))) return false;
        }
    }
    if (!++standbyHostSerial) ++standbyHostSerial;
    fresh.rosterSerial = standbyHostSerial;
    StandbyUseRoster(fresh, now);
    return true;
}

void StandbyFixPlan(unsigned now)
{
    if (standby.proposed || now - standby.rosterAt < DiscoveryWarmup) return;
    auto *fixtureMinimum = Dvar_FindVar("unc_test_migration_min_players");
    if (fixtureMinimum && StandbyEqual(Dvar_GetVariantString(fixtureMinimum), "3", 2) &&
        StandbyCount(standby.participants) < 3) return;

    unsigned reporting = 0, missing = 0;
    for (unsigned i = 0; i < StandbySlots; ++i) {
        const auto &peer = standby.peers[i];
        if (!peer.role || static_cast<int>(i) == standby.host) continue;
        if (!peer.reachAt || peer.reachAt - standby.rosterAt < DiscoveryWarmup)
            missing |= 1u << i;
        else
            reporting |= 1u << i;
    }
    if (missing) {
        if (now - standby.rosterAt >= DiscoveryDeadline) {
            StandbyRun fresh = standby;
            for (unsigned i = 0; i < StandbySlots; ++i) {
                auto &peer = fresh.peers[i];
                const StandbyPeer identity = peer;
                peer = {};
                peer.address = identity.address;
                peer.lanIp = identity.lanIp;
                peer.xuid = identity.xuid;
                peer.family = identity.family;
                peer.role = (missing & (1u << i)) ? 0 : identity.role;
                if (missing & (1u << i))
                    standbyDemoted[i] = {peer.xuid, peer.address.field0_0x0.inaddr, peer.address.port};
            }
            StandbyRetireRoster();
            if (!StandbyNewHostRoster(fresh, now)) ClearStandby();
        }
        return;
    }

    unsigned reachVoters[StandbySlots] = {};
    int first = -1;
    for (unsigned candidate = 0; candidate < StandbySlots; ++candidate) {
        const auto &peer = standby.peers[candidate];
        if (!(reporting & (1u << candidate)) || peer.role != 3 || !peer.received ||
            peer.received != standby.publishSerial || !StandbyRecent(now, peer.checkpointAt, CheckpointAge))
            continue;
        if (!(StandbyReachMask(now) & (1u << candidate))) continue;
        unsigned voters = 1u << candidate;
        for (unsigned i = 0; i < StandbySlots; ++i) {
            if ((reporting & (1u << i)) && (standby.peers[i].reachMask & (1u << candidate)))
                voters |= 1u << i;
        }
        reachVoters[candidate] = voters;
        if (first < 0 || StandbyCount(voters) > StandbyCount(reachVoters[first]) ||
            (StandbyCount(voters) == StandbyCount(reachVoters[first]) &&
             (peer.score > standby.peers[first].score ||
              (peer.score == standby.peers[first].score && peer.xuid < standby.peers[first].xuid))))
            first = candidate;
    }
    if (first < 0) return;
    standby.first = first;
    standby.frozen = reachVoters[first];
    standby.electionEpoch = standby.rosterSerial;
    standby.proposed = true;
    for (unsigned candidate = 0; candidate < StandbySlots; ++candidate) {
        if (!(standby.frozen & ~reachVoters[candidate])) standby.candidates |= 1u << candidate;
    }

}

void StandbySendWiiUPlan()
{
    unsigned needsPlan = 0, needsCommit = 0;
    for (unsigned i = 0; i < StandbySlots; ++i) {
        const unsigned bit = 1u << i;
        if (!standby.peers[i].role || standby.peers[i].family != 2 ||
            !(standby.bootstrapSent & bit) || !StandbyCanQueueReliable(i, 1))
            continue;
        if (!(standby.planSent & bit)) needsPlan |= bit;
        else if (standby.committed && !(standby.commitSent & bit)) needsCommit |= bit;
    }
    char command[128];
    if (needsPlan) {
        int used = Com_sprintf(command, sizeof(command), "T uncmigf %u %u %08x %u %d",
                               standby.rosterSerial, standby.electionEpoch, standby.frozen,
                               StandbyCount(standby.candidates), standby.first);
        for (unsigned i = 0; i < StandbySlots; ++i) {
            if ((standby.candidates & (1u << i)) && static_cast<int>(i) != standby.first)
                used += Com_sprintf(command + used, sizeof(command) - used, " %u", i);
        }
        for (unsigned i = 0; i < StandbySlots; ++i) {
            if (needsPlan & (1u << i)) SV_GameSendServerCommand(i, SV_CMD_RELIABLE, command);
        }
        standby.planSent |= needsPlan;
    }
    if (needsCommit) {
        Com_sprintf(command, sizeof(command), "T uncmigfc %u %u", standby.rosterSerial, standby.electionEpoch);
        for (unsigned i = 0; i < StandbySlots; ++i) {
            if (!(needsCommit & (1u << i))) continue;
            SV_GameSendServerCommand(i, SV_CMD_RELIABLE, command);
            standby.peers[i].commitSequence = svs.clients[i].reliableSequence;
        }
        standby.commitSent |= needsCommit;
    }
}

bool StandbyConsoleCommitDelivered()
{
    for (unsigned i = 0; i < StandbySlots; ++i) {
        const unsigned bit = 1u << i;
        if (!(standby.frozen & bit) || standby.peers[i].family != 2) continue;
        if (!(standby.commitSent & bit) || !svs.clients || i >= static_cast<unsigned>(svs.clientCount) ||
            static_cast<int>(static_cast<unsigned>(svs.clients[i].reliableAcknowledge) - standby.peers[i].commitSequence) < 0)
            return false;
    }
    return true;
}

void StandbyAdvancePlan()
{
    if (!standby.proposed || standby.committed || standby.planAcks != standby.frozen) return;
    standby.committed = true;
    Com_Printf(0, "[migration] revision 5 plan committed voters=%x first=%d\n", standby.frozen, standby.first);
}

void StandbySendDiscovery(unsigned now)
{
    if (!standby.nextProbe || static_cast<int>(now - standby.nextProbe) >= 0) {
        standby.nextProbe = now + 10000;
        for (unsigned i = 0; i < StandbySlots; ++i) {
            auto &peer = standby.peers[i];
            if (!peer.role || static_cast<int>(i) == standby.self) continue;
            unsigned token = 0;
            if (!NetDirectSock_TestRandom(reinterpret_cast<uchar *>(&token), sizeof(token)) || !token)
                continue;
            peer.probeToken = token;
            peer.probeSent = now;
            StandbySendProbe(i, false, token);
        }
    }
    if (standby.self != standby.host && (!standby.nextReach || static_cast<int>(now - standby.nextReach) >= 0)) {
        standby.nextReach = now + 1000;
        SendStandby(standby.host, StandbyReach, standby.rosterSerial, StandbyReachMask(now));
    }
}

void StandbySendControl(unsigned now)
{
    if (static_cast<int>(now - standby.nextControl) < 0) return;
    standby.nextControl = now + ControlInterval;
    const unsigned self = standby.self;
    if (!standby.electionSince) standby.peers[self].score = StandbyScore(now);
    if (standby.self == standby.host && (!standby.frozen || (standby.lan && !standby.electionSince))) {
        StandbySendBootstrap();
        if (standby.lan && standby.proposed) StandbySendWiiUPlan();
    }
    const unsigned serial = StandbyRecent(now, standby.lastComplete, CheckpointAge) ? standby.activeSerial : 0;
    for (unsigned i = 0; i < StandbySlots; ++i) {
        if (!(standby.participants & (1u << i)) || i == self) continue;
        auto &peer = standby.peers[i];
        peer.sentPing = now ? now : 1;
        peer.pingAt = now;
        const unsigned first = standby.lan && standby.self == standby.host && standby.proposed ? standby.first : 255;
        if (!standby.lan || !standby.electionSince)
            SendStandby(i, StandbyHello, serial, standby.frozen, first, standby.peers[self].score, peer.sentPing);
        if (standby.lan && standby.self == standby.host && standby.proposed && peer.family == 1) {
            SendStandby(i, StandbyPlan, standby.electionEpoch, standby.frozen, standby.first,
                        standby.candidates, standby.rosterSerial);
            if (standby.committed)
                SendStandby(i, StandbyCommit, standby.electionEpoch, standby.frozen, standby.first, 0, standby.rosterSerial);
        }
        if (standby.offer)
            SendStandby(i, StandbyOffer, standby.electionEpoch, standby.frozen, standby.offered, standby.plannedQuality ? 1 : 0);
        if (standby.vote >= 0) SendStandby(i, StandbyVote, standby.electionEpoch, standby.frozen, standby.vote);
        if (standby.claim && !standby.ready)
            SendStandby(i, StandbyClaim, standby.electionEpoch, standby.frozen, self);
        if (standby.ready)
            SendStandby(i, StandbyReady, standby.lan ? standby.electionEpoch : standby.activeSerial, standby.frozen, self);
    }
}

bool StandbyOfferWinner(unsigned now, StandbyHandoff handoff)
{
    if (!standby.enabled || standby.self != standby.host || standby.offer || !standby.stable ||
        !StandbyRecent(now, standby.publishedAt, CheckpointAge)) return false;
    if (standby.lan && (handoff != StandbyExit || !SV_UNCMigrationDonorFenced() ||
        !StandbyConsoleCommitDelivered())) return false;
    const int winner = StandbyBest(now);
    if (handoff == StandbyQuality) {
        if ((standby.testEchoDelay && StandbyCount(standby.participants) < 3) ||
            winner < 0 || !standby.peers[winner].score || !standby.peers[standby.self].score ||
            standby.peers[winner].score <= standby.peers[standby.self].score + 15) {
            standby.qualitySince = 0;
            standby.qualityCandidate = -1;
            return false;
        }
        if (standby.qualityCandidate != winner) {
            standby.qualityCandidate = winner;
            standby.qualitySince = now;
        }
        if (now - standby.qualitySince < 10000) return false;
    }
    if (winner < 0 || standby.peers[winner].received != standby.publishSerial) return false;
    UNC_MigrationListing current = {};
    if (!UNC_DirectMigrationCaptureListing(current) || !StandbySameListing(current, standby.listing)) return false;
    if (handoff == StandbyQuality) {
        Com_Printf(0, "[migration] standby better-ping offer slot %d: donor RTT %u ms, candidate RTT %u ms\n",
                   winner, 65535 - standby.peers[standby.self].score, 65535 - standby.peers[winner].score);
    }
    standby.offer = true;
    standby.plannedQuality = handoff != StandbyExit;
    standby.electionSince = now;
    standby.offered = winner;
    if (standby.lan) Com_Printf(0, "[migration] revision 5 Offer to slot %d\n", winner);
    standby.nextControl = now;
    StandbySendControl(now);
    return true;
}

void StandbySendChunks(unsigned now)
{
    if (!standby.publishSize || standby.offer || static_cast<int>(now - standby.nextChunks) < 0) return;
    standby.nextChunks = now + 15;
    unsigned pending = 0;
    const unsigned mask = StandbyTransferMask();
    const unsigned recipients = standby.lan && standby.committed ? standby.candidates : mask;
    for (unsigned i = 0; i < StandbySlots; ++i) {
        if ((recipients & (1u << i)) && standby.peers[i].role == 3 &&
            standby.peers[i].received < standby.publishSerial) pending |= 1u << i;
    }
    if (!pending) return;
    const unsigned blocks = (standby.publishSize + ChunkBytes - 1) / ChunkBytes;
    unsigned budget = 20;
    while (budget-- && standby.publishCursor < blocks) {
        const unsigned to = standby.publishPeer++;
        if (standby.publishPeer == StandbySlots) {
            standby.publishPeer = 0;
            ++standby.publishCursor;
        }
        if (!(pending & (1u << to))) {
            ++budget;
            continue;
        }
        const unsigned block = standby.publishCursor - (standby.publishPeer == 0 ? 1 : 0);
        const unsigned offset = block * ChunkBytes;
        const unsigned remaining = standby.publishSize - offset;
        SendStandby(to, StandbyChunk, standby.publishSerial, mask, 255, standby.publishSize,
                    offset, standbyCheckpoint[0] + offset, remaining < ChunkBytes ? remaining : ChunkBytes);
    }
    if (standby.publishCursor == blocks) standby.publishCursor = standby.publishPeer = 0;
}
}

static bool StandbyReconnectedToWinner()
{
    if (!standby.enabled || !standby.decision || standby.readyCandidate < 0) return false;
    const auto &winner = standby.peers[standby.readyCandidate].address;
    return standbyListenPort && standbyListenPort == winner.port;
}

static bool TakeStandbyBootstrap(uint ip, ushort networkPort, const uchar *data, int length)
{
    const bool lan = StandbyEqual(data, "UMB2", 4);
    if (ip != LoopbackIp || lan != UNC_DirectMigrationLanTestEnabled() ||
        length != (lan ? sizeof(StandbyLanBootstrap) : sizeof(StandbyBootstrap))) return true;
    MigrationProbeGuard lock;
    StandbyLanBootstrap extended = {};
    StandbyCopy(&extended, data, length);
    const auto &packet = extended.base;
    if (lan && standbyDisarmed) return true;
    if (!standbyListenPort && !standby.enabled) return true;
    if (packet.serial && ntohs(networkPort) != standbyBootSeenPort) {
        standbyBootSeenPort = ntohs(networkPort);
        standbyBootSeenSerial = packet.serial;
        standbyBootLoggedSerial = 0;
    } else if (packet.serial > standbyBootSeenSerial) {
        standbyBootSeenSerial = packet.serial;
    }
    if (!packet.serial || (standbyBootHostPort == ntohs(networkPort) && packet.serial <= standbyBootSerial))
        return true;
    if (!standbyListenPort || ntohs(networkPort) != standbyListenPort)
        standbyBootRejectedReason = "host endpoint";
    else if (standby.vote >= 0 && standby.electionSince && !StandbyReconnectedToWinner())
        standbyBootRejectedReason = "vote already committed";
    else if (packet.host >= StandbySlots || packet.recipient >= StandbySlots ||
             packet.recipient != standbyListenSlot || packet.recipient == packet.host ||
             (packet.mask & ~StandbyMask) || !(packet.mask & (1u << packet.host)) ||
             !(packet.mask & (1u << packet.recipient)))
        standbyBootRejectedReason = "game slot roster";
    else if (packet.ports[packet.host] != standbyListenPort ||
             packet.ports[packet.recipient] != NetDirectSock_Port())
        standbyBootRejectedReason = "roster port";
    else if (packet.xuids[packet.recipient] != standbyListenXuid)
        standbyBootRejectedReason = "player identity";
    else if (lan && StandbyReconnectedToWinner() &&
             (packet.host != standby.readyCandidate || packet.xuids[packet.host] != standby.peers[standby.readyCandidate].xuid))
        standbyBootRejectedReason = "successor identity";
    else
        standbyBootRejectedReason = nullptr;
    if (standbyBootRejectedReason) {
        if (standbyListenPort) standbyBootRejectedSerial = packet.serial;
        return true;
    }

    StandbyRun fresh = {};
    fresh.enabled = true;
    fresh.lan = lan;
    fresh.session = packet.session;
    fresh.self = packet.recipient;
    fresh.host = packet.host;
    fresh.participants = packet.mask;
    fresh.rosterSerial = packet.serial;
    for (unsigned i = 0; i < StandbySlots; ++i) {
        if (!(packet.mask & (1u << i))) continue;
        if (!packet.xuids[i] || !packet.ports[i]) return true;
        fresh.peers[i].xuid = packet.xuids[i];
        const unsigned peerIp = lan ? extended.ips[i] : ip;
        const unsigned role = lan ? extended.roles[i] : 3;
        const unsigned family = lan ? extended.families[i] : 1;
        if (!StandbyLanAddress(peerIp) || (role != 0 && role != 2 && role != 3) ||
            (role && family != 1 && family != 2) ||
            (role == 3 && (family != 1 || peerIp != LoopbackIp)) ||
            ((i == packet.host || i == packet.recipient) && (peerIp != LoopbackIp || family != 1))) return true;
        for (unsigned prev = 0; prev < i; ++prev) {
            if (fresh.peers[prev].xuid == packet.xuids[i]) return true;
        }
        NET_MakeDirectAdr_NotRetail(&fresh.peers[i].address, peerIp, packet.ports[i], NS_CLIENT1);
        fresh.peers[i].role = static_cast<uchar>(role);
        fresh.peers[i].family = static_cast<uchar>(family);
        if (lan) StandbyCopy(fresh.peers[i].token, extended.tokens[i], 16);
    }
    standbyBootHostPort = standbyListenPort;
    standbyBootSerial = packet.serial;
    standbyBootRejectedSerial = 0;
    const unsigned now = timeGetTime();
    if (StandbyReconnectedToWinner()) PreserveStandbySignals(now);
    else if (lan && standby.proposed) {
        standbyDisarmed = true;
        ClearStandby();
        return true;
    }
    if (lan && !fresh.peers[fresh.self].role) {
        ClearStandby();
        return true;
    }
    StandbyUseRoster(fresh, now);
    return true;
}

void UNC_DirectMigrationPlanAck(int slot, unsigned rosterEpoch, unsigned electionEpoch)
{
    MigrationProbeGuard lock;
    if (static_cast<unsigned>(slot) >= StandbySlots || standby.peers[slot].family != 2 ||
        !svs.clients || slot >= svs.clientCount || svs.clients[slot].xuid != standby.peers[slot].xuid ||
        svs.clients[slot].header.state != CS_ACTIVE) return;
    const auto &address = svs.clients[slot].header.netchan.remoteAddress;
    const auto &expected = standby.peers[slot].address;
    if (address.field0_0x0.inaddr == expected.field0_0x0.inaddr && address.port == expected.port)
        StandbyAcceptPlanAck(slot, rosterEpoch, electionEpoch);
}

bool UNC_DirectMigrationLanDonorSawReady()
{
    MigrationProbeGuard lock;
    return standby.enabled && standby.lan && standby.offer && standby.readyCandidate == standby.offered;
}

void UNC_DirectMigrationFrame()
{
    const unsigned now = timeGetTime();
    MigrationProbeGuard lock;
    if (!StandbyTestEnabled() || NetDirect_SplitScreenMatch() || !clientConnections) {
        standbyListenPort = 0;
        if (standby.enabled) ClearStandby();
        retiringStandby = {};
        standbyDisarmed = false;
        ClearStandbyDemotions();
        return;
    }
    const bool active = clientUIActives[0].connectionState == CA_ACTIVE;
    const bool hosting = NetDirect_ServerRunning();
    const netadr_t &server = clientConnections[0].netchan.remoteAddress;
    standbyListenPort = active && !hosting && server.type == NA_IP &&
        server.field0_0x0.inaddr == LoopbackIp ? server.port : 0;
    standbyListenSlot = clientConnections[0].clientNum;
    standbyListenXuid = s_winUserData[0].xuid;
    if (!active && !standby.enabled) {
        standbyBootHostPort = 0;
        standbyBootSerial = 0;
        standbyDisarmed = false;
        ClearStandbyDemotions();
    }

    const bool gameTraffic = standbyListenPort &&
        cls.realtime - clientConnections[0].lastPacketTime < 3000;
    if (standby.lan && gameTraffic && standby.vote < 0 && standby.offered < 0)
        standby.electionSince = 0;
    if (standby.enabled && standby.self != standby.host && standby.frozen &&
        (!standby.lan || (StandbyCrashTestEnabled() && standby.committed && (standby.frozen & (1u << standby.self)))) &&
        !standby.electionSince && !gameTraffic && standby.lastHost && now - standby.lastHost > AliveWindow) {
        standby.electionSince = now;
    }
    // Native activation is the boundary between the elected host and its
    // new authority. The old epoch may still owe Ready and vote retransmits.
    if (hosting && active && standby.enabled && standby.ready) {
        PreserveStandbySignals(now);
        standbyDisarmed = false;
        ClearStandbyDemotions();
        ClearStandby();
    } else if (!standby.decision && StandbyExpired(now)) {
        if (standby.lan) standbyDisarmed = true;
        ClearStandby();
    }
    if (standby.lan && !active && (!standby.electionSince || now - standby.electionSince >= ElectionWindow)) {
        ClearStandby();
        standbyDisarmed = false;
        ClearStandbyDemotions();
        standbyBootHostPort = standbyBootSerial = 0;
    }
    RetryRetiringStandbySignals(now);
    if (hosting && active && !standby.electionSince && !standbyDisarmed) {
        StandbyRun fresh = {};
        const bool viable = StandbyBuildHostRoster(fresh);
        const bool unchanged = viable && StandbySameRoster(fresh);
        standby.stable = unchanged;
        if (!unchanged) {
            StandbyRetireRoster();
            if (standby.lan && standby.proposed) standbyDisarmed = true;
            ClearStandby();
            if (viable && !standbyDisarmed) StandbyNewHostRoster(fresh, now);
        }
    } else if (standby.enabled && !standby.electionSince &&
               (standby.self == standby.host || (!standbyListenPort && !standby.frozen))) {
        StandbyRetireRoster();
        ClearStandby();
    }
    if (standbyBootSeenSerial && standbyBootLoggedSerial != standbyBootSeenSerial) {
        standbyBootLoggedSerial = standbyBootSeenSerial;
        Com_Printf(0, "[migration] standby bootstrap revision %u seen from port %u (expected %u)\n",
                   standbyBootSeenSerial, standbyBootSeenPort, standbyListenPort);
    }
    if (standbyBootRejectedReason && standbyBootRejectedSerial &&
        standbyBootReportedSerial != standbyBootRejectedSerial) {
        standbyBootReportedSerial = standbyBootRejectedSerial;
        Com_Printf(0, "[migration] standby roster revision %u rejected: %s\n",
                   standbyBootRejectedSerial, standbyBootRejectedReason);
    }
    if (!standby.enabled) return;
    standby.testEchoDelay = StandbyTestEchoDelay();
    if (!standby.loggedRoster) {
        standby.loggedRoster = true;
        Com_Printf(0, "[migration] direct standby roster self=%d host=%d mask=%x revision=%u\n",
                   standby.self, standby.host, standby.participants, standby.rosterSerial);
    }
    if (standby.loggedPublishSerial != standby.publishSerial) {
        standby.loggedPublishSerial = standby.publishSerial;
        SaveHeader header;
        StandbyCopy(&header, standbyCheckpoint[0] + (standby.lan ? sizeof(WindowsPrefix) : 0), sizeof(header));
        Com_Printf(0, "[migration] standby checkpoint %u queued (%u bytes) revision=%u checksum=%08x\n",
                   standby.publishSerial, standby.publishSize, standby.rosterSerial, header.saveCheckSum);
    }
    if (standby.loggedSerial != standby.activeSerial) {
        standby.loggedSerial = standby.activeSerial;
        SaveHeader header;
        StandbyCopy(&header, standbyCheckpoint[standby.activeBuffer] + (standby.lan ? sizeof(WindowsPrefix) : 0),
                    sizeof(header));
        Com_Printf(0, "[migration] standby checkpoint %u received (%u bytes) revision=%u checksum=%08x\n",
                   standby.activeSerial, standby.activeSize, standby.rosterSerial, header.saveCheckSum);
    }
    if (standby.electionSince && standby.self != standby.host && standby.vote < 0 &&
        (standby.offered >= 0 || now - standby.electionSince >= 1400)) {
        standby.vote = standby.offered >= 0 ? standby.offered : StandbyBest(now);
    }
    if (standby.lan && !standby.electionSince) {
        StandbySendDiscovery(now);
        if (standby.self == standby.host) {
            StandbyFixPlan(now);
            StandbyAdvancePlan();
            if (!standby.enabled) return;
        }
    }
    StandbyFlushEchoes(now);
    StandbySendControl(now);
    if (standby.self == standby.host) {
        StandbySendChunks(now);
        StandbyOfferWinner(now, StandbyQuality);
    }
}

bool UNC_DirectMigrationCaptureDue()
{
    const unsigned now = timeGetTime();
    MigrationProbeGuard lock;
    if (!standby.enabled || standby.self != standby.host || standby.offer || !standby.stable ||
        now - standby.rosterAt < 2500 || static_cast<int>(now - standby.nextCapture) < 0) return false;
    const unsigned candidates = standby.lan
        ? (standby.committed ? standby.candidates : StandbyNativePeers())
        : standby.participants & ~(1u << standby.host);
    if (!candidates) return false;
    for (unsigned i = 0; i < StandbySlots; ++i) {
        if (!(candidates & (1u << i))) continue;
        if (!StandbyRecent(now, standby.peers[i].seen) ||
            (standby.publishSize && now - standby.publishedAt < 12000 &&
             standby.peers[i].received < standby.publishSerial)) return false;
    }
    standby.nextCapture = now + CaptureInterval;
    return true;
}

bool UNC_DirectMigrationPublish(const void *checkpoint, unsigned size)
{
    const auto *bytes = static_cast<const uchar *>(checkpoint);
    UNC_MigrationListing listing = {};
    if (!StandbyValidate(bytes, size, &listing)) return false;
    MigrationProbeGuard lock;
    if (!standby.enabled || standby.self != standby.host || standby.offer || !standby.stable ||
        !StandbySameListing(listing, standby.listing)) return false;
    if (!standby.lan) standby.frozen = standby.participants & ~(1u << standby.host);
    const unsigned prefixSize = standby.lan ? sizeof(WindowsPrefix) : 0;
    if (prefixSize) StandbyCopy(standbyCheckpoint[0], WindowsPrefix, prefixSize);
    StandbyCopy(standbyCheckpoint[0] + prefixSize, bytes, size);
    if (!++standby.publishSerial) ++standby.publishSerial;
    standby.publishSize = size + prefixSize;
    standby.publishCursor = standby.publishPeer = 0;
    standby.publishedAt = timeGetTime();
    standby.nextControl = standby.publishedAt;
    StandbySendControl(standby.publishedAt);
    return true;
}

bool UNC_DirectMigrationHandoff(bool betterPing)
{
    const unsigned now = timeGetTime();
    bool accepted;
    {
        MigrationProbeGuard lock;
        accepted = StandbyOfferWinner(now, betterPing ? StandbyQuality : StandbyExit);
    }
    if (accepted && !betterPing) UNC_DirectMigrationRetireListing();
    return accepted;
}

bool UNC_DirectMigrationCanLeave()
{
    MigrationProbeGuard lock;
    const unsigned now = timeGetTime();
    if (!standby.enabled || standby.self != standby.host || standby.offer || !standby.stable ||
        !StandbyRecent(now, standby.publishedAt, CheckpointAge) ||
        (standby.lan && !StandbyConsoleCommitDelivered())) return false;
    const int winner = StandbyBest(now);
    return winner >= 0 && standby.peers[winner].received == standby.publishSerial;
}

bool UNC_DirectMigrationManualTransfer()
{
    const unsigned now = timeGetTime();
    MigrationProbeGuard lock;
    return StandbyOfferWinner(now, StandbyManual);
}

bool UNC_DirectMigrationPending()
{
    MigrationProbeGuard lock;
    return standby.enabled && standby.electionSince && !standby.decision;
}

bool UNC_DirectMigrationPoll(UNC_DirectMigrationDecision &decision)
{
    MigrationProbeGuard lock;
    if (!standby.enabled || standby.decision) return false;
    const unsigned now = timeGetTime();
    if (StandbyExpired(now)) return false;
    int candidate = standby.readyCandidate;
    if (candidate < 0 && standby.self != standby.host && standby.vote == standby.self &&
        StandbyCertified(standby.self) &&
        StandbyRecent(now, standby.lastComplete, CheckpointAge)) {
        candidate = standby.self;
        if (standby.lan) {
            standby.claim = true;
            standby.claimAt = now;
            standby.nextControl = now;
            StandbySendControl(now);
        }
    }
    if (candidate < 0) return false;
    standby.decision = true;
    decision.candidate = standby.peers[candidate].address;
    decision.previousHost = standby.peers[standby.host].address;
    decision.sessionInfo = standby.session;
    decision.localWinner = candidate == standby.self;
    decision.plannedQuality = standby.plannedQuality;
    decision.localDonor = standby.self == standby.host;
    decision.checkpoint = decision.localWinner
        ? standbyCheckpoint[standby.activeBuffer] + (standby.lan ? sizeof(WindowsPrefix) : 0)
        : nullptr;
    decision.size = decision.localWinner ? standby.activeSize : 0;
    decision.slot = candidate;
    decision.xuid = standby.peers[candidate].xuid;
    decision.rosterEpoch = standby.lan ? standby.rosterSerial : 0;
    decision.survivorCount = 0;
    for (unsigned i = 0; i < StandbySlots; ++i) {
        if (!(standby.frozen & (1u << i)) &&
            !(standby.plannedQuality && static_cast<int>(i) == standby.host)) continue;
        const auto &peer = standby.peers[i];
        if (static_cast<int>(i) != standby.self && !StandbyRecent(now, peer.seen)) continue;
        auto &member = decision.survivors[decision.survivorCount++];
        member = {static_cast<int>(i), peer.xuid, peer.address};
        member.role = peer.role;
        member.family = peer.family;
        StandbyCopy(member.token, peer.token, sizeof(peer.token));
    }
    bool donorRetained = false;
    for (unsigned i = 0; i < decision.survivorCount; ++i)
        donorRetained |= decision.survivors[i].slot == standby.host;
    Com_Printf(0, "[migration] direct standby selected slot %d (%s), donor retained=%d\n", candidate,
               decision.localWinner ? "local" : "remote", donorRetained);
    return true;
}

void UNC_DirectMigrationReady(bool ready)
{
    MigrationProbeGuard lock;
    if (!standby.enabled || !standby.decision || !StandbyCertified(standby.self)) return;
    if (standby.lan && StandbyExpired(timeGetTime())) return;
    standby.ready = ready;
    if (standby.lan && ready) Com_Printf(0, "[migration] revision 5 Ready from slot %d\n", standby.self);
    standby.nextControl = timeGetTime();
    StandbySendControl(standby.nextControl);
}

void UNC_DirectMigrationReset()
{
    MigrationProbeGuard lock;
    StandbyRetireRoster();
    ClearStandby();
    retiringStandby = {};
    standbyBootHostPort = 0;
    standbyBootSerial = 0;
    standbyBootRejectedSerial = standbyBootReportedSerial = 0;
    standbyDisarmed = false;
    ClearStandbyDemotions();
}
