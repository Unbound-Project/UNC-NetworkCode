[PowerPC example](README.md) / [Integration rules](../../integration/HANDOFF.md#integration-rules)

# Bringing UNC to a seventh-generation PowerPC console

Start with a build that can already host and join a LAN game. Keep that working while you add the UNC directory and the crossplay adapter. The Wii U source shows where the engine calls belong. Its addresses and structure offsets belong to one game build.

## 1. Pick one identity

Set `UNC_PPC_TARGET` in the compile definitions for the whole target. The values in [port_target.h](port_target.h) select these existing identifiers.

| Target | Compile definition | Directory | Player info |
| --- | --- | --- | --- |
| PlayStation 3 | `-DUNC_PPC_TARGET=UNC_PPC_PS3` | `ps3` | `PS3` |
| Xbox 360 | `-DUNC_PPC_TARGET=UNC_PPC_X360` | `xbox` | `XBOX` |
| Wii U reference | Default | `wiiu` | `WIIU` |

Use your compiler's equivalent flag if it takes a different spelling. This selects identification and disables the Wii U follower on the other targets. It does not supply a console SDK, engine addresses or a renderer. When two platforms share a checkout, give each its own object directory.

## 2. Check the target before opening a socket

Compile [port_probe.c](port_probe.c) and [voice_wire.c](voice_wire.c) with your target compiler. Call this from a debug build and inspect the return value.

```c
#include "port_probe.h"

unsigned check_unc_adapter(void) {
    return unc_port_probe();
}
```

Zero means the tested assumptions hold. Add the following flags together to decode a result. For example, 6 is normal on a little-endian desktop with 64-bit pointers.

| Bit value | What to check |
| --- | --- |
| 1 | The adapter expects 8-bit bytes, 16-bit shorts, 32-bit unsigned ints and 64-bit unsigned long longs. Fix widths first and rerun. |
| 2 | This example stores pointers in 32-bit slots. Use a target-specific address adapter if pointers are wider. |
| 4 | Native byte order differs from the big-endian example. Check each field at the packet boundary. |
| 8 | A synthetic voice packet failed to decode into the expected recipient mask and timestamp. |
| 16 | Encoding the native frame did not reproduce the expected wire bytes. |
| 32 | A truncated frame was accepted or changed the first output byte or clock. |

The probe uses no game data or network traffic. A pass covers one packet format. You still need to compare your game structures and calling convention with your own build.

## 3. Connect one piece at a time

| Step | Bind on your target | Pass condition |
| --- | --- | --- |
| Directory | [resolve.c](resolve.c), [unc.c](unc.c), [host_index.c](host_index.c) | A private test directory sees the same platform when you list and host. A cookie retry keeps that ID. |
| Join | [transport.c](transport.c), [net_io.c](net_io.c), [party.c](party.c) | A guest joins before the match, receives advancing snapshots and can leave and rejoin. Check socket ownership and byte order first if it stalls. |
| Gameplay | [schema.c](schema.c), [host_usercmd.c](host_usercmd.c), [host_snapshot.c](host_snapshot.c) | A known working peer sees movement and scores both ways. Check offsets for commands, player state and client slots rather than copying native structs across platforms. |
| UI | [Badges and atlas](platform-icons/README.md), [browser.lua](browser.lua) | Your own icon is correct, missing IDs stay blank and recycled rows clear. Keep UNC visible on the browser and matchmaking screens. |
| Profile | [unc_profile.c](unc_profile.c), [unc_award.c](unc_award.c) | A profile survives restart. Switching Unlock All off restores earned progress. PIN and modified games do not award public progress. |

Run the [offline fixtures](README.md#check-a-port) first. The checker repeats directory, heartbeat, atlas and probe tests under all three identities on the development machine. Run the probe again on your console.

## 4. Keep migration off until tested

A shared CPU architecture says nothing about checkpoint compatibility. Leave `uncMigCap` absent while porting. The Wii U reference can vote and follow a compatible Windows donor over a private direct route. It cannot take over. Agree on the checkpoint family and run the [three-player test](../../integration/MIGRATION.md) before enabling any role.

Before public testing, [register the platform](../../integration/HANDOFF.md#register-your-platform) with tonytrawl on Discord. Include your project links and the identifiers you tested.
