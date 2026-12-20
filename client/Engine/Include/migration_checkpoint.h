#pragma once

namespace MigrationCheckpoint {

using Size = decltype(sizeof(0));
constexpr int SaveVersion = 0x49;
constexpr unsigned int NetworkProtocol = 0x82b;
constexpr unsigned int SegmentCount = 7;
constexpr Size LengthSize = 4;
constexpr Size LocalBlockLimit = 0x7ff8;

inline unsigned int ReadLength(const unsigned char *bytes)
{
    static_assert(sizeof(unsigned int) == LengthSize);
    return static_cast<unsigned int>(bytes[0]) |
           (static_cast<unsigned int>(bytes[1]) << 8) |
           (static_cast<unsigned int>(bytes[2]) << 16) |
           (static_cast<unsigned int>(bytes[3]) << 24);
}

// Set the native reader's capacity to the selected segment end. The caller
// retains the complete body size so later out-of-order seeks remain possible.
template <typename File>
bool OpenSegment(File &file, int bodySize, unsigned requested)
{
    if (!file.buffer || file.memoryOverflow || bodySize <= 0 || requested >= SegmentCount)
        return false;
    unsigned offset = 0;
    for (unsigned i = 0; i <= requested; ++i) {
        const unsigned remaining = static_cast<unsigned>(bodySize) - offset;
        if (remaining < LengthSize) return false;
        const unsigned size = ReadLength(file.buffer + offset);
        if (size < 2 * LengthSize + 3 || size > remaining) return false;
        if (i == requested) {
            file.segmentIndex = requested;
            file.segmentStart = offset;
            file.nonZeroCount = file.zeroCount = 0;
            file.cacheBufferUsed = file.cacheBufferAvail = 0;
            file.bytesUsed = offset + LengthSize;
            file.bufferSize = offset + size;
            return true;
        }
        offset += size;
    }
    return false;
}

template <typename File>
bool AtSegmentEnd(const File &file)
{
    return !file.memoryOverflow && file.bytesUsed == file.bufferSize &&
           file.cacheBufferUsed == file.cacheBufferAvail;
}

// Check the outer MemoryFile layout before the retail loader follows any
// offsets or passes a compressed block to its decoder. The caller must
// independently establish provenance and validate the checkpoint payload.
inline bool HasValidFraming(const unsigned char *body, int bodySize,
                            Size bufferCapacity)
{
    if (!body || bodySize <= 0 || static_cast<Size>(bodySize) > bufferCapacity) {
        return false;
    }

    const auto end = static_cast<Size>(bodySize);
    Size cursor = 0;
    for (unsigned int segment = 0; segment < SegmentCount; ++segment) {
        if (end - cursor < LengthSize) {
            return false;
        }
        const auto segmentSize = ReadLength(body + cursor);
        if (segmentSize < 2 * LengthSize + 3 || segmentSize > end - cursor) {
            return false;
        }
        const auto segmentEnd = cursor + segmentSize;
        cursor += LengthSize;
        while (cursor < segmentEnd) {
            if (segmentEnd - cursor < LengthSize) {
                return false;
            }
            const auto blockSize = ReadLength(body + cursor);
            cursor += LengthSize;
            // An LZO1X block needs at least its three-byte end marker.
            if (blockSize < 3 || blockSize > segmentEnd - cursor) {
                return false;
            }
            cursor += blockSize;
        }
    }
    return cursor == end;
}

} // namespace MigrationCheckpoint
