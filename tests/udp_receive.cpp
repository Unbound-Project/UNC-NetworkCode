// Build with MSVC from the repository root.
// cl /EHsc /Iclient/Game/Client/Executable/include tests/udp_receive.cpp ws2_32.lib advapi32.lib
// Only uses the loopback interface. Never contacts a host or the UNC directory.
#ifndef UNC_CLIENT_TIMING
#define UNC_CLIENT_TIMING 1
#endif
#include <cassert>
#include <initializer_list>
#include "../client/Game/Client/Executable/modules/net_direct_pc/net_direct_socket.cpp"

int main() {
    assert(SetEnvironmentVariableA("BO2_TEST_LOOPBACK_ONLY", "1"));
    assert(NetDirectSock_IsTestLoopback());
    assert(NetDirectSock_Startup());
    netdirect_sock = NetDirectSock_Bind(0);
    assert(netdirect_sock != INVALID_SOCKET);
    sockaddr_in local = {};
    int size = sizeof(local);
    assert(!getsockname(netdirect_sock, (sockaddr *)&local, &size));
    assert(local.sin_addr.s_addr == htonl(INADDR_LOOPBACK));
    netdirect_sockState = NETDIRECT_SOCK_OPEN;
    SOCKET source = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    assert(source != INVALID_SOCKET);
    const char msg[] = "marker";
    unsigned char buf[16];
    unsigned int ip;
    unsigned short port;
    auto recvOne = [&]() { return NetDirectSock_Recv(&ip, &port, buf, sizeof(buf)); };
    auto sendOne = [&](const char *p, int len) {
        assert(sendto(source, p, len, 0, (const sockaddr *)&local, sizeof(local)) == len);
    };
    assert(recvOne() == 0);
    for (int drops : {0, 1, 63, 64}) {
        char tooLarge[sizeof(buf)+1] = {};
        for (int i=0; i<drops; ++i) sendOne(tooLarge, i%2 ? 0 : sizeof(tooLarge));
        sendOne(msg, sizeof(msg));
        int count = 0, passes = 0;
        bool found = false;
        while (!found && passes < 2) {
            ++passes;
            for (int tries=0; tries<64; ++tries) {
                int len = recvOne();
                if (len < 0) { ++count; continue; }
                assert(len == sizeof(msg) && !memcmp(buf, msg, sizeof(msg)));
                found = true;
                break;
            }
        }
        assert(found && count == drops && passes == 1 + drops/64);
        assert(recvOne() == 0);
        printf("UDP loopback passed with %d discards in %d pass(es).\n", drops, passes);
    }
    closesocket(source);
    closesocket(netdirect_sock);
    WSACleanup();
}
