# Bringing a port onto UNC

Start with two test profiles and a private directory. Get one player into a lobby with another before you work on progression or migration. Keep your test build off the public list until you can leave, rejoin and finish a round cleanly.

**A faulty client can get a player or an entire project banned from UNC.** Stop testing on the live network if you see duplicate registrations, repeated joins, false player counts or unexpected XP. Save a redacted log and reproduce the problem privately.

## Prepare your source

Run [stage.py](stage.py) as shown in the [README](../README.md). The output folder must be new and its parent must exist. With `--engine`, Git needs commit `aba263b9ea93cc9219d2aa359e2e1a130447f5bb` in your checkout. If your checkout lacks that revision, omit the flag to stage the UNC kit on its own.

* `client/` follows the engine's folder layout. The staging tool generates `lui_server_browser_lua.inc` beside the two Lua files. Run it again after editing the menus.
* `engine-reference/` contains the [mixed engine files](engine-files.txt) from that exact commit. Compare them with your own branch. Take the UNC calls and their dependencies, preserving your platform's layout, save format and rendering code. Keep this tree local.
* The extracted `unc_progression.inc`, `unc_matchmaking.inc`, `unc_awards.inc`, `unc_migration_admission.inc` and `unc_migration_frame*.inc` show the relevant parts of larger source files. If you use the full functions from the reference, skip the matching excerpts. Compiling both defines the same symbols twice.

To link the reusable pieces from a submodule, add the following after defining your executable target. Replace `your_game` with its CMake name.

```cmake
add_subdirectory(third_party/unc)
target_link_libraries(your_game PRIVATE UNC::wire)
if(WIN32)
  target_link_libraries(your_game PRIVATE UNC::transport)
endif()
```

The C library covers endpoints, voice framing and the migration follower. Supply the callbacks in [unc_migrate.h](../ports/wiiu/unc_migrate.h). The Windows library covers the socket and directory transport. Bind the rest in your game. On other platforms use native sockets, storage, TLS, audio and thread APIs. Keep the byte order conversions in place. Test on hardware before relying on a desktop result.

## Connect and publish a lobby

1. Set `net_index` to your private host and UDP port before entering Online. The release default is `connect.unc-bo2.fun:20800`. An empty value disables directory browsing. The website stats API has no role in joining a match.
2. Keep the same player code across launches. Send the correct platform and mode. Use the bound game socket for registration, NAT traversal and joins. The index interface expects IPs in network order and ports in host order.
3. Follow [net_direct_client.cpp](../client/Game/Client/Executable/modules/net_direct_pc/net_direct_client.cpp) for packet order and frame timing. Keep source and cookie checks. Stop dispatch after a handler consumes a packet. Drive `NetDirectIndex_ClientFrame` and `NetDirectIndex_PresenceFrame` from the game loop. Preserve retry delays and the direct and relay join paths.
4. Call `NetDirectIndex_HostFrame` while hosting. Advertise the waiting lobby, update it as the match starts and again on return. Publish the real map, mode, capacity, occupancy, PIN status and content requirements. Withdraw the listing on shutdown. Check the result from a third client.
5. Publish `uncVer` from [unc_net_version.h](../client/Engine/Include/unc_net_version.h) on each game state, including after takeover. Version 1 is the reference here. Keep the Android r205 exception for a missing version with `uncUnlock`. An explicit mismatch still counts as a mismatch. Never claim compatibility just to pass the check.

## Menus and matchmaking

Register `CoD.T6Index` through [lui_inject_server_browser.cpp](../client/Game/Client/Executable/modules/lui_pc/lui_inject_server_browser.cpp). Connect the LUI events in the reference's `lui_cod_*` files and load both browser scripts in MP and Zombies. Use the cached heatmap for the globe. Keep the stock input prompts and test switching between keyboard and controller while a menu is open.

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
| `script_gscr_player.cpp`, `zm_bank_store_notretail.cpp`, `unc_leaderboards/` | Save Zombies counters, quest and Navcard progress locally. Check the leaderboard views after a restart. These files do not provide a global ranking service. |

For achievement popups, wire `unc_achievement_toast.cpp` into the UI and sound lifecycle. Use [the medal](../client/tools/unc/unc_medal) and [popup sound](../client/tools/unc/unc_sound). The PC loader looks for the zone under `custom` and its bank under `sound`. Rebuild assets for other platforms.

## Host migration

Start with a host, a successor and a follower. Compare `sv_client_mp.cpp` for admission, `com_frame_client.cpp` for the frame pump, and `g_save_mp.cpp` and `sv_migration.cpp` for saving and restoring the match.

1. Exchange `uncMigCap` as protocol.family.role. Keep unknown and unsupported peers out of the election. Probe ordinary UNC lobbies as well as matchmaking. A ping reply alone does not qualify a successor.
2. Bind the roster to admitted identities and endpoints. Invalidate stale plans when membership changes. Keep a validated checkpoint before committing a takeover. Preserve session, seats, scores, award receipts and listing details.
3. Show the native migration screen during handoff. Restore the match, reconnect the remaining players and register the replacement with UNC. Confirm that the old listing disappears and a new player can join the replacement. Keep the original PIN if one was set.
4. Test a graceful exit, a crash after commit and a better-ping handoff separately. Relayed players cannot act as direct successors. The [Wii U F148 follower](../ports/wiiu/unc_migrate_game.c) requires a private direct route to a Windows donor. Its offline checkpoint code does not establish Wii U hosting parity.

## Before you ship

- [ ] Join a waiting lobby and a running match from a second platform. Try a full lobby, an incorrect PIN and missing content. Check counts after each refusal.
- [ ] Finish two rounds. Keep the same group, vote again and check that only one listing remains.
- [ ] Record a kill before migration and another afterwards. Compare the scoreboard, report and saved XP after restart. Replay an award and check that XP stays put.
- [ ] Switch Unlock All on and back off. Confirm earned classes, weapon progress and Prestige survive. Check that a PIN match leaves earned XP untouched.
- [ ] Check MOTD dismissal, globe, voice mute, Zombies ready status and a Kennel to regular MP transition on the target device.
- [ ] Record both build revisions and the connection type. Share redacted failures with the owner before public testing.

The standalone tests cover checkpoint framing, front matter and VM validation. The optional writer round trip requires the engine's Win32 MemoryFile reader, [test bridge](../client/tools/unc/tests/migration_memoryfile_adapter.cpp) built with the game prelude, and LZO decoder. Pass their object or library paths as a semicolon-separated CMake list in `UNC_READER_OBJECTS`. Run the resulting `checkpoint_writer` test in addition to the in-game checks.
