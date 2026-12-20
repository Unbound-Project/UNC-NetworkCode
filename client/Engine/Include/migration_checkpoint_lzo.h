#pragma once

#include "migration_checkpoint.h"

namespace MigrationCheckpoint {

// LZO1X's M3 form covers 16 KiB backwards and arbitrary match lengths. Restrict
// the encoder to that form and literal runs so every output write is bounded.
class BlockCompressor {
public:
    static constexpr Size InputLimit = LocalBlockLimit;

    Size Compress(const unsigned char *input, Size size, unsigned char *output, Size capacity)
    {
        if (!input || !output || size < 8 || size > InputLimit || capacity < 3) return 0;
        source_ = input;
        output_ = output;
        capacity_ = capacity;
        used_ = 0;
        for (auto &entry : dictionary_) entry = 0;

        Size literalStart = 0;
        Size lastMatchOffset = 0;
        Size cursor = 0;
        while (cursor + 4 <= size) {
            const unsigned hash = Hash(input + cursor);
            const unsigned entry = dictionary_[hash];
            dictionary_[hash] = static_cast<unsigned short>(cursor + 1);
            if (!entry || cursor + 1 - entry > 0x4000) {
                ++cursor;
                continue;
            }
            const Size previous = entry - 1;
            Size length = 0;
            while (cursor + length < size && input[previous + length] == input[cursor + length])
                ++length;
            if (length < 4) {
                ++cursor;
                continue;
            }
            if (!Literals(literalStart, cursor - literalStart, lastMatchOffset) ||
                !Match(cursor - previous, length, lastMatchOffset)) return 0;
            cursor += length;
            literalStart = cursor;
        }

        if (!lastMatchOffset || !Literals(literalStart, size - literalStart, lastMatchOffset) ||
            !Put(0x11) || !Put(0) || !Put(0)) return 0;
        return used_;
    }

private:
    static constexpr unsigned DictionarySize = 4096;

    static unsigned Hash(const unsigned char *bytes)
    {
        const unsigned word = ReadLength(bytes);
        return (word * 0x9e3779b1u) >> 20;
    }

    bool Put(unsigned byte)
    {
        if (used_ == capacity_) return false;
        output_[used_++] = static_cast<unsigned char>(byte);
        return true;
    }

    bool ExtendedLength(Size length)
    {
        while (length > 255) {
            if (!Put(0)) return false;
            length -= 255;
        }
        return Put(static_cast<unsigned>(length));
    }

    bool Literals(Size start, Size length, Size lastMatchOffset)
    {
        if (!length) return true;
        if (lastMatchOffset && length <= 3) {
            output_[lastMatchOffset] |= static_cast<unsigned char>(length);
        } else if (!lastMatchOffset && length <= 238) {
            if (!Put(static_cast<unsigned>(length + 17))) return false;
        } else if (length <= 18) {
            if (!Put(static_cast<unsigned>(length - 3))) return false;
        } else {
            if (!Put(0) || !ExtendedLength(length - 18)) return false;
        }
        if (length > capacity_ - used_) return false;
        for (Size i = 0; i < length; ++i) output_[used_ + i] = source_[start + i];
        used_ += length;
        return true;
    }

    bool Match(Size distance, Size length, Size &lastMatchOffset)
    {
        if (length <= 33) {
            if (!Put(static_cast<unsigned>(0x20 | (length - 2)))) return false;
        } else if (!Put(0x20) || !ExtendedLength(length - 33)) {
            return false;
        }
        lastMatchOffset = used_;
        const unsigned offset = static_cast<unsigned>((distance - 1) << 2);
        return Put(offset) && Put(offset >> 8);
    }

    unsigned short dictionary_[DictionarySize];
    const unsigned char *source_;
    unsigned char *output_;
    Size capacity_;
    Size used_;
};

} // namespace MigrationCheckpoint
