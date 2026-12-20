<img src="brand/mark.svg" width="26" align="left" alt="UNC">

[NetworkCode](../README.md) &nbsp; / &nbsp; [Integration](HANDOFF.md) &nbsp; / &nbsp; [Stats and globe](ACTIVITY.md) &nbsp; / &nbsp; [Host migration](MIGRATION.md) &nbsp; / &nbsp; [Mods](MODS.md) &nbsp; / &nbsp; [Kennel](../project-kennel/README.md)

# Modded lobbies

A guest needs two answers before joining. **Is the host running a modified game?** And **do I need files to play?** Keep those answers separate. A host can run a server script without sending guests a single file.

| Host setup | What the guest should see |
| --- | --- |
| Stock browser lobby | Normal join. Ask for the PIN if the listing is locked. |
| Loose server GSC only | Show **Modded**. A confirmed server-only scan allows a join without downloading the host's scripts. |
| Mod with client assets | Show **Modded** and the required mod. Compare files before restarting into the mod. |
| Hosted Unlock All | Show **Modded**. Use the separate profile for the session. No mod download is needed just for Unlock All. |
| Native Project Kennel | Check k9 content is installed. Leave `fs_game` empty. |

## When hosting

1. Follow `NetDirect_HostIsModded` and `NetDirect_HostModFiles` in [net_direct_client.cpp](../client/Game/Client/Executable/modules/net_direct_pc/net_direct_client.cpp). Advertise `modded` separately from `mod` and `modhash`. Keep the legacy ` [MODDED]` name suffix on the wire when required. Leave the saved lobby name alone.
2. Let [the scanner](../client/Game/Client/Executable/modules/net_direct_pc/net_direct_mod.cpp) finish. Only a completed scan with at least one loose `.gsc` under `scripts`, `raw` or `maps` can qualify as server-only. It permits a short list of metadata files. Client scripts, packs, unknown files, links and a conflicting legacy folder rule out the shortcut.
3. For a full mod, build the sorted manifest and publish it through `NetDirectIndex_HostMod`. Each line holds a filename, byte count and SHA-256. The short listing hash is the first 16 hex digits of the manifest hash. Refresh the listing when it becomes available.
4. Keep loose scripts out of matchmaking. A browser host running mods, private PIN rules or Unlock All must keep earned progress off. Check the [award code](../client/Game/Server/Modules/unc_awards.inc) and the client's `T uncmod` handling even when a player joins directly.

## When joining

Request the manifest by listing ID with the PIN if required. Check the lobby still matches the selection. A full mod needs `mod.ff` or `mod_load.ff`. The [transfer limits](../client/Game/Client/Executable/modules/net_direct_pc/net_direct_mod.h) allow up to 16 top-level files in a 1,200-byte list buffer. Accepted extensions are `.ff`, `.ipak`, `.iwd`, `.sabl` and `.sabs`.

Run `NetDirectMod_Start` in compare mode first. Show the player the source, file count and transfer size. Respect cancellation. If the player agrees, use the download job, check each size and digest, then load the mod and rejoin only after the entire set passes.

> [!CAUTION]
> The reference downloader supports plain HTTP with no redirects. It reads files under `<sv_wwwBaseURL>/mods/<mod>/<filename>`. A matching digest establishes agreement with the host's list. It cannot establish that the host or its files are trustworthy. Keep downloads optional and allow a manual install from a trusted source.

## Test a change

Run `ctest --test-dir D:\UNC-tests -C Debug -R mod_inventory --output-on-failure`. The [fixture](../tests/mods.cmake) checks empty folders, a server script, client content, unknown files and a second install path.

Then join a hosted script lobby from a clean guest. Confirm the mod label stays visible, the guest gets no download prompt and earned XP stays unchanged. Repeat with a full mod. Cancel once, try a mismatched file, then join with the correct install. Return to a clean lobby and check that the mod and session profile have cleared.
