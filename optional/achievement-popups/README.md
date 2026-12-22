# Achievement popups

**Optional client add-on.** This puts a card in the HUD notification queue when a player earns an achievement. The card waits for other medals to finish and plays a sound when it appears. It has no role in joining UNC, hosting a lobby, recording an unlock or awarding tokens.

## Leave popups out

Use the [normal staging command](../../README.md#build-and-test-on-windows). Add `--with-achievements` separately if you want the achievement menu and token claims. Local unlock tracking works without either example. A port with its own notification system can use it instead.

The staging tool never edits your engine checkout. If you use `--engine`, the reference files are exact copies of the pinned revision and can still contain popup hooks. When merging those files, skip the popup includes, display calls, Lua sound registration, HUD installer and custom zone loading. Keep the code that records each achievement.

If you already integrated popups, remove or guard the calls below before dropping the source file from your build. Check your build manifest and packaging rules for the old files too.

## Add popups to a port

From the full repository checkout, choose a new output folder.

```powershell
python integration/stage.py D:\UNC-review-popups --with-achievement-popups
```

The flag places the add-on's seven files in the staged `client/` tree at their original paths. You can also merge this folder's `client/` directory by hand. Your engine still needs the following hooks.

1. Include `client_achievement_toast.h` and compile `unc_achievement_toast.cpp` in the game client. Call `UNC_AchievementToast_Show` after recording a new unlock. In the T6 reference, check `CL_RecordUNCAchievement` and the test command in `client_com_init.cpp`.
2. Register `LUI_CoD_LuaCall_UNCAchievementSound` and install the HUD queue handler with `LUI_InstallUNCAchievementPopup` in `lui_cod_init.cpp`. The event name is `unc_achievement`. The reference uses the client's existing achievement icon lookup.
3. For the PC sound pack, place `unc_ach.ff` and `unc_ach.ipak` from `tools/unc/unc_sound/` under `custom/` and `unc_ach.all.sabl` under `sound/`. Check the optional zone load in `cl_map_client.cpp`. The medal source is in `tools/unc/unc_medal/`. Other ports can use native art and sound. Check [asset permissions](../../THIRD_PARTY.md) before distribution.

Test with one client using the add-on and another without it. Earn an achievement, restart and check the record on both builds. Only the opted-in client should show the extra card. Reopening the menu should never pay the reward twice.
