# Client packet timing

[Integration guide](HANDOFF.md) / Client packet timing

These changes are off by default. They keep the existing UNC messages, commands and migration rules.

## Enable browser and receive timing

Choose one way to build the client.

- **Staging**. Run `python integration/stage.py D:\UNC-timing --with-client-timing` with a new output folder. Only the staged copy of `net_direct_socket.h` gets the new default.
- **CMake**. Configure with `-DUNC_CLIENT_TIMING=ON`. On Windows, targets linking `UNC::transport` inherit the setting.
- **Your own build**. Define `UNC_CLIENT_TIMING=1` for the socket, browser and client together. Rebuild all three so the receive loop and socket agree on return values.

The optional input change below is a manual engine edit. The staging tool and CMake leave your input scheduler alone.

## When to send input

Check your engine's `CL_ReadyToSendPacket` before changing anything. The PC client we tested waits for **more than 32 ms** since its previous packet. Two 16 ms frames add up to exactly 32 ms, so the client can wait a third frame.

If your port has the same check, let the primary player send at exactly 32 ms during active UNC play. Keep the engine's existing checks before this point, including the loopback shortcut. Use the same elapsed time and previous outgoing packet slot as the current code.

```cpp
// Inside CL_ReadyToSendPacket, just before the existing elapsed > 32 check.
#if UNC_CLIENT_TIMING
if (elapsed == 32 && param_1 == LOCAL_CLIENT_0 &&
    clientUIActives[0].connectionState == CA_ACTIVE &&
    clientUIActives[0].migrationState == CMSTATE_INACTIVE &&
    NET_IsDirectAdr_NotRetail(&clientConnections->netchan.remoteAddress)) {
    return 1;
}
#endif
return elapsed > 32;
```

Make sure this file sees the same setting through `net_direct_socket.h` or a compiler definition. The PC engine defines `NET_IsDirectAdr_NotRetail(netadr_t *)` in `Engine/src/platform/win_net.cpp`. Declare it with the same C++ linkage if your translation unit needs the declaration. A port with a different clock or its own send scheduler should check actual packet spacing first. Leave loading, split-screen guests, demos and migration alone. Keep input redundancy and the normal socket path.

Sending a little earlier can also mean sending more packets. Check bandwidth, frame time and battery use on the devices you ship. A client that already sends at 32 ms gets no benefit from this change.

## Receiving packets

In the [Windows socket](../client/Game/Client/Executable/modules/net_direct_pc/net_direct_socket.cpp), a positive return value means data arrived. Zero stops the read loop. A negative result means the socket consumed a discarded datagram or a UDP reset. The [client](../client/Game/Client/Executable/modules/net_direct_pc/net_direct_client.cpp) counts it toward the existing 64-read limit and checks the next packet. If you supply your own socket wrapper, return zero on would-block and persistent errors.

## Reading the numbers

The [browser](../client/Game/Client/Executable/modules/net_direct_pc/net_direct_index.cpp) times each direct ping against the request the host answered. Retries keep the first request's deadline. A missing reply should stay unknown unless another supported route answers.

For a gameplay comparison, join the same host, map and mode on the same route with both builds. Record the host's scoreboard samples and outgoing packet spacing after loading settles. Check the command echo separately. It depends on how the game applies commands and snapshots. Compare direct connections with direct connections and relay connections with relay connections.

The [browser test](../tests/browser_ping.cpp) uses a simulated clock. The [UDP receive test](../tests/udp_receive.cpp) runs on loopback. Both include standalone build instructions and enable the feature themselves. For CTest on Windows, configure the repository with `-DBUILD_TESTING=ON -DUNC_CLIENT_TIMING=ON`, build both targets, then run `ctest -R "browser_ping|udp_receive" --output-on-failure` in the build directory. For Visual Studio, add `-C Release` if you built Release.
