[PowerPC example](../README.md) · [Shared platform IDs and player rules](../../../integration/platform-icons/README.md)

# PPC console atlas

The M76U menu already includes its own drawing code. Use [the native path](#wii-u-reference) with it.

This sheet packs all eleven platform icons into **one material**. It works for player rows and lobby titles. Use the same cell coordinates across console ports. Build the texture for each console's GPU.

| File | Use |
| --- | --- |
| [menu_unc_platforms.dds](atlas/menu_unc_platforms.dds) | 256 × 256 linear DXT3/BC2 source for your asset builder |
| [cells.csv](atlas/cells.csv) | Pixel origins and normalized UV bounds, inset half a texel |
| [atlas.lua](atlas.lua) | Row placement, native UV adapter and stencil fallback |
| [menu_unc_platforms.ub](atlas/menu_unc_platforms.ub) | PL1UB6 runtime texture, including the Wii Remote pointer in the spare area |
| [menu_unc_platforms.gx2](atlas/menu_unc_platforms.gx2) | Wii U tiled GX2M texture |
| [Individual GX2 images](gx2) | Wii U fallback for the [separate image helper](../../../integration/platform-icons/rows.lua) |

## Portable Lua alternative

Register `menu_unc_platforms` with the same alpha blending as a working menu icon. Load it in the frontend and gameplay UI for both modes. Keep it available without an active mod. A loose image on its own may leave the material pointing to the white default.

The 4 × 4 sheet uses 64 × 64 cells, numbered from zero at the top left. Rows run left to right. Cells 11 through 15 are empty. Use the width and height in the helper to restore the artwork's proportions. The atlas uses 64 KiB of pixel data compared with 44 KiB for the eleven individual BC2 images. Its advantage is fewer texture and material handles. Ship only the path you use.

1. Bring [atlas.lua](atlas.lua) into the menu's Lua scope before the row builders. Call `uncIcons.bind(true)` once the loader confirms the material exists. Call `bind(false)` on teardown and bind again after a reload.
2. For host rows use `uncIcons.host(live or s)`. For players use `uncIcons.player(code)` with the game code for that member.
3. Call `uncIcons.draw(row, key, x, textHeight, setUV)` on each row update. Use its return value to reserve space, always starting from the original anchor. A nil key hides a recycled badge. Keep the icon out of input focus.
4. Supply a native `setUV(image, u0, v0, u1, v1)` adapter where possible. The helper returns the coordinates from `uncIcons.uv(key)`. If your renderer uses a bottom-left origin, invert V once. An inline font implementation must select the cell and advance by the drawn width.
5. With no adapter the example clips a translated child using `setUseStencil(true)`. Check nested scrolling, dimming and frame time on a full scoreboard. If clipping is expensive, prefer one quad with explicit UVs.

## Wii U reference

PL1UB6 loads [menu_unc_platforms.ub](atlas/menu_unc_platforms.ub) from the content directory. Keep the filename and the 32-byte UBI1 header. The older GX2M container has a 24-byte header and does not work with this loader. Other consoles can build from the DDS and use the first eleven cells in the same order.

1. [menu_ready.c](../menu_ready.c) calls `atlas_enter` before loading the menu VM and `atlas_detach` on shutdown. [image_pool.c](../image_pool.c) reserves the image index. Replace these bindings with your renderer's lifetime and resource management.
2. [atlas.c](../atlas.c) handles material lookup and quad submission. Connect `atlas_register` and `atlas_quad` to your equivalents, including cached draws. Set `ub_unc_local_plat` to the target's player ID before setting `ub_unc_atlas` to 1. Clear readiness on teardown. Leave the text readable if the texture fails to load.
3. [browser.lua](../browser.lua) draws host badges from listings, including Recent and Popular. In a lobby it knows the local player and can identify a selected host once the party confirms the host's XUID. Other seats may have no badge.
4. In a match, [unc_badges.c](../unc_badges.c) reads `plat` from userinfo and sends the `t6plat` slot table on changes or refresh. The scoreboard reads `ub_unc_platforms`. Keep unknown slots blank. Clear old entries when a slot changes hands. These hints are self-reported and must never grant permissions or change names or clan tags.

Run [test_atlas.c](../test_atlas.c) and [the badge cases](../test_badges.inc) through the [PPC checker](../README.md#check-a-port). On hardware, check all eleven cells, a full scoreboard, a reused slot and a return to the lobby.
