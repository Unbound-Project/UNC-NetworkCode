// ============================================================================
// NOT RETAIL: the socket of the direct UDP transport.
//
// Retail PC BO2 has no game socket of its own. NET_OpenIP (win_net.cpp) opens
// ip_socket only for the Xenon shim; on PC every NA_IP packet goes through
// Demonware (Sys_SendPacket -> dwSendTo -> bdSocketRouter::sendTo, and
// Sys_GetPacket -> dwRecvFrom), and the "IP" in such a netadr_t is the index
// of a registered Demonware endpoint (dwNet.cpp RegisterEndpoint), not an IPv4
// address. Without a Demonware session there is no way to reach a server.
//
// This file is a plain UDP socket for that: bound to net_port (4976 by
// default, the next three ports when it is taken, so two games can run on one
// PC), non-blocking, broadcast allowed (LAN discovery). net_direct_client.cpp
// plugs it into Sys_SendPacket / Sys_GetPacket for addresses it marks as
// direct; packets keep the retail framing (serverID short, localNetID byte,
// payload, Sys_Checksum), only the carrier changes.
//
// Compiled against the real <winsock2.h>, so no prelude here (see
// net_direct_socket.h).
// ============================================================================
#include "net_direct_socket.h"

#if BO2_NOT_RETAIL // NOT RETAIL: direct UDP transport
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <stdio.h>
#if !defined(T6_NX) && !defined(__ANDROID__)
#include <wincrypt.h>
#endif
#include <string.h>

enum {
    NETDIRECT_SOCK_CLOSED = 0,
    NETDIRECT_SOCK_OPENING = 1,
    NETDIRECT_SOCK_OPEN = 2,
    NETDIRECT_SOCK_FAILED = 3,
};

static volatile LONG netdirect_sockState = NETDIRECT_SOCK_CLOSED;
static SOCKET netdirect_sock = INVALID_SOCKET;
static int netdirect_sockPort;
static char netdirect_lastError[96];

static void NetDirectSock_SetError(const char *what, int code)
{
    _snprintf(netdirect_lastError, sizeof(netdirect_lastError) - 1, "%s failed (WSA error %d)", what, code);
    netdirect_lastError[sizeof(netdirect_lastError) - 1] = '\0';
}

extern "C" const char *NetDirectSock_LastError(void)
{
    return netdirect_lastError;
}

static bool NetDirectSock_Startup(void)
{
    WSADATA data;
    int err;

    // Reference counted; NET_InitWinsock already asked for 1.1, getaddrinfo wants 2.2.
    err = WSAStartup(MAKEWORD(2, 2), &data);
    if (err != 0) {
        NetDirectSock_SetError("WSAStartup", err);
        return false;
    }
    return true;
}

extern "C" int NetDirectSock_IsTestLoopback(void)
{
    char loopback[2] = {};
    return GetEnvironmentVariableA("BO2_TEST_LOOPBACK_ONLY", loopback, sizeof(loopback)) == 1 &&
           loopback[0] == '1';
}

extern "C" int NetDirectSock_TestRandom(unsigned char *out, int length)
{
#if defined(T6_NX) || defined(__ANDROID__)
    return 0;
#else
    HCRYPTPROV provider;
    if (!CryptAcquireContextA(&provider, nullptr, nullptr, PROV_RSA_FULL, CRYPT_VERIFYCONTEXT)) return 0;
    const BOOL generated = CryptGenRandom(provider, length, out);
    CryptReleaseContext(provider, 0);
    return generated;
#endif
}

static SOCKET NetDirectSock_Bind(int port)
{
    SOCKET s;
    sockaddr_in addr;
    u_long nonBlocking = 1;
    BOOL broadcast = TRUE;
    int receiveBuffer = 1 << 20;   // a map load reads nothing for seconds; the 64 KB default overflowed

    s = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (s == INVALID_SOCKET) {
        NetDirectSock_SetError("socket", WSAGetLastError());
        return INVALID_SOCKET;
    }
    if (ioctlsocket(s, FIONBIO, &nonBlocking) == SOCKET_ERROR) {
        NetDirectSock_SetError("ioctlsocket", WSAGetLastError());
        closesocket(s);
        return INVALID_SOCKET;
    }
    setsockopt(s, SOL_SOCKET, SO_BROADCAST, (const char *)&broadcast, sizeof(broadcast));
    setsockopt(s, SOL_SOCKET, SO_RCVBUF, (const char *)&receiveBuffer, sizeof(receiveBuffer));
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(NetDirectSock_IsTestLoopback() ? INADDR_LOOPBACK : INADDR_ANY);
    addr.sin_port = htons((u_short)port);
    if (bind(s, (const sockaddr *)&addr, sizeof(addr)) == SOCKET_ERROR) {
        NetDirectSock_SetError("bind", WSAGetLastError());
        closesocket(s);
        return INVALID_SOCKET;
    }
    return s;
}

extern "C" int NetDirectSock_Open(int basePort)
{
    LONG previous;
    int i;
    SOCKET s;

    previous = InterlockedCompareExchange(&netdirect_sockState, NETDIRECT_SOCK_OPENING, NETDIRECT_SOCK_CLOSED);
    if (previous != NETDIRECT_SOCK_CLOSED) {
        return previous == NETDIRECT_SOCK_OPEN ? netdirect_sockPort : 0;
    }
    if (basePort <= 0 || basePort > 0xffff - NETDIRECT_PORT_TRIES) {
        basePort = NETDIRECT_DEFAULT_PORT;
    }
    if (NetDirectSock_Startup()) {
        for (i = 0; i < NETDIRECT_PORT_TRIES; ++i) {
            s = NetDirectSock_Bind(basePort + i);
            if (s != INVALID_SOCKET) {
                netdirect_sock = s;
                netdirect_sockPort = basePort + i;
                InterlockedExchange(&netdirect_sockState, NETDIRECT_SOCK_OPEN);
                return netdirect_sockPort;
            }
        }
    }
    InterlockedExchange(&netdirect_sockState, NETDIRECT_SOCK_FAILED);
    return 0;
}

extern "C" int NetDirectSock_Port(void)
{
    return netdirect_sockState == NETDIRECT_SOCK_OPEN ? netdirect_sockPort : 0;
}

#if defined(_WIN32) && !defined(T6_NX) && !defined(__ANDROID__)
extern "C" unsigned int NetDirectSock_RouteIp(unsigned int peerIp)
{
    if (!NetDirectSock_Port()) return 0;
    sockaddr_in target = {}, selected = {};
    target.sin_family = AF_INET;
    target.sin_addr.s_addr = peerIp;
    DWORD length = 0;
    if (WSAIoctl(netdirect_sock, SIO_ROUTING_INTERFACE_QUERY, &target, sizeof(target),
                &selected, sizeof(selected), &length, nullptr, nullptr) ||
        length < sizeof(selected) || selected.sin_family != AF_INET)
        return 0;
    return selected.sin_addr.s_addr;
}
#endif

extern "C" int NetDirectSock_Recv(unsigned int *ip, unsigned short *port, unsigned char *data, int maxsize)
{
    sockaddr_in from;
    int fromLen = sizeof(from);
    int len;

    if (netdirect_sockState != NETDIRECT_SOCK_OPEN || maxsize <= 0) {
        return 0;
    }
    len = recvfrom(netdirect_sock, (char *)data, maxsize, 0, (sockaddr *)&from, &fromLen);
    if (len == SOCKET_ERROR) {
#if UNC_CLIENT_TIMING && defined(_WIN32) && !defined(T6_NX) && !defined(__ANDROID__)
        // Winsock consumes oversized datagrams and UDP resets. Data behind
        // them may be ready now. Stop on would-block or a persistent error.
        const int error = WSAGetLastError();
        if (error == WSAEMSGSIZE || error == WSAECONNRESET) return -1;
#endif
        return 0;
    }
    if (len <= 0 || fromLen < (int)sizeof(from) || from.sin_family != AF_INET) {
#if UNC_CLIENT_TIMING
        return -1;
#else
        return 0;
#endif
    }
    *ip = from.sin_addr.s_addr;
    *port = from.sin_port;
    return len;
}

extern "C" int NetDirectSock_Send(unsigned int ip, unsigned short port, const unsigned char *data, int length)
{
    sockaddr_in to;
    int sent;

    if (netdirect_sockState != NETDIRECT_SOCK_OPEN) {
        _snprintf(netdirect_lastError, sizeof(netdirect_lastError) - 1, "socket not open");
        return -1;
    }
    memset(&to, 0, sizeof(to));
    to.sin_family = AF_INET;
    to.sin_addr.s_addr = ip;
    to.sin_port = port;
    sent = sendto(netdirect_sock, (const char *)data, length, 0, (const sockaddr *)&to, sizeof(to));
    if (sent == SOCKET_ERROR) {
        NetDirectSock_SetError("sendto", WSAGetLastError());
        return -1;
    }
    return sent;
}

#if defined(T6_NX) // NOT RETAIL (Android/Switch guest): no SIO_GET_INTERFACE_LIST in the guest Winsock
// The host reports one local address (host slot net_local_ip, Wi-Fi first) and its netmask (slot 93).
// Broadcasts go to that subnet and to the limited 255.255.255.255 as well.
extern "C" unsigned int NX_LocalIp_NotRetail(void);     // android/guest/src/nx_stubs.cpp (host slot 82)
extern "C" unsigned int NX_LocalMask_NotRetail(void);   // (host slot 93)

extern "C" int NetDirectSock_Interfaces(unsigned int *addrs, unsigned int *broadcasts, int max)
{
    char name[64];
    struct hostent *self;
    int count = 0;

    if (max <= 0 || !NetDirectSock_Startup()) {
        return 0;
    }
    /* ANDROID PORT: the address straight from the host (Wi-Fi first); gethostbyname(own name) returned a
       different, wrong address on each run (176.246.2.165, 208.246.2.165 for 192.168.11.165). */
    (void)name;
    (void)self;
    {
        const unsigned int addr = NX_LocalIp_NotRetail();
        if (addr != 0 && addr != 0x0100007Fu) {
            const unsigned int h = ntohl(addr);
            const bool priv = (h >> 24) == 10u || (h >> 20) == 0xAC1u || (h >> 16) == 0xC0A8u;
            const unsigned int mask = NX_LocalMask_NotRetail();
            addrs[0] = addr;
            // ANDROID PORT: the subnet's broadcast (a phone did not receive 255.255.255.255, System Link
            // games list, 2026-10-19), from the interface's netmask; /24 only when the host knows none.
            broadcasts[0] = mask != 0 ? (addr | ~mask) : priv ? (addr | htonl(0xffu)) : 0xffffffffu;
            count = 1;
            if (priv && max > 1) {
                addrs[1] = addr;
                broadcasts[1] = 0xffffffffu;   // the limited broadcast too, for other netmasks
                count = 2;
            }
        }
    }
    WSACleanup();
    return count;
}
#else
extern "C" int NetDirectSock_Interfaces(unsigned int *addrs, unsigned int *broadcasts, int max)
{
    INTERFACE_INFO list[32];
    DWORD bytes = 0;
    SOCKET s;
    int count = 0;
    int n;
    int i;
    ULONG flags;
    unsigned int addr;
    unsigned int mask;

    if (max <= 0 || !NetDirectSock_Startup()) {
        return 0;
    }
    s = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (s != INVALID_SOCKET) {
        if (WSAIoctl(s, SIO_GET_INTERFACE_LIST, 0, 0, list, sizeof(list), &bytes, 0, 0) == 0) {
            n = (int)(bytes / sizeof(INTERFACE_INFO));
            for (i = 0; i < n && count < max; ++i) {
                flags = list[i].iiFlags;
                if ((flags & IFF_UP) == 0 || (flags & IFF_LOOPBACK) != 0) {
                    continue;
                }
                addr = list[i].iiAddress.AddressIn.sin_addr.s_addr;
                mask = list[i].iiNetmask.AddressIn.sin_addr.s_addr;
                addrs[count] = addr;
                broadcasts[count] = (flags & IFF_BROADCAST) != 0 ? (addr | ~mask) : 0;
                ++count;
            }
        } else {
            NetDirectSock_SetError("WSAIoctl(SIO_GET_INTERFACE_LIST)", WSAGetLastError());
        }
        closesocket(s);
    }
    WSACleanup();
    return count;
}
#endif

extern "C" int NetDirectSock_Resolve(const char *host, unsigned int *ip)
{
#if defined(T6_NX) // NOT RETAIL (Android/Switch guest): the guest Winsock resolves with gethostbyname (host slot net_resolve)
    struct hostent *entry;

    if (host == 0 || host[0] == '\0') {
        return 0;
    }
    if (inet_pton(AF_INET, host, ip) == 1) {
        return 1;
    }
    if (!NetDirectSock_Startup()) {
        return 0;
    }
    entry = gethostbyname(host);
    if (entry == 0 || entry->h_addr_list[0] == 0) {
        NetDirectSock_SetError("gethostbyname", WSAGetLastError());
        WSACleanup();
        return 0;
    }
    *ip = *(const unsigned int *)entry->h_addr_list[0];
    WSACleanup();
    return 1;
#else
    addrinfo hints;
    addrinfo *result = 0;
    int err;

    if (host == 0 || host[0] == '\0') {
        return 0;
    }
    if (inet_pton(AF_INET, host, ip) == 1) {
        return 1;
    }
    if (!NetDirectSock_Startup()) {
        return 0;
    }
    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_DGRAM;
    hints.ai_protocol = IPPROTO_UDP;
    err = getaddrinfo(host, 0, &hints, &result);
    if (err != 0 || result == 0) {
        NetDirectSock_SetError("getaddrinfo", err);
        WSACleanup();
        return 0;
    }
    *ip = ((const sockaddr_in *)result->ai_addr)->sin_addr.s_addr;
    freeaddrinfo(result);
    WSACleanup();
    return 1;
#endif
}

#endif
