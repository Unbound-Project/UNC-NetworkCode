<img src="../integration/brand/mark.svg" width="26" align="left" alt="UNC">

[NetworkCode](../README.md) &nbsp; / &nbsp; [Integration](../integration/HANDOFF.md) &nbsp; / &nbsp; [Stats and globe](../integration/ACTIVITY.md) &nbsp; / &nbsp; [Host migration](../integration/MIGRATION.md) &nbsp; / &nbsp; [Mods](../integration/MODS.md) &nbsp; / &nbsp; [Kennel](README.md)

# Project Kennel

**Separate playlist package.** Players can use UNC without Kennel. Only show this playlist when the required content is installed. Other GSC modes may be required to join specific UNC community events in the future.

From the full repository, add `--with-kennel` to [stage.py](../integration/stage.py) to include the assets, scripts, HUD references and registry inputs. If you received the content ZIP, extract it at the root of the UNC source tree before staging. The staging tool also wires `T6Index.KennelReady()` into the playlist picker. On other ports check the same files before offering a rotation that includes k9. Run the commands below from `project-kennel/`. These are build inputs for your port.

Kennel runs as the MP Party mode `k9`. Keep `fs_game` empty. Players should be able to go straight from a regular match into Kennel and back.

To share the playlist with another UNC port, run this from the repository root. Use a new filename and pair the archive with the same revision of the core kit.

```powershell
git archive --format=zip -o D:\UNC-Kennel.zip HEAD project-kennel LICENSE THIRD_PARTY.md
```

## Build the content

1. Run the registry helper against a copy of your platform's base assets. It reads `mp/gametypestable.csv` and `maps/mp/gametypes/_gametypes.txt`. Check the new row, numeric ID and counters before adding the output to your build.

   ```powershell
   python registry/merge_k9_registry.py --base-assets D:\base-assets --output D:\k9-merged
   ```

2. Use [the frontend list](registry/kennel_frontend.assets) with the merged registries, mode text, settings and localization. Compile [the server and client scripts](scripts) with your platform's tools. Add the results and [game assets](assets) to [the gameplay list](registry/kennel_game.assets). These lists are inputs to your zone builder. Use the target's shaders and convert PC model, animation, image and effect data to the target format.
3. Resolve the [three weapon names](registry/weapon_bindings.json) against your existing weapon table. Keep the IDs and tuning shared with the rest of your game. Build the loaded and streamed sound banks from `assets/soundbank/kennel_pc.all.aliases.csv` and `assets/sound/kennel`.
4. Follow [the content loader](../client/Game/Client/Executable/modules/content_pc/content_kennel.cpp). Load the frontend before the mode picker and the gameplay zone before script precache. Hide the mode if content is missing. Check the same dependencies when joining another host.

| Target | Expected output |
| --- | --- |
| PC and Switch | `zone/all/kennel_frontend.ff`, `sound/kennel_pc.all.sabl` and `sound/kennel_pc.all.sabs` |
| PC | `zone/all/kennel.ff` and `zone/all/kennel.ipak` |
| Switch | `zone/all/kennel_game.ff`, `zone/all/kennel_game.ipak`, `zone/all/kennel_weapons_reference.ipak` and `zone/all/kennel.ready` after installation completes |

## Check the HUD and wave effects

Use [kennel.lua](../client/ui/t6/kennel.lua) with `ui_project_kennel` set during preload and cleared on teardown. Bind the PC [HUD examples](hud-reference) as `T6.Kennel.LoadingReference` and `T6.Kennel.ScoreBottomLeftReference`. They contain PC bytecode. Rebuild the widgets for a different VM. Keep the original loading and score widgets for all other modes.

In `lui_element_compass.cpp`, resolve the objective's icon through the HUD material config strings. PC uses `0x82a + objective->icon`. Check the base index on your port before using that number.

If the sky stays the same between waves, trace `ui_surv_atmosphere` and `ui_surv_atmosphere_gen` from the host to the client script. The server must update the values even if the variables already exist. Use [the Kennel allowlist](Engine/src/kennel_atmosphere_policy.h) in the script setters in `script_gscr_entity_2.cpp` and `script_cscr_2.cpp`. Save the previous lighting and color settings and restore them on exit.

Test a late join during a wave. Compare the host and guest's objective icons, wave lighting, score panel and sounds. Load a regular MP map in the same process and check the HUD and lighting again.
