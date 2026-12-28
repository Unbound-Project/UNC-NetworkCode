#include <assert.h>
#include <string.h>
#include "port_probe.h"
#include "endpoint.h"

int main(void) {
    const U32 one = 1;
    unsigned expected = sizeof(void *) == 4 ? 0 : UNC_PORT_POINTER;
    if (*(const U8 *)&one) expected |= UNC_PORT_ENDIAN;
    assert(unc_port_probe() == expected);
#if UNC_PPC_TARGET == UNC_PPC_PS3
    assert(!strcmp(UNC_DIRECTORY_ID, "ps3") && !strcmp(UNC_PLAYER_ID, "PS3"));
    assert(!UNC_WIIU_FOLLOWER);
#elif UNC_PPC_TARGET == UNC_PPC_X360
    assert(!strcmp(UNC_DIRECTORY_ID, "xbox") && !strcmp(UNC_PLAYER_ID, "XBOX"));
    assert(!UNC_WIIU_FOLLOWER);
#else
    assert(!strcmp(UNC_DIRECTORY_ID, "wiiu") && !strcmp(UNC_PLAYER_ID, "WIIU"));
    assert(UNC_WIIU_FOLLOWER);
#endif
    return 0;
}
