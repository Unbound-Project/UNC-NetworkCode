#ifndef UNC_PROGRESS_LOG_H
#define UNC_PROGRESS_LOG_H

/* NOT RETAIL (progress P0, 2026-12-04): read-only trace of the progression seams
   (RANK/PLEVEL/RANKXP, unlock all / unlock tokens, DLC, challenges). It only prints:
   every value it reports is the one the caller already used, and nothing here decides
   anything or stores anything. Included by the client seams and the settings that read
   them, so the origin in each line is the engine function that made the read.

   ui_unc_progressLog: 0 off; 1 (default) each read site once and again when its answer
   changes; 2 every read. Not archived: a restart goes back to 1.
   Each line goes to the console and to jf_diag.txt (which survives the process), as
   "[unc-progress] <origin> <key>=<value>".
   The per-site table is per translation unit (these helpers are static): the origin and
   key strings are literals at the call site, so the identity is the call site itself. */

#if BO2_NOT_RETAIL

#define UNCPL_MAX_SITES 256
#define UNCPL_TEXT_SIZE 96

typedef struct uncpl_site_s {
    const void *origin;
    const void *key;
    int kind;                       /* 0 unused, 1 int, 2 text */
    int value;
    char text[UNCPL_TEXT_SIZE];
} uncpl_site_t;

static uncpl_site_t uncpl_sites[UNCPL_MAX_SITES];
static int uncpl_siteCount;
static int uncpl_siteFull;

static inline int uncpl_textSame(const char *a, const char *b)
{
    if (a == 0 || b == 0) {
        return a == b;
    }
    while (*a != 0 && *a == *b) {
        ++a;
        ++b;
    }
    return *a == *b;
}

static inline void uncpl_textCopy(char *dst, int size, const char *src)
{
    int i = 0;
    if (size <= 0) {
        return;
    }
    if (src != 0) {
        while (src[i] != 0 && i < size - 1) {
            dst[i] = src[i];
            ++i;
        }
    }
    dst[i] = 0;
}

static inline int uncpl_level(void)
{
    static dvar_t *dvar;
    if (dvar == (dvar_t *)0) {
        dvar = _Dvar_RegisterInt((char *)"ui_unc_progressLog", 1, 0, 2, 0,
                                 (char *)"NOT RETAIL: progression read log. 0 off; 1 each read site when its answer changes (default); 2 every read");
    }
    return dvar != (dvar_t *)0 ? Dvar_GetInt(dvar) : 0;
}

static inline uncpl_site_t *uncpl_site(const void *origin, const void *key)
{
    int i;
    for (i = 0; i < uncpl_siteCount; ++i) {
        if (uncpl_sites[i].origin == origin && uncpl_sites[i].key == key) {
            return &uncpl_sites[i];
        }
    }
    if (uncpl_siteCount >= UNCPL_MAX_SITES) {
        if (!uncpl_siteFull) {
            uncpl_siteFull = 1;
            Com_Printf(0, (char *)"[unc-progress] log table full (%d read sites); later read sites stay untraced\n",
                       UNCPL_MAX_SITES);
        }
        return 0;
    }
    uncpl_sites[uncpl_siteCount].origin = origin;
    uncpl_sites[uncpl_siteCount].key = key;
    uncpl_sites[uncpl_siteCount].kind = 0;
    uncpl_sites[uncpl_siteCount].value = 0;
    uncpl_sites[uncpl_siteCount].text[0] = 0;
    return &uncpl_sites[uncpl_siteCount++];
}

static inline void uncpl_emit(const char *line)
{
    Com_Printf(0, (char *)"%s\n", line);
#if defined(_WIN32) && !defined(T6_NX)
    {
        extern void JF_DiagWriteString(const char *text);
        JF_DiagWriteString(line);
    }
#endif
}

static inline void UNC_ProgressLogInt_NotRetail(const char *origin, const char *key, int value)
{
    const int level = uncpl_level();
    uncpl_site_t *site;
    char line[192];
    if (level <= 0) {
        return;
    }
    site = uncpl_site(origin, key);
    if (site == 0) {
        return;
    }
    if (level < 2 && site->kind == 1 && site->value == value) {
        return;
    }
    site->kind = 1;
    site->value = value;
    Com_sprintf(line, (int)sizeof(line), (char *)"[unc-progress] %s %s=%d", origin, key, value);
    uncpl_emit(line);
}

static inline void UNC_ProgressLogText_NotRetail(const char *origin, const char *key, const char *text)
{
    const int level = uncpl_level();
    uncpl_site_t *site;
    char line[256];
    if (level <= 0) {
        return;
    }
    if (text == 0) {
        text = "(null)";
    }
    site = uncpl_site(origin, key);
    if (site == 0) {
        return;
    }
    if (level < 2 && site->kind == 2 && uncpl_textSame(site->text, text)) {
        return;
    }
    site->kind = 2;
    uncpl_textCopy(site->text, UNCPL_TEXT_SIZE, text);
    Com_sprintf(line, (int)sizeof(line), (char *)"[unc-progress] %s %s=%s", origin, key, text);
    uncpl_emit(line);
}

#endif /* BO2_NOT_RETAIL */

#endif /* UNC_PROGRESS_LOG_H */
