#pragma once

#include "migration_checkpoint.h"

namespace MigrationCheckpoint {

// Decode only the literal runs and M3 matches produced by SegmentWriter.
// Validation callers can omit output to check lengths and backreferences
// without allocating or materializing expanded data.
inline Size DecodeLocalBlock(const unsigned char *input, Size size,
                             unsigned char *output = nullptr, Size outputCapacity = 0)
{
    if (!input || size < 5) return 0;
    const Size limit = output && outputCapacity < LocalBlockLimit ? outputCapacity : LocalBlockLimit;
    Size at = 0;
    Size produced = 0;
    auto extended = [&](Size &length) {
        while (at < size) {
            const unsigned byte = input[at++];
            const unsigned increment = byte ? byte : 255;
            if (increment > LocalBlockLimit - length) return false;
            length += increment;
            if (byte) return true;
        }
        return false;
    };
    auto literals = [&](Size length) {
        if (length > size - at || length > limit - produced) return false;
        if (output) {
            for (Size i = 0; i < length; ++i) output[produced + i] = input[at + i];
        }
        at += length;
        produced += length;
        return true;
    };

    const unsigned first = input[at++];
    if (first > 17) {
        if (!literals(first - 17)) return 0;
    } else {
        Size length = 18;
        if (first != 0 || !extended(length) || length <= 238 || !literals(length)) return 0;
    }

    bool allowLiteralRun = false;
    bool hasMatch = false;
    while (at < size) {
        const unsigned opcode = input[at++];
        if (opcode == 0x11) {
            const Size literalSize = produced + 3 +
                (produced <= 238 ? 1 : 2 + (produced - 19) / 255);
            if (size - at != 2 || input[at] != 0 || input[at + 1] != 0 ||
                (hasMatch ? size >= literalSize : size != literalSize)) return 0;
            return produced;
        }
        if (opcode < 16 && allowLiteralRun) {
            Size length = opcode ? opcode + 3 : 18;
            if ((!opcode && !extended(length)) || !literals(length)) return 0;
            allowLiteralRun = false;
            continue;
        }
        if (opcode < 0x20 || opcode >= 0x40 || opcode == 0x21) return 0;
        Size length = opcode == 0x20 ? 33 : (opcode & 31) + 2;
        if ((opcode == 0x20 && !extended(length)) || length > limit - produced ||
            size - at < 2) return 0;
        const unsigned match = input[at] | (static_cast<unsigned>(input[at + 1]) << 8);
        const Size distance = (match >> 2) + 1;
        if (distance > produced) return 0;
        hasMatch = true;
        at += 2;
        if (output) {
            for (Size i = 0; i < length; ++i)
                output[produced + i] = output[produced + i - distance];
        }
        produced += length;
        const unsigned trailing = match & 3u;
        if (!literals(trailing)) return 0;
        allowLiteralRun = trailing == 0;
    }
    return 0;
}

// This establishes the byte-level contract of the local writer. It does not
// validate the native game records represented by those bytes.
inline bool HasValidLocalCheckpoint(const unsigned char *body, int bodySize, Size capacity)
{
    if (!HasValidFraming(body, bodySize, capacity)) return false;
    Size offset = 0;
    for (unsigned segment = 0; segment < SegmentCount; ++segment) {
        const Size end = offset + ReadLength(body + offset);
        offset += LengthSize;
        while (offset < end) {
            const Size size = ReadLength(body + offset);
            offset += LengthSize;
            const Size decoded = DecodeLocalBlock(body + offset, size);
            if (!decoded || (offset + size < end && decoded != LocalBlockLimit)) return false;
            if (segment == SegmentCount - 1 &&
                (size != 5 || decoded != 1 || body[offset] != 0x12 || body[offset + 1] != 0))
                return false;
            offset += size;
        }
    }
    return true;
}

// Streaming reader for independent semantic validation outside the engine VM.
// The caller retains the body and the fixed-size, nonoverlapping scratch.
class LocalSegmentReader {
public:
    explicit LocalSegmentReader(unsigned char (&scratch)[LocalBlockLimit]) : scratch_(scratch) {}

    bool Open(const unsigned char *body, int bodySize, Size capacity, unsigned segment)
    {
        valid_ = false;
        if (!body || bodySize <= 0 || static_cast<Size>(bodySize) > capacity || segment >= SegmentCount)
            return false;
        Size offset = 0;
        for (unsigned i = 0; i <= segment; ++i) {
            const Size remaining = static_cast<Size>(bodySize) - offset;
            if (remaining < LengthSize) return false;
            const Size size = ReadLength(body + offset);
            if (size < 2 * LengthSize + 5 || size > remaining) return false;
            if (i != segment) {
                offset += size;
                continue;
            }
            body_ = body;
            next_ = offset + LengthSize;
            end_ = offset + size;
            position_ = available_ = 0;
            valid_ = true;
        }
        return valid_;
    }

    bool Read(void *output, Size count)
    {
        if (!valid_ || (!output && count)) return false;
        auto *bytes = static_cast<unsigned char *>(output);
        while (count) {
            if (position_ == available_ && !NextBlock()) {
                valid_ = false;
                return false;
            }
            const Size remaining = available_ - position_;
            const Size copy = count < remaining ? count : remaining;
            for (Size i = 0; i < copy; ++i) bytes[i] = scratch_[position_ + i];
            bytes += copy;
            position_ += copy;
            count -= copy;
        }
        return true;
    }

    bool ReadInt32(unsigned &value)
    {
        unsigned char bytes[LengthSize];
        if (!Read(bytes, sizeof(bytes))) return false;
        value = ReadLength(bytes);
        return true;
    }

    bool AtEnd() const { return valid_ && next_ == end_ && position_ == available_; }

private:
    bool NextBlock()
    {
        if (end_ - next_ < LengthSize) return false;
        const Size size = ReadLength(body_ + next_);
        next_ += LengthSize;
        if (size > end_ - next_) return false;
        available_ = DecodeLocalBlock(body_ + next_, size, scratch_, sizeof(scratch_));
        next_ += size;
        position_ = 0;
        return available_ && (next_ == end_ || available_ == LocalBlockLimit);
    }

    unsigned char (&scratch_)[LocalBlockLimit];
    const unsigned char *body_ = nullptr;
    Size next_ = 0, end_ = 0, position_ = 0, available_ = 0;
    bool valid_ = false;
};

} // namespace MigrationCheckpoint
