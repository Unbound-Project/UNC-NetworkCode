<img src="../../integration/brand/mark.svg" width="26" align="left" alt="UNC">

[NetworkCode](../../README.md) · [Integration rules](../../integration/HANDOFF.md#integration-rules) · [Host migration](../../integration/MIGRATION.md)

# PowerPC platform example

The Wii U was the first platform UNC was built for. This example comes from the netcode in its RPL, the module that connects the game to UNC. The C code should translate well to other seventh-generation consoles with PowerPC CPUs, especially where the game also uses 32-bit pointers and big-endian data.

Start with the directory client and a single lobby. That gives you a working connection before you tackle the parts that depend on how your game stores a player, a party or a snapshot.

> [!NOTE]
> This example follows the **PL1UB6 RPL and M76U menu** from the US v128 Wii U tester. It contains the UNC source, selected test data and menu artwork. You supply the game, engine bindings and build tools.

**Bringing up a PS3 or Xbox 360 port?** Start with the [seventh-generation port helper](PORTING.md). Select your platform once and run the offline check before you bind the game socket.

## What changed in PL1UB6 and M76U

| Area | What to try |
| --- | --- |
| Find Game | [Search](mm_search.inc) checks the playlist rules and ranks compatible listings using recent pings. Change the rules during a join and confirm the client stops before connecting. |
| Join and reconnect | [Lobby joins](direct.c) use the listing's supported schema hint. Rejoin a busy match and make sure old [queued packets](net_io.c) stay out of the new session. |
| Lobby return | After a handoff, [the follower](unc.c) looks for the successor's listing. Try a delayed heartbeat and make sure it never sends you back to the departing host. |
| Progress | Check [profile recovery](unc_profile.c), the public matchmaking [Unlock All rule](unc_policy.c) and [Zombies results](unc_award.c). The optional Zombies Barracks reads local results. |
| Menus | [M76U](browser.lua) moves the server counter clear of the rows and hides the globe in Find Game. [Platform badges](platform-icons/README.md) use one shared texture. |

The port keeps UNC labels visible and leaves achievements and Zombies Barracks selectable at staging time. Console controls, recording shortcuts and performance settings stay in the game project.

## Where to start

Keep platform identification in every build. Icons are required for release and may be deferred in early builds and betas. For player names and lobby titles, see the [PPC console atlas](platform-icons/README.md). It uses the same [platform IDs and artwork](../../integration/platform-icons/README.md) as the other ports. The DDS and cell coordinates are shared across console renderers. The GX2M build targets Wii U.

| Bring up | Read first | What to check on your platform |
| --- | --- | --- |
| Directory and presence | [unc.c](unc.c), [endpoint.c](endpoint.c), [resolve.c](resolve.c), [host_index.c](host_index.c) | Send a list request, handle a cookie and confirm your platform appears correctly as both guest and host. |
| Game socket | [transport.c](transport.c), [net_io.c](net_io.c), [direct.c](direct.c) | Bind the socket once. Keep a single owner for receives. Check that menu traffic and match traffic use the right thread. |
| First join | [userinfo.c](userinfo.c), [codec.c](codec.c), [schema.c](schema.c), [snapshots.c](snapshots.c) | Check the protocol and field layout against a known working peer. Watch for the first advancing snapshot. |
| Hosting | [host_runtime.c](host_runtime.c), [host_transport.c](host_transport.c), [host_snapshot.c](host_snapshot.c), [host_usercmd.c](host_usercmd.c) | Join from a second platform. Verify movement in both directions, then leave and reclaim the slot. |
| Online menus | [browser.lua](browser.lua), [matchmaking.inc](matchmaking.inc), [mm_catalog.c](mm_catalog.c), [mm_vote.c](mm_vote.c) | Keep UNC visible. Check playlist selection, voting and the return to the same party. |
| Saves and match rules | [unc_policy.c](unc_policy.c), [unc_award.c](unc_award.c), [unc_profile.c](unc_profile.c), [profile_classes.c](profile_classes.c) | Bind local storage and check the active profile before writing XP. Verify earned classes after turning Unlock All off. |
| Migration | [unc_migrate.c](unc_migrate.c), [unc_migrate_game.c](unc_migrate_game.c) | Supply the seven `mig_env_*` callbacks in [unc_migrate.h](unc_migrate.h). Test a host leaving and a crash after a committed plan separately. |

## What changes on another PowerPC console?

**Keep the packets compatible.** The [field tables](schema.c) describe the reference game's layout. Compare them with your engine before using them. The [size checks](schema.h) cover the Wii U ABI. Matching those sizes alone doesn't prove that a field sits at the same offset. Check byte order, bit packing, alignment and the actual data behind each pointer. Compare encoded bytes with a known fixture before changing a checksum.

**Replace the Wii U bindings.** Supply your own socket calls, clock, thread scheduling, storage, controller input and renderer. Resolve the native game functions for your build. The Wii U addresses, structure offsets, register conventions and [award hook](unc_award.S) belong to that build. Check the platform's calling convention before writing any assembly.

**Use your platform's identity.** [port_target.h](port_target.h) selects the guest list request in [unc.c](unc.c), host heartbeat in [host_index.c](host_index.c) and player tag in [unc_badges.c](unc_badges.c). The default is `wiiu`. Send the directory ID in presence messages. Follow [platform registration](../../integration/HANDOFF.md#register-your-platform) and send tonytrawl your ID on Discord so the player and server counts are labeled correctly. To be featured on the UNC site, include your project name, website, public Discord invite and GitHub repository.

**Advertise only tested migration support.** The [connect handler](codec.c) sends `2.2.2` when eligible. It can vote and follow a Windows host on a private direct connection. Sharing a CPU family does not guarantee that two games can restore the same checkpoint. Leave the capability out until your adapter works. [unc_checkpoint.c](unc_checkpoint.c) is an offline experiment and is not wired into the Wii U follower.

The [staging options](../../optional/README.md) add the achievement carousel and local Zombies leaderboard independently. The native map selector and heatmap receiver work without the T6 globe graphics.

## Check a port

From the repository root, run the [Windows suite](../../README.md#build-and-test-on-windows) first. It includes the portable C library and the Windows host to PowerPC follower test. For the wider RPL checks, use Python 3 and Zig 0.13.0. Choose an existing scratch directory.

```powershell
python ports/ppc/check.py --scratch D:\ --zig C:\tools\zig\zig.exe --bearssl D:\src\bearssl-0.6
```

The [checker](check.py) compiles big-endian PowerPC objects for the 750 target and runs the C fixtures on the development machine. The TLS adapter uses BearSSL 0.6 headers. Without `--bearssl`, the checker skips that adapter. [bearssl_files.txt](bearssl_files.txt) lists the library sources used by the RPL.

A passing compile checks the object format. The fixtures stand in for engine calls. Finish on your target with a real join, a full round, a lobby return and a profile reload. Check [the release list](../../integration/HANDOFF.md#before-you-ship) before opening public lobbies.
