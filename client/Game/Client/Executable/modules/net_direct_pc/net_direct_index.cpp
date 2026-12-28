// ============================================================================
// NOT RETAIL: the server indexer client (SERVER_INDEXER_DESIGN.md).
//
// The indexer (the reference server is UNC, the Unbound Network Crossplay:
// tools/unc/unc.py) keeps the list of open Server Lobbies and counts who is
// online. Everything here goes over the game's own UDP socket, so:
//   * a host's heartbeat keeps its router's mapping toward the indexer open,
//     and the indexer can ask the host through it to punch a joining player;
//   * the indexer sees each game's public address and port as its router maps
//     them, never an address a packet claims.
//
//   host   -> ix   "T6IX1 hb <cookie> <seq>\n<info>"     every 10 s, at once on a change
//   ix     -> any  "T6IX1 cookie <cookie>"               prove the address, then resend
//   ix     -> host "T6IX1 ok <id> <interval>"
//   host   -> ix   "T6IX1 bye <cookie>"
//   client -> ix   "T6IX1 list <cookie> <protocol> <netfieldchk> <mode>"
//   ix     -> cl.  "T6IX1 servers <page> <pages> <total>\n<id> <ip:port|-> <info>\n..."
//   client -> ix   "T6IX1 join <cookie> <id> <direct|relay> <uid|-> [<pin>]"
//   ix     -> host "T6IX1 punch <ip|0> <port> <host cookie>"   (0 = the indexer: a relay port)
//   ix     -> cl.  "T6IX1 joinok <id> <ip|0> <port> <lobby|match> <direct|relay>"
//   ix     -> any  "T6IX1 err <code> <text>"
//   any   <-> host "T6IX1 ping <n>" / "T6IX1 pong <n>"   (browser ping, hosts only)
//   any    -> ix   "T6IX1 hello <cookie> <uid> <plat> <mode> <state> <server|->\n<name>"   presence, every 30 s
//   host   -> ix   "T6IX1 roster <cookie> <seq>\n<ip>:<port> <plat|-> <name>\n..."   who is in the lobby
//   ix     -> pl.  "T6IX1 kick <cookie> <seconds>\n<reason>"      an admin kick: leave the game
//   ix     -> host "T6IX1 block <cookie> <ip> <port> <seconds>"   an admin kick: drop that player
//   ix     -> host "T6IX1 stop <cookie>\n<reason>"                an admin kill: off the list, stop publishing
//   host   -> ix   "T6IX1 modfiles <cookie> <seq>\n<link|->\n<name> <size> <sha256>\n..."   its mod's files
//   client -> ix   "T6IX1 count <cookie>"                          the ONLINE screen's head count
//   ix     -> cl.  "T6IX1 count <players online> <lobbies>"
//   client -> ix   "T6IX1 mod <cookie> <id> [<pin>]"               before joining a lobby that lists a mod
//   ix     -> cl.  "T6IX1 mod <id> <mod|-> <hash|->\n<link|->\n<name> <size> <sha256>\n..."   (no lines: no list)
// list and join also carry <uid> <plat> / <uid> at the end (indexers that predate them ignore the extra
// words). kick / block / stop carry this socket's own cookie, so nobody but the indexer can send them.
// A host running a mod lists \mod\<mod>\modhash\<hash> (net_direct_mod.cpp): <link> is its FastDL link
// (sv_wwwBaseURL), <hash> the first 16 hex digits of the SHA-256 of the file lines.
// A private lobby's heartbeat carries \pin\<4 digits>: the indexer keeps the PIN, lists \lock\1 and no
// address, and answers a join or mod request without it "err locked", with a wrong one "err badpin",
// after too many wrong ones "err pinlock".
//
// Compiled against the real <winsock2.h>, so no prelude (see net_direct_index.h).
// ============================================================================
#define _CRT_SECURE_NO_WARNINGS
#ifndef T6_NX   // the Switch's winsock2.h must come before newlib's timeval and fd_set
#include <time.h>
#endif
#include "net_direct_index.h"
#include "net_direct_nat.h"
#include "net_direct_socket.h"

#if BO2_NOT_RETAIL // NOT RETAIL: server indexer for the direct transport
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define IX_PREFIX "T6IX1 "
#define IX_PREFIX_LEN 6
#define IX_PACKET 1400
#define IX_REGISTER_RETRY_MS 2000   // heartbeats before the first ok
#define IX_CHANGE_MIN_MS 1000       // a changed lobby goes out at once, at most once a second
#define IX_DEFAULT_INTERVAL_MS 10000
#define IX_REQUEST_RETRY_MS 1000
#define IX_REQUEST_TRIES 3
#define IX_LIST_TIMEOUT_MS 3500
#define IX_JOIN_TIMEOUT_MS 4500
#define IX_PONGS_PER_SECOND 50
#define IX_EVENTS 16
#define IX_REFUSED_RETRY_MS 30000   // heartbeats after a refusal (banned, full, killed)
#define IX_PRESENCE_MS 30000
#define IX_PRESENCE_CHANGE_MS 2000
#define IX_BLOCKS 32

static volatile LONG ix_lock;

static void Ix_Lock(void)
{
    while (InterlockedCompareExchange(&ix_lock, 1, 0) != 0) {
    }
}

static void Ix_Unlock(void)
{
    InterlockedExchange(&ix_lock, 0);
}

static void Ix_Copy(char *out, int size, const char *in)
{
    if (size <= 0) {
        return;
    }
    strncpy(out, in != 0 ? in : "", (size_t)size - 1);
    out[size - 1] = '\0';
}

// One protocol word: letters and digits only (ids, devices, states), so it cannot split a line.
static void Ix_Word(char *out, int size, const char *in)
{
    int n = 0;

    for (; in != 0 && *in != '\0' && n < size - 1; ++in) {
        if ((*in >= 'a' && *in <= 'z') || (*in >= 'A' && *in <= 'Z') || (*in >= '0' && *in <= '9')) {
            out[n++] = *in;
        }
    }
    out[n] = '\0';
}

// Text from the indexer or the player, printable ASCII only (it reaches the console and the menus).
static void Ix_Printable(char *out, int size, const char *in)
{
    int n = 0;

    for (; in != 0 && *in != '\0' && *in != '\n' && n < size - 1; ++in) {
        out[n++] = (*in >= 0x20 && *in < 0x7f && *in != '%' && *in != '\\') ? *in : ' ';
    }
    out[n] = '\0';
}

// ---------------------------------------------------------------------------
// The indexer's address
// ---------------------------------------------------------------------------
static char ix_addrText[128];
static unsigned int ix_ip;            // network order; 0 = not resolved
static unsigned short ix_port;
static unsigned int ix_localIp;       // this PC on the way to the indexer
static int ix_addrGen;
static char ix_addrError[96];
static char ix_cookie[24];            // proves this socket's address to the indexer
static char ix_prevCookie[24];
static char ix_uid[36];               // this install's player id, the device and the player's name
static char ix_platform[12];
static char ix_name[40];
static char ix_notice[96];            // the reason of the last admin kick / stop

// Presence: who is online, on which device, and where (the indexer's player counts and admin page).
static struct {
    int enabled;
    DWORD lastSend;
    char mode[4];
    char state[8];
    char server[8];
    char sent[24];                    // state and server of the last hello
} ix_presence;

// Players an admin kick told this host to drop (ip, port network order; port 0 = any port).
static struct {
    unsigned int ip;
    unsigned short port;
    DWORD until;
} ix_blocks[IX_BLOCKS];
static volatile LONG ix_blocksUsed;   // 0 until the first block: the recv path skips the lock

typedef struct IxResolveJob {
    char host[128];
    unsigned short port;
    int gen;
} IxResolveJob;

// "a.b.c.d" -> 1 and the address in network order. No inet_pton: the
// Android/Switch guest Winsock (T6_NX) need not have it.
static int Ix_ParseIPv4(const char *text, unsigned int *ip)
{
    unsigned int part[4];
    int i;
    int n;

    for (i = 0; i < 4; ++i) {
        if (*text < '0' || *text > '9') {
            return 0;
        }
        for (n = 0, part[i] = 0; *text >= '0' && *text <= '9' && n < 4; ++text, ++n) {
            part[i] = part[i] * 10u + (unsigned int)(*text - '0');
        }
        if (part[i] > 255u || (i < 3 && *text++ != '.')) {
            return 0;
        }
    }
    if (*text != '\0') {
        return 0;
    }
    *ip = part[0] | (part[1] << 8) | (part[2] << 16) | (part[3] << 24);   // network order in memory
    return 1;
}

// The interface the system routes toward ip (no packet is sent): the LAN
// address the indexer hands to a player behind the same router, never a VPN
// or virtual adapter's. Only a same-router shortcut: the Android/Switch guest
// (T6_NX) skips it and the indexer gives out the public address.
static unsigned int Ix_LocalIpToward(unsigned int ip, unsigned short port)
{
#if defined(T6_NX) // NOT RETAIL (Android/Switch guest): no connect()/getsockname() probing in the guest Winsock
    (void)ip;
    (void)port;
    return 0;
#else
    WSADATA wsa;
    SOCKET s;
    sockaddr_in to;
    sockaddr_in local;
    int localLen = (int)sizeof(local);
    unsigned int result = 0;

    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) {
        return 0;
    }
    s = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (s != INVALID_SOCKET) {
        memset(&to, 0, sizeof(to));
        to.sin_family = AF_INET;
        to.sin_addr.s_addr = ip;
        to.sin_port = htons(port);
        if (connect(s, (const sockaddr *)&to, (int)sizeof(to)) == 0 &&
            getsockname(s, (sockaddr *)&local, &localLen) == 0) {
            result = local.sin_addr.s_addr;
        }
        closesocket(s);
    }
    WSACleanup();
    return result;
#endif
}

static DWORD WINAPI Ix_ResolveThread(LPVOID param)
{
    IxResolveJob *job = (IxResolveJob *)param;
    unsigned int ip = 0;
    unsigned int local = 0;
    char error[96];

    error[0] = '\0';
    if (!NetDirectSock_Resolve(job->host, &ip) || ip == 0) {
        _snprintf(error, sizeof(error) - 1, "cannot resolve %s (%s)", job->host, NetDirectSock_LastError());
        error[sizeof(error) - 1] = '\0';
        ip = 0;
    } else {
        local = Ix_LocalIpToward(ip, job->port);
    }
    Ix_Lock();
    if (job->gen == ix_addrGen) {
        ix_ip = ip;
        ix_port = job->port;
        ix_localIp = local;
        Ix_Copy(ix_addrError, (int)sizeof(ix_addrError), error);
    }
    Ix_Unlock();
    free(job);
    return 0;
}

extern "C" void NetDirectIndex_SetAddress(const char *text)
{
    IxResolveJob *job;
    const char *colon;
    HANDLE thread;
    int port = NETDIRECT_INDEX_DEFAULT_PORT;

    if (text == 0) {
        text = "";
    }
    Ix_Lock();
    if (strcmp(text, ix_addrText) == 0) {
        Ix_Unlock();
        return;
    }
    Ix_Copy(ix_addrText, (int)sizeof(ix_addrText), text);
    ++ix_addrGen;
    ix_ip = 0;
    ix_localIp = 0;
    ix_cookie[0] = '\0';
    ix_prevCookie[0] = '\0';
    ix_addrError[0] = '\0';
    ix_presence.lastSend = 0;   // a new indexer hears about this game at once
    if (text[0] == '\0') {
        Ix_Unlock();
        return;
    }
    job = (IxResolveJob *)malloc(sizeof(IxResolveJob));
    if (job == 0) {
        Ix_Copy(ix_addrError, (int)sizeof(ix_addrError), "out of memory");
        Ix_Unlock();
        return;
    }
    Ix_Copy(job->host, (int)sizeof(job->host), text);
    colon = strrchr(text, ':');
    if (colon != 0 && colon[1] != '\0') {
        port = atoi(colon + 1);
        job->host[colon - text] = '\0';
    }
    if (port <= 0 || port > 65535) {
        Ix_Copy(ix_addrError, (int)sizeof(ix_addrError), "bad port in net_index");
        free(job);
        Ix_Unlock();
        return;
    }
    job->port = (unsigned short)port;
    job->gen = ix_addrGen;
    Ix_Unlock();
    thread = CreateThread(0, 0, Ix_ResolveThread, job, 0, 0);
    if (thread == 0) {
        free(job);
        return;
    }
    CloseHandle(thread);
}

extern "C" int NetDirectIndex_GetAddress(unsigned int *ip, unsigned short *port, unsigned int *localIp)
{
    int ok;

    Ix_Lock();
    ok = ix_ip != 0;
    if (ip != 0) {
        *ip = ix_ip;
    }
    if (port != 0) {
        *port = ix_port;
    }
    if (localIp != 0) {
        *localIp = ix_localIp;
    }
    Ix_Unlock();
    return ok;
}

extern "C" void NetDirectIndex_GetAddressError(char *out, int size)
{
    Ix_Lock();
    Ix_Copy(out, size, ix_addrError);
    Ix_Unlock();
}

extern "C" int NetDirectIndex_IsIndexer(unsigned int ip)
{
    return ip != 0 && ip == ix_ip;
}

// Under ix_lock, with the address resolved.
static void Ix_Send(unsigned int ip, unsigned short port, const char *text, int length)
{
    NetDirectSock_Send(ip, htons(port), (const unsigned char *)text, length);
}

static void Ix_SendIndexer(const char *text, int length)
{
    if (ix_ip != 0) {
        Ix_Send(ix_ip, ix_port, text, length);
    }
}

static const char *Ix_Cookie(void)
{
    return ix_cookie[0] != '\0' ? ix_cookie : "-";
}

// A signed request (punch, kick, block, stop): it carries the cookie only this socket and the indexer know.
static bool Ix_CookieMatches(const char *cookie)
{
    return cookie[0] != '\0' && (strcmp(cookie, ix_cookie) == 0 || strcmp(cookie, ix_prevCookie) == 0);
}

static const char *Ix_Or(const char *text, const char *fallback)
{
    return text[0] != '\0' ? text : fallback;
}

// ---------------------------------------------------------------------------
// Host: heartbeat, bye, punch requests
// ---------------------------------------------------------------------------
static struct {
    int publishing;
    int registered;              // an ok since publishing started
    char id[8];
    DWORD lastSend;
    DWORD lastOk;
    int intervalMs;
    int seq;
    char sent[1024];             // the info of the last heartbeat
    char info[1024];             // the info to send
    int punches;
    char error[96];
    int retryMs;                 // after a refusal: heartbeats this far apart until an ok
    int stopped;                 // an admin stop: no heartbeats until publishing turns off and on
    char roster[1200];           // the players besides the host (NetDirectIndex_HostRoster)
    char rosterSent[1200];
    DWORD rosterLast;
    char mod[IX_PACKET];         // its mod's download link and file list (NetDirectIndex_HostMod)
    char modSent[IX_PACKET];
    DWORD modLast;
} ix_host;

static struct {
    int type;
    unsigned int ip;
    unsigned short port;
    int value;
} ix_events[IX_EVENTS];
static int ix_eventHead;
static int ix_eventCount;

static void Ix_PushEvent(int type, unsigned int ip, unsigned short port, int value)
{
    int slot;

    if (ix_eventCount == IX_EVENTS) {
        ix_eventHead = (ix_eventHead + 1) % IX_EVENTS;
        --ix_eventCount;
    }
    slot = (ix_eventHead + ix_eventCount) % IX_EVENTS;
    ix_events[slot].type = type;
    ix_events[slot].ip = ip;
    ix_events[slot].port = port;
    ix_events[slot].value = value;
    ++ix_eventCount;
}

static void Ix_SendHeartbeat(DWORD now)
{
    char packet[IX_PACKET];
    int n;

    n = _snprintf(packet, sizeof(packet) - 1, IX_PREFIX "hb %s %d\n%s", Ix_Cookie(), ++ix_host.seq, ix_host.info);
    if (n < 0) {
        n = (int)sizeof(packet) - 1;
    }
    packet[sizeof(packet) - 1] = '\0';
    Ix_SendIndexer(packet, n);
    Ix_Copy(ix_host.sent, (int)sizeof(ix_host.sent), ix_host.info);
    ix_host.lastSend = now;
}

static void Ix_SendBye(void)
{
    char packet[64];
    int n;

    if (ix_cookie[0] == '\0') {
        return;
    }
    n = _snprintf(packet, sizeof(packet) - 1, IX_PREFIX "bye %s", ix_cookie);
    packet[sizeof(packet) - 1] = '\0';
    Ix_SendIndexer(packet, n);
    Ix_SendIndexer(packet, n);   // a lost bye only costs the 32 s expiry
}

extern "C" void NetDirectIndex_HostFrame(int publish, const char *info)
{
    DWORD now = GetTickCount();
    DWORD since;
    bool due;

    Ix_Lock();
    if (!publish) {
        if (ix_host.publishing) {
            if (ix_host.registered && ix_ip != 0) {
                Ix_SendBye();
                Ix_PushEvent(NETDIRECT_INDEX_EV_UNLISTED, 0, 0, 0);
            }
            memset(&ix_host, 0, sizeof(ix_host));
        }
        Ix_Unlock();
        return;
    }
    if (!ix_host.publishing) {
        memset(&ix_host, 0, sizeof(ix_host));
        ix_host.publishing = 1;
        ix_host.intervalMs = IX_DEFAULT_INTERVAL_MS;
    }
    Ix_Copy(ix_host.info, (int)sizeof(ix_host.info), info);
    if (ix_ip == 0 || ix_host.stopped) {
        Ix_Unlock();
        return;
    }
    since = now - ix_host.lastSend;
    if (ix_host.lastSend == 0) {
        due = true;
    } else if (!ix_host.registered) {
        due = since >= (DWORD)(ix_host.retryMs > 0 ? ix_host.retryMs : IX_REGISTER_RETRY_MS);
    } else {
        due = since >= (DWORD)ix_host.intervalMs ||
              (since >= IX_CHANGE_MIN_MS && strcmp(ix_host.sent, ix_host.info) != 0);
    }
    if (due) {
        Ix_SendHeartbeat(now);
    }
    Ix_Unlock();
}

extern "C" void NetDirectIndex_GetHostStatus(NetDirectIndexHostStatus *out)
{
    DWORD now = GetTickCount();

    Ix_Lock();
    memset(out, 0, sizeof(*out));
    out->publishing = ix_host.publishing;
    out->sinceOkMs = ix_host.lastOk != 0 ? (int)(now - ix_host.lastOk) : -1;
    out->listed = ix_host.registered && out->sinceOkMs >= 0 && out->sinceOkMs < 3 * ix_host.intervalMs + 2000;
    Ix_Copy(out->id, (int)sizeof(out->id), ix_host.id);
    out->punches = ix_host.punches;
    Ix_Copy(out->error, (int)sizeof(out->error), ix_host.error);
    Ix_Unlock();
}

extern "C" int NetDirectIndex_TakeHostEvent(int *type, unsigned int *ip, unsigned short *port, int *value)
{
    int taken = 0;

    Ix_Lock();
    if (ix_eventCount > 0) {
        *type = ix_events[ix_eventHead].type;
        *ip = ix_events[ix_eventHead].ip;
        *port = ix_events[ix_eventHead].port;
        *value = ix_events[ix_eventHead].value;
        ix_eventHead = (ix_eventHead + 1) % IX_EVENTS;
        --ix_eventCount;
        taken = 1;
    }
    Ix_Unlock();
    return taken;
}

// ---------------------------------------------------------------------------
// Browser: list, ping, join
// ---------------------------------------------------------------------------
static unsigned int ix_pingGeneration; // survives RequestList/Cancel resets
#if UNC_CLIENT_TIMING
enum { IX_DIRECT_TRIES = 3, IX_DIRECT_RETRY_MS = 400, IX_PING_WINDOW_MS = 4000 };
struct IxDirectPing {
    DWORD sent[IX_DIRECT_TRIES];
    unsigned char attempts;
    bool echoReady;
};
#endif
static struct {
    int state;
    DWORD start;
    DWORD lastSend;
    int tries;
    int protocol;
    unsigned int netfieldchk;
    char mode[4];
    NetDirectIndexEntry entries[NETDIRECT_INDEX_MAX_ENTRIES];
    int count;
    int total;
    int pages;
    unsigned int pagesSeen;
    char error[96];
    unsigned int pingGen;
    DWORD pingSent;
#if UNC_CLIENT_TIMING
    IxDirectPing direct[NETDIRECT_INDEX_MAX_ENTRIES];
#endif
    DWORD routeSent[NETDIRECT_INDEX_MAX_ENTRIES];
    unsigned char routeStage[NETDIRECT_INDEX_MAX_ENTRIES];
    unsigned int routeIp[NETDIRECT_INDEX_MAX_ENTRIES];       // routeaddr: the host's own endpoint
    unsigned short routePort[NETDIRECT_INDEX_MAX_ENTRIES];
} ix_list;

// A hidden host starts at PROBE. Prefer a direct echo when the directory offers an endpoint.
enum { IX_ROUTE_NONE = 0, IX_ROUTE_PROBE = 1, IX_ROUTE_SENT = 2, IX_ROUTE_DONE = 3, IX_ROUTE_DIRECT = 4 };
#if UNC_CLIENT_TIMING
#define IX_ROUTE_DIRECT_MS (IX_DIRECT_TRIES * IX_DIRECT_RETRY_MS)

static void Ix_SendDirectPing(int i, DWORD now)
{
    IxDirectPing &p = ix_list.direct[i];
    if (p.attempts >= IX_DIRECT_TRIES) return;
    // Hosts echo the existing generation:row token. Give each retry its own generation
    // so a delayed pong measures the packet it answered, even after another send.
    char packet[64];
    int n = _snprintf(packet, sizeof(packet), IX_PREFIX "ping %u:%d", ix_list.pingGen + p.attempts, i);
    if (n <= 0 || n >= (int)sizeof(packet)) return;
    p.sent[p.attempts++] = now;
    Ix_Send(ix_list.routeIp[i], ix_list.routePort[i], packet, n);
}

static void Ix_SendRoutePing(int i, DWORD now)
{
    char packet[96];
    int n = _snprintf(packet, sizeof(packet), IX_PREFIX "routeping %s %u:%d %s",
                      Ix_Cookie(), ix_list.pingGen, i, ix_list.entries[i].id);
    if (n <= 0 || n >= (int)sizeof(packet)) return;
    ix_list.routeSent[i] = now;
    ix_list.routeStage[i] = IX_ROUTE_SENT;
    Ix_SendIndexer(packet, n);
}
#else
#define IX_ROUTE_DIRECT_MS 1200u   // the direct way gets three tries before the relay answers instead
#endif

static struct {
    int state;
    DWORD start;
    DWORD lastSend;
    int tries;
    char id[8];
    int relay;
    char pin[8];                 // a private lobby's PIN ("" none)
    unsigned int ip;
    unsigned short port;
    int lobby;
    int gotRelay;
    int matchmakingMetadata;
    int modsMetadata;
    int modded;
    char matchmaking[16];
    char matchmakingRevision[17];
    char error[96];
    char code[12];               // the indexer's refusal: locked, badpin, pinlock, noserver, ... ("" = no answer)
} ix_join;

// A lobby's mod, asked before joining it: its name, list hash, download link and file list.
static struct {
    int state;
    DWORD start;
    DWORD lastSend;
    int tries;
    char id[8];
    char pin[8];                 // a private lobby tells its mod only with its PIN ("" none)
    char mod[48];
    char hash[20];
    char url[192];
    char lines[IX_PACKET];
    char error[96];
    char code[12];               // the indexer's refusal: noserver, rate, locked, badpin, pinlock ("" = no answer)
} ix_mod;

// UNC's head count, asked now and then by the menus (the ONLINE screen): players online, listed lobbies.
static struct {
    int state;
    DWORD start;
    DWORD lastSend;
    int tries;
    int answered;                // the numbers below came from the indexer (kept while a new ask waits)
    int online;
    int lobbies;
} ix_count;

static int ix_pongSecond;
static struct {
    NetDirectIndexPlaylist rows[NETDIRECT_INDEX_MAX_PLAYLISTS], pending[NETDIRECT_INDEX_MAX_PLAYLISTS];
    char wanted[17], revision[17], pendingRevision[17], nonce[24];
    DWORD received, lastSend;
    unsigned int addressGen, serial;
    unsigned int mask;
    int count, pendingCount, pendingVersion;
    int answered, waiting, tries, legacy;
} ix_playlists;

extern "C" int NetDirectIndex_ValidPlaylistId(const char *id)
{
    if (!id || id[0] < 'a' || id[0] > 'z' || strcmp(id,"zm") == 0) return 0;
    int n = 0;
    for (; id[n]; ++n) {
        char c = id[n];
        if (n >= 15 || !((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_')) return 0;
    }
    return n > 0;
}
static bool Ix_LegacyPlaylistId(const char *id)
{
    return !strcmp(id,"tdm") || !strcmp(id,"ffa") || !strcmp(id,"objective") || !strcmp(id,"party");
}

static bool Ix_PlaylistRevisionValid(const char *s)
{
    if (strlen(s) != 16) return false;
    for (int i=0;i<16;++i) if (!((s[i]>='0' && s[i]<='9') || (s[i]>='a' && s[i]<='f'))) return false;
    return true;
}

// Optional joinok body: \mm\<id>\mmrev\<revision>. Older servers have no
// body; an explicit empty mm authoritatively clears stale browser metadata.
// Invalid claimed metadata fails the join instead of silently using a hint.
static int Ix_JoinMatchmaking(const char *body)
{
    if (!body[0] || body[0] != '\\') return 0;
    char id[16] = "", revision[17] = "";
    bool haveId = false, haveRevision = false, haveMods = false;
    int modded = 0;
    const char *p = body;
    while (*p) {
        if (*p++ != '\\') return -1;
        const char *key = p;
        const char *keyEnd = strchr(key, '\\');
        if (!keyEnd) return -1;
        const int keyLength = (int)(keyEnd - key);
        p = keyEnd + 1;
        const char *end = strchr(p, '\\');
        const int length = end ? (int)(end - p) : (int)strlen(p);
        if (keyLength == 2 && strncmp(key, "mm", 2) == 0) {
            if (haveId || length >= (int)sizeof(id)) return -1;
            memcpy(id, p, length); id[length] = 0; haveId = true;
            if (id[0] && strcmp(id,"zm") && !NetDirectIndex_ValidPlaylistId(id)) return -1;
        } else if (keyLength == 5 && strncmp(key, "mmrev", 5) == 0) {
            if (haveRevision || length >= (int)sizeof(revision)) return -1;
            memcpy(revision, p, length); revision[length] = 0; haveRevision = true;
            if (revision[0] && !Ix_PlaylistRevisionValid(revision)) return -1;
        } else if (keyLength == 4 && strncmp(key, "mods", 4) == 0) {
            if (haveMods || length != 1 || (*p != '0' && *p != '1')) return -1;
            haveMods = true; modded = *p == '1';
        }
        p = end ? end : p + length;
    }
    if (!haveId) return haveRevision ? -1 : 0;
    if (!id[0] && revision[0]) return -1;
    if (id[0] && strcmp(id,"zm") && !revision[0] && !Ix_LegacyPlaylistId(id)) return -1;
    Ix_Copy(ix_join.matchmaking,sizeof(ix_join.matchmaking),id);
    Ix_Copy(ix_join.matchmakingRevision,sizeof(ix_join.matchmakingRevision),revision);
    ix_join.matchmakingMetadata = 1;
    ix_join.modsMetadata = haveMods;
    ix_join.modded = modded;
    return 1;
}
static void Ix_SendPlaylists(DWORD now)
{
    char packet[128];
    int n=_snprintf(packet,sizeof(packet),IX_PREFIX "playlists2 %s %s%s%s",Ix_Cookie(),ix_playlists.nonce,
        ix_playlists.wanted[0] ? " " : "",ix_playlists.wanted);
    if(n>0 && n<(int)sizeof(packet)) Ix_SendIndexer(packet,n);
    // Older indexers only support the canonical four-ID roster. Probe that
    // protocol after retries; its receiver cannot publish a custom roster.
    if (ix_playlists.tries >= 3) {
        n=_snprintf(packet,sizeof(packet),IX_PREFIX "playlists %s %s%s%s",Ix_Cookie(),ix_playlists.nonce,
            ix_playlists.wanted[0] ? " " : "",ix_playlists.wanted);
        if(n>0 && n<(int)sizeof(packet)) Ix_SendIndexer(packet,n);
    }
    ix_playlists.lastSend=now;
}
extern "C" void NetDirectIndex_SetPlaylistRevision(const char *revision)
{
    if (!revision || (revision[0] && strcmp(revision,"legacy") && !Ix_PlaylistRevisionValid(revision))) return;
    Ix_Lock();
    ix_playlists.legacy=strcmp(revision,"legacy")==0;
    if (strcmp(ix_playlists.wanted,revision)!=0) {
        Ix_Copy(ix_playlists.wanted,sizeof(ix_playlists.wanted),revision);
        ix_playlists.waiting=0; ix_playlists.lastSend=0; ix_playlists.received=0; ix_playlists.tries=0;
    }
    Ix_Unlock();
}
extern "C" void NetDirectIndex_RequestPlaylists(void)
{
    DWORD now=GetTickCount();
    Ix_Lock();
    if(ix_playlists.addressGen!=ix_addrGen) {
        char wanted[17]; Ix_Copy(wanted,sizeof(wanted),ix_playlists.wanted);
        int legacy=ix_playlists.legacy;
        memset(&ix_playlists,0,sizeof(ix_playlists)); ix_playlists.addressGen=ix_addrGen;
        Ix_Copy(ix_playlists.wanted,sizeof(ix_playlists.wanted),wanted); ix_playlists.legacy=legacy;
    }
    bool current=ix_playlists.answered && (ix_playlists.wanted[0] ? strcmp(ix_playlists.wanted,ix_playlists.revision)==0 :
        ix_playlists.received && now-ix_playlists.received<60000u);
    if(!ix_playlists.legacy && !current && ix_ip && (!ix_playlists.lastSend || now-ix_playlists.lastSend>=(ix_playlists.tries<4 ? 1500u:10000u))) {
        if(!ix_playlists.waiting) {
            ++ix_playlists.serial;
            _snprintf(ix_playlists.nonce,sizeof(ix_playlists.nonce),"%08x%08x",now,ix_playlists.serial);
            ix_playlists.mask=0; ix_playlists.pendingCount=0; ix_playlists.pendingVersion=0; ix_playlists.pendingRevision[0]=0; ix_playlists.waiting=1;
        }
        ++ix_playlists.tries; Ix_SendPlaylists(now);
    }
    Ix_Unlock();
}
static bool Ix_PlaylistsReady(void)
{
    return !ix_playlists.legacy && ix_playlists.answered && ix_playlists.addressGen==ix_addrGen &&
        (!ix_playlists.wanted[0] || strcmp(ix_playlists.wanted,ix_playlists.revision)==0);
}
extern "C" void NetDirectIndex_RefreshPlaylists(void)
{
    Ix_Lock();
    ix_playlists.wanted[0] = 0;
    ix_playlists.legacy = 0;
    ix_playlists.answered = 0;
    ix_playlists.received = ix_playlists.lastSend = 0;
    ix_playlists.waiting = ix_playlists.tries = 0;
    Ix_Unlock();
    NetDirectIndex_RequestPlaylists();
}
extern "C" int NetDirectIndex_HasPlaylist(const char *id)
{
    Ix_Lock(); int found=0;
    if(Ix_PlaylistsReady()) for(int i=0;i<ix_playlists.count;++i) if(strcmp(ix_playlists.rows[i].id,id)==0) { found=1; break; }
    Ix_Unlock(); return found;
}
extern "C" int NetDirectIndex_GetPlaylistSnapshot(int index,NetDirectIndexPlaylist *out,char *revision,int revisionSize,int *count)
{
    Ix_Lock();
    const bool current=Ix_PlaylistsReady();
    if(count) *count=current ? ix_playlists.count : 0;
    Ix_Copy(revision,revisionSize,current ? ix_playlists.revision : "");
    const bool ready=current && index>=0 && index<ix_playlists.count;
    if(ready) *out=ix_playlists.rows[index];
    Ix_Unlock(); return ready;
}
extern "C" int NetDirectIndex_GetPlaylist(int index,NetDirectIndexPlaylist *out)
{
    char revision[17]; return NetDirectIndex_GetPlaylistSnapshot(index,out,revision,sizeof(revision),0);
}
extern "C" int NetDirectIndex_CopyPlaylists(NetDirectIndexPlaylist *out,int capacity,char *revision,int revisionSize)
{
    Ix_Lock();
    const int count=Ix_PlaylistsReady() && capacity>=ix_playlists.count ? ix_playlists.count : 0;
    if(count) memcpy(out,ix_playlists.rows,count*sizeof(*out));
    Ix_Copy(revision,revisionSize,count ? ix_playlists.revision : "");
    Ix_Unlock(); return count;
}
extern "C" void NetDirectIndex_GetPlaylistRevision(char *out,int size)
{
    Ix_Lock(); Ix_Copy(out,size,Ix_PlaylistsReady() ? ix_playlists.revision:""); Ix_Unlock();
}
static bool Ix_PlaylistCsv(const char *s,int size,int limit)
{
    int length=(int)strlen(s), count=1, token=0;
    if(!length || length>=size) return false;
    for(int i=0;i<length;++i) {
        char c=s[i];
        if(c==',') { if(!token || ++count>limit) return false; token=0; }
        else { if(!((c>='a' && c<='z') || (c>='0' && c<='9') || c=='_') || ++token>63) return false; }
    }
    return token>0;
}
static const char *Ix_PlaylistIcon(const char *id,const char *icon)
{
    // These materials are present in retail ui_mp.zone and referenced by the
    // stock mode cards. Never resolve an arbitrary remotely supplied asset path.
    static const char *allowed[]={
        "playlist_generic_01","playlist_standard","playlist_party","playlist_tdm","playlist_ffa",
        "playlist_domination","playlist_search_destroy","playlist_ctf","playlist_headquarters",
        "playlist_demolition","playlist_koth","playlist_kill_confirm","playlist_sharpshooter",
        "playlist_sticks_and_stones","playlist_one_chamber","playlist_gungame"
    };
    if(icon && strlen(icon)<64) for(int i=0;i<(int)(sizeof(allowed)/sizeof(allowed[0]));++i) if(strcmp(icon,allowed[i])==0) return allowed[i];
    if(strcmp(id,"tdm")==0) return "playlist_tdm";
    if(strcmp(id,"objective")==0) return "playlist_domination";
    if(strcmp(id,"party")==0) return "playlist_party";
    return "playlist_generic_01";
}
static int Ix_PlaylistNumber(const char *s)
{
    if(!s[0] || (s[0]=='0' && s[1])) return -1;
    int n=0;
    for(int i=0;s[i];++i) { if(i>=2 || s[i]<'0' || s[i]>'9') return -1; n=n*10+s[i]-'0'; }
    return n;
}
static void Ix_TakePlaylist(char **tok,int ntok,char *body,DWORD now)
{
    const bool version2=strcmp(tok[0],"playlist2")==0;
    if(ntok!=(version2 ? 5:4) || !ix_playlists.waiting || strcmp(tok[1],ix_playlists.nonce) || !Ix_PlaylistRevisionValid(tok[2]) ||
       (ix_playlists.wanted[0] && strcmp(tok[2],ix_playlists.wanted))) return;
    const int index=Ix_PlaylistNumber(tok[3]);
    const int count=version2 ? Ix_PlaylistNumber(tok[4]):4;
    if(count<1 || count>NETDIRECT_INDEX_MAX_PLAYLISTS || index<0 || index>=count) return;
    char *fields[4]={body,0,0,0};
    for(int i=1;i<4;++i) { char *end=strchr(fields[i-1],'\n'); if(!end) return; *end=0; fields[i]=end+1; }
    const char *icon=0;
    if(version2) { char *end=strchr(fields[3],'\n'); if(end) { *end=0; icon=end+1; } }
    const char *legacyIds[]={"tdm","ffa","objective","party"};
    if(!NetDirectIndex_ValidPlaylistId(fields[0]) || (!version2 && strcmp(fields[0],legacyIds[index])) ||
       !fields[1][0] || strlen(fields[1])>=64 || !Ix_PlaylistCsv(fields[2],256,24) || !Ix_PlaylistCsv(fields[3],1024,48)) return;
    for(const char *p=fields[1];*p;++p) if(*p<32 || *p>126) return;
    if(strcmp(tok[2],ix_playlists.pendingRevision)) {
        ix_playlists.mask=0; ix_playlists.pendingCount=count; ix_playlists.pendingVersion=version2 ? 2:1;
        Ix_Copy(ix_playlists.pendingRevision,17,tok[2]);
    } else if(ix_playlists.pendingCount!=count || ix_playlists.pendingVersion!=(version2 ? 2:1)) return;
    for(int i=0;i<count;++i) {
        if(i!=index && (ix_playlists.mask & (1u<<i)) && strcmp(ix_playlists.pending[i].id,fields[0])==0) return;
    }
    NetDirectIndexPlaylist row={};
    Ix_Copy(row.id,sizeof(row.id),fields[0]); Ix_Copy(row.name,sizeof(row.name),fields[1]);
    Ix_Copy(row.modes,sizeof(row.modes),fields[2]); Ix_Copy(row.maps,sizeof(row.maps),fields[3]);
    Ix_Copy(row.icon,sizeof(row.icon),Ix_PlaylistIcon(row.id,icon));
    if((ix_playlists.mask & (1u<<index)) && memcmp(&row,&ix_playlists.pending[index],sizeof(row))) return;
    ix_playlists.pending[index]=row;
    ix_playlists.mask |= 1u<<index;
    const unsigned int complete=count==32 ? ~0u:(1u<<count)-1u;
    if(ix_playlists.mask==complete) {
        memcpy(ix_playlists.rows,ix_playlists.pending,count*sizeof(row));
        ix_playlists.count=count;
        Ix_Copy(ix_playlists.revision,17,tok[2]); ix_playlists.answered=1; ix_playlists.waiting=0;
        ix_playlists.received=now; ix_playlists.tries=0;
    }
}

// UNC's precomputed 36x18 country-grid snapshot. One process-wide cache; no menu I/O.
static struct {
    unsigned char cells[648];
    unsigned int generation,addressGen;
    DWORD received,lastSend,lifetime;
    int located,available,answered,waiting,tries,snapshotAge,hasSent;
} ix_heatmap;

static void Ix_SendHeatmap(DWORD now)
{
    char packet[64];
    const int n=_snprintf(packet,sizeof(packet),IX_PREFIX "heatmap %s",Ix_Cookie());
    if (n>0 && n<(int)sizeof(packet)) Ix_SendIndexer(packet,n);
    ix_heatmap.lastSend=now;ix_heatmap.hasSent=1;
}

extern "C" int NetDirectIndex_Heatmap(unsigned char *cells,unsigned int *generation,int *located,int *age)
{
    const DWORD now=GetTickCount();
    Ix_Lock();
    if (ix_heatmap.addressGen!=(unsigned)ix_addrGen) {
        memset(&ix_heatmap,0,sizeof(ix_heatmap));
        ix_heatmap.addressGen=(unsigned)ix_addrGen;
    }
    if ((!ix_heatmap.answered || now-ix_heatmap.received>=ix_heatmap.lifetime) && ix_ip!=0 &&
        (!ix_heatmap.hasSent || now-ix_heatmap.lastSend>=(ix_heatmap.tries<3?3000u:60000u))) {
        ix_heatmap.waiting=1;
        if (ix_heatmap.tries<3) ++ix_heatmap.tries;
        Ix_SendHeatmap(now);
    }
    memcpy(cells,ix_heatmap.cells,648);
    *generation=ix_heatmap.generation;
    *located=ix_heatmap.located;
    *age=ix_heatmap.answered ? ix_heatmap.snapshotAge+(int)((now-ix_heatmap.received)/1000u) : -1;
    const int status=ix_heatmap.answered && ix_heatmap.available ? (*age>=900?2:1) : 0;
    Ix_Unlock();
    return status;
}

// Cookie authentication belongs to the current UDP source, not the saved server address.
extern "C" void NetDirectIndex_SocketChanged(void)
{
    Ix_Lock();
    ix_cookie[0]=ix_prevCookie[0]='\0';
    ix_heatmap.lastSend=0;ix_heatmap.waiting=0;ix_heatmap.tries=0;ix_heatmap.hasSent=0;
    Ix_Unlock();
}

static int Ix_HeatHex(char c)
{
    if (c>='0' && c<='9') return c-'0';
    if (c>='a' && c<='f') return c-'a'+10;
    if (c>='A' && c<='F') return c-'A'+10;
    return -1;
}

static bool Ix_HeatUInt(const char *s,unsigned int limit,unsigned int *value)
{
    if (!s || !*s) return false;
    unsigned int n=0;
    for (;*s;++s) {
        if (*s<'0' || *s>'9') return false;
        const unsigned int digit=(unsigned int)(*s-'0');
        if (n>limit/10 || (n==limit/10 && digit>limit%10)) return false;
        n=n*10+digit;
    }
    *value=n;
    return true;
}

// Called only under ix_lock, after authenticating the source IP and UDP port.
static void Ix_TakeHeatmap(char **tok,int ntok,const char *body,int bodyLength,DWORD now)
{
    unsigned int generation,interval,available,located;
    unsigned char cells[648];
    if (!ix_heatmap.waiting || ntok!=5 || bodyLength!=1296 || strlen(body)!=1296 ||
        !Ix_HeatUInt(tok[1],0xffffffffu,&generation) || !Ix_HeatUInt(tok[2],900,&interval) || interval!=900 ||
        !Ix_HeatUInt(tok[3],1,&available) || !Ix_HeatUInt(tok[4],1000000,&located)) return;
    for (int i=0;i<648;++i) {
        const int a=Ix_HeatHex(body[2*i]),b=Ix_HeatHex(body[2*i+1]);
        if (a<0 || b<0) return;
        cells[i]=(unsigned char)(16*a+b);
    }
    // Warmup/unavailable snapshots must not erase an older usable map.
    if (!generation || !available) return;
    const double delta=(double)time(0)-(double)generation; // Cast before subtraction; no ILP32 overflow.
    const int snapshotAge=delta<0?0:delta>86400?86400:(int)delta;
    const int remaining=900-snapshotAge;
    memcpy(ix_heatmap.cells,cells,648);
    ix_heatmap.generation=generation;ix_heatmap.located=(int)located;
    ix_heatmap.available=1;ix_heatmap.snapshotAge=snapshotAge;
    ix_heatmap.lifetime=(DWORD)(remaining<30?30:remaining)*1000u;
    ix_heatmap.answered=1;ix_heatmap.received=now;ix_heatmap.waiting=0;ix_heatmap.tries=0;
}

static int ix_pongCount;

static void Ix_SendList(DWORD now)
{
    char packet[160];
    char proto[16];
    char chk[16];
    int n;

    if (ix_list.protocol > 0) {
        _snprintf(proto, sizeof(proto) - 1, "%d", ix_list.protocol);
        _snprintf(chk, sizeof(chk) - 1, "%u", ix_list.netfieldchk);
        proto[sizeof(proto) - 1] = '\0';
        chk[sizeof(chk) - 1] = '\0';
    } else {
        strcpy(proto, "*");
        strcpy(chk, "*");
    }
    n = _snprintf(packet, sizeof(packet) - 1, IX_PREFIX "list %s %s %s %s %s %s", Ix_Cookie(), proto, chk,
                  ix_list.mode[0] != '\0' ? ix_list.mode : "*", Ix_Or(ix_uid, "-"), Ix_Or(ix_platform, "-"));
    packet[sizeof(packet) - 1] = '\0';
    Ix_SendIndexer(packet, n);
    ix_list.lastSend = now;
}

static void Ix_SendJoin(DWORD now)
{
    char packet[96];
    int n;

    n = _snprintf(packet, sizeof(packet) - 1, IX_PREFIX "join %s %s %s %s%s%s", Ix_Cookie(), ix_join.id,
                  ix_join.relay ? "relay" : "direct", Ix_Or(ix_uid, "-"), ix_join.pin[0] != '\0' ? " " : "", ix_join.pin);
    packet[sizeof(packet) - 1] = '\0';
    Ix_SendIndexer(packet, n);
    ix_join.lastSend = now;
}

static void Ix_SendModRequest(DWORD now)
{
    char packet[64];
    int n;

    n = _snprintf(packet, sizeof(packet) - 1, IX_PREFIX "mod %s %s%s%s", Ix_Cookie(), ix_mod.id,
                  ix_mod.pin[0] != '\0' ? " " : "", ix_mod.pin);
    packet[sizeof(packet) - 1] = '\0';
    Ix_SendIndexer(packet, n);
    ix_mod.lastSend = now;
}

static void Ix_SendCount(DWORD now)
{
    char packet[48];
    int n;

    n = _snprintf(packet, sizeof(packet) - 1, IX_PREFIX "count %s", Ix_Cookie());
    packet[sizeof(packet) - 1] = '\0';
    Ix_SendIndexer(packet, n);
    ix_count.lastSend = now;
}

extern "C" void NetDirectIndex_RequestCount(void)
{
    Ix_Lock();
    if (ix_count.state != NETDIRECT_INDEX_WAITING) {
        ix_count.state = NETDIRECT_INDEX_WAITING;
        ix_count.start = GetTickCount();
        ix_count.tries = 0;
        if (ix_ip != 0) {
            Ix_SendCount(ix_count.start);
            ix_count.tries = 1;
        }
    }
    Ix_Unlock();
}

extern "C" int NetDirectIndex_GetCount(int *online, int *lobbies)
{
    int answered;

    Ix_Lock();
    answered = ix_count.answered;
    *online = ix_count.online;
    *lobbies = ix_count.lobbies;
    Ix_Unlock();
    return answered;
}

extern "C" int NetDirectIndex_CountState(void)
{
    int state;

    Ix_Lock();
    state = ix_count.state;
    Ix_Unlock();
    return state;
}

extern "C" void NetDirectIndex_RequestList(int protocol, unsigned int netfieldchk, const char *mode)
{
    Ix_Lock();
    memset(&ix_list, 0, sizeof(ix_list));
    ix_list.state = NETDIRECT_INDEX_WAITING;
    ix_list.start = GetTickCount();
    ix_list.protocol = protocol;
    ix_list.netfieldchk = netfieldchk;
    Ix_Copy(ix_list.mode, (int)sizeof(ix_list.mode), mode);
    if (ix_ip != 0) {
        Ix_SendList(ix_list.start);
        ix_list.tries = 1;
    }
    Ix_Unlock();
}

extern "C" int NetDirectIndex_ListState(void)
{
    return ix_list.state;
}

extern "C" int NetDirectIndex_GetList(NetDirectIndexEntry *out, int max, int *total)
{
    int count;

    Ix_Lock();
    count = ix_list.count < max ? ix_list.count : max;
    memcpy(out, ix_list.entries, sizeof(NetDirectIndexEntry) * (size_t)count);
    if (total != 0) {
        *total = ix_list.total;
    }
    Ix_Unlock();
    return count;
}

extern "C" void NetDirectIndex_GetListError(char *out, int size)
{
    Ix_Lock();
    Ix_Copy(out, size, ix_list.error);
    Ix_Unlock();
}

extern "C" void NetDirectIndex_PingList(void)
{
    char packet[128];
    int n;
    int i;

    Ix_Lock();
#if UNC_CLIENT_TIMING
    ix_list.pingGen = ix_pingGeneration + 1u;
    ix_pingGeneration += IX_DIRECT_TRIES;
#else
    ix_list.pingGen = ++ix_pingGeneration;
#endif
    ix_list.pingSent = GetTickCount();
    for (i = 0; i < ix_list.count; ++i) {
        ix_list.entries[i].pingMs = -1;
        ix_list.entries[i].pingViaUnc = 0;
#if UNC_CLIENT_TIMING
        ix_list.direct[i] = IxDirectPing{};
#endif
        ix_list.routeStage[i] = IX_ROUTE_NONE;
        ix_list.routeIp[i] = 0;
        ix_list.routePort[i] = 0;
        if (ix_list.entries[i].ip == 0) {
            // A separate probe opens only an echo path, never a join or a public host address.
            n = _snprintf(packet, sizeof(packet) - 1, IX_PREFIX "probe %s %u:%d %s",
                          Ix_Cookie(), ix_list.pingGen, i, ix_list.entries[i].id);
            packet[sizeof(packet) - 1] = '\0';
            ix_list.routeStage[i] = IX_ROUTE_PROBE;
            if (n > 0 && n < (int)sizeof(packet)) Ix_SendIndexer(packet, n);
            continue;
        }
        n = _snprintf(packet, sizeof(packet) - 1, IX_PREFIX "ping %u:%d", ix_list.pingGen, i);
        packet[sizeof(packet) - 1] = '\0';
        Ix_Send(ix_list.entries[i].ip, ix_list.entries[i].port, packet, n);
    }
    Ix_Unlock();
}

// A PIN as the indexer takes it: 4 digits, or "" (none).
static void Ix_CopyPin(char *out, int size, const char *pin)
{
    int i;

    out[0] = '\0';
    for (i = 0; pin != 0 && pin[i] >= '0' && pin[i] <= '9'; ++i) {
    }
    if (pin != 0 && i == 4 && pin[4] == '\0') {
        Ix_Copy(out, size, pin);
    }
}

extern "C" void NetDirectIndex_RequestJoin(const char *id, int relay, const char *pin)
{
    Ix_Lock();
    memset(&ix_join, 0, sizeof(ix_join));
    ix_join.state = NETDIRECT_INDEX_WAITING;
    ix_join.start = GetTickCount();
    Ix_Copy(ix_join.id, (int)sizeof(ix_join.id), id);
    ix_join.relay = relay;
    Ix_CopyPin(ix_join.pin, (int)sizeof(ix_join.pin), pin);
    if (ix_ip != 0) {
        Ix_SendJoin(ix_join.start);
        ix_join.tries = 1;
    }
    Ix_Unlock();
}

extern "C" int NetDirectIndex_JoinState(void)
{
    return ix_join.state;
}

extern "C" void NetDirectIndex_GetJoin(unsigned int *ip, unsigned short *port, int *lobby, int *relay)
{
    Ix_Lock();
    *ip = ix_join.ip;
    *port = ix_join.port;
    *lobby = ix_join.lobby;
    *relay = ix_join.gotRelay;
    Ix_Unlock();
}

extern "C" int NetDirectIndex_GetJoinMatchmaking(char *id, int idSize, char *revision, int revisionSize)
{
    Ix_Lock();
    const int present = ix_join.state == NETDIRECT_INDEX_DONE && ix_join.matchmakingMetadata;
    Ix_Copy(id,idSize,present ? ix_join.matchmaking : "");
    Ix_Copy(revision,revisionSize,present ? ix_join.matchmakingRevision : "");
    Ix_Unlock();
    return present;
}

extern "C" int NetDirectIndex_GetJoinModded(void)
{
    Ix_Lock();
    const int result = ix_join.state == NETDIRECT_INDEX_DONE && ix_join.modsMetadata ? ix_join.modded : -1;
    Ix_Unlock();
    return result;
}

extern "C" void NetDirectIndex_GetJoinError(char *code, int codeSize, char *out, int size)
{
    Ix_Lock();
    Ix_Copy(code, codeSize, ix_join.code);
    Ix_Copy(out, size, ix_join.error);
    Ix_Unlock();
}

extern "C" void NetDirectIndex_RequestMod(const char *id, const char *pin)
{
    Ix_Lock();
    memset(&ix_mod, 0, sizeof(ix_mod));
    ix_mod.state = NETDIRECT_INDEX_WAITING;
    ix_mod.start = GetTickCount();
    Ix_Copy(ix_mod.id, (int)sizeof(ix_mod.id), id);
    Ix_CopyPin(ix_mod.pin, (int)sizeof(ix_mod.pin), pin);
    if (ix_ip != 0) {
        Ix_SendModRequest(ix_mod.start);
        ix_mod.tries = 1;
    }
    Ix_Unlock();
}

extern "C" int NetDirectIndex_ModState(void)
{
    return ix_mod.state;
}

extern "C" void NetDirectIndex_GetMod(char *mod, int modSize, char *hash, int hashSize, char *url, int urlSize, char *lines,
                                      int linesSize)
{
    Ix_Lock();
    Ix_Copy(mod, modSize, ix_mod.mod);
    Ix_Copy(hash, hashSize, ix_mod.hash);
    Ix_Copy(url, urlSize, ix_mod.url);
    Ix_Copy(lines, linesSize, ix_mod.lines);
    Ix_Unlock();
}

extern "C" void NetDirectIndex_GetModError(char *code, int codeSize, char *out, int size)
{
    Ix_Lock();
    Ix_Copy(code, codeSize, ix_mod.code);
    Ix_Copy(out, size, ix_mod.error);
    Ix_Unlock();
}

static void Ix_FailRequest(int *state, char *error, int size, const char *why)
{
    *state = NETDIRECT_INDEX_FAILED;
    Ix_Copy(error, size, why);
}

extern "C" void NetDirectIndex_ClientFrame(void)
{
    DWORD now = GetTickCount();
    char why[96];

    Ix_Lock();
#if UNC_CLIENT_TIMING
    // The receive thread may have started a new probe while we waited.
    now = GetTickCount();
#endif
    if (ix_list.state == NETDIRECT_INDEX_WAITING) {
        if (ix_ip == 0 && ix_addrError[0] != '\0') {
            Ix_FailRequest(&ix_list.state, ix_list.error, (int)sizeof(ix_list.error), ix_addrError);
        } else if (now - ix_list.start >= IX_LIST_TIMEOUT_MS) {
            if (ix_list.pagesSeen != 0) {
                ix_list.state = NETDIRECT_INDEX_DONE;   // some pages lost: show what came
            } else {
                _snprintf(why, sizeof(why) - 1, "no answer from the indexer at %s", ix_addrText);
                why[sizeof(why) - 1] = '\0';
                Ix_FailRequest(&ix_list.state, ix_list.error, (int)sizeof(ix_list.error),
                               ix_ip == 0 ? "the indexer address is still resolving" : why);
            }
        } else if (ix_ip != 0 && ix_list.pagesSeen == 0 && ix_list.tries < IX_REQUEST_TRIES &&
                   (ix_list.tries == 0 || now - ix_list.lastSend >= IX_REQUEST_RETRY_MS)) {
            Ix_SendList(now);
            ++ix_list.tries;
        }
    }
    if (ix_join.state == NETDIRECT_INDEX_WAITING) {
        if (ix_ip == 0 && ix_addrError[0] != '\0') {
            Ix_FailRequest(&ix_join.state, ix_join.error, (int)sizeof(ix_join.error), ix_addrError);
        } else if (now - ix_join.start >= IX_JOIN_TIMEOUT_MS) {
            _snprintf(why, sizeof(why) - 1, "no answer from the indexer at %s", ix_addrText);
            why[sizeof(why) - 1] = '\0';
            Ix_FailRequest(&ix_join.state, ix_join.error, (int)sizeof(ix_join.error), why);
        } else if (ix_ip != 0 && ix_join.tries < IX_REQUEST_TRIES + 1 &&
                   (ix_join.tries == 0 || now - ix_join.lastSend >= IX_REQUEST_RETRY_MS)) {
            Ix_SendJoin(now);
            ++ix_join.tries;
        }
    }
    if (ix_mod.state == NETDIRECT_INDEX_WAITING) {
        if (ix_ip == 0 && ix_addrError[0] != '\0') {
            Ix_FailRequest(&ix_mod.state, ix_mod.error, (int)sizeof(ix_mod.error), ix_addrError);
        } else if (now - ix_mod.start >= IX_LIST_TIMEOUT_MS) {
            _snprintf(why, sizeof(why) - 1, "no answer from the indexer at %s", ix_addrText);
            why[sizeof(why) - 1] = '\0';
            Ix_FailRequest(&ix_mod.state, ix_mod.error, (int)sizeof(ix_mod.error), why);
        } else if (ix_ip != 0 && ix_mod.tries < IX_REQUEST_TRIES &&
                   (ix_mod.tries == 0 || now - ix_mod.lastSend >= IX_REQUEST_RETRY_MS)) {
            Ix_SendModRequest(now);
            ++ix_mod.tries;
        }
    }
#if UNC_CLIENT_TIMING
    // The first send fixes the direct deadline. Retries only move the next resend time.
    for (int i = 0; i < ix_list.count; ++i) {
        if (ix_list.routeStage[i] != IX_ROUTE_DIRECT) continue;
        IxDirectPing &p = ix_list.direct[i];
        if (now - ix_list.pingSent >= IX_PING_WINDOW_MS) {
            ix_list.routeStage[i] = IX_ROUTE_DONE;
            continue;
        }
        if (now - p.sent[0] >= IX_ROUTE_DIRECT_MS) {
            if (p.echoReady) {
                Ix_SendRoutePing(i, now);
                continue;
            }
            // Recover a lost probeready once, using the original directory token.
            char packet[96];
            ix_list.routeStage[i] = IX_ROUTE_PROBE;
            int n = _snprintf(packet, sizeof(packet) - 1, IX_PREFIX "probe %s %u:%d %s", Ix_Cookie(),
                          ix_list.pingGen, i, ix_list.entries[i].id);
            packet[sizeof(packet) - 1] = '\0';
            if (n > 0 && n < (int)sizeof(packet)) Ix_SendIndexer(packet, n);
            continue;
        }
        if (p.attempts && now - p.sent[p.attempts - 1] >= IX_DIRECT_RETRY_MS) Ix_SendDirectPing(i, now);
    }
#else
    // A hidden host that answered routeaddr: repeat the ping while its router opens the way, so a
    // first packet lost in the setup does not cost the browser's number. When the direct way never
    // answers (a symmetric router), ask the relay again: the browser then shows the relay's RTT
    // instead of nothing, and an indexer that predates routeaddr never takes this path at all.
    for (int i = 0; i < ix_list.count; ++i) {
        char packet[96];
        int n;
        if (ix_list.routeStage[i] != IX_ROUTE_DIRECT) continue;
        if (ix_list.entries[i].pingMs >= 0) {
            ix_list.routeStage[i] = IX_ROUTE_DONE;
            continue;
        }
        if (now - ix_list.routeSent[i] >= IX_ROUTE_DIRECT_MS) {
            ix_list.routeStage[i] = IX_ROUTE_PROBE;
            ix_list.routeSent[i] = now;
            n = _snprintf(packet, sizeof(packet) - 1, IX_PREFIX "probe %s %u:%d %s", Ix_Cookie(),
                          ix_list.pingGen, i, ix_list.entries[i].id);
            packet[sizeof(packet) - 1] = '\0';
            if (n > 0 && n < (int)sizeof(packet)) Ix_SendIndexer(packet, n);
            continue;
        }
        if (now - ix_list.routeSent[i] < 400u) continue;
        ix_list.routeSent[i] = now;
        n = _snprintf(packet, sizeof(packet) - 1, IX_PREFIX "ping %u:%d", ix_list.pingGen, i);
        packet[sizeof(packet) - 1] = '\0';
        if (n > 0 && n < (int)sizeof(packet)) Ix_Send(ix_list.routeIp[i], ix_list.routePort[i], packet, n);
    }
#endif
    if (ix_count.state == NETDIRECT_INDEX_WAITING) {
        // An indexer that predates `count` never answers: the menus then show no number.
        if ((ix_ip == 0 && ix_addrError[0] != '\0') || now - ix_count.start >= IX_LIST_TIMEOUT_MS) {
            ix_count.state = NETDIRECT_INDEX_FAILED;
        } else if (ix_ip != 0 && ix_count.tries < IX_REQUEST_TRIES &&
                   (ix_count.tries == 0 || now - ix_count.lastSend >= IX_REQUEST_RETRY_MS)) {
            Ix_SendCount(now);
            ++ix_count.tries;
        }
    }
    Ix_Unlock();
}

// ---------------------------------------------------------------------------
// Identity, presence, admin kicks
// ---------------------------------------------------------------------------
extern "C" void NetDirectIndex_SetIdentity(const char *uid, const char *platform, const char *name)
{
    char word[36];
    char *p;

    Ix_Lock();
    Ix_Word(word, (int)sizeof(word), uid);
    Ix_Copy(ix_uid, (int)sizeof(ix_uid), word);
    Ix_Word(word, (int)sizeof(ix_platform), platform);
    for (p = word; *p != '\0'; ++p) {
        if (*p >= 'A' && *p <= 'Z') {
            *p = (char)(*p - 'A' + 'a');
        }
    }
    Ix_Copy(ix_platform, (int)sizeof(ix_platform), word);
    Ix_Printable(ix_name, (int)sizeof(ix_name), name);
    Ix_Unlock();
}

extern "C" void NetDirectIndex_MakeUid(char *out, int size)
{
    // splitmix64 over what differs between installs and runs: the clock, the ticks since boot and
    // two addresses (ASLR). Only an id for bans and counts, not a secret.
    unsigned long long x = (unsigned long long)time(0) * 0x9E3779B97F4A7C15ull;
    void *heap = malloc(16);

    x ^= (unsigned long long)GetTickCount() << 21;
    x ^= (unsigned long long)(size_t)&x << 7;
    x ^= (unsigned long long)(size_t)heap << 29;
    free(heap);
    x += 0x9E3779B97F4A7C15ull;
    x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9ull;
    x = (x ^ (x >> 27)) * 0x94D049BB133111EBull;
    x ^= x >> 31;
    _snprintf(out, (size_t)size - 1, "%08x%08x", (unsigned int)(x >> 32), (unsigned int)x);
    out[size - 1] = '\0';
}

// Under ix_lock, with the address resolved.
static void Ix_SendHello(DWORD now)
{
    char packet[192];
    int n;

    n = _snprintf(packet, sizeof(packet) - 1, IX_PREFIX "hello %s %s %s %s %s %s\n%s", Ix_Cookie(), Ix_Or(ix_uid, "-"),
                  Ix_Or(ix_platform, "-"), Ix_Or(ix_presence.mode, "-"), Ix_Or(ix_presence.state, "menu"),
                  Ix_Or(ix_presence.server, "-"), ix_name);
    if (n < 0) {
        n = (int)sizeof(packet) - 1;
    }
    packet[sizeof(packet) - 1] = '\0';
    Ix_SendIndexer(packet, n);
    _snprintf(ix_presence.sent, sizeof(ix_presence.sent) - 1, "%s %s", ix_presence.state, ix_presence.server);
    ix_presence.sent[sizeof(ix_presence.sent) - 1] = '\0';
    ix_presence.lastSend = now;
}

extern "C" void NetDirectIndex_PresenceFrame(int enabled, const char *mode, const char *state, const char *server)
{
    DWORD now = GetTickCount();
    char current[24];

    Ix_Lock();
    ix_presence.enabled = enabled;
    if (!enabled || ix_ip == 0) {
        Ix_Unlock();
        return;
    }
    Ix_Word(ix_presence.mode, (int)sizeof(ix_presence.mode), mode);
    Ix_Word(ix_presence.state, (int)sizeof(ix_presence.state), state);
    Ix_Word(ix_presence.server, (int)sizeof(ix_presence.server), server);
    _snprintf(current, sizeof(current) - 1, "%s %s", ix_presence.state, ix_presence.server);
    current[sizeof(current) - 1] = '\0';
    if (ix_presence.lastSend == 0 || now - ix_presence.lastSend >= IX_PRESENCE_MS ||
        (strcmp(current, ix_presence.sent) != 0 && now - ix_presence.lastSend >= IX_PRESENCE_CHANGE_MS)) {
        Ix_SendHello(now);
    }
    Ix_Unlock();
}

// Under ix_lock: drop ip:port (network order) for seconds (at most a day).
static void Ix_Block(unsigned int ip, unsigned short port, int seconds)
{
    DWORD now = GetTickCount();
    int slot = -1;
    int i;

    if (seconds > 86400) {
        seconds = 86400;
    }
    for (i = 0; i < IX_BLOCKS; ++i) {
        if (ix_blocks[i].ip == ip && ix_blocks[i].port == port) {
            slot = i;
            break;
        }
        if (slot < 0 && (ix_blocks[i].ip == 0 || (int)(ix_blocks[i].until - now) <= 0)) {
            slot = i;
        }
    }
    if (slot < 0) {
        slot = 0;   // full: the oldest slot goes
    }
    ix_blocks[slot].ip = ip;
    ix_blocks[slot].port = port;
    ix_blocks[slot].until = now + (DWORD)seconds * 1000u;
    InterlockedExchange(&ix_blocksUsed, 1);
}

extern "C" int NetDirectIndex_IsBlocked(unsigned int ip, unsigned short port)
{
    DWORD now;
    int hit = 0;
    int i;

    if (ix_blocksUsed == 0) {
        return 0;
    }
    now = GetTickCount();
    Ix_Lock();
    for (i = 0; i < IX_BLOCKS && !hit; ++i) {
        hit = ix_blocks[i].ip == ip && (ix_blocks[i].port == 0 || ix_blocks[i].port == port) &&
              (int)(ix_blocks[i].until - now) > 0;
    }
    Ix_Unlock();
    return hit;
}

extern "C" void NetDirectIndex_GetNotice(char *out, int size)
{
    Ix_Lock();
    Ix_Copy(out, size, ix_notice);
    Ix_Unlock();
}

// Under ix_lock, listed: the players besides the host, signed like the heartbeat.
static void Ix_SendRoster(DWORD now)
{
    char packet[IX_PACKET];
    int n;

    n = _snprintf(packet, sizeof(packet) - 1, IX_PREFIX "roster %s %d\n%s", Ix_Cookie(), ++ix_host.seq, ix_host.roster);
    if (n < 0) {
        n = (int)sizeof(packet) - 1;
    }
    packet[sizeof(packet) - 1] = '\0';
    Ix_SendIndexer(packet, n);
    Ix_Copy(ix_host.rosterSent, (int)sizeof(ix_host.rosterSent), ix_host.roster);
    ix_host.rosterLast = now;
}

extern "C" void NetDirectIndex_HostRoster(const char *roster)
{
    DWORD now = GetTickCount();

    Ix_Lock();
    if (!ix_host.publishing || !ix_host.registered || ix_host.stopped || ix_ip == 0) {
        Ix_Unlock();
        return;
    }
    Ix_Copy(ix_host.roster, (int)sizeof(ix_host.roster), roster);
    if (ix_host.rosterLast == 0 || now - ix_host.rosterLast >= IX_PRESENCE_MS ||
        (strcmp(ix_host.roster, ix_host.rosterSent) != 0 && now - ix_host.rosterLast >= IX_PRESENCE_CHANGE_MS)) {
        Ix_SendRoster(now);
    }
    Ix_Unlock();
}

// Under ix_lock, listed: this lobby's mod files and download link, signed like the heartbeat.
static void Ix_SendMod(DWORD now)
{
    char packet[IX_PACKET];
    int n;

    n = _snprintf(packet, sizeof(packet) - 1, IX_PREFIX "modfiles %s %d\n%s", Ix_Cookie(), ++ix_host.seq, ix_host.mod);
    packet[sizeof(packet) - 1] = '\0';
    if (n > 0 && n < (int)sizeof(packet) - 1) {
        Ix_SendIndexer(packet, n);
    }
    Ix_Copy(ix_host.modSent, (int)sizeof(ix_host.modSent), ix_host.mod);
    ix_host.modLast = now;
}

extern "C" int NetDirectIndex_HostMod(const char *url, const char *lines)
{
    char body[IX_PACKET];
    DWORD now = GetTickCount();
    int n;

    n = _snprintf(body, sizeof(body) - 1, "%s\n%s", url[0] != '\0' ? url : "-", lines);
    if (n < 0 || n > IX_PACKET - 100) {
        return 0;   // the indexer's answer to a player carries it with a longer first line, in one datagram
    }
    body[n] = '\0';
    Ix_Lock();
    if (!ix_host.publishing || !ix_host.registered || ix_host.stopped || ix_ip == 0 || lines[0] == '\0') {
        Ix_Unlock();
        return 1;
    }
    Ix_Copy(ix_host.mod, (int)sizeof(ix_host.mod), body);
    if (ix_host.modLast == 0 || now - ix_host.modLast >= IX_PRESENCE_MS ||
        (strcmp(ix_host.mod, ix_host.modSent) != 0 && now - ix_host.modLast >= IX_PRESENCE_CHANGE_MS)) {
        Ix_SendMod(now);
    }
    Ix_Unlock();
    return 1;
}

// ---------------------------------------------------------------------------
// Recv hook
// ---------------------------------------------------------------------------

// "a.b.c.d:port" -> 1 and the address (network order ip, host order port).
static int Ix_ParseAddr(const char *text, unsigned int *ip, unsigned short *port)
{
    char host[32];
    const char *colon = strchr(text, ':');
    int p;

    if (colon == 0 || colon - text >= (int)sizeof(host)) {
        return 0;
    }
    memcpy(host, text, (size_t)(colon - text));
    host[colon - text] = '\0';
    p = atoi(colon + 1);
    if (p <= 0 || p > 65535 || !Ix_ParseIPv4(host, ip)) {
        return 0;
    }
    *port = (unsigned short)p;
    return 1;
}

// One "servers" page: "<id> <ip:port|-> <info>" lines.
static void Ix_TakePage(int page, int pages, int total, char *body)
{
    char *line;
    char *next;
    char *sp1;
    char *sp2;
    NetDirectIndexEntry *e;

    if (page < 1 || page > 32 || pages < 1 || pages > 32 || (ix_list.pagesSeen & (1u << (page - 1))) != 0) {
        return;
    }
    ix_list.pagesSeen |= 1u << (page - 1);
    ix_list.pages = pages;
    ix_list.total = total;
    for (line = body; line != 0 && *line != '\0'; line = next) {
        next = strchr(line, '\n');
        if (next != 0) {
            *next++ = '\0';
        }
        sp1 = strchr(line, ' ');
        sp2 = sp1 != 0 ? strchr(sp1 + 1, ' ') : 0;
        if (sp2 == 0 || ix_list.count >= NETDIRECT_INDEX_MAX_ENTRIES || sp1 - line >= 8) {
            continue;
        }
        *sp1 = '\0';
        *sp2 = '\0';
        e = &ix_list.entries[ix_list.count];
        memset(e, 0, sizeof(*e));
        Ix_Copy(e->id, (int)sizeof(e->id), line);
        if (strcmp(sp1 + 1, "-") == 0 || !Ix_ParseAddr(sp1 + 1, &e->ip, &e->port)) {
            e->ip = 0;
            e->port = 0;
        }
        e->pingMs = -1;
        Ix_Copy(e->info, (int)sizeof(e->info), sp2 + 1);
        ++ix_list.count;
    }
    if (ix_list.state == NETDIRECT_INDEX_WAITING && ix_list.pagesSeen == (pages >= 32 ? 0xffffffffu : (1u << pages) - 1)) {
        ix_list.state = NETDIRECT_INDEX_DONE;
    }
}

static void Ix_TakeError(const char *code, const char *text)
{
    char why[96];
    bool pinErr;

    _snprintf(why, sizeof(why) - 1, "%s", text[0] != '\0' ? text : code);
    why[sizeof(why) - 1] = '\0';
    // A private lobby's door (locked / badpin / pinlock) answers a mod or a join request.
    pinErr = strcmp(code, "locked") == 0 || strcmp(code, "badpin") == 0 || strcmp(code, "pinlock") == 0;
    if (ix_mod.state == NETDIRECT_INDEX_WAITING && (strcmp(code, "noserver") == 0 || strcmp(code, "rate") == 0 || pinErr)) {
        Ix_FailRequest(&ix_mod.state, ix_mod.error, (int)sizeof(ix_mod.error), why);
        Ix_Copy(ix_mod.code, (int)sizeof(ix_mod.code), code);
        return;
    }
    if (strcmp(code, "noserver") == 0 || strcmp(code, "rate") == 0 || strcmp(code, "norelay") == 0 || pinErr) {
        if (ix_join.state == NETDIRECT_INDEX_WAITING) {
            Ix_FailRequest(&ix_join.state, ix_join.error, (int)sizeof(ix_join.error), why);
            Ix_Copy(ix_join.code, (int)sizeof(ix_join.code), code);
        } else if (ix_list.state == NETDIRECT_INDEX_WAITING && !pinErr) {
            Ix_FailRequest(&ix_list.state, ix_list.error, (int)sizeof(ix_list.error), why);
        }
        return;
    }
    if (ix_host.publishing && strcmp(ix_host.error, why) != 0) {
        Ix_Copy(ix_host.error, (int)sizeof(ix_host.error), why);
        Ix_PushEvent(NETDIRECT_INDEX_EV_ERROR, 0, 0, 0);
    }
    if (ix_host.publishing && (strcmp(code, "banned") == 0 || strcmp(code, "full") == 0 || strcmp(code, "killed") == 0)) {
        // Not listed: ask again only now and then (a ban can expire, a full index empty).
        ix_host.registered = 0;
        ix_host.retryMs = IX_REFUSED_RETRY_MS;
    }
    if (strcmp(code, "banned") == 0) {
        if (ix_list.state == NETDIRECT_INDEX_WAITING) {
            Ix_FailRequest(&ix_list.state, ix_list.error, (int)sizeof(ix_list.error), why);
        }
        if (ix_join.state == NETDIRECT_INDEX_WAITING) {
            Ix_FailRequest(&ix_join.state, ix_join.error, (int)sizeof(ix_join.error), why);
            Ix_Copy(ix_join.code, (int)sizeof(ix_join.code), code);
        }
    }
}

static bool Ix_ParsePingToken(const char *token,unsigned int *generation,int *index)
{
    if (!token) return false;
    unsigned int values[2]={};
    for (int part=0;part<2;++part) {
        unsigned int n=0;int digits=0;
        while (*token>='0' && *token<='9') {
            const unsigned int d=(unsigned int)(*token++-'0');
            if (++digits>10 || n>429496729u || (n==429496729u && d>5u)) return false;
            n=n*10+d;
        }
        if (!digits || (part==0 ? *token++!=':' : *token!='\0')) return false;
        values[part]=n;
    }
    if (values[1]>=NETDIRECT_INDEX_MAX_ENTRIES) return false;
    *generation=values[0];*index=(int)values[1];return true;
}

extern "C" int NetDirectIndex_TakePacket(unsigned int ip, unsigned short port, const unsigned char *data, int len)
{
    char text[IX_PACKET + 1];
    char *body;
    char *tok[8];
    int ntok = 0;
    char *p;
    char reply[128];
    int n;
    int second;
    bool fromIndexer;
    unsigned int punchIp = 0;
    unsigned short punchPort = 0;
    int punchRelay = 0;
    DWORD now = GetTickCount();

    if (len < IX_PREFIX_LEN || memcmp(data, IX_PREFIX, IX_PREFIX_LEN) != 0) {
        return 0;
    }
    if (len > IX_PACKET) {
        return 1;
    }
    memcpy(text, data + IX_PREFIX_LEN, (size_t)(len - IX_PREFIX_LEN));
    text[len - IX_PREFIX_LEN] = '\0';
    body = strchr(text, '\n');
    int bodyLength=0;
    if (body != 0) {
        *body++ = '\0';
        bodyLength=len-IX_PREFIX_LEN-(int)(body-text);
    } else {
        body = text + strlen(text);
    }
    for (p = text; *p != '\0' && ntok < 8;) {
        tok[ntok++] = p;
        if (ntok == 8) {
            break;   // the last token keeps the rest of the line
        }
        p = strchr(p, ' ');
        if (p == 0) {
            break;
        }
        *p++ = '\0';
    }
    if (ntok == 0) {
        return 1;
    }

    Ix_Lock();
#if UNC_CLIENT_TIMING
    // Compare replies with timestamps from the current locked generation.
    now = GetTickCount();
#endif
    fromIndexer = ix_ip != 0 && ip == ix_ip && ntohs(port) == ix_port;
    if (!fromIndexer) {
        // Browser pings to a published host, and their answers.
        if (strcmp(tok[0], "ping") == 0 && ntok >= 2 && ix_host.publishing) {
            second = (int)(now / 1000u);
            if (second != ix_pongSecond) {
                ix_pongSecond = second;
                ix_pongCount = 0;
            }
            if (++ix_pongCount <= IX_PONGS_PER_SECOND && strlen(tok[1]) < 24) {
                n = _snprintf(reply, sizeof(reply) - 1, IX_PREFIX "pong %s", tok[1]);
                reply[sizeof(reply) - 1] = '\0';
                Ix_Send(ip, ntohs(port), reply, n);
            }
        } else if (strcmp(tok[0], "pong") == 0 && ntok == 2) {
            unsigned int gen=0;int index=-1;
            const bool parsed=Ix_ParsePingToken(tok[1],&gen,&index);
#if UNC_CLIENT_TIMING
            const unsigned int attempt = gen - ix_list.pingGen;
            const bool known = parsed && index >= 0 && index < ix_list.count &&
                now - ix_list.pingSent < IX_PING_WINDOW_MS;
            const bool routed = known && ix_list.routeStage[index] == IX_ROUTE_DIRECT &&
                attempt < ix_list.direct[index].attempts &&
                now - ix_list.direct[index].sent[0] < IX_ROUTE_DIRECT_MS &&
                ix_list.routeIp[index] == ip && ix_list.routePort[index] == ntohs(port);
            const bool listed = known && gen == ix_list.pingGen && ix_list.routeStage[index] == IX_ROUTE_NONE &&
                ix_list.entries[index].ip == ip && ix_list.entries[index].port == ntohs(port);
            if (routed) {
                ix_list.entries[index].pingMs = (int)(now - ix_list.direct[index].sent[attempt]);
                ix_list.entries[index].pingViaUnc = 0;
                ix_list.routeStage[index] = IX_ROUTE_DONE;
            } else if (listed && ix_list.entries[index].pingMs < 0) {
                ix_list.entries[index].pingMs = (int)(now - ix_list.pingSent);
            }
#else
            const bool known = parsed && gen == ix_list.pingGen && index >= 0 && index < ix_list.count;
            const bool routed = known && ix_list.routeStage[index] == IX_ROUTE_DIRECT &&
                ix_list.routeIp[index] == ip && ix_list.routePort[index] == ntohs(port);
            const bool listed = known && ix_list.routeStage[index] != IX_ROUTE_DIRECT &&
                ix_list.entries[index].ip == ip && ix_list.entries[index].port == ntohs(port);
            if (routed && now-ix_list.routeSent[index]<4000u) {
                // The host's own echo on the way a join uses: the game's round trip, not the relay's.
                ix_list.entries[index].pingMs = (int)(now - ix_list.routeSent[index]);
                ix_list.entries[index].pingViaUnc = 0;
                ix_list.routeStage[index] = IX_ROUTE_DONE;
            } else if (listed && now-ix_list.pingSent<4000u && ix_list.entries[index].pingMs < 0) {
                ix_list.entries[index].pingMs = (int)(now - ix_list.pingSent);
            }
#endif
        }
        Ix_Unlock();
        return 1;
    }

    if ((strcmp(tok[0], "probeready") == 0 || strcmp(tok[0], "routepong") == 0) && ntok == 3) {
        unsigned int gen=0;int index=-1;
        const bool valid=Ix_ParsePingToken(tok[1],&gen,&index);
#if UNC_CLIENT_TIMING
        if (valid && gen == ix_list.pingGen && index >= 0 && index < ix_list.count &&
            ix_list.entries[index].ip == 0 && strcmp(ix_list.entries[index].id, tok[2]) == 0 &&
            now - ix_list.pingSent < IX_PING_WINDOW_MS) {
            if (strcmp(tok[0], "probeready") == 0) {
                if (ix_list.routeStage[index] == IX_ROUTE_DIRECT) ix_list.direct[index].echoReady = true;
                else if (ix_list.routeStage[index] == IX_ROUTE_PROBE) Ix_SendRoutePing(index, now);
#else
        if (valid && gen == ix_list.pingGen && index >= 0 && index < ix_list.count &&
            ix_list.entries[index].ip == 0 && strcmp(ix_list.entries[index].id, tok[2]) == 0 &&
            now - ix_list.pingSent < 4000) {
            if (strcmp(tok[0], "probeready") == 0 && ix_list.routeStage[index] == IX_ROUTE_PROBE) {
                // Start timing AFTER NAT setup; this measures the full echo route, not setup time.
                ix_list.routeSent[index] = now;
                ix_list.routeStage[index] = IX_ROUTE_SENT;
                n = _snprintf(reply, sizeof(reply) - 1, IX_PREFIX "routeping %s %s %s",
                              Ix_Cookie(), tok[1], tok[2]);
                reply[sizeof(reply) - 1] = '\0';
                if (n > 0 && n < (int)sizeof(reply)) Ix_SendIndexer(reply, n);
#endif
            } else if (strcmp(tok[0], "routepong") == 0 && ix_list.routeStage[index] == IX_ROUTE_SENT) {
                ix_list.entries[index].pingMs = (int)(now - ix_list.routeSent[index]);
                ix_list.entries[index].pingViaUnc = 1;
                ix_list.routeStage[index] = IX_ROUTE_DONE;
            }
        }
    } else if (strcmp(tok[0], "routeaddr") == 0 && ntok >= 4) {
        // A host that hides its address answered the probe: the indexer had the host punch this
        // player, and the host's own endpoint comes back here for the browser's direct ping. The
        // endpoint is kept apart from the listed entry (which still shows no address), and the
        // measured number is the one the match reports.
        unsigned int gen=0;
        int index=-1;
        unsigned int directIp=0;
        unsigned short directPort=0;
        if (Ix_ParsePingToken(tok[1],&gen,&index) && gen == ix_list.pingGen && index >= 0 &&
            index < ix_list.count && ix_list.entries[index].ip == 0 &&
#if UNC_CLIENT_TIMING
            ix_list.routeStage[index] == IX_ROUTE_PROBE && !ix_list.direct[index].attempts &&
            now - ix_list.pingSent < IX_PING_WINDOW_MS &&
#endif
            strcmp(ix_list.entries[index].id, tok[2]) == 0 && Ix_ParseAddr(tok[3], &directIp, &directPort)) {
            ix_list.routeIp[index] = directIp;
            ix_list.routePort[index] = directPort;
            ix_list.routeStage[index] = IX_ROUTE_DIRECT;
#if UNC_CLIENT_TIMING
            Ix_SendDirectPing(index, now);
#else
            ix_list.routeSent[index] = now;
            n = _snprintf(reply, sizeof(reply) - 1, IX_PREFIX "ping %u:%d", ix_list.pingGen, index);
            reply[sizeof(reply) - 1] = '\0';
            if (n > 0 && n < (int)sizeof(reply)) Ix_Send(directIp, directPort, reply, n);
#endif
        }
    } else if (strcmp(tok[0], "cookie") == 0 && ntok >= 2 && strlen(tok[1]) < sizeof(ix_cookie)) {
        // The address is proven with this; whatever waited for it goes again now.
        if (strcmp(ix_cookie, tok[1]) != 0) {
            Ix_Copy(ix_prevCookie, (int)sizeof(ix_prevCookie), ix_cookie);
            Ix_Copy(ix_cookie, (int)sizeof(ix_cookie), tok[1]);
        }
        if (ix_host.publishing) {
            Ix_SendHeartbeat(now);
        }
        if (ix_list.state == NETDIRECT_INDEX_WAITING && ix_list.pagesSeen == 0) {
            Ix_SendList(now);
        }
        if (ix_join.state == NETDIRECT_INDEX_WAITING) {
            Ix_SendJoin(now);
        }
        if (ix_count.state == NETDIRECT_INDEX_WAITING) {
            Ix_SendCount(now);
        }
        if (ix_heatmap.waiting && ix_heatmap.tries <= 3) Ix_SendHeatmap(now);
        if (ix_playlists.waiting && ix_playlists.tries <= 4) Ix_SendPlaylists(now);
        if (ix_mod.state == NETDIRECT_INDEX_WAITING) {
            Ix_SendModRequest(now);
        }
        if (ix_heatmap.waiting && ix_heatmap.tries<=3) Ix_SendHeatmap(now);
        if (ix_presence.enabled && ix_presence.lastSend != 0) {
            Ix_SendHello(now);
        }
    } else if (strcmp(tok[0], "ok") == 0 && ntok >= 3 && ix_host.publishing) {
        if (!ix_host.registered || strcmp(ix_host.id, tok[1]) != 0) {
            Ix_Copy(ix_host.id, (int)sizeof(ix_host.id), tok[1]);
            Ix_PushEvent(NETDIRECT_INDEX_EV_LISTED, 0, 0, 0);
            ix_host.modLast = 0;   // a new listing (a restarted indexer) gets the mod files at once
        }
        ix_host.registered = 1;
        ix_host.retryMs = 0;
        ix_host.lastOk = now;
        ix_host.intervalMs = atoi(tok[2]) * 1000;
        if (ix_host.intervalMs < 2000 || ix_host.intervalMs > 120000) {
            ix_host.intervalMs = IX_DEFAULT_INTERVAL_MS;
        }
        ix_host.error[0] = '\0';
    } else if (strcmp(tok[0], "punch") == 0 && ntok >= 4 && ix_host.publishing) {
        // Signed with the cookie only this socket and the indexer know: a forged
        // request cannot make this host spray punches at someone.
        if (Ix_CookieMatches(tok[3])) {
            punchRelay = strcmp(tok[1], "0") == 0;
            if (punchRelay) {
                punchIp = ix_ip;
            } else if (!Ix_ParseIPv4(tok[1], &punchIp)) {
                punchIp = 0;
            }
            n = atoi(tok[2]);
            punchPort = (unsigned short)(n >= 1024 && n <= 65535 ? n : 0);
            if (punchIp != 0 && punchPort != 0) {
                ++ix_host.punches;
                Ix_PushEvent(NETDIRECT_INDEX_EV_PUNCH, punchIp, punchPort, punchRelay);
            } else {
                punchIp = 0;
            }
        }
    } else if (strcmp(tok[0], "servers") == 0 && ntok >= 4 && ix_list.state == NETDIRECT_INDEX_WAITING) {
        Ix_TakePage(atoi(tok[1]), atoi(tok[2]), atoi(tok[3]), body);
    } else if (strcmp(tok[0], "joinok") == 0 && ntok >= 6 && ix_join.state == NETDIRECT_INDEX_WAITING &&
               _stricmp(tok[1], ix_join.id) == 0) {
        unsigned int joinIp = 0;
        n = atoi(tok[3]);
        if (strcmp(tok[2], "0") == 0) {
            joinIp = ix_ip;
        } else if (!Ix_ParseIPv4(tok[2], &joinIp)) {
            joinIp = 0;
        }
        if (Ix_JoinMatchmaking(body) < 0) {
            Ix_FailRequest(&ix_join.state, ix_join.error, (int)sizeof(ix_join.error), "the indexer sent invalid matchmaking metadata");
            Ix_Copy(ix_join.code,sizeof(ix_join.code),"badplaylist");
        } else if (joinIp != 0 && n > 0 && n <= 65535) {
            ix_join.ip = joinIp;
            ix_join.port = (unsigned short)n;
            ix_join.lobby = strcmp(tok[4], "match") != 0;
            ix_join.gotRelay = strcmp(tok[5], "relay") == 0;
            ix_join.state = NETDIRECT_INDEX_DONE;
        } else {
            Ix_FailRequest(&ix_join.state, ix_join.error, (int)sizeof(ix_join.error), "the indexer sent a bad address");
        }
    } else if (strcmp(tok[0], "playlist") == 0 || strcmp(tok[0], "playlist2") == 0) {
        Ix_TakePlaylist(tok,ntok,body,now);
    } else if (strcmp(tok[0],"heatmap")==0) {
        Ix_TakeHeatmap(tok,ntok,body,bodyLength,now);
    } else if (strcmp(tok[0], "count") == 0 && ntok >= 3 && fromIndexer) {
        ix_count.online = atoi(tok[1]);
        ix_count.lobbies = atoi(tok[2]);
        ix_count.answered = 1;
        ix_count.state = NETDIRECT_INDEX_DONE;
    } else if (strcmp(tok[0], "mod") == 0 && ntok >= 4 && ix_mod.state == NETDIRECT_INDEX_WAITING &&
               _stricmp(tok[1], ix_mod.id) == 0) {
        // The body: the download link ("-" = none), then the file lines.
        char *lines = strchr(body, '\n');
        if (lines != 0) {
            *lines++ = '\0';
        } else {
            lines = body + strlen(body);
        }
        Ix_Copy(ix_mod.mod, (int)sizeof(ix_mod.mod), strcmp(tok[2], "-") != 0 ? tok[2] : "");
        Ix_Copy(ix_mod.hash, (int)sizeof(ix_mod.hash), strcmp(tok[3], "-") != 0 ? tok[3] : "");
        Ix_Copy(ix_mod.url, (int)sizeof(ix_mod.url), strcmp(body, "-") != 0 ? body : "");
        Ix_Copy(ix_mod.lines, (int)sizeof(ix_mod.lines), lines);
        ix_mod.state = NETDIRECT_INDEX_DONE;
    } else if (strcmp(tok[0], "kick") == 0 && ntok >= 3 && Ix_CookieMatches(tok[1])) {
        // An admin removed this player: the game thread leaves (NetDirect_PollIndex).
        Ix_Printable(ix_notice, (int)sizeof(ix_notice), Ix_Or(body, "removed by the server admins"));
        Ix_PushEvent(NETDIRECT_INDEX_EV_KICKED, 0, 0, atoi(tok[2]));
    } else if (strcmp(tok[0], "block") == 0 && ntok >= 5 && Ix_CookieMatches(tok[1])) {
        // An admin kicked a player from this lobby: drop its packets for a while. Never the
        // indexer itself, nor every port of its address (relayed players arrive from it).
        unsigned int blockIp = 0;
        int seconds = atoi(tok[4]);
        n = atoi(tok[3]);
        if (Ix_ParseIPv4(tok[2], &blockIp) && !(blockIp == ix_ip && (n == 0 || n == ix_port)) && n >= 0 && n <= 65535 &&
            seconds > 0) {
            Ix_Block(blockIp, htons((unsigned short)n), seconds);
            Ix_PushEvent(NETDIRECT_INDEX_EV_BLOCKED, blockIp, (unsigned short)n, seconds);
        }
    } else if (strcmp(tok[0], "stop") == 0 && ntok >= 2 && ix_host.publishing && Ix_CookieMatches(tok[1])) {
        // An admin took this lobby off the list: no more heartbeats for it.
        ix_host.stopped = 1;
        ix_host.registered = 0;
        Ix_Printable(ix_notice, (int)sizeof(ix_notice), Ix_Or(body, "taken off the list by the server admins"));
        Ix_Copy(ix_host.error, (int)sizeof(ix_host.error), ix_notice);
        Ix_PushEvent(NETDIRECT_INDEX_EV_STOPPED, 0, 0, 0);
    } else if (strcmp(tok[0], "err") == 0 && ntok >= 2) {
        // The text after the code (the tokenizer split it at spaces).
        char message[96];
        int used = 0;
        int i;
        message[0] = '\0';
        for (i = 2; i < ntok && used < (int)sizeof(message) - 1; ++i) {
            n = _snprintf(message + used, sizeof(message) - 1 - (size_t)used, i + 1 < ntok ? "%s " : "%s", tok[i]);
            used = n < 0 ? (int)sizeof(message) - 1 : used + n;
        }
        message[sizeof(message) - 1] = '\0';
        Ix_TakeError(tok[1], message);
    }
    Ix_Unlock();
    if (punchIp != 0) {
        NetDirectNat_Punch(punchIp, punchPort);   // has its own lock; never under ix_lock
    }
    return 1;
}

#endif
