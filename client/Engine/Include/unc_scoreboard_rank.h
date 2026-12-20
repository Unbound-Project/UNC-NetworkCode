#pragma once

// Display metadata on the peer connection. It never grants XP or unlocks.
namespace UNCScoreboardRank {
inline bool ReadNumber(const char *&text, int maximum, int &value)
{
    if (*text < '0' || *text > '9') return false;
    value = 0;
    do {
        value = value * 10 + (*text++ - '0');
        if (value > maximum) return false;
    } while (*text >= '0' && *text <= '9');
    return true;
}

inline bool ReadToken(const char *text, int &level, int &prestige)
{
    if (!text || text[0] != 'u' || text[1] != 'r' || text[2] != '1' || text[3] != '.')
        return false;
    text += 4;
    int parsedLevel, parsedPrestige;
    if (!ReadNumber(text, 55, parsedLevel) || parsedLevel < 1 || *text++ != '.' ||
        !ReadNumber(text, 11, parsedPrestige) || *text) return false;
    level = parsedLevel;
    prestige = parsedPrestige;
    return true;
}

inline bool ReadPlayerInfo(const char *text, unsigned long long expectedXuid, int &level, int &prestige)
{
    if (!text || !expectedXuid) return false;
    unsigned long long xuid = 0;
    unsigned digits = 0;
    while (*text && *text != ' ') {
        const char c = *text++;
        int digit;
        if (c >= '0' && c <= '9') digit = c - '0';
        else if (c >= 'a' && c <= 'f') digit = c - 'a' + 10;
        else if (c >= 'A' && c <= 'F') digit = c - 'A' + 10;
        else return false;
        if (++digits > 16) return false;
        xuid = xuid * 16 + digit;
    }
    if (xuid != expectedXuid) return false;
    for (int field = 0; field < 4; ++field) {
        while (*text == ' ') ++text;
        if (!*text) return false;
        while (*text && *text != ' ') ++text;
    }
    while (*text == ' ') ++text;
    return ReadToken(text, level, prestige);
}
}
