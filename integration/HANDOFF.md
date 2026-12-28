<img src="brand/mark.svg" width="26" align="left" alt="UNC">

[NetworkCode](../README.md) &nbsp; / &nbsp; [Integration](HANDOFF.md) &nbsp; / &nbsp; [Stats and globe](ACTIVITY.md) &nbsp; / &nbsp; [Host migration](MIGRATION.md) &nbsp; / &nbsp; [Mods](MODS.md) &nbsp; / &nbsp; [Kennel](../project-kennel/README.md)

# Bringing a port onto UNC

**Porting to PS3 or Xbox 360?** Start with the [PowerPC porting helper](../ports/ppc/PORTING.md) to set your platform ID and check byte order and data sizes offline. The [PPC source and examples](../ports/ppc/README.md) show how the Wii U connects to UNC and which engine calls to replace on your console.

Start with two test profiles and a private directory. Get one player into a lobby with another before you work on progression or migration. Keep your test build off the public list until you can leave, rejoin and finish a round cleanly.

**A faulty client can get a player or an entire project banned from UNC.** Stop testing on the live network if you see duplicate registrations, repeated joins, false player counts or unexpected XP. Save a redacted log and reproduce the problem privately.

## Integration rules

Read the [UNC NetworkCode License](../LICENSE) and [third-party notices](../THIRD_PARTY.md) before you package your port.

**Give UNC credit**

Every project that joins UNC must let players know which network they use, both on the project page and in the game.

On your project page or GitHub README, mention Unbound Network Crossplay by name and link to both the UNC website and our GitHub repository. A short line alongside your online features is enough. Feel free to use this wording.

> Online play uses [Unbound Network Crossplay (UNC)](https://unc-bo2.fun/). You can find the network code and integration guides on [GitHub](https://github.com/Unbound-Project/UNC-NetworkCode).

In game, keep **UNC** clearly visible on the online menus so players can tell which network they're connected to. A heading like **UNC Online** or a label like **Network: UNC** works well, especially if your project offers more than one network.

**What players need to see**

Keep the Server Browser and matchmaking menus in your port. Players should see UNC while they browse, choose a playlist, search and wait in the lobby. Keep the label visible when a title changes. Layout, colors and input prompts can fit the device.

Every build must report its platform ID, including early builds and betas. Those builds may leave out the artwork while the renderer is under development. Public releases must show the host icon in the browser and player icons in the lobby and scoreboard wherever the platform is known. Leave unknown platforms blank.

The [optional examples](../optional/README.md) are there for your players. Customize them or skip them. Joining a match and playing by the same rules must work either way.

**Required for crossplay**

Keep the UNC network dialect and host/client rules consistent across platforms. Changing how an action appears in the menu must preserve who can use it and what the client sends. For example, a matchmaking host can mute another player but cannot kick them.

| Keep compatible | What that means for a port |
| --- | --- |
| Directory traffic | Preserve the `T6IX1` prefix, field order, delimiters, cookie exchange and retry timing. Use the same bound socket for discovery and joins. |
| Game traffic | Send the actual protocol, netfield checksum and supported version. Keep message encodings, byte order, limits and reliable acknowledgements intact. |
| Host decisions | Enforce capacity, PINs, required content, team rules and XP eligibility on the host. Update the listing as players join, leave or return from a match. |
| Client behavior | Respect refusals, mod requirements and session rules. Keep earned saves separate from Unlock All. Apply awards once and preserve receipts through migration. |
| Compatibility changes | Discuss changes to packet meanings or required fields before shipping. Test an older peer and a different platform. Advertise only capabilities the build implements. |

### Register your platform

Use one stable platform ID in your build. The directory accepts **1 to 10 lowercase letters or digits**. Use the existing ID if you're porting another build to a supported platform.

| Platform | Wire ID |
| --- | --- |
| Android | `android` |
| Nintendo Switch | `switch` |
| Wii U | `wiiu` |
| PC | `pc` |

In [net_direct_client.cpp](../client/Game/Client/Executable/modules/net_direct_pc/net_direct_client.cpp), set `T6_INDEX_PLATFORM` to a string literal such as `"android"` in the target's build configuration. Check the effective `net_index_platform` at runtime. A shared build can otherwise fall back to `nx`, which doesn't distinguish Android from Switch. A new port should never inherit `pc` by accident.

Send the same value in the presence `hello`, browser `list` request and host heartbeat's `plat` field. Each player reports their own platform. A host reporting a guest in the roster must preserve the guest's actual platform when known. Keep the platform ID separate from the player's personal code and the migration family.

> [!IMPORTANT]
> Before you release, message **tonytrawl (ToeKnee)** on the [Unbound Discord](https://discord.gg/qvZuWUaZwp) with the exact identifier your build sends and the name you want displayed. Tony uses that mapping to show your platform's online players, daily totals and hosted servers on the website and stats pages.

**Get featured on the UNC website**

To have your project featured on the [UNC website](https://unc-bo2.fun/), include your project name, website, public Discord invite and GitHub repository in the same message. These links help players find your latest build, setup instructions and support community.

You can copy this message and fill in the details.

> Hey Tony, we'd like to have [project name] featured on the UNC site. Our port runs on [platform name] and sends `[platform ID]` when hosting and joining.
>
> - Website: [project URL]
> - Discord: [public invite link]
> - GitHub: [repository URL]

**Verify it both ways.** Join a test lobby hosted on another platform, then host one yourself. Check that the player's platform stays the same when they become the host. Compare `players_by_platform`, `servers_by_platform` and `unique_today_by_platform` in the [stats snapshot](ACTIVITY.md#daily-unique-players). A reconnect with the same identity should leave the daily total unchanged.

## Prepare your source

Run [stage.py](stage.py) as shown in the [README](../README.md). The output folder must be new and its parent must exist. With `--engine`, Git needs commit `aba263b9ea93cc9219d2aa359e2e1a130447f5bb` in your checkout. If your checkout lacks that revision, omit the flag to stage the UNC kit on its own.

* `client/` follows the engine's folder layout. The staging tool generates `lui_server_browser_lua.inc` beside the two Lua files. Run it again after editing the menus.
* `engine-reference/` contains the [mixed engine files](engine-files.txt) from that exact commit. Compare them with your own branch. Take the UNC calls and their dependencies, preserving your platform's layout, save format and rendering code. Keep this tree local. It includes unrelated client features. Skip recording controls, bank and locker hooks, and optional UI you did not select. Use the staged browser files for your selection.
* The extracted `unc_progression.inc`, `unc_matchmaking.inc`, `unc_awards.inc`, `unc_migration_admission.inc` and `unc_migration_frame*.inc` show the relevant parts of larger source files. If you use the full functions from the reference, skip the matching excerpts. Compiling both defines the same symbols twice.

To link the reusable pieces from a submodule, add the following after defining your executable target. Replace `your_game` with its CMake name.

```cmake
add_subdirectory(third_party/unc)
target_link_libraries(your_game PRIVATE UNC::wire)
if(WIN32)
  target_link_libraries(your_game PRIVATE UNC::transport)
endif()
```

For a PowerPC port, start with the [PPC platform example](../ports/ppc/README.md). It covers the Wii U RPL network code, the native functions to replace and the tests to run on a new target.

The C library covers endpoints, voice framing and the migration follower. Supply the callbacks in [unc_migrate.h](../ports/ppc/unc_migrate.h). The Windows library covers the socket and directory transport. Bind the rest in your game. On other platforms use native sockets, storage, TLS, audio and thread APIs. Keep the byte order conversions in place. Test on hardware before relying on a desktop result.

## Connect and publish a lobby

1. Set `net_index` to your private host and UDP port before entering Online. The release default is `connect.unc-bo2.fun:20800`. An empty value disables directory browsing.
2. Keep the same player code across launches. Send the correct platform and mode. Use the bound game socket for registration, NAT traversal and joins. The index interface expects IPs in network order and ports in host order.
3. Follow [net_direct_client.cpp](../client/Game/Client/Executable/modules/net_direct_pc/net_direct_client.cpp) for packet order and frame timing. Keep source and cookie checks. Stop dispatch after a handler consumes a packet. Drive `NetDirectIndex_ClientFrame` and `NetDirectIndex_PresenceFrame` from the game loop. Preserve retry delays and the direct and relay join paths. See [client packet timing](CLIENT_TIMING.md) for the optional 32 ms adjustment and latency tests.
4. Call `NetDirectIndex_HostFrame` while hosting. Advertise the waiting lobby, update it as the match starts and again on return. Publish the real map, mode, capacity, occupancy, PIN status and content requirements. Withdraw the listing on shutdown. Check the result from a third client.
5. Publish `uncVer` from [unc_net_version.h](../client/Engine/Include/unc_net_version.h) on each game state, including after takeover. Version 1 is the reference here. Keep the Android r205 exception for a missing version with `uncUnlock`. An explicit mismatch still counts as a mismatch. Never claim compatibility just to pass the check.

## Menus and matchmaking

For **[platform icons](platform-icons/README.md)**, use the directory's `plat` for lobby titles and the host's `t6plat` table for players in a match. The two have different meanings for `nx`. Keep the icon out of the saved name, clan tag and packets. The shared artwork works across ports. The [PPC console atlas](../ports/ppc/platform-icons/README.md) packs the same eleven icons into a single material.

See [stats and globe](ACTIVITY.md) and [modded lobby checks](MODS.md).

Register `CoD.T6Index` through [lui_inject_server_browser.cpp](../client/Game/Client/Executable/modules/lui_pc/lui_inject_server_browser.cpp). Connect the LUI events in the reference's `lui_cod_*` files and load both browser scripts in MP and Zombies. If you draw the globe, use the cached heatmap. Keep the stock input prompts and test switching between keyboard and controller while a menu is open.

For Message of the Day, follow [the Windows reader](../client/Game/Client/Executable/modules/lui_pc/server_browser/unc_motd_win.cpp). It uses HTTPS on `connect.unc-bo2.fun/api/mod/motd/current` independently of `net_index`. Stub that request in offline tests. Read a numeric ID, title and body separated by newlines. The ID has up to 16 digits, the title up to 64 characters and the body up to 480. Keep the text checks and one-minute request limit. Save the dismissed ID per profile. A failed fetch must leave Online usable.

Use the live playlist catalog for Find Match. The [sample](../client/tools/unc/playlists.json) is for testing. Keep the selected ID and revision through lobby return. Check installed maps before joining. Compare `cl_party_frame.cpp` and `cl_party_join_client.cpp` with your party loop. Search for a compatible waiting lobby before creating one. Map votes use 1 for Next, 2 for Previous and 3 for Random.

Carry `uncMM` and `uncCustom` through the game state. In matchmaking keep mute available, disable host kicks and manual team changes, and apply the host's team balancing rules. Check normal hosted lobbies separately. Zombies Ready Up is advisory. A host can start with unready players. Follow the [Kennel guide](../project-kennel/README.md) before offering k9.

## Player progress

Mount the local profile before LUI asks for stats. Windows uses `%LOCALAPPDATA%\UNC-BO2`. Keep the DDL buffers stable, allow one writer and flush on exit. Separate MP from Zombies, earned progress from Unlock All, and each profile's classes. Follow the host's `uncUnlock` setting for the session without replacing the player's saved preference.

| Where to compare | What to carry over |
| --- | --- |
| `Engine/src/live/live_stats/live_stats.cpp`, `bg_unlockable_items_mp.cpp` | Rank XP, unlock tokens, Prestige resets, weapon levels, attachments and camo challenges. Recheck Create a Class at level 4 and Scorestreaks at level 7. |
| `g_scr_main.cpp`, `script_gscr_weapon.cpp`, `cg_core_1.cpp` | Send and consume reliable weapon events in batches. Keep the item, attachments, flags, value and stat together for each `T uncwstat` entry. Weapons without attachments skip weapon XP. Check Gold and Diamond against earned challenges. |
| `g_scr_main.cpp`, `sv_client_mp.cpp`, `live_stats.cpp` | Apply the host's eligibility checks. Block earned credit for PIN lobbies, mods and loose scripts. Keep local fallback scoring separate from server awards. Preserve receipts so retries and takeovers cannot pay twice. |
| `lui_cod_functions_lobby_players_mp.cpp`, `cl_rank.cpp`, `cg_draw_names.cpp` | Feed the lobby, scoreboard, Barracks and after-action report from the same rank and match totals. Capture results before tearing down the session. |
| `script_gscr_player.cpp`, `zm_bank_store_notretail.cpp` | Save Zombies counters, quest and Navcard progress locally. The legacy filename and ZMBK envelope remain for compatibility. Only perk and quest groups use this store. |

### Local extras

[Choose examples when staging](../optional/README.md). The achievement menu and token redemption are separate from popups. Neither is required by UNC. A claim can change the local token balance. Test duplicate claims separately from normal match awards.

Keep the heatmap request and cache even if you skip the globe artwork. For a build without Kennel, hide the playlist and explain missing content before joining a k9 server. Other GSC modes may be required for specific community events in the future.

## Host migration

Follow [the handover guide](MIGRATION.md) for candidate eligibility, checkpoint recovery, lobby registration and the three-client test. The Wii U PL1UB6 example can follow a Windows host over a private direct connection. Treat console hosting and relay recovery as separate work.

## Before you ship

- [ ] Include the license and applicable notices with your release. Check that you can redistribute each third-party file.
- [ ] Check that your project page or GitHub README credits UNC and links to both the website and the network repository.
- [ ] Open the online menus in each supported mode and confirm the UNC label is easy to see.
- [ ] Before release, check platform icons in a mixed lobby, a sorted scoreboard, a reused player slot and a host change. Unknown players should have no badge.
- [ ] Confirm the platform ID in client and host traffic. Send the exact ID and display name to tonytrawl on Discord.
- [ ] To be featured on the UNC site, include your project name, website, public Discord invite and GitHub repository in that message.
- [ ] Join a waiting lobby and a running match from a second platform. Try a full lobby, an incorrect PIN and missing content. Check counts after each refusal.
- [ ] Finish two rounds. Keep the same group, vote again and check that only one listing remains.
- [ ] Record a kill before migration and another afterwards. Compare the scoreboard, report and saved XP after restart. Replay an award and check that XP stays put.
- [ ] Switch Unlock All on and back off. Confirm earned classes, weapon progress and Prestige survive. Check that a PIN match leaves earned XP untouched.
- [ ] Check UNC labels, MOTD dismissal, voice mute, Zombies ready status and the heatmap cache. If included, check the globe in both modes and return from Kennel to regular MP.
- [ ] Record both build revisions and the connection type. Share redacted failures with the owner before public testing.

The standalone tests cover checkpoint framing, front matter and VM validation. The optional writer round trip requires the engine's Win32 MemoryFile reader, [test bridge](../client/tools/unc/tests/migration_memoryfile_adapter.cpp) built with the game prelude, and LZO decoder. Pass their object or library paths as a semicolon-separated CMake list in `UNC_READER_OBJECTS`. Run the resulting `checkpoint_writer` test in addition to the in-game checks.
