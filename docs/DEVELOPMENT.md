# Developer workflow

Windows x64 is the primary development target. For other platforms, see
[macOS](#macos-11-apple-silicon-or-intel), [Linux](#linux-x86_64) or the
[Linux dedicated server](#linux-dedicated-campaign). See the
[platform records](CROSS_PLATFORM.md) for prior builds and playtests.

[Windows setup](#windows-1011-x64) · [Game builds](#choose-a-game) · [Offline setup](#2-bootstrap-and-offline-replay) · [Checks](#3-shared-checks-and-direct-cmake) · [Packaging](#6-package-locally)

## Windows 10/11 x64

1. Install Python 3.12 or newer with pip and the `py` launcher.
2. Install Visual Studio 2022 or [Build Tools 2022](https://aka.ms/vs/17/release/vs_BuildTools.exe).
   Select **Desktop development with C++**, **MSVC v143** for x64/x86 and a Windows SDK.
3. Open PowerShell in the repository root, where `CMakePresets.json` lives.
   Run each command only after the previous one succeeds.

```powershell
py -3 scripts/bootstrap.py
py -3 scripts/native_env.py -- cmake --preset windows-release
```

Bootstrap downloads and verifies dependencies. `native_env.py` finds the local
copy of CMake without changing your PATH. The second command configures the build.
You can skip both steps for ordinary C++ edits.

**If CMake says `Visual Studio 17 2022` could not find any instance of Visual Studio**,
check Visual Studio Installer for a **2022** installation with the components above.
A newer Visual Studio alone won't satisfy [this preset](../CMakePresets.json).
You can keep it and install Build Tools 2022 alongside it. Reopen PowerShell
and repeat the configure command.

Playing requires a Vulkan-capable graphics driver. Birch ships compiled shaders,
so you can skip the Vulkan SDK. No WSL, Bash or symlink privileges are needed.

### Choose a game

See [build scopes](BUILD_SCOPES.md) for the executable inventory. Fabric and the
Birch Demo worlds are deprecated and available by explicit request.

Jump to [Bit Titans](#bit-titans), [Dangerous Cavern](#dangerous-cavern),
[Fabric](#fabric) or [Birch Demo and Mini](#birch-world-and-mini).
After edits, close the game and repeat its build and launch commands from the
repository root. Keep Windows Release builds in `build/windows-release/Release/`.

For a build with bootstrap, use `build-windows.bat bt` or `build-windows.bat dc`.
With no argument it builds engine libraries. Use `legacy` for the old demos.

#### Bit Titans

After [Windows setup](#windows-1011-x64), select the `bt` scope.

```powershell
py -3 scripts/build.py --scope bt
.\build\windows-release\Release\bittitan.exe
```

The target builds the host and prepares `bittitan-foundry-assets` beside the
client. Keep them together. Choose **Battles → Play vs AI** for a local match.
Go is optional for local play. If CMake finds Go, it also builds the account
helper. Use Go 1.27.5 on Windows to match CI. Go 1.24.13 fails the Discord
named-pipe deadline test. See [Bit Titans checks](../games/bittitan/README.md#local-build-and-checks).
For the server on Ubuntu, see [Linux Bit Titans host](#linux-bit-titans-host).

A push to `main` that changes BT or shared inputs builds a [Bit Titans candidate](../.github/workflows/bittitan-main.yml).
Run `python tests/bittitan_release_tests.py` with Python 3.11+ for offline
publication checks. The tests substitute GitHub, Docker and Butler and make no
uploads. See [promotion and recovery](../games/bittitan/ITCH.md#publish-the-windows-client)
before advancing the release branch. Publishing does not update K3s.

#### Dangerous Cavern

```powershell
py -3 scripts/build.py --scope dc
.\build\windows-release\Release\dangerous_cavern.exe
```

The target builds the Windows host and bakes its own packs.
See [Cavern build and account service details](../games/dangerous_cavern/README.md#local-windows-build).

#### Fabric

```powershell
py -3 scripts/build.py --scope legacy
py -3 scripts/run.py
```

See [editing Fabric](#4-edit-and-run-the-fabric-demo) for YAML and Lua changes.

#### Birch World and Mini

After [Windows setup](#windows-1011-x64), build Birch Demo and its world packs.

```powershell
py -3 scripts/build.py --scope legacy
py -3 scripts/native_env.py -- cmake --build --preset windows-release --target birch_world_packs
py -3 scripts/run.py --world
```

Build `birch_world_packs` on a fresh checkout and when pack inputs or revisions
change. Skip that step for ordinary code edits. Keep `world-packs/` beside
`world_playtest.exe`. Use `py -3 scripts/run.py --world --mini` to launch Mini.

## Native playtest reference

### Graphics lab

On **Gullrock Light**, press **F12** directly. The panel starts hidden with the normal graphics profile unless a preset was requested at launch.

Set `$env:BIRCH_GRAPHICS_LAB='1'` in the launch shell and press **F12** during play.
Launch with `Current`, `Meadow`, `Lantern`, `Steel` or `Experimental` in place of
`1` to open a particular preset immediately. The native world host and BitTitan
use the same panel. Keep this variable unset during baseline captures.

Use **Page Up/Down** for presets. **Up/Down** selects a slider and **Left/Right**
adjusts it. Hold **Shift** for larger steps. **Enter** toggles the selected value.
Hold **backslash** to compare with Current. **Home** returns to the mounted
defaults. **F9** saves the trial and **F10** loads it from the game's SDL
preferences directory, `graphics-v1.txt`. Nothing loads automatically. F12 hides
the panel and leaves the trial active for this session.

**V** toggles a 16-step scattering trial and enables sun shadows when needed.
The same file accepts v1 and v2 trials and writes v3 with scattering, render scale and shadow detail.
The panel shows requested values and the previous frame's active values.
Unavailable effects show N/A. Memory counts optional textures only. FPS and
F6 CPU phases cannot measure GPU execution time. The Windows GPU readout is
a sampled process 3D average. See [graphics verification](GRAPHICS_0_8_1.md)
for the benchmark and the limitations of this counter.

### Working on Birch Demo (legacy only)

See [Architecture](ARCHITECTURE.md) before adding a system.

| Work | Start with |
| --- | --- |
| Authored terrain and world rules | [Birch Demo](../games/birch_demo) and the pack registration in [world_packs.hpp](../games/birch_demo/world_packs.hpp) |
| Column selection and lifetimes | [Stream policy](../engine/src/chunk_streamer.cpp) and [owner-thread runtime](../engine/src/column_runtime.cpp) |
| Run-loop, trace and controls | [Native host](../app/world_main.cpp), [WorldTrace](../app/world_trace.hpp) and [playtest guide](NATIVE_WORLD_PLAYTEST.md) |
| Shared UI | [Engine components](../engine/include/birch/ui_components.hpp), [Loot Panel](../engine/include/birch/loot_panel.hpp) and [style](../engine/include/birch/ui_style.hpp) |

### Headless multiplayer lobby

Link `birch_net` and include [`birch/net_lobby.hpp`](../engine/include/birch/net_lobby.hpp).
The [runnable example](../examples/lobby.cpp) creates one host and two independent
clients on an ephemeral localhost TCP port. It needs no game assets, window,
account helper or graphics device. Run these commands from the Windows checkout.

```powershell
py -3 scripts/native_env.py -- cmake --preset windows-release
py -3 scripts/native_env.py -- cmake --build --preset windows-release --target birch_lobby_example net_lobby_tests
& build/windows-release/Release/birch_lobby_example.exe
py -3 scripts/native_env.py -- ctest --preset windows-release -R '^net_lobby(_example)?$' --output-on-failure
```

The example exits successfully with `PASS` only after both clients see the same
members, ready votes, room identity and start tick as the host. A mismatch or
timeout exits nonzero. Windows and Linux use the existing nonblocking IPv4 transport.

1. Call `LobbyHost::create()` for one room. The host process occupies no player slot.
   Defaults are two players required, eight seats, a 3,600-tick invite lifetime
   and 600 ticks of reconnect grace. Choose `1 <= minPlayers <= capacity <= 32`.
   The default listener uses `127.0.0.1` and port zero. For a trusted LAN, pass a
   specific local IPv4 address. Traffic is plaintext. Keep invites and resume
   proofs private and keep the listener off the public internet.
2. Share `host.issue_invite()` only with intended players. Its use count defaults to
   capacity. Pass `1` for a single-use invite. An empty result indicates a closed
   room, a start with late joins disabled, or 64 outstanding invites. Each client calls
   `join(invite, name)`. Names are cosmetic, with 1–32 printable ASCII characters
   and no leading or trailing spaces. Identify members by room and member ID.
3. Drive `host.pump()` once per fixed tick (normally 120 Hz) and `client.poll()`
   regularly, using one owner thread per object. Check every `LobbyError`.
   `none` on a request means it was queued. Wait for `joined` and read
   `snapshot().members` for the authoritative result of `set_ready(true)` or
   `set_ready(false)`. Only one client command can be pending at a time.
4. When `host.snapshot().can_start()` is true, call `host.start()`. The next pump
   checks the revision after processing client input. If it returns `not_ready`,
   review the roster before requesting another start. By default a successful start closes
   admission and publishes `snapshot().start` with the frozen roster and host tick.
   Copy the result before the next mutation. Game code owns the transition to play.
   The example ends at agreement on this result.
   Set `LobbyConfig::joinInProgress` to allow new members after start while
   keeping the original start roster intact. When embedding the lobby in an
   existing authenticated game connection, use `LobbySnapshot::accepts_member()`
   and `begin(tick)` on the host. The game still handles admission, validates
   readiness and replicates the live roster. BitTitan Domination uses this path.
5. A dropped connection or `disconnect()` clears the vote and reserves the slot
   during grace. Use `reconnect()` on that same client to resume and vote again.
   To release a connected player's slot immediately, call `leave()` and poll until
   `idle`. Closing a client without completing the leave can hold the slot for grace.
   `host.close()` ends the room and releases its listener.

### Groups inside a game server

Link `birch_net`. Each [SessionScheduler](../engine/include/birch/net_session.hpp)
owns one room's groups. For example, a guest can belong to a public team
and a private party. Leaving the party keeps the team membership.

```cpp
using namespace birch::net;
SessionScheduler room({1, 1}, {.enableGroups = true});
const auto team = room.create_group(GroupVisibility::room);
const auto party = room.create_group(GroupVisibility::members);
SessionLoopbackClient client(GroupProtocol::v1);
```

1. Check both group IDs before use. Creation returns an empty ID when
   disabled, full or given an invalid visibility. Choose `server_only`
   (default), `members` or `room`. Change the audience with
   `set_group_visibility`. The host can query `group_roster(id)` and
   `memberships(session)` regardless of visibility.
2. The game registers its own action with `register_command`. Validate the
   request against the host's state and use the server-bound `ctx.session`.
   For instance, call `room.add_group_member(party, ctx.session)` on an
   approved join or `room.remove_group_member(party, ctx.session)` on leave.
   Check `GroupResult`. Only `changed` commits a change. A duplicate returns
   `unchanged`. Group IDs convey no permission, identity or gameplay effect.
3. Observe membership on the owner thread with `SchedulerConfig::onGroupChange`.
   The callback runs once for each addition or removal, including each member
   lost through disbanding or session expiry. Keep callbacks read-only and
   nonthrowing. Queue any follow-up action for a later simulation step.
   Disconnecting retains membership for the existing grace period. A resume
   keeps the same session. A fresh admission always starts with no groups.
   Empty groups persist until the game calls `disband_group`.
4. Enable the same protocol on both sides of the
   [TCP connection](../engine/include/birch/net_loopback.hpp). A mismatch
   rejects join or resume before spending a proof. Check
   `client.group_protocol_mismatch()`. Both options default to disabled,
   preserving the original wire format.
5. Pump and drain the socket as usual. Read `client.group_snapshot()` after
   `pump_io()` or `recv_frame()`. Revision zero means the baseline is pending.
   Each later view replaces the entire list, even when empty. Copy the view
   if needed beyond the next I/O call. Disconnect clears it. Group updates
   carry only the visible groups and session IDs, with their own revision
   independent of game ticks. Group events and messages never travel here.

The upper bound is 32 simultaneous groups with 32 members each. The largest
version 1 roster body is 8,538 bytes in its own frame, leaving both game
payloads untouched. Invalid or oversized rosters fail as a unit. The
[network tests](../tests/net_groups_tests.cpp) exercise three clients,
authorization, retries, reconnects, room isolation, full occupancy and a
game with groups disabled.

```powershell
py -3 scripts/native_env.py -- cmake --build --preset windows-release --target net_package_b_tests
py -3 scripts/native_env.py -- ctest --preset windows-release -R '^net_package_b$' --output-on-failure
```

### Gullrock Light

Press **8** in the picker or run `build/windows-release/Release/world_playtest.exe --gullrock-light`. **9** still selects Rainwatch Bend. Follow the path toward the lighthouse and turn right at the fork for the keeper's covered porch.

The island starts at 08:00. Weather and solar time run at **1.5×** by default, so one day and storm cycle takes **80 seconds** of active play. **F5** switches to a **6×** preview (20 seconds per cycle) and back without skipping ahead. Walking, the beacon, wing beats, individual drops and sound playback keep their usual pace. Pausing stops the cycle. The lower-left strip shows the rate, local wind in metres per second and progress through the storm cycle.

The front crosses from west to east. At the default speed, rain reaches the starting path about 30 seconds into the cycle and clears around 63 seconds. Gusts sweep north through the voxel grass and over the sea, reaching 18 m/s in the squall. The lighthouse beam and trail lamps become more prominent at night. The sea crests and moving tufts are visual effects. Wind does not push the player.

For a reproducible Windows preview after building the demo and packs, run the following in the checkout. The still capture uses weather seconds, so `--weather-second 72` shows the storm 48 seconds into default play. The recording command needs a new directory and writes 480 frames plus stereo audio at the 6× setting. Allow about 1.1 GB for the raw frames.

```powershell
$release = 'build/windows-release/Release'
& "$release/birch_pack_worlds.exe" verify "$release/world-packs" gullrock-light
& "$release/world_playtest.exe" --gullrock-light --frames 15 --weather-second 72 --still --capture storm.bmp --audio-off
& "$release/world_playtest.exe" --record-gullrock artifacts/gullrock-cycle
```

### Built-in UI components

Link the existing native renderer target and include `birch/ui_components.hpp`. The Bag Panel, Map Panel, and Action Bar draw into the existing `DrawList`. Supply read-only views from the game and handle activation commands in the host's input routing.

```cpp
birch::ui::ActionBar bar{6}; // Ten slots when no count is specified.
const birch::ui::ActionSlotView slots[]{{"1", "Berry", birch::ui::ActionId{42}}};
bar.draw(draw, {width, height}, slots);
if (auto request = bar.activate(slots, mappedSlot, {hasFocus, repeatedKey}))
    game.enqueue(*request);
```

Use `BagView` for an item and optional meter, and `MapView` for game-sampled tiles, a player heading, and markers. The host maps keys and pointer events to components. Selection and scrolling have no gameplay effect by themselves. Commands identify an offered action. The game checks current ownership and emits `ItemUsed` once after a successful use.

Keep a `birch::ui::Message` on the HUD for a short instruction or notification. Call `show` once when the game confirms the event. Each call copies the text, replaces the previous message and restarts the timer. The default is three seconds including the fade. Pass a positive duration in seconds or `std::nullopt` to keep the message visible until replaced or cleared.

```cpp
birch::ui::Message message; // Keep across frames.

// When the objective starts
message.show("Return to the checkpoint", std::nullopt);

// When the save succeeds
message.show("Checkpoint saved");

// Each HUD frame
message.advance(deltaSeconds);
message.draw(draw, {width, height});
```

Use `message.clear()` to dismiss it immediately. Blank text and invalid durations also clear it. Drawing leaves input and timing alone, so the host can pause the timer by skipping `advance`. The panel sits near the top center, wraps up to three lines and marks overflow with an ellipsis. Viewports smaller than 160 × 120 pixels hide it. Customize `face`, `text` and `surface` on the component.

Use [`birch::ui::LootPanel`](../engine/include/birch/loot_panel.hpp) to let a player inspect a container before taking anything. Keep one panel per open container. Pass a `LootView` with up to eight borrowed `LootRow` entries, each with a unique, stable ID, label, quantity and enabled flag. Keep the rows and their strings alive for each call. The optional icon callback draws the game's art. Use `move` for selection and `click` or `activate` for an action. A `LootResult` requests one row, all eligible rows or close. Only the game can change the inventory.

Dangerous Cavern's [loot window](../games/dangerous_cavern/loot_window.hpp) sends the requested row with the offer serial and waits for the next authoritative view. [The game rules](../games/dangerous_cavern/trail_rewards.hpp) check the actor, container, reach, line of sight and capacity again before transferring loot. Keep the remaining rows on the host so closing the window or reconnecting cannot reroll rewards.

`WorldDefinition` supplies authored content. `WorldPlay` owns the live session, inventory, attributes, and event queue. The native World host's `worldUiVisibility` table selects panels per demo without changing the session or its rules. A game can place a known item through `WorldPlay::place_item` even when its world definition places none and its UI is hidden. The browser playtest keeps its existing HUD.

`SolidBox` is the shared physics path used by the Laboratory partition. It translates a fixed-size authored box at a fixed-step boundary, checks the caller's protected actor bounds, and leaves the previous collision shape in place on rejection. The Environment room renders the same box bounds and publishes `SolidMoved` for the next event batch after the move succeeds.

### Launch and record on Windows

After [building the Demo and world packs](#birch-world-and-mini), run these from the source root.

```powershell
py -3 scripts/run.py --world
py -3 scripts/run.py --world --mini
py -3 scripts/run.py --world --replay --trace artifacts/world-traces/garden-replay.csv
py -3 scripts/run.py --world --tour
```

WASD and the mouse move and look. Space jumps or rises while swimming. Hold C to dive. R returns to spawn. Brackets
adjust field of view, F3 shows diagnostics and Escape pauses. F6 starts or stops
a CSV under `artifacts/world-traces/`. F7 writes a numbered marker. Use its row
to find the simulation tick, position, aim, hover target, plant stages, frame
time and streaming state. Choose a fresh filename for each explicit `--trace`.
The `--replay` command drives an authored garden walk. The accelerated `--tour`
visits the four landmarks. [Native playtest and controls](NATIVE_WORLD_PLAYTEST.md)

For a Cavern presentation comparison, use the same class and starting spot in Play and Host Local. In each, start F6, walk, turn, tap primary, let the animation finish, then stop F6. Compare movement axes, mouse deltas and `last_primary_down_ms` (client event processing) with the camera and held-hand pose at `pose_sample_ms` (before draw, not display time). `x_m/y_m/z_m` are the local player's feet/observer; `peer_*` is the other rendered player when `peer_id` is nonzero. `held_kind=-1` means no traced held pose. In co-op, `snapshot_count` counts validated snapshots, `presented_host_tick` identifies the state used, and `snapshot_age_ms` is time since the client poll that received the latest snapshot, **not** network transit time. A poll can drain multiple snapshots; a repeated pose alone doesn't prove a packet was late. Co-op 0.3.1 predicts the local player's movement: use `camera_*` for what you saw (in co-op `x_m/y_m/z_m` is the local view's unused solo body). `ack_motion` is the last input the host applied, `unacked_inputs` the inputs it hasn't yet, and `prediction_corrections` counts host samples that disagreed with the prediction. A steadily rising count while walking on open ground indicates a prediction mismatch; a few around knockback, respawn or water are expected.

<details>
<summary>Historical Windows playtest commands (LLVM-MinGW 20250709)</summary>

The recorded build used x64 UCRT LLVM-MinGW 20250709 (Clang 20.1.8) with the
toolchain's `bin` directory on PATH and a separate Ninja build directory.
For current development use the [Windows setup](#windows-1011-x64) above.

```powershell
$python = py -3 -c "import sys; print(sys.executable)"
py -3 scripts/native_env.py -- cmake --preset release -DBIRCH_SCOPE=legacy -B build/windows-world-release `
  -DCMAKE_C_COMPILER=x86_64-w64-mingw32-clang -DCMAKE_CXX_COMPILER=x86_64-w64-mingw32-clang++ `
  -DCMAKE_RC_COMPILER=x86_64-w64-mingw32-windres -DCMAKE_EXE_LINKER_FLAGS=-static "-DPython3_EXECUTABLE=$python"
py -3 scripts/native_env.py -- cmake --build build/windows-world-release --parallel 4
py -3 scripts/run.py --build-dir build/windows-world-release --world
```

</details>

### Build and publish the browser demo

[Web adapter notes](WEB_WORLD.md) document a separate experimental target and
historical hosting. Do not publish or promise native parity from that path
without first reproducing the desired source revision.

### Verification and open review items

Start with [tested versus untested claims](DOCS_INDEX.md#evidence-levels)
and [current audit questions](RELEASE_0_5_6_1.md#independent-review). Historical replay
figures, old bugs and platform runs remain in [Cross-platform](CROSS_PLATFORM.md)
and corresponding release records; they do not certify this local build.

## 1. Install the host compiler and Python

For Windows, use the [setup and game commands above](#windows-1011-x64).
For other hosts, choose your platform below.

### macOS 11+ (Apple silicon or Intel)

The terrain workers use `std::thread` and a condition variable. The Apple
standard library on the macOS 15 CI runners lacks `std::jthread` and
`std::stop_token`. Both worker waits observe the pool's stop flag under the
queue mutex, and shutdown wakes and joins the threads before releasing their inputs.
Use `sol::lua_nil` in the Lua bridge. The pinned sol2 headers omit the shorter
`sol::nil` alias on Apple platforms.

Install Python 3.12+ with pip and Apple's Xcode Command Line Tools
(`xcode-select --install`). Build for the host architecture. The default deployment target is macOS 11.0;
an explicit CMake/toolchain/environment override changes that minimum and is
recorded in build metadata. The renderer uses
native Metal and compiles the shipped `scene.metal` at launch; no MoltenVK or
Vulkan SDK is required. Use the same commands with `python3`:

```sh
python3 scripts/bootstrap.py
python3 scripts/check.py --scope legacy  # only for the legacy package below
python3 scripts/run.py --world
python3 scripts/package.py
```

### Linux x86_64

Install a C++20 compiler, Python 3.12+ with pip and platform headers. An Ubuntu
24.04 example is:

```sh
sudo apt-get update
sudo apt-get install --no-install-recommends \
  build-essential gcc-13 g++-13 pkg-config \
  libx11-dev libxext-dev libxcursor-dev libxi-dev libxrandr-dev \
  libxfixes-dev libxrender-dev libxss-dev libxtst-dev \
  libvulkan-dev mesa-vulkan-drivers glslang-tools spirv-tools
python3 scripts/bootstrap.py
python3 scripts/check.py
```

On a compatible Debian 13 x86_64 host, `bootstrap.py --linux-tools` optionally
extracts hash-verified development/QA packages into `.tools/sysroot`. It requires
`dpkg-deb` but no root and runs no package maintainer scripts. Do not use that
Debian prefix on older or incompatible distributions. `--software` explicitly
selects its Lavapipe driver; otherwise the native GPU selection is retained.

### Linux Bit Titans host

Use the dedicated configuration with a C++20 compiler, CMake 3.25+, Ninja and
Go 1.24+. The host uses Birch physics and networking without SDL, Vulkan or
Dangerous Cavern world packs. From the checkout root run

```sh
cmake -S . -B build/linux-dedicated -G Ninja \
  -DBIRCH_DEDICATED_SERVER=ON -DBIRCH_SCOPE=bt -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF
cmake --build build/linux-dedicated --parallel 4 --target bittitan_host
```

Keep `bittitan_host` and `bittitan_accounts` together in `build/linux-dedicated`.
The [account service](../games/bittitan/HOSTING.md#linux-dedicated-build) starts
the native hosts. GCC reports conversion warnings in the shared map and
simulation sources. The dedicated build treats those as warnings in four Bit
Titans source files while retaining the engine and host entry point's usual
warnings-as-errors policy.

For the container check, configure as above on Linux with Docker available.
Run `GITHUB_SHA=$(git rev-parse HEAD) GITHUB_REPOSITORY=neotions/birch CGO_ENABLED=0 bash scripts/check-bittitan-linux.sh`
from the checkout root. This builds the local `bittitan:tested` image from the
installed host component, runs the tagged gateway tests and probes a disposable
loopback server. The script does not push an image.

### Linux dedicated campaign

Use Ubuntu 24.04 x86-64 with GCC 13, Ninja, CMake 3.25 or newer and Go 1.24 or newer. The dedicated build needs Jolt, Lua, sol2, yaml-cpp and GTest when testing. It configures without SDL or graphics development packages. The port is qualified independently of the Windows itch release.

```sh
cmake -S . -B build/linux-dedicated -G Ninja \
  -DBIRCH_DEDICATED_SERVER=ON -DBIRCH_SCOPE=dc -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON \
  -DBIRCH_CAVERN_APPROVED_PACKS=/path/to/approved/windows/world-packs
cmake --build build/linux-dedicated --parallel 4 --target \
  dangerous_cavern_host net_package_b_tests net_lobby_tests birch_lobby_example cavern_campaign_network_tests
ctest --test-dir build/linux-dedicated --output-on-failure
python3 scripts/package-cavern-linux.py --build build/linux-dedicated \
  --approved-packs /path/to/approved/windows/world-packs --out artifacts/cavern-linux
```

Omit the approved pack option to bake test fixtures locally. A release package checks both staged hashes against the supplied approved directory. Keep the archive private. Extract a fresh candidate and run `python3 scripts/smoke-cavern-linux.py` with the path to that directory. Follow the [Linux hosting guide](../games/dangerous_cavern/HOSTING_LINUX.md) for an isolated Windows join and a restart.

## 2. Bootstrap and offline replay

`third_party/dependencies.lock.json` pins official source archives for SDL3 3.2.28,
Jolt 5.3.0, Lua 5.4.8, sol2 3.5.0 and yaml-cpp 0.8.0. It also pins filenames, URLs
and SHA256 hashes for CMake 3.31.6, Ninja distribution 1.11.1.3 and clang-format
20.1.8 on Windows x64, macOS x64/arm64 and Linux x64. Bootstrap verifies bytes
before installation into `.tools/python`; no global tools are changed. The native
Ninja binary reports `1.11.1.git.kitware.jobserver-1`.

Keep `third_party/archives`, `.tools/wheels` and optional `.tools/debs`, then use
`bootstrap.py --offline` to replay without downloads. Each host needs its own
platform wheel cache. Missing or corrupt cached inputs fail. The lean source
bundle is not an offline build by itself.

`--skip-python-tools` downloads/verifies sources only; use it if you intentionally
supply CMake >=3.25, Ninja and clang-format 20.1.8 yourself. The normal bootstrap
requires Python 3.12+ and does not install a compiler. Windows ARM64 and other
unlisted architectures have no pinned tool bootstrap in this slice.

## 3. Shared checks and direct CMake

Select the [scope](BUILD_SCOPES.md) you changed. Each call configures the same
preset, builds its selected targets and runs its registered tests. Run commands
one at a time. After setup, choose the relevant command.

```powershell
py -3 scripts/check.py --scope bt
py -3 scripts/check.py --scope dc
py -3 scripts/check.py                    # Shared engine
py -3 scripts/check.py --scope legacy     # Course compatibility
py -3 scripts/check.py --format-only      # Shared C/C++ formatting and Python syntax
```

For Fabric Debug checks use `py -3 scripts/check.py --scope legacy --preset windows-debug`, then
`py -3 scripts/run.py --preset windows-debug` for Fabric. The launcher reads
the executable path from the CMake-generated manifest.

On macOS and Linux, choose the appropriate check.

```sh
python3 scripts/check.py --format-only
python3 scripts/check.py --fix-format --format-only
python3 scripts/check.py --preset debug             # macOS/Linux
python3 scripts/check.py --preset sanitize          # macOS/Linux GCC/Clang
python3 scripts/check.py --scope active  # explicit cross-product run
```

For direct CMake without changing PATH, use the Python environment runner:

```sh
python3 scripts/native_env.py -- cmake --preset release
python3 scripts/native_env.py -- cmake --build --preset release --target birch_checks
python3 scripts/native_env.py -- ctest --preset release
```

On Windows substitute `py -3` and `windows-release`. A Ninja/MSVC build is also
possible with `--preset release` from a Visual Studio developer terminal. Every
preset uses four build jobs by default. Custom build trees can use
`run.py --build-dir PATH --config Release` and
`package.py --build-dir PATH --skip-build`; the latter packages only Release.

MSVC uses a consistent static C/C++ runtime across the engine and dependencies.
Sanitizers instrument Birch targets, not all dependency code. The physics bridge
excludes vptr checking to match Jolt's no-RTTI configuration. Windows sanitizer
presets are deliberately unavailable. On a ptrace-restricted Linux host,
LeakSanitizer may be unavailable; record that limitation if using
`ASAN_OPTIONS=detect_leaks=0`, and do not call it a leak-check pass.

Development builds find live game/shader assets using a generated adjacent
`birch-development-root.txt`, so YAML/Lua edits are visible immediately even on
Windows without symlinks. Installed packages omit that development marker and
require assets alongside their own executable. Moving a build tree requires
reconfiguration; moving a packaged runtime does not.

## 4. Edit and run the Fabric demo

```sh
python3 scripts/build.py --scope legacy
python3 scripts/run.py -- --game games/fabric --validate --json
python3 scripts/run.py -- --game games/fabric
```

Copy `games/fabric` using your OS file manager or Python, edit YAML and Lua, then
pass the new directory through `--game`. `run.py` deliberately runs from the source
root; use an absolute path for external games. Everything after `--` goes unchanged
to Fabric. See [the game contract](../games/fabric/README.md).

F5 constructs and validates a full replacement session. Success resets the level
and run; failure preserves the previous session and shows an error. No native
rebuild is needed for supported content/rule edits.

## 5. Shader and GPU checks

`check.py --gpu` runs pixel-level engine renderer regression.
`check.py --scope legacy --gpu` captures all three course camera views. Linux uses SDL's offscreen driver; Windows/macOS use the native
display, which must be available. `--software` is Linux-only and requires the
optional Debian QA prefix. CPU/headless success does not certify GPU execution.

When changing GLSL, install `glslangValidator` and regenerate/validate both shipped
SPIR-V modules. Keep `scene.metal` in sync and run the same GPU regression on a
Metal-capable Mac. Windows deliberately uses Vulkan rather than silently selecting
D3D with incompatible shaders. Native Windows/macOS CI compiles and packages, but
hosted GPU availability is not assumed. An offline Apple `metal` compile is tried
in CI when its toolchain is installed, with an explicit warning otherwise.

## 6. Package locally

For a player release, include [versioned itch.io notes](PATCH_NOTES.md) in the candidate review. Keep them in draft until the matching channel build is ready.

`package.py` packages Fabric and Birch Demo together in a platform-named folder and ZIP on Windows or tar.gz on macOS/Linux. It tests the build, installed launcher, extracted archive, checksums
and relocated asset lookup. It never uploads or publishes. Use `--replace` only
to replace its previously marked output. See [PACKAGING.md](PACKAGING.md).

A complete acceptance record still needs native graphics/control checks and a
clean second-machine run on each supported OS. Never substitute a configured
workflow or simulated path test for a test actually executed on that OS.

### Measure terrain generation separately

Build `world_column_benchmark` explicitly: it is not in the default build or
CTest. For example, use `cmake --build --preset release --target world_column_benchmark`.
Run the binary with no arguments to time three serial sweeps of all 1,024 World
columns, with sampling and meshing reported separately. Use `verify` for a
single sweep that additionally fingerprints voxel IDs and ordered visual and
collision mesh data. Use the same compiler and optimization flags on both
revisions. This isolates the builder; it does not measure worker scheduling,
collider installation, GPU upload, or presented frame pacing.
