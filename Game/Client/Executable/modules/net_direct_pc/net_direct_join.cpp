// ============================================================================
// NOT RETAIL: join requests over the DHT (network roadmap part C,
// REDE_ROADMAP.md).
//
// A host behind a router or a firewall that only lets in peers it sent to
// first could only be joined after a manual `punch <code>`. Here the DHT
// carries that request:
//
//   key = SHA1("t6rebuild-join:v1:" + host IPv4 (4 bytes) + host port (2,
//         big endian) + minute (4, big endian, minutes since 1970 UTC))
//
//   * The client, on `connect` to an internet address, announces itself under
//     the key of the current minute (announce_peer with implied_port, so the
//     node keeps the address and port the client's NAT shows) and again each
//     new minute while it waits.
//   * The host looks up the keys of minutes m-1, m and m+1 (a clock off by a
//     minute either way still meets), then polls their closest nodes every
//     4 s; every new address found is punched (NetDirectNat_Punch) and the
//     client's next getinfo gets through.
//
// The minute in the key makes old requests vanish: the DHT neither dates nor
// deletes an announce, and nobody asks a key whose minute is gone.
// Requests are filtered and rate limited before anything is sent to them.
// Compiled against the real <winsock2.h>, so no prelude (see net_direct_join.h).
// ============================================================================
#define _CRT_SECURE_NO_WARNINGS
#include "net_direct_join.h"
#include "net_direct_dht.h"
#include "net_direct_nat.h"
#include "net_direct_socket.h"

#if BO2_NOT_RETAIL // NOT RETAIL: DHT join requests for the direct transport
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <stdio.h>
#include <string.h>

#define JOIN_TAG_HOST_LOOKUP 0x4a01
#define JOIN_TAG_HOST_POLL 0x4a02
#define JOIN_TAG_CLIENT 0x4a03
#define JOIN_POLL_MS 4000
#define JOIN_RETRY_MS 10000        // a key lookup that found no node, or an announce no node took
#define JOIN_REPUNCH_MS 30000
#define JOIN_RATE_WINDOW_MS 60000
#define JOIN_RATE_NEW 10           // new players punched per minute
#define JOIN_RATE_PER_IP 3         // ... from one address
#define JOIN_RECENT 64
#define JOIN_PEERS_PER_ANSWER 50
#define JOIN_EVENTS 16

// ---------------------------------------------------------------------------
// SHA-1 (FIPS 180-1), for the key only
// ---------------------------------------------------------------------------
typedef struct {
    unsigned int h[5];
    unsigned char block[64];
    unsigned int used;
    unsigned __int64 bytes;
} JoinSha1;

static unsigned int Sha1_Rol(unsigned int x, int n)
{
    return (x << n) | (x >> (32 - n));
}

static void Sha1_Block(JoinSha1 *s, const unsigned char *p)
{
    unsigned int w[80];
    unsigned int a, b, c, d, e, f, k, t;
    int i;

    for (i = 0; i < 16; ++i) {
        w[i] = (unsigned int)p[4 * i] << 24 | (unsigned int)p[4 * i + 1] << 16 | (unsigned int)p[4 * i + 2] << 8 |
               (unsigned int)p[4 * i + 3];
    }
    for (i = 16; i < 80; ++i) {
        w[i] = Sha1_Rol(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
    }
    a = s->h[0];
    b = s->h[1];
    c = s->h[2];
    d = s->h[3];
    e = s->h[4];
    for (i = 0; i < 80; ++i) {
        if (i < 20) {
            f = (b & c) | (~b & d);
            k = 0x5a827999u;
        } else if (i < 40) {
            f = b ^ c ^ d;
            k = 0x6ed9eba1u;
        } else if (i < 60) {
            f = (b & c) | (b & d) | (c & d);
            k = 0x8f1bbcdcu;
        } else {
            f = b ^ c ^ d;
            k = 0xca62c1d6u;
        }
        t = Sha1_Rol(a, 5) + f + e + k + w[i];
        e = d;
        d = c;
        c = Sha1_Rol(b, 30);
        b = a;
        a = t;
    }
    s->h[0] += a;
    s->h[1] += b;
    s->h[2] += c;
    s->h[3] += d;
    s->h[4] += e;
}

static void Sha1_Init(JoinSha1 *s)
{
    s->h[0] = 0x67452301u;
    s->h[1] = 0xefcdab89u;
    s->h[2] = 0x98badcfeu;
    s->h[3] = 0x10325476u;
    s->h[4] = 0xc3d2e1f0u;
    s->used = 0;
    s->bytes = 0;
}

static void Sha1_Add(JoinSha1 *s, const void *data, unsigned int length)
{
    const unsigned char *p = (const unsigned char *)data;

    s->bytes += length;
    while (length-- > 0) {
        s->block[s->used++] = *p++;
        if (s->used == 64) {
            Sha1_Block(s, s->block);
            s->used = 0;
        }
    }
}

static void Sha1_End(JoinSha1 *s, unsigned char *out)
{
    unsigned __int64 bits = s->bytes * 8;
    unsigned char length[8];
    unsigned char zero = 0;
    unsigned char mark = 0x80;
    int i;

    for (i = 0; i < 8; ++i) {
        length[i] = (unsigned char)(bits >> (56 - 8 * i));
    }
    Sha1_Add(s, &mark, 1);
    while (s->used != 56) {
        Sha1_Add(s, &zero, 1);
    }
    Sha1_Add(s, length, 8);
    for (i = 0; i < 20; ++i) {
        out[i] = (unsigned char)(s->h[i / 4] >> (24 - 8 * (i % 4)));
    }
}

// ---------------------------------------------------------------------------
// The key
// ---------------------------------------------------------------------------
static unsigned int Join_Minute(void)
{
    FILETIME now;
    ULARGE_INTEGER t;

    GetSystemTimeAsFileTime(&now);   // UTC: the players' time zones do not matter
    t.LowPart = now.dwLowDateTime;
    t.HighPart = now.dwHighDateTime;
    return (unsigned int)((t.QuadPart - 116444736000000000ull) / 10000000ull / 60ull);
}

static void Join_Key(unsigned int ip, unsigned short port, unsigned int minute, unsigned char *key)
{
    static const char prefix[] = "t6rebuild-join:v1:";
    unsigned char tail[10];
    JoinSha1 s;

    memcpy(tail, &ip, 4);   // network order: the bytes of the address
    tail[4] = (unsigned char)(port >> 8);
    tail[5] = (unsigned char)port;
    tail[6] = (unsigned char)(minute >> 24);
    tail[7] = (unsigned char)(minute >> 16);
    tail[8] = (unsigned char)(minute >> 8);
    tail[9] = (unsigned char)minute;
    Sha1_Init(&s);
    Sha1_Add(&s, prefix, (unsigned int)(sizeof(prefix) - 1));
    Sha1_Add(&s, tail, (unsigned int)sizeof(tail));
    Sha1_End(&s, key);
}

static bool Join_IsBogus(unsigned int ip)
{
    const unsigned char *b = (const unsigned char *)&ip;

    return b[0] == 0 || b[0] == 10 || b[0] == 127 || (b[0] == 169 && b[1] == 254) || (b[0] == 172 && (b[1] & 0xf0) == 16) ||
           (b[0] == 192 && b[1] == 168) || (b[0] == 100 && (b[1] & 0xc0) == 64) || b[0] >= 224;
}

// ---------------------------------------------------------------------------
// Shared state: one caller at a time (a try-lock; the recv hook runs on two
// threads and a frame that finds it taken just skips)
// ---------------------------------------------------------------------------
static volatile LONG join_lock;
static int join_jobTag;            // the DHT job this file started and waits for (0 = none)
static int join_jobGeneration;     // the DHT result generation when it started
static bool join_clientActive;     // a `connect` has a join request out (the host side waits meanwhile)

static volatile LONG join_eventLock;
static struct {
    int type;
    unsigned int ip;
    unsigned short port;
    int value;
} join_events[JOIN_EVENTS];
static int join_eventHead;
static int join_eventCount;

static void Join_Event(int type, unsigned int ip, unsigned short port, int value)
{
    int i;

    while (InterlockedCompareExchange(&join_eventLock, 1, 0) != 0) {
        Sleep(0);
    }
    if (join_eventCount < JOIN_EVENTS) {
        i = (join_eventHead + join_eventCount) % JOIN_EVENTS;
        join_events[i].type = type;
        join_events[i].ip = ip;
        join_events[i].port = port;
        join_events[i].value = value;
        ++join_eventCount;
    }
    InterlockedExchange(&join_eventLock, 0);
}

extern "C" int NetDirectJoin_TakeEvent(int *type, unsigned int *ip, unsigned short *port, int *value)
{
    int taken = 0;

    if (join_eventCount == 0) {
        return 0;
    }
    while (InterlockedCompareExchange(&join_eventLock, 1, 0) != 0) {
        Sleep(0);
    }
    if (join_eventCount > 0) {
        *type = join_events[join_eventHead].type;
        *ip = join_events[join_eventHead].ip;
        *port = join_events[join_eventHead].port;
        *value = join_events[join_eventHead].value;
        join_eventHead = (join_eventHead + 1) % JOIN_EVENTS;
        --join_eventCount;
        taken = 1;
    }
    InterlockedExchange(&join_eventLock, 0);
    return taken;
}

static int Join_DhtGeneration(void)
{
    NetDirectDhtResult r;

    NetDirectDht_GetResult(&r);
    return r.generation;
}

// The finished job this file started: 1 and its result, or 0 (still running,
// none started, or another caller's lookup took the result).
static int Join_TakeJob(int tag, NetDirectDhtResult *r)
{
    if (join_jobTag != tag || NetDirectDht_Busy()) {
        return 0;
    }
    NetDirectDht_GetResult(r);
    if (r->generation == join_jobGeneration) {
        return 0;   // not started after all
    }
    join_jobTag = 0;
    return r->tag == tag;
}

static void Join_StartedJob(int tag, int generation)
{
    join_jobTag = tag;
    join_jobGeneration = generation;
}

// A finished job of the other side (the host's polls after it stopped
// hosting to `connect`) is no one's any more.
static void Join_DropOtherJob(bool host)
{
    bool hostTag = join_jobTag == JOIN_TAG_HOST_LOOKUP || join_jobTag == JOIN_TAG_HOST_POLL;

    if (join_jobTag != 0 && hostTag != host && !NetDirectDht_Busy()) {
        join_jobTag = 0;
    }
}

// ---------------------------------------------------------------------------
// Host
// ---------------------------------------------------------------------------
typedef struct {
    unsigned int minute;          // 0 = empty
    unsigned char key[20];
    int nodes;
    unsigned int nodeIp[NETDIRECT_DHT_K];
    unsigned short nodePort[NETDIRECT_DHT_K];
    DWORD lastPoll;
    DWORD failedAt;
    bool failed;
} JoinKey;

static bool join_hostActive;
static unsigned int join_hostIp;
static unsigned short join_hostPort;
static JoinKey join_keys[3];      // minutes m, m + 1, m - 1 (in that order of interest)
static struct {
    unsigned int ip;
    unsigned short port;
    DWORD at;                      // the last punch
} join_recent[JOIN_RECENT];
static int join_recentNext;

static void Join_HostReset(void)
{
    memset(join_keys, 0, sizeof(join_keys));
    join_hostActive = false;
}

// Keeps the keys still wanted, makes the missing ones.
static void Join_HostRollKeys(void)
{
    JoinKey old[3];
    unsigned int want[3];
    unsigned int minute = Join_Minute();
    int i;
    int j;

    want[0] = minute;
    want[1] = minute + 1;
    want[2] = minute - 1;
    if (join_keys[0].minute == want[0]) {
        return;
    }
    memcpy(old, join_keys, sizeof(old));
    for (i = 0; i < 3; ++i) {
        for (j = 0; j < 3 && old[j].minute != want[i]; ++j) {
        }
        if (j < 3) {
            join_keys[i] = old[j];
            continue;
        }
        memset(&join_keys[i], 0, sizeof(join_keys[i]));
        join_keys[i].minute = want[i];
        Join_Key(join_hostIp, join_hostPort, want[i], join_keys[i].key);
    }
}

static int Join_Drop(unsigned int ip, unsigned short port, DWORD now)
{
    int newInWindow = 0;
    int fromIp = 0;
    int i;

    if (Join_IsBogus(ip)) {
        return NETDIRECT_JOIN_DROP_ADDRESS;
    }
    if (port < 1024) {
        return NETDIRECT_JOIN_DROP_PORT;
    }
    if (ip == join_hostIp) {
        return NETDIRECT_JOIN_DROP_SELF;
    }
    for (i = 0; i < JOIN_RECENT; ++i) {
        if (join_recent[i].at == 0 || now - join_recent[i].at >= JOIN_RATE_WINDOW_MS) {
            continue;
        }
        if (join_recent[i].ip == ip && join_recent[i].port == port) {
            return now - join_recent[i].at < JOIN_REPUNCH_MS ? -1 : 0;   // -1: punched a moment ago, quietly
        }
        ++newInWindow;
        fromIp += join_recent[i].ip == ip;
    }
    if (newInWindow >= JOIN_RATE_NEW || fromIp >= JOIN_RATE_PER_IP) {
        return NETDIRECT_JOIN_DROP_RATE;
    }
    return 0;
}

static void Join_HostTakePeers(const NetDirectDhtResult *r)
{
    DWORD now = GetTickCount();
    unsigned short port;
    unsigned int ip;
    int drop;
    int i;
    int j;

    for (i = 0; i < r->peers && i < JOIN_PEERS_PER_ANSWER; ++i) {
        ip = r->peerIp[i];
        port = r->peerPort[i];
        drop = Join_Drop(ip, port, now);
        if (drop < 0) {
            continue;
        }
        if (drop > 0) {
            Join_Event(NETDIRECT_JOIN_EV_FILTERED, ip, port, drop);
            continue;
        }
        for (j = 0; j < JOIN_RECENT && (join_recent[j].ip != ip || join_recent[j].port != port); ++j) {
        }
        if (j == JOIN_RECENT) {
            j = join_recentNext;
            join_recentNext = (join_recentNext + 1) % JOIN_RECENT;
        }
        join_recent[j].ip = ip;
        join_recent[j].port = port;
        join_recent[j].at = now != 0 ? now : 1;
        Join_Event(NETDIRECT_JOIN_EV_PUNCH, ip, port, 0);
        NetDirectNat_Punch(ip, port);
    }
}

static JoinKey *Join_HostFindKey(const unsigned char *target)
{
    int i;

    for (i = 0; i < 3; ++i) {
        if (join_keys[i].minute != 0 && memcmp(join_keys[i].key, target, 20) == 0) {
            return &join_keys[i];
        }
    }
    return 0;
}

static void Join_HostStep(void)
{
    NetDirectDhtResult r;
    JoinKey *key;
    DWORD now = GetTickCount();
    int generation;
    int i;
    int pick = -1;

    if (Join_TakeJob(JOIN_TAG_HOST_LOOKUP, &r)) {
        key = Join_HostFindKey(r.target);
        if (key != 0) {
            key->lastPoll = now;
            if (r.nodes > 0) {
                key->nodes = r.nodes;
                memcpy(key->nodeIp, r.nodeIp, sizeof(key->nodeIp));
                memcpy(key->nodePort, r.nodePort, sizeof(key->nodePort));
                key->failed = false;
            } else {
                key->failed = true;
                key->failedAt = now;
            }
            Join_Event(NETDIRECT_JOIN_EV_KEY, key->minute, 0, r.nodes);
        }
        Join_HostTakePeers(&r);
    } else if (Join_TakeJob(JOIN_TAG_HOST_POLL, &r)) {
        key = Join_HostFindKey(r.target);
        if (key != 0 && r.answered == 0) {
            key->nodes = 0;   // its nodes went away: look it up again
        }
        Join_HostTakePeers(&r);
    }
    if (join_jobTag != 0 || NetDirectDht_Busy()) {
        return;
    }
    // A key without nodes first (this minute, the next, the last), then the
    // key polled longest ago.
    for (i = 0; i < 3; ++i) {
        if (join_keys[i].nodes == 0 && (!join_keys[i].failed || now - join_keys[i].failedAt >= JOIN_RETRY_MS)) {
            generation = Join_DhtGeneration();
            if (NetDirectDht_Lookup(join_keys[i].key, 0, JOIN_TAG_HOST_LOOKUP)) {
                Join_StartedJob(JOIN_TAG_HOST_LOOKUP, generation);
            }
            return;
        }
    }
    for (i = 0; i < 3; ++i) {
        if (join_keys[i].nodes > 0 && now - join_keys[i].lastPoll >= JOIN_POLL_MS &&
            (pick < 0 || join_keys[i].lastPoll - join_keys[pick].lastPoll > 0x80000000u)) {
            pick = i;
        }
    }
    if (pick >= 0) {
        join_keys[pick].lastPoll = now;
        generation = Join_DhtGeneration();
        if (NetDirectDht_Query(join_keys[pick].key, join_keys[pick].nodeIp, join_keys[pick].nodePort,
                               join_keys[pick].nodes, JOIN_TAG_HOST_POLL)) {
            Join_StartedJob(JOIN_TAG_HOST_POLL, generation);
        }
    }
}

extern "C" void NetDirectJoin_HostFrame(int hosting, unsigned int ip, unsigned short port)
{
    if (InterlockedCompareExchange(&join_lock, 1, 0) != 0) {
        return;
    }
    if (!hosting || ip == 0 || port == 0) {
        if (join_hostActive) {
            Join_HostReset();
        }
    } else if (!join_clientActive) {
        Join_DropOtherJob(true);
        if (!join_hostActive || ip != join_hostIp || port != join_hostPort) {
            Join_HostReset();   // a new invite address: new keys
            join_hostIp = ip;
            join_hostPort = port;
            join_hostActive = true;
        }
        Join_HostRollKeys();
        Join_HostStep();
    }
    InterlockedExchange(&join_lock, 0);
}

// ---------------------------------------------------------------------------
// Client
// ---------------------------------------------------------------------------
static unsigned int join_clientIp;
static unsigned short join_clientPort;
static unsigned int join_clientMinute;   // the minute last announced (0 = none yet)
static DWORD join_clientFailedAt;
static NetDirectJoinClientStatus join_clientStatus;

extern "C" void NetDirectJoin_ClientStart(unsigned int ip, unsigned short port)
{
    while (InterlockedCompareExchange(&join_lock, 1, 0) != 0) {
        Sleep(0);
    }
    join_clientActive = true;
    join_clientIp = ip;
    join_clientPort = port;
    join_clientMinute = 0;
    join_clientFailedAt = 0;
    memset(&join_clientStatus, 0, sizeof(join_clientStatus));
    join_clientStatus.active = 1;
    InterlockedExchange(&join_lock, 0);
    NetDirectJoin_ClientFrame();
}

extern "C" void NetDirectJoin_ClientStop(void)
{
    while (InterlockedCompareExchange(&join_lock, 1, 0) != 0) {
        Sleep(0);
    }
    join_clientActive = false;
    join_clientStatus.active = 0;
    InterlockedExchange(&join_lock, 0);
}

extern "C" void NetDirectJoin_ClientFrame(void)
{
    NetDirectDhtResult r;
    unsigned char key[20];
    unsigned int minute;
    int generation;
    DWORD now = GetTickCount();

    if (InterlockedCompareExchange(&join_lock, 1, 0) != 0) {
        return;
    }
    Join_DropOtherJob(false);
    if (Join_TakeJob(JOIN_TAG_CLIENT, &r)) {
        join_clientStatus.announcing = 0;
        ++join_clientStatus.announces;
        join_clientStatus.acked = r.announceAcked;
        join_clientStatus.nodes = r.nodes;
        memcpy(join_clientStatus.error, r.error, sizeof(join_clientStatus.error));
        if (r.announceAcked == 0) {
            join_clientMinute = 0;   // nobody took it: again in a moment
            join_clientFailedAt = now != 0 ? now : 1;
        }
    }
    minute = Join_Minute();
    if (join_clientActive && join_jobTag == 0 && !NetDirectDht_Busy() && minute != join_clientMinute &&
        (join_clientFailedAt == 0 || now - join_clientFailedAt >= JOIN_RETRY_MS) && NetDirectSock_Port() != 0) {
        Join_Key(join_clientIp, join_clientPort, minute, key);
        generation = Join_DhtGeneration();
        if (NetDirectDht_Lookup(key, NetDirectSock_Port(), JOIN_TAG_CLIENT)) {
            Join_StartedJob(JOIN_TAG_CLIENT, generation);
            join_clientMinute = minute;
            join_clientFailedAt = 0;
            join_clientStatus.announcing = 1;
        }
    }
    InterlockedExchange(&join_lock, 0);
}

extern "C" void NetDirectJoin_GetClientStatus(NetDirectJoinClientStatus *out)
{
    while (InterlockedCompareExchange(&join_lock, 1, 0) != 0) {
        Sleep(0);
    }
    *out = join_clientStatus;
    InterlockedExchange(&join_lock, 0);
}

#endif
