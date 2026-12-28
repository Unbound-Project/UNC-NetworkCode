/* Offline probe for the 32-bit big-endian adapter. No OS or game calls. */
#include "port_probe.h"
#include "voice_wire.h"

static int equal_bytes(const U8 *a, const U8 *b, U32 n) {
    for (U32 i = 0; i < n; ++i) if (a[i] != b[i]) return 0;
    return 1;
}

unsigned unc_port_probe(void) {
    const U32 marker = 0x01020304u;
    const U8 order[] = {1, 2, 3, 4};
    /* One synthetic frame for seats 0 and 17. Exercise an unaligned mask. */
    const U8 wire[] = {'v',0,1, 1,0,2,0, 1, 1,0x66};
    const U8 native_frame[] = {'v',0,1, 0,2,0,1, 1, 6,0,0,0,20,0x66};
    U8 decoded[sizeof(native_frame)], encoded[sizeof(wire)];
    U32 clock = 0;
    unsigned result = 0;
    if (sizeof(U32) != 4 || sizeof(unsigned short) != 2 ||
        sizeof(unsigned long long) != 8 || (U8)256 != 0) return UNC_PORT_WIDTH;
    if (sizeof(void *) != 4) result |= UNC_PORT_POINTER;
    if (!equal_bytes((const U8 *)&marker, order, sizeof(order))) result |= UNC_PORT_ENDIAN;
    if (voice_convert(decoded, sizeof(decoded), wire, sizeof(wire), 1, &clock) != sizeof(decoded)
        || clock != 20 || !equal_bytes(decoded, native_frame, sizeof(decoded))) result |= UNC_PORT_DECODE;
    if (voice_convert(encoded, sizeof(encoded), native_frame, sizeof(native_frame), 0, &clock) != sizeof(encoded)
        || !equal_bytes(encoded, wire, sizeof(encoded))) result |= UNC_PORT_ENCODE;
    decoded[0] = 0;
    clock = 0;
    if (voice_convert(decoded, sizeof(decoded), wire, sizeof(wire)-1, 1, &clock) >= 0
        || clock || decoded[0]) result |= UNC_PORT_TRUNCATION;
    return result;
}
