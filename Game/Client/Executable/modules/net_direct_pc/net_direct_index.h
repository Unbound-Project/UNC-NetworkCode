// NOT RETAIL: the server indexer client (server list, join rendezvous, relay), see
// net_direct_index.cpp and SERVER_INDEXER_DESIGN.md.
//
// Plain C types only, as net_direct_socket.h: the implementation is compiled
// against the real <winsock2.h>, the callers against full_prelude.h.
// Addresses in network order, ports in host order.
#pragma once
#include "client_not_retail.h"
#if BO2_NOT_RETAIL // NOT RETAIL: server indexer for the direct transport

#define NETDIRECT_INDEX_DEFAULT_PORT 20800
// The indexer net_index starts with: the public UNC server. A build can name another with
// -DNETDIRECT_INDEX_DEFAULT_HOST="\"host[:port]\""; net_index overrides it at run time ("" turns the browser off).
#ifndef NETDIRECT_INDEX_DEFAULT_HOST
#define NETDIRECT_INDEX_DEFAULT_HOST "connect.unc-bo2.fun"
#endif
#define NETDIRECT_INDEX_MAX_ENTRIES 256   // the most one list holds (32 pages of about 8)
#define NETDIRECT_INDEX_INFO 448

#ifdef __cplusplus
extern "C" {
#endif

typedef struct NetDirectIndexEntry {
    char id[8];
    unsigned int ip;          // 0 when the indexer hides it (the default for player lobbies)
    unsigned short port;
    int pingMs;               // -1 = no answer
    int pingViaUnc;           // client -> UNC -> host -> UNC -> client RTT
    char info[NETDIRECT_INDEX_INFO];   // \hostname\..\mapname\..\gametype\..\players\..\max\..\state\..
                                       // (\lock\1: a private lobby, joined with its PIN)
} NetDirectIndexEntry;

enum {
    NETDIRECT_INDEX_IDLE = 0,
    NETDIRECT_INDEX_WAITING = 1,
    NETDIRECT_INDEX_DONE = 2,
    NETDIRECT_INDEX_FAILED = 3,
};

// "host[:port]" of the indexer (port 20800 when left out); "" turns it off. Resolved on a
// worker thread whenever the text changes. Any thread.
void NetDirectIndex_SetAddress(const char *text);
// 1 = resolved: ip, port and this PC's address on the way there (localIp).
int NetDirectIndex_GetAddress(unsigned int *ip, unsigned short *port, unsigned int *localIp);
// "" while fine or resolving; why the address is unusable otherwise.
void NetDirectIndex_GetAddressError(char *out, int size);
// The indexer's address (relayed players all arrive from it, one port each).
int NetDirectIndex_IsIndexer(unsigned int ip);

// Host, any thread, every half second or so: info is this lobby's backslash info string.
// publish 0 takes the server off the list (one bye) if it was on.
void NetDirectIndex_HostFrame(int publish, const char *info);
typedef struct NetDirectIndexHostStatus {
    int publishing;
    int listed;               // the indexer acknowledged the last heartbeat in time
    char id[8];
    int sinceOkMs;            // -1 = never
    int punches;              // join requests the indexer passed on
    char error[96];           // the indexer's last refusal
} NetDirectIndexHostStatus;
void NetDirectIndex_GetHostStatus(NetDirectIndexHostStatus *out);
enum {
    NETDIRECT_INDEX_EV_LISTED = 1,    // value: none; the id is in the host status
    NETDIRECT_INDEX_EV_PUNCH = 2,     // a player asked to join: punching ip:port (relay = 1 in value)
    NETDIRECT_INDEX_EV_ERROR = 3,     // the host status error changed
    NETDIRECT_INDEX_EV_UNLISTED = 4,
    NETDIRECT_INDEX_EV_KICKED = 5,    // the server admins removed this player: leave the game (reason: GetNotice)
    NETDIRECT_INDEX_EV_STOPPED = 6,   // the server admins took this lobby off the list (reason: GetNotice)
    NETDIRECT_INDEX_EV_BLOCKED = 7,   // an admin kick: this host now drops ip:port (value = seconds)
};
int NetDirectIndex_TakeHostEvent(int *type, unsigned int *ip, unsigned short *port, int *value);

// Browser. mode "mp" / "zm"; protocol 0 = any version.
void NetDirectIndex_RequestList(int protocol, unsigned int netfieldchk, const char *mode);
int NetDirectIndex_ListState(void);
// Copies the last list; returns how many entries. *total = servers the indexer has (pages may cap it).
int NetDirectIndex_GetList(NetDirectIndexEntry *out, int max, int *total);
// Pings the entries with a visible address (their pingMs fills in as pongs arrive).
void NetDirectIndex_PingList(void);
void NetDirectIndex_GetListError(char *out, int size);

// UNC's head count for the menus: ask (at most one request out; NetDirectIndex_ClientFrame retries), then
// read the last answer. 1 = online / lobbies came from the indexer, 0 = no answer yet (or an older
// indexer without `count`).
void NetDirectIndex_RequestCount(void);
int NetDirectIndex_GetCount(int *online, int *lobbies);
// The last count request: NETDIRECT_INDEX_WAITING, DONE (the indexer answered) or FAILED (no answer in time).
int NetDirectIndex_CountState(void);
#define NETDIRECT_INDEX_MAX_PLAYLISTS 32
// Stable Multiplayer IDs are lowercase identifiers (1..15 bytes); zm is reserved.
int NetDirectIndex_ValidPlaylistId(const char *id);
typedef struct NetDirectIndexPlaylist {
    char id[16], name[64], modes[256], maps[1024], icon[64];
} NetDirectIndexPlaylist;
// Nonblocking, cookie-protected refresh. A complete 1..32-row revision publishes atomically.
void NetDirectIndex_RequestPlaylists(void);
// Dedicated next-round refresh: require a new complete current catalog instead
// of the cached generation. Running games keep their own immutable snapshot.
void NetDirectIndex_RefreshPlaylists(void);
int NetDirectIndex_GetPlaylist(int index, NetDirectIndexPlaylist *out);
int NetDirectIndex_HasPlaylist(const char *id);
int NetDirectIndex_GetPlaylistSnapshot(int index, NetDirectIndexPlaylist *out, char *revision, int revisionSize, int *count);
int NetDirectIndex_CopyPlaylists(NetDirectIndexPlaylist *out, int capacity, char *revision, int revisionSize);
void NetDirectIndex_SetPlaylistRevision(const char *revision);
void NetDirectIndex_GetPlaylistRevision(char *out, int size);
// Shared 36x18 country heatmap. Polling is cached for 15 minutes; requests use
// the existing cookie-protected indexer transport. 0 unavailable, 1 fresh, 2 stale.
int NetDirectIndex_Heatmap(unsigned char *cells, unsigned int *generation, int *located, int *age);

// Join through the indexer: relay 1 asks for a relay port. pin: a private lobby's PIN ("" none).
void NetDirectIndex_RequestJoin(const char *id, int relay, const char *pin);
int NetDirectIndex_JoinState(void);
// After NETDIRECT_INDEX_DONE: where to go, and whether it is a lobby (1) or a running match (0).
void NetDirectIndex_GetJoin(unsigned int *ip, unsigned short *port, int *lobby, int *relay);
// 1 when joinok supplied authoritative matchmaking metadata (an empty id means
// an ordinary session); 0 for an older server without metadata. Only after DONE.
int NetDirectIndex_GetJoinMatchmaking(char *id, int idSize, char *revision, int revisionSize);
// Optional authoritative clean-game policy in joinok; -1 means older indexer.
int NetDirectIndex_GetJoinModded(void);
// After NETDIRECT_INDEX_FAILED: the refusal ("locked" = a private lobby wants its PIN, "badpin", "pinlock" =
// too many wrong ones, "noserver", "rate", "norelay", "banned"; "" = no answer) and its text.
void NetDirectIndex_GetJoinError(char *code, int codeSize, char *out, int size);

// Retries and timeouts for the browser requests: the game thread, while one is waiting.
void NetDirectIndex_ClientFrame(void);
// Shared cached UNC population snapshot: 0 unavailable, 1 fresh, 2 stale.
int NetDirectIndex_Heatmap(unsigned char *cells,unsigned int *generation,int *located,int *age);
void NetDirectIndex_SocketChanged(void);

// Recv hook, any thread: 1 when the datagram is indexer traffic (not for the engine).
// ip and port in network order.
int NetDirectIndex_TakePacket(unsigned int ip, unsigned short port, const unsigned char *data, int len);

// Who this game is, sent with presence and with list / join requests (bans, player counts): the
// device ("pc", "switch", "android", "wiiu", ...), this install's player id (NetDirectIndex_MakeUid)
// and the player's name. Any thread.
void NetDirectIndex_SetIdentity(const char *uid, const char *platform, const char *name);
// A new random player id: 16 hex digits.
void NetDirectIndex_MakeUid(char *out, int size);
// Presence, every poll while this game's socket is open: a "hello" every 30 s, and at once (at most
// every 2 s) when the state or the server changes. mode "mp" / "zm"; state "menu" / "lobby" / "play" /
// "host"; server = the id of the server this game hosts or joined ("" none). enabled 0 stops it.
void NetDirectIndex_PresenceFrame(int enabled, const char *mode, const char *state, const char *server);
// Host, every poll while publishing: who is in this lobby or match besides the host, one line per
// player "<ip>:<port> <plat|-> <name>". The indexer lists them even when their own game never talks
// to it (Wii U consoles, older clients, players who joined by address), and its admins can kick them
// through this host's block. Sent every 30 s, and at once (at most every 2 s) when it changes.
void NetDirectIndex_HostRoster(const char *roster);
// Host, every poll while publishing a lobby that runs a mod: its download link (sv_wwwBaseURL, "" none)
// and its file list (net_direct_mod.h), sent to the indexer every 30 s and at once when it changes.
// 0 when the two do not fit one datagram (nothing is sent).
int NetDirectIndex_HostMod(const char *url, const char *lines);
// Before joining a lobby: its mod ("" none), list hash, download link ("" none) and file list ("" when
// its host sent none). A private lobby tells it only with its PIN (pin, "" none).
void NetDirectIndex_RequestMod(const char *id, const char *pin);
int NetDirectIndex_ModState(void);
void NetDirectIndex_GetMod(char *mod, int modSize, char *hash, int hashSize, char *url, int urlSize, char *lines,
                           int linesSize);
// After NETDIRECT_INDEX_FAILED: the refusal ("noserver", "rate", "locked", "badpin", "pinlock"; "" = no
// answer) and its text.
void NetDirectIndex_GetModError(char *code, int codeSize, char *out, int size);
// Recv hook, any thread: 1 while an admin kick tells this host to drop ip:port (network order).
int NetDirectIndex_IsBlocked(unsigned int ip, unsigned short port);
// The reason of the last kick (NETDIRECT_INDEX_EV_KICKED) or stop (NETDIRECT_INDEX_EV_STOPPED).
void NetDirectIndex_GetNotice(char *out, int size);

#ifdef __cplusplus
}
#endif

#endif
