[PowerPC example](../README.md) · [Shared platform IDs and player rules](../../../integration/platform-icons/README.md)

# PPC console atlas

This sheet packs all eleven platform icons into **one material**. It works for player rows and lobby titles. Use the same cell coordinates across console ports. Build the texture for each console's GPU.

| File | Use |
| --- | --- |
| [menu_unc_platforms.dds](atlas/menu_unc_platforms.dds) | 256 × 256 linear DXT3/BC2 source for your asset builder |
| [cells.csv](atlas/cells.csv) | Pixel origins and normalized UV bounds, inset half a texel |
| [atlas.lua](atlas.lua) | Row placement, native UV adapter and stencil fallback |
| [menu_unc_platforms.gx2](atlas/menu_unc_platforms.gx2) | Wii U tiled GX2M texture |
| [Individual GX2 images](gx2) | Wii U fallback for the [separate image helper](../../../integration/platform-icons/rows.lua) |

## Load and draw

Register `menu_unc_platforms` with the same alpha blending as a working menu icon. Load it in the frontend and gameplay UI for both modes. Keep it available without an active mod. A loose image on its own may leave the material pointing to the white default.

The 4 × 4 sheet uses 64 × 64 cells, numbered from zero at the top left. Rows run left to right. Cells 11 through 15 are empty. Use the width and height in the helper to restore the artwork's proportions. The atlas uses 64 KiB of pixel data compared with 44 KiB for the eleven individual BC2 images. Its advantage is fewer texture and material handles. Ship only the path you use.

1. Bring [atlas.lua](atlas.lua) into the menu's Lua scope before the row builders. Call `uncIcons.bind(true)` once the loader confirms the material exists. Call `bind(false)` on teardown and bind again after a reload.
2. For host rows use `uncIcons.host(live or s)`. For players use `uncIcons.player(code)` with the game code for that member.
3. Call `uncIcons.draw(row, key, x, textHeight, setUV)` on each row update. Use its return value to reserve space, always starting from the original anchor. A nil key hides a recycled badge. Keep the icon out of input focus.
4. Supply a native `setUV(image, u0, v0, u1, v1)` adapter where possible. The helper returns the coordinates from `uncIcons.uv(key)`. If your renderer uses a bottom-left origin, invert V once. An inline font implementation must select the cell and advance by the drawn width.
5. With no adapter the example clips a translated child using `setUseStencil(true)`. Check nested scrolling, dimming and frame time on a full scoreboard. If clipping is expensive, prefer one quad with explicit UVs.

## Wii U reference

The GX2M file has a 24-byte container header and a 65,536-byte payload. It uses T6 format 9, GX2 BC2 0x32, tile mode 4, swizzle 0 and one level. Check the destination surface format, pitch, tile mode and size. Keep the header out of pixel memory. Other PPC targets should convert the DDS with their own tools.

These hooks refer to the F148 network source and M70T menus in the [PPC example](../README.md). Search by function in a newer branch.

| Surface | Hook |
| --- | --- |
| Browser | [unc.c](../unc.c) already exposes `Row.plat`. In [browser.lua](../browser.lua), replace the device suffix in `S.GetButtonData`, column 3. Leave `hostText` and columns 1 and 2 alone. |
| Recent and Popular | [quick.inc](../quick.inc) retains the whole row. `quickRecord` already reads the platform. In `quickPanels` update `show` and clear the badge in `hide`. |
| Matchmaking | In [mm_search.inc](../mm_search.inc) keep the selected `rows[best].plat` for `ub_mm_search_tick` and `showConnecting`. Clear on retry, cancel, failure, self-host and return. |
| Lobby | Extend `CoD.PlayerListRow.CreateRow` in `readyRows`. Cover ordinary lobbies before the matchmaking early return. Preserve `uncRankCell` and Zombies ready bubbles. |
| Scoreboard | Use `self.clientNum` after stock `CoD.ScoreboardRow.setClient`. Keep the icon independent of `uncScoreboardRank` and its MP-only gate. Check the Zombies row separately. |

[host_index.c](../host_index.c) advertises `wiiu` for listings. For player identity, send `plat=WIIU` on UNC connect and later userinfo updates. Check [userinfo.c](../userinfo.c) and [codec.c](../codec.c) for field space. The existing rank eligibility check excludes Zombies and local hosting. Handle those paths separately without changing rank, map pack or migration fields.

The reviewed PPC snapshot still needs a `t6plat` reader and host publisher. Follow the [shared player rules](../../../integration/platform-icons/README.md#player-rows). Validate complete slot/code pairs, slots 0 to 17 and known codes up to four characters. Publish the replacement table to Lua only when it changes. [unc_progress.c](../unc_progress.c) shows how `publish_match` updates a local dvar. Use a separate table for platforms. When hosting, read admitted userinfo alongside `unc_sv_set_player_info` and handle local slots explicitly. Check compatibility with older peers.

### Validation status

All eleven atlas cells matched the individual DDS blocks after detiling the Wii U texture. Both Lua examples passed offline HKS compilation. The console renderer, remote player table and frame cost still need testing on Cemu and hardware, including TV and GamePad.
