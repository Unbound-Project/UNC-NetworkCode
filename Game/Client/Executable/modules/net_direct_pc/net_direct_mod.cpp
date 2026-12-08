// ============================================================================
// NOT RETAIL: a lobby's mod for the server browser (SERVER_BROWSER_CLIENT.md).
//
// A host that runs a mod (fs_game "mods/<mod>") lists it, with the short hash of its
// folder's file list, and sends the indexer that list and its FastDL link: the
// sv_wwwBaseURL dvar Plutonium servers use, a web folder holding a copy of the game's
// mods folder, so each file is at <link>mods/<mod>/<name>. A joining player who lacks
// the mod, or has another version of it, fetches what differs from there, and the game
// restarts into the mod (net_direct_client.cpp, joinserver).
//
// As IW4x and Plutonium do it: only the mod's own file types (.ff .ipak .iwd .sabl
// .sabs), no paths, no redirects, plain http:// (no https). The host's list is what a
// download is checked against: a file whose size or SHA-256 differs is refused and
// deleted, and nothing in the mod folder is replaced until every file arrived.
//
// PC, Android and Switch alike: only what the guest build already uses elsewhere
// (FindFirstFileExA as the mod loader, CreateDirectoryA / MoveFileExA and the stdio
// bridge as the DHT cache, a TCP connect as UPnP, NetDirectSock_Resolve), a SHA-256 of
// its own, and no 64-bit printf / scanf formats.
//
// Compiled against the real <windows.h> and <winsock2.h>, so no prelude (see
// net_direct_mod.h).
// ============================================================================
#define _CRT_SECURE_NO_WARNINGS
#include "net_direct_mod.h"
#include "net_direct_socket.h"

#if BO2_NOT_RETAIL // NOT RETAIL: mod file lists and downloads for the server browser
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef T6_NX
// The Switch guest has no C library stdio (README-SWITCH.md, "Guest C library"): files go
// through the msvcrt bridge's FILE (nx/guest/src/nx_msvcrt_stdio.cpp), as the DHT cache's do.
extern "C" void *nx_msvcrt_fopen(const char *name, const char *mode);
extern "C" unsigned nx_msvcrt_fread(void *buf, unsigned size, unsigned count, void *stream);
extern "C" unsigned nx_msvcrt_fwrite(const void *buf, unsigned size, unsigned count, void *stream);
extern "C" int nx_msvcrt_fclose(void *stream);
#define fopen(name, mode) ((FILE *)nx_msvcrt_fopen(name, mode))
#define fread(buf, size, count, stream) nx_msvcrt_fread(buf, size, count, stream)
#define fwrite(buf, size, count, stream) nx_msvcrt_fwrite(buf, size, count, stream)
#define fclose(stream) nx_msvcrt_fclose(stream)
#endif

#define MOD_CHUNK (64 * 1024)
#define MOD_HTTP_TIMEOUT_MS 20000
#define MOD_HEADER_MAX 8192

typedef unsigned long long ModSize;

static volatile LONG mod_lock;

static void Mod_Lock(void)
{
    while (InterlockedCompareExchange(&mod_lock, 1, 0) != 0) {
    }
}

static void Mod_Unlock(void)
{
    InterlockedExchange(&mod_lock, 0);
}

static void Mod_Copy(char *out, int size, const char *in)
{
    if (size <= 0) {
        return;
    }
    strncpy(out, in != 0 ? in : "", (size_t)size - 1);
    out[size - 1] = '\0';
}

static int Mod_Lower(int c)
{
    return c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c;
}

// 1 when text starts with prefix, case aside.
static int Mod_StartsWith(const char *text, const char *prefix)
{
    for (; *prefix != '\0'; ++text, ++prefix) {
        if (Mod_Lower((unsigned char)*text) != Mod_Lower((unsigned char)*prefix)) {
            return 0;
        }
    }
    return 1;
}

// Sizes as decimal text, both ways (no %llu / strtoull: the guest's C library may lack them).
static void Mod_SizeText(ModSize value, char *out)
{
    char digits[24];
    int n = 0;
    int i;

    do {
        digits[n++] = (char)('0' + (int)(value % 10u));
        value /= 10u;
    } while (value != 0 && n < 23);
    for (i = 0; i < n; ++i) {
        out[i] = digits[n - 1 - i];
    }
    out[n] = '\0';
}

static int Mod_ParseSize(const char *text, ModSize *value)
{
    int n;

    *value = 0;
    for (n = 0; text[n] >= '0' && text[n] <= '9'; ++n) {
        if (n >= 15) {
            return 0;   // a petabyte is not a mod file
        }
        *value = *value * 10u + (ModSize)(text[n] - '0');
    }
    return n > 0 && text[n] == '\0';
}

// ---------------------------------------------------------------------------
// SHA-256 (FIPS 180-4)
// ---------------------------------------------------------------------------
typedef struct ModSha256 {
    unsigned int h[8];
    unsigned char block[64];
    unsigned int used;
    ModSize total;
} ModSha256;

static const unsigned int s_sha256K[64] = {
    0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
    0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
    0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
    0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
    0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
    0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
    0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
    0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2,
};

static unsigned int Sha256_Ror(unsigned int x, int n)
{
    return (x >> n) | (x << (32 - n));
}

static void Sha256_Block(ModSha256 *s, const unsigned char *p)
{
    unsigned int w[64];
    unsigned int v[8];
    unsigned int t1;
    unsigned int t2;
    int i;

    for (i = 0; i < 16; ++i) {
        w[i] = ((unsigned int)p[i * 4] << 24) | ((unsigned int)p[i * 4 + 1] << 16) | ((unsigned int)p[i * 4 + 2] << 8) |
               (unsigned int)p[i * 4 + 3];
    }
    for (i = 16; i < 64; ++i) {
        w[i] = w[i - 16] + (Sha256_Ror(w[i - 15], 7) ^ Sha256_Ror(w[i - 15], 18) ^ (w[i - 15] >> 3)) + w[i - 7] +
               (Sha256_Ror(w[i - 2], 17) ^ Sha256_Ror(w[i - 2], 19) ^ (w[i - 2] >> 10));
    }
    memcpy(v, s->h, sizeof(v));
    for (i = 0; i < 64; ++i) {
        t1 = v[7] + (Sha256_Ror(v[4], 6) ^ Sha256_Ror(v[4], 11) ^ Sha256_Ror(v[4], 25)) + ((v[4] & v[5]) ^ (~v[4] & v[6])) +
             s_sha256K[i] + w[i];
        t2 = (Sha256_Ror(v[0], 2) ^ Sha256_Ror(v[0], 13) ^ Sha256_Ror(v[0], 22)) +
             ((v[0] & v[1]) ^ (v[0] & v[2]) ^ (v[1] & v[2]));
        v[7] = v[6];
        v[6] = v[5];
        v[5] = v[4];
        v[4] = v[3] + t1;
        v[3] = v[2];
        v[2] = v[1];
        v[1] = v[0];
        v[0] = t1 + t2;
    }
    for (i = 0; i < 8; ++i) {
        s->h[i] += v[i];
    }
}

static void Sha256_Init(ModSha256 *s)
{
    static const unsigned int s_start[8] = {0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a,
                                            0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19};

    memcpy(s->h, s_start, sizeof(s->h));
    s->used = 0;
    s->total = 0;
}

static void Sha256_Add(ModSha256 *s, const void *data, unsigned int length)
{
    const unsigned char *p = (const unsigned char *)data;
    unsigned int take;

    s->total += length;
    while (length > 0) {
        take = 64 - s->used < length ? 64 - s->used : length;
        memcpy(s->block + s->used, p, take);
        s->used += take;
        p += take;
        length -= take;
        if (s->used == 64) {
            Sha256_Block(s, s->block);
            s->used = 0;
        }
    }
}

static void Sha256_Digest(ModSha256 *s, unsigned char *digest)
{
    ModSize bits = s->total * 8u;
    unsigned char tail[8];
    unsigned char zero = 0;
    unsigned char mark = 0x80;
    int i;

    Sha256_Add(s, &mark, 1);
    while (s->used != 56) {
        Sha256_Add(s, &zero, 1);
    }
    for (i = 0; i < 8; ++i) {
        tail[i] = (unsigned char)(bits >> (56 - 8 * i));
    }
    Sha256_Add(s, tail, 8);
    for (i = 0; i < 32; ++i) {
        digest[i] = (unsigned char)(s->h[i / 4] >> (24 - 8 * (i % 4)));
    }
}

// hex: 64 lowercase digits and the terminator.
static void Sha256_End(ModSha256 *s, char *hex)
{
    static const char digits[] = "0123456789abcdef";
    unsigned char digest[32];
    Sha256_Digest(s, digest);
    for (unsigned i = 0; i < sizeof(digest); ++i) {
        hex[i * 2] = digits[digest[i] >> 4];
        hex[i * 2 + 1] = digits[digest[i] & 15];
    }
    hex[64] = '\0';
}

// ---------------------------------------------------------------------------
// Names, folders and links
// ---------------------------------------------------------------------------
static int Mod_NameChar(char c)
{
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '-' || c == '.';
}

// Letters, digits, _ - and ., not starting with '.', no "..": a folder or file name, never a path.
static int Mod_ValidText(const char *s, int max)
{
    int n;

    if (s == 0 || s[0] == '\0' || s[0] == '.' || strstr(s, "..") != 0) {
        return 0;
    }
    for (n = 0; s[n] != '\0'; ++n) {
        if (n >= max || !Mod_NameChar(s[n])) {
            return 0;
        }
    }
    return 1;
}

extern "C" int NetDirectMod_ValidName(const char *mod)
{
    return Mod_ValidText(mod, 40);
}

// A file a mod's list may name: one of the mod folder's own types.
static int Mod_ValidFile(const char *name)
{
    static const char *const s_types[] = {".ff", ".ipak", ".iwd", ".sabl", ".sabs"};
    const char *dot;
    int i;

    if (!Mod_ValidText(name, 47)) {
        return 0;
    }
    dot = strrchr(name, '.');
    for (i = 0; dot != 0 && i < (int)(sizeof(s_types) / sizeof(s_types[0])); ++i) {
        if (Mod_StartsWith(dot, s_types[i]) && strlen(dot) == strlen(s_types[i])) {
            return 1;
        }
    }
    return 0;
}

static int Mod_IsDir(const char *path)
{
    DWORD attributes = GetFileAttributesA(path);

    return attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
}

extern "C" void NetDirectMod_Dir(const char *install, const char *mod, char *out, int size)
{
    char legacy[300];

    _snprintf(out, (size_t)size - 1, "%s\\mods\\%s", install, mod);
    out[size - 1] = '\0';
    _snprintf(legacy, sizeof(legacy) - 1, "%s\\content\\mods\\%s", install, mod);
    legacy[sizeof(legacy) - 1] = '\0';
    if (!Mod_IsDir(out) && Mod_IsDir(legacy)) {
        Mod_Copy(out, size, legacy);
    }
}

extern "C" int NetDirectMod_Loadable(const char *lines)
{
    const char *at;

    for (at = lines; at != 0 && *at != '\0'; at = strchr(at, '\n'), at = at != 0 ? at + 1 : 0) {
        if (Mod_StartsWith(at, "mod.ff ") || Mod_StartsWith(at, "mod_load.ff ")) {
            return 1;
        }
    }
    return 0;
}

extern "C" int NetDirectMod_Installed(const char *dir)
{
    char path[320];
    DWORD attributes;
    int i;

    for (i = 0; i < 2; ++i) {
        _snprintf(path, sizeof(path) - 1, "%s\\%s", dir, i == 0 ? "mod_load.ff" : "mod.ff");
        path[sizeof(path) - 1] = '\0';
        attributes = GetFileAttributesA(path);
        if (attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_DIRECTORY) == 0) {
            return 1;
        }
    }
    return 0;
}

// A file's size, as the mod loader reads folders (FindFirstFileExA). 0 when it is not a file.
static int Mod_FileSize(const char *path, ModSize *size)
{
    WIN32_FIND_DATAA found;
    HANDLE find = FindFirstFileExA(path, FindExInfoStandard, &found, FindExSearchNameMatch, 0, 0);

    if (find == INVALID_HANDLE_VALUE) {
        return 0;
    }
    FindClose(find);
    if ((found.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0) {
        return 0;
    }
    *size = ((ModSize)found.nFileSizeHigh << 32) | found.nFileSizeLow;
    return 1;
}

typedef struct ModUrl {
    char host[96];
    unsigned short port;
    char path[NETDIRECT_MOD_URL + 2];   // starts and ends with '/'
} ModUrl;

// "" when url is http://host[:port][/path], with u filled in; else why not.
static const char *Mod_ParseUrl(const char *url, ModUrl *u)
{
    const char *p;
    int n;
    int port;

    memset(u, 0, sizeof(*u));
    if (url == 0 || url[0] == '\0') {
        return "the host set no download link (sv_wwwBaseURL)";
    }
    if (strlen(url) > NETDIRECT_MOD_URL) {
        return "the download link is too long";
    }
    if (Mod_StartsWith(url, "https://")) {
        return "the download link is https://, and only http:// links work";
    }
    if (!Mod_StartsWith(url, "http://")) {
        return "the download link does not start with http://";
    }
    p = url + 7;
    for (n = 0; p[n] != '\0' && p[n] != ':' && p[n] != '/'; ++n) {
        if (n >= (int)sizeof(u->host) - 1 ||
            !((p[n] >= 'a' && p[n] <= 'z') || (p[n] >= 'A' && p[n] <= 'Z') || (p[n] >= '0' && p[n] <= '9') ||
              p[n] == '.' || p[n] == '-')) {
            return "the download link has an unusable host name";
        }
        u->host[n] = p[n];
    }
    if (n == 0) {
        return "the download link has no host name";
    }
    p += n;
    u->port = 80;
    if (*p == ':') {
        port = 0;
        for (++p, n = 0; *p >= '0' && *p <= '9' && n < 6; ++p, ++n) {
            port = port * 10 + (*p - '0');
        }
        if (n == 0 || port <= 0 || port > 65535) {
            return "the download link has an unusable port";
        }
        u->port = (unsigned short)port;
    }
    if (*p != '\0' && *p != '/') {
        return "the download link is not http://host[:port]/path";
    }
    for (n = 0; p[n] != '\0'; ++n) {
        if (p[n] <= 0x20 || p[n] >= 0x7f || p[n] == '\\' || p[n] == '?' || p[n] == '#' || p[n] == '"') {
            return "the download link has characters a path cannot carry";
        }
    }
    if (n == 0) {
        strcpy(u->path, "/");
    } else {
        _snprintf(u->path, sizeof(u->path) - 1, "%s%s", p, p[n - 1] == '/' ? "" : "/");
    }
    return "";
}

extern "C" const char *NetDirectMod_UrlProblem(const char *url)
{
    ModUrl u;

    return Mod_ParseUrl(url, &u);
}

// ---------------------------------------------------------------------------
// The join a mod switch restarts the game for
// ---------------------------------------------------------------------------
extern "C" int NetDirectMod_SaveRejoin(const char *path, const char *text)
{
    FILE *f = fopen(path, "wb");
    unsigned length = (unsigned)strlen(text);

    if (f == 0) {
        return 0;
    }
    if (fwrite(text, 1, length, f) != length) {
        fclose(f);
        DeleteFileA(path);
        return 0;
    }
    return fclose(f) == 0;
}

extern "C" int NetDirectMod_TakeRejoin(const char *path, char *out, int size)
{
    FILE *f = fopen(path, "rb");
    unsigned got;
    int n;

    out[0] = '\0';
    if (f == 0) {
        return 0;
    }
    got = (unsigned)fread(out, 1, (unsigned)size - 1, f);
    fclose(f);
    DeleteFileA(path);   // once, whatever it says
    out[got] = '\0';
    for (n = 0; out[n] != '\0' && out[n] != '\r' && out[n] != '\n'; ++n) {
    }
    out[n] = '\0';
    return out[0] != '\0';
}

// A small text file whole (the ONLINE lobby's recent servers), kept: its length, 0 when there is none.
extern "C" int NetDirectMod_LoadText(const char *path, char *out, int size)
{
    FILE *f = fopen(path, "rb");
    unsigned got;

    out[0] = '\0';
    if (f == 0) {
        return 0;
    }
    got = (unsigned)fread(out, 1, (unsigned)size - 1, f);
    fclose(f);
    out[got] = '\0';
    return (int)got;
}

// ---------------------------------------------------------------------------
// Hashing files
// ---------------------------------------------------------------------------

// A file's size and SHA-256. 0 with error filled when it cannot be read (or *cancel turned 1).
static int Mod_HashFile(const char *path, unsigned char *buffer, ModSize *size, char *hex, volatile LONG *cancel,
                        char *error, int errorSize)
{
    ModSha256 sha;
    FILE *f = fopen(path, "rb");
    unsigned got;

    if (f == 0) {
        _snprintf(error, (size_t)errorSize - 1, "could not read %s", path);
        error[errorSize - 1] = '\0';
        return 0;
    }
    Sha256_Init(&sha);
    for (;;) {
        if (cancel != 0 && *cancel != 0) {
            fclose(f);
            Mod_Copy(error, errorSize, "cancelled");
            return 0;
        }
        got = (unsigned)fread(buffer, 1, MOD_CHUNK, f);
        if (got == 0) {
            break;
        }
        Sha256_Add(&sha, buffer, got);
    }
    fclose(f);
    *size = sha.total;
    Sha256_End(&sha, hex);
    return 1;
}

// The list's short hash: the first 16 hex digits of the SHA-256 of the text.
static void Mod_HashText(const char *text, char *hash)
{
    ModSha256 sha;
    char hex[65];

    Sha256_Init(&sha);
    Sha256_Add(&sha, text, (unsigned int)strlen(text));
    Sha256_End(&sha, hex);
    Mod_Copy(hash, NETDIRECT_MOD_HASH, hex);
}

// ---------------------------------------------------------------------------
// A mod folder's file list (a host's own mod; this game's active one)
// ---------------------------------------------------------------------------
static struct {
    int state;
    int serverOnly;
    char dir[300];
    char hash[NETDIRECT_MOD_HASH];
    char lines[NETDIRECT_MOD_LIST];
    char error[128];
} mod_scan;

static unsigned char mod_scanBuffer[MOD_CHUNK];   // one scan at a time

extern "C" int NetDirectMod_ServerOnly(const char *dir)
{
    Mod_Lock();
    int result = mod_scan.state == NETDIRECT_MOD_DONE && _stricmp(mod_scan.dir, dir) == 0 && mod_scan.serverOnly;
    Mod_Unlock();
    return result;
}

extern "C" void NetDirectMod_HostName(const char *name, int serverScripts, char *out, int size)
{
    static const char suffix[] = " [MODDED]";
    char wire[49];
    int limit = size - 1 < 48 ? size - 1 : 48;
    if (limit < 0) return;
    if (serverScripts && limit >= (int)sizeof(suffix) - 1) {
        Mod_Copy(wire, limit - (int)sizeof(suffix) + 2, name);
        strcat(wire, suffix);
    } else {
        Mod_Copy(wire, limit + 1, name);
    }
    Mod_Copy(out, size, wire);
}

// A folder name alone never proves compatibility. Opaque files, client scripts,
// packs, symlinks and unknown directories keep the normal download/restart gate.
static int Mod_ServerOnlyFolder(const char *dir, int depth, int scripts, int *scriptCount)
{
    char path[512];
    WIN32_FIND_DATAA found;
    if (depth > 12 || strlen(dir) > 430) return 0;
    if (GetFileAttributesA(dir) & FILE_ATTRIBUTE_REPARSE_POINT) return 0;
    _snprintf(path, sizeof(path), "%s\\*", dir);
    HANDLE find = FindFirstFileExA(path, FindExInfoStandard, &found, FindExSearchNameMatch, 0, 0);
    if (find == INVALID_HANDLE_VALUE) return 0;
    int ok = 1;
    do {
        const char *name = found.cFileName;
        if (strcmp(name, ".") == 0 || strcmp(name, "..") == 0) continue;
        if (strlen(dir) + strlen(name) + 2 > sizeof(path)) { ok = 0; break; }
        _snprintf(path, sizeof(path), "%s\\%s", dir, name);
        if (found.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) { ok = 0; break; }
        if (found.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            if ((!scripts && _stricmp(name, "scripts") != 0 && _stricmp(name, "raw") != 0 && _stricmp(name, "maps") != 0) ||
                !Mod_ServerOnlyFolder(path, depth + 1, 1, scriptCount)) { ok = 0; break; }
        } else {
            const char *dot = strrchr(name, '.');
            if (scripts && dot && _stricmp(dot, ".gsc") == 0) { ++*scriptCount; continue; }
            if (!scripts && (_stricmp(name, "modload.txt") == 0 || _stricmp(name, "mod.json") == 0 ||
                _stricmp(name, "readme") == 0 || _stricmp(name, "readme.txt") == 0 ||
                _stricmp(name, "readme.md") == 0 || _stricmp(name, "license") == 0 ||
                _stricmp(name, "license.txt") == 0)) continue;
            ok = 0;
            break;
        }
    } while (FindNextFileA(find, &found));
    if (ok && GetLastError() != ERROR_NO_MORE_FILES) ok = 0;
    FindClose(find);
    return ok;
}

// Zone lookup prefers content/mods while the loose loader uses mods. If both
// trees exist, inventory of just the loose tree cannot prove a server-only mod.
static int Mod_HasLegacySibling(const char *dir)
{
    const char *name = strrchr(dir, '\\');
    if (!name || name - dir < 5 || _strnicmp(name - 5, "\\mods", 5) != 0) return 0;
    int base = (int)(name - dir) - 5;
    if (base >= 8 && _strnicmp(dir + base - 8, "\\content", 8) == 0) return 0;
    char legacy[512];
    _snprintf(legacy, sizeof(legacy), "%.*s\\content\\mods%s", base, dir, name);
    return GetFileAttributesA(legacy) != INVALID_FILE_ATTRIBUTES;
}

static int Mod_ListFolder(const char *dir, char *lines, int linesSize, char *error, int errorSize)
{
    char names[NETDIRECT_MOD_MAX_FILES][48];
    char swap[48];
    char pattern[320];
    char path[360];
    char hex[65];
    char sizeText[24];
    WIN32_FIND_DATAA found;
    HANDLE find;
    ModSize size;
    int count = 0;
    int used = 0;
    int n;
    int i;
    int j;

    lines[0] = '\0';
    _snprintf(pattern, sizeof(pattern) - 1, "%s\\*", dir);
    pattern[sizeof(pattern) - 1] = '\0';
    find = FindFirstFileExA(pattern, FindExInfoStandard, &found, FindExSearchNameMatch, 0, 0);
    if (find == INVALID_HANDLE_VALUE) {
        _snprintf(error, (size_t)errorSize - 1, "no mod folder %s", dir);
        error[errorSize - 1] = '\0';
        return 0;
    }
    do {
        if ((found.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0 || !Mod_ValidFile(found.cFileName)) {
            continue;   // its own notes (modload.txt, mod.json) and anything else are not the mod
        }
        if (count == NETDIRECT_MOD_MAX_FILES) {
            FindClose(find);
            _snprintf(error, (size_t)errorSize - 1, "more than %d mod files in %s", NETDIRECT_MOD_MAX_FILES, dir);
            error[errorSize - 1] = '\0';
            return 0;
        }
        Mod_Copy(names[count++], 48, found.cFileName);
    } while (FindNextFileA(find, &found));
    FindClose(find);
    if (count == 0) {
        _snprintf(error, (size_t)errorSize - 1, "no mod files (.ff .ipak .iwd .sabl .sabs) in %s", dir);
        error[errorSize - 1] = '\0';
        return 0;
    }
    for (i = 1; i < count; ++i) {   // the same order on every machine: by name, case aside
        for (j = i; j > 0 && _stricmp(names[j - 1], names[j]) > 0; --j) {
            memcpy(swap, names[j], sizeof(swap));
            memcpy(names[j], names[j - 1], sizeof(swap));
            memcpy(names[j - 1], swap, sizeof(swap));
        }
    }
    for (i = 0; i < count; ++i) {
        _snprintf(path, sizeof(path) - 1, "%s\\%s", dir, names[i]);
        path[sizeof(path) - 1] = '\0';
        if (!Mod_HashFile(path, mod_scanBuffer, &size, hex, 0, error, errorSize)) {
            return 0;
        }
        Mod_SizeText(size, sizeText);
        n = (int)(strlen(names[i]) + strlen(sizeText) + 64 + 3);
        if (used + n >= linesSize) {
            Mod_Copy(error, errorSize, "the mod's file list is too long to send");
            return 0;
        }
        used += _snprintf(lines + used, (size_t)(linesSize - used), "%s %s %s\n", names[i], sizeText, hex);
    }
    return 1;
}

static DWORD WINAPI Mod_ScanThread(LPVOID)
{
    static char dir[300];
    static char lines[NETDIRECT_MOD_LIST];
    char hash[NETDIRECT_MOD_HASH];
    char error[128];
    int ok;
    int serverOnly = 0;
    int scriptCount = 0;

    Mod_Lock();
    Mod_Copy(dir, (int)sizeof(dir), mod_scan.dir);
    Mod_Unlock();
    error[0] = '\0';
    ok = Mod_ListFolder(dir, lines, (int)sizeof(lines), error, (int)sizeof(error));
    serverOnly = !Mod_HasLegacySibling(dir) && Mod_ServerOnlyFolder(dir, 0, 0, &scriptCount) && scriptCount > 0;
    if (serverOnly) ok = 1; // loose-only folders have no transferable asset list
    if (ok) Mod_HashText(lines, hash);
    Mod_Lock();
    if (strcmp(mod_scan.dir, dir) == 0) {
        if (ok) {
            mod_scan.serverOnly = serverOnly;
            Mod_Copy(mod_scan.lines, (int)sizeof(mod_scan.lines), lines);
            Mod_Copy(mod_scan.hash, (int)sizeof(mod_scan.hash), hash);
            mod_scan.state = NETDIRECT_MOD_DONE;
        } else {
            Mod_Copy(mod_scan.error, (int)sizeof(mod_scan.error), error);
            mod_scan.state = NETDIRECT_MOD_FAILED;
        }
    }
    Mod_Unlock();
    return 0;
}

extern "C" int NetDirectMod_Scan(const char *dir, char *hash, char *lines, int linesSize, char *error, int errorSize)
{
    HANDLE thread;
    int state;

    Mod_Lock();
    if (mod_scan.state == NETDIRECT_MOD_IDLE || _stricmp(mod_scan.dir, dir) != 0) {
        if (mod_scan.state == NETDIRECT_MOD_BUSY) {
            Mod_Unlock();
            return NETDIRECT_MOD_BUSY;   // another folder is being read; ask again
        }
        memset(&mod_scan, 0, sizeof(mod_scan));
        Mod_Copy(mod_scan.dir, (int)sizeof(mod_scan.dir), dir);
        mod_scan.state = NETDIRECT_MOD_BUSY;
        thread = CreateThread(0, 0, Mod_ScanThread, 0, 0, 0);
        if (thread == 0) {
            Mod_Copy(mod_scan.error, (int)sizeof(mod_scan.error), "could not start a worker thread");
            mod_scan.state = NETDIRECT_MOD_FAILED;
        } else {
            CloseHandle(thread);
        }
    }
    state = mod_scan.state;
    if (state == NETDIRECT_MOD_DONE) {
        Mod_Copy(hash, NETDIRECT_MOD_HASH, mod_scan.hash);
        Mod_Copy(lines, linesSize, mod_scan.lines);
    } else if (state == NETDIRECT_MOD_FAILED) {
        Mod_Copy(error, errorSize, mod_scan.error);
    }
    Mod_Unlock();
    return state;
}

// A file of dir whose SHA-256 a finished scan already knows (no second read of a big file).
static int Mod_ScanKnows(const char *dir, const char *name, const char *sizeText, char *hex)
{
    char key[80];
    const char *at;
    int found = 0;

    _snprintf(key, sizeof(key) - 1, "%s %s ", name, sizeText);
    key[sizeof(key) - 1] = '\0';
    Mod_Lock();
    if (mod_scan.state == NETDIRECT_MOD_DONE && _stricmp(mod_scan.dir, dir) == 0) {
        for (at = mod_scan.lines; at != 0 && *at != '\0'; at = strchr(at, '\n'), at = at != 0 ? at + 1 : 0) {
            if (strncmp(at, key, strlen(key)) == 0) {
                memcpy(hex, at + strlen(key), 64);
                hex[64] = '\0';
                found = 1;
                break;
            }
        }
    }
    Mod_Unlock();
    return found;
}

// ---------------------------------------------------------------------------
// The join's job: compare, then download
// ---------------------------------------------------------------------------
typedef struct ModEntry {
    char name[48];
    char sizeText[24];
    ModSize size;
    char sha[65];
    int need;
} ModEntry;

static struct {
    NetDirectModJob pub;
    char mod[48];
    char dir[300];
    char url[NETDIRECT_MOD_URL + 1];
    char lines[NETDIRECT_MOD_LIST];
    volatile LONG cancel;
    DWORD start;
} mod_job;

static ModEntry mod_entries[NETDIRECT_MOD_MAX_FILES];   // one job at a time
static unsigned char mod_jobBuffer[MOD_CHUNK];
static char mod_jobHeaders[MOD_HEADER_MAX + 1];

static void Mod_JobError(const char *text)
{
    Mod_Lock();
    Mod_Copy(mod_job.pub.error, (int)sizeof(mod_job.pub.error), text);
    Mod_Unlock();
}

static void Mod_JobProgress(double bytes)
{
    DWORD ms = GetTickCount() - mod_job.start;

    Mod_Lock();
    mod_job.pub.doneBytes += bytes;
    mod_job.pub.bytesPerSecond = ms > 250 ? mod_job.pub.doneBytes * 1000.0 / ms : 0.0;
    Mod_Unlock();
}

static void Mod_FinishJob(int state)
{
    Mod_Lock();
    mod_job.pub.state = state;
    mod_job.pub.file[0] = '\0';
    Mod_Unlock();
}

// "<name> <size> <sha256>" lines -> mod_entries; -1 when any line is not one.
static int Mod_ParseList(const char *lines)
{
    const char *at = lines;
    const char *end;
    const char *sp1;
    const char *sp2;
    ModEntry *e;
    int count = 0;
    int n;
    int i;

    while (*at != '\0') {
        end = strchr(at, '\n');
        n = end != 0 ? (int)(end - at) : (int)strlen(at);
        if (n > 0) {
            if (count == NETDIRECT_MOD_MAX_FILES) {
                return -1;
            }
            e = &mod_entries[count];
            memset(e, 0, sizeof(*e));
            sp1 = (const char *)memchr(at, ' ', (size_t)n);
            sp2 = sp1 != 0 ? (const char *)memchr(sp1 + 1, ' ', (size_t)(at + n - sp1 - 1)) : 0;
            if (sp2 == 0 || sp1 - at >= (int)sizeof(e->name) || sp2 - sp1 - 1 >= (int)sizeof(e->sizeText) ||
                at + n - sp2 - 1 != 64) {
                return -1;
            }
            memcpy(e->name, at, (size_t)(sp1 - at));
            memcpy(e->sizeText, sp1 + 1, (size_t)(sp2 - sp1 - 1));
            memcpy(e->sha, sp2 + 1, 64);
            if (!Mod_ValidFile(e->name) || !Mod_ParseSize(e->sizeText, &e->size)) {
                return -1;
            }
            for (i = 0; i < 64; ++i) {
                if (!((e->sha[i] >= '0' && e->sha[i] <= '9') || (e->sha[i] >= 'a' && e->sha[i] <= 'f'))) {
                    return -1;
                }
            }
            ++count;
        }
        at += n + (end != 0 ? 1 : 0);
    }
    return count > 0 ? count : -1;
}

// The value of a header (lower-case name with the colon) in a header block, "" when absent.
static void Mod_Header(const char *headers, const char *name, char *out, int size)
{
    const char *at;
    int n;

    out[0] = '\0';
    for (at = headers; (at = strstr(at, "\r\n")) != 0;) {
        at += 2;
        if (Mod_StartsWith(at, name)) {
            at += strlen(name);
            while (*at == ' ' || *at == '\t') {
                ++at;
            }
            for (n = 0; at[n] != '\0' && at[n] != '\r' && n < size - 1; ++n) {
                out[n] = at[n];
            }
            out[n] = '\0';
            return;
        }
    }
}

// A TCP connection to the download host, as UPnP opens one (net_direct_nat.cpp, Nat_Http).
static SOCKET Mod_Connect(const ModUrl *u)
{
    SOCKET s;
    sockaddr_in addr;
    unsigned int ip;
    u_long nonBlocking = 1;
    fd_set writeSet;
    fd_set errorSet;
    timeval timeout;
    DWORD ioTimeout = MOD_HTTP_TIMEOUT_MS;

    if (!NetDirectSock_Resolve(u->host, &ip)) {
        return INVALID_SOCKET;
    }
    s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (s == INVALID_SOCKET) {
        return INVALID_SOCKET;
    }
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = ip;
    addr.sin_port = htons(u->port);
    ioctlsocket(s, FIONBIO, &nonBlocking);
    connect(s, (const sockaddr *)&addr, sizeof(addr));
    FD_ZERO(&writeSet);
    FD_ZERO(&errorSet);
    FD_SET(s, &writeSet);
    FD_SET(s, &errorSet);
    timeout.tv_sec = MOD_HTTP_TIMEOUT_MS / 1000;
    timeout.tv_usec = 0;
    if (select(0, 0, &writeSet, &errorSet, &timeout) <= 0 || !FD_ISSET(s, &writeSet)) {
        closesocket(s);
        return INVALID_SOCKET;
    }
    nonBlocking = 0;
    ioctlsocket(s, FIONBIO, &nonBlocking);
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, (const char *)&ioTimeout, sizeof(ioTimeout));
    setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, (const char *)&ioTimeout, sizeof(ioTimeout));
    return s;
}

// GET <link>mods/<mod>/<name> into partPath, checked against the host's size and SHA-256 as it arrives.
static int Mod_Download(const ModUrl *u, const ModEntry *e, const char *partPath)
{
    char error[160];
    char request[512];
    char value[64];
    char hex[65];
    char *body = 0;
    ModSize got = 0;
    ModSize take;
    ModSha256 sha;
    SOCKET s;
    FILE *out = 0;
    int used = 0;
    int sent;
    int n;
    int status;
    int ok = 0;

    error[0] = '\0';
    s = Mod_Connect(u);
    if (s == INVALID_SOCKET) {
        _snprintf(error, sizeof(error) - 1, "could not reach the download host %s:%u", u->host, (unsigned)u->port);
        goto done;
    }
    if (u->port != 80) {
        n = _snprintf(request, sizeof(request) - 1,
                      "GET %smods/%s/%s HTTP/1.1\r\nHost: %s:%u\r\nUser-Agent: T6-Rebuild-UNC\r\n"
                      "Accept-Encoding: identity\r\nConnection: close\r\n\r\n",
                      u->path, mod_job.mod, e->name, u->host, (unsigned)u->port);
    } else {
        n = _snprintf(request, sizeof(request) - 1,
                      "GET %smods/%s/%s HTTP/1.1\r\nHost: %s\r\nUser-Agent: T6-Rebuild-UNC\r\n"
                      "Accept-Encoding: identity\r\nConnection: close\r\n\r\n",
                      u->path, mod_job.mod, e->name, u->host);
    }
    for (used = 0; n > 0 && used < n; used += sent) {
        sent = send(s, request + used, n - used, 0);
        if (sent <= 0) {
            break;
        }
    }
    if (n <= 0 || used < n) {
        Mod_Copy(error, (int)sizeof(error), "could not send the download request");
        goto done;
    }
    // The status line and headers, up to the blank line.
    used = 0;
    while (body == 0) {
        if (used >= MOD_HEADER_MAX) {
            Mod_Copy(error, (int)sizeof(error), "the web server's answer has no end of headers");
            goto done;
        }
        n = recv(s, mod_jobHeaders + used, MOD_HEADER_MAX - used, 0);
        if (n <= 0) {
            _snprintf(error, sizeof(error) - 1, "the web server at %s did not answer for %s", u->host, e->name);
            goto done;
        }
        used += n;
        mod_jobHeaders[used] = '\0';
        body = strstr(mod_jobHeaders, "\r\n\r\n");
    }
    body += 4;
    n = used - (int)(body - mod_jobHeaders);   // the body bytes that came with the headers
    status = (Mod_StartsWith(mod_jobHeaders, "HTTP/1.") && used > 12) ? atoi(mod_jobHeaders + 9) : 0;
    if (status != 200) {
        _snprintf(error, sizeof(error) - 1, "the download link answered %d for %s%s", status, e->name,
                  status >= 300 && status < 400 ? " (a redirect; it must point at the files themselves)" : "");
        goto done;
    }
    body[-2] = '\0';   // the header block alone, for Mod_Header (the body bytes start at body)
    Mod_Header(mod_jobHeaders, "transfer-encoding:", value, (int)sizeof(value));
    if (value[0] != '\0' && _stricmp(value, "identity") != 0) {
        _snprintf(error, sizeof(error) - 1, "the web server sends %s in pieces (%s); not supported", e->name, value);
        goto done;
    }
    Mod_Header(mod_jobHeaders, "content-encoding:", value, (int)sizeof(value));
    if (value[0] != '\0' && _stricmp(value, "identity") != 0) {
        _snprintf(error, sizeof(error) - 1, "the web server compresses %s (%s); not supported", e->name, value);
        goto done;
    }
    Mod_Header(mod_jobHeaders, "content-length:", value, (int)sizeof(value));
    if (value[0] != '\0' && strcmp(value, e->sizeText) != 0) {
        _snprintf(error, sizeof(error) - 1, "%s on the web server is %s bytes, the host's is %s (an older copy?)",
                  e->name, value, e->sizeText);
        goto done;
    }
    out = fopen(partPath, "wb");
    if (out == 0) {
        _snprintf(error, sizeof(error) - 1, "could not write %s", partPath);
        goto done;
    }
    Sha256_Init(&sha);
    for (;;) {
        take = (ModSize)n;
        if (take > e->size - got) {
            take = e->size - got;   // a server that sends more: the rest is not the file
        }
        if (take > 0) {
            if (fwrite(body, 1, (unsigned)take, out) != (unsigned)take) {
                _snprintf(error, sizeof(error) - 1, "could not write %s (disk full?)", partPath);
                goto done;
            }
            Sha256_Add(&sha, body, (unsigned int)take);
            got += take;
            Mod_JobProgress((double)take);
        }
        if (got >= e->size) {
            break;
        }
        if (mod_job.cancel != 0) {
            Mod_Copy(error, (int)sizeof(error), "cancelled");
            goto done;
        }
        n = recv(s, (char *)mod_jobBuffer, MOD_CHUNK, 0);
        if (n <= 0) {
            _snprintf(error, sizeof(error) - 1, "the download of %s stopped at %.1f of %.1f MB", e->name,
                      (double)got / 1048576.0, (double)e->size / 1048576.0);
            goto done;
        }
        body = (char *)mod_jobBuffer;
    }
    n = fclose(out);
    out = 0;
    if (n != 0) {
        _snprintf(error, sizeof(error) - 1, "could not write %s (disk full?)", partPath);
        goto done;
    }
    Sha256_End(&sha, hex);
    if (strcmp(hex, e->sha) != 0) {
        _snprintf(error, sizeof(error) - 1, "%s from the web server is not the host's copy (its SHA-256 differs)", e->name);
        goto done;
    }
    ok = 1;

done:
    if (out != 0) {
        fclose(out);
    }
    if (s != INVALID_SOCKET) {
        closesocket(s);
    }
    if (!ok) {
        DeleteFileA(partPath);
        error[sizeof(error) - 1] = '\0';
        Mod_JobError(error);
    }
    return ok;
}

static void Mod_DeleteParts(int count)
{
    char part[370];
    int i;

    for (i = 0; i < count; ++i) {
        if (mod_entries[i].need) {
            _snprintf(part, sizeof(part) - 1, "%s\\%s.part", mod_job.dir, mod_entries[i].name);
            part[sizeof(part) - 1] = '\0';
            DeleteFileA(part);
        }
    }
}

static DWORD WINAPI Mod_JobThread(LPVOID)
{
    char path[360];
    char part[370];
    char hex[65];
    char error[128];
    char parent[300];
    char *slash;
    ModSize size;
    double needBytes = 0.0;
    int needFiles = 0;
    int count;
    int i;
    ModUrl u;
    const char *problem;

    count = Mod_ParseList(mod_job.lines);
    if (count < 0) {
        Mod_JobError("its host's file list is not usable");
        Mod_FinishJob(NETDIRECT_MOD_FAILED);
        return 0;
    }
    // Compare: a file this folder lacks, or has with another size or SHA-256, is needed.
    for (i = 0; i < count; ++i) {
        _snprintf(path, sizeof(path) - 1, "%s\\%s", mod_job.dir, mod_entries[i].name);
        path[sizeof(path) - 1] = '\0';
        Mod_Lock();
        Mod_Copy(mod_job.pub.file, (int)sizeof(mod_job.pub.file), mod_entries[i].name);
        Mod_Unlock();
        mod_entries[i].need = 1;
        if (Mod_FileSize(path, &size) && size == mod_entries[i].size) {
            if (Mod_ScanKnows(mod_job.dir, mod_entries[i].name, mod_entries[i].sizeText, hex) ||
                Mod_HashFile(path, mod_jobBuffer, &size, hex, &mod_job.cancel, error, (int)sizeof(error))) {
                mod_entries[i].need = strcmp(hex, mod_entries[i].sha) != 0;
            } else if (mod_job.cancel != 0) {
                Mod_JobError("cancelled");
                Mod_FinishJob(NETDIRECT_MOD_FAILED);
                return 0;
            }
        }
        if (mod_entries[i].need) {
            ++needFiles;
            needBytes += (double)mod_entries[i].size;
        }
    }
    Mod_Lock();
    mod_job.pub.needFiles = needFiles;
    mod_job.pub.needBytes = needBytes;
    Mod_Unlock();
    if (!mod_job.pub.download || needFiles == 0) {
        Mod_FinishJob(NETDIRECT_MOD_DONE);
        return 0;
    }

    // Download into <name>.part, then put them all in place.
    problem = Mod_ParseUrl(mod_job.url, &u);
    if (problem[0] != '\0') {
        Mod_JobError(problem);
        Mod_FinishJob(NETDIRECT_MOD_FAILED);
        return 0;
    }
    Mod_Copy(parent, (int)sizeof(parent), mod_job.dir);
    slash = strrchr(parent, '\\');
    if (slash != 0) {
        *slash = '\0';
        CreateDirectoryA(parent, 0);   // <install>\mods
    }
    CreateDirectoryA(mod_job.dir, 0);
    mod_job.start = GetTickCount();
    for (i = 0; i < count; ++i) {
        if (!mod_entries[i].need) {
            continue;
        }
        Mod_Lock();
        Mod_Copy(mod_job.pub.file, (int)sizeof(mod_job.pub.file), mod_entries[i].name);
        Mod_Unlock();
        _snprintf(part, sizeof(part) - 1, "%s\\%s.part", mod_job.dir, mod_entries[i].name);
        part[sizeof(part) - 1] = '\0';
        if (!Mod_Download(&u, &mod_entries[i], part)) {
            Mod_DeleteParts(i);
            Mod_FinishJob(NETDIRECT_MOD_FAILED);
            return 0;
        }
        Mod_Lock();
        ++mod_job.pub.doneFiles;
        Mod_Unlock();
    }
    for (i = 0; i < count; ++i) {
        if (!mod_entries[i].need) {
            continue;
        }
        _snprintf(path, sizeof(path) - 1, "%s\\%s", mod_job.dir, mod_entries[i].name);
        _snprintf(part, sizeof(part) - 1, "%s\\%s.part", mod_job.dir, mod_entries[i].name);
        path[sizeof(path) - 1] = '\0';
        part[sizeof(part) - 1] = '\0';
        if (!MoveFileExA(part, path, MOVEFILE_REPLACE_EXISTING)) {
            _snprintf(error, sizeof(error) - 1, "could not put %s in place (is another game using it?)",
                      mod_entries[i].name);
            error[sizeof(error) - 1] = '\0';
            Mod_DeleteParts(count);
            Mod_JobError(error);
            Mod_FinishJob(NETDIRECT_MOD_FAILED);
            return 0;
        }
    }
    Mod_Lock();
    if (_stricmp(mod_scan.dir, mod_job.dir) == 0 && mod_scan.state != NETDIRECT_MOD_BUSY) {
        memset(&mod_scan, 0, sizeof(mod_scan));   // the folder changed
    }
    Mod_Unlock();
    Mod_FinishJob(NETDIRECT_MOD_DONE);
    return 0;
}

extern "C" int NetDirectMod_Start(const char *mod, const char *dir, const char *baseUrl, const char *lines, int download)
{
    HANDLE thread;

    Mod_Lock();
    if (mod_job.pub.state == NETDIRECT_MOD_BUSY) {
        Mod_Unlock();
        return 0;
    }
    memset(&mod_job, 0, sizeof(mod_job));
    Mod_Copy(mod_job.mod, (int)sizeof(mod_job.mod), mod);
    Mod_Copy(mod_job.dir, (int)sizeof(mod_job.dir), dir);
    Mod_Copy(mod_job.url, (int)sizeof(mod_job.url), baseUrl);
    Mod_Copy(mod_job.lines, (int)sizeof(mod_job.lines), lines);
    mod_job.pub.download = download;
    mod_job.pub.state = NETDIRECT_MOD_BUSY;
    if (!NetDirectMod_ValidName(mod)) {
        Mod_Copy(mod_job.pub.error, (int)sizeof(mod_job.pub.error), "its mod name is not a usable folder name");
        mod_job.pub.state = NETDIRECT_MOD_FAILED;
        Mod_Unlock();
        return 1;
    }
    Mod_Unlock();
    thread = CreateThread(0, 0, Mod_JobThread, 0, 0, 0);
    if (thread == 0) {
        Mod_JobError("could not start a worker thread");
        Mod_FinishJob(NETDIRECT_MOD_FAILED);
        return 1;
    }
    CloseHandle(thread);
    return 1;
}

extern "C" void NetDirectMod_GetJob(NetDirectModJob *out)
{
    Mod_Lock();
    *out = mod_job.pub;
    Mod_Unlock();
}

extern "C" void NetDirectMod_Cancel(void)
{
    InterlockedExchange(&mod_job.cancel, 1);
}

void NetDirectMod_Hmac16(const unsigned char *key, const void *data, unsigned length,
                         unsigned char *tag)
{
    unsigned char innerPad[64], outerPad[64], inner[32];
    for (unsigned i = 0; i < 64; ++i) {
        const unsigned char byte = i < 16 ? key[i] : 0;
        innerPad[i] = byte ^ 0x36;
        outerPad[i] = byte ^ 0x5c;
    }
    ModSha256 sha;
    Sha256_Init(&sha);
    Sha256_Add(&sha, innerPad, sizeof(innerPad));
    Sha256_Add(&sha, data, length);
    Sha256_Digest(&sha, inner);
    Sha256_Init(&sha);
    Sha256_Add(&sha, outerPad, sizeof(outerPad));
    Sha256_Add(&sha, inner, sizeof(inner));
    unsigned char digest[32];
    Sha256_Digest(&sha, digest);
    memcpy(tag, digest, 16);
}

#endif
