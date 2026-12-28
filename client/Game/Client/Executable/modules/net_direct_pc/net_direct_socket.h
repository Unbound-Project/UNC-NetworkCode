// NOT RETAIL: direct UDP transport (see net_direct_socket.cpp).
//
// Plain C types only: net_direct_socket.cpp is compiled against the real
// <winsock2.h>, the callers against full_prelude.h, and neither may see the
// other's declarations. Addresses and ports are in network byte order.
#pragma once

#include "client_not_retail.h"

// Keep this setting consistent across the socket, browser and their callers.
#ifndef UNC_CLIENT_TIMING
#define UNC_CLIENT_TIMING 0
#endif

#if BO2_NOT_RETAIL // NOT RETAIL: direct UDP transport

#define NETDIRECT_DEFAULT_PORT 4976   // net_port default (NET_OpenIP, 0x1370)
#define NETDIRECT_PORT_TRIES 4        // net_port .. net_port + 3, as Quake 3 does

#ifdef __cplusplus
extern "C" {
#endif

// Opens the socket on the first free port of basePort .. basePort + 3 (host
// order). Returns the bound port, or 0. Safe to call from any thread; only the
// first call opens.
int NetDirectSock_Open(int basePort);

// The bound port (host order), 0 when not open.
int NetDirectSock_Port(void);

int NetDirectSock_IsTestLoopback(void);
int NetDirectSock_TestRandom(unsigned char *out, int length);
#if defined(_WIN32) && !defined(T6_NX) && !defined(__ANDROID__)
// Source address selected by the direct socket's IPv4 route to this peer.
unsigned int NetDirectSock_RouteIp(unsigned int peerIp);
#endif

// Positive length for data, 0 to stop reading. With UNC_CLIENT_TIMING enabled,
// count -1 (discarded datagram or consumed UDP reset) against the read budget.
int NetDirectSock_Recv(unsigned int *ip, unsigned short *port, unsigned char *data, int maxsize);

// Returns the bytes sent, or -1.
int NetDirectSock_Send(unsigned int ip, unsigned short port, const unsigned char *data, int length);

// IPv4 literal or host name (getaddrinfo). Returns 1 and the address on success.
int NetDirectSock_Resolve(const char *host, unsigned int *ip);

// The IPv4 interfaces that are up, loopback excluded (LAN discovery): their
// address and their directed broadcast address (0 when the interface has none,
// e.g. 26.255.255.255 for a Radmin VPN /8). Returns how many were written.
int NetDirectSock_Interfaces(unsigned int *addrs, unsigned int *broadcasts, int max);

// The last socket error as text (for console messages).
const char *NetDirectSock_LastError(void);

#ifdef __cplusplus
}
#endif

#endif
