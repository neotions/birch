# Cross-platform tooling status

> Historical platform results below are scoped to their stated dates and fixtures. For local 0.5.6, public release state and remaining host checks, use the [evidence index](DOCS_INDEX.md#evidence-levels).

Windows x64 is the primary development/runtime target. macOS Apple silicon and
Intel are secondary.

## Realm picker and movement checks, 2026-12-03

The Windows x64 Release preset built with MSVC 19.44. All 25 CTest cases passed. The Vulkan pixel regression and all three Fabric camera captures passed. The World tests cover forward progress on individual uphill ticks, oblique one-block steps, two-block ledges, sprint and landing camera offsets, and XTREME terrain and collision near the far corner.

An SDL event replay selected Peaceful Realm, applied a 1024 × 600 window and a 91° FOV, and saved a CSV containing the requested marker. The Emscripten 4.0.23 build loaded all three modes in local headless Chrome with WebGL 2. The browser settings test applied 800 × 450 and 92° and downloaded a marked XTREME trace. Camera feel still needs hands-on playtesting.

The 1280 × 800 native Vulkan garden replay measured the following frame intervals. Both walks reported zero collision-readiness stalls. XTREME was measured separately at its stationary spawn after all 25 columns finished loading.

| Windows MSVC Release | Frames | p95 | p99 | Worst |
| --- | ---: | ---: | ---: | ---: |
| Peaceful Realm, first walk | 4,071 | 6.16 ms | 6.52 ms | 18.06 ms |
| Peaceful Realm, repeat walk | 4,082 | 6.12 ms | 6.38 ms | 17.26 ms |
| XTREME, settled spawn | 471 | 6.34 ms | 6.54 ms | 6.74 ms |

## Windows World playtest, 2026-12-02

The Windows x64 Release build passed with Clang 20.1.8 (LLVM-MinGW) and Ninja.
All 12 CTest suites passed, including the streamed garden replay and stale-upload
checks. Native Vulkan pixel tests passed on an NVIDIA RTX 4060 Laptop GPU with
driver 616.56. The accelerated World tour reached all four landmarks at their
authored elevations. The Visual Studio 2022 preset could not configure on this
machine because the required compiler installation was unavailable.

The Vulkan garden replay completed both walks and confirmed eviction and return
on the first. The repeat inherits the first walk's flags, so its summary cannot
independently confirm a second eviction. The native loop also caps the elapsed
time applied to simulation at 100 ms per frame. The figures below measure actual
frame intervals. Slow frames gave the workers extra time per metre of travel.
The run missed the 60 FPS goal even while idle, when the maximum streamer commit
was 0.6 ms.

| Run | p95 frame | p99 frame | Worst frame | Max commit |
| --- | ---: | ---: | ---: | ---: |
| Idle | 117.7 ms | 164.0 ms | 164.0 ms | 0.6 ms |
| First route | 137.6 ms | 170.7 ms | 173.5 ms | 4.7 ms |
| Repeat route | 99.3 ms | 143.0 ms | 175.1 ms | 4.2 ms |

The normal-speed routes had zero collision-readiness stalls. Peak accounted
memory was 23.4 MiB resident CPU, 39.2 MiB GPU payload, and 32 MiB reserved for
four pending jobs.

The sections below record the earlier cross-platform tooling and test matrix.

## Earlier tooling baseline

- Pinned, SHA256-verified CMake/Ninja/clang-format wheels for Windows x64, macOS
  arm64/x64 and Linux x64; Python bootstrap needs no privileged symlinks
- Python build/check/run/package helpers without a Bash dependency with platform-aware executable
  discovery, native tool paths and explicit nonzero failure propagation
- Visual Studio 2022 x64 Release/Debug presets and matching build/CTest configs;
  one static MSVC CRT policy across all statically linked dependencies
- CMake-generated configuration/executable metadata for multi-config generators
- Live development asset lookup without source symlinks or stale copied game files;
  installed packages omit the development-root marker
- UTF-8 command-line/content/filesystem handling and locale-independent decimal
  validation compatible with Apple standard libraries
- Explicit Windows/Linux Vulkan SPIR-V and macOS native Metal MSL paths;
  uniform/vertex-layout assertions and a shared pixel-based renderer regression
- Windows ZIP/CMD/PowerShell, macOS tar.gz/.command and Linux tar.gz/.sh packages;
  extracted-archive checksum and unrelated-directory execution checks


## Current GitHub Actions workflow

The [main alpha workflow](../.github/workflows/main-alpha.yml) builds Windows
x64 Release and Ubuntu Linux x64 Release for main and pull requests. A push to
main can publish a paired prerelease only after both package jobs pass. macOS,
Debug, sanitizers, and physical-GPU acceptance are outside this workflow.

## Actually executed on this Linux host

Host: Debian 13 x86_64, GCC 14.2, Python 3.12.14, CMake 3.31.6, pinned Ninja and
clang-format 20.1.8. Graphics: Vulkan via optional local Mesa Lavapipe.

| Check | Result |
| --- | --- |
| Native bootstrap and verified offline replay | Passed |
| Tooling unit tests (platform selection, .exe lookup, argument vectors, manifest/config, launchers, archives, checksums) | 18 passed |
| Release aggregate, formatting and Python syntax | Passed |
| Release CTest | 8/8 passed |
| ASan + UBSan CTest | 8/8 passed with leak detection disabled |
| Ninja Multi-Config metadata fixture, Release and Debug, Unicode/space paths | Passed |
| Native content decimal/locale and Unicode path/diagnostic regressions | Passed |
| Pixel-level Vulkan renderer regression | Passed |
| First-person, follow and orbit GPU captures | Passed; visually inspected |
| Both shipped SPIR-V modules | Validation passed |
| Fresh standalone dependency and GPU clear/readback smoke build | Passed |
| Native package and extracted launcher/checksums in path with spaces | Passed |
| Run wrapper from unrelated working directory and CLI failure propagation | Passed |
| Missing packaged shader in Unicode path | Correct failure; no source fallback |

LeakSanitizer itself fails during teardown because this host is ptrace-restricted.
The sanitizer run used `ASAN_OPTIONS=detect_leaks=0`; it is not leak coverage.
Third-party libraries are not fully instrumented, and the physics bridge excludes
the RTTI/vptr check to match Jolt. See [TESTING.md](TESTING.md).

Platform-mocked Python tests and Linux multi-config fixtures only verify those
contracts. They are not native Windows/macOS execution.

## Native acceptance still required

| Target | Build/CPU/package | Native GPU and window/input |
| --- | --- | --- |
| Windows x64 / MSVC 2022 | Release build and CTest passed. Debug and clean-machine packaging pending. | Release Vulkan checks passed. Hands-on control checks pending. |
| macOS Apple silicon / AppleClang Release | Not in current CI; not run | Metal device/display needed; not run |
| macOS Intel / AppleClang Release | Not in current CI; not run | Metal device/display needed; not run |
| Linux x64 / GCC | Passed on this Debian host; Ubuntu CI not run | Lavapipe passed; physical GPU/second host not run |

The earlier Linux verification host had no Windows SDK/MSVC or macOS/Xcode runner. Once the source repository is available to native CI, run this exact source
through the committed workflow and repair any resulting native failures. A workflow
file by itself is not a passing matrix. Hosted graphics availability is not assumed;
run `scripts/check.py --gpu` on a native graphics-capable machine for each OS.

Windows deliberately uses Vulkan; D3D-only hardware is outside the current path.
Windows ARM64 bootstrap, macOS notarization/signing, installer production, human
movement-feel certification, broad GPU compatibility and clean second-machine
package acceptance remain outside this completed local validation.
