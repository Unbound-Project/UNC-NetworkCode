#include <winsock2.h>
#include <cassert>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#ifdef UNC_PAIR_F148
#include <bcrypt.h>
extern "C" {
#include "unc_migrate.h"
}
#endif

using uchar = unsigned char;
using uint = unsigned int;
using ushort = unsigned short;
using ulong64 = unsigned long long;

struct XNADDR { uchar ab[37]; };
struct XSESSION_INFO {
    struct { uchar ab[8]; } sessionID;
    XNADDR hostAddress;
    struct { uchar ab[16]; } keyExchangeKey;
};
struct netadr_t { struct { uint inaddr; } field0_0x0; ushort port; int type; };
struct SaveHeader {
    int saveVersion, bodySize, saveCheckSum;
    unsigned networkProtocol;
    bool splitscreen, demoPlayback;
    char description[256];
};
struct client_t {
    struct { int state; struct { netadr_t remoteAddress; } netchan; } header;
    ulong64 xuid;
    int bIsTestClient;
    bool bIsSplitscreenClient, bIsSecondScreenClient;
    int reliableSequence, reliableAcknowledge;
};
struct ClientConnection {
    unsigned clientNum;
    int lastPacketTime;
    struct { netadr_t remoteAddress; } netchan;
};
static ClientConnection localConnection;
static ClientConnection *clientConnections = &localConnection;
static struct { int realtime; } cls;
static struct { bool areWeHost; struct { bool isDedicated; } currentHost; } g_lobbyData;
static struct { int state; } sv;
static struct { int clientCount; client_t *clients; } svs;
static struct { int connectionState; } clientUIActives[1];
static struct { ulong64 xuid; } s_winUserData[1];
static XNADDR g_ourXnaddr;
static uchar g_migrationBuffer[1572864];

static constexpr int CS_ACTIVE = 5, CA_ACTIVE = 10, SS_GAME = 2, NA_IP = 1, NS_CLIENT1 = 0;
static unsigned testTime = 1000;
#define timeGetTime() testTime
struct dvar_t {};
static dvar_t fixtureMode;
static dvar_t *Dvar_FindVar(const char *name)
{
    return strcmp(name, "unc_test_hostmigration") == 0 ? &fixtureMode : nullptr;
}
static const char *Dvar_GetVariantString(dvar_t *) { return "1"; }
static bool nativeHost;
static bool lanTest;
static bool donorFenced;
static unsigned lanFamily[18];
static unsigned lanRole[18];
static unsigned routeIp;
bool UNC_DirectMigrationLanTestEnabled() { return lanTest; }
bool SV_UNCMigrationDonorFenced() { return donorFenced; }
unsigned UNC_DirectMigrationAdmittedFamily(int slot, ulong64 xuid)
{
    return xuid == svs.clients[slot].xuid ? lanFamily[slot] : 0;
}
unsigned UNC_DirectMigrationAdmittedRole(int slot, ulong64 xuid)
{
    return xuid == svs.clients[slot].xuid ? lanRole[slot] : 0;
}
static unsigned NetDirectSock_RouteIp(unsigned) { return routeIp; }
static bool NetDirect_ServerRunning() { return nativeHost; }
static bool NetDirect_SplitScreenMatch() { return false; }
static int NetDirectSock_IsTestLoopback() { return 1; }
static unsigned nextSecret;
static bool NetDirectSock_TestRandom(uchar *data, int size)
{
    memset(data, ++nextSecret, size);
    return true;
}
static bool NetDirect_IsWiiUPeer(unsigned, ushort) { return false; }
static bool UNCVoice_IsRelay(unsigned, ushort) { return false; }
static bool NET_IsDirectAdr_NotRetail(netadr_t *address) { return address->type == NA_IP; }
static void NET_MakeDirectAdr_NotRetail(netadr_t *address, uint ip, ushort port, int)
{
    *address = {{ip}, port, NA_IP};
}
static int socketPort = 4976;
static int NetDirectSock_Port() { return socketPort; }
static void Com_Printf(int, const char *, ...) {}
static int Com_sprintf(char *out, size_t capacity, const char *format, ...)
{
    va_list args;
    va_start(args, format);
    const int result = vsnprintf(out, capacity, format, args);
    va_end(args);
    return result;
}
enum { SV_CMD_RELIABLE = 1 };
struct ReliableCommand { unsigned slot; std::string text; };
static std::vector<ReliableCommand> reliableCommands;
static bool autoAckReliable = true;
static void SV_GameSendServerCommand(unsigned slot, int type, char *text)
{
    assert(type == SV_CMD_RELIABLE);
    reliableCommands.push_back({slot, text});
    auto &client = svs.clients[slot];
    ++client.reliableSequence;
    if (autoAckReliable) client.reliableAcknowledge = client.reliableSequence;
}
struct MigrationProbeGuard {};
struct Datagram { ushort port; std::vector<uchar> bytes; };
static std::vector<Datagram> datagrams;
static int NetDirectSock_Send(uint, ushort port, const uchar *data, int length)
{
    datagrams.push_back({ntohs(port), {data, data + length}});
    return length;
}

#include "unc_migration_listing.h"
static UNC_MigrationListing testListing;
static bool listingValid = true;
static unsigned retiredListings;
void UNC_DirectMigrationRetireListing()
{
    ++retiredListings;
}

bool UNC_DirectMigrationCaptureListing(UNC_MigrationListing &listing)
{
    listing = testListing;
    return listingValid;
}

#ifdef UNC_PAIR_F148
// An independent Windows HMAC implementation checks the Wii U implementation
// while both production protocol state machines construct and verify messages.
void NetDirectMod_Hmac16(const uchar *key, const void *bytes, unsigned length, uchar *tag)
{
    BCRYPT_ALG_HANDLE provider = nullptr;
    BCRYPT_HASH_HANDLE hash = nullptr;
    uchar digest[32];
    assert(BCryptOpenAlgorithmProvider(&provider, BCRYPT_SHA256_ALGORITHM, nullptr,
                                       BCRYPT_ALG_HANDLE_HMAC_FLAG) == 0);
    assert(BCryptCreateHash(provider, &hash, nullptr, 0, const_cast<uchar *>(key), 16, 0) == 0);
    assert(BCryptHashData(hash, const_cast<uchar *>(static_cast<const uchar *>(bytes)), length, 0) == 0);
    assert(BCryptFinishHash(hash, digest, sizeof(digest), 0) == 0);
    assert(BCryptDestroyHash(hash) == 0);
    assert(BCryptCloseAlgorithmProvider(provider, 0) == 0);
    memcpy(tag, digest, 16);
}
#else
void NetDirectMod_Hmac16(const uchar *, const void *, unsigned, uchar *tag)
{
    memset(tag, 0, 16);
}
#endif

// NOT RETAIL (2026-12-05): the host build gate. The fixture host is this build.
static bool testHostVersionCurrent = true;
bool UNC_NetHostVersionCurrent()
{
    return testHostVersionCurrent;
}
void UNC_NetAnnounceHostVersion()
{
}

#include "../Game/Client/Executable/modules/net_direct_pc/net_direct_standby.inc"

#ifdef UNC_PAIR_F148
static std::vector<Datagram> followerDatagrams;
static std::vector<std::string> followerReliable;
static ulong64 followerXuid;

extern "C" int mig_env_send(U32, U32 port, const U8 *bytes, int length)
{
    followerDatagrams.push_back({static_cast<ushort>(port), {bytes, bytes + length}});
    return 1;
}

extern "C" void mig_env_reliable(const char *text) { followerReliable.emplace_back(text); }
extern "C" int mig_env_test_mode() { return 1; }
extern "C" int mig_env_crash_test() { return 0; }
extern "C" int mig_env_host(U32 ip, U32 port) { return ip == 0xc0a8010aU && port == 4976; }
extern "C" int mig_env_self() { return -1; }
extern "C" int mig_env_is_me(U64 xuid) { return xuid == followerXuid; }

static void DeliverReliableToFollower(const std::string &text)
{
    char line[128];
    assert(strcpy_s(line, text.c_str()) == 0);
    const char *words[StandbySlots + 8];
    char *next = nullptr;
    const char *opcode = strtok_s(line, " ", &next);
    assert(opcode && strcmp(opcode, "T") == 0);
    int count = 0;
    for (const char *word = strtok_s(nullptr, " ", &next); word; word = strtok_s(nullptr, " ", &next)) {
        assert(count < sizeof(words) / sizeof(words[0]));
        words[count++] = word;
    }
    assert(mig_command(count, words, testTime) == MIG_OK);
}

static void DeliverToFollower(const Datagram &packet, unsigned sender)
{
    const auto &peer = standby.peers[sender];
    assert(mig_receive(ntohl(peer.lanIp), peer.address.port, packet.bytes.data(),
                       static_cast<int>(packet.bytes.size()), testTime) == 1);
    assert(mig_last() == MIG_OK);
}

static void DeliverControlToFollower(StandbyOp op, ushort port, unsigned sender)
{
    for (const auto &packet : datagrams) {
        if (packet.port == port && packet.bytes.size() == sizeof(StandbyPacket) + 16 &&
            packet.bytes[14] == op) {
            DeliverToFollower(packet, sender);
            return;
        }
    }
    assert(false);
}

static void ReceiveFollowerDatagram(const Datagram &packet, unsigned follower)
{
    const auto &address = standby.peers[follower].address;
    assert(TakeStandby(address.field0_0x0.inaddr, htons(address.port), packet.bytes.data(),
                       static_cast<int>(packet.bytes.size())));
}

static void ReceiveFollowerControl(StandbyOp op, unsigned follower)
{
    for (const auto &packet : followerDatagrams) {
        if (packet.port == standby.peers[standby.self].address.port &&
            packet.bytes.size() == sizeof(StandbyPacket) + 16 && packet.bytes[14] == op) {
            ReceiveFollowerDatagram(packet, follower);
            return;
        }
    }
    assert(false);
}
#endif

static bool SentControl(StandbyOp operation, ushort port, const XSESSION_INFO &session)
{
    for (const auto &datagram : datagrams) {
        if (datagram.port != port || datagram.bytes.size() != sizeof(StandbyPacket) + 16) continue;
        StandbyPacket packet;
        memcpy(&packet, datagram.bytes.data(), sizeof(packet));
        if (packet.op == operation && memcmp(packet.session, session.sessionID.ab, sizeof(packet.session)) == 0)
            return true;
    }
    return false;
}

static void ReceiveControl(unsigned sender, StandbyOp operation, unsigned serial, unsigned mask,
                           unsigned candidate = 255, unsigned total = 0, unsigned offset = 0)
{
    StandbyRun source = standby;
    source.self = sender;
    const auto &endpoint = source.peers[sender].address;
    const auto before = datagrams.size();
    SendStandbyFor(source, standby.self, operation, serial, mask, candidate, total, offset, nullptr, 0);
    assert(datagrams.size() == before + 1);
    const auto packet = datagrams.back();
    assert(TakeStandby(endpoint.field0_0x0.inaddr, htons(endpoint.port),
                       packet.bytes.data(), static_cast<int>(packet.bytes.size())));
}

struct Checkpoint {
    SaveHeader header;
    uchar body[13 * MigrationCheckpoint::SegmentCount];
};

static Checkpoint MakeCheckpoint(const UNC_MigrationListing &listing)
{
    Checkpoint checkpoint = {};
    checkpoint.header.saveVersion = MigrationCheckpoint::SaveVersion;
    checkpoint.header.networkProtocol = MigrationCheckpoint::NetworkProtocol;
    checkpoint.header.bodySize = sizeof(checkpoint.body);
    assert(UNC_MigrationListingCodec::Encode(checkpoint.header.description, listing));
    for (unsigned i = 0; i < sizeof(checkpoint.body); i += 13) {
        checkpoint.body[i] = 13;
        checkpoint.body[i + 4] = 5;
        checkpoint.body[i + 8] = 0x12;
        checkpoint.body[i + 10] = 0x11;
    }
    return checkpoint;
}

static unsigned CheckpointSize(const Checkpoint &checkpoint)
{
    return sizeof(checkpoint.header) + sizeof(checkpoint.body);
}

static void TestWiiUFollower(client_t (&clients)[3])
{
    constexpr unsigned host = 0, candidate = 1, follower = 2;
    constexpr unsigned candidateMask = 1u << candidate;
    constexpr unsigned followerMask = 1u << follower;
    constexpr unsigned voters = candidateMask | followerMask;
    constexpr ushort candidatePort = 4977, followerPort = 4978;
    const auto lanHostIp = htonl(0xc0a8010a);
    const auto wiiUIp = htonl(0xc0a80114);

    UNC_DirectMigrationReset();
    lanTest = true;
    routeIp = lanHostIp;
    lanFamily[candidate] = 1;
    lanRole[candidate] = 3;
    lanFamily[follower] = 2;
    lanRole[follower] = 2;
    socketPort = 4976;
    localConnection.clientNum = host;
    clients[host].header.state = CS_ACTIVE;
    NET_MakeDirectAdr_NotRetail(&clients[follower].header.netchan.remoteAddress,
                               wiiUIp, followerPort, NS_CLIENT1);
    StandbyRun roster = {};
    assert(StandbyBuildHostRoster(roster));
    assert(roster.peers[follower].role == 2 && roster.peers[follower].address.port == followerPort);
    assert(StandbyNewHostRoster(roster, testTime));
    const unsigned epoch = standby.rosterSerial;

    datagrams.clear();
    reliableCommands.clear();
    StandbySendBootstrap();
    assert(datagrams.size() == 1 && datagrams[0].port == candidatePort);
    assert(datagrams[0].bytes.size() == sizeof(StandbyLanBootstrap));
    assert(memcmp(datagrams[0].bytes.data(), "UMB2", 4) == 0);
    assert(reliableCommands.size() == 6);
    for (const auto &command : reliableCommands) assert(command.slot == follower);
    assert(reliableCommands[0].text.find("T uncmig 2 0 ") == 0);
    const auto revision = std::to_string(epoch);
    assert(reliableCommands[1].text == "T uncmigs " + revision + " 0 0000000000000064 1 3 192.168.1.10 4976");
    assert(reliableCommands[2].text == "T uncmigs " + revision + " 1 0000000000000065 1 3 192.168.1.10 4977");
    assert(reliableCommands[3].text == "T uncmigs " + revision + " 2 0000000000000066 2 2 192.168.1.20 4978");
    assert(reliableCommands[4].text == "T uncmige " + revision + " 3");
    const std::string tokenPrefix = "T uncmigt " + revision + " 2 ";
    assert(reliableCommands[5].text.find(tokenPrefix) == 0);
    assert(reliableCommands[5].text.size() == tokenPrefix.size() + 32);
#ifdef UNC_PAIR_F148
    mig_reset();
    followerXuid = clients[follower].xuid;
    for (const auto &command : reliableCommands) DeliverReliableToFollower(command.text);
    assert(mig_state() == MIG_STANDBY && mig_status[MIG_ST_EPOCH] == epoch);
    puts("PASS Windows reliable bootstrap accepted by F148");
#endif

    testTime += DiscoveryWarmup;
    datagrams.clear();
    StandbySendDiscovery(testTime);
    assert(datagrams.size() == 2 && datagrams[0].port == candidatePort && datagrams[1].port == followerPort);
    auto probeReply = datagrams[0].bytes;
    assert(probeReply.size() == 19 && memcmp(probeReply.data(), "UMR1", 4) == 0);
    assert(probeReply[12] == host && probeReply[13] == candidate && probeReply[14] == 0);
    probeReply[12] = static_cast<uchar>(candidate);
    probeReply[13] = static_cast<uchar>(host);
    probeReply[14] = 1;
    assert(TakeStandby(LoopbackIp, htons(followerPort), probeReply.data(), static_cast<int>(probeReply.size())));
    assert(!StandbyReachMask(testTime));
    assert(TakeStandby(LoopbackIp, htons(candidatePort), probeReply.data(), static_cast<int>(probeReply.size())));
    assert(StandbyReachMask(testTime) == candidateMask);
    ReceiveControl(candidate, StandbyReach, epoch, 1u << host);
    ReceiveControl(follower, StandbyReach, epoch - 1, candidateMask);
    StandbyFixPlan(testTime);
    assert(!standby.proposed && !standby.peers[follower].reachAt);
    ReceiveControl(follower, StandbyReach, epoch, 0);
    assert(standby.peers[follower].reachAt == testTime && standby.peers[follower].reachMask == 0);
    StandbyFixPlan(testTime);
    assert(!standby.proposed);

    standby.stable = true;
    const auto checkpoint = MakeCheckpoint(standby.listing);
    assert(UNC_DirectMigrationCaptureDue());
    assert(UNC_DirectMigrationPublish(&checkpoint, CheckpointSize(checkpoint)));
    datagrams.clear();
    StandbySendChunks(testTime);
    assert(datagrams.size() == 1 && datagrams[0].port == candidatePort);
    const auto chunkBytes = datagrams[0].bytes;
    StandbyPacket chunk;
    memcpy(&chunk, chunkBytes.data(), sizeof(chunk));
    assert(chunk.op == StandbyChunk && chunk.mask == candidateMask && chunk.serial == 1);
    assert(chunk.total == CheckpointSize(checkpoint) + sizeof(WindowsPrefix));
    assert(memcmp(chunkBytes.data() + sizeof(chunk), WindowsPrefix, sizeof(WindowsPrefix)) == 0);

    const StandbyRun donor = standby;
    standby.self = candidate;
    auto badPrefix = chunkBytes;
    badPrefix[sizeof(chunk)] = 'X';
    NetDirectMod_Hmac16(standby.session.keyExchangeKey.ab, badPrefix.data(),
                        static_cast<unsigned>(badPrefix.size()) - 16, badPrefix.data() + badPrefix.size() - 16);
    assert(TakeStandby(LoopbackIp, htons(4976), badPrefix.data(), static_cast<int>(badPrefix.size())));
    assert(!standby.activeSerial);
    datagrams.clear();
    assert(TakeStandby(LoopbackIp, htons(4976), chunkBytes.data(), static_cast<int>(chunkBytes.size())));
    assert(standby.activeSerial == 1 && standby.activeSize == CheckpointSize(checkpoint));
    assert(SentControl(StandbyAck, 4976, standby.session));
    const auto checkpointAck = datagrams.back().bytes;
    const unsigned activeBuffer = standby.activeBuffer;
    standby = donor;
    ReceiveControl(follower, StandbyAck, 1, 0);
    assert(!standby.peers[follower].received);
    assert(TakeStandby(LoopbackIp, htons(candidatePort), checkpointAck.data(), static_cast<int>(checkpointAck.size())));
    assert(standby.peers[candidate].received == 1);
    const StandbyRun beforePlan = standby;
    StandbyFixPlan(testTime);
    assert(standby.proposed && standby.first == candidate && standby.frozen == candidateMask);

    standby = beforePlan;
#ifdef UNC_PAIR_F148
    followerDatagrams.clear();
    mig_frame(testTime, 1);
    const StandbyRun candidateProbe = standby;
    standby.self = candidate;
    datagrams.clear();
    for (const auto &packet : followerDatagrams) {
        if (packet.port == candidatePort && packet.bytes.size() == 19) {
            ReceiveFollowerDatagram(packet, follower);
            assert(datagrams.size() == 1 && datagrams[0].port == followerPort);
            DeliverToFollower(datagrams[0], candidate);
            break;
        }
    }
    assert(datagrams.size() == 1);
    standby = candidateProbe;
    followerDatagrams.clear();
    testTime += 1000;
    mig_frame(testTime, 1);
    ReceiveFollowerControl(StandbyReach, follower);
    assert(standby.peers[follower].reachMask == candidateMask);
#else
    ReceiveControl(follower, StandbyReach, epoch, candidateMask);
#endif
    reliableCommands.clear();
    StandbyFixPlan(testTime);
    StandbySendWiiUPlan();
    assert(standby.proposed && standby.first == candidate && standby.candidates == candidateMask);
    assert(standby.frozen == voters);
    const unsigned election = standby.electionEpoch;
    const auto electionText = std::to_string(election);
    assert(reliableCommands.size() == 1 && reliableCommands[0].slot == follower);
    assert(reliableCommands[0].text == "T uncmigf " + revision + " " + electionText + " 00000006 1 1");
    ReceiveControl(candidate, StandbyPlanAck, election, 0, 255, 0, epoch);
    UNC_DirectMigrationPlanAck(follower, epoch, election + 1);
    StandbyAdvancePlan();
    assert(!standby.committed && standby.planAcks == candidateMask);
#ifdef UNC_PAIR_F148
    followerReliable.clear();
    DeliverReliableToFollower(reliableCommands[0].text);
    assert(followerReliable.size() == 1 && followerReliable[0] == "uncmigfa " + revision + " " + electionText);
    unsigned acknowledgedRoster = 0, acknowledgedElection = 0;
    assert(sscanf_s(followerReliable[0].c_str(), "uncmigfa %u %u", &acknowledgedRoster, &acknowledgedElection) == 2);
    UNC_DirectMigrationPlanAck(follower, acknowledgedRoster, acknowledgedElection);
#else
    UNC_DirectMigrationPlanAck(follower, epoch, election);
#endif
    autoAckReliable = false;
    StandbyAdvancePlan();
    StandbySendWiiUPlan();
    assert(standby.committed && standby.planAcks == voters);
    assert(reliableCommands.size() == 2 &&
           reliableCommands[1].text == "T uncmigfc " + revision + " " + electionText);

    assert(!UNC_DirectMigrationHandoff(false));
    donorFenced = true;
    assert(!UNC_DirectMigrationHandoff(false));
#ifdef UNC_PAIR_F148
    DeliverReliableToFollower(reliableCommands[1].text);
    puts("PASS F148 Reach and reliable PlanAck accepted by Windows, Commit accepted by F148");
#endif
    clients[follower].reliableAcknowledge = clients[follower].reliableSequence;
    autoAckReliable = true;
    datagrams.clear();
    assert(UNC_DirectMigrationHandoff(false));
    assert(SentControl(StandbyOffer, followerPort, standby.session));
    assert(SentControl(StandbyOffer, candidatePort, standby.session));
#ifdef UNC_PAIR_F148
    DeliverControlToFollower(StandbyOffer, followerPort, host);
    assert(mig_pending());
    followerDatagrams.clear();
    mig_frame(testTime, 1);
#endif

    standby.self = candidate;
    standby.offer = false;
    standby.offered = -1;
    standby.electionSince = 0;
    standby.activeBuffer = activeBuffer;
    standby.activeSerial = 1;
    standby.activeSize = CheckpointSize(checkpoint);
    standby.lastComplete = testTime;
    ReceiveControl(host, StandbyOffer, election, voters, candidate);
    assert(standby.offered == candidate && standby.electionSince == testTime);
    standby.vote = candidate;
    UNC_DirectMigrationDecision decision = {};
    assert(!UNC_DirectMigrationPoll(decision));
    ReceiveControl(follower, StandbyVote, election + 1, voters, candidate);
    assert(!UNC_DirectMigrationPoll(decision));
#ifdef UNC_PAIR_F148
    ReceiveFollowerControl(StandbyVote, follower);
#else
    ReceiveControl(follower, StandbyVote, election, voters, candidate);
#endif
    datagrams.clear();
    assert(UNC_DirectMigrationPoll(decision) && decision.localWinner && decision.slot == candidate);
    assert(decision.size == CheckpointSize(checkpoint));
    assert(memcmp(decision.checkpoint, &checkpoint, decision.size) == 0);
    assert(decision.rosterEpoch == epoch && decision.survivorCount == 2);
    assert(decision.survivors[1].slot == follower && decision.survivors[1].family == 2 &&
           decision.survivors[1].role == 2 &&
           memcmp(decision.survivors[1].token, standby.peers[follower].token, 16) == 0);
    assert(SentControl(StandbyClaim, followerPort, standby.session));
#ifdef UNC_PAIR_F148
    DeliverControlToFollower(StandbyVote, followerPort, candidate);
    DeliverControlToFollower(StandbyClaim, followerPort, candidate);
    MigDecision followerDecision = {};
    assert(mig_pending() && !mig_decision(&followerDecision));
#endif
    datagrams.clear();
    UNC_DirectMigrationReady(true);
    assert(SentControl(StandbyReady, followerPort, standby.session));
#ifdef UNC_PAIR_F148
    DeliverControlToFollower(StandbyReady, followerPort, candidate);
    assert(mig_decision(&followerDecision) && !mig_decision(&followerDecision));
    assert(followerDecision.slot == candidate && followerDecision.port == candidatePort &&
           followerDecision.ip == ntohl(lanHostIp) && followerDecision.xuid == decision.xuid &&
           memcmp(followerDecision.session, decision.sessionInfo.sessionID.ab, 8) == 0);
    const auto &member = decision.survivors[1];
    constexpr unsigned challenge = 0x12345678;
    uchar proofInput[40] = {'u', 'n', 'c', 'm', 'i', 'g', '1'};
    memcpy(proofInput + 7, decision.sessionInfo.sessionID.ab, 8);
    memcpy(proofInput + 15, &decision.rosterEpoch, 4);
    proofInput[19] = static_cast<uchar>(member.slot);
    memcpy(proofInput + 20, &member.xuid, 8);
    memcpy(proofInput + 28, &challenge, 4);
    memcpy(proofInput + 32, &decision.xuid, 8);
    uchar expectedTag[16];
    char proof[33], expectedProof[33];
    NetDirectMod_Hmac16(member.token, proofInput, sizeof(proofInput), expectedTag);
    StandbyHex(expectedProof, expectedTag, sizeof(expectedTag));
    assert(mig_proof(challenge, testTime, proof) && strcmp(proof, expectedProof) == 0);
    puts("PASS Windows counted the real F148 Vote, then F148 accepted Vote, Claim and Ready and produced the matching challenge proof");
#endif

    standby = beforePlan;
    standby.peers[follower].reachAt = 0;
    StandbyFixPlan(standby.rosterAt + DiscoveryDeadline - 1);
    assert(standby.rosterSerial == epoch && standby.peers[follower].role == 2);
    StandbyFixPlan(standby.rosterAt + DiscoveryDeadline);
    assert(standby.rosterSerial == epoch + 1 && standby.peers[follower].role == 0 &&
           standby.peers[candidate].role == 3 && !standby.proposed);
    const auto nextRevision = std::to_string(standby.rosterSerial);
    reliableCommands.clear();
    StandbySendBootstrap();
    assert(reliableCommands.size() == 5);
    assert(reliableCommands[3].text == "T uncmigs " + nextRevision + " 2 0000000000000066 2 0 192.168.1.20 4978");
    assert(reliableCommands[4].text == "T uncmige " + nextRevision + " 3");
    StandbyRun sameSeats = {};
    assert(StandbyBuildHostRoster(sameSeats) && sameSeats.peers[follower].role == 0);
    ++clients[follower].xuid;
    StandbyRun changedXuid = {};
    assert(StandbyBuildHostRoster(changedXuid) && changedXuid.peers[follower].role == 2);
}

static void TestRepeatedTakeover(StandbyRun previous, client_t (&clients)[3])
{
    const auto loopback = htonl(0x7f000001);
    const int successor = 1, follower = 2;
    const ushort successorPort = 4977, followerPort = 4978;
    previous.self = successor;
    StandbyUseRoster(previous, testTime);
    standby.electionSince = testTime;
    standby.decision = true;
    standby.frozen = 6;
    standby.vote = successor;
    standby.peers[follower].vote = successor;
    standby.peers[follower].voteMask = 6;
    standby.activeSerial = 6;
    UNC_DirectMigrationReady(true);
    assert(standby.ready);

    // Model loss of the first announcement. A native-ready successor can
    // start serving without waiting for the old control messages to expire.
    datagrams.clear();
    socketPort = successorPort;
    localConnection.clientNum = successor;
    nativeHost = true;
    clientUIActives[0].connectionState = CA_ACTIVE;
    clients[0].header.state = 0;
    clients[follower].header.state = 0;
    UNC_DirectMigrationFrame();
    assert(!standby.enabled && retiringStandby.ready);
    assert(SentControl(StandbyReady, followerPort, previous.session));
    assert(SentControl(StandbyVote, followerPort, previous.session));

    clients[follower].header.state = CS_ACTIVE;
    testTime += ControlInterval;
    datagrams.clear();
    UNC_DirectMigrationFrame();
    assert(standby.host == successor && standby.self == successor && standby.participants == 6);
    assert(!StandbyEqual(standby.session.sessionID.ab, previous.session.sessionID.ab, 8));
    assert(SentControl(StandbyReady, followerPort, previous.session));
    const auto successorAnnouncements = datagrams;
    std::vector<uchar> newBoot;
    for (const auto &packet : datagrams) {
        if (packet.port == followerPort && packet.bytes.size() == sizeof(StandbyBootstrap))
            newBoot = packet.bytes;
    }
    assert(!newBoot.empty());

    // Publishing uses fresh readiness and a fresh checkpoint serial, with
    // the predecessor excluded from the new electorate.
    testTime += 2500;
    UNC_DirectMigrationFrame();
    standby.peers[follower].seen = testTime;
    assert(UNC_DirectMigrationCaptureDue());
    const auto checkpoint = MakeCheckpoint(standby.listing);
    datagrams.clear();
    assert(UNC_DirectMigrationPublish(&checkpoint, CheckpointSize(checkpoint)));
    StandbySendChunks(testTime);
    assert(standby.frozen == (1u << follower) && standby.publishSerial == 1);
    const auto replacementSession = standby.session;
    const auto replacementCheckpoint = datagrams;

    // A committed follower must keep the previous election until native
    // reconnect reaches the exact elected socket, then adopt its new epoch.
    previous.self = follower;
    StandbyUseRoster(previous, testTime);
    standby.electionSince = testTime;
    standby.frozen = 6;
    standby.vote = successor;
    nativeHost = false;
    socketPort = followerPort;
    standbyListenPort = 4976;
    standbyListenSlot = follower;
    standbyListenXuid = 102;
    UNC_DirectMigrationDecision following = {};
    assert(!UNC_DirectMigrationPoll(following));
    for (const auto &packet : successorAnnouncements) {
        if (packet.port == followerPort && packet.bytes.size() == sizeof(StandbyPacket) + 16)
            assert(TakeStandby(loopback, htons(successorPort), packet.bytes.data(), packet.bytes.size()));
    }
    assert(UNC_DirectMigrationPoll(following) && !following.localWinner && following.slot == successor);
    assert(TakeStandby(loopback, htons(successorPort), newBoot.data(), newBoot.size()));
    assert(standby.host == 0);
    standbyListenPort = successorPort;
    assert(TakeStandby(loopback, htons(successorPort), newBoot.data(), newBoot.size()));
    assert(standby.host == successor && standby.self == follower && !standby.electionSince);
    assert(StandbyEqual(standby.session.sessionID.ab, replacementSession.sessionID.ab, 8));
    assert(retiringStandby.vote == successor && !retiringStandby.ready);

    datagrams.clear();
    RetryRetiringStandbySignals(testTime);
    assert(SentControl(StandbyVote, successorPort, previous.session));
    datagrams.clear();
    RetryRetiringStandbySignals(testTime + ElectionWindow);
    assert(datagrams.empty() && !retiringStandby.enabled);

    for (const auto &packet : replacementCheckpoint) {
        if (packet.port == followerPort)
            assert(TakeStandby(loopback, htons(successorPort), packet.bytes.data(), packet.bytes.size()));
    }
    assert(standby.activeSerial == 1 && standby.frozen == (1u << follower));
    localConnection.clientNum = follower;
    NET_MakeDirectAdr_NotRetail(&localConnection.netchan.remoteAddress, loopback, successorPort, NS_CLIENT1);
    s_winUserData[0].xuid = 102;
    testTime += AliveWindow + 1;
    cls.realtime = testTime;
    UNC_DirectMigrationFrame();
    testTime += 1400;
    UNC_DirectMigrationFrame();
    UNC_DirectMigrationDecision second = {};
    assert(UNC_DirectMigrationPoll(second) && second.localWinner && second.slot == follower);
    assert(second.previousHost.port == successorPort && second.survivorCount == 1);
}


// HOLDPLAN-20261215: a player joins after the plan was committed. The host and the voter keep the committed plan
// for a handoff while the new roster agrees on its own plan, then switch to the new one.
static void TestHeldPlan(client_t (&clients)[3])
{
    const uint loopback = htonl(0x7f000001);
    UNC_DirectMigrationReset();
    lanTest = true;
    donorFenced = false;
    listingValid = true;
    for (unsigned i = 0; i < 3; ++i) {
        clients[i] = {};
        clients[i].xuid = 100 + i;
        clients[i].header.state = CS_ACTIVE;
        NET_MakeDirectAdr_NotRetail(&clients[i].header.netchan.remoteAddress, loopback, 4976 + i, NS_CLIENT1);
        lanFamily[i] = 1;
        lanRole[i] = 3;
    }
    svs = {2, clients};
    socketPort = 4976;
    localConnection.clientNum = 0;
    nativeHost = true;
    clientUIActives[0].connectionState = CA_ACTIVE;
    NET_MakeDirectAdr_NotRetail(&localConnection.netchan.remoteAddress, loopback, 4976, NS_CLIENT1);
    localConnection.netchan.remoteAddress.type = 0;   // the host's own connection is not a direct peer

    // Host: revision A with the candidate in slot 1, committed.
    StandbyRun held = {};
    assert(StandbyBuildHostRoster(held) && held.participants == 3 && held.lan);
    assert(StandbyNewHostRoster(held, testTime));
    datagrams.clear();
    StandbySendBootstrap();
    assert(datagrams.size() == 1 && datagrams[0].port == 4977);
    const auto bootHeld = datagrams[0];
    standby.proposed = standby.committed = standby.stable = true;
    standby.frozen = standby.candidates = 2;
    standby.first = 1;
    standby.electionEpoch = standby.rosterSerial;
    const StandbyRun hostHeld = standby;

    // A third player joins: the committed plan still fits, a player in it changing does not.
    svs.clientCount = 3;
    StandbyRun fresh = {};
    assert(StandbyBuildHostRoster(fresh) && fresh.participants == 7);
    assert(StandbyHeldPlanFits(fresh));
    clients[1].xuid = 999;
    StandbyRun changed = {};
    assert(StandbyBuildHostRoster(changed) && !StandbyHeldPlanFits(changed));
    clients[1].xuid = 101;

    // The host frame keeps revision A and builds revision B beside it.
    UNC_DirectMigrationFrame();
    assert(standby.enabled && standby.rosterSerial == hostHeld.rosterSerial && standby.stable && standby.committed);
    assert(pendingStandby.enabled && pendingStandby.participants == 7 &&
           pendingStandby.rosterSerial > hostHeld.rosterSerial);
    assert(!StandbyEqual(pendingStandby.session.sessionID.ab, standby.session.sessionID.ab, 8));
    assert(pendingCheckpoint != standbyCheckpoint && pendingChunks != standbyChunks);
    const StandbyRun hostPending = pendingStandby;
    datagrams.clear();
    StandbySwapPending();
    StandbySendBootstrap();
    StandbySwapPending();
    std::vector<uchar> bootPending;
    for (const auto &packet : datagrams) {
        if (packet.port == 4977 && packet.bytes.size() == sizeof(StandbyLanBootstrap)) bootPending = packet.bytes;
    }
    assert(!bootPending.empty());

    // A handoff under A needs the voter to answer under B and still send under A 700 ms later.
    standby.peers[1].seen = 0;
    assert(!StandbyHeldVotersConfirmed(testTime));
    pendingStandby.peers[1].firstSeen = testTime;
    standby.peers[1].seen = testTime + 300;
    assert(!StandbyHeldVotersConfirmed(testTime + 400));
    standby.peers[1].seen = testTime + 800;
    assert(StandbyHeldVotersConfirmed(testTime + 900));
    assert(!StandbyHeldVotersConfirmed(testTime + 2400));
    pendingStandby.committed = true;
    assert(!StandbyHeldVotersConfirmed(testTime + 900));
    pendingStandby.committed = false;

    // The same match next frame: both runs stay.
    UNC_DirectMigrationFrame();
    assert(standby.rosterSerial == hostHeld.rosterSerial && pendingStandby.enabled && standby.stable);
    assert(pendingStandby.rosterSerial == hostPending.rosterSerial && pendingStandby.stable);

    // B's plan is committed: the host retires A and switches to B.
    pendingStandby.committed = true;
    datagrams.clear();
    UNC_DirectMigrationFrame();
    assert(!pendingStandby.enabled && standby.rosterSerial == hostPending.rosterSerial);
    assert(SentControl(StandbyRetire, 4977, hostHeld.session));

    // Peer in slot 1: it votes in A and takes B's roster as the pending one.
    ClearStandby();
    ClearPendingStandby();
    nativeHost = false;
    socketPort = 4977;
    standbyListenPort = 4976;
    standbyListenSlot = 1;
    standbyListenXuid = 101;
    standbyBootHostPort = standbyBootSerial = 0;
    assert(TakeStandby(loopback, htons(4976), bootHeld.bytes.data(), static_cast<int>(bootHeld.bytes.size())));
    assert(standby.enabled && standby.self == 1 && standby.rosterSerial == hostHeld.rosterSerial);
    standby.proposed = standby.committed = true;
    standby.frozen = standby.candidates = 2;
    standby.first = 1;
    standby.electionEpoch = standby.rosterSerial;
    assert(TakeStandby(loopback, htons(4976), bootPending.data(), static_cast<int>(bootPending.size())));
    assert(standby.rosterSerial == hostHeld.rosterSerial && standby.committed);
    assert(pendingStandby.enabled && pendingStandby.rosterSerial == hostPending.rosterSerial &&
           pendingStandby.self == 1 && pendingStandby.participants == 7);

    // Packets go to the run whose session they carry.
    datagrams.clear();
    SendStandbyFor(hostPending, 1, StandbyHello, 0, 0, 255, 0, 0, nullptr, 0);
    assert(datagrams.size() == 1);
    assert(TakeStandby(loopback, htons(4976), datagrams[0].bytes.data(), static_cast<int>(datagrams[0].bytes.size())));
    assert(pendingStandby.peers[0].firstSeen == testTime && pendingStandby.peers[0].seen == testTime);
    assert(!standby.peers[0].seen);
    datagrams.clear();
    SendStandbyFor(hostHeld, 1, StandbyHello, 0, 0, 255, 0, 0, nullptr, 0);
    assert(datagrams.size() == 1);
    assert(TakeStandby(loopback, htons(4976), datagrams[0].bytes.data(), static_cast<int>(datagrams[0].bytes.size())));
    assert(standby.peers[0].seen == testTime);

    // An Offer under A drops B.
    const StandbyRun savedHeld = standby, savedPending = pendingStandby;
    localConnection.clientNum = 1;
    localConnection.netchan.remoteAddress.type = NA_IP;
    localConnection.lastPacketTime = cls.realtime = static_cast<int>(testTime);
    s_winUserData[0].xuid = 101;
    standby.offered = 1;
    UNC_DirectMigrationFrame();
    assert(standby.rosterSerial == hostHeld.rosterSerial && !pendingStandby.enabled);
    standby = savedHeld;
    pendingStandby = savedPending;

    // B's Commit reached this peer: it drops A and keeps B.
    pendingStandby.committed = true;
    UNC_DirectMigrationFrame();
    assert(standby.enabled && standby.rosterSerial == hostPending.rosterSerial && !pendingStandby.enabled);

    lanTest = false;
    nativeHost = false;
    UNC_DirectMigrationReset();
}

int main()
{
    client_t clients[3] = {};
    for (int i = 0; i < 3; ++i) {
        clients[i].xuid = 100 + i;
        clients[i].header.state = CS_ACTIVE;
        NET_MakeDirectAdr_NotRetail(&clients[i].header.netchan.remoteAddress,
                                    htonl(0x7f000001), 4976 + i, NS_CLIENT1);
    }
    g_lobbyData.areWeHost = true;
    sv.state = SS_GAME;
    svs = {2, clients};

    StandbyRun first = {};
    assert(StandbyBuildHostRoster(first) && first.participants == 3);
    assert(StandbyRandomSession(first.session));
    first.rosterSerial = 1;
    StandbyUseRoster(first, testTime);

    StandbyRun unchanged = {};
    assert(StandbyBuildHostRoster(unchanged) && StandbySameRoster(unchanged));
    testListing.advertised = true;
    strcpy_s(testListing.name, "Fixture");
    testListing.name[sizeof(testListing.name) - 1] = 42; // Unserialized string tail.
    strcpy_s(testListing.pin, "1234");
    StandbyRun privateLobby = {};
    assert(StandbyBuildHostRoster(privateLobby) && !StandbySameRoster(privateLobby));
    listingValid = false;
    assert(!StandbyBuildHostRoster(unchanged));
    listingValid = true;

    StandbySendBootstrap();
    const auto firstBoot = datagrams.back();
    svs.clientCount = 3;
    StandbyRun expanded = {};
    assert(StandbyBuildHostRoster(expanded) && expanded.participants == 7);
    assert(StandbyRandomSession(expanded.session));
    expanded.rosterSerial = 2;
    StandbyUseRoster(expanded, testTime);
    datagrams.clear();
    StandbySendBootstrap();
    assert(datagrams.size() == 2 && datagrams[0].port == 4977 && datagrams[1].port == 4978);
    const auto secondBoot = datagrams[0];

    standby.testEchoDelay = 150;
    datagrams.clear();
    StandbyQueueEcho(1, 800, testTime);
    StandbyQueueEcho(2, 900, testTime);
    StandbyFlushEchoes(testTime + 209);
    assert(datagrams.empty());
    StandbyFlushEchoes(testTime + 210);
    assert(datagrams.size() == 1 && datagrams[0].port == 4977);
    StandbyFlushEchoes(testTime + 270);
    assert(datagrams.size() == 2 && datagrams[1].port == 4978);

    standby.self = standby.host = 1;
    assert(StandbyEchoDelay(0) == 210);
    assert(StandbyEchoDelay(2) == 0);

    ClearStandby();
    socketPort = 4977;
    standbyListenPort = 4976;
    standbyListenSlot = 1;
    standbyListenXuid = 101;
    const uint loopback = htonl(0x7f000001);
    assert(TakeStandby(loopback, htons(4976), firstBoot.bytes.data(), firstBoot.bytes.size()));
    assert(standby.enabled && standby.rosterSerial == 1 && standby.participants == 3);
    standby.electionSince = testTime;
    assert(UNC_DirectMigrationPending());
    assert(TakeStandby(loopback, htons(4976), secondBoot.bytes.data(), secondBoot.bytes.size()));
    assert(standby.enabled && standby.rosterSerial == 2 && standby.participants == 7);
    assert(!UNC_DirectMigrationPending());
    assert(TakeStandby(loopback, htons(4976), firstBoot.bytes.data(), firstBoot.bytes.size()));
    assert(standby.rosterSerial == 2 && standby.participants == 7);

    socketPort = 4976;
    StandbyUseRoster(expanded, testTime);
    standby.stable = true;
    standby.frozen = 6;
    standby.publishSerial = 1;
    standby.publishedAt = testTime;
    for (unsigned i = 1; i < 3; ++i) {
        standby.peers[i].seen = testTime;
        standby.peers[i].checkpointAt = testTime;
        standby.peers[i].received = 1;
    }
    assert(UNC_DirectMigrationManualTransfer());
    assert(standby.plannedQuality && retiredListings == 0);

    standby.offer = false;
    assert(UNC_DirectMigrationHandoff(false));
    assert(!standby.plannedQuality && retiredListings == 1);
    TestRepeatedTakeover(expanded, clients);
    TestWiiUFollower(clients);
    TestHeldPlan(clients);
}
