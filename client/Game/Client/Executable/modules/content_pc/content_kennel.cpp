#include "full_prelude.h"
#include "client_kennel.h"

/* Project Kennel: native optional content (gametype k9), never an fs_game mod.
   The Switch build ships it as kennel_game.*; the PC content pack (the launcher
   installs it from project-kennel/) names the same zone kennel.*. Both are
   level-shared zones loaded as a dependency of the map, plus a frontend zone
   and one sound bank. */
#if !BO2_ZM
#if defined(T6_NX)
#define KENNEL_GAME_ZONE "kennel_game"
#define KENNEL_GAME_FF "zone/all/kennel_game.ff"
#define KENNEL_GAME_IPAK "zone/all/kennel_game.ipak"
#define KENNEL_WEAPONS_IPAK "zone/all/kennel_weapons_reference.ipak"
#define KENNEL_READY_MARKER "zone/all/kennel.ready"
#else
#define KENNEL_GAME_ZONE "kennel"
#define KENNEL_GAME_FF "zone/all/kennel.ff"
#define KENNEL_GAME_IPAK "zone/all/kennel.ipak"
#define KENNEL_WEAPONS_IPAK ""
#define KENNEL_READY_MARKER ""
#endif
#define KENNEL_FRONTEND_FF "zone/all/kennel_frontend.ff"
#define KENNEL_SOUND_SABL "sound/kennel_pc.all.sabl"
#define KENNEL_SOUND_SABS "sound/kennel_pc.all.sabs"

static char s_kennelPending[16];
static bool KennelFile(const char *path)
{
    const uint flags = (uint)GetFileAttributesA((char *)path);
    return flags != 0xffffffffu && (flags & 0x10u) == 0;
}
static bool KennelModActive() { return fs_gameDirVar && Dvar_GetString(fs_gameDirVar)[0]!=0; }
static bool KennelMode(const char *name) { return name && I_stricmp((char *)name,(char *)"k9") == 0; }
// The level CSC terminates with its VM and cannot run an end-of-level cleanup
// callback. Preserve only the presentation dvars it owns, never player volumes.
static const char *const s_kennelAtmosphereNames[]={
    "r_lightTweakSunLight", "r_lightTweakSunColor", "r_lightGridIntensity",
    "r_lightGridContrast", "r_skyColorTemp", "r_sky_intensity_factor0",
    "r_sky_intensity_factor1", "r_skyRotation", "cg_useColorControl",
    "cg_colorScale", "cg_colorSaturation", "cg_colorTemp",
    "r_filmUseTweaks", "r_filmTweakEnable", "r_lightGridEnableTweaks"
};
static char s_kennelAtmosphereValues[sizeof(s_kennelAtmosphereNames)/sizeof(s_kennelAtmosphereNames[0])][128];
static bool s_kennelAtmospherePresent[sizeof(s_kennelAtmosphereNames)/sizeof(s_kennelAtmosphereNames[0])];
static bool s_kennelAtmosphereSaved;
static void KennelSaveAtmosphere()
{
    if (s_kennelAtmosphereSaved) return;
    for (uint n=0;n<sizeof(s_kennelAtmosphereNames)/sizeof(s_kennelAtmosphereNames[0]);++n) {
        dvar_t *var=Dvar_FindVar((char *)s_kennelAtmosphereNames[n]);
        s_kennelAtmospherePresent[n]=var!=0;
        if (var) I_strncpyz(s_kennelAtmosphereValues[n],Dvar_GetVariantString(var),sizeof(s_kennelAtmosphereValues[n]));
    }
    s_kennelAtmosphereSaved=true;
}
static void KennelRestoreAtmosphere()
{
    if (!s_kennelAtmosphereSaved) return;
    s_kennelAtmosphereSaved=false;
    for (uint n=0;n<sizeof(s_kennelAtmosphereNames)/sizeof(s_kennelAtmosphereNames[0]);++n)
        if (s_kennelAtmospherePresent[n])
            Dvar_SetFromStringByName((char *)s_kennelAtmosphereNames[n],s_kennelAtmosphereValues[n]);
    Dvar_SetFromStringByName((char *)"ui_surv_atmosphere",(char *)"0");
    Dvar_SetFromStringByName((char *)"ui_surv_atmosphere_gen",(char *)"0");
    Dvar_SetFromStringByName((char *)"ui_surv_custom_audio",(char *)"0");
}

#endif

extern "C" bool Content_KennelIsZone(const char *name)
{
#if !BO2_ZM
    return name && (I_stricmp((char *)name,(char *)"kennel_frontend") == 0 ||
                    I_stricmp((char *)name,(char *)KENNEL_GAME_ZONE) == 0);
#else
    (void)name; return false;
#endif
}
extern "C" bool Content_KennelReady(void)
{
#if !BO2_ZM
    static const char *const required[] = {
        KENNEL_READY_MARKER, KENNEL_FRONTEND_FF, KENNEL_GAME_FF, KENNEL_GAME_IPAK,
        KENNEL_WEAPONS_IPAK, KENNEL_SOUND_SABL, KENNEL_SOUND_SABS
    };
    for (uint n=0;n<sizeof(required)/sizeof(required[0]);++n)
        if (required[n][0] && !KennelFile(required[n])) return false;
    return true;
#else
    return false;
#endif
}
extern "C" void Content_KennelRegisterGametype(void)
{
#if !BO2_ZM
    // Scr_ParseGameTypeList_FastFile loads the stock + gametype tables immediately
    // before SV_SetGametype validates g_gametype.  The content pack's k9 row is a
    // redundant asset (the stock table is already in memory), so without this the
    // server logs "g_gametype k9 is not a valid gametype, defaulting to dm" and
    // starts a free-for-all.  Register the row natively, after the parser and
    // before the validation, but only when the installed content is complete.
    if (!Content_KennelReady()) return;
    if (Scr_GetGameTypeNameForScript((char *)"k9") != (char *)0) return;
    const int n = g_scr_data.gametype.iNumGameTypes;
    const int cap = (int)(sizeof(g_scr_data.gametype.list) / sizeof(g_scr_data.gametype.list[0]));
    if (n < 0 || n >= cap) return;
    gameTypeScript_t *row = &g_scr_data.gametype.list[n];
    memset((uchar *)row, 0, (ulong)sizeof(*row));
    I_strncpyz(row->pszScript, (char *)"k9", sizeof(row->pszScript));
    I_strncpyz(row->pszName, (char *)"k9", sizeof(row->pszName));
    row->bTeamBased = 0;
    g_scr_data.gametype.iNumGameTypes = n + 1;
    Com_Printf(0,(char *)"[client] Project Kennel: gametype k9 registered\n");
#endif
}
extern "C" void Content_KennelPending(const char *gametype)
{
#if !BO2_ZM
    if (KennelModActive()) { s_kennelPending[0]=0; return; }
    I_strncpyz(s_kennelPending,gametype ? gametype : "",sizeof(s_kennelPending));
    Dvar_SetFromStringByName((char *)"ui_project_kennel",(char *)(KennelMode(gametype) ? "1" : "0"));
#else
    (void)gametype;
#endif
}
extern "C" bool Content_KennelPrepareZones(XZoneInfo *out, uint capacity, uint *count)
{
#if !BO2_ZM
    bool map=false;
    bool kennelMap=false;
    for (uint n=0;n<*count;++n) {
        if (out[n].name && (out[n].allocFlags & 0x48000) &&
            I_strnicmp(out[n].name,(char *)"mp_",3)==0) map=true;
        if (out[n].name && I_stricmp(out[n].name,(char *)KENNEL_GAME_ZONE)==0) kennelMap=true;
    }
    // The PC content's own map is `kennel` (not mp_*): the zone is already in
    // the request, so the mode only has to validate it.
    if (!map && !kennelMap) return false;
    KennelRestoreAtmosphere();
    if (KennelModActive()) { s_kennelPending[0]=0; return false; }
    const bool kennel=KennelMode(s_kennelPending[0] ? s_kennelPending : Dvar_GetString(g_gametype));
    Dvar_SetFromStringByName((char *)"ui_project_kennel",(char *)(kennel ? "1" : "0"));
    s_kennelPending[0]=0;
    if (kennelMap) {
        if (!kennel) return false;
        if (!Content_KennelReady()) {
            Com_Error(ERR_DROP,(char *)"Project Kennel content is incomplete: the launcher installs zone/all/kennel.ff, kennel.ipak, kennel_frontend.ff and sound/kennel_pc.all.sab*.");
            return false;
        }
        return true;
    }
    if (!kennel && !DB_IsZoneLoaded((char *)KENNEL_GAME_ZONE)) return false;
    if (*count>=capacity) { Com_Error(ERR_DROP,(char *)"Kennel dependency list is full"); return false; }
    XZoneInfo &zone=out[(*count)++];
    zone.name=kennel ? (char *)KENNEL_GAME_ZONE : (char *)0;
    zone.allocFlags=kennel ? 0x1000 : 0;
    zone.freeFlags=kennel ? 0 : 0x1000;
    if (kennel && !Content_KennelReady()) {
        Com_Error(ERR_DROP,(char *)"Project Kennel content is incomplete: the launcher installs zone/all/kennel.ff, kennel.ipak, kennel_frontend.ff and sound/kennel_pc.all.sab*.");
        return false;
    }
    // Level-shared dependency sorts before map/factions, and is synchronized
    // by the caller before any gametype precache or spawning can run.
    return kennel;
#else
    (void)out; (void)capacity; (void)count; return false;
#endif
}
extern "C" void Content_KennelValidate(void)
{
#if !BO2_ZM
    KennelSaveAtmosphere();
    static const char *const scripts[]={"maps/mp/gametypes/k9.gsc","clientscripts/mp/gametypes/k9.csc"};
    static const uchar magic[8]={0x80,'G','S','C',13,10,0,6};
    for (uint n=0;n<sizeof(scripts)/sizeof(scripts[0]);++n) {
        const XAssetHeader h=DB_FindXAssetHeader(ASSET_TYPE_SCRIPTPARSETREE,(char *)scripts[n],false,-1);
        bool compiled=h.scriptParseTree && h.scriptParseTree->len>=64 && h.scriptParseTree->buffer;
        for (uint k=0;compiled && k<sizeof(magic);++k)
            if (h.scriptParseTree->buffer[k]!=magic[k]) compiled=false;
        if (!compiled)
            Com_Error(ERR_DROP,(char *)"Project Kennel needs build-time compiled script '%s'",scripts[n]);
    }
    static const char *const weapons[]={"raygun_mark2_mp","raygun_mark2_upgraded_mp","zombie_perk_bottle_revive_mp"};
    for (uint n=0;n<sizeof(weapons)/sizeof(weapons[0]);++n) {
        const XAssetHeader h=DB_FindXAssetHeader(ASSET_TYPE_WEAPON,(char *)weapons[n],false,-1);
        if (!h.weapon || DB_IsXAssetDefault(ASSET_TYPE_WEAPON,(char *)weapons[n]))
            Com_Error(ERR_DROP,(char *)"Project Kennel requires weapon '%s' before precache",weapons[n]);
    }
#endif
}
extern "C" void Content_KennelLeaveLevel(void)
{
#if !BO2_ZM
    s_kennelPending[0]=0;
    KennelRestoreAtmosphere();
    Dvar_SetFromStringByName((char *)"ui_project_kennel",(char *)"0");
    if (DB_IsZoneLoaded((char *)KENNEL_GAME_ZONE)) {
        // Called after map/render/script teardown: free the remaining shared
        // level assets through the ordinary DB lifecycle, never raw free().
        XZoneInfo release={(char *)0,0,0x1000};
        DB_LoadXAssets(&release,1,1,0);
        Dvar_SetFromStringByName((char *)"ui_project_kennel",(char *)"0");
        Dvar_SetFromStringByName((char *)"ui_surv_enemies_left",(char *)"0");
    }
#endif
}
extern "C" void Content_KennelFrontend(void)
{
#if !BO2_ZM
    // DB_InitFrontendXAssets frees all previous UI-flag zones. Install the
    // native registry only AFTER it, like the existing globe/mod overlays.
    if (!KennelModActive() && Content_KennelReady() && !DB_IsZoneLoaded((char *)"kennel_frontend")) {
        XZoneInfo zone={(char *)"kennel_frontend",0x2000000,(int)0x80000000};
        DB_LoadXAssets(&zone,1,1,0);
        Com_Printf(0,(char *)"[client] Project Kennel: frontend zone loaded\n");
    }
#endif
}
