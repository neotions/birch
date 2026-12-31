# Build and test one part of Birch

After [setup](DEVELOPMENT.md#windows-1011-x64), use the row for the code you changed. Run one command at a time from the checkout root. The Windows scripts reuse `build/windows-release/Release/`. Close the game before relinking it.

| Change | Build only | Build and test |
| --- | --- | --- |
| Shared libraries | `py -3 scripts/build.py` | `py -3 scripts/check.py` |
| Bit Titans | `py -3 scripts/build.py --scope bt` | `py -3 scripts/check.py --scope bt` |
| Dangerous Cavern | `py -3 scripts/build.py --scope dc` | `py -3 scripts/check.py --scope dc` |
| Both games and engine | `py -3 scripts/build.py --scope active` | `py -3 scripts/check.py --scope active` |
| Deprecated demos, explicit request only | `py -3 scripts/build.py --scope legacy` | `py -3 scripts/check.py --scope legacy` |

Both scripts default to `engine`. The Windows batch helper takes the same names, for example `build-windows.bat bt`, and bootstraps first. Use `python3` on Linux or macOS. The BT desktop client requires Windows. On Linux the desktop BT check exercises headless fixtures. Use the [dedicated BT](DEVELOPMENT.md#linux-bit-titans-host) and [DC](DEVELOPMENT.md#linux-dedicated-campaign) instructions for Linux servers.

## What to run

- For a change confined to one game, use its check. For shared code, run `active` or the engine and each affected game separately. The combined scope registers shared tests once.
- Add `--gpu` to the selected check for graphics and client input. It requires a working rendering backend. Long playtests, soak tests and manual captures remain separate.
- `py -3 scripts/check.py --format-only` runs the shared formatting and Python syntax gate independently. Run it for shared tooling and source changes.
- To inspect the last test selection use `py -3 scripts/native_env.py -- ctest --preset windows-release -N` after a check. A bare configure preset resets to engine. Direct CMake users must specify the desired scope when configuring, for example `cmake --preset windows-release -DBIRCH_SCOPE=bt`, then build `--target birch_checks` or one of its targets.
- A test failure must stay visible. Report the command, platform, scope, failures and anything skipped. Build-only skips test targets. The contents of Release can include earlier binaries and personal copies. Use the current target graph and test list as evidence.

## Executables and test ownership

| Scope | Outputs and coverage |
| --- | --- |
| Common to active checks | Physics, transport and groups, Discord identity. See [Common.cmake](../cmake/tests/Common.cmake). |
| Engine | Libraries, world and streaming, YAML and Lua validation with a small fixture, animation, sound, saves, player input, renderer, networking and tooling. The lobby example is a network test fixture. See [Engine.cmake](../cmake/tests/Engine.cmake). [Mixed fixtures](../cmake/tests/FixtureRegressions.cmake) use complementary filters to keep demo scenarios in legacy while testing shared mechanics by default. |
| BT | `bittitan`, `bittitan_host`, `bittitan_accounts` and foundry assets. Motion, airspace, two-process co-op, host and client checks, release contracts and account tests. See [BitTitan.cmake](../cmake/tests/BitTitan.cmake). |
| DC | `dangerous_cavern`, `dangerous_cavern_host`, `dangerous_cavern_accounts`, Brook and dungeon pack builders. Campaign, encounters, equipment, controls, saves, sounds, bootstrap, diagnostics and service tests. See [Cavern.cmake](../cmake/tests/Cavern.cmake). |
| Legacy | `world_playtest`, `fabric` and Windows `exclusive_casino` (output `Exclusive Casino.exe`). Original course validation, CLI, demo worlds and casino rules. See [Legacy.cmake](../cmake/tests/Legacy.cmake) and [Fabric.cmake](../cmake/tests/Fabric.cmake). |

Windows builds include the selected account service and its tests when CMake finds Go. Use Go 1.24+ for full verification. BT uses the `bittitan` build tag, DC uses the default. The service directory is shared despite its name. Linux dedicated builds require Go.

### Deprecated demos

Fabric (The Tideline), Birch Demo and its worlds, Exclusive Casino, JohnMon, Kilnfall and the Babylon prototype are deprecated. Skip them in routine development. The legacy scope preserves supported desktop targets. JohnMon has standalone project files but no root target. Historical Kilnfall binaries and browser experiments do not imply supported desktop targets.

The Birch Demo picker includes Peaceful Realm, Mini, XTREME, Mountain Vista, the Laboratory, Hazardous Realm, Dangerous Realm, Gullrock Light and Rainwatch Bend. **Dangerous Realm is a demo. Dangerous Cavern is an active game.** For the original world packs, configure legacy first and explicitly build `birch_world_packs`. Benchmarks, probes, audio studies and pack tools are developer utilities.

DC shares world host code, audio and textures with the demos. Some engine checks also use sample worlds as data to exercise reusable mechanics. Keep those dependencies when maintaining archived content. No active scope launches a demo executable.

## CI and packages

For a release candidate, [draft the patch notes](PATCH_NOTES.md) before pushing. Verify the published itch.io build and record the devlog URL after promotion.

BT and DC have independent Windows and Linux jobs. Product-only changes select that product. Shared engine and common build changes select both games and the engine. Service-only changes use the corresponding game paths. Review workflow filters when adding shared headers or game-specific Go files.

Only a qualifying push to main can create a [BT release candidate](../games/bittitan/ITCH.md). Promotion verifies that exact commit. A DC-only commit cannot be promoted as BT. Do not substitute an older artifact.

Build the selected game before running `scripts/package-bittitan-itch.ps1` or `scripts/package-cavern-itch.ps1`. The Windows scripts reject metadata for a different scope. Keep the game-specific staging and production configuration checks in place. The legacy [package script](PACKAGING.md) selects legacy explicitly. Its workflow is manual, with publishing off by default.
