# Developer workflow

Windows x64 is the primary development target; macOS (Apple silicon and Intel) is
secondary. Linux remains useful for regression testing. Use the same Python tools
and native CMake targets on all three. Native Windows/macOS execution still needs
to be verified by the configured CI and real graphics-capable machines; see
[CROSS_PLATFORM.md](CROSS_PLATFORM.md) for the current evidence boundary.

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
py -3 scripts/run.py -- --validate --json
py -3 scripts/run.py
py -3 scripts/package.py
```

Debug: `py -3 scripts/check.py --preset windows-debug`, then
`py -3 scripts/run.py --preset windows-debug`. Native build outputs are beneath
`build/windows-release/Release/` or `build/windows-debug/Debug/`; scripts read the
CMake-generated manifest and do not guess an `.exe` path.

### macOS 11+ (Apple silicon or Intel)

Install Python 3.12+ with pip and Apple's Xcode Command Line Tools
(`xcode-select --install`). Build for the host architecture. The default deployment target is macOS 11.0;
an explicit CMake/toolchain/environment override changes that minimum and is
recorded in build metadata. The renderer uses
native Metal and compiles the shipped `scene.metal` at launch; no MoltenVK or
Vulkan SDK is required. Use the same commands with `python3`:

```sh
python3 scripts/bootstrap.py
python3 scripts/check.py
python3 scripts/run.py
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
Jolt 5.3.0, Lua 5.4.8, sol2 3.3.1 and yaml-cpp 0.8.0. It also pins filenames, URLs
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

## 4. Edit and run a game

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

`package.py` creates a platform-named folder and ZIP on Windows or tar.gz on
macOS/Linux. It tests the build, installed launcher, extracted archive, checksums
and relocated asset lookup. It never uploads or publishes. Use `--replace` only
to replace its previously marked output. See [PACKAGING.md](PACKAGING.md).

A complete acceptance record still needs native graphics/control checks and a
clean second-machine run on each supported OS. Never substitute a configured
workflow or simulated path test for a test actually executed on that OS.
