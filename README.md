# Birch 0.0.1

The [developer wiki](wiki/Home.md) covers choosing a realm, settings, traces and world generation.

**Birch World is the current native playtest.** Explore four biomes in the streamed
world, or open Mini to visit the crossroads, Cove house, birch, and garden in
four columns. The [World playtest guide](docs/NATIVE_WORLD_PLAYTEST.md) covers launching
both modes and recording play traces.

World and Mini also have a WebAssembly target that compiles the same C++ world,
simulation, streaming, and Jolt physics sources. See the [browser build guide](docs/WEB_WORLD.md).

Fabric is an original, finite voxel movement course: turquoise reefs, coral arches,
six ordered gates, seven collectible pearls, and a golden route with two deliberate
jumps. Birch owns the native loop, voxel world, rendering and collision. YAML owns
content; Lua owns the timer, checkpoints, score and run rules.

This is a working early vertical slice, not a finished general-purpose engine.
The development workflow targets **Windows x64 first**, then **macOS (Apple
silicon/Intel)**, with Linux regression support. Windows/Linux use SDL3 GPU Vulkan;
macOS uses native Metal. The Windows World playtest has run under MSVC and LLVM-MinGW.
[See the exact verification status](docs/CROSS_PLATFORM.md). Controls use keyboard
and mouse. Engine version `0.0.1`, content schema `1` and game API `1` are separate
contracts.

For current design decisions and where to resume development, start with the
[Birch project direction and handoff](docs/PROJECT_DIRECTION.md).

## Run the packaged game

Extract `birch-0.0.1-fabric-linux-x86_64.tar.gz`, then run:

```sh
cd birch-0.0.1-fabric-linux-x86_64
./run-fabric.sh
```

The launcher also works from another working directory. The package contains its
binary, game files, shaders and dependency notices. It requires compatible Linux
C/C++ system libraries, a Vulkan loader/driver and a supported desktop display.
It does not contain an operating system or graphics driver. See
[packaging and compatibility](docs/PACKAGING.md) before moving it to another host;
`BUILD-METADATA.json` records the actual compiler, host and required symbol versions.

### Controls

| Action | Input |
| --- | --- |
| Move | W, A, S, D |
| Look | Mouse; arrow keys also work |
| Jump | Space |
| First-person / third-person follow | V |
| Enter / leave orbit inspection | O |
| Orbit view | Mouse or arrows; wheel changes distance |
| Respawn at latest checkpoint | R |
| Restart the entire run | Backspace |
| Pause / release mouse, resume | Escape; click also resumes |
| Diagnostics | F3 |
| Reload the edited game package | F5 |

Follow the next golden gate. The timer starts when you move, and the last ordered
gate finishes the run. Falling respawns at your latest gate; the timer continues.
Backspace resets gates, pearls and timing. Pausing, losing focus, orbit inspection,
or a long simulation discontinuity marks the run as practice. There is no online
leaderboard or persistent best-time store.

## Build from source

Windows: install Python 3.12+ and Visual Studio 2022 (or Build Tools) with the
Desktop development with C++ workload and Windows SDK. From PowerShell:

```powershell
py -3 scripts/bootstrap.py
py -3 scripts/check.py
py -3 scripts/run.py -- --validate --json
py -3 scripts/run.py
py -3 scripts/package.py
```

The same workflow runs on macOS with Python 3.12+ and Xcode Command Line Tools;
replace `py -3` with `python3`. Linux needs a native C++20 compiler and platform
headers. Bootstrap verifies and installs pinned CMake, Ninja and clang-format into
this checkout; no Bash, symlink privilege or PATH editing is required. Windows
selects the native Visual Studio x64 preset automatically. Graphical Windows play
requires a Vulkan-capable driver; macOS uses Metal without a Vulkan SDK.

For the full setup, debug/sanitizer presets, shader editing, offline replay and
native test limitations, read [DEVELOPMENT.md](docs/DEVELOPMENT.md). The optional
`bootstrap.py --linux-tools` prefix remains a Debian 13 x64 testing aid only.

## One workflow for human and agent developers

1. Copy `games/fabric` to a new game directory
2. Edit its YAML definitions and Lua rules
3. Validate with `fabric --game PATH --validate --json`
4. Run the same package with `fabric --game PATH`
5. Use F5 for a complete validated session reload; fix errors and retry
6. Run the shared checks and produce a local package

There is no special agent-only implementation path, hidden authoring service or
separate editor interpretation. Ordinary supported content/rule changes do not
require rebuilding C++.

```sh
python3 scripts/check.py                  # format, syntax, configure, build, tests
python3 scripts/check.py --gpu            # native GPU regression + three camera views
python3 scripts/package.py               # release, tests, folder + native ZIP/tar.gz
```

`--gpu` uses Linux offscreen Vulkan or the native Windows/macOS display and GPU.
With the optional Linux QA tools, add `--software` to use Lavapipe. Those captures are rendering
smoke checks, not an automated claim about game feel. Packaging never publishes
or uploads files. `package.py` currently packages the bundled Fabric example;
custom games can use the runtime's `--game` option.

## What is implemented

- Sparse `32³`-cell storage chunks, uniform/dense representation, and separate
  `16³` render/collision sections with boundary-aware face culling
- Bounded synchronous edit transactions, explicit revisions, native material
  semantics, resident/unloaded/outside-world reads, and bounded voxel ray queries
- Generation-checked entity handles, capped proximity queries and sphere-trigger
  membership helpers in the native foundation
- Jolt capsule movement with grounded acceleration/braking, air control, derived
  jump height, jump buffering, coyote time, steps, slopes and collision-safe respawn
- First-person, collision-aware third-person follow and separate orbit inspection
- Restricted, validated YAML; a value-only Lua API with allocation/instruction
  limits; full-session reload with an error report if the replacement fails
- SDL GPU Vulkan/Metal renderer paths, shipped SPIR-V/MSL shaders, an original compact HUD
  font, native windowed play, a headless simulation path and render captures

## Deliberate limits

The Fabric course uses authored terrain. Birch World streams terrain and has a
small set of named NPCs and a two-zone garden. Saves, multiplayer, general ecology,
and projectiles are outside this slice.
No graphical editor, controller support or input remapping. Windows uses Vulkan. Windows Debug and native macOS validation are pending. Voxel edits are finite synchronous
transactions, not asynchronous jobs; the game has no interactive terrain-edit
binding. The narrow Lua bridge is not the full future engine API and is not a
security sandbox for hostile mods.

Tests cover concrete regression scenarios; they do not certify all geometry,
hardware, clean-machine portability, production readiness or whether the course
is fun. See [architecture and scope](docs/ARCHITECTURE.md) and
[testing](docs/TESTING.md) for evidence boundaries and the
[initial verification record](docs/VERIFICATION.md) for actual results.

## Project map

```text
engine/include/birch/   Native public headers and contracts
engine/src/            World, content, script, physics and rendering modules
engine/shaders/        GLSL, shipped SPIR-V and native Metal source
app/main.cpp           Fabric executable and session integration
games/fabric/          YAML package, level and Lua rules
tests/                 Native regression suites
scripts/               Portable bootstrap, checks, run and local packaging
third_party/           Immutable source/tool pins and exact upstream license texts
docs/                  Workflow, architecture, verification and packaging contracts
```

Start with [DEVELOPMENT.md](docs/DEVELOPMENT.md). Content schema and the complete
current Lua callback contract are documented in
[games/fabric/README.md](games/fabric/README.md).

No public open-source license has been selected for original Birch code or Fabric
content; see [LICENSE](LICENSE). Third-party components retain their
[upstream notices](docs/THIRD_PARTY_NOTICES.md).
