[All platforms](../README.md) · [PPC console atlas](../../../ports/ppc/platform-icons/README.md)

# T6 font icon integration

The [installer](install.py) targets a separate T6 checkout at `aba263b9ea93cc9219d2aa359e2e1a130447f5bb`. It updates the engine's binding resolver, font measurement and rendering, player rows, browser and Recent history. Run it on a clean test copy. The staged review tree contains only selected files and cannot build the game by itself.

Public releases need platform icons. This installer is one way to render them. Early builds and betas can leave out the artwork while keeping platform identification active. Merge the icon changes into your selected browser files before embedding Lua. Copying a complete stock browser over the staged one will undo your feature choices.

## Check and install

Run from the UNC-NetworkCode root. Replace the example path with your test checkout. The first command checks the source locations without writing. Stop if it reports a mismatch.

```powershell
$engine = 'D:\T6-icon-test'
python integration/platform-icons/t6/install.py $engine --check
python integration/platform-icons/t6/install.py $engine
python -I "$engine/tools/lui/server_browser/embed_lua.py"
```

Review the changes in the test checkout. Rebuild the embedded browser after changing its Lua. For the Windows reference build, use PowerShell 7 and the engine's usual build environment.

```powershell
./integration/platform-icons/t6/build-images.ps1 "$engine/bin/Debug/images"
Push-Location $engine
./generate.bat build Debug BlackOps2Client
Pop-Location
```

The image builder converts the shared PNGs to eleven loose T6 IWI textures. Keep the `images` directory beside the executable. Other targets can register the same `menu_unc_*` material names through their own loaders.

## Check the UI

The engine resolves `[{unc_wiiu}]` where text goes through binding expansion. For raw LUI text use `^Bunc_wiiu^`. The `B` selects the font icon renderer. It is separate from the icon name. The lookup also accepts `unc_android` and `unc_switch`.

For an offline preview, use a disposable profile and append these launch arguments to the test client.

```text
+set net_ip 127.0.0.1 +set net_index 127.0.0.1:20891 +set net_index_presence 0 +set net_index_publish 0 +set net_stun 0 +set net_dht 0 +set net_upnp 0 +set ui_unc_selftest 4 +set unc_badge_demo 1
```

The online screen should show all eleven samples. If no test directory is running, the browser will report no response. To preview a different local badge, add `+set unc_badge_preview VITA`. Remove the preview arguments before the [two-client checks](../README.md#check-your-port).

The Windows MP test displayed the local player badge, all eleven samples and Android and Switch hosts in Popular. Verify the scoreboard with a second client and repeat on each target.
