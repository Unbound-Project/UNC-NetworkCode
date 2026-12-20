// NOT RETAIL: playing over the internet without a VPN (network plan phase 4),
// see net_direct_nat.cpp.
//
// Plain C types only, as net_direct_socket.h: the implementation is compiled
// against the real <winsock2.h>, the callers against full_prelude.h.
#pragma once

#include "client_not_retail.h"

#if BO2_NOT_RETAIL // NOT RETAIL: NAT traversal for the direct transport

#ifdef __cplusplus
extern "C" {
#endif

enum {
    NETDIRECT_UPNP_OFF = 0,        // not asked (not hosting, or net_upnp 0)
    NETDIRECT_UPNP_OK = 1,         // the router forwards upnpExtPort to this game
    NETDIRECT_UPNP_NOROUTER = 2,   // no UPnP router answered
    NETDIRECT_UPNP_FAILED = 3,     // a router answered but refused (upnpDetail says why)
    NETDIRECT_UPNP_DOUBLENAT = 4,  // forwarded, but the router's WAN address is private (CGNAT)
};

typedef struct NetDirectNatResult {
    int generation;               // counts finished runs; 0 = none yet
    int stunAnswers;              // STUN servers that answered (0..2)
    unsigned int stunIp;          // this game's socket as the internet sees it (network order)
    unsigned short stunPort;      // host order
    int stunSymmetric;            // two servers saw different mappings: hole punching will not work
    int upnp;                     // NETDIRECT_UPNP_*
    unsigned int upnpExtIp;       // network order
    unsigned short upnpExtPort;   // host order
    unsigned int localIp;         // this PC on the router's network (network order)
    char upnpDetail[96];
    // NETDIRECT_UPNP_OK only: what GetSpecificPortMappingEntry says the port
    // goes to. 1 = this PC and port, -1 = something else (upnpMappedIp/Port),
    // 0 = the router did not say. Even 1 does not prove that the router's
    // firewall lets strangers in; some accept the mapping and still do not.
    int upnpVerified;
    unsigned int upnpMappedIp;    // network order
    unsigned short upnpMappedPort;   // host order
} NetDirectNatResult;

// Starts a run (STUN, then UPnP when wantUpnp) on a worker thread for the game
// socket bound to localPort (host order). Returns 1 when started, 0 when one is
// already running.
int NetDirectNat_Start(int localPort, int wantUpnp);

int NetDirectNat_Busy(void);
void NetDirectNat_GetResult(NetDirectNatResult *out);

// Game thread, every few seconds while hosting: one STUN request from the game
// socket, so the router keeps its mapping for it (an idle mapping expires in
// 30 s to a few minutes and the invite code stops answering). Returns 1 when
// the previous keepalive's answer moved the mapping; the result then has the
// new address.
int NetDirectNat_KeepAlive(void);

// Recv hook side, any thread: 1 when the datagram is a STUN answer or a punch
// (not for the engine). ip and port in network order.
int NetDirectNat_TakePacket(unsigned int ip, unsigned short port, const unsigned char *data, int len);

// Sends punch datagrams to ip (network order) : port (host order), so this
// side's NAT lets that peer's packets in: 12 in the first 1.2 s, then one a
// second, until any packet from the peer arrives (a punch answers with an ack)
// or 20 s pass. A peer already being punched is not started again.
void NetDirectNat_Punch(unsigned int ip, unsigned short port);

// Recv hook, every datagram before NetDirectNat_TakePacket: a packet from a
// peer being punched confirms that punch. Network order.
void NetDirectNat_NoteFrom(unsigned int ip, unsigned short port);

// 1 and a finished punch (port in host order): confirmedMs is when the peer
// answered, -1 when it never did.
int NetDirectNat_TakePunchDone(unsigned int *ip, unsigned short *port, int *confirmedMs);

// 1 and the sender when a punch from a new peer arrived since the last call.
int NetDirectNat_TakePunchNotice(unsigned int *ip, unsigned short *port);

#ifdef __cplusplus
}
#endif

#endif
