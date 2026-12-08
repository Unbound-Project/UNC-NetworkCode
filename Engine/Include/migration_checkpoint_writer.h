#pragma once

#include "migration_checkpoint.h"
#include "migration_checkpoint_lzo.h"

namespace MigrationCheckpoint {

// The Windows save reader decompresses independently framed 0x7ff8-byte
// batches. Literal-only fallback keeps a deterministic bound for data that
// cannot be reduced with LZO1X matches.
class SegmentWriter {
public:
    static constexpr Size MaxBlockSize = BlockCompressor::InputLimit;

    SegmentWriter(unsigned char *destination, Size capacity,
                  unsigned char (&scratch)[MaxBlockSize])
        : body_(destination), capacity_(capacity), scratch_(scratch) {}

    bool Begin()
    {
        if (open_ || !Reserve(LengthSize)) return false;
        segmentStart_ = used_;
        used_ += LengthSize;
        open_ = true;
        return true;
    }

    bool WriteByte(unsigned char value)
    {
        return Write(&value, 1);
    }

    bool Write(const void *data, Size size)
    {
        if (!open_ || failed_ || (!data && size)) return false;
        const auto *input = static_cast<const unsigned char *>(data);
        while (size) {
            const Size available = MaxBlockSize - buffered_;
            const Size chunk = size < available ? size : available;
            for (Size i = 0; i < chunk; ++i) scratch_[buffered_ + i] = input[i];
            buffered_ += chunk;
            input += chunk;
            size -= chunk;
            if (buffered_ == MaxBlockSize && !Flush()) return false;
        }
        return true;
    }

    bool WriteInt32(unsigned int value)
    {
        unsigned char bytes[LengthSize];
        StoreLength(bytes, value);
        return Write(bytes, LengthSize);
    }

    bool End()
    {
        if (!open_ || (used_ == segmentStart_ + LengthSize && !buffered_)) return false;
        if (buffered_ && !Flush()) return false;
        if (failed_) return false;
        StoreLength(body_ + segmentStart_, static_cast<unsigned int>(used_ - segmentStart_));
        open_ = false;
        return true;
    }

    Size SizeWritten() const { return open_ || failed_ ? 0 : used_; }

private:
    static void StoreLength(unsigned char *destination, unsigned int value)
    {
        for (unsigned int i = 0; i < LengthSize; ++i)
            destination[i] = static_cast<unsigned char>(value >> (i * 8));
    }

    bool Reserve(Size bytes)
    {
        // On-disk offsets are signed 32-bit in the retail reader.
        if (failed_ || !body_ || bytes > capacity_ - used_ || bytes > 0x7fffffffu - used_) {
            failed_ = true;
            return false;
        }
        return true;
    }

    bool Flush()
    {
        const bool shortRun = buffered_ <= 238;
        const Size prefixSize = shortRun ? 1 : 2 + (buffered_ - 19) / 255;
        const Size blockSize = prefixSize + buffered_ + 3;
        if (!Reserve(LengthSize)) return false;
        Size outputCapacity = capacity_ - used_ - LengthSize;
        const Size formatCapacity = 0x7fffffffu - used_ - LengthSize;
        if (outputCapacity > formatCapacity) outputCapacity = formatCapacity;
        if (outputCapacity >= blockSize) outputCapacity = blockSize - 1;
        const Size compressedSize = compressor_.Compress(
            scratch_, buffered_, body_ + used_ + LengthSize, outputCapacity);
        if (compressedSize) {
            StoreLength(body_ + used_, static_cast<unsigned int>(compressedSize));
            used_ += LengthSize + compressedSize;
            buffered_ = 0;
            return true;
        }
        if (!Reserve(LengthSize + blockSize)) return false;
        StoreLength(body_ + used_, static_cast<unsigned int>(blockSize));
        used_ += LengthSize;
        if (shortRun) {
            body_[used_++] = static_cast<unsigned char>(buffered_ + 17);
        } else {
            Size length = buffered_ - 18;
            body_[used_++] = 0;
            while (length > 255) {
                body_[used_++] = 0;
                length -= 255;
            }
            body_[used_++] = static_cast<unsigned char>(length);
        }
        for (Size i = 0; i < buffered_; ++i) body_[used_++] = scratch_[i];
        body_[used_++] = 0x11;
        body_[used_++] = 0;
        body_[used_++] = 0;
        buffered_ = 0;
        return true;
    }

    unsigned char *body_;
    Size capacity_;
    unsigned char (&scratch_)[MaxBlockSize];
    BlockCompressor compressor_;
    Size used_ = 0;
    Size segmentStart_ = 0;
    Size buffered_ = 0;
    bool open_ = false;
    bool failed_ = false;
};

constexpr int ConfigStringLimit = 0x7ff;
constexpr int ZombieConfigStringSkip = 0x424;
constexpr int ConfigStringCount = 0xaf6;
constexpr unsigned SaveDvarFlag = 0x2000;
constexpr unsigned SaveDvarStringLimit = 0x3ff;

inline bool WriteDvarString(SegmentWriter &writer, const char *text)
{
    if (!text) return false;
    unsigned length = 0;
    while (length < SaveDvarStringLimit && text[length]) ++length;
    return writer.WriteInt32(length) && writer.Write(text, length);
}

// Registry traversal is supplied by the caller, which holds the dvar read lock.
template <typename Dvar, typename ValueToString>
bool WriteDvars(SegmentWriter &writer, Dvar *const *buckets, Size bucketCount,
                ValueToString valueToString, unsigned flag = SaveDvarFlag)
{
    for (Size bucket = 0; bucket < bucketCount; ++bucket) {
        for (auto *dvar = buckets[bucket]; dvar; dvar = dvar->hashNext) {
            if ((dvar->flags & flag) == 0) continue;
            if (!WriteDvarString(writer, dvar->name) ||
                !WriteDvarString(writer, valueToString(dvar))) return false;
        }
    }
    return writer.WriteInt32(0xffffffffu);
}

// Inverse of SV_LoadConfigstrings. The Zombies omission is relative to
// the first record of this particular range, just as it is in the reader.
template <typename ReadConfigString>
bool WriteConfigStrings(SegmentWriter &writer, int first, int count, bool zombies,
                        ReadConfigString read)
{
    if (first < 0 || first > ConfigStringCount || count < 0 ||
        count > ConfigStringCount - first) return false;
    for (int relative = 0; relative < count; ++relative) {
        if (zombies && relative == ZombieConfigStringSkip) continue;
        char value[ConfigStringLimit + 2] = {};
        read(first + relative, value, sizeof(value));
        unsigned int length = 0;
        while (length <= ConfigStringLimit && value[length]) ++length;
        if (length > ConfigStringLimit) return false;
        if (!writer.WriteByte(static_cast<unsigned char>(length)) ||
            !writer.WriteByte(static_cast<unsigned char>(length >> 8)) ||
            !writer.Write(value, length)) return false;
    }
    return true;
}

// Inverse of LoadClientFields. Names are written instead of local script
// string IDs and the loader recomputes the aggregate hash after remapping.
template <typename FieldSystem, typename ResolveString>
bool WriteClientFields(SegmentWriter &writer, const FieldSystem &system,
                       ResolveString resolve)
{
    if (!writer.WriteInt32(system.bRegistrationFinished) ||
        !writer.WriteInt32(system.fieldHash) || !writer.WriteInt32(system.highestVersionUsed))
        return false;

    for (const auto &set : system.clientFieldSets) {
        const int maxFields = sizeof(set.pFields) / sizeof(set.pFields[0]);
        if (set.numFields < 0 || set.numFields > maxFields || set.numNetFields < 0 ||
            set.numNetFields > maxFields || (set.numNetFields && !set.pNetFields) ||
            !writer.WriteInt32(set.numFields)) return false;
        for (int i = 0; i < set.numFields; ++i) {
            const auto *field = set.pFields[i];
            if (!field) return false;
            const char *name = field->nameHash ? resolve(field->nameHash) : "";
            if (!name) return false;
            unsigned char length = 0;
            while (length < 0x7f && name[length]) ++length;
            if (name[length]) return false;
            static_assert(sizeof(float) == LengthSize);
            if (!writer.WriteByte(length) || !writer.Write(name, length) ||
                !writer.WriteInt32(field->fieldOffset) || !writer.WriteInt32(field->fieldType) ||
                !writer.Write(&field->floatMin, LengthSize) || !writer.Write(&field->floatMax, LengthSize) ||
                !writer.WriteInt32(field->accessMask) || !writer.WriteInt32(field->bSplitscreenHostOnly) ||
                !writer.WriteByte(field->bitOffset) || !writer.WriteInt32(field->numBits)) return false;
        }
        if (!writer.WriteInt32(set.numNetFields)) return false;
        for (int i = 0; i < set.numNetFields; ++i) {
            if (!writer.WriteInt32(set.pNetFields[i].bitsUsed) ||
                !writer.WriteInt32(set.pNetFields[i].netFieldOffset)) return false;
        }
    }
    return true;
}
} // namespace MigrationCheckpoint

bool G_WriteMigrationDvarSegment(MigrationCheckpoint::SegmentWriter &writer);
bool G_WriteMigrationServerInitSegment(MigrationCheckpoint::SegmentWriter &writer);

bool G_WriteMigrationMainStatePrefix(MigrationCheckpoint::SegmentWriter &writer);
bool G_WriteMigrationSpawnState(MigrationCheckpoint::SegmentWriter &writer);
bool G_WriteMigrationGlassState(MigrationCheckpoint::SegmentWriter &writer);
