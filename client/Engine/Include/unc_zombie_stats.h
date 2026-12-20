#pragma once

// IDs carried by the reliable match command. Keep the order stable.
namespace UNCZombieStats {
constexpr const char *Names[] = {
    "time_played_total", "weighted_downs", "weighted_rounds_played",
    "kills", "rounds", "downs", "deaths", "headshots", "revives", "wins", "losses"
};
constexpr unsigned Count = sizeof(Names) / sizeof(Names[0]);

inline bool IsValidDelta(unsigned stat, int delta)
{
    return stat < Count && delta >= -1000 && delta <= 1000 && delta != 0;
}

inline unsigned Accumulate(unsigned current, int delta, unsigned limit)
{
    const long long next = static_cast<long long>(current) + delta;
    if (next <= 0) return 0;
    if (next >= limit) return limit;
    return static_cast<unsigned>(next);
}
}
