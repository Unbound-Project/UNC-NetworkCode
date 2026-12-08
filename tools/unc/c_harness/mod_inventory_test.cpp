// Actual mod scan worker and conservative loose-GSC inventory.
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "net_direct_mod.h"
extern "C" int NetDirectSock_Resolve(const char *, unsigned int *) { return 0; }
int main(int argc, char **argv)
{
    if (argc == 4 && strcmp(argv[1], "hostname") == 0) {
        char wire[64];
        NetDirectMod_HostName(argv[2], atoi(argv[3]), wire, sizeof(wire));
        puts(wire);
        return 0;
    }
    if (argc != 3) return 2;
    char hash[NETDIRECT_MOD_HASH], lines[NETDIRECT_MOD_LIST], error[128];
    if (NetDirectMod_ServerOnly(argv[1])) return 3; // unknown never bypasses
    int state;
    do {
        state = NetDirectMod_Scan(argv[1], hash, lines, sizeof(lines), error, sizeof(error));
        if (state == NETDIRECT_MOD_BUSY) Sleep(1);
    } while (state == NETDIRECT_MOD_BUSY);
    int result = NetDirectMod_ServerOnly(argv[1]);
    if (result != atoi(argv[2])) {
        printf("inventory=%d expected=%s state=%d\n", result, argv[2], state);
        return 1;
    }
    return 0;
}
