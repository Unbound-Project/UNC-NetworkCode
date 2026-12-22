[NetworkCode](../../README.md) · [Implementation guide](../HANDOFF.md) · [PPC console atlas](../../ports/ppc/platform-icons/README.md)

# Platform icons

All ports must identify their platform from the first build. Early builds and betas can defer the artwork. Include icons in the Server Browser, lobby and scoreboard before public release. Use the same eleven icons across ports. The icon **before a lobby title** identifies the host. The icon **after a player name** identifies that player. A PC host can have guests on several different platforms.

## Pick a rendering path

| Your renderer | Start here |
| --- | --- |
| Individual images | Import the [transparent PNGs](png) or [BC2 textures](dds). [rows.lua](rows.lua) shows how to position an image in a LUI row. |
| One shared material | Use the [PPC console atlas](../../ports/ppc/platform-icons/README.md). Any renderer that supports UV rectangles can use the same sheet and cell map. |
| T6 font icons | See the [shortcut table](unc_badges.h), [host lookup](host-icons.lua) and [T6 integration steps](t6/README.md). |

Staging the repo copies these files. Each port still needs to register the artwork and connect its row builders. Use the native texture format for your target. PNGs preserve the original proportions. The square DDS cells need the aspect ratios in [rows.lua](rows.lua) when drawing.

## Look up the right platform

| Platform | Directory host ID | In-match code | Icon |
| --- | --- | --- | --- |
| PlayStation | `ps3` | `PS3` | `unc_ps3` |
| Xbox | `xbox`, `x360` | `XBOX`, `X360` | `unc_xbox` |
| Wii U | `wiiu` | `WIIU` | `unc_wiiu` |
| Android | `android`, `apk` | `APK` | `unc_apk` |
| iOS | `ios` | `IOS` | `unc_ios` |
| PC | `pc` | `PC` | `unc_pc` |
| macOS | `macos`, `mac` | Artwork only | `unc_macos` |
| Linux | `linux`, `lin` | Artwork only | `unc_linux` |
| Vita | `vita` | `VITA` | `unc_vita` |
| Linux handheld | `lhh` | Artwork only | `unc_linux_handheld` |
| Switch | `switch`, `nx2` | `NX`, `NX2` | `unc_nx` |

These are display mappings. Follow [Register your platform](../HANDOFF.md#register-your-platform) before shipping a new ID. The T6 example adds `IOS` and `VITA` to its accepted game codes. Older hosts may report `UNK`.

> [!IMPORTANT]
> A legacy directory ID of `nx` can mean Android or Switch. Keep the “Switch/Android” text in that case. The in-match code `NX` means Switch. Never guess a guest's device from a host listing, name, clan tag or migration family.

### Lobby titles

Read `plat` from the existing directory listing. Use it in Server Browser, Recent, Popular and any selected matchmaking result. Wait until a host is selected before decorating a joining message. A playlist has no single host. Keep the full device name in Lobby Info.

Reserve the icon width before fitting the plain title. Keep the lock, mod, ping and player count visible. Use the original title for sorting, selection and joins. Recent should prefer the live row, then the last known platform for that same entry. The T6 example appends an optional sixth field to `unc_recent.txt`. Old entries without that field can still be read.

### Player rows

Use the local device for your own row. Before a match, show a remote icon only when you can tie it to that party member. The T6 example identifies the local player and some direct Wii U peers. Full remote pregame coverage still needs per-member platform data.

During a match the client declares its game code in userinfo `plat`. The host sends the reliable game command `t6plat 0 PC 1 APK 2 NX` for a table with PC in slot 0, Android in slot 1 and Switch in slot 2. Use the actual client number, even after sorting the scoreboard. Clear stale entries on replacement, disconnect, migration and map changes. A new host should send its current table to everyone, including late joiners.

Keep the mapping local to the UI. Never add codes to usernames or clan tags. Use only known icons and hide the image for an unknown player. The codes are self-reported and carry no permissions. No additional directory requests are needed.

## Check your port

1. Render the eleven icons at normal text size. Check both handhelds and a missing material.
2. On a private test directory, compare PC, Android, Switch and Wii U hosts. Try a long title, a PIN, a mod, a full server and a delisted Recent entry.
3. Join from a second platform. Sort the scoreboard and reuse a slot with an older client. Check that the old badge clears and the clan tag stays intact.
4. Change hosts, return to the lobby and repeat in MP and Zombies. Check controller navigation and the stock button prompts.

The [CMake test](../../README.md#build-and-test-on-windows) is named `platform_icons`. Run `python integration/platform-icons/verify.py` from the repository root to check the asset set and atlas layout.

See [third-party materials](../../THIRD_PARTY.md) before distributing the artwork.
