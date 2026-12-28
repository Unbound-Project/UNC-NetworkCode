<img src="brand/mark.svg" width="26" align="left" alt="UNC">

[NetworkCode](../README.md) &nbsp; / &nbsp; [Integration](HANDOFF.md) &nbsp; / &nbsp; [Stats and globe](ACTIVITY.md) &nbsp; / &nbsp; [Host migration](MIGRATION.md) &nbsp; / &nbsp; [Mods](MODS.md) &nbsp; / &nbsp; [Kennel](../project-kennel/README.md)

# Host migration

Start with three players on a private test network. A hosts, B can take over and C follows. Keep a fourth client outside the match to check what a new player sees in the browser.

The peers decide who takes over. UNC lists the replacement so the next player can find the match. Test both parts. It's possible for B and C to keep playing while the lobby has disappeared from the directory.

## Who can take over?

The connect field `uncMigCap` carries **protocol.family.role**. It's independent of the directory platform ID and the game state's `uncVer`.

| Example | What the host can count on |
| --- | --- |
| `2.1.3` | Family 1 peer that can restore a compatible checkpoint and host, subject to admission and direct reachability |
| `2.2.2` | Wii U PL1UB6 follower and voter on a private direct route. It cannot take over the match. |
| Missing, invalid or mismatched identity | Keep the player out of the election. Never invent a capability for them. |

Check [admission](../client/Game/Server/Modules/unc_migration_admission.inc) against the actual connection and admitted XUID. A relayed peer cannot be the direct successor. Family 1 supports direct peers on separate networks when reachable. A good ping to the directory says nothing about whether C can reach B.

## Follow one handover

| Stage | What to wire up |
| --- | --- |
| Measure | [Probe direct peers](../client/Game/Client/Executable/modules/net_direct_pc/net_direct_migration_probe.inc) in ordinary UNC lobbies and matchmaking. Keep dedicated servers out. |
| Agree | [Build the roster](../client/Game/Client/Executable/modules/net_direct_pc/net_direct_standby.inc) from admitted players. Collect reachability reports, agree on a candidate and commit the plan. On a roster change, retire the stale plan and collect fresh reports. |
| Save | Wire [the frame pump](../client/Game/Client/Executable/modules/com_frame_pc/unc_migration_frame_pump.inc) to the [listen server](../client/Game/Server/Modules). Validate the checkpoint before use. Keep the last usable copy while the next one is incomplete. |
| Restore | Use the [native migration screen and frame loop](../client/Game/Client/Executable/modules/com_frame_pc/unc_migration_frame.inc). Stop the old host from advancing play during handoff. Restore the session, client seats, scores and award receipts. Check reconnecting identities before returning a seat. |
| List | Apply the [saved listing](../client/Engine/Include/unc_migration_listing.h) after the successor starts. Preserve map, mode, capacity, privacy and playlist. Check the old host stops publishing and the new listing accepts joins. |

If there's no valid successor or checkpoint, take the disconnect path. Don't start a new match and present it as a recovered one.

## Run the checks separately

1. **Host leaves** · Score once on C. Record score, kills and XP. After the plan commits, leave through A's menu. B and C should resume at the same score.
2. **Host crashes** · Start fresh and wait for a committed plan and validated checkpoint. Stop A without a graceful exit. Check the last committed state on B and C. Repeat before a plan exists and confirm the clients exit cleanly.
3. **Better ping** · Give B a consistently better direct route in a controlled session. Confirm one handover, advancing snapshots and no repeated switch between hosts.
4. **New join** · Refresh the fourth client's browser. Join the replacement. Try the wrong PIN first in a locked Zombies lobby. Keep matchmaking free of PINs.
5. **After action** · In an eligible MP match, earn XP on both sides of the handover. Replay a previously acknowledged award. Finish normally, compare the report to the profile after restart and check that the party returns together. Use a separate PIN match to verify zero earned XP.

The [protocol fixtures](../tests/vectors.json) and [Windows to follower test](../client/tools/test_unc_direct_migration_transport.cpp) cover message handling. The [Wii U adapter](../ports/ppc/unc_migrate_game.c) and the target game's save reader still need an in-game run. Record both builds, connection type, plan state and the first stage that failed. Leave PINs, cookies, addresses and player identities out of shared logs.
