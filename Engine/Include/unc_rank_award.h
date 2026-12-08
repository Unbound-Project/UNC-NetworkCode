#pragma once

namespace UNCRankAward {

constexpr unsigned MatchLowPad = 6;
constexpr unsigned MatchHighPad = 7;

struct Id {
    unsigned low;
    unsigned high;

    explicit operator bool() const { return low || high; }
    bool operator==(const Id &other) const { return low == other.low && high == other.high; }
};

struct Stamp {
    Id match;
    Id authority;
    unsigned sequence;
};

inline bool ParseWord(const char *text, unsigned &value)
{
    value = 0;
    if (!*text) return false;
    for (; *text; ++text) {
        if (*text < '0' || *text > '9') return false;
        const unsigned digit = *text - '0';
        if (value > (~0u - digit) / 10) return false;
        value = value * 10 + digit;
    }
    return true;
}

class Cursor {
public:
    bool Accepts(const Stamp &award) const
    {
        if (!award.match || !award.authority || !award.sequence) return false;
        for (const auto &stream : streams)
            if (SameStream(stream, award)) return award.sequence > stream.sequence;
        return true;
    }

    void Commit(const Stamp &award)
    {
        for (auto &stream : streams) {
            if (!SameStream(stream, award)) continue;
            stream.sequence = award.sequence;
            return;
        }
        streams[next++ % (sizeof(streams) / sizeof(streams[0]))] = award;
    }

private:
    static bool SameStream(const Stamp &left, const Stamp &right)
    {
        return left.sequence && left.match == right.match && left.authority == right.authority;
    }

    Stamp streams[32] = {};
    unsigned next = 0;
};

} // namespace UNCRankAward

void SV_ResetUNCRankAwards();
UNCRankAward::Id SV_GetUNCRankMatchId();
void SV_RestoreUNCRankMatchId(UNCRankAward::Id match);
bool SV_UNCFollowerStatsTestEnabled();
void SV_LogUNCFollowerScore(unsigned slot, bool restored);
