#include <stdio.h>
// Keep stable buffers because LUI DDL userdata holds their addresses. Earned
// classes and sandbox classes have independent files, for each game mode.
struct UNCProfile {
    unsigned char bytes[0xc400];
    unsigned char saved[0xc400];
    char path[1024];
    bool loaded;
    bool writable;
    size_t size;
    int version;
    HANDLE writer;
};
extern "C" void UNC_FlushLocalStats(void);
static UNCProfile s_uncProfiles[7];

extern "C" unsigned char *UNC_LocalStats(int sandbox, int version, void (*initialize)(unsigned char *))
{
    if ((unsigned)sandbox >= 7) return NULL;
    UNCProfile &p = s_uncProfiles[sandbox];
    if (p.loaded) return p.version == version ? p.bytes : NULL;
    p.loaded = true;
    p.version = version;
    p.size = sandbox == 6 ? 1 : sandbox >= 4 ? 1000 : sandbox >= 2 ? 0x3800 : sizeof(p.bytes);
    if (initialize) initialize(p.bytes);
    const char *base = getenv("LOCALAPPDATA");
    char dir[900];
    if (!base || strlen(base) + 24 >= sizeof(dir)) return p.bytes;
    sprintf(dir, "%s\\UNC-BO2", base);
    if (!CreateDirectoryA(dir, NULL) && GetLastError() != ERROR_ALREADY_EXISTS) return p.bytes;
#if BO2_ZM
    const char *mode = "zm";
#else
    const char *mode = "mp";
#endif
    static const char *const profiles[] = {
        "earned", "unlock-all", "earned-classes", "unlock-all-classes",
        "earned-systemlink-classes", "unlock-all-systemlink-classes", "preferences"
    };
    // CLASSRESET-20261216: the class files (slots 2-5) carry a generation, "-r2". Builds before weapon levels had
    // everything unlocked everywhere, so their classes hold attachments and items that are now locked; this build
    // starts every class from the defaults once, in a new file, and the old one stays as it was (a backup, and
    // still the file an older build reads). Raise the generation to reset every class again.
    const char *generation = sandbox >= 2 && sandbox <= 5 ? "-r2" : "";
    sprintf(p.path, "%s\\%s-%s-v%d%s.ddl", dir, mode, profiles[sandbox], p.version, generation);
    char lockPath[1040];
    sprintf(lockPath, "%s.lock", p.path);
    // One writer per local profile. A second client can still read the last complete save.
    p.writer = CreateFileA(lockPath, GENERIC_WRITE, FILE_SHARE_READ, NULL, OPEN_ALWAYS,
                           FILE_ATTRIBUTE_NORMAL, NULL);
    FILE *f = fopen(p.path, "rb");
    if (f) {
        bool valid = fread(p.saved, 1, p.size, f) == p.size && fgetc(f) == EOF && !ferror(f);
        fclose(f);
        if (!valid) {
            OutputDebugStringA("UNC local stats file is damaged; preserving original.\n");
            return p.bytes;
        }
        memcpy(p.bytes, p.saved, p.size);
    } else if (GetFileAttributesA(p.path) != INVALID_FILE_ATTRIBUTES || GetLastError() != ERROR_FILE_NOT_FOUND) {
        return p.bytes;
    }
    atexit(UNC_FlushLocalStats);
    p.writable = p.writer != INVALID_HANDLE_VALUE;
    return p.bytes;
}

extern "C" void UNC_FlushLocalStats(void)
{
    for (int i = 0; i < 7; ++i) {
        UNCProfile &p = s_uncProfiles[i];
        if (!p.writable || memcmp(p.bytes, p.saved, p.size) == 0) continue;
        char tmp[1100];
        sprintf(tmp, "%s.%lu.tmp", p.path, (unsigned long)GetCurrentProcessId());
        FILE *f = fopen(tmp, "wb");
        if (!f) continue;
        bool ok = fwrite(p.bytes, 1, p.size, f) == p.size;
        ok = fclose(f) == 0 && ok;
        if (ok && MoveFileExA(tmp, p.path, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
            memcpy(p.saved, p.bytes, p.size);
        } else {
            DeleteFileA(tmp);
        }
    }
}
