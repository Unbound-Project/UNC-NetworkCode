#include "migration_checkpoint_receipt.h"
#include "migration_checkpoint_validation.h"

#include <cassert>
#include <climits>
#include <iterator>
#include <vector>

int main()
{
    using MigrationCheckpoint::HasValidFraming;

    using namespace MigrationCheckpoint;
    Receipt receipt;
    assert(!receipt.IsComplete());
    assert(!receipt.Begin(0));
    assert(!receipt.Begin(TransferCapacity + 1));
    assert(receipt.Begin(2 * TransferBlockSize + 17));
    assert(receipt.ExpectedBlockSize(0) == TransferBlockSize);
    assert(receipt.ExpectedBlockSize(2) == 17);
    assert(receipt.ExpectedBlockSize(-1) == 0);
    assert(receipt.ExpectedBlockSize(3) == 0);
    assert(!receipt.AcceptBlock(3, 8));
    assert(!receipt.AcceptBlock(-1, 8));
    assert(!receipt.AcceptBlock(0, TransferBlockSize - 1));
    assert(!receipt.AcceptBlock(2, TransferBlockSize));

    // The tail can arrive out of order and an ACK retry cannot advance receipt.
    assert(receipt.AcceptBlock(2, 17));
    assert(!receipt.AcceptBlock(2, 17));
    assert(!receipt.IsComplete());
    assert(receipt.AcceptBlock(0, TransferBlockSize));
    assert(!receipt.IsComplete());
    assert(receipt.AcceptBlock(1, TransferBlockSize));
    assert(receipt.IsComplete());
    assert(!receipt.AcceptBlock(1, TransferBlockSize));
    receipt.RetryBlock(1);
    assert(!receipt.IsComplete());
    receipt.RetryBlock(1);
    assert(receipt.AcceptBlock(1, TransferBlockSize));
    assert(receipt.IsComplete());

    assert(receipt.Begin(TransferCapacity));
    assert(receipt.ExpectedBlockSize(TransferBlockCount - 1) ==
           TransferCapacity % TransferBlockSize);
    assert(!receipt.IsComplete());
    assert(receipt.Begin(TransferBlockSize));
    assert(receipt.AcceptBlock(0, TransferBlockSize));
    assert(receipt.IsComplete());

    // One minimal LZO block in each segment. This fixture exercises the
    // framing check only and does not encode any of the saved game records.
    const unsigned char segment[] = {11, 0, 0, 0, 3, 0, 0, 0, 0x11, 0, 0};
    std::vector<unsigned char> valid;
    for (unsigned int i = 0; i < MigrationCheckpoint::SegmentCount; ++i) {
        valid.insert(valid.end(), std::begin(segment), std::end(segment));
    }
    const auto bodySize = static_cast<int>(valid.size());
    assert(HasValidFraming(valid.data(), bodySize, valid.size()));
    assert(!HasValidLocalCheckpoint(valid.data(), bodySize, valid.size()));

    // A complete local-writer envelope must contain nonempty blocks and a
    // dedicated zero marker in its last segment.
    const unsigned char localSegment[] = {13, 0, 0, 0, 5, 0, 0, 0, 0x12, 0, 0x11, 0, 0};
    std::vector<unsigned char> local;
    for (unsigned i = 0; i < SegmentCount; ++i)
        local.insert(local.end(), std::begin(localSegment), std::end(localSegment));
    assert(HasValidLocalCheckpoint(local.data(), static_cast<int>(local.size()), local.size()));
    local[local.size() - 4] = 1;
    assert(!HasValidLocalCheckpoint(local.data(), static_cast<int>(local.size()), local.size()));
    local[local.size() - 4] = 0;
    assert(!HasValidLocalCheckpoint(local.data(), static_cast<int>(local.size() - 1), local.size()));

    struct {
        unsigned char *buffer;
        bool memoryOverflow = false;
        int segmentIndex, segmentStart, nonZeroCount, zeroCount, cacheBufferUsed, cacheBufferAvail, bytesUsed, bufferSize;
    } reader = {valid.data()};
    for (const unsigned index : {4u, 2u, 3u, 5u, 6u}) {
        assert(OpenSegment(reader, bodySize, index));
        assert(reader.bytesUsed == index * sizeof(segment) + 4);
        assert(reader.bufferSize == (index + 1) * sizeof(segment));
        reader.bytesUsed = reader.bufferSize;
        reader.cacheBufferAvail = 1;
        assert(!AtSegmentEnd(reader));
        reader.cacheBufferUsed = 1;
        assert(AtSegmentEnd(reader));
    }
    assert(!OpenSegment(reader, bodySize - 1, 6));
    assert(!OpenSegment(reader, bodySize, 7));

    auto multiBlock = valid;
    multiBlock.insert(multiBlock.begin() + sizeof(segment), std::begin(segment) + 4,
                      std::end(segment));
    multiBlock[0] += 7;
    assert(HasValidFraming(multiBlock.data(), static_cast<int>(multiBlock.size()),
                           multiBlock.size()));

    assert(!HasValidFraming(nullptr, bodySize, valid.size()));
    assert(!HasValidFraming(valid.data(), -1, valid.size()));
    assert(!HasValidFraming(valid.data(), INT_MAX, valid.size()));
    assert(!HasValidFraming(valid.data(), bodySize, valid.size() - 1));

    for (int size = 0; size < bodySize; ++size) {
        assert(!HasValidFraming(valid.data(), size, valid.size()));
    }

    auto malformed = valid;
    malformed[0] = 0; // A segment that would never advance the retail reader.
    assert(!HasValidFraming(malformed.data(), bodySize, malformed.size()));
    malformed[0] = 12; // A segment containing a partial second block header.
    assert(!HasValidFraming(malformed.data(), bodySize, malformed.size()));
    malformed[0] = 11;
    malformed[3] = 0x80; // A negative length in the retail signed reader.
    assert(!HasValidFraming(malformed.data(), bodySize, malformed.size()));

    malformed = valid;
    malformed[4] = 4; // A block that would read into the following segment.
    assert(!HasValidFraming(malformed.data(), bodySize, malformed.size()));
    malformed[4] = 2; // Too short for the end marker.
    assert(!HasValidFraming(malformed.data(), bodySize, malformed.size()));
    malformed[4] = 3;
    malformed.push_back(0); // Unexpected trailing data.
    assert(!HasValidFraming(malformed.data(), bodySize + 1, malformed.size()));
}
