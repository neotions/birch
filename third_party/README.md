# Pinned dependencies

`dependencies.lock.json` is the source of truth for versions, source locations,
licenses, and SHA256 checksums. `cmake/Dependencies.cmake` consumes it directly.
All first-party runtime dependencies are linked statically:

| Component | Version | CMake target | License |
| --- | --- | --- | --- |
| SDL3 | 3.2.28 | `SDL3::SDL3` | zlib |
| Jolt Physics | 5.3.0 | `Jolt::Jolt` | MIT |
| Lua | 5.4.8 | `Lua::Lua` | MIT |
| sol2 | 3.3.1 | `sol2::sol2` | MIT |
| yaml-cpp | 0.8.0 | `yaml-cpp::yaml-cpp` | MIT |

Lua is compiled as C, excluding `lua.c` and `luac.c`; sol2 uses its pinned
header-only interface without allowing it to fetch another Lua version. sol2's
v3.3.1 upstream CMake file says 4.0.0 internally; the release archive, tag and hash,
not that incidental CMake project version, are the pin.

Jolt uses single-precision positions and the portable SSE2 baseline on x86.
AVX-family extensions, debug renderer, profiler, and LTO are disabled. These are
explicit foundation choices, not claims of cross-platform bit determinism.

## Setup

Use Python 3.12+ and a native compiler. Pinned tool wheels cover Windows x64,
macOS Apple silicon/Intel and Linux x64. See [native setup](../docs/DEVELOPMENT.md).
The initial validated host is Debian 13 x64/GCC 14; native Windows/macOS validation
is still pending. The optional Linux prefix alone requires `dpkg-deb`.

    python3 scripts/bootstrap.py --linux-tools
    python3 scripts/check.py

For a normal host that already has platform development headers, omit
`--linux-tools`. For an offline replay with cached source archives and tool
packages, add `--offline`. CMake also downloads missing source archives directly
from their locked official source locations if the bootstrap was skipped.

The optional local `.tools/sysroot` has Debian development headers and runtime
libraries for X11/Vulkan, official glslang and SPIR-V tools, Mesa Lavapipe, and
Xvfb. It is not a system installation and runs no package maintainer scripts.
Packages are pinned by URL, version and the SHA256 published in Debian's package
index. Individual license notices live under `.tools/sysroot/usr/share/doc`.

The toolchain wheels are CMake 3.31.6, Ninja Python distribution 1.11.1.3,
and clang-format 20.1.8,
verified against the hashes in the lock. Ninja's executable reports
`1.11.1.git.kitware.jobserver-1`. The glslang Debian package is
`15.1.0+1.4.309.0-1`; its executable reports `15.2.0`. Shader outputs should be
checked with the packaged `spirv-val`.

## CMake integration

After `project(Birch LANGUAGES C CXX)` and the C++20 requirement:

    include(cmake/Dependencies.cmake)

Link only the dependencies each module needs. `BIRCH_GLSLANG_VALIDATOR` points at
the optional offline GLSL to SPIR-V compiler. SDL3's Vulkan headers are bundled
upstream. Windows selects SDL GPU Vulkan, macOS selects native Metal. SDL3 discovers available Linux backends; the rootless prefix enables
X11 and Vulkan, while unsupported audio/Wayland backends remain disabled.

Cache directories `.deps/`, `.tools/`, and `third_party/archives/` can be excluded
from source control. Keep their archives alongside a source bundle for a truly
offline rebuild. Pinning inputs is not yet a guarantee of byte-identical builds.

Do not redistribute the complete optional Linux sysroot as part of a game. It is
a development/QA aid. Review runtime distribution licenses and notices separately.

## Running with the rootless runtime

The wrapper sets local library/tool search paths and a writable Mesa shader cache.
It does not start a display server, change permissions, or replace desktop state.

    scripts/with-native-env.sh --software path/to/birch [arguments]

`--software` explicitly selects Mesa Lavapipe. Omit it to keep the host's default
GPU driver. Use the desktop terminal's existing `DISPLAY` for a real window.
For a no-window GPU diagnostic, SDL's supported offscreen driver works without
X11 sockets:

    cmake -S cmake/smoke -B .deps/dependency-check -G Ninja -DCMAKE_BUILD_TYPE=Release
    cmake --build .deps/dependency-check --parallel 8
    .deps/dependency-check/dependency_smoke
    scripts/with-native-env.sh --software --offscreen .deps/dependency-check/gpu_smoke

The GPU diagnostic clears a real SDL GPU Vulkan texture, downloads it through a
transfer buffer, waits on a GPU fence, and verifies all sixteen pixel values.
This proves the basic Vulkan path, not window presentation or the game renderer.
The native engine's own rendering tests should cover those separately.

Exact upstream runtime license notices are preserved in `third_party/licenses`.
Include these notices when distributing a binary containing these libraries.
