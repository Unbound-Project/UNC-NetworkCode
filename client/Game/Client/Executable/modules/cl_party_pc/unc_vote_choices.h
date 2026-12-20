#pragma once

// Optional suffix of an authenticated, assembled UNC MP party state. Never
// insert this into native fields: older readers must retain their byte layout.
namespace UncVoteChoices {
enum { Size = 24, MaxEntries = 64 * 32 };
inline bool Revision(const char *s) {
    if (!s || !s[0]) return true;
    for (int i = 0; i < 16; ++i)
        if (!((s[i] >= '0' && s[i] <= '9') || (s[i] >= 'a' && s[i] <= 'f'))) return false;
    return s[16] == 0;
}
inline bool Encode(unsigned char *out, const char *revision, int previous, int next, int count) {
    if (!out || !Revision(revision) || count < 1 || count > MaxEntries ||
        previous < 0 || next < 0 || previous >= count || next >= count) return false;
    out[0]='U'; out[1]='C'; out[2]='V'; out[3]='1';
    for (int i=0; i<16; ++i) out[4+i] = revision && revision[0] ? (unsigned char)revision[i] : (unsigned char)'0';
    out[20]=(unsigned char)previous; out[21]=(unsigned char)(previous >> 8);
    out[22]=(unsigned char)next; out[23]=(unsigned char)(next >> 8);
    return true;
}
// 0 = legacy (no suffix), 1 = valid, -1 = invalid. Invalid data must never
// revive a previous session's candidates or silently wrap an index.
inline int Decode(const unsigned char *data, int size, const char *revision,
                  int count, int &previous, int &next) {
    if (size == 0) return 0;
    if (!data || size != Size || !Revision(revision) || count < 1 || count > MaxEntries ||
        data[0]!='U' || data[1]!='C' || data[2]!='V' || data[3]!='1') return -1;
    for (int i=0; i<16; ++i)
        if (data[4+i] != (revision && revision[0] ? (unsigned char)revision[i] : (unsigned char)'0')) return -1;
    const int p=data[20] | (data[21]<<8), n=data[22] | (data[23]<<8);
    if (p >= count || n >= count) return -1;
    previous=p; next=n;
    return 1;
}
// Eligibility is host-local; original catalog indexes/revision never change.
inline int NextInstalled(int entry, int maps, int modes, const bool *installed, bool legacy) {
    if (!installed || maps < 1 || maps > 64 || modes < 1 || modes > 32 || entry < -1 || entry >= maps*modes) return -1;
    const int first=entry >= 0 ? entry/modes : -1;
    for (int step=1; step<=maps; ++step) {
        const int map=(first+step)%maps;
        if (installed[map]) return map*modes + (legacy ? map%modes : (entry<0 ? 0 : (entry%modes+1)%modes));
    }
    return -1;
}
}
