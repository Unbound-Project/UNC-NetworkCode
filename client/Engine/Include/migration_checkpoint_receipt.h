#pragma once
#include "migration_checkpoint.h"

namespace MigrationCheckpoint {

// The stock migration sender breaks the body into 1200-byte datagrams.
constexpr int TransferBlockSize = 1200;
constexpr int TransferCapacity = 0x180000;
constexpr int TransferBlockCount = (TransferCapacity + TransferBlockSize - 1) / TransferBlockSize;

inline int BlockSizeForBody(int bodySize, int block)
{
    if (bodySize <= 0 || bodySize > TransferCapacity) return 0;
    if (block < 0 || block >= TransferBlockCount) return 0;
    const int available = bodySize - block * TransferBlockSize;
    if (available <= 0) return 0;
    return available < TransferBlockSize ? available : TransferBlockSize;
}

struct Receipt {
    int bodySize = 0;
    int remaining = 0;
    bool received[TransferBlockCount] = {};

    bool Begin(int size)
    {
        if (size <= 0 || size > TransferCapacity) return false;
        *this = {};
        bodySize = size;
        remaining = (size + TransferBlockSize - 1) / TransferBlockSize;
        return true;
    }

    int ExpectedBlockSize(int block) const
    {
        return BlockSizeForBody(bodySize, block);
    }

    bool IsComplete() const { return bodySize > 0 && remaining == 0; }

    bool AcceptBlock(int block, int size)
    {
        if (!size || size != ExpectedBlockSize(block) || received[block]) return false;
        received[block] = true;
        --remaining;
        return true;
    }

    void RetryBlock(int block)
    {
        if (block < 0 || block >= TransferBlockCount || !received[block]) return;
        received[block] = false;
        ++remaining;
    }
};

} // namespace MigrationCheckpoint
