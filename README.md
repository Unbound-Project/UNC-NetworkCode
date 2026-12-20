# Unbound Network Crossplay (UNC)

Unbound Network Crossplay (UNC) is developed and maintained by [tonytrawl (ToeKnee)](https://github.com/tonytrawl), with contributions from the Requiem team.

Building UNC into a T6 port? Start with the [integration guide](integration/HANDOFF.md). It walks through a first join, a full match and a host change. Use a separate test profile and a private index while you bring the port up.

**A bad integration can get players or an entire project banned from UNC.** If your build floods the directory, reports the wrong identity or awards progress in a restricted match, take it offline and fix it before reconnecting.

The Wii U example uses F148 and the M70T menu. You need your own engine checkout, game content and platform tools. The kit includes client source, listen-server code and the inputs for Project Kennel. UNC service credentials stay off the client.

## Where to look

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

## Try it locally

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
