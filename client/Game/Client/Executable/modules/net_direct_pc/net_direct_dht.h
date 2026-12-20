// NOT RETAIL: a read-only client of the BitTorrent DHT on the game socket
// (network roadmap part B), see net_direct_dht.cpp.
//
// Plain C types only, as net_direct_socket.h: the implementation is compiled
// against the real <winsock2.h>, the callers against full_prelude.h.
#pragma once

#include "client_not_retail.h"

#if BO2_NOT_RETAIL // NOT RETAIL: DHT signaling for the direct transport

#define NETDIRECT_DHT_MAX_PEERS 64
#define NETDIRECT_DHT_K 8

#ifdef __cplusplus
extern "C" {
#endif

typedef struct NetDirectDhtResult {
    int generation;           // counts finished lookups; 0 = none yet
    int tag;                  // the caller's tag for this lookup
    unsigned char target[20];
    int resolved;             // bootstrap routers whose name resolved
    int cached;               // nodes the lookup started from out of the cache file
    int queried;              // get_peers sent
    int answered;             // ... and answered
    int closest;              // answered nodes among the 8 closest to the target
    int announceSent;         // announce_peer sent (announce lookups)
    int announceAcked;        // ... and acknowledged
    int elapsedMs;
    int cacheNodes;           // nodes in the cache after the lookup
    int peers;                // peers stored under the target (up to NETDIRECT_DHT_MAX_PEERS)
    unsigned int peerIp[NETDIRECT_DHT_MAX_PEERS];       // network order
    unsigned short peerPort[NETDIRECT_DHT_MAX_PEERS];   // host order
    int nodes;                // the closest nodes that answered (a later NetDirectDht_Query asks them)
    unsigned int nodeIp[NETDIRECT_DHT_K];       // network order
    unsigned short nodePort[NETDIRECT_DHT_K];   // network order
    char error[96];           // why nothing was asked, when nothing was
} NetDirectDhtResult;

// An iterative get_peers for target (20 bytes) on a worker thread, through the
// game socket (open it first): from the cached nodes and the bootstrap
// routers to the nodes closest to target. announcePort != 0 then announces
// this game under target (implied_port: the nodes store the port they see).
// tag comes back in the result. Returns 1 when started, 0 when a lookup is
// already running.
int NetDirectDht_Lookup(const unsigned char *target, int announcePort, int tag);

// One get_peers round to the given nodes only (an earlier lookup's closest,
// ports in network order): a cheap poll of a key whose nodes are known.
int NetDirectDht_Query(const unsigned char *target, const unsigned int *ips, const unsigned short *ports, int count,
                       int tag);

// 20 random bytes (a lookup target for `dhttest`).
void NetDirectDht_RandomId(unsigned char *out);

int NetDirectDht_Busy(void);
void NetDirectDht_GetResult(NetDirectDhtResult *out);

// Recv hook side, any thread: 1 when the datagram answers a query this module
// sent (not for the engine). ip and port in network order.
int NetDirectDht_TakePacket(unsigned int ip, unsigned short port, const unsigned char *data, int len);

#ifdef __cplusplus
}
#endif

#endif
