#pragma once
// Pure validation shared by the runtime and standalone malformed-packet tests.
inline bool UNCVoice_ValidEnvelope(const unsigned char *d, int len) {
    if (!d || len < 9 || len > 1269 || d[3] != 255 || d[4] != 255 || d[5] != 255 ||
        d[6] != 255 ||
        (d[2] & 15) >= 5 || (d[2] >> 4) >= 5) return false;
    bool be = d[0] == 4 && d[1] == 0x57;
    if (!be && !(d[0] == 0x57 && d[1] == 4)) return false;
    unsigned int sum = 0;
    int payload = len - 5;
    for (int i = 0; i < payload; i += 2)
        sum += i + 1 < payload ? ((unsigned int)d[3 + i] << 8) | d[4 + i] : d[3 + i];
    while (sum >> 16) sum = (sum & 65535) + (sum >> 16);
    unsigned int expected = be ? ((unsigned int)d[len - 2] << 8) | d[len - 1] :
                                (unsigned int)d[len - 2] | ((unsigned int)d[len - 1] << 8);
    if (((~sum) & 65535) != expected) return false;
    return true;
}
inline bool UNCVoice_ValidPacket(const unsigned char *d, int len) {
    if (!UNCVoice_ValidEnvelope(d, len) || len < 19 || d[7] != 'v' || d[8] != 0 ||
        d[9] >= 18 || d[14] < 1 || d[14] > 40) return false;
    int pos = 15;
    for (int i = 0; i < d[14]; ++i) {
        if (pos >= len - 2) return false;
        int size = d[pos++];
        if (!size || pos + size > len - 2) return false;
        pos += size;
    }
    return pos == len - 2;
}
inline bool UNCVoice_ValidConnectivityPacket(const unsigned char *d, int len) {
    return len == 13 && UNCVoice_ValidEnvelope(d, len) && d[7] == 'v' && d[8] == 't' && d[9] == 0 && d[10] < 18;
}
inline bool UNCVoice_PeerEndpointMatches(unsigned int expectedIp, unsigned short expectedPort,
                                        unsigned int actualIp, unsigned short actualPort) {
    return expectedIp != 0 && expectedPort != 0 && expectedIp == actualIp && expectedPort == actualPort;
}
// Canonical UNC voice is little-endian regardless of platform or UDP envelope.
// Native console framing is translated at the console transport boundary.
inline unsigned int UNCVoice_ReadRecipientMask(const unsigned char *bytes) {
    unsigned int mask = 0;
    for (int i = 0; i < 4; ++i) mask |= (unsigned int)bytes[i] << (8 * i);
    return mask;
}
inline void UNCVoice_WriteRecipientMask(unsigned char *bytes, unsigned int mask) {
    for (int i = 0; i < 4; ++i) bytes[i] = (unsigned char)(mask >> (8 * i));
}
inline bool UNCVoice_DeliverLocally(unsigned int mask, int localSlot) {
    return localSlot >= 0 && localSlot < 18 && !(mask & ~0x3ffffu) && (!mask || (mask & (1u << localSlot)));
}
inline unsigned int UNCVoice_ForwardRecipients(unsigned int mask, int localSlot, int speakerSlot) {
    if ((mask & ~0x3ffffu) || localSlot < 0 || localSlot >= 18 || speakerSlot < 0 || speakerSlot >= 18) return 0;
    return mask & ~(1u << localSlot) & ~(1u << speakerSlot);
}
