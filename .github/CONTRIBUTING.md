<img src="https://raw.githubusercontent.com/Unbound-Project/UNC-NetworkCode/main/integration/brand/mark.svg" width="26" align="left" alt="UNC">

[NetworkCode](https://github.com/Unbound-Project/UNC-NetworkCode/blob/main/README.md) · [Integration rules](https://github.com/Unbound-Project/UNC-NetworkCode/blob/main/integration/HANDOFF.md#integration-rules) · [Unbound Discord](https://discord.gg/qvZuWUaZwp)

# Contributing to UNC

If you hit a problem on one platform, the most useful thing you can tell us is what happened on the other end. For example, “The Switch host saw me join, but my Android client stayed on Connecting” gives us a place to start.

## Pick a starting point

- **Report a bug** · [Open an issue](https://github.com/Unbound-Project/UNC-NetworkCode/issues/new?template=bug.md). Include the host and guest builds, mode, map, connection type if known, and the shortest way to reproduce it.
- **Suggest a change** · [Describe the idea](https://github.com/Unbound-Project/UNC-NetworkCode/issues/new?template=suggestion.md). For changes to packets, save formats or matchmaking rules, discuss compatibility before you start coding.
- **Bring a new port online** · Follow the [integration guide](https://github.com/Unbound-Project/UNC-NetworkCode/blob/main/integration/HANDOFF.md). You can maintain your port in your own repository. Send shared fixes here as pull requests.
- **Report a security problem** · Message **tonytrawl (ToeKnee)** privately through the [Unbound Discord](https://discord.gg/qvZuWUaZwp). Keep sensitive details out of public issues, channels and pull requests.

Remove IP addresses, player codes, PINs, cookies, tokens and private paths from logs and screenshots before posting.

## Send a change

1. Fork [UNC-NetworkCode](https://github.com/Unbound-Project/UNC-NetworkCode). Start a branch from the latest upstream `main`. If you've already cloned your fork, skip the first two commands.
2. Make one focused change. Update the relevant guide if a port needs to do something differently.
3. Run the checks that cover your change. Tell us what you ran and what you couldn't test.
4. Push to your fork and open a pull request against `Unbound-Project/UNC-NetworkCode:main`. Link any related issue. Changes to `main` require approval from [@tonytrawl](https://github.com/tonytrawl). New commits that change the diff require a fresh review. Only tonytrawl, Priception and DarkexMW can bypass the pull request requirement.

```sh
git clone https://github.com/YOUR-USERNAME/UNC-NetworkCode.git
cd UNC-NetworkCode
git fetch https://github.com/Unbound-Project/UNC-NetworkCode.git main
git switch -c fix-lobby-return FETCH_HEAD
```

Replace `YOUR-USERNAME` and choose a branch name that describes your change. After committing the files you intended to change, run `git push -u origin HEAD`.

## What to test

Use a private test index and disposable profiles. Keep development traffic off public lobbies. For documentation changes, check the links and any commands you changed.

| Change | Useful evidence |
| --- | --- |
| Directory, transport or matchmaking | Run the [standalone suite](https://github.com/Unbound-Project/UNC-NetworkCode/blob/main/README.md#build-and-test-on-windows). Try a waiting lobby, a running match and a return to the lobby with an existing build. |
| Host migration | Follow the [handover checks](https://github.com/Unbound-Project/UNC-NetworkCode/blob/main/integration/MIGRATION.md). Record the first failed stage, player counts and scores on both sides. |
| Progression | Compare XP before the match, in the report and after a restart. Check that Unlock All leaves earned classes intact. |
| Mod support | Run [the inventory test](https://github.com/Unbound-Project/UNC-NetworkCode/blob/main/integration/MODS.md#test-a-change) and check both a script-only host and a guest that needs files. |
| Optional examples | Stage once without the example and once with it. Check both builds can join the same lobby and earn normal match XP. |
| Menus or globe | Include a screenshot and check the inputs your port supports. Verify that UNC stays visible in the Server Browser and matchmaking menus, release builds show platform icons and the [activity cache](https://github.com/Unbound-Project/UNC-NetworkCode/blob/main/integration/ACTIVITY.md) survives a menu refresh. |
| PowerPC | Run the [PowerPC checks](https://github.com/Unbound-Project/UNC-NetworkCode/blob/main/ports/ppc/README.md#check-a-port). List host fixtures, cross-compilation and hardware testing separately. |

Keep build folders, personal saves, generated browser includes, engine reference trees and private server configuration out of the pull request.

## Credit and licensing

You keep ownership of your work. By submitting a contribution for inclusion, you offer it under the [UNC NetworkCode License](https://github.com/Unbound-Project/UNC-NetworkCode/blob/main/LICENSE) unless separately agreed in writing. Only submit work you have permission to share on those terms. Identify any [third-party material](https://github.com/Unbound-Project/UNC-NetworkCode/blob/main/THIRD_PARTY.md) and include its source and applicable notices.

The license limits reuse to UNC integrations. If you ship a port, follow the [credit and platform registration rules](https://github.com/Unbound-Project/UNC-NetworkCode/blob/main/integration/HANDOFF.md#integration-rules).
