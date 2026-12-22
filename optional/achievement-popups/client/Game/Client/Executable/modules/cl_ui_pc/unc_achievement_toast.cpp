// ============================================================================
// NOT RETAIL (2026-12-13, rewritten 2026-12-15): the achievement popup over the HUD.
//
// The reference is the stock CHALLENGE COMPLETE notification, not the medal one:
// patch_mp/ui_mp/t6/hud/notificationpopups.lua, CoD.NotificationPopups.ChallengeCompleteNotify.
// That popup draws the placeholder medal "hud_medals_challenge" (170x170 design units, top centre,
// alpha 0.7), the name in the Condensed font at y=55 and the description in the Default font at
// y=87, both with a black shadow, in 200 ms / 2000 ms / 250 ms.
//
// The card itself is drawn by the HUD's own Lua (lui_cod_pc/lui_cod_init.cpp,
// LUI_InstallUNCAchievementPopup): it is one more entry of CoD.NotificationPopups' queue, so it
// waits for the medals already on screen and the medals wait for it -- two popups never overlap.
// This file only sends the event with the achievement's name and icon, and plays the sound when
// the card starts (Engine.UNCAchievementSound, called by that Lua).
//
// Called by live_steam_pc/live_steam_client.cpp (show) and cl_ui_pc/cl_ui_client.cpp (console).
// ============================================================================

#include "full_prelude.h"
#include "client_achievement_toast.h"

#if BO2_NOT_RETAIL // NOT RETAIL: achievement popup

// lui_cod_pc/lui_cod_t1_seam_client.cpp: the local client that owns the screen.
extern "C" int LUI_CoD_T1Seam_LocalClientsGetPrimary(void);
// The LUI event the HUD's notification queue reads (cl_ui_pc/cl_ui_client.cpp declares the same).
extern "C" {
extern struct lua_State *LUI_luaVM;                                                   // 03271530
int LUI_BeginEvent(const char *rootName, const char *eventName, struct lua_State *L); // 004d0cd0
void LUI_SetTableInt(const char *key, int value, struct lua_State *L);                // 006d39d0
void LUI_SetTableString(const char *key, const char *value, struct lua_State *L);     // 0066afa0
void LUI_EndEvent(struct lua_State *L);                                               // 0059ace0
const char *LUI_CoD_GetRootNameForController(int controllerIndex);                    // 0057bcc0
}
// DB_IsZoneLoaded, SND_FindAlias, SND_Play, LUI_BeginEvent, LUI_SetTableInt, LUI_SetTableString,
// LUI_EndEvent, LUI_CoD_GetRootNameForController and Com_LocalClient_GetControllerIndex come from
// the corpus prototypes.

// custom\unc_ach.ff is a zone called "unc_ach" with one alias of the same name.
#define UNCA_TOAST_ZONE "unc_ach"
#define UNCA_TOAST_ALIAS "unc_ach"
// A UI sound the game already loads in both modes (cmn_root), for when the bank is missing.
#define UNCA_TOAST_FALLBACK_ALIAS "cac_cmn_beep"

static int s_uncaToastStatusLogged;

// These files are client-side. They are not IWDs, so they never enter the pure check (the client
// sends only FS_ReferencedIwdPureChecksums) and the server never lists them among its referenced
// fastfiles. One log line, on the first unlock, shows that and the load state of the zone and bank.
static void UNCA_Toast_LogStatus(bool zone, bool alias)
{
    int i;
    int serverWants = 0;

    if (s_uncaToastStatusLogged) {
        return;
    }
    s_uncaToastStatusLogged = 1;
    for (i = 0; i < fs_numServerReferencedFFs; ++i) {
        if (fs_serverReferencedFFNames[i] != (char *)0 &&
            I_stricmp(fs_serverReferencedFFNames[i], (char *)UNCA_TOAST_ZONE) == 0) {
            serverWants = 1;
        }
    }
    Com_Printf(0, (char *)"[UNC] achievement popup: zone '%s' %s, alias '%s' %s, sound '%s'\n",
               UNCA_TOAST_ZONE, zone ? "loaded" : "MISSING (custom\\unc_ach.ff)", UNCA_TOAST_ALIAS,
               alias ? "found" : "MISSING (sound\\unc_ach.all.sbl)", alias ? UNCA_TOAST_ALIAS : UNCA_TOAST_FALLBACK_ALIAS);
    Com_Printf(0, (char *)"[UNC] achievement popup: pure check is IWD-only; the server lists %d "
                     "referenced fastfile(s) and '%s' is %s. The host and the other players do not "
                     "need custom\\unc_ach.ff or sound\\unc_ach.all.sbl\n",
               fs_numServerReferencedFFs, UNCA_TOAST_ZONE, serverWants ? "ONE OF THEM" : "not one of them");
}

// The alias of the bank, or a UI sound the game already has. Called by the HUD's Lua when the card
// starts, so the sound and the card are together even when the queue made the card wait.
extern "C" void UNC_AchievementToast_Sound(void)
{
    const bool alias = SND_FindAlias((char *)UNCA_TOAST_ALIAS) != (SndAliasList *)0;
    SndEntHandle handle;

    // SND_Play(char *, ...) with the local player's handle: the same call the client's console uses
    // for its typing sounds, and the one UI_PlaySound ends in.
    handle.handle = (unsigned short)((((int)LUI_CoD_T1Seam_LocalClientsGetPrimary() & 3) << 17) | 0x80fff);
    SND_Play((char *)(alias ? UNCA_TOAST_ALIAS : UNCA_TOAST_FALLBACK_ALIAS), 0, handle, (vec3_t *)0,
             (vec3_t *)0);
}

// Engine.UNCAchievementSound(): the Lua card calls it (lui_cod_pc/lui_cod_init.cpp).
extern "C" int LUI_CoD_LuaCall_UNCAchievementSound(struct lua_State *L)
{
    (void)L;
    UNC_AchievementToast_Sound();
    return 0;
}

// Puts the card in the HUD's notification queue: the event carries the achievement's name and the
// 0-based index of the client's table (the icon is ach_<index + 37>.bmp, the ACHIEVEMENTS menu's).
extern "C" void UNC_AchievementToast_Show(int index, const char *displayName)
{
    const bool zone = DB_IsZoneLoaded((char *)UNCA_TOAST_ZONE);
    const bool alias = SND_FindAlias((char *)UNCA_TOAST_ALIAS) != (SndAliasList *)0;
    int controllerIndex;
    const char *rootName;

    if (displayName == (const char *)0 || *displayName == '\0') {
        return;
    }
    UNCA_Toast_LogStatus(zone, alias);
    controllerIndex = (int)Com_LocalClient_GetControllerIndex(LOCAL_CLIENT_0);
    rootName = LUI_CoD_GetRootNameForController(controllerIndex);
    if (!LUI_BeginEvent(rootName, (char *)"unc_achievement", LUI_luaVM)) {
        Com_Printf(0, (char *)"[UNC] achievement popup: no HUD to show '%s' (unlock outside a match)\n",
                   displayName);
        return;
    }
    LUI_SetTableInt("controller", controllerIndex, LUI_luaVM);
    LUI_SetTableString("achName", displayName, LUI_luaVM);
    LUI_SetTableInt("achIcon", index, LUI_luaVM);
    LUI_EndEvent(LUI_luaVM);
}

#endif // BO2_NOT_RETAIL
