> Historical initial-slice record. Current platform/tool changes and limits are in
> [CROSS_PLATFORM.md](CROSS_PLATFORM.md).

# Birch 0.0.1 verification record

Date: 2 October 2026. This record describes the initial local implementation and
its observed checks. The package's `BUILD-METADATA.json` and `SOURCE-MANIFEST.json`
identify the precise packaged binary and source file hashes. No remote release or
publication was performed.

## Environment

- Linux x86_64, Debian 13, GCC 14.2.0 (`Debian 14.2.0-19`)
- CMake 3.31.6; Ninja distribution 1.11.1.3 (executable version
  `1.11.1.git.kitware.jobserver-1`)
- SDL3 3.2.28, Jolt 5.3.0, Lua 5.4.8, sol2 3.3.1, yaml-cpp 0.8.0
- Actual SDL GPU Vulkan rendering through Mesa Lavapipe software rasterization
- A native Linux desktop window for input/focus/reload interaction checks

Source archives and tool/development package checksums are in the dependency
lockfile. The exact compiler/host values are recorded, not presented as a fully
hermetic toolchain pin.

## Automated results

The Release quality gate passed: clang-format 20.1.8, Python syntax, configure,
build, and **7/7 CTest tests**. The final aggregate command also rendered three
frames in each camera mode with real Vulkan captures:

```sh
python3 scripts/check.py --gpu --software
```

| Test | Observed result |
| --- | --- |
| `world` | Passed, 102 checks |
| `content` | Passed, 227 assertions |
| `physics` | Passed native motor/contact/camera, voxel collider replacement and render-cadence regressions |
| `course` | Passed real movement-only route: six gates, two deliberate jumps, zero respawns; death/checkpoint recovery, restart and timing-validity assertions also passed |
| `cli` | Passed real executable JSON success/error checks, unusual quoted IDs, missing packages and protected script errors |
| `validate_fabric` | Passed full headless session construction, including content, Lua, world budgets and physics setup |
| `headless_fabric` | Passed 600 stationary ticks with stable grounded spawn |

The scripted route finished in about 10.99 seconds of simulation time. It is one
reachability regression, not a human speedrun or a movement-feel assessment. The
route moves the real capsule using movement/jump inputs rather than teleporting
through gates. Separate recovery assertions deliberately exercise death and reset.

The sanitizer configuration passed **7/7 CTest tests**, and a 12-frame Vulkan
rendering smoke run also passed with AddressSanitizer and UndefinedBehaviorSanitizer
enabled on Birch targets. Limitations:

- Third-party dependencies were not comprehensively sanitizer-instrumented
- The physics bridge excludes the vptr sub-check for compatibility with Jolt's
  no-RTTI build
- Leak detection was disabled (`ASAN_OPTIONS=detect_leaks=0`) for the traced/cloud
  execution environment; this is not a leak-clean certification

A separate read-only code review was performed; identified fixes were integrated
and the local checks above rerun. That review is a useful additional check, not a
formal security audit or certification.

## Rendering and native-window interaction

All three views produced actual rendered captures: first-person, third-person
follow, and orbit inspection. The final offscreen aggregate returned successful
Vulkan execution/capture for all three cameras. The images require visual review;
exit status alone is not proof of visual quality.

Native-window computer-use checks exercised:

- Keyboard movement and jumping
- V switching to follow view with the avatar visible
- O entering orbit while leaving the player body invariant
- Escape pausing/releasing input and normal resume
- Backspace resetting the run
- F5 with invalid YAML preserving the prior world and displaying a reload error
- Repairing the file and pressing F5 successfully clearing the error and resetting
  to the valid session

These were interaction checks on the native cloud desktop. They are not a human
playtest of the course or certification of fun, comfort or input feel.

## Packaging

`scripts/package.py` reruns the current release CTest suite, installs the executable
and assets, and verifies its launcher from an unrelated working directory using
validation and 120 stationary headless ticks. It records these results in each
package's metadata only after successful execution. Refer to that package's
metadata for the packaging check outcome; this document alone is not a substitute
for running the package script.

The folder is relocatable on the build host with its game files and shaders. The
archive includes exact dependency notices and version/hash provenance. Compatible
system C/C++ libraries and Vulkan/display drivers are still host requirements.

## Explicitly not established

- No clean second-OS/second-machine portability test has been completed
- The GitHub Actions workflow has been authored but not remotely executed
- No target-hardware benchmark or frame/tick percentile budget has been established
- A roughly 60 FPS display observation on software Lavapipe is not a performance
  claim or a comparison with the earlier browser prototype
- No human course playtest, production-readiness claim or broad hardware matrix
- Native Windows/macOS builds and Metal GPU execution were not established by this
  initial run. Metal support was added later; see the current portability record
- No controller/remapping, D3D shader path, save, streaming, ecology, projectile,
  NPC, networking or public-untrusted-mod acceptance

Next acceptance work should prioritize human movement playtests, a named target
GPU/CPU performance pass, and a clean second-host package run before expanding
engine scope or calling distribution solved.
