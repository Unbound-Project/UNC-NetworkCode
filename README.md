[![Unbound Network Crossplay](integration/brand/unc.svg)](https://unc-bo2.fun/)

<p align="center">
  <a href="https://unc-bo2.fun/"><strong>UNC website</strong></a> &nbsp; / &nbsp;
  <a href="https://github.com/tonytrawl/bo2-unbound"><strong>Unbound HQ</strong></a> &nbsp; / &nbsp;
  <a href="https://discord.gg/qvZuWUaZwp"><strong>Unbound Discord</strong></a> &nbsp; / &nbsp;
  <a href="https://buymeacoffee.com/tonytrawl"><strong>Buy me a coffee</strong></a>
</p>

<h1 align="center">Unbound Network Crossplay</h1>

<p align="center">
  Developed and maintained by<br>
  <strong><a href="https://github.com/tonytrawl">tonytrawl (ToeKnee)</a></strong>
</p>

<p align="center">
  With contributions from the Requiem team<br>
  <a href="https://github.com/HDErick">HDErick</a> &nbsp; · &nbsp;
  <a href="https://github.com/SoldadoGhost">SoldadoGhost</a> &nbsp; · &nbsp;
  <a href="https://github.com/mestretm">MestreTM</a> &nbsp; · &nbsp;
  <a href="https://github.com/Nikicx21">JF</a>
</p>

UNC brings Black Ops II players together in one server browser across six platforms.

**Play now** · PC, Android, Nintendo Switch, Nintendo Switch 2, Xbox Series X|S and Wii U.

**Coming soon** · PS Vita, iOS, macOS, Linux, PlayStation 3 and Xbox 360.

[Find your platform and get started](https://unc-bo2.fun/#platforms)

## On the network

![Players online](https://img.shields.io/badge/dynamic/json?url=http%3A%2F%2Fconnect.unc-bo2.fun%3A20801%2Fstats.json&query=%24.players&label=Players+online&color=ff7844&labelColor=171919&style=flat-square&cacheSeconds=300)
![Unique today](https://img.shields.io/badge/dynamic/json?url=http%3A%2F%2Fconnect.unc-bo2.fun%3A20801%2Fstats.json&query=%24.unique_today&label=Unique+today&color=ff7844&labelColor=171919&style=flat-square&cacheSeconds=300)
![Servers](https://img.shields.io/badge/dynamic/json?url=http%3A%2F%2Fconnect.unc-bo2.fun%3A20801%2Fstats.json&query=%24.servers&label=Servers&color=ff7844&labelColor=171919&style=flat-square&cacheSeconds=300)

Counts are cached and can lag a few minutes. **Unique today** counts each player once since 00:00 UTC, even if they reconnect.

## Bringing a port to UNC?

Start with the [implementation guide](integration/HANDOFF.md). It covers integration rules, platform registration and your first lobby.

You'll need a T6 engine checkout, game content, your platform's build tools and two test profiles. The kit includes client and listen-server code.

| Task | Guide |
| --- | --- |
| Show player counts and the optional spinning globe in MP and Zombies | [Server stats and globe](integration/ACTIVITY.md) |
| Keep a match going when the host leaves | [Host migration](integration/MIGRATION.md) |
| Tell guests whether they need a mod before joining | [Modded lobbies](integration/MODS.md) |
| Add Project Kennel to Party Games | [Kennel setup](project-kennel/README.md) |
| Save XP, weapons and classes on the device | [Player progress](integration/HANDOFF.md#player-progress) |

> [!WARNING]
> A faulty integration can get players or an entire project banned from UNC. Test on a private index first. If the client floods the directory, reports the wrong identity or awards XP in restricted matches, take it offline and fix the issue before reconnecting.

## Source guide

| Feature | Files |
| --- | --- |
| Directory, presence, lobby listings, joins and relays | [Network transport](client/Game/Client/Executable/modules/net_direct_pc) |
| Online menus, browser and Message of the Day | [Lua and native bindings](client/Game/Client/Executable/modules/lui_pc/server_browser) |
| Player and lobby host icons | [Shared icons and setup for all platforms](integration/platform-icons/README.md) · [PPC console atlas](ports/ppc/platform-icons/README.md) |
| Find Match, playlists and map votes | [Party code](client/Game/Client/Executable/modules/cl_party_pc) and [example catalog](client/tools/unc/playlists.json) |
| XP, weapon attachments, camos, Prestige and Zombies stats | [Progression](client/Engine/src/live/live_stats/unc_progression.inc), [local saves](client/Game/Client/Executable/modules/cl_ui_pc) and [host awards](client/Game/Server/Modules/unc_awards.inc) |
| Host migration | [Frame loop](client/Game/Client/Executable/modules/com_frame_pc), [checkpoints](client/Engine/Include) and [host code](client/Game/Server/Modules) |
| Project Kennel | [Build instructions and assets](project-kennel) and [menu code](client/ui/t6/kennel.lua) |
| Voice | [Device and packet code](client/Game/Client/Executable/modules/snd_pc) and [codec](vendor/unc_voice/codec) |
| PowerPC (PPC) | [PL1UB6 + M76U source](ports/ppc/README.md) · [PS3 and Xbox 360 port helper](ports/ppc/PORTING.md) |

### What ships with a port

Keep the **Server Browser** and **matchmaking** menus, with UNC visible throughout both. Every build identifies its platform. Public releases also show [platform icons](integration/platform-icons/README.md) for hosts and players. Early builds and betas may wait on the artwork.

The [optional examples](optional/README.md) cover achievement popups, the achievement menu and token claims, emblems and calling cards, local Zombies leaderboards and globe graphics. The default staging command leaves them out. Pick the ones that suit your players. Heatmap data stays in core.

[Project Kennel](project-kennel/README.md) is a separate playlist package. A normal clone contains its source assets. Add `--with-kennel` to stage them for a port that supports `k9`.

## PowerPC platform example

UNC was originally built for the Wii U. The [PowerPC example](ports/ppc/README.md) uses the network code from the Wii U RPL. Much of it should translate well to other seventh-generation PowerPC consoles. The guide points out which parts you can reuse and where you'll need to connect the code to your own engine.

## Build and test on Windows

Run these commands from the repository root with Python 3, CMake 3.20 or newer and Visual Studio 2022 with C++ installed. Pick a new output folder.

```powershell
python integration/stage.py D:\UNC-review
cmake -S . -B D:\UNC-tests -G "Visual Studio 17 2022" -A Win32
cmake --build D:\UNC-tests --config Debug
ctest --test-dir D:\UNC-tests -C Debug --output-on-failure
```

The staging command generates the browser code. To include engine reference files, add `--engine D:\T6-Rebuild` with a [compatible checkout](integration/HANDOFF.md#prepare-your-source). The tests run without a public lobby. They cover the libraries and selected game logic. Run the [in-game checks](integration/HANDOFF.md#before-you-ship) on each target before release.

## License

The [UNC NetworkCode License](LICENSE) allows you to use, modify and distribute the original UNC code for UNC integrations. That includes private compatibility testing and ports that also support LAN play. Using the code for a separate network requires permission from the relevant rights holders.

Separate GPLv3 or other independently licensed components can ship alongside UNC. Keep both licenses with the project and release, and identify what each covers. See [section 3a](LICENSE) before combining code into one program.

Keep the license and credits with your release. Follow the [in-game and project page credit rules](integration/HANDOFF.md#integration-rules) and check the [third-party notices](THIRD_PARTY.md) before packaging content.

## Help improve UNC

[Report a bug or suggest a change](https://github.com/Unbound-Project/UNC-NetworkCode/issues/new/choose). Include the platform and build so we can reproduce it. [Contribution instructions](.github/CONTRIBUTING.md) explain how to submit code. @tonytrawl makes the final call on changes to main.
