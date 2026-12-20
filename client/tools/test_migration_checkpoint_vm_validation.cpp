#include "migration_checkpoint_validation.h"
#include "migration_checkpoint_vm_validation.h"

#include <cassert>
#include <cstring>

int main()
{
    using namespace MigrationCheckpoint;
    static unsigned char scratch[LocalBlockLimit];
    static unsigned short references[ScriptObjectCapacity];
    unsigned char body[2048];
    ScriptSaveIds ids;
    assert(ids.Enqueue(12) && ids.Enqueue(34));
    auto capture = [&](bool trailing, bool omitReferencedObject) {
        SegmentWriter writer(body, sizeof(body), scratch);
        for (unsigned i = 0; i < 4; ++i)
            assert(writer.Begin() && writer.WriteByte(0) && writer.End());
        assert(writer.Begin() && writer.WriteInt32(123));
        assert(writer.WriteByte(omitReferencedObject ? 1 : 2) && writer.WriteByte(0));
        assert(writer.WriteByte(21 << 3)); // Array with a forward reference and a function.
        assert(writer.WriteByte(2) && writer.WriteByte(0));
        assert(WriteScriptObjectReference(writer, ids, 34, 1));
        assert(writer.WriteByte(3) && writer.WriteInt32(16)); // Numeric array key.
        assert(writer.WriteByte(10 << 3) &&
               WriteScriptCodePosition(writer, "maps/mp/test", "resume", 42, 19));
        assert(writer.WriteByte(4) && writer.Write("key", 4));
        if (!omitReferencedObject) {
            assert(writer.WriteByte(18 << 3)); // Object.
            assert(writer.WriteByte(0) && writer.WriteByte(0));
        }
        assert(writer.WriteByte(11 << 3));
        assert(WriteScriptContinuationHeader(writer, ids, 1, 34, 20, [&]() {
            return WriteScriptCodePosition(writer, "", "", 0, -1);
        }));
        assert(writer.WriteByte(7 << 3) && writer.WriteInt32(123));
        for (unsigned i = 0; i < 17; ++i)
            assert(WriteScriptObjectReference(writer, ids, i ? 0 : 12, 0));
        if (trailing) assert(writer.WriteByte(0));
        assert(writer.End());
        for (unsigned i = 5; i < SegmentCount; ++i)
            assert(writer.Begin() && writer.WriteByte(0) && writer.End());
        return static_cast<int>(writer.SizeWritten());
    };
    LocalSegmentReader reader(scratch);
    auto code = [](const char *file, const char *function, unsigned checksum, unsigned offset) {
        return std::strcmp(file, "maps/mp/test") == 0 && std::strcmp(function, "resume") == 0 &&
               checksum == 42 && offset == 19;
    };
    const int valid = capture(false, false);
    assert(reader.Open(body, valid, sizeof(body), 4));
    assert(CheckScriptSegmentFraming(reader, code, references));
    assert(references[1] == 1 && references[2] == 2);
    assert(reader.Open(body, valid, sizeof(body), 4));
    assert(!CheckScriptSegmentFraming(reader,
        [](const char *, const char *, unsigned, unsigned) { return false; }, references));
    const int extraBytes = capture(true, false);
    assert(reader.Open(body, extraBytes, sizeof(body), 4));
    assert(!CheckScriptSegmentFraming(reader, code, references));
    const int missingObject = capture(false, true);
    assert(reader.Open(body, missingObject, sizeof(body), 4));
    assert(!CheckScriptSegmentFraming(reader, code, references));
}
