// From an MSVC developer prompt at the repository root:
// cl /EHsc /Iclient/Game/Client/Executable/include tests/browser_ping.cpp ws2_32.lib
// Drive the real browser packet parser and frame pump with a fake clock and socket.
#ifndef UNC_CLIENT_TIMING
#define UNC_CLIENT_TIMING 1
#endif
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <windows.h>
#include <cassert>
#include <string>
#include <vector>

static DWORD ticks;
#define GetTickCount() ticks
#include "../client/Game/Client/Executable/modules/net_direct_pc/net_direct_index.cpp"
#undef GetTickCount

static std::vector<std::string> packets;
static unsigned int host;
static const unsigned short port = 4976;

extern "C" int NetDirectSock_Send(unsigned int ip, unsigned short wirePort, const unsigned char *data, int len)
{
    assert((ip == ix_ip && ntohs(wirePort) == ix_port) || (ip == host && ntohs(wirePort) == port));
    packets.emplace_back((const char *)data, len);
    return len;
}
extern "C" int NetDirectSock_Resolve(const char *, unsigned int *) { abort(); }
extern "C" const char *NetDirectSock_LastError() { abort(); }
extern "C" void NetDirectNat_Punch(unsigned int, unsigned short) { abort(); }

static void receive(const std::string &body, bool directory = true, unsigned short peerPort = port)
{
    std::string packet = IX_PREFIX + body;
    int used = NetDirectIndex_TakePacket(directory ? ix_ip : host, htons(directory ? ix_port : peerPort),
                                         (const unsigned char *)packet.data(), (int)packet.size());
    assert(used == 1);
}
static void advance(DWORD ms)
{
    ticks += ms;
    NetDirectIndex_ClientFrame();
}
static std::string start(bool visible = false)
{
    packets.clear();
    ix_list.entries[0].ip = visible ? host : 0;
    ix_list.entries[0].port = visible ? port : 0;
    NetDirectIndex_PingList();
    std::string token = std::to_string(ix_list.pingGen) + ":0";
    assert(packets.size() == 1);
    assert(packets[0] == (visible ? "T6IX1 ping " + token : "T6IX1 probe - " + token + " ABC234"));
    return token;
}

int main()
{
    ix_ip = htonl(0xc0000201);
    ix_port = 20800;
    host = htonl(0xc0000202);
    ix_list.count = 1;
    auto &row = ix_list.entries[0];
    strcpy(row.id, "ABC234");
    const std::string endpoint = " ABC234 192.0.2.2:4976";

    // Old hosts echo generation:row unchanged. A delayed first reply must include the
    // time before the second send, even across the 32-bit clock and generation wrap.
    ticks = 0xffffff00u;
    ix_pingGeneration = 0xfffffffeu;
    auto token = start();
    receive("routeaddr " + token + endpoint);
    advance(399);
    receive("routeaddr " + token + endpoint);
    assert(packets.size() == 2 && packets[1] == "T6IX1 ping " + token);
    advance(1);
    assert(packets.size() == 3 && packets[2] == "T6IX1 ping 0:0");
    advance(45);
    receive("pong " + token, false, port + 1);
    assert(row.pingMs == -1);
    receive("pong " + token, false);
    receive("pong 0:0", false);
    assert(row.pingMs == 445 && !row.pingViaUnc);

    // A lost first packet and a fast retry measure just the retry.
    token = start();
    receive("routeaddr " + token + endpoint);
    advance(410);
    advance(37);
    receive("pong 0:0", false);
    assert(row.pingMs == -1);
    receive("pong " + packets[2].substr(11), false);
    assert(row.pingMs == 37);

    // Frequent polling never postpones fallback. A ready echo needs no second probe.
    token = start();
    receive("routeaddr " + token + endpoint);
    receive("probeready " + token + " ABC234");
    for (int i = 0; i < 119; ++i) advance(10);
    assert(packets.size() == 4 && row.pingMs == -1);
    advance(10);
    assert(packets.size() == 5 && packets.back() == "T6IX1 routeping - " + token + " ABC234");
    advance(72);
    receive("pong " + token, false);
    receive("routepong " + token + " ABC234");
    assert(row.pingMs == 72 && row.pingViaUnc);

    // Recover a missing readiness response once. Duplicate endpoints cannot restart probing.
    token = start();
    receive("routeaddr " + token + endpoint);
    advance(1200);
    receive("routeaddr " + token + endpoint);
    assert(packets.size() == 3 && packets.back() == packets.front());
    advance(2800);
    receive("probeready " + token + " ABC234");
    assert(packets.size() == 3 && row.pingMs == -1);

    // A directory with only echo support and a visible host both retain their old behavior.
    token = start();
    advance(100);
    receive("probeready " + token + " ABC234");
    advance(63);
    receive("routepong " + token + " ABC234");
    assert(row.pingMs == 63 && row.pingViaUnc);
    token = start(true);
    advance(54);
    receive("pong " + token, false);
    assert(row.pingMs == 54 && !row.pingViaUnc);
    puts("Browser ping tests passed.");
}
