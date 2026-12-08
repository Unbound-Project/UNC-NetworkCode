# UNC NetworkCode

Client-side source for integrating UNC into a T6 port. The Windows reference comes from the Erik-based UNC client. The Wii U reference comes from F147, including relay-aware Find Game, reporting the local player's lobby, and session return. The engine-independent C library and the Windows transport can be consumed directly with CMake. Game-specific adapters are supplied as source for each port to bind to its own engine.

## Add it to a port

Pin a revision in your game repository so a network update can be reviewed and tested before you ship it.

```sh
git submodule add https://github.com/Unbound-Project/UNC-NetworkCode.git third_party/unc
```

```cmake
add_subdirectory(third_party/unc)
target_link_libraries(your_game PRIVATE UNC::wire)
if(WIN32)
  target_link_libraries(your_game PRIVATE UNC::transport)
endif()
```

Replace `your_game` with your executable target. To pick up a fix, fetch in the submodule, check out the desired commit, run the tests below, then commit the updated submodule pointer in the game repository.

| Component | Source | What the port supplies |
| --- | --- | --- |
| Endpoint parsing, voice framing and migration follower | [C library](ports/wiiu/unc_migrate.h) | For migration, implement the six `mig_env_*` callbacks declared in the header, including reliable commands, local identity and UDP sends. |
| Directory, presence, persistent lobbies, NAT traversal and relay joins | [Windows transport](Game/Client/Executable/modules/net_direct_pc), [Wii U directory](ports/wiiu/unc.c) | Own the game socket and frame loop. The Windows library includes Winsock, discovery and firewall helpers. Console/mobile ports need their platform's socket, resolver and threading APIs. |
| Playlists and map votes | [PC party adapter](Game/Client/Executable/modules/cl_party_pc), [Wii U search](ports/wiiu/mm_search.inc) | Supply installed-map checks, the native party state and menu events. Keep the lobby's playlist revision across rounds. |
| Host migration and lobby re-registration | [PC frame adapter](Game/Client/Executable/modules/com_frame_pc), [listen-server adapters](Game/Server/Modules), [Wii U follower](ports/wiiu/unc_migrate_game.c) | Supply native save/load, seat admission, session reconnect and migration-screen calls. Preserve the protocol's platform and endpoint eligibility checks. |
| Optional services | [PC voice](Game/Client/Executable/modules/snd_pc), [Speex wrapper](vendor/unc_voice/codec), [Wii U MOTD](ports/wiiu/unc_motd.c) | Supply microphone/playback and a compatible codec. The Wii U HTTPS adapter expects BearSSL. Use the platform's existing TLS implementation where appropriate. |

### Wire the game loop

1. Set the index address and identity on entering UNC. The Windows default is `connect.unc-bo2.fun:20800/UDP`. Use a stable local player code and the port's actual platform identifier. Drive `NetDirectIndex_ClientFrame` and `NetDirectIndex_PresenceFrame` on the game loop.
2. Dispatch incoming UDP through the handlers in [net_direct_client.cpp](Game/Client/Executable/modules/net_direct_pc/net_direct_client.cpp). Preserve source-address checks, handler order and consumed-packet results. The Windows index API takes IP addresses in network order and ports in host order. Use `NetDirectIndex_SocketChanged` when replacing the socket.
3. Bind the browser to `NetDirectIndex_RequestList`, `GetList`, and `RequestJoin`. Follow the returned lobby or in-game route, including relay fallback and PIN prompts. Publish a hosted lobby from the waiting room and update it as occupancy or phase changes.
4. For migration, the PC frame pump shows registration, ordering and checkpoint transport. The admission fragment belongs beside the native direct-connect handler. Feed the follower reliable roster commands and peer datagrams, tick the state machine and apply its decision through the native reconnect path. The wire library alone cannot restore an engine world. Current PC code gates native checkpoint transfer and LAN testing. Validate those paths on the intended topology before enabling a port to host migrations.
5. Integrate the engine adapters selectively. The PC files retain Erik's relative paths and expect T6 engine declarations, dvars and hooks. The Wii U game-facing files use Wii U ABI, SDK calls and in some cases build-specific addresses. Use their packet and lifecycle behavior as the reference when implementing Android or Switch bindings.

### Build and verify

From the repository root on Windows with Visual Studio 2022 and CMake:

```sh
cmake -S . -B build -G "Visual Studio 17 2022" -A Win32
cmake --build build --config Debug
ctest --test-dir build -C Debug --output-on-failure
```

The standalone suite exercises a consumer linking both libraries, playlist transport, map votes, candidate ratings, probes, listing serialization and a Windows host paired with the actual C follower. It uses local fixtures and [revision 5 migration vectors](tests/vectors.json). A platform release also needs an in-game join, a lobby-to-match-to-lobby cycle and a host departure on the intended hardware and network.

The repo contains integration sources, test fixtures and build instructions. The full game, SDKs, game assets, production infrastructure and administrator configuration are provided separately by their respective projects.
