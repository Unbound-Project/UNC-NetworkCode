#pragma once

namespace MigrationCheckpoint {

// Zero represents an absent frame animation. Positive records are one-based.
inline bool ValidLerpAnimationIndex(unsigned encoded, unsigned loaded, unsigned capacity)
{
    return encoded == 0 || (loaded <= capacity && encoded <= loaded);
}

inline bool ValidWorldListCount(int count, unsigned capacity)
{
    return count >= 0 && static_cast<unsigned>(count) <= capacity;
}

} // namespace MigrationCheckpoint
