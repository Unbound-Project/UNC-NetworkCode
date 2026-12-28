#include "unc_badges.h"
/* Advertise available content in the PC connect and userinfo messages. The
 * flags describe map packs. A weapon item number is not a content-pack bit. */
#include "endpoint.h"
extern volatile U32 active, stage, session_modes;
extern int join_local, is_server_running(void), Sys_IsMainThread(void);
extern U32 Sys_Milliseconds(void);
extern U8 client_ui[];
extern const U8 unc_native_pack_metadata[];
extern U32 unc_native_userinfo_modified;
extern const char *unc_native_info_string(int local, int mask);
extern void saved_info(char *, const char *, const char *);
extern const char *unc_rank_token(void);   /* F121: ur1.<level>.<prestige> of UNC's earned profile, or 0 (unc_progress.c) */
extern void Dvar_SetFromStringByName(const char *, const char *), pc_log_write(void);
extern int mm_pack_zone_available(const char *);

/* PC knownContentPackData rows 0..7 and 9 have the same bit values as
 * Cafe rows 0..8. PC-only bits have no native equivalent. */
#define BASE_MAPS 2u
#define SHARED_PACKS 0x81feu
#define PACK_ROWS 8
#define RECORD_BYTES 0x29c
#define AVAILABLE_BYTE 0x294

typedef struct {
    U32 bit;
    const char *files[6];
} Pack;

/* DLC0 and DLCZM0 are single-map packs. DLC1..DLC4 require the matching
 * pack loader and every shipped MP and Zombies map. Partial conversions do
 * not justify minting a whole pack. DLC5 and season pass require a native
 * record; no file-presence heuristic can identify those products. */
static const Pack install_proof[] = {
    {4, {"mp_nuketown_2020"}},
    {8, {"zm_nuked"}},
    {16, {"dlc1_load_mp", "mp_downhill", "mp_mirage", "mp_hydro", "mp_skate", "zm_highrise"}},
    {32, {"dlc2_load_mp", "mp_concert", "mp_magma", "mp_vertigo", "mp_studio", "zm_prison"}},
    {64, {"dlc3_load_mp", "mp_uplink", "mp_bridge", "mp_castaway", "mp_paintball", "zm_buried"}},
    {128, {"dlc4_load_mp", "mp_dig", "mp_frostbite", "mp_pod", "mp_takeoff", "zm_tomb"}},
};

static struct {
    int initialized, checked_after_load, transmitted, no_room;
    U32 native, installed, sent, next_poll;
} packs;
static char scratch[1024];

static U32 registered_packs(void) {
    U32 result = BASE_MAPS;
    /* Same records/conditions as retail Content_GetAvailableContentPacks
     * before its final OR with s_contentFakePackBits (which can be -1). */
    for (int i = 0; i < PACK_ROWS; ++i) {
        const U8 *r = unc_native_pack_metadata + i*RECORD_BYTES;
        U32 bit = *(const U32 *)r;
        if (r[AVAILABLE_BYTE] && bit && !(bit & (bit-1)) && (bit & SHARED_PACKS)) result |= bit;
    }
    return result;
}

static U32 installed_packs(U32 native) {
    U32 result = 0;
    for (unsigned i = 0; i < sizeof(install_proof)/sizeof(*install_proof); ++i) {
        const Pack *p = install_proof+i;
        if (native & p->bit) continue;
        int all = 1;
        for (int j=0; j<6 && p->files[j]; ++j) {
            if (!mm_pack_zone_available(p->files[j])) { all=0; break; }
        }
        if (all) result |= p->bit;
    }
    return result;
}

static char *unsigned_text(char *buf,U32 v) {
    char t[12];int i=0,j=0;
    do {t[i++]=(char)('0'+v%10);v/=10;} while(v);
    while(i)buf[j++]=t[--i];buf[j]=0;return buf;
}
static void report(U32 sent,const char *reason) {
    char t[12];
    Dvar_SetFromStringByName("ub_pc_content_native",unsigned_text(t,packs.native));
    Dvar_SetFromStringByName("ub_pc_content_installed",unsigned_text(t,packs.installed));
    Dvar_SetFromStringByName("ub_pc_content_sent",unsigned_text(t,sent));
    Dvar_SetFromStringByName("ub_pc_content_info",reason);
    pc_log_write();
}
static int eligible(int local) {
    return active && stage == 2 && !(session_modes & (4u|16u)) && local == join_local &&
           local >= 0 && local < 4 && Sys_IsMainThread() && !is_server_running();
}

/* All three callers request the retail 1024-byte info string with mask 2.
 * Build in private scratch, without changing the stock buffer. Reserve space
 * for the extra connect fields the retail caller appends immediately after
 * this call. Re-running the native info builder must be possible unchanged. */
static const char *ranked_info_string(int local,int mask) {
    const char *original = unc_native_info_string(local,mask);
    if (mask!=2 || !eligible(local) || !original || !*original) return original;
    U32 len=0;
    while (len<sizeof(scratch) && original[len]) ++len;
    if (len+sizeof("\\availableMapPackFlags\\4294967295")+192u >= sizeof(scratch)) {
        if (!packs.no_room) { packs.no_room=1; report(0,"native_userinfo_no_headroom"); }
        return original;
    }
    U32 current = registered_packs();
    if (!packs.initialized) {
        packs.installed=installed_packs(current);
        packs.initialized=1;
        packs.next_poll=Sys_Milliseconds()+2000;
    }
    packs.native=current;
    packs.no_room=0;
    U32 encoded=current|packs.installed;
    for (U32 i=0;i<=len;++i) scratch[i]=original[i];
    char t[12]; saved_info(scratch,"availableMapPackFlags",unsigned_text(t,encoded));
    { const char *rank = unc_rank_token(); if (rank) saved_info(scratch,"uncRank",rank); }   /* F121: the rank others see, as the Windows build sends it */
    if (!packs.transmitted || encoded!=packs.sent) report(encoded,"userinfo_available_map_packs");
    packs.sent=encoded;packs.transmitted=1;
    return scratch;
}

const char *unc_client_info_string(int local,int mask) {
    return unc_badge_userinfo(local,mask,ranked_info_string(local,mask));
}

void unc_client_info_frame(void) {
    if (!packs.initialized && !packs.transmitted && !packs.no_room) return;
    /* Called by the main frame only. A new stage/attempt gets a fresh file
     * census. Normal online, local, host, and Zombies never add pack/rank fields. */
    if (!eligible(join_local)) {
        packs.initialized=packs.checked_after_load=packs.transmitted=packs.no_room=0;
        packs.native=packs.installed=packs.sent=0;
        return;
    }
    if (!packs.initialized || packs.no_room) return;
    U32 now=Sys_Milliseconds();
    if ((int)(now-packs.next_poll)<0) return;
    packs.next_poll=now+2000;
    U32 current=registered_packs();int state=*(const int *)(client_ui+join_local*0x464+8);
    /* Mounts can finish during the first map load. One post-load recheck,
     * never filesystem reads per frame or on every userinfo packet. */
    if (state>=8 && !packs.checked_after_load) {
        packs.installed=installed_packs(current);
        packs.checked_after_load=1;
    }
    packs.native=current;
    if (packs.transmitted && state>=5 && (current|packs.installed)!=packs.sent)
        __atomic_fetch_or(&unc_native_userinfo_modified,2u,__ATOMIC_RELAXED); /* native CL_CheckUserinfo sends it */
}
