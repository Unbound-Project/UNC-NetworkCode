#pragma once

#include "migration_checkpoint_writer.h"

namespace MigrationCheckpoint {

// Scr_InitVariables allocates two 0xc000-byte identity tables for the server.
constexpr unsigned ScriptObjectCapacity = 0x6000;

// Kept separate from the running VM. A failed prewalk cannot leave partially
// updated save IDs behind, and a later serializer must explicitly use this map.
class ScriptSaveIds {
public:
    void Reset()
    {
        for (unsigned i = 0; i < ScriptObjectCapacity; ++i) forward_[i] = 0;
        reverse_[0] = 0;
        count_ = 0;
    }

    bool Enqueue(unsigned runtimeId)
    {
        if (!runtimeId) return true;
        if (runtimeId >= ScriptObjectCapacity) return false;
        if (forward_[runtimeId]) return true;
        if (count_ >= ScriptObjectCapacity - 1) return false;
        const auto compact = ++count_;
        forward_[runtimeId] = compact;
        reverse_[compact] = static_cast<unsigned short>(runtimeId);
        return true;
    }

    template <typename Visit>
    bool AddRoot(unsigned runtimeId, Visit visit)
    {
        // The donor expands only newly queued entries after each successive root.
        unsigned cursor = Count();
        if (!Enqueue(runtimeId)) return false;
        while (cursor < Count()) {
            if (!visit(reverse_[++cursor])) return false;
        }
        return true;
    }

    unsigned Count() const { return count_; }
    unsigned RuntimeId(unsigned compact) const { return compact <= count_ ? reverse_[compact] : 0; }

    bool Resolve(unsigned runtimeId, unsigned short &compact) const
    {
        if (runtimeId >= ScriptObjectCapacity) return false;
        compact = forward_[runtimeId];
        return !runtimeId || compact != 0;
    }

private:
    unsigned short forward_[ScriptObjectCapacity] = {};
    unsigned short reverse_[ScriptObjectCapacity] = {};
    unsigned short count_ = 0;
};

// The checked reader supports the explicit little-endian 16-bit form whenever
// the opcode's upper five bits are zero. A writer needs no rolling cache if it
// uses this native uncompressed reference form for all of its references.
inline bool WriteScriptObjectReference(SegmentWriter &writer, const ScriptSaveIds &ids,
                                       unsigned runtimeId, unsigned opcode)
{
    unsigned short compact = 0;
    return opcode < 8 && ids.Resolve(runtimeId, compact) &&
           writer.WriteByte(static_cast<unsigned char>(opcode)) &&
           writer.WriteByte(static_cast<unsigned char>(compact)) &&
           writer.WriteByte(static_cast<unsigned char>(compact >> 8));
}

inline bool WriteScriptCodePosition(SegmentWriter &writer, const char *file, const char *function,
                                    unsigned checksum, int offset)
{
    if (!file || !function || offset < -1) return false;
    unsigned fileLength = 0, functionLength = 0;
    while (fileLength < 64 && file[fileLength]) ++fileLength;
    while (functionLength < 64 && function[functionLength]) ++functionLength;
    if (fileLength >= 64 || functionLength >= 64) return false;
    if (offset >= 0 && (!fileLength || !functionLength)) return false;
    if (offset == -1 && (fileLength || functionLength || checksum)) return false;
    return writer.Write(file, fileLength + 1) && writer.Write(function, functionLength + 1) &&
           writer.WriteInt32(checksum) && writer.WriteInt32(static_cast<unsigned>(offset));
}

// Donor 0x508540 emits count, symbolic code position, local-object ID,
// wait time and then one value record per archived slot.
template <typename WritePosition>
bool WriteScriptContinuationHeader(SegmentWriter &writer, const ScriptSaveIds &ids,
                                   unsigned count, unsigned localId, int waitTime,
                                   WritePosition writePosition)
{
    return count <= 0xffff && writer.WriteByte(static_cast<unsigned char>(count)) &&
           writer.WriteByte(static_cast<unsigned char>(count >> 8)) && writePosition() &&
           WriteScriptObjectReference(writer, ids, localId, 0) &&
           writer.WriteInt32(static_cast<unsigned>(waitTime));
}

} // namespace MigrationCheckpoint

bool Scr_CollectMigrationSaveIds(MigrationCheckpoint::ScriptSaveIds &ids);
bool Scr_AddMigrationSaveRoot(MigrationCheckpoint::ScriptSaveIds &ids, unsigned root);
bool Scr_WriteMigrationCodePosition(MigrationCheckpoint::SegmentWriter &writer, unsigned char *position);
bool Scr_ValidateMigrationCodePosition(const char *file, const char *function,
                                       unsigned checksum, unsigned relative);

struct VariableValue;
bool Scr_WriteMigrationValue(MigrationCheckpoint::SegmentWriter &writer,
                             const MigrationCheckpoint::ScriptSaveIds &ids,
                             const VariableValue &value);
bool Scr_WriteMigrationScriptSegment(MigrationCheckpoint::SegmentWriter &writer,
                                     const MigrationCheckpoint::ScriptSaveIds &ids);
