#include "migration_checkpoint_frontmatter.h"
#include "migration_checkpoint_validation.h"
#include "migration_checkpoint_animation.h"
#include <cassert>
#include <cstring>
#include <fstream>
#include <iterator>
#include <vector>

struct Fixture {
    std::vector<unsigned char> bytes;
    size_t pos = 0;
    void Word(unsigned value) {
        for (unsigned shift = 0; shift < 32; shift += 8)
            bytes.push_back(static_cast<unsigned char>(value >> shift));
    }
    bool Read(void *dst, unsigned size) {
        if (size > bytes.size() - pos) return false;
        std::memcpy(dst, bytes.data() + pos, size);
        pos += size;
        return true;
    }
    bool ReadInt32(unsigned &v) { return Read(&v, sizeof(v)); }
    bool AtEnd() const { return pos == bytes.size(); }
};

int main(int argc, char **argv) {
    using namespace MigrationCheckpoint;
    if (argc == 3) {
        std::ifstream input(argv[2], std::ios::binary);
        if (!input) return 1;
        std::vector<unsigned char> capture((std::istreambuf_iterator<char>(input)), {});
        constexpr unsigned headerBytes = 0x480;
        if (capture.size() <= headerBytes || capture.size() - headerBytes > 0x180000) return 1;
        const auto *body = capture.data() + headerBytes;
        const int size = static_cast<int>(capture.size() - headerBytes);
        unsigned char scratch[LocalBlockLimit];
        LocalSegmentReader reader(scratch);
        const bool zombies = std::strcmp(argv[1], "ZM") == 0;
        const auto *pad = capture.data() + 1120;
        // Early writer captures predate the saved slot count. Their bodies
        // remain useful fixtures with the original engine's 18-slot limit.
        const auto slots = ReadLength(pad + 16);
        return !(HasValidLocalCheckpoint(body, size, size) &&
            reader.Open(body, size, size, 0) && CheckSavedDvarFraming(reader, 4096) &&
            reader.Open(body, size, size, 1) && CheckServerInitFraming(reader, zombies, 12, 160) &&
            reader.Open(body, size, size, 2) && CheckMainStatePrefix(reader, 1000) &&
            reader.Open(body, size, size, 3) && CheckLevelPrefix(reader, slots ? slots : 18,
                ReadLength(pad + 8), ReadLength(pad + 4), ReadLength(pad + 12), 4096) &&
            reader.Open(body, size, size, 6) && CheckEndMarker(reader));
    }
    assert(argc == 1);
    Fixture settings;
    settings.Word(2);
    settings.bytes.insert(settings.bytes.end(), {'x','p'});
    settings.Word(0);
    settings.Word(0xffffffffu);
    auto validSettings = [](Fixture f, unsigned capacity) { return CheckSavedDvarFraming(f, capacity); };
    assert(validSettings(settings, 1));
    assert(!validSettings(settings, 0));
    auto malformed = settings;
    malformed.bytes[5] = 0;
    assert(!validSettings(malformed, 1));
    settings.bytes.pop_back();
    assert(!validSettings(settings, 1));
    for (bool zombies : {false, true}) {
        Fixture init;
        init.bytes.resize(12 + 2 * (ConfigStringCount - (zombies ? 1 : 0)));
        init.Word(1);
        init.Word(0);
        init.Word(0);
        init.Word(1);
        init.bytes.insert(init.bytes.end(), {1,'x'});
        init.bytes.resize(init.bytes.size() + 6 * 4 + 1 + 4);
        init.Word(1);
        init.Word(0);
        init.Word(1);
        auto validInit = [zombies](Fixture f, unsigned capacity) {
            return CheckServerInitFraming(f, zombies, 1, capacity);
        };
        assert(validInit(init, 1));
        assert(!validInit(init, 0));
        init.bytes.push_back(0);
        assert(!validInit(init, 1));
        init.bytes.resize(init.bytes.size() - 2);
        assert(!validInit(init, 1));
    }
    Fixture marker;
    assert(!CheckEndMarker(marker));
    Fixture mainState;
    mainState.Word(1);
    mainState.Word(0);
    mainState.Word(0);
    mainState.bytes.resize(mainState.bytes.size() + 256 + 272);
    mainState.Word(1);
    mainState.bytes.push_back(2);
    mainState.bytes.resize(mainState.bytes.size() + 24);
    auto validMain = [](Fixture f) { return CheckMainStatePrefix(f, 1000); };
    assert(validMain(mainState));
    mainState.bytes.pop_back();
    assert(!validMain(mainState));
    Fixture animation;
    animation.Word(AnimationLayoutMarker);
    animation.Word(2 | AnimationHasTree);
    animation.bytes.insert(animation.bytes.end(), {0xff, 0xff});
    animation.bytes.resize(animation.bytes.size() + 20);
    animation.Word(7);
    animation.bytes.resize(animation.bytes.size() + 20);
    animation.Word(0xffffffffu);
    animation.bytes.resize(animation.bytes.size() + 32 * (16 + 32 + 13 * 64 + 4));
    animation.Word(1);
    animation.Word(1);
    auto validAnimation = [](Fixture f) { return CheckAnimationSegment(f, 8); };
    assert(validAnimation(animation));
    animation.bytes.back() = 1;
    assert(!validAnimation(animation));
    animation.bytes.back() = 0;
    animation.bytes[30] = 1; // Duplicate or out-of-order DObj.
    assert(!validAnimation(animation));
    marker.bytes.push_back(0);
    assert(CheckEndMarker(marker));
    marker.pos = 0;
    marker.bytes.push_back(0);
    assert(!CheckEndMarker(marker));
}
