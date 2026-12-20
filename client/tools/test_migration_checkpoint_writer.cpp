#include "migration_checkpoint_animation.h"
#include "migration_checkpoint_clients.h"
#include "migration_checkpoint_glass.h"
#include "migration_checkpoint_path.h"
#include "migration_checkpoint_main.h"
#include "migration_checkpoint_navigation_validation.h"
#include "migration_checkpoint_script.h"
#include "migration_checkpoint_validation.h"
#include "migration_checkpoint_world.h"

#include <cassert>
#include <cstring>
#include <vector>

// Link the actual engine LZO decoder from gfx_d3d_minilzo.cpp.
int __cdecl lzopro_lzo1x_decompress(unsigned char *, unsigned, unsigned char *, unsigned *);

// The same object also references the stock compressor, which this test never calls.
unsigned long __cdecl lzopro_lzo1x_1_11_compress_core(unsigned char *, unsigned,
                                                    unsigned char *, unsigned *, void *)
{
    assert(false);
    return 0;
}

static std::vector<unsigned char> DecodeSegment(unsigned char *segment)
{
    using namespace MigrationCheckpoint;
    const unsigned size = ReadLength(segment);
    std::vector<unsigned char> decoded;
    unsigned cursor = LengthSize;
    while (cursor < size) {
        const unsigned blockSize = ReadLength(segment + cursor);
        cursor += LengthSize;
        unsigned char block[SegmentWriter::MaxBlockSize];
        unsigned decodedSize = sizeof(block);
        assert(lzopro_lzo1x_decompress(segment + cursor, blockSize, block, &decodedSize) == 0);
        decoded.insert(decoded.end(), block, block + decodedSize);
        cursor += blockSize;
    }
    assert(cursor == size);
    return decoded;
}

extern "C" bool MigrationTestReadCrossBlockString(unsigned char *body, int size);
static void CheckCrossBlockString()
{
    using namespace MigrationCheckpoint;
    unsigned char scratch[SegmentWriter::MaxBlockSize], prefix[sizeof(scratch) - 2] = {};
    std::vector<unsigned char> bytes(sizeof(scratch) + 256);
    SegmentWriter writer(bytes.data(), bytes.size(), scratch);
    assert(writer.Begin() && writer.Write(prefix, sizeof(prefix)) &&
           writer.Write("peer", 5) && writer.End());
    assert(MigrationTestReadCrossBlockString(bytes.data(), static_cast<int>(writer.SizeWritten())));
}

static void CheckGlass()
{
    using namespace MigrationCheckpoint;
    struct Pane {
        struct { struct { unsigned i; } val; } state;
        float hitPos[3], hitDir[3];
    };
    Pane panes[3] = {};
    panes[0].state.val.i = 0xfff0;
    panes[1].state.val.i = 0x2222;
    panes[2].state.val.i = 1;
    panes[1].hitPos[0] = -13.5f;
    panes[1].hitDir[2] = 1.0f;
    unsigned char body[128], scratch[SegmentWriter::MaxBlockSize];
    SegmentWriter writer(body, sizeof(body), scratch);
    assert(writer.Begin());
    assert(!WriteGlassState(writer, 4, panes));
    assert(WriteGlassState(writer, 3, panes) && writer.End());
    const auto bytes = DecodeSegment(body);
    assert(bytes.size() == 31 && ReadLength(bytes.data()) == 3);
    assert(bytes[4] == 0 && bytes[5] == 2 && bytes[30] == 1);
    assert(!std::memcmp(&bytes[6], panes[1].hitPos, 12));
    assert(!std::memcmp(&bytes[18], panes[1].hitDir, 12));
}

static void CheckConfigStrings(bool zombies)
{
    using namespace MigrationCheckpoint;
    std::vector<unsigned char> body(90000);
    unsigned char scratch[SegmentWriter::MaxBlockSize];
    SegmentWriter writer(body.data(), body.size(), scratch);
    const int first = 4;
    const int count = ZombieConfigStringSkip + 2;
    assert(writer.Begin());
    assert(writer.WriteInt32(1));
    assert(writer.WriteInt32(0x12345678));
    assert(writer.WriteInt32(4));
    const auto read = [](int index, char *value, int size) {
        const int length = index % 71;
        assert(length < size);
        std::memset(value, 'A' + (index % 26), length);
        value[length] = 0;
    };
    assert(WriteConfigStrings(writer, first, count, zombies, read));
    assert(writer.End());
    assert(2 * LengthSize + ReadLength(body.data() + LengthSize) < writer.SizeWritten());
    const auto decoded = DecodeSegment(body.data());
    assert(ReadLength(decoded.data()) == 1);
    assert(ReadLength(decoded.data() + 4) == 0x12345678);
    assert(ReadLength(decoded.data() + 8) == 4);
    Size offset = 12;
    for (int relative = 0; relative < count; ++relative) {
        if (zombies && relative == ZombieConfigStringSkip) continue;
        char expected[72];
        read(first + relative, expected, sizeof(expected));
        assert(offset + 2 <= decoded.size());
        const auto length = static_cast<unsigned>(decoded[offset]) +
                            256u * decoded[offset + 1];
        offset += 2;
        assert(length == std::strlen(expected));
        assert(offset + length <= decoded.size());
        assert(std::memcmp(expected, decoded.data() + offset, length) == 0);
        offset += length;
    }
    assert(offset == decoded.size());
}

static void CheckClientFields()
{
    using namespace MigrationCheckpoint;
    struct Field {
        unsigned nameHash, fieldOffset, fieldType;
        float floatMin, floatMax;
        unsigned accessMask, bSplitscreenHostOnly;
        unsigned char bitOffset;
        unsigned numBits;
    };
    struct NetField { unsigned bitsUsed, netFieldOffset; };
    struct Set {
        int numFields;
        const Field *pFields[1];
        int numNetFields;
        const NetField *pNetFields;
    };
    struct System { unsigned bRegistrationFinished, fieldHash, highestVersionUsed; Set clientFieldSets[2]; };
    const Field field = {9, 20, 1, -1.0f, 2.0f, 3, 0, 7, 4};
    const NetField net = {4, 20};
    const System system = {1, 0x12345678, 2, {{1, {&field}, 1, &net}, {}}};
    unsigned char scratch[SegmentWriter::MaxBlockSize];
    unsigned char body[192];
    SegmentWriter writer(body, sizeof(body), scratch);
    assert(writer.Begin());
    assert(WriteClientFields(writer, system, [](unsigned hash) {
        assert(hash == 9);
        return "cf";
    }));
    assert(writer.End());
    const std::vector<unsigned char> expected = {
        1, 0, 0, 0, 0x78, 0x56, 0x34, 0x12, 2, 0, 0, 0,
        1, 0, 0, 0, 2, 'c', 'f',
        20, 0, 0, 0, 1, 0, 0, 0,
        0, 0, 0x80, 0xbf, 0, 0, 0, 0x40,
        3, 0, 0, 0, 0, 0, 0, 0, 7, 4, 0, 0, 0,
        1, 0, 0, 0, 4, 0, 0, 0, 20, 0, 0, 0,
        0, 0, 0, 0, 0, 0, 0, 0,
    };
    assert(DecodeSegment(body) == expected);
}

static void CheckDvars()
{
    using namespace MigrationCheckpoint;
    struct Dvar {
        const char *name;
        unsigned flags;
        const char *current;
        const char *latched;
        Dvar *hashNext;
    };
    const std::vector<char> longValue(1030, 'z');
    std::vector<char> terminatedValue = longValue;
    terminatedValue.push_back(0);
    Dvar large = {"long", SaveDvarFlag, terminatedValue.data(), "wrong", nullptr};
    Dvar empty = {"empty", SaveDvarFlag | 0x400, "", "wrong", nullptr};
    Dvar unrelated = {"exclude", 0x400, "wrong", "wrong", &empty};
    Dvar mode = {"g_gametype", SaveDvarFlag | 1, "tdm", "dm", &unrelated};
    Dvar *buckets[] = {nullptr, &mode, &large};
    unsigned char body[4096];
    unsigned char scratch[SegmentWriter::MaxBlockSize];
    SegmentWriter writer(body, sizeof(body), scratch);
    unsigned serialized = 0;
    assert(writer.Begin());
    assert(WriteDvars(writer, buckets, 3, [&](const Dvar *dvar) {
        ++serialized;
        return dvar->current;
    }));
    assert(writer.End());
    assert(serialized == 3);

    const auto firstSegmentSize = writer.SizeWritten();
    assert(writer.Begin());
    assert(writer.WriteInt32(0x78563412));
    assert(writer.End());
    assert(ReadLength(body) == firstSegmentSize);
    const auto segment1 = DecodeSegment(body + firstSegmentSize);
    assert(segment1.size() == 4 && ReadLength(segment1.data()) == 0x78563412);

    const auto payload = DecodeSegment(body);
    Size cursor = 0;
    auto readString = [&](const char *expected, unsigned expectedSize) {
        assert(payload.size() - cursor >= LengthSize);
        const unsigned length = ReadLength(payload.data() + cursor);
        cursor += LengthSize;
        assert(length == expectedSize && length <= payload.size() - cursor);
        assert(std::memcmp(payload.data() + cursor, expected, length) == 0);
        cursor += length;
    };
    readString("g_gametype", 10);
    readString("tdm", 3);
    readString("empty", 5);
    readString("", 0);
    readString("long", 4);
    readString(terminatedValue.data(), SaveDvarStringLimit);
    assert(payload.size() - cursor == LengthSize);
    assert(ReadLength(payload.data() + cursor) == 0xffffffffu);

    SegmentWriter emptySegment(body, sizeof(body), scratch);
    assert(emptySegment.Begin());
    assert(WriteDvars(emptySegment, buckets, 0, [](const Dvar *) -> const char * {
        assert(false);
        return nullptr;
    }));
    assert(emptySegment.End());
    assert(DecodeSegment(body) == std::vector<unsigned char>(4, 0xff));
}

extern "C" bool ReadMigrationTestSegment(unsigned char *, int, unsigned char *, int);

static void CheckMainStatePrefix()
{
    using namespace MigrationCheckpoint;
    struct Score {
        unsigned nameHash;
        float value;
        bool addPlayerStat, isMedal, isDoubleXP, isGunXP;
        unsigned demoBookmarkPriority, tableIndex;
    };
    const Score scores[32] = {{0x12345678u, 11.25f, true, false, true, false, 127, 511},
                            {0xAABBCCDDu, -2.5f, false, true, false, true, 17, 19}};
    char name[256];
    std::memset(name, 'w', sizeof(name) - 1);
    name[sizeof(name) - 1] = 0;
    std::vector<unsigned char> body(100000);
    unsigned char scratch[SegmentWriter::MaxBlockSize];
    SegmentWriter writer(body.data(), body.size(), scratch);
    assert(writer.Begin());
    assert(WriteWeaponDefinitions(writer, MaxMigrationWeapons, [&](unsigned index) {
        assert(index != 0);
        return name;
    }));
    assert(WriteScoreInfo(writer, scores, 32));
    assert(writer.End());

    // Cross both compressed block boundaries through the real MemoryFile reader,
    // after first consuming enough bytes to leave the first cache partially used.
    const auto decoded = DecodeSegment(body.data());
    assert(decoded.size() > 2 * SegmentWriter::MaxBlockSize);
    std::vector<unsigned char> native(decoded.size());
    const int encoded = static_cast<int>(writer.SizeWritten());
    const int plainSize = static_cast<int>(native.size());
    assert(ReadMigrationTestSegment(body.data(), encoded, native.data(), plainSize));
    assert(native == decoded);
    assert(!ReadMigrationTestSegment(body.data(), encoded - 1, native.data(), plainSize));
    auto badLength = body;
    std::memset(badLength.data() + LengthSize, 0xff, LengthSize);
    assert(!ReadMigrationTestSegment(badLength.data(), encoded, native.data(), plainSize));

    assert(ReadLength(decoded.data()) == MaxMigrationWeapons);
    Size offset = LengthSize;
    for (unsigned index = 1; index < MaxMigrationWeapons; ++index) {
        assert(decoded[offset++] == 255);
        assert(std::memcmp(name, decoded.data() + offset, 255) == 0);
        offset += 255;
    }
    assert(ReadLength(decoded.data() + offset) == 32);
    offset += LengthSize;
    for (const auto &entry : scores) {
        assert(ReadLength(decoded.data() + offset) == entry.nameHash);
        float value;
        std::memcpy(&value, decoded.data() + offset + 4, sizeof(value));
        assert(value == entry.value);
        const unsigned flags = ReadLength(decoded.data() + offset + 8);
        assert((flags & 1) == entry.addPlayerStat);
        assert(((flags >> 1) & 1) == entry.isMedal);
        assert(((flags >> 2) & 1) == entry.isDoubleXP);
        assert(((flags >> 3) & 1) == entry.isGunXP);
        assert(((flags >> 4) & 127) == entry.demoBookmarkPriority);
        assert((flags >> 11) == entry.tableIndex);
        offset += 12;
    }
    assert(offset == decoded.size());

    SegmentWriter invalid(body.data(), body.size(), scratch);
    assert(invalid.Begin());
    assert(!WriteWeaponDefinitions(invalid, MaxMigrationWeapons + 1, [](unsigned) { return "bad"; }));
    assert(!WriteWeaponDefinitions(invalid, 2, [](unsigned) { return ""; }));
    assert(!WriteScoreInfo(invalid, scores, MaxMigrationScoreInfos + 1));
}


static void CheckScriptSaveIds()
{
    using namespace MigrationCheckpoint;
    ScriptSaveIds ids;
    std::vector<unsigned> walked;
    const auto visit = [&](unsigned id) {
        walked.push_back(id);
        if (id == 140) return ids.Enqueue(700) && ids.Enqueue(5);
        if (id == 700) return ids.Enqueue(9000) && ids.Enqueue(140); // cycle
        if (id == 5) return ids.Enqueue(9000); // another reference to the same object
        if (id == 4000) return ids.Enqueue(5);
        return true;
    };
    assert(ids.AddRoot(140, visit));
    assert(ids.AddRoot(4000, visit));
    assert(ids.AddRoot(140, visit));
    assert(ids.AddRoot(0, visit));
    const std::vector<unsigned> expected = {140, 700, 5, 9000, 4000};
    assert(walked == expected && ids.Count() == expected.size());
    for (unsigned index = 1; index <= ids.Count(); ++index) {
        unsigned short compact = 0;
        assert(ids.RuntimeId(index) == expected[index - 1]);
        assert(ids.Resolve(ids.RuntimeId(index), compact));
        assert(compact == index);
    }
    unsigned short compact = 1;
    assert(ids.Resolve(0, compact) && compact == 0);
    assert(!ids.Resolve(6, compact));
    assert(!ids.Enqueue(ScriptObjectCapacity));

    unsigned char body[128];
    unsigned char scratch[SegmentWriter::MaxBlockSize];
    SegmentWriter writer(body, sizeof(body), scratch);
    assert(writer.Begin());
    assert(WriteScriptObjectReference(writer, ids, 5, 1));
    assert(WriteScriptObjectReference(writer, ids, 0, 0));
    assert(WriteScriptObjectReference(writer, ids, 5, 4));
    assert(!WriteScriptObjectReference(writer, ids, 6, 1));
    assert(!WriteScriptObjectReference(writer, ids, 5, 8));
    assert(writer.End());
    const std::vector<unsigned char> wire = {1, 3, 0, 0, 0, 0, 4, 3, 0};
    assert(DecodeSegment(body) == wire);

    SegmentWriter stackWriter(body, sizeof(body), scratch);
    assert(stackWriter.Begin());
    assert(WriteScriptContinuationHeader(stackWriter, ids, 0x172, 9000, 0x11223344, [&] {
        return WriteScriptCodePosition(stackWriter, "map.gsc", "waiter", 0x1a2390cd, 44);
    }));
    assert(WriteScriptCodePosition(stackWriter, "", "", 0, -1));
    assert(!WriteScriptCodePosition(stackWriter, "", "waiter", 0, 0));
    assert(!WriteScriptCodePosition(stackWriter, "map.gsc", "", 0, -1));
    assert(stackWriter.End());
    const std::vector<unsigned char> stackWire = {
        0x72, 0x01, 'm', 'a', 'p', '.', 'g', 's', 'c', 0, 'w', 'a', 'i', 't', 'e', 'r', 0,
        0xcd, 0x90, 0x23, 0x1a, 44, 0, 0, 0,
        0, 4, 0, 0x44, 0x33, 0x22, 0x11,
        0, 0, 0, 0, 0, 0, 0xff, 0xff, 0xff, 0xff
    };
    assert(DecodeSegment(body) == stackWire);

    ids.Reset();
    assert(ids.Count() == 0 && !ids.Resolve(140, compact));
    for (unsigned id = ScriptObjectCapacity - 1; id; --id) assert(ids.Enqueue(id));
    assert(ids.Count() == ScriptObjectCapacity - 1);
    assert(ids.Enqueue(1) && ids.Enqueue(ScriptObjectCapacity - 1));
    assert(ids.RuntimeId(1) == ScriptObjectCapacity - 1);
    assert(ids.RuntimeId(ids.Count()) == 1);
}


static void CheckServerClients()
{
    using namespace MigrationCheckpoint;
    struct Client {
        struct { int state; } header;
        int bIsTestClient;
        unsigned short scriptId;
        unsigned char stats[0xc400];
        unsigned long long statPacketsReceived;
        int statsModified;
        unsigned char modifiedStatBytes[0x1880], purchasedItems[0x20];
        int unlockedAttachments[64];
        unsigned char bonusCardsActive[10];
        void *localPointer;
    };
    struct Server {
        int nextHeartbeatTime, nextStatusResponseTime;
        struct { int guid, banTime; } tempBans[16];
        float mapCenter[3], mapCenterBoundsMax[3], mapCenterBoundsMin[3];
    };
    ScriptSaveIds ids;
    assert(ids.Enqueue(99));
    assert(ids.Enqueue(4711));

    Client client = {};
    std::vector<unsigned char> body(140000);
    unsigned char scratch[SegmentWriter::MaxBlockSize];
    SegmentWriter writer(body.data(), body.size(), scratch);
    assert(writer.Begin());
    client.header.state = 2;
    client.scriptId = 77; // Disconnected client has no archived payload or VM reference.
    assert(WriteServerClient(writer, client, ids));
    client.header.state = 5;
    client.scriptId = 4711;
    client.bIsTestClient = 7;
    client.stats[0] = 0x34;
    client.stats[0xc3ff] = 0x87;
    client.statPacketsReceived = 0x123456789abcdef0ull;
    client.statsModified = 9;
    client.modifiedStatBytes[0x187f] = 2;
    client.purchasedItems[31] = 4;
    client.unlockedAttachments[63] = 0x12345678;
    client.bonusCardsActive[9] = 8;
    client.localPointer = body.data();
    assert(WriteServerClient(writer, client, ids));
    client.header.state = 3;
    client.scriptId = 0;
    client.bIsTestClient = 0;
    client.statsModified = 0;
    client.stats[0] = 0xcc;
    assert(WriteServerClient(writer, client, ids));
    Server server = {0x11111111, 0x22222222, {}, {1, 2, 3}, {4, 5, 6}, {-4, -5, -6}};
    server.tempBans[15] = {0x33333333, 0x44444444};
    assert(WriteServerClientTail(writer, server));
    assert(writer.End());

    unsigned char readScratch[LocalBlockLimit];
    LocalSegmentReader reader(readScratch);
    const auto open = [&] { return reader.Open(body.data(), writer.SizeWritten(), body.size(), 0); };
    assert(open() && CheckServerClientFraming(reader, 3, 2));
    assert(open() && !CheckServerClientFraming(reader, 3, 1));
    assert(open() && !CheckServerClientFraming(reader, 2, 2));

    const auto plain = DecodeSegment(body.data());
    std::vector<unsigned char> native(plain.size());
    assert(ReadMigrationTestSegment(body.data(), static_cast<int>(writer.SizeWritten()),
                                    native.data(), static_cast<int>(native.size())));
    assert(native == plain);
    assert(plain[0] == 2);
    assert(plain[1] == 5 && plain[2] == 1 && plain[3] == 2 && plain[4] == 0);
    Size at = 5;
    assert(plain[at] == 0x34 && plain[at + 0xc3ff] == 0x87);
    at += 0xc400;
    assert(ReadLength(plain.data() + at) == 0x9abcdef0u);
    assert(ReadLength(plain.data() + at + 4) == 0x12345678u);
    at += 8;
    assert(plain[at++] == 1 && plain[at + 0x187f] == 2);
    at += 0x1880;
    assert(plain[at + 31] == 4);
    at += 32;
    assert(ReadLength(plain.data() + at + 252) == 0x12345678);
    at += 256;
    assert(plain[at + 9] == 8);
    at += 10;
    assert(plain[at] == 3 && plain[at + 1] == 0 && plain[at + 2] == 0 && plain[at + 3] == 0);
    at += 4;
    assert(plain[at] == 0xcc);
    at += 0xc400 + 8;
    assert(plain[at++] == 0);
    at += 32 + 256 + 10;
    assert(plain.size() - at == 8 + 128 + 36);
    assert(ReadLength(plain.data() + at) == 0x11111111);
    assert(ReadLength(plain.data() + at + 4) == 0x22222222);
    assert(ReadLength(plain.data() + at + 128) == 0x33333333);
    assert(ReadLength(plain.data() + at + 132) == 0x44444444);
    assert(std::memcmp(plain.data() + at + 136, server.mapCenter, 12) == 0);
    assert(std::memcmp(plain.data() + at + 148, server.mapCenterBoundsMax, 12) == 0);
    assert(std::memcmp(plain.data() + at + 160, server.mapCenterBoundsMin, 12) == 0);

    SegmentWriter rejected(body.data(), body.size(), scratch);
    assert(rejected.Begin());
    client.scriptId = 77;
    assert(!WriteServerClient(rejected, client, ids));
    assert(!rejected.End());
    assert(rejected.SizeWritten() == 0);
}

static void CheckStaticPathNodes()
{
    using namespace MigrationCheckpoint;
    struct Link { float distance; unsigned short nodeNum; unsigned char detail[10]; };
    struct Owner { unsigned short number, infoIndex; };
    struct Node {
        struct { unsigned spawnflags, totalLinkCount; Link *Links; } constant;
        struct { Owner pOwner; int clocks[8]; short wLinkCount; bool hasBadPlaceLink; unsigned char rest[9]; } dynamic;
    };
    static_assert(sizeof(Link) == 16 && sizeof(Node::dynamic) == 0x30);
    const Link mapLinks[]{ {1.125f, 1, {31}}, {2.25f, 2, {32}},
                           {3.5f, 3, {33}}, {4.75f, 4, {34}} };
    Link hostLinks[]{ mapLinks[3], mapLinks[1], mapLinks[0], mapLinks[2] };
    Node host{ {0, 4, hostLinks}, {{5, 99}, {}, 2, {}} };
    unsigned char body[256], scratch[SegmentWriter::MaxBlockSize];
    const auto encode = [&](const Node &node) {
        SegmentWriter writer(body, sizeof(body), scratch);
        assert(writer.Begin() && WriteStaticPathNode(writer, node, 5, 72) && writer.End());
        return DecodeSegment(body);
    };

    const auto encoded = encode(host);
    assert(encoded.size() == 60 && ReadLength(encoded.data()) == 0);
    assert(ReadLength(encoded.data() + 4) == 5);  // A sentient index, with no handle-table index.
    assert(ReadLength(encoded.data() + 52) == 4 && ReadLength(encoded.data() + 56) == 2);

    const auto load = [&](const std::vector<unsigned char> &bytes, unsigned flags, bool expected) {
        Link links[4];
        std::memcpy(links, mapLinks, sizeof(links));
        Node target{ {flags, 4, links}, {{1, 8}, {}, 4, {}} };
        Size offset = 0;
        const bool loaded = ReadStaticPathNode([&](void *out, Size size) {
            if (size > bytes.size() - offset) return false;
            std::memcpy(out, bytes.data() + offset, size);
            offset += size;
            return true;
        }, target, 5, 72, [](Owner &owner, unsigned index) {
            assert(owner.number == 1 && owner.infoIndex == 8);
            owner = {static_cast<unsigned short>(index), 123};
        });
        assert(loaded == expected);
        assert(target.dynamic.pOwner.number == (expected ? 5 : 1));
        if (!expected || flags || bytes.size() == 52) {
            assert(std::memcmp(links, mapLinks, sizeof(links)) == 0);
        } else {
            // Retail backwards searches and whole 16-byte swaps leave the inactive suffix in map order here.
            const Link reordered[]{ mapLinks[3], mapLinks[1], mapLinks[2], mapLinks[0] };
            assert(std::memcmp(links, reordered, sizeof(links)) == 0);
        }
    };
    load(encoded, 0, true);
    load(encoded, 0x100, false);
    auto bad = encoded;
    bad[56] = 4;  // Duplicate active target.
    load(bad, 0, false);
    bad = encoded;
    bad[56] = 0;  // Index in range but not linked from this node.
    load(bad, 0, false);
    bad[56] = 5;  // Index outside the trusted map.
    load(bad, 0, false);
    bad = encoded;
    bad[4] = 73;
    load(bad, 0, false);
    bad = encoded;
    bad.pop_back();
    load(bad, 0, false);
    host.constant.spawnflags = 0x100;
    const auto omitted = encode(host);
    assert(omitted.size() == 52);
    load(omitted, 0x100, true);
    host.constant.spawnflags = 0;
    host.dynamic.wLinkCount = 4;
    const auto full = encode(host);
    assert(full.size() == 52);
    load(full, 0, true);

    assert(CanLoadStaticPathNodes(false, 5, 5, 8));
    assert(!CanLoadStaticPathNodes(true, 5, 5, 8));
    assert(!CanLoadStaticPathNodes(false, 5, 6, 8));
    assert(!CanLoadStaticPathNodes(false, 5, 5, 4));
    assert(!CanLoadStaticPathNodes(false, StaticPathNodeLimit + 1, StaticPathNodeLimit + 1, StaticPathNodeLimit + 1));

    Node nodes[]{host, {}};
    nodes[0].constant = {0x100, 0, nullptr};
    nodes[0].dynamic.wLinkCount = 0;
    struct { unsigned originalNodeCount, nodeCount; Node *nodes; } path{2, 2, nodes};
    SegmentWriter writer(body, sizeof(body), scratch);
    assert(writer.Begin() && writer.WriteInt32(1) && writer.WriteInt32(20) && writer.WriteInt32(0));
    for (int i = 0; i < 4; ++i) assert(writer.WriteInt32(0));
    assert(writer.WriteInt32(0));
    assert(WriteStaticPathNode(writer, nodes[0], 2, 72));
    assert(WriteStaticPathNode(writer, nodes[1], 2, 72) && writer.End());
    unsigned char readScratch[LocalBlockLimit];
    LocalSegmentReader reader(readScratch);
    const auto open = [&] { return reader.Open(body, writer.SizeWritten(), sizeof(body), 0); };
    assert(open() && CheckNavigationFraming(reader, path, true, 72) && reader.AtEnd());
    assert(open() && !CheckNavigationFraming(reader, path, false, 72));
    assert(open() && !CheckNavigationFraming(reader, path, true, 4));
    nodes[0].constant.spawnflags = 0;
    assert(open() && !CheckNavigationFraming(reader, path, true, 72));
    nodes[0].constant.spawnflags = 0x100;
    // Records on a map that cannot load them are refused (MIGNAV-20261215, archivedLoadable).
    assert(open() && !CheckNavigationFraming(reader, path, true, 72, false));
    assert(open() && !CheckNavigationFraming(reader, path, false, 72, false));
    // static layout: the same nodes without the moving header still pass, the lead word being node 0's flags.
    SegmentWriter staticWriter(body, sizeof(body), scratch);
    assert(staticWriter.Begin() && WriteStaticPathNode(staticWriter, nodes[0], 2, 72) &&
           WriteStaticPathNode(staticWriter, nodes[1], 2, 72) && staticWriter.End());
    const auto openStatic = [&] { return reader.Open(body, staticWriter.SizeWritten(), sizeof(body), 0); };
    assert(openStatic() && CheckNavigationFraming(reader, path, false, 72) && reader.AtEnd());
    // MIGNAV-20261215: the not-archived marker passes in both layouts, even where records could not be loaded.
    SegmentWriter markerWriter(body, sizeof(body), scratch);
    assert(markerWriter.Begin() && markerWriter.WriteInt32(NavigationNotArchived) && markerWriter.End());
    const auto openMarker = [&] { return reader.Open(body, markerWriter.SizeWritten(), sizeof(body), 0); };
    assert(openMarker() && CheckNavigationFraming(reader, path, true, 72) && reader.AtEnd());
    assert(openMarker() && CheckNavigationFraming(reader, path, false, 72) && reader.AtEnd());
    assert(openMarker() && CheckNavigationFraming(reader, path, false, 72, false) && reader.AtEnd());
    // An older reader (no marker check) rejects it by itself: as the moving count it exceeds the node count,
    // and as node 0's flags it never equals the spawnflags.
    assert(NavigationNotArchived > path.originalNodeCount);
    assert(NavigationNotArchived != static_cast<unsigned>(nodes[0].constant.spawnflags));
    assert(!NavigationHasLeadWord(false, 0) && NavigationHasLeadWord(true, 0) && NavigationHasLeadWord(false, 2));
}

static void CheckLzoBudget()
{
    using namespace MigrationCheckpoint;
    constexpr Size budget = 0x180000;
    constexpr Size blockSize = SegmentWriter::MaxBlockSize;
    std::vector<unsigned char> body(budget + 1, 0x69);
    unsigned char scratch[blockSize];
    std::vector<unsigned char> data(blockSize);

    SegmentWriter packed(body.data(), budget, scratch);
    unsigned random = 0x12345678;
    for (unsigned segment = 0; segment < SegmentCount; ++segment) {
        assert(packed.Begin());
        // A mix of random literal runs, repeated data, and 0–3 byte tails
        // between matches, including a long self-overlapping match.
        for (Size i = 0; i < data.size(); ++i) {
            random ^= random << 13;
            random ^= random >> 17;
            random ^= random << 5;
            const Size region = i % 513;
            data[i] = region >= 47 && region <= 51 ? (unsigned char)random :
                      static_cast<unsigned char>(region < 47 ? region % 7 : segment);
        }
        for (unsigned block = 0; block < 8; ++block)
            assert(packed.Write(data.data(), data.size()));
        assert(packed.End());
    }
    assert(SegmentCount * 8 * blockSize > budget);
    assert(packed.SizeWritten() < budget / 8);
    assert(HasValidFraming(body.data(), static_cast<int>(packed.SizeWritten()), budget));
    assert(body[budget] == 0x69);
    Size at = 0;
    random = 0x12345678;
    for (unsigned segment = 0; segment < SegmentCount; ++segment) {
        const unsigned encoded = ReadLength(body.data() + at);
        std::vector<unsigned char> native(blockSize * 8);
        assert(ReadMigrationTestSegment(body.data() + at, encoded, native.data(),
                                        static_cast<int>(native.size())));
        for (Size i = 0; i < blockSize; ++i) {
            random ^= random << 13;
            random ^= random >> 17;
            random ^= random << 5;
            const Size region = i % 513;
            const auto expected = region >= 47 && region <= 51 ? (unsigned char)random :
                static_cast<unsigned char>(region < 47 ? region % 7 : segment);
            for (unsigned block = 0; block < 8; ++block)
                assert(native[block * blockSize + i] == expected);
        }
        at += encoded;
    }
    assert(at == packed.SizeWritten());

    random = 1;
    for (auto &byte : data) {
        random ^= random << 13;
        random ^= random >> 17;
        random ^= random << 5;
        byte = static_cast<unsigned char>(random);
    }
    SegmentWriter literal(body.data(), budget, scratch);
    assert(literal.Begin());
    assert(literal.Write(data.data(), data.size()));
    assert(literal.End());
    const Size literalSize = 2 + (blockSize - 19) / 255 + blockSize + 3;
    assert(ReadLength(body.data() + LengthSize) == literalSize);
    assert(DecodeSegment(body.data()) == data);

    const Size fittingBlocks = (budget - LengthSize) / (LengthSize + literalSize);
    const Size exactCapacity = LengthSize + fittingBlocks * (LengthSize + literalSize);
    SegmentWriter exact(body.data(), exactCapacity, scratch);
    assert(exact.Begin());
    for (Size i = 0; i < fittingBlocks; ++i)
        assert(exact.Write(data.data(), data.size()));
    assert(exact.End() && exact.SizeWritten() == exactCapacity);
    assert(body[exactCapacity] == 0x69);

    SegmentWriter oversized(body.data(), budget, scratch);
    assert(oversized.Begin());
    for (Size i = 0; i < fittingBlocks; ++i)
        assert(oversized.Write(data.data(), data.size()));
    assert(!oversized.Write(data.data(), data.size()));
    assert(!oversized.End() && oversized.SizeWritten() == 0);
    assert(body[budget] == 0x69);
}

static void CheckAnimationSegments()
{
    using namespace MigrationCheckpoint;
    struct State {
        float currentAnimTime, oldTime;
        short cycleCount, oldCycleCount;
        float goalTime, goalWeight, weight, rate;
        bool instantWeightChange;
    };
    struct Info {
        unsigned short animIndex, parent, next, children, notifyName, notifyChild, notifyType;
        short notifyIndex;
        State state;
    };
    Info pool[6] = {};
    pool[1].children = 4; // Runtime IDs deliberately differ from network anim IDs.
    pool[1].notifyIndex = -1;
    pool[4].animIndex = 26;
    pool[4].parent = 1;
    pool[4].next = 3;
    pool[4].children = 2;
    pool[4].notifyName = 77;
    pool[4].state = {1.0f, 0.5f, 2, 1, 4.0f, 5.0f, 6.0f, 7.0f, true};
    pool[2].animIndex = 29;
    pool[2].parent = 4;
    pool[3].animIndex = 54;
    pool[3].parent = 1;
    const auto resolve = [](unsigned id) { return id == 77 ? "notify" : nullptr; };
    unsigned char body[4000];
    unsigned char scratch[SegmentWriter::MaxBlockSize];
    SegmentWriter writer(body, sizeof(body), scratch);
    assert(writer.Begin());
    assert(writer.WriteInt32(99)); // DObj entity number.
    assert(WriteAnimationTree(writer, 1, 70, pool, 6, resolve));
    for (unsigned i = 0; i < 5; ++i) assert(writer.WriteInt32(1000 + i));
    assert(writer.WriteInt32(0xffffffffu));
    struct Actor {
        int infoValid, nextValid, actorNum, entityNum;
        char name[32], model[64], attachModelNames[6][64], attachTagNames[6][64];
        unsigned dobjDirty;
    };
    Actor actor = {1, 0, 7, 99, "actor", "model", {"attach"}, {"tag"}, 5};
    assert(WriteActorAnimationRecord(writer, actor));
    assert(writer.WriteInt32(0)); // No script-mover trees in this fixture.
    assert(writer.End());
    const Size animationEnd = writer.SizeWritten();
    assert(WriteEndMarkerSegment(writer));
    const auto plain = DecodeSegment(body);
    std::vector<unsigned char> native(plain.size());
    assert(ReadMigrationTestSegment(body, static_cast<int>(animationEnd),
                                    native.data(), static_cast<int>(native.size())));
    assert(native == plain);
    Size at = 0;
    assert(ReadLength(plain.data() + at) == 99);
    at += 4;
    for (unsigned anim : {0u, 26u, 29u, 54u}) {
        assert(plain[at] == anim && plain[at + 1] == 0);
        assert(plain[at + 2] == (anim ? 0 : 0xff));
        assert(plain[at + 3] == (anim ? 0 : 0xff));
        assert(plain[at + 8] == (anim == 26));
        at += 9;
        if (anim == 26) {
            assert(std::memcmp(plain.data() + at, "notify", 7) == 0);
            at += 7;
            assert(ReadLength(plain.data() + at) == 0x3f800000);
            assert(plain[at + 8] == 2 && plain[at + 10] == 1);
            assert(plain[at + 28] == 1 && plain[at + 29] == 0);
        }
        at += 32;
    }
    assert(plain[at] == 0xff && plain[at + 1] == 0xff);
    at += 2;
    for (unsigned i = 0; i < 5; ++i, at += 4)
        assert(ReadLength(plain.data() + at) == 1000 + i);
    assert(ReadLength(plain.data() + at) == 0xffffffffu);
    at += 4;
    assert(ReadLength(plain.data() + at) == 1);
    assert(ReadLength(plain.data() + at + 8) == 7);
    assert(std::memcmp(plain.data() + at + 16, "actor", 6) == 0);
    assert(std::memcmp(plain.data() + at + 112, "attach", 7) == 0);
    assert(std::memcmp(plain.data() + at + 496, "tag", 4) == 0);
    assert(ReadLength(plain.data() + at + 880) == 5);
    at += 884;
    assert(ReadLength(plain.data() + at) == 0 && at + 4 == plain.size());
    assert(DecodeSegment(body + animationEnd) == std::vector<unsigned char>{0});

    SegmentWriter invalid(body, sizeof(body), scratch);
    assert(invalid.Begin());
    assert(!WriteAnimationTree(invalid, 6, 70, pool, 6, resolve));
    pool[2].parent = 3;
    assert(!WriteAnimationTree(invalid, 1, 70, pool, 6, resolve));
}

static void CheckLocalCheckpointValidation()
{
    using namespace MigrationCheckpoint;
    constexpr Size width = LocalBlockLimit * 2 + 43;
    std::vector<unsigned char> content(width);
    for (Size i = 0; i < content.size(); ++i)
        content[i] = i % 127 < 95 ? 0 : static_cast<unsigned char>(i);
    unsigned char scratch[LocalBlockLimit];
    std::vector<unsigned char> body(width);
    SegmentWriter writer(body.data(), body.size(), scratch);
    for (unsigned i = 0; i < SegmentCount - 1; ++i) {
        assert(writer.Begin());
        assert(writer.Write(content.data(), i == 4 ? content.size() : 5));
        assert(writer.End());
    }
    assert(WriteEndMarkerSegment(writer));
    const int bytes = static_cast<int>(writer.SizeWritten());
    assert(HasValidLocalCheckpoint(body.data(), bytes, body.size()));

    LocalSegmentReader reader(scratch);
    unsigned char marker = 1;
    assert(reader.Open(body.data(), bytes, body.size(), 6));
    assert(!reader.AtEnd() && reader.Read(&marker, 1) && marker == 0 && reader.AtEnd());
    assert(!reader.Read(&marker, 1));
    assert(!reader.Open(body.data(), bytes, static_cast<Size>(bytes - 1), 4));
    assert(reader.Open(body.data(), bytes, body.size(), 4));
    std::vector<unsigned char> restored(content.size());
    assert(reader.Read(restored.data(), LocalBlockLimit - 2));
    unsigned middle = 0;
    assert(reader.ReadInt32(middle));
    assert(middle == ReadLength(content.data() + LocalBlockLimit - 2));
    const Size next = LocalBlockLimit + 2;
    assert(reader.Read(restored.data() + next, restored.size() - next) && reader.AtEnd());
    assert(std::memcmp(restored.data(), content.data(), LocalBlockLimit - 2) == 0);
    assert(std::memcmp(restored.data() + next, content.data() + next, restored.size() - next) == 0);
}

int main()
{
    using MigrationCheckpoint::ValidLerpAnimationIndex;
    using MigrationCheckpoint::ValidWorldListCount;
    assert(ValidLerpAnimationIndex(0, 0, 1024));
    assert(ValidLerpAnimationIndex(1024, 1024, 1024));
    assert(!ValidLerpAnimationIndex(1025, 1024, 1024));
    assert(!ValidLerpAnimationIndex(1, 1025, 1024));
    assert(ValidWorldListCount(32, 32));
    assert(!ValidWorldListCount(33, 32));
    assert(!ValidWorldListCount(-1, 32));
    using namespace MigrationCheckpoint;
    unsigned char scratch[SegmentWriter::MaxBlockSize];
    unsigned char body[100000];
    for (const Size size : {1u, 2u, 3u, 238u, 239u, 273u, 274u, 32760u, 32761u}) {
        const std::vector<unsigned char> input(size, 0xa5);
        SegmentWriter writer(body, sizeof(body), scratch);
        assert(writer.Begin());
        assert(writer.Write(input.data(), input.size()));
        assert(writer.End());
        assert(DecodeSegment(body) == input);
    }
    SegmentWriter full(body, sizeof(body), scratch);
    for (unsigned segment = 0; segment < SegmentCount; ++segment) {
        assert(full.Begin());
        assert(full.WriteByte(static_cast<unsigned char>(segment)));
        assert(full.End());
    }
    assert(HasValidFraming(body, static_cast<int>(full.SizeWritten()), sizeof(body)));

    unsigned char tiny[12] = {};
    SegmentWriter overflow(tiny, 11, scratch);
    assert(overflow.Begin());
    assert(overflow.WriteByte(1));
    assert(!overflow.End());
    assert(overflow.SizeWritten() == 0);
    assert(tiny[11] == 0);
    CheckCrossBlockString();
    CheckGlass();
    CheckStaticPathNodes();
    CheckConfigStrings(false);
    CheckConfigStrings(true);
    CheckClientFields();
    CheckDvars();
    CheckMainStatePrefix();
    CheckScriptSaveIds();
    CheckServerClients();
    CheckLzoBudget();
    CheckAnimationSegments();
    CheckLocalCheckpointValidation();
}

