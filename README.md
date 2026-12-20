[![Unbound Network Crossplay](integration/brand/unc.svg)](https://unc-bo2.fun/)

<p align="center">
  <a href="https://unc-bo2.fun/"><strong>UNC website</strong></a> &nbsp; / &nbsp;
  <a href="https://github.com/Unbound-Project/unboundHQ"><strong>Unbound HQ</strong></a> &nbsp; / &nbsp;
  <a href="https://discord.gg/qvZuWUaZwp"><strong>Unbound Discord</strong></a>
</p>

# Unbound Network Crossplay

UNC connects Black Ops II players on PC, Android, Switch and Wii U. [tonytrawl (ToeKnee)](https://github.com/tonytrawl) develops and maintains the network with contributions from the Requiem team.

## On the network

![Players online](https://img.shields.io/badge/dynamic/json?url=http%3A%2F%2Fconnect.unc-bo2.fun%3A20801%2Fstats.json&query=%24.players&label=Players+online&color=ff7844&labelColor=171919&style=flat-square&cacheSeconds=300)
![Unique today](https://img.shields.io/badge/dynamic/json?url=http%3A%2F%2Fconnect.unc-bo2.fun%3A20801%2Fstats.json&query=%24.unique_today&label=Unique+today&color=ff7844&labelColor=171919&style=flat-square&cacheSeconds=300)
![Servers](https://img.shields.io/badge/dynamic/json?url=http%3A%2F%2Fconnect.unc-bo2.fun%3A20801%2Fstats.json&query=%24.servers&label=Servers&color=ff7844&labelColor=171919&style=flat-square&cacheSeconds=300)

Counts are cached and can lag a few minutes. **Unique today** counts each player once since 00:00 UTC, even if they reconnect.

## Bringing a port to UNC?

Design your own menus. Keep the [UNC network dialect and host/client rules](integration/HANDOFF.md#integration-rules) compatible so players on different platforms can play together.

[Set your platform ID](integration/HANDOFF.md#register-your-platform) and send it to **tonytrawl** on the [Unbound Discord](https://discord.gg/qvZuWUaZwp) before release. That's how we label your players and servers correctly on the website and stats pages.

Start with [your first lobby](integration/HANDOFF.md#connect-and-publish-a-lobby). You'll need a T6 engine checkout, game content, your platform's build tools and two test profiles. The kit includes client and listen-server code. The Wii U example pairs F148 with the M70T menu.

| Task | Guide |
| --- | --- |
| Show player counts and the spinning globe in MP and Zombies | [Server stats and globe](integration/ACTIVITY.md) |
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
| Online menus, browser, globe and Message of the Day | [Lua and native bindings](client/Game/Client/Executable/modules/lui_pc/server_browser) |
| Find Match, playlists and map votes | [Party code](client/Game/Client/Executable/modules/cl_party_pc) and [example catalog](client/tools/unc/playlists.json) |
| XP, weapon attachments, camos, Prestige and Zombies stats | [Progression](client/Engine/src/live/live_stats/unc_progression.inc), [local saves](client/Game/Client/Executable/modules/cl_ui_pc) and [host awards](client/Game/Server/Modules/unc_awards.inc) |
| Host migration | [Frame loop](client/Game/Client/Executable/modules/com_frame_pc), [checkpoints](client/Engine/Include) and [host code](client/Game/Server/Modules) |
| Project Kennel | [Build instructions and assets](project-kennel) and [menu code](client/ui/t6/kennel.lua) |
| Voice | [Device and packet code](client/Game/Client/Executable/modules/snd_pc) and [codec](vendor/unc_voice/codec) |
| Wii U | [Platform source](ports/wiiu) |

## Build and test on Windows

Run these commands from the repository root with Python 3, CMake 3.20 or newer and Visual Studio 2022 with C++ installed. Pick a new output folder.

```powershell
python integration/stage.py D:\UNC-review
cmake -S . -B D:\UNC-tests -G "Visual Studio 17 2022" -A Win32
cmake --build D:\UNC-tests --config Debug
ctest --test-dir D:\UNC-tests -C Debug --output-on-failure
```

The staging command generates the browser code. To include engine reference files, add `--engine D:\T6-Rebuild` with a [compatible checkout](integration/HANDOFF.md#prepare-your-source). The tests run without a public lobby. They cover the libraries and selected game logic. Run the [in-game checks](integration/HANDOFF.md#before-you-ship) on each target before release.

## Help improve UNC

[Report a bug or suggest a change](https://github.com/Unbound-Project/UNC-NetworkCode/issues/new/choose). Include the platform and build so we can reproduce it. [Contribution instructions](.github/CONTRIBUTING.md) explain how to submit code. @tonytrawl makes the final call on changes to main.
