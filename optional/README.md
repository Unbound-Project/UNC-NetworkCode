# Optional client features

These examples give your players a few extras. You can use them as supplied, change them to suit your port or leave them out. A host and guest can make different choices and still play together. Keep the same match rules, XP eligibility and network messages in every build.

Run [stage.py](../integration/stage.py) from the full checkout. Start with a new output folder and add only the switches you want.

```powershell
python integration/stage.py D:\UNC-review --with-player-cards --with-globe
```

| Switch | What it adds |
| --- | --- |
| `--with-achievements` | The achievement menu and local token claims in the T6 example. The PPC example shows earned medals in Barracks. |
| `--with-achievement-popups` | A [HUD card, medal and sound](achievement-popups/README.md). Works independently of the menu. |
| `--with-player-cards` | Emblem editor and calling card presentation. Rank and Prestige still come from the player profile. |
| `--with-leaderboards` | Local Zombies records. These are personal results on the device. UNC does not publish a global ranking. |
| `--with-globe` | The T6 globe panel, textures and shaders. [Heatmap data](../integration/ACTIVITY.md) and player counts stay in core. |
| `--with-client-timing` | [Client packet timing](../integration/CLIENT_TIMING.md) for browser pings and UDP reads. The optional 32 ms input change requires a separate edit in your engine. |

A token claim can change a player's local balance. If you include redemption, check that the player earned the achievement and that a second claim pays nothing. Keep regular weapon unlocks, match XP and award receipts independent of the menu. Never award extra match XP for installing an example.

The staging tool inserts the selected Lua and C++ fragments at the matching `UNC example` comments before it embeds the menus. When porting by hand, keep each fragment in its original scope. The loose leaderboard scripts are reference copies. The T6 example already embeds them.

**Required in public releases**

Keep the Server Browser and matchmaking menus available with UNC visible throughout both. Include platform icons in lobby listings, player rows and the scoreboard. Early builds and betas can defer the artwork. Every build must still identify its platform. See the [integration rules](../integration/HANDOFF.md#integration-rules).

**Playlist content**

[Project Kennel](../project-kennel/README.md) ships separately. Add `--with-kennel` when you plan to build the `k9` playlist. Only offer it to players who have the content installed.
