// NOT RETAIL: a lobby's mod for the server browser: the file list a host publishes, and the
// download a joining player runs from the host's FastDL link (sv_wwwBaseURL, as Plutonium's).
// PC, Android and Switch alike. See net_direct_mod.cpp.
//
// Plain C types only, as net_direct_index.h: the implementation is compiled against the real
// <windows.h> / <winsock2.h>, the callers against full_prelude.h.
#pragma once
#include "client_not_retail.h"
#if BO2_NOT_RETAIL // NOT RETAIL: mod file lists and downloads for the server browser

#define NETDIRECT_MOD_LIST 1200      // a mod's file list: "<name> <size> <sha256>\n" per file
#define NETDIRECT_MOD_MAX_FILES 16
#define NETDIRECT_MOD_HASH 17        // the list's short hash: 16 hex digits and the terminator
#define NETDIRECT_MOD_URL 160

#ifdef __cplusplus
extern "C" {
#endif

enum {
    NETDIRECT_MOD_IDLE = 0,
    NETDIRECT_MOD_BUSY = 1,
    NETDIRECT_MOD_DONE = 2,
    NETDIRECT_MOD_FAILED = 3,
};

// 1 when mod is a usable mod folder name: letters, digits, _ - and ., not starting with '.', at most 40.
int NetDirectMod_ValidName(const char *mod);
// <install>\mods\<mod>, the folder loadmod loads and a download fills; the older <install>\content\mods\<mod>
// only when that one exists and the first does not.
void NetDirectMod_Dir(const char *install, const char *mod, char *out, int size);
// 1 when a file list names a mod.ff or mod_load.ff (loadmod loads no folder without one).
int NetDirectMod_Loadable(const char *lines);
// 1 when the folder holds a mod.ff or mod_load.ff (an installed copy loadmod can load).
int NetDirectMod_Installed(const char *dir);

// A mod folder's file list: its top-level .ff .ipak .iwd .sabl .sabs files, "<name> <size> <sha256>\n"
// each, sorted, hashed on a worker thread. Call again until DONE (lines, and hash = the first 16 hex
// digits of the SHA-256 of lines) or FAILED (error). The answer is kept until a download into dir.
int NetDirectMod_Scan(const char *dir, char *hash, char *lines, int linesSize, char *error, int errorSize);
// Only true after a completed scan proves loose server GSC only. Any FF/pack/client script/unknown = false.
int NetDirectMod_ServerOnly(const char *dir);
// Wire-only hostname, capped to UNC's 48 bytes. Old indexers preserve the ASCII
// suffix even when they drop the additive modded key. Never changes the saved name.
void NetDirectMod_HostName(const char *name, int serverScripts, char *out, int size);

typedef struct NetDirectModJob {
    int state;                // NETDIRECT_MOD_*
    int download;             // 0 = compare only
    int needFiles;            // files of the host's list this folder lacks or has in another version
    double needBytes;
    int doneFiles;            // downloaded and checked
    double doneBytes;
    double bytesPerSecond;
    char file[48];            // the file in progress
    char error[128];
} NetDirectModJob;

// Joining a modded lobby: compare dir with the host's list (lines, as the indexer passed it on). With
// download 1, then fetch what differs from <baseUrl>mods/<mod>/<name> into dir, each file checked against
// its size and SHA-256, and put in place only once all of them arrived. One job at a time; 0 = busy.
int NetDirectMod_Start(const char *mod, const char *dir, const char *baseUrl, const char *lines, int download);
void NetDirectMod_GetJob(NetDirectModJob *out);
void NetDirectMod_Cancel(void);

// "" when url is a usable download link (http://host[:port]/path/), else why not.
const char *NetDirectMod_UrlProblem(const char *url);

// The join a mod switch restarts the game for: saved to path right before the restart, taken back
// (and the file deleted) by the next run's first main menu. 1 = done.
int NetDirectMod_SaveRejoin(const char *path, const char *text);
int NetDirectMod_TakeRejoin(const char *path, char *out, int size);
// A small text file whole, kept (SaveRejoin writes one): its length, 0 when there is none.
int NetDirectMod_LoadText(const char *path, char *out, int size);

#ifdef __cplusplus
}
#endif

#endif
