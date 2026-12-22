<img src="brand/mark.svg" width="26" align="left" alt="UNC">

[NetworkCode](../README.md) &nbsp; / &nbsp; [Integration](HANDOFF.md) &nbsp; / &nbsp; [Stats and globe](ACTIVITY.md) &nbsp; / &nbsp; [Host migration](MIGRATION.md) &nbsp; / &nbsp; [Mods](MODS.md) &nbsp; / &nbsp; [Kennel](../project-kennel/README.md)

# Server stats and the online globe

Player counts and the heatmap protocol stay in core. The globe graphics are optional. Add `--with-globe` when staging to include the example panel and assets. Get the numbers from the directory and let the globe reuse the last good snapshot. A player who opens the menu five times in a minute should see the same map.

| What you want | Where to get it | When to refresh |
| --- | --- | --- |
| Online players and listed lobbies in game | `T6Index.Online()` | The Windows binding asks at most once every 15 seconds during normal menu use |
| Daily unique players for a dashboard | [Server snapshot example](stats.py) | Fetch once for the whole dashboard and cache for at least a minute |
| Globe in MP and Zombies | `T6Index.Heatmap(globe)` | UNC produces one shared snapshot every 15 minutes |

## In-game counts

Use the existing game socket and the address configured in `net_index`. The default directory is `connect.unc-bo2.fun:20800` over UDP. Here's a sample exchange with made-up counts. The first request uses a dash when you have no cookie.

```text
client  T6IX1 count -
server  T6IX1 cookie <cookie>
client  T6IX1 count <cookie>
server  T6IX1 count 84 12
```

That means 84 players online and 12 listings. People in menus count too. Adding up the rows in Server Browser will give you a different number.

Follow `NetDirect_Ui_Online` in [net_direct_client.cpp](../client/Game/Client/Executable/modules/net_direct_pc/net_direct_client.cpp). Keep `NetDirectIndex_ClientFrame` running and read `NetDirectIndex_GetCount`. Validate the sender before handling replies. Use the existing retry timer. While the first answer is pending, display a loading state. On a later timeout, keep the last result and mark it stale. A real response of zero is valid.

## Daily unique players

For an external status panel, make one read-only GET to `http://connect.unc-bo2.fun:20801/stats.json`. Run this example from the repo root.

```powershell
python integration/stats.py
```

| Field | Meaning |
| --- | --- |
| `players` | Players currently online |
| `unique_today` | Distinct player identities seen since 00:00 UTC. A reconnect with the same identity counts once. |
| `servers` | Current server listings |
| `time` | Server sample time in Unix seconds |

Use the supplied total. Summing snapshots counts returning players again. A person using two identities can appear twice. The sample checks the timestamp and rejects invalid fields. If a refresh fails, show the previous sample time or “Unavailable”. These figures travel over plain HTTP. Use them for display only, and keep credentials out of the request.

## Globe data

Send `T6IX1 heatmap <cookie>` through the same directory socket. [NetDirectIndex_Heatmap](../client/Game/Client/Executable/modules/net_direct_pc/net_direct_index.cpp) handles the cookie exchange, retries and cache. The reply has one header line followed by 1,296 hex characters.

```text
T6IX1 heatmap <generation> 900 <available> <located>
<36 columns × 18 rows, two hex digits per cell>
```

1. Accept a reply only from the selected directory while a request is pending. Check the interval and the entire body before replacing the last good map. Ignore generation zero and unavailable snapshots.
2. Decode to 648 intensity bytes in row order. Row zero is south, column zero is west. Each cell spans ten degrees. Intensity controls brightness. The located count can be lower than the online count.
3. Calculate the age from the generation time in Unix seconds. The Windows cache waits at least 30 seconds before refreshing and otherwise uses the remainder of the 900-second interval. Unanswered requests back off from three seconds to a minute. A directory change clears the cache.
4. Without the panel, use `T6Index.Heatmap()` to refresh the cache without allocating a texture. With the graphics package installed, read `freshness, located, age, ready = T6Index.Heatmap(globe)`. Freshness is 0 before a usable snapshot, 1 for current and 2 for stale. Use `ready` for visibility. The one-second UI timer checks the cache locally.

## Put the globe behind the menu (optional)

- **Windows** · Install [both PC files](../optional/globe/client/assets/globe/pc/zone/all) together under `zone/all`. Load the `unc_globe` zone before looking up `unc_population_globe`. Compare `cl_ui_client.cpp` and `lui_element_hud.cpp` in the staged engine reference. Keep Online usable when the pack is missing.
- **Rendering** · [The native binding](../client/Game/Client/Executable/modules/lui_pc/lui_inject_server_browser.cpp) draws soft dots on a 1024 × 1024 texture. Use [the upload hook](../client/Game/Client/Executable/modules/r_init_pc/unc_globe_upload.inc) once in `r_image_tex.cpp` if your engine lacks it. Upload on changed cells or texture loss. Release the texture on teardown.
- **Placement** · In [the panel example](../optional/globe/panel.lua), find `setupGlobe()`. The 720 × 720 panel uses centered bounds of −810 to −90 horizontally and −260 to 460 vertically, with priority −100. Keep the left edge cropped and both menu columns readable.
- **Other ports** · Use the [material and zone inputs](../optional/globe/client/assets/globe/source) with your platform's renderer. Wii U has its own [receiver](../ports/ppc/heat.inc) and [globe adapter](../ports/ppc/globe.inc). Check [credits and asset terms](../optional/globe/client/assets/globe/CREDITS.txt) before packaging.

**Quick check** · Open MP, return to the menu, then open Zombies. Confirm the counts can change while the globe stays put. Drop a refresh in your test environment and check that the last dots remain. If the globe is blank, log freshness and texture readiness separately. A current snapshot with `ready=false` points to the material or upload path.
