# Verification and acceptance

A useful result names the command, revision/source state, host, expected outcome,
actual outcome and anything not tested. A passing code test is evidence for that
scenario, not a claim that the engine is production-ready or the game is fun.

See [CROSS_PLATFORM.md](CROSS_PLATFORM.md) for the actual host/test matrix.
Use `py -3` in place of `python3` on Windows; the default preset follows the host.

## Current review pointers

Run the subset appropriate to the claim. The 0.5.6 Windows player/UX run
covered 48 selected cases; it is not a fresh claim about all CTest cases or
all platforms. For map/streaming frame analysis use the native
[Vista benchmark](RELEASE_0_5_5_0.md#f3-and-stage-timings) and keep screenshots,
offscreen performance and interactive results distinct. See the
[0.5.6.1 review summary](RELEASE_0_5_6_1.md#independent-review) for reproducibility checks.

## Automated gates

Select a [build scope](BUILD_SCOPES.md) first. For Bit Titans use `py -3 scripts/check.py --scope bt` on Windows. The commands below exercise the shared engine. The inventory spans several scopes.

```sh
python3 scripts/check.py
python3 scripts/check.py --preset sanitize
python3 scripts/check.py --gpu
```

The following are representative CPU suites, not the full inventory. List the
current Windows Release cases with `ctest --test-dir build/windows-release -C
Release -N`.

| Test | What it exercises |
| --- | --- |
| `tooling` | Native tool discovery, wheel locks, environment isolation, multi-config metadata, paths/quoting, launchers, archive formats and failure propagation |
| `world` | Signed chunk coordinates, uniform/dense storage, section boundaries, winding, guarded atomic edits, budget rejection, query statuses, material solidity, entity generations and capped trigger/proximity helpers |
| `content` | Valid package loading, malformed YAML, ranges, references, escaping paths, Lua callback contract, timer/gate/pickup/restart rules, restricted libraries and resource budgets |
| `physics` | Falling/resting, acceleration/braking, jump/buffer/coyote, steps/slopes, walls/ceilings, safe teleport, camera sweep, section seams and voxel collision replacement |
| `streaming` | Column demand order, retention, stale tickets and fixed-point growth |
| `crossroads` | Headless out-and-back walk using prebuilt colliders |
| `world_play` | Live World columns, Mini boundaries, pond depth, hover and plot eviction with exact growth parity |
| `column_runtime` | Worker delay, stale and failed staged uploads, Jolt teardown and guarded motion |
| `course` | A deterministic authored movement-input route through the real course/session and its six ordered gates, with deliberate jump inputs |
| `cli` | Actual executable exit status and parseable JSON for valid/error paths, quoted identifiers, missing packages and script failures |
| `validate_fabric` | Headless construction of the bundled session, including YAML, Lua startup, world budgets and physics spawn setup |
| `headless_fabric` | 600 stationary ticks and a stable grounded spawn; this is not a course traversal |

The course test demonstrates reachability for one scripted route and movement
configuration. It does not reproduce human input quality, certify camera feel,
measure fun, or test every alternative path. The stationary headless command and
render smoke command do not move the player through the course.

The formatter gate covers owned C/C++ files and uses clang-format 20.1.8. Python
scripts receive syntax checks; this is not a full Python static-analysis suite.
Sanitizers apply to Birch targets; they are not a blanket guarantee that all
third-party code has been instrumented. See the preset details in DEVELOPMENT.md.

## CLI contract

The commands below belong to the deprecated Fabric demo. Build it with `python3 scripts/build.py --scope legacy` first.

```sh
build/release/fabric --help
build/release/fabric --version
build/release/fabric --game games/fabric --validate --json
build/release/fabric --game games/fabric --headless --ticks 600
build/release/fabric --game games/fabric --smoke --frames 3 --camera 2 \
  --capture artifacts/follow.bmp
```

- `--game PATH` selects a package directory or its `game.yaml`
- `--validate` constructs the session without a GPU window, then exits
- `--json` requests machine-readable diagnostics as well as validation output
- `--headless --ticks N` exercises stationary fixed-tick simulation without rendering
- `--smoke --frames N` terminates graphical execution after N rendered frames
- `--camera 1|2|3` selects first-person, follow or orbit at startup
- `--capture FILE.bmp` writes a GPU readback capture when graphical execution ends
- Tick/frame counts are integers from 1 through 1,000,000

Success returns zero. Content-validation failures return 2; other runtime/CLI
failures return 1. Do not parse a human-readable line when `--json` is available.
Capture output directories must already exist. `--smoke` is finite execution, not
a script for movement or a performance benchmark.

## GPU smoke and visual review

`check.py --gpu` runs pixel-based engine renderer regression. Use
`check.py --scope legacy --gpu` for all three course camera modes. GPU testing uses SDL offscreen Vulkan on Linux and native display/GPU on
Windows (Vulkan) or macOS (Metal), with real command submission/readback. On the optional Debian QA prefix, `--software` explicitly chooses Mesa
Lavapipe. That proves the software Vulkan path, not a physical GPU's performance.

Review captures for terrain visibility, face winding, depth, lighting, camera
position, HUD legibility and expected geometry. A program returning zero cannot
prove that an image looks correct. Keep expected images/measurements only after
reviewing their pixels. GPU/window-driver versions and resolution belong in the
evidence whenever making visual or performance comparisons.

## Native window checklist

Run the ordinary executable on a desktop, then verify:

1. The mouse is captured, WASD moves in the viewed direction, and Space jumps
2. A normal jump clears each deliberate one-meter rise; the player does not
   silently step over them or receive extra midair jumps
3. V switches first/follow while preserving the body and velocity; follow camera
   retracts around nearby terrain
4. O enters orbit without flying the player body, stops gameplay ticking and marks
   an active run as practice; O returns to the prior playable view
5. R respawns at the latest ordered checkpoint; Backspace clears the whole run
6. Escape and focus loss release the mouse and pause cleanly; click/Escape resume
7. Six ordered gates complete a run; duplicate/out-of-order contacts cannot finish
   it early, and a collected pearl cannot score twice
8. A valid YAML/Lua edit plus F5 replaces the level/rules and resets run state
9. An invalid edit plus F5 keeps the last valid session, shows an error, and allows
   correction/retry without partially adopting broken content
10. Window close exits without hanging or leaving input captured

Native keyboard/control checks and automated reachability are useful initial
evidence. Real human course playtests are a separate acceptance gate. Record
friction, motion sickness, control clarity and whether replaying is enjoyable.

## Package checks

`package.py` requires CTest success, verifies the installed assets, and invokes the
platform-native launcher for validation and headless execution from an unrelated
working directory and repeats after archive extraction into a path with spaces.
This checks asset path resolution on the build host. Manually
check rendering after extraction as well:

```sh
cd build/package/birch-0.0.1-fabric-linux-x86_64
sha256sum -c SHA256SUMS
./run-fabric.sh --validate --json
./run-fabric.sh
```

Before claiming general distribution support, use a clean second machine with no
source checkout or development prefix. Check required C/C++ symbol versions,
Vulkan/display driver availability, missing assets, execution from a different
working directory, repeated launch/close and failure messages. This remains a
release acceptance requirement; successful local relocation does not complete it.

## Not yet measured or accepted

The Windows World frame-pacing result is recorded in [CROSS_PLATFORM.md](CROSS_PLATFORM.md).
Acceptance remains open for the cross-platform binary matrix, broad hardware
compatibility, clean-second-machine execution, controllers, persistent saves
and public mods.
Networking remains outside this playtest.
A CI workflow file alone is not a remote CI pass. Keep these distinctions in
release notes and user-facing summaries.
