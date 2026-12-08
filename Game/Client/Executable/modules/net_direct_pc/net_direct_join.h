// NOT RETAIL: join requests over the DHT (network roadmap part C), see
// net_direct_join.cpp.
//
// Plain C types only, as net_direct_socket.h: the implementation is compiled
// against the real <winsock2.h>, the callers against full_prelude.h.
// Addresses in network order, ports in host order.
#pragma once

#include "client_not_retail.h"

#if BO2_NOT_RETAIL // NOT RETAIL: DHT join requests for the direct transport

#ifdef __cplusplus
extern "C" {
#endif

enum {
    NETDIRECT_JOIN_EV_PUNCH = 1,      // a join request: punching ip:port
    NETDIRECT_JOIN_EV_FILTERED = 2,   // a join request dropped (value: NETDIRECT_JOIN_DROP_*)
    NETDIRECT_JOIN_EV_KEY = 3,        // a key lookup finished (value: its closest nodes; ip: the minute)
};

enum {
    NETDIRECT_JOIN_DROP_ADDRESS = 1,  // private, loopback, multicast...: not on the internet
    NETDIRECT_JOIN_DROP_PORT = 2,     // below 1024: not a game, maybe a service to aim at
    NETDIRECT_JOIN_DROP_SELF = 3,     // this host's own address
    NETDIRECT_JOIN_DROP_RATE = 4,     // over 10 new players a minute, or 3 from one address
};

// Host, every recv hook call (any thread): while hosting with a known invite
// address, looks up the keys of this minute and the next and previous ones,
// polls their nodes every 4 s and punches each new join request it finds.
// hosting 0 (or net_dht 0) stops it.
void NetDirectJoin_HostFrame(int hosting, unsigned int ip, unsigned short port);

// Host side reports for the console: 1 and an event, 0 when none is waiting.
int NetDirectJoin_TakeEvent(int *type, unsigned int *ip, unsigned short *port, int *value);

// Client, `connect` to a host's internet address: announces this game under
// the host's key now and again each new minute until stopped.
void NetDirectJoin_ClientStart(unsigned int ip, unsigned short port);
void NetDirectJoin_ClientStop(void);
void NetDirectJoin_ClientFrame(void);   // the game thread, while connecting

typedef struct NetDirectJoinClientStatus {
    int active;
    int announcing;    // an announce is running now
    int announces;     // finished announces
    int acked;         // nodes that took the last one
    int nodes;         // nodes the last one reached (answered get_peers)
    char error[96];    // the last announce's error, if it had one
} NetDirectJoinClientStatus;

void NetDirectJoin_GetClientStatus(NetDirectJoinClientStatus *out);

#ifdef __cplusplus
}
#endif

#endif
