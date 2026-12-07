# Developer workflow

Windows x64 is the primary development target; macOS (Apple silicon and Intel) is
secondary. Linux remains useful for regression testing. Use the same Python tools
and native CMake targets on all three. See [CROSS_PLATFORM.md](CROSS_PLATFORM.md)
for the Windows MSVC Release and LLVM-MinGW playtests and remaining platform checks.

## Birch World and Mini

World and Mini use the same C++20 scene and simulation on Windows and in the
browser. Peaceful Realm spans 4,096 × 4,096 × 128 voxels at
one-third metre per voxel. XTREME spans 65,536 × 65,536 × 512. Mini loads the four 64 × 64 crossroads columns, including the Cove house, birch, signpost and twelve garden plants.
Fabric has its own executable and YAML/Lua content. Three Roads is the earlier
Babylon reference. [Project direction](PROJECT_DIRECTION.md)

| Where to make a change | Implementation |
| --- | --- |
| Terrain, routes and landmarks | `engine/src/world_scene.cpp` authors the plaza at Y32, Birchwood at Y70, Alderfen at Y22, Cairnwatch at Y86 and peaks reaching Y113. A spur reaches the shore of Birch Pond, which covers 14 columns and reaches 30 voxels deep. |
| Column residency and movement | `chunk_streamer.cpp` selects columns for collision, prefetch and retention. Native Standard uses radii 1/4/6 with up to four CPU workers. It publishes the full detail window before spawn, and draws a finer version of nearby terrain beyond the detail window. The launcher keeps the far clip independently adjustable up to 8,192 m. The engine thread stages mesh uploads and installs Jolt colliders between ticks. Movement waits for collision-ready terrain. The shared fixed step switches between walking, wading and swimming using the resident liquid voxels. |
| Crops and watering | `kWorldCrop` in `engine/include/birch/world_play.hpp` defines one shared row. Dry and watered plants earn 1 and 3 units per simulation tick respectively, with 1,200 units per stage and a maximum stage of 8. `GardenPlot` settles elapsed growth before changing moisture for the selected six-plant half. This also lets an evicted plot catch up to the same tick as a continuously loaded plot. |
| Actors and targeting | `engine/src/world_play.cpp` owns the 120 Hz simulation, NPC handles, patrol/wait/notice behaviour and hover queries. Aim at a plant, NPC, structure or sign blade for its label. Press F on a plant to water its half of the plot. |
| Cards and HUD | `web/game.css` styles the browser menu, FPS, hover and recording cards. Use neutral translucent charcoal with equal RGB channels for Birch UI backdrops, including menu cards, map and bag frames, HUD chips, and action surfaces. Keep color in world/map content and meaningful indicators such as health and breath fills. Native UI shares its panel colors in `app/world_ui.hpp`; the browser uses neutral CSS panel colors in `web/game.css`. |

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

`WorldDefinition` supplies authored content. `WorldPlay` owns the live session, inventory, attributes, and event queue. The native World host's `worldUiVisibility` table selects panels per demo without changing the session or its rules. A game can place a known item through `WorldPlay::place_item` even when its world definition places none and its UI is hidden. The browser playtest keeps its existing HUD.

`SolidBox` is the shared physics path used by the Laboratory partition. It translates a fixed-size authored box at a fixed-step boundary, checks the caller's protected actor bounds, and leaves the previous collision shape in place on rejection. The Environment room renders the same box bounds and publishes `SolidMoved` for the next event batch after the move succeeds.

### Launch and record on Windows

After building the default Windows preset, run these from the source root.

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

The recorded Windows build used the x64 UCRT LLVM-MinGW 20250709 toolchain
(Clang 20.1.8). To reproduce that build after bootstrap, add the toolchain's
`bin` directory to PATH in PowerShell and use a separate Ninja build directory.

```powershell
$python = py -3 -c "import sys; print(sys.executable)"
py -3 scripts/native_env.py -- cmake --preset release -B build/windows-world-release `
  -DCMAKE_C_COMPILER=x86_64-w64-mingw32-clang -DCMAKE_CXX_COMPILER=x86_64-w64-mingw32-clang++ `
  -DCMAKE_RC_COMPILER=x86_64-w64-mingw32-windres -DCMAKE_EXE_LINKER_FLAGS=-static "-DPython3_EXECUTABLE=$python"
py -3 scripts/native_env.py -- cmake --build build/windows-world-release --parallel 4
py -3 scripts/run.py --build-dir build/windows-world-release --world
```

### Build and publish the browser demo

With Emscripten 4.0.23 active, configure with
`emcmake cmake -S . -B build/web -G Ninja -DCMAKE_BUILD_TYPE=Release`, then run
`cmake --build build/web --target birch_world_web`. This builds `birch.wasm`
and `birch.js` and copies the browser assets. The web adapter uses WebGL 2 for
presentation and the native C++ terrain workers, Jolt motor, garden and hover
logic. Its trace controls use the same CSV format. Stopping a recording downloads
it, and the pause menu provides a download button.

The private Sites deployment serves World at `/` and Mini at `/?mini`. Its
Worker serves the Wasm MIME type and isolation headers required for the two
terrain threads. The browser guide covers local serving and rebuilding the
deployment bundle with its license notices. [Browser build guide](WEB_WORLD.md) · [Birch Demo](https://birch-demo.neotions.chatgpt.site/)

### Verification and open review items

The December 2 Windows LLVM-MinGW run passed all 12 CTest suites and the Vulkan
pixel checks on an RTX 4060 Laptop GPU. The headless garden test compares exact
growth units and stages for all twelve plants after eviction. The Vulkan tour
reached all four landmarks. Frame pacing missed the 16.7 ms goal. Measured p95
was 117.7 ms idle, 137.6 ms on the first garden walk and 99.3 ms on the repeat.
The WebAssembly module passed static validation, the packaged assets were checked
against the build, and the private Site was deployed. The subsequent MSVC Release check and browser CSV download are recorded in the platform guide. Hands-on movement and browser frame pacing remain open. [Windows measurements](CROSS_PLATFORM.md) · [Test coverage](TESTING.md)

The code review identified six open issues that affect how to interpret playtests.

- **Replay timing and coverage** — the native loop drops elapsed time above 100 ms per frame, reducing simulated travel per wall-clock second during slow frames. The repeat walk also inherits the first walk's eviction and return flags.
- **Streaming recovery** — a worker exception can leave a column ticket outstanding. A GPU publication exception can leave an empty resident record that later appears collision-ready.
- **Hover and figure updates** — figure bounds and plant visuals refresh before the frame's simulation ticks. Landmark hover uses bounding boxes, so grass under the birch canopy can receive the tree label.

## 1. Install the host compiler and Python

### Windows 10/11 x64

Install Python 3.12 or newer with pip, and Visual Studio 2022 or its Build Tools
with **Desktop development with C++**, MSVC v143 and a Windows SDK. The default
`windows-release` preset discovers Visual Studio through CMake; an ordinary
PowerShell terminal is sufficient. No WSL, Bash, symlink privilege, Vulkan SDK,
CMake installation or PATH editing is required.

Graphical play needs a Vulkan-capable graphics driver from your GPU vendor.
Windows uses SDL's Vulkan backend and shipped SPIR-V. A machine that only supports
D3D12 is not sufficient for this version. Validation, content editing and CPU tests
do not create a GPU device.

From the source root in PowerShell:

```powershell
py -3 scripts/bootstrap.py
py -3 scripts/check.py
py -3 scripts/run.py --world
py -3 scripts/run.py -- --validate --json
py -3 scripts/package.py
```

Debug: `py -3 scripts/check.py --preset windows-debug`, then
`py -3 scripts/run.py --preset windows-debug`. Native build outputs are beneath
`build/windows-release/Release/` or `build/windows-debug/Debug/`; scripts read the
CMake-generated manifest and do not guess an `.exe` path.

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
python3 scripts/check.py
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

Use `scripts/check.py` on every platform. It checks Python syntax, tooling unit
regressions and pinned C/C++ formatting, then configures/builds the selected preset
and runs CTest with the matching Release/Debug configuration. Failure propagates.

```sh
python3 scripts/check.py --format-only
python3 scripts/check.py --fix-format --format-only
python3 scripts/check.py --preset debug             # macOS/Linux
python3 scripts/check.py --preset sanitize          # macOS/Linux GCC/Clang
python3 scripts/check.py --skip-format              # explicitly incomplete gate
```

For direct CMake without changing PATH, use the Python environment runner:

```sh
python3 scripts/native_env.py -- cmake --preset release
python3 scripts/native_env.py -- cmake --build --preset release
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

`check.py --gpu` runs pixel-level renderer regression and captures all three
camera views. Linux uses SDL's offscreen driver; Windows/macOS use the native
display, which must be available. `--software` is Linux-only and requires the
optional Debian QA prefix. CPU/headless success does not certify GPU execution.

When changing GLSL, install `glslangValidator` and regenerate/validate both shipped
SPIR-V modules. Keep `scene.metal` in sync and run the same GPU regression on a
Metal-capable Mac. Windows deliberately uses Vulkan rather than silently selecting
D3D with incompatible shaders. Native Windows/macOS CI compiles and packages, but
hosted GPU availability is not assumed. An offline Apple `metal` compile is tried
in CI when its toolchain is installed, with an explicit warning otherwise.

## 6. Package locally

`package.py` packages Fabric in a platform-named folder and ZIP on Windows or tar.gz on
macOS/Linux. It tests the build, installed launcher, extracted archive, checksums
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
