#include "unc_zombie_stats.h"

#include <cassert>
#include <climits>
#include <cstring>

int main()
{
    using namespace UNCZombieStats;

    assert(std::strcmp(Names[0], "time_played_total") == 0);
    assert(std::strcmp(Names[1], "weighted_downs") == 0);
    assert(std::strcmp(Names[2], "weighted_rounds_played") == 0);
    assert(IsValidDelta(1, 1000));
    assert(IsValidDelta(Count - 1, -1));
    assert(!IsValidDelta(Count, 1));
    assert(!IsValidDelta(0, 0));
    assert(!IsValidDelta(0, 1001));
    assert(!IsValidDelta(0, INT_MIN));
    assert(Accumulate(0, 1000, UINT_MAX) == 1000);
    assert(Accumulate(0, -1, UINT_MAX) == 0);
    assert(Accumulate(10, -1, UINT_MAX) == 9);
    assert(Accumulate(UINT_MAX - 10, 1000, UINT_MAX) == UINT_MAX);
    assert(Accumulate(INT_MAX - 10, 1000, INT_MAX) == INT_MAX);
    assert(Accumulate(254, 1000, 255) == 255);
}
