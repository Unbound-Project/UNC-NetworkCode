// ============================================================================
// NOT RETAIL: a read-only client of the BitTorrent DHT (BEP 5) on the game
// socket (network roadmap part B, REDE_ROADMAP.md).
//
// The DHT is the meeting place a direct join needs without a server of our
// own: a client announces itself under a key made from the host's invite
// code, the host looks the key up and punches the addresses it finds (part C,
// a later round). This file is the transport for that:
//
//   * KRPC over the GAME socket, so the port a node records for an announce
//     (implied_port) is the one the host must reach. Answers come in through
//     the recv hook (NetDirectDht_TakePacket); only a well-formed bencoded
//     answer with a transaction ID this file sent, from the address it was
//     sent to, is taken. Everything else goes on to the engine's filter.
//   * Read-only ("ro":1, BEP 43): nobody puts this game in a routing table, so
//     strangers' queries do not come in and need no answer.
//   * get_peers, iterative: 4 queries in flight towards the 8 nodes closest to
//     the target, 1.5 s per query, 10 s and 48 queries per lookup; then, for
//     an announce, announce_peer to those 8 with their tokens.
//   * Bootstrap: fixed routers plus a cache of nodes that answered
//     (players/t6r_dht_nodes.dat), so a dead router does not stop the game.
//
// One lookup at a time, on a worker thread; the game reads the result.
// Compiled against the real <winsock2.h>, so no prelude (see net_direct_dht.h).
// ============================================================================
#define _CRT_SECURE_NO_WARNINGS
#define _CRT_RAND_S   // rand_s for the node ID and transaction IDs
#include "net_direct_dht.h"
#include "net_direct_socket.h"

#if BO2_NOT_RETAIL // NOT RETAIL: DHT signaling for the direct transport
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

#ifdef T6_NX
// The Switch guest has no C library stdio (README-SWITCH.md, "Guest C library"):
// the node cache goes through the msvcrt bridge's FILE (nx/guest/src/nx_msvcrt_stdio.cpp),
// which puts C:\t6zm\players\... in the game folder on the SD card.
extern "C" void *nx_msvcrt_fopen(const char *name, const char *mode);
extern "C" unsigned nx_msvcrt_fread(void *buf, unsigned size, unsigned count, void *stream);
extern "C" unsigned nx_msvcrt_fwrite(const void *buf, unsigned size, unsigned count, void *stream);
extern "C" int nx_msvcrt_fclose(void *stream);
#define fopen(name, mode) ((FILE *)nx_msvcrt_fopen(name, mode))
#define fread(buf, size, count, stream) nx_msvcrt_fread(buf, size, count, stream)
#define fwrite(buf, size, count, stream) nx_msvcrt_fwrite(buf, size, count, stream)
#define fclose(stream) nx_msvcrt_fclose(stream)
#endif

#define DHT_MAX_PACKET 1500    // the bencode reader's limits
#define DHT_BEN_DEPTH 4
#define DHT_BEN_ITEMS 64
// 4 in flight took 9-11 s per lookup (2026-10-15: about half the nodes a
// lookup meets never answer, and each costs a full timeout), 8 halves that.
#define DHT_ALPHA 8            // queries in flight
#define DHT_K NETDIRECT_DHT_K  // the closest nodes a lookup ends on
#define DHT_QUERY_MS 1500
#define DHT_LOOKUP_MS 10000
#define DHT_ANNOUNCE_MS 2000
#define DHT_MAX_QUERIES 64
#define DHT_CANDIDATES 256
#define DHT_SLOTS 32
#define DHT_ASKED 64
#define DHT_CACHE_NODES 128
#define DHT_TOKEN_MAX 64

static const struct {
    const char *host;
    unsigned short port;
} dht_routers[] = {
    {"router.bittorrent.com", 6881},
    {"dht.transmissionbt.com", 6881},
    {"dht.libtorrent.org", 25401},
    {"router.utorrent.com", 6881},
};
#define DHT_ROUTERS ((int)(sizeof(dht_routers) / sizeof(dht_routers[0])))

static volatile LONG dht_busy;
static volatile LONG dht_resultLock;
static NetDirectDhtResult dht_result;   // guarded by dht_resultLock

static void Dht_SpinLock(volatile LONG *lock)
{
    while (InterlockedCompareExchange(lock, 1, 0) != 0) {
        Sleep(0);
    }
}

static void Dht_SpinUnlock(volatile LONG *lock)
{
    InterlockedExchange(lock, 0);
}

static void Dht_Random(unsigned char *out, int count)
{
    unsigned int value = 0;
    int i;

    for (i = 0; i < count; ++i) {
        if (i % 4 == 0 && rand_s(&value) != 0) {
            value = GetTickCount() * 2654435761u ^ (unsigned int)i * 40503u;
        }
        out[i] = (unsigned char)(value >> (8 * (i % 4)));
    }
}

// Addresses no internet node can have (network order).
static bool Dht_IsBogus(unsigned int ip)
{
    const unsigned char *b = (const unsigned char *)&ip;

    return b[0] == 0 || b[0] == 10 || b[0] == 127 || (b[0] == 169 && b[1] == 254) || (b[0] == 172 && (b[1] & 0xf0) == 16) ||
           (b[0] == 192 && b[1] == 168) || (b[0] == 100 && (b[1] & 0xc0) == 64) || b[0] >= 224;
}

// ---------------------------------------------------------------------------
// Bencode, reading: bounds checked, depth and item counts limited
// ---------------------------------------------------------------------------
// The byte after the value at p, or 0 when it is malformed or too deep.
static const unsigned char *Ben_Skip(const unsigned char *p, const unsigned char *end, int depth)
{
    unsigned int n;
    int items;
    bool dict;

    if (p >= end) {
        return 0;
    }
    if (*p == 'i') {
        ++p;
        if (p < end && *p == '-') {
            ++p;
        }
        if (p >= end || *p < '0' || *p > '9') {
            return 0;
        }
        while (p < end && *p >= '0' && *p <= '9') {
            ++p;
        }
        return p < end && *p == 'e' ? p + 1 : 0;
    }
    if (*p == 'l' || *p == 'd') {
        if (depth <= 0) {
            return 0;
        }
        dict = *p == 'd';
        items = 0;
        ++p;
        while (p < end && *p != 'e') {
            if (++items > DHT_BEN_ITEMS) {
                return 0;
            }
            if (dict) {
                if (*p < '0' || *p > '9') {
                    return 0;   // keys are strings
                }
                p = Ben_Skip(p, end, 0);
                if (p == 0) {
                    return 0;
                }
            }
            p = Ben_Skip(p, end, depth - 1);
            if (p == 0) {
                return 0;
            }
        }
        return p < end ? p + 1 : 0;
    }
    if (*p >= '0' && *p <= '9') {
        n = 0;
        while (p < end && *p >= '0' && *p <= '9') {
            n = n * 10 + (unsigned int)(*p - '0');
            if (n > DHT_MAX_PACKET) {
                return 0;
            }
            ++p;
        }
        if (p >= end || *p != ':' || (unsigned int)(end - (p + 1)) < n) {
            return 0;
        }
        return p + 1 + n;
    }
    return 0;
}

static bool Ben_String(const unsigned char *p, const unsigned char *end, const unsigned char **text, int *length)
{
    const unsigned char *after;
    const unsigned char *colon;

    if (p == 0 || p >= end || *p < '0' || *p > '9') {
        return false;
    }
    after = Ben_Skip(p, end, 0);
    if (after == 0) {
        return false;
    }
    for (colon = p; *colon != ':'; ++colon) {
    }
    *text = colon + 1;
    *length = (int)(after - (colon + 1));
    return true;
}

// The value under key in the dictionary at p, or 0.
static const unsigned char *Ben_Find(const unsigned char *p, const unsigned char *end, const char *key)
{
    const unsigned char *text;
    int length;
    int keyLength = (int)strlen(key);

    if (p == 0 || p >= end || *p != 'd') {
        return 0;
    }
    ++p;
    while (p < end && *p != 'e') {
        if (!Ben_String(p, end, &text, &length)) {
            return 0;
        }
        p = text + length;
        if (length == keyLength && memcmp(text, key, (size_t)keyLength) == 0) {
            return p;
        }
        p = Ben_Skip(p, end, DHT_BEN_DEPTH);
        if (p == 0) {
            return 0;
        }
    }
    return 0;
}

// ---------------------------------------------------------------------------
// Bencode, writing
// ---------------------------------------------------------------------------
typedef struct {
    unsigned char data[512];
    int length;
    bool overflow;
} DhtOut;

static void Out_Raw(DhtOut *out, const void *data, int length)
{
    if (out->overflow || out->length + length > (int)sizeof(out->data)) {
        out->overflow = true;
        return;
    }
    memcpy(out->data + out->length, data, (size_t)length);
    out->length += length;
}

static void Out_Text(DhtOut *out, const char *text)
{
    Out_Raw(out, text, (int)strlen(text));
}

static void Out_Bytes(DhtOut *out, const void *data, int length)
{
    char head[16];

    _snprintf(head, sizeof(head), "%d:", length);
    head[sizeof(head) - 1] = '\0';
    Out_Text(out, head);
    Out_Raw(out, data, length);
}

static void Out_Int(DhtOut *out, int value)
{
    char text[24];

    _snprintf(text, sizeof(text), "i%de", value);
    text[sizeof(text) - 1] = '\0';
    Out_Text(out, text);
}

// ---------------------------------------------------------------------------
// Queries in flight, shared with the recv hook
// ---------------------------------------------------------------------------
enum { DHT_SLOT_FREE, DHT_SLOT_WAITING, DHT_SLOT_ANSWERED };

typedef struct {
    int state;
    unsigned int ip;          // network order
    unsigned short port;      // network order
    unsigned char tid[2];
    DWORD sentAt;
    int length;
    unsigned char data[DHT_MAX_PACKET];
} DhtSlot;

static volatile LONG dht_slotLock;   // dht_slots, dht_asked, dht_running
static DhtSlot dht_slots[DHT_SLOTS];
static struct {
    unsigned int ip;
    unsigned short port;
} dht_asked[DHT_ASKED];   // nodes this lookup asked: their late answers are not the engine's
static int dht_askedNext;
static volatile LONG dht_running;
static unsigned char dht_nodeId[20];
static unsigned short dht_nextTid;

static int Dht_Send(const unsigned char *query, int length, unsigned int ip, unsigned short port, const unsigned char *tid)
{
    int i;

    Dht_SpinLock(&dht_slotLock);
    for (i = 0; i < DHT_SLOTS && dht_slots[i].state != DHT_SLOT_FREE; ++i) {
    }
    if (i == DHT_SLOTS) {
        Dht_SpinUnlock(&dht_slotLock);
        return -1;
    }
    dht_slots[i].state = DHT_SLOT_WAITING;
    dht_slots[i].ip = ip;
    dht_slots[i].port = port;
    dht_slots[i].tid[0] = tid[0];
    dht_slots[i].tid[1] = tid[1];
    dht_slots[i].sentAt = GetTickCount();
    dht_asked[dht_askedNext].ip = ip;
    dht_asked[dht_askedNext].port = port;
    dht_askedNext = (dht_askedNext + 1) % DHT_ASKED;
    Dht_SpinUnlock(&dht_slotLock);
    NetDirectSock_Send(ip, port, query, length);
    return i;
}

static void Dht_FreeSlot(int i)
{
    Dht_SpinLock(&dht_slotLock);
    dht_slots[i].state = DHT_SLOT_FREE;
    Dht_SpinUnlock(&dht_slotLock);
}

static void Dht_NewTid(unsigned char *tid)
{
    ++dht_nextTid;
    tid[0] = (unsigned char)(dht_nextTid >> 8);
    tid[1] = (unsigned char)dht_nextTid;
}

extern "C" int NetDirectDht_TakePacket(unsigned int ip, unsigned short port, const unsigned char *data, int len)
{
    const unsigned char *end = data + len;
    const unsigned char *tid;
    int tidLength;
    int i;
    int taken = 0;

    if (dht_running == 0 || len < 12 || len > DHT_MAX_PACKET || data[0] != 'd' || data[len - 1] != 'e' ||
        Ben_Skip(data, end, DHT_BEN_DEPTH) != end || !Ben_String(Ben_Find(data, end, "t"), end, &tid, &tidLength)) {
        return 0;
    }
    Dht_SpinLock(&dht_slotLock);
    for (i = 0; i < DHT_SLOTS; ++i) {
        if (dht_slots[i].state == DHT_SLOT_WAITING && dht_slots[i].ip == ip && dht_slots[i].port == port &&
            tidLength == 2 && tid[0] == dht_slots[i].tid[0] && tid[1] == dht_slots[i].tid[1]) {
            memcpy(dht_slots[i].data, data, (size_t)len);
            dht_slots[i].length = len;
            dht_slots[i].state = DHT_SLOT_ANSWERED;
            taken = 1;
            break;
        }
    }
    for (i = 0; !taken && i < DHT_ASKED; ++i) {
        taken = dht_asked[i].ip == ip && dht_asked[i].port == port;
    }
    Dht_SpinUnlock(&dht_slotLock);
    return taken;
}

// ---------------------------------------------------------------------------
// The lookup
// ---------------------------------------------------------------------------
enum { DHT_NEW, DHT_SENT, DHT_ANSWERED, DHT_FAILED };

typedef struct {
    unsigned char id[20];
    bool hasId;               // a router's ID is unknown until it answers
    unsigned int ip;          // network order
    unsigned short port;      // network order
    int state;
    int tokenLength;
    unsigned char token[DHT_TOKEN_MAX];
} DhtCandidate;

typedef struct {
    unsigned char id[20];
    unsigned int ip;
    unsigned short port;
} DhtNode;

static DhtCandidate dht_cand[DHT_CANDIDATES];   // worker thread only
static int dht_candCount;
static unsigned char dht_target[20];
static int dht_announcePort;
static int dht_tag;
static bool dht_queryOnly;                        // NetDirectDht_Query: the given nodes, no iteration
static unsigned int dht_queryIp[DHT_K];
static unsigned short dht_queryPort[DHT_K];
static int dht_queryCount;
static DhtNode dht_cache[DHT_CACHE_NODES];      // worker thread only
static int dht_cacheCount;
static bool dht_cacheLoaded;

static int Dht_Compare(const void *a, const void *b)
{
    const DhtCandidate *x = (const DhtCandidate *)a;
    const DhtCandidate *y = (const DhtCandidate *)b;
    int i;

    if (x->hasId != y->hasId) {
        return x->hasId ? -1 : 1;   // routers without an ID last
    }
    for (i = 0; x->hasId && i < 20; ++i) {
        if ((x->id[i] ^ dht_target[i]) != (y->id[i] ^ dht_target[i])) {
            return (x->id[i] ^ dht_target[i]) < (y->id[i] ^ dht_target[i]) ? -1 : 1;
        }
    }
    return 0;
}

static void Dht_AddCandidate(const unsigned char *id, unsigned int ip, unsigned short port)
{
    DhtCandidate *c;
    int i;

    if (port == 0 || Dht_IsBogus(ip)) {
        return;
    }
    for (i = 0; i < dht_candCount; ++i) {
        if (dht_cand[i].ip == ip && dht_cand[i].port == port) {
            return;
        }
    }
    if (dht_candCount < DHT_CANDIDATES) {
        c = &dht_cand[dht_candCount++];
    } else {
        // Full: the farthest node nobody asked yet makes room for a closer one.
        c = &dht_cand[DHT_CANDIDATES - 1];
        if (c->state != DHT_NEW || id == 0) {
            return;
        }
    }
    memset(c, 0, sizeof(*c));
    c->hasId = id != 0;
    if (id != 0) {
        memcpy(c->id, id, 20);
    }
    c->ip = ip;
    c->port = port;
    c->state = DHT_NEW;
    qsort(dht_cand, (size_t)dht_candCount, sizeof(dht_cand[0]), Dht_Compare);
}

static DhtCandidate *Dht_FindCandidate(unsigned int ip, unsigned short port)
{
    int i;

    for (i = 0; i < dht_candCount; ++i) {
        if (dht_cand[i].ip == ip && dht_cand[i].port == port) {
            return &dht_cand[i];
        }
    }
    return 0;
}

static void Dht_AddPeer(NetDirectDhtResult *r, const unsigned char *compact)
{
    unsigned int ip;
    unsigned short port;
    int i;

    memcpy(&ip, compact, 4);
    port = (unsigned short)((compact[4] << 8) | compact[5]);
    if (port == 0) {
        return;
    }
    for (i = 0; i < r->peers; ++i) {
        if (r->peerIp[i] == ip && r->peerPort[i] == port) {
            return;
        }
    }
    if (r->peers < NETDIRECT_DHT_MAX_PEERS) {
        r->peerIp[r->peers] = ip;
        r->peerPort[r->peers] = port;
        ++r->peers;
    }
}

// A get_peers answer: the node's ID and token, closer nodes, stored peers.
static bool Dht_TakeAnswer(DhtCandidate *c, const unsigned char *data, int length, NetDirectDhtResult *r)
{
    const unsigned char *end = data + length;
    const unsigned char *text;
    const unsigned char *body;
    const unsigned char *values;
    int textLength;
    int i;
    bool resorted = false;

    if (!Ben_String(Ben_Find(data, end, "y"), end, &text, &textLength) || textLength != 1 || text[0] != 'r') {
        return false;   // an error ("y":"e") or not an answer
    }
    body = Ben_Find(data, end, "r");
    if (!Ben_String(Ben_Find(body, end, "id"), end, &text, &textLength) || textLength != 20) {
        return false;
    }
    if (!c->hasId || memcmp(c->id, text, 20) != 0) {
        memcpy(c->id, text, 20);
        c->hasId = true;
        resorted = true;
    }
    if (Ben_String(Ben_Find(body, end, "token"), end, &text, &textLength) && textLength > 0 && textLength <= DHT_TOKEN_MAX) {
        memcpy(c->token, text, (size_t)textLength);
        c->tokenLength = textLength;
    }
    c->state = DHT_ANSWERED;
    if (resorted) {
        qsort(dht_cand, (size_t)dht_candCount, sizeof(dht_cand[0]), Dht_Compare);
    }
    if (!dht_queryOnly && Ben_String(Ben_Find(body, end, "nodes"), end, &text, &textLength) && textLength % 26 == 0) {
        for (i = 0; i < textLength; i += 26) {
            unsigned int ip;
            unsigned short port;

            memcpy(&ip, text + i + 20, 4);
            memcpy(&port, text + i + 24, 2);
            Dht_AddCandidate(text + i, ip, port);
        }
    }
    values = Ben_Find(body, end, "values");
    if (values != 0 && values < end && *values == 'l') {
        for (++values; values < end && *values != 'e';) {
            if (!Ben_String(values, end, &text, &textLength)) {
                break;
            }
            if (textLength == 6) {
                Dht_AddPeer(r, text);
            }
            values = text + textLength;
        }
    }
    return true;
}

static void Dht_SendGetPeers(DhtCandidate *c, NetDirectDhtResult *r)
{
    DhtOut out;
    unsigned char tid[2];

    memset(&out, 0, sizeof(out));
    Dht_NewTid(tid);
    // Keys in sorted order (BEP 3): a, q, ro, t, y.
    Out_Text(&out, "d1:ad2:id");
    Out_Bytes(&out, dht_nodeId, 20);
    Out_Text(&out, "9:info_hash");
    Out_Bytes(&out, dht_target, 20);
    Out_Text(&out, "e1:q9:get_peers2:roi1e1:t");
    Out_Bytes(&out, tid, 2);
    Out_Text(&out, "1:y1:qe");
    if (!out.overflow && Dht_Send(out.data, out.length, c->ip, c->port, tid) >= 0) {
        c->state = DHT_SENT;
        ++r->queried;
    }
}

static int Dht_SendAnnounce(const DhtCandidate *c)
{
    DhtOut out;
    unsigned char tid[2];

    memset(&out, 0, sizeof(out));
    Dht_NewTid(tid);
    Out_Text(&out, "d1:ad2:id");
    Out_Bytes(&out, dht_nodeId, 20);
    // implied_port 1: the node stores the source port it sees (the NAT's
    // mapping for this socket), not `port`.
    Out_Text(&out, "12:implied_porti1e9:info_hash");
    Out_Bytes(&out, dht_target, 20);
    Out_Text(&out, "4:port");
    Out_Int(&out, dht_announcePort);
    Out_Text(&out, "5:token");
    Out_Bytes(&out, c->token, c->tokenLength);
    Out_Text(&out, "e1:q13:announce_peer2:roi1e1:t");
    Out_Bytes(&out, tid, 2);
    Out_Text(&out, "1:y1:qe");
    return out.overflow ? -1 : Dht_Send(out.data, out.length, c->ip, c->port, tid);
}

// Answers and timeouts of the queries in flight. Returns how many are left.
static int Dht_Collect(NetDirectDhtResult *r, bool announcing)
{
    const unsigned char *text;
    int textLength;
    static DhtSlot slot;   // the worker's alone (one lookup at a time); 1.5 KB off its stack
    DhtCandidate *c;
    DWORD now = GetTickCount();
    int inFlight = 0;
    int i;
    bool take;

    for (i = 0; i < DHT_SLOTS; ++i) {
        take = false;
        Dht_SpinLock(&dht_slotLock);
        if (dht_slots[i].state == DHT_SLOT_ANSWERED ||
            (dht_slots[i].state == DHT_SLOT_WAITING && now - dht_slots[i].sentAt > (DWORD)DHT_QUERY_MS)) {
            slot = dht_slots[i];   // copied out: the recv hook may reuse the slot
            take = true;
        } else if (dht_slots[i].state == DHT_SLOT_WAITING) {
            ++inFlight;
        }
        Dht_SpinUnlock(&dht_slotLock);
        if (!take) {
            continue;
        }
        Dht_FreeSlot(i);
        if (announcing) {
            if (slot.state == DHT_SLOT_ANSWERED &&
                Ben_String(Ben_Find(slot.data, slot.data + slot.length, "y"), slot.data + slot.length, &text, &textLength) &&
                textLength == 1 && text[0] == 'r') {
                ++r->announceAcked;
            }
            continue;
        }
        c = Dht_FindCandidate(slot.ip, slot.port);
        if (c == 0) {
            continue;
        }
        if (slot.state == DHT_SLOT_ANSWERED && Dht_TakeAnswer(c, slot.data, slot.length, r)) {
            ++r->answered;
        } else {
            c->state = DHT_FAILED;
        }
    }
    return inFlight;
}

// Among the K closest nodes that did not fail: the first nobody asked yet (or
// -1), and whether any of them is still being asked.
static int Dht_NextQuery(bool *pending)
{
    int seen = 0;
    int next = -1;
    int i;

    *pending = false;
    for (i = 0; i < dht_candCount && seen < DHT_K; ++i) {
        if (dht_cand[i].state == DHT_FAILED) {
            continue;
        }
        ++seen;
        if (dht_cand[i].state == DHT_NEW && next < 0) {
            next = i;
        } else if (dht_cand[i].state == DHT_SENT) {
            *pending = true;
        }
    }
    return next;
}

// ---------------------------------------------------------------------------
// The node cache: players/t6r_dht_nodes.dat next to the exe
// ---------------------------------------------------------------------------
static const char dht_cacheMagic[8] = {'T', '6', 'R', 'D', 'H', 'T', '1', 0};

static bool Dht_CachePath(char *path, int size)
{
    char *slash;
    DWORD length = GetModuleFileNameA((HMODULE)0, path, (DWORD)size);

    if (length == 0 || length >= (DWORD)size - 32) {
        return false;
    }
    slash = strrchr(path, '\\');
    if (slash == 0) {
        return false;
    }
    strcpy(slash + 1, "players");
    CreateDirectoryA(path, (LPSECURITY_ATTRIBUTES)0);
    strcat(path, "\\t6r_dht_nodes.dat");
    return true;
}

static void Dht_LoadCache(void)
{
    char path[MAX_PATH + 32];
    unsigned char entry[26];
    char magic[8];
    unsigned int count = 0;
    FILE *file;

    dht_cacheLoaded = true;
    if (!Dht_CachePath(path, (int)sizeof(path)) || (file = fopen(path, "rb")) == 0) {
        return;
    }
    if (fread(magic, 1, 8, file) == 8 && memcmp(magic, dht_cacheMagic, 8) == 0 && fread(&count, 4, 1, file) == 1) {
        while (count-- > 0 && dht_cacheCount < DHT_CACHE_NODES && fread(entry, 1, 26, file) == 26) {
            memcpy(dht_cache[dht_cacheCount].id, entry, 20);
            memcpy(&dht_cache[dht_cacheCount].ip, entry + 20, 4);
            memcpy(&dht_cache[dht_cacheCount].port, entry + 24, 2);
            if (dht_cache[dht_cacheCount].port != 0 && !Dht_IsBogus(dht_cache[dht_cacheCount].ip)) {
                ++dht_cacheCount;
            }
        }
    }
    fclose(file);
}

// The nodes that answered this lookup first, then the older ones that were
// not asked (asked and silent: dropped).
static void Dht_SaveCache(void)
{
    static DhtNode merged[DHT_CACHE_NODES];
    char path[MAX_PATH + 32];
    char temp[MAX_PATH + 40];
    unsigned char entry[26];
    DhtCandidate *c;
    unsigned int count = 0;
    FILE *file;
    int i;
    int j;

    for (i = 0; i < dht_candCount && count < DHT_CACHE_NODES; ++i) {
        if (dht_cand[i].state == DHT_ANSWERED && dht_cand[i].hasId) {
            memcpy(merged[count].id, dht_cand[i].id, 20);
            merged[count].ip = dht_cand[i].ip;
            merged[count].port = dht_cand[i].port;
            ++count;
        }
    }
    for (i = 0; i < dht_cacheCount && count < DHT_CACHE_NODES; ++i) {
        c = Dht_FindCandidate(dht_cache[i].ip, dht_cache[i].port);
        if (c != 0 && (c->state == DHT_ANSWERED || c->state == DHT_FAILED)) {
            continue;   // already in, or gone
        }
        for (j = 0; j < (int)count && (merged[j].ip != dht_cache[i].ip || merged[j].port != dht_cache[i].port); ++j) {
        }
        if (j == (int)count) {
            merged[count++] = dht_cache[i];
        }
    }
    memcpy(dht_cache, merged, count * sizeof(merged[0]));
    dht_cacheCount = (int)count;
    if (count == 0 || !Dht_CachePath(path, (int)sizeof(path))) {
        return;
    }
    _snprintf(temp, sizeof(temp) - 1, "%s.tmp", path);
    temp[sizeof(temp) - 1] = '\0';
    file = fopen(temp, "wb");
    if (file == 0) {
        return;
    }
    fwrite(dht_cacheMagic, 1, 8, file);
    fwrite(&count, 4, 1, file);
    for (i = 0; i < (int)count; ++i) {
        memcpy(entry, dht_cache[i].id, 20);
        memcpy(entry + 20, &dht_cache[i].ip, 4);
        memcpy(entry + 24, &dht_cache[i].port, 2);
        fwrite(entry, 1, 26, file);
    }
    if (fclose(file) == 0) {
        MoveFileExA(temp, path, MOVEFILE_REPLACE_EXISTING);
    }
}

// ---------------------------------------------------------------------------
// The worker
// ---------------------------------------------------------------------------
static void Dht_Run(NetDirectDhtResult *r)
{
    static bool haveId;
    DWORD start = GetTickCount();
    unsigned int ip;
    bool pending;
    int inFlight;
    int next;
    int i;

    if (NetDirectSock_Port() == 0) {
        _snprintf(r->error, sizeof(r->error) - 1, "the game socket is not open");
        return;
    }
    if (!haveId) {
        Dht_Random(dht_nodeId, 20);
        Dht_Random((unsigned char *)&dht_nextTid, 2);
        haveId = true;
    }
    if (!dht_cacheLoaded) {
        Dht_LoadCache();
    }
    dht_candCount = 0;
    if (dht_queryOnly) {
        for (i = 0; i < dht_queryCount; ++i) {
            Dht_AddCandidate(0, dht_queryIp[i], dht_queryPort[i]);
        }
    } else {
        for (i = 0; i < dht_cacheCount; ++i) {
            Dht_AddCandidate(dht_cache[i].id, dht_cache[i].ip, dht_cache[i].port);
        }
        r->cached = dht_candCount;
        // The routers too, always: without IDs they sort last, so they are
        // only asked when the cached nodes do not answer.
        for (i = 0; i < DHT_ROUTERS; ++i) {
            if (NetDirectSock_Resolve(dht_routers[i].host, &ip)) {
                Dht_AddCandidate(0, ip, htons(dht_routers[i].port));
                ++r->resolved;
            }
        }
    }
    if (dht_candCount == 0) {
        _snprintf(r->error, sizeof(r->error) - 1, dht_queryOnly ? "no node to ask"
                                                                : "no DHT router name resolved (no internet, or DNS blocked)");
        return;
    }
    for (;;) {
        inFlight = Dht_Collect(r, false);
        next = Dht_NextQuery(&pending);
        if (next < 0 && inFlight == 0) {
            break;   // the K closest all answered or failed
        }
        if (GetTickCount() - start > (DWORD)DHT_LOOKUP_MS || r->queried >= DHT_MAX_QUERIES) {
            if (inFlight == 0) {
                break;
            }
            next = -1;   // no new queries; wait for the last ones
        }
        while (next >= 0 && inFlight < DHT_ALPHA) {
            Dht_SendGetPeers(&dht_cand[next], r);
            if (dht_cand[next].state != DHT_SENT) {
                dht_cand[next].state = DHT_FAILED;   // no free slot or too long: skip it
            } else {
                ++inFlight;
            }
            next = Dht_NextQuery(&pending);
        }
        Sleep(10);
    }
    for (i = 0, next = 0; i < dht_candCount && next < DHT_K; ++i) {
        if (dht_cand[i].state == DHT_ANSWERED) {
            ++r->closest;
            ++next;
            r->nodeIp[r->nodes] = dht_cand[i].ip;
            r->nodePort[r->nodes] = dht_cand[i].port;
            ++r->nodes;
        } else if (dht_cand[i].state != DHT_FAILED) {
            ++next;
        }
    }
    if (dht_announcePort != 0) {
        for (i = 0, next = 0; i < dht_candCount && next < DHT_K; ++i) {
            if (dht_cand[i].state == DHT_ANSWERED && dht_cand[i].tokenLength > 0 && Dht_SendAnnounce(&dht_cand[i]) >= 0) {
                ++r->announceSent;
                ++next;
            }
        }
        start = GetTickCount();
        while (Dht_Collect(r, true) > 0 && GetTickCount() - start < (DWORD)DHT_ANNOUNCE_MS) {
            Sleep(10);
        }
        // Late ones are dropped (the slots must be free for the next lookup).
        for (i = 0; i < DHT_SLOTS; ++i) {
            Dht_FreeSlot(i);
        }
    }
    if (!dht_queryOnly) {
        Dht_SaveCache();
    }
    r->cacheNodes = dht_cacheCount;
}

static DWORD WINAPI Dht_Worker(LPVOID)
{
    NetDirectDhtResult r;
    DWORD start = GetTickCount();
    int i;

    memset(&r, 0, sizeof(r));
    r.tag = dht_tag;
    memcpy(r.target, dht_target, 20);
    Dht_SpinLock(&dht_slotLock);
    for (i = 0; i < DHT_SLOTS; ++i) {
        dht_slots[i].state = DHT_SLOT_FREE;
    }
    memset(dht_asked, 0, sizeof(dht_asked));
    InterlockedExchange(&dht_running, 1);
    Dht_SpinUnlock(&dht_slotLock);
    Dht_Run(&r);
    r.elapsedMs = (int)(GetTickCount() - start);
    // Still set: the nodes' late answers keep being taken (dht_asked) until
    // the next lookup clears the list.
    Dht_SpinLock(&dht_resultLock);
    r.generation = dht_result.generation + 1;
    dht_result = r;
    Dht_SpinUnlock(&dht_resultLock);
    InterlockedExchange(&dht_busy, 0);
    return 0;
}

static int Dht_StartWorker(void)
{
    HANDLE thread = CreateThread((LPSECURITY_ATTRIBUTES)0, 0, Dht_Worker, (LPVOID)0, 0, (LPDWORD)0);

    if (thread == (HANDLE)0) {
        InterlockedExchange(&dht_busy, 0);
        return 0;
    }
    CloseHandle(thread);
    return 1;
}

extern "C" int NetDirectDht_Lookup(const unsigned char *target, int announcePort, int tag)
{
    if (InterlockedCompareExchange(&dht_busy, 1, 0) != 0) {
        return 0;
    }
    memcpy(dht_target, target, 20);
    dht_announcePort = announcePort;
    dht_tag = tag;
    dht_queryOnly = false;
    return Dht_StartWorker();
}

extern "C" int NetDirectDht_Query(const unsigned char *target, const unsigned int *ips, const unsigned short *ports, int count,
                                  int tag)
{
    int i;

    if (count <= 0 || InterlockedCompareExchange(&dht_busy, 1, 0) != 0) {
        return 0;
    }
    memcpy(dht_target, target, 20);
    dht_announcePort = 0;
    dht_tag = tag;
    dht_queryOnly = true;
    for (dht_queryCount = 0, i = 0; i < count && i < DHT_K; ++i) {
        dht_queryIp[dht_queryCount] = ips[i];
        dht_queryPort[dht_queryCount] = ports[i];
        ++dht_queryCount;
    }
    return Dht_StartWorker();
}

extern "C" void NetDirectDht_RandomId(unsigned char *out)
{
    Dht_Random(out, 20);
}

extern "C" int NetDirectDht_Busy(void)
{
    return dht_busy != 0;
}

extern "C" void NetDirectDht_GetResult(NetDirectDhtResult *out)
{
    Dht_SpinLock(&dht_resultLock);
    *out = dht_result;
    Dht_SpinUnlock(&dht_resultLock);
}

#endif
