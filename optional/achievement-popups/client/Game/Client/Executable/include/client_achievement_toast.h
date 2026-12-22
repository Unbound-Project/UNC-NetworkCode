// NOT RETAIL (2026-12-13, rewritten 2026-12-15): the achievement popup over the HUD.
//
// Multiplayer shows a medal / unlock as a big image with its name under it, a short pop-in and a
// sound (ui_mp NotificationPopups). An achievement unlock had neither. The card is now one entry of
// that same queue (lui_cod_pc/lui_cod_init.cpp, LUI_InstallUNCAchievementPopup): it uses the stock
// CHALLENGE COMPLETE layout, animation and sound, and it waits for the medals on screen instead of
// drawing over them.
//
// The unlock comes from live_steam_pc/live_steam_client.cpp (CL_RecordUNCAchievement); the icon is
// the ACHIEVEMENTS menu's BMP (unc_icons/ach_<n>.bmp) and the sound is the alias "unc_ach" of
// custom/unc_ach.ff (tools/unc/build_achievement_ff.py). Both are client files: the pure check
// covers IWD files only, so the host and the other players do not need them.
#pragma once

#include "client_not_retail.h"

#if BO2_NOT_RETAIL // NOT RETAIL: achievement popup

extern "C" {
// `index` is the 0-based achievement of the client's table (icon ach_<index + 37>.bmp).
void UNC_AchievementToast_Show(int index, const char *displayName);

// The bank's alias, or a stock UI sound. The HUD's Lua calls it when the card starts.
void UNC_AchievementToast_Sound(void);
}

#endif // BO2_NOT_RETAIL
