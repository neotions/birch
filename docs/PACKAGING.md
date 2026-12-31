# Local packages and compatibility

Bit Titans and Dangerous Cavern packages for players require [versioned itch.io patch notes](PATCH_NOTES.md). Match the draft to the packaged version and verify the devlog after publication.

> `scripts/package.py` packages the legacy Birch Demo and Fabric pair. It selects the `legacy` scope. With `--skip-build` it requires a tested build configured with `BIRCH_SCOPE=legacy` and `BUILD_TESTING=ON`. For game-specific packages see [build scopes](BUILD_SCOPES.md).

Run `py -3 scripts/package.py` on Windows or `python3 scripts/package.py` on
macOS/Linux. Windows defaults to the Visual Studio x64 Release preset; other hosts
default to native Ninja Release. Packaging is native: the script refuses a build
manifest for a different OS, because it executes the result as part of acceptance.

## Outputs

Output is under `build/package`: `birch-<version>-<target>.zip` on Windows
or `.tar.gz` on Linux/macOS, plus the unpacked folder and an archive SHA-256
sidecar. The version comes from CMake (not the documentation milestone).
The local packaging script supplies both `world_playtest` and `fabric`.
Start Birch Demo directly with `world_playtest.exe` on Windows; `run-fabric.cmd`
(and the PowerShell/POSIX variants) starts only Fabric.

Packages keep the verified shader and game assets, eleven demo world packs,
a small allowlist of public documentation, dependency notices and source/build manifests together.
Python is a build dependency, not a play dependency. This documents the
packager's intended output; it is not a claim that a current archive exists
on [GitHub Releases](https://github.com/neotions/birch/releases).

The script configures/builds Release, reruns CTest, installs to a temporary staging
directory, checks required assets and absence of the development asset pointer,
then runs the actual launcher for validation and headless simulation from another
working directory. After archiving, it extracts into a fresh path containing
spaces, checks every file hash and runs the extracted launcher again. Only then
are final outputs replaced. These are same-host relocation checks, not proof of
clean-machine or native-GPU compatibility. Windows also boots the packed weather
worlds from a temporary directory and captures Rainwatch Bend at 120 seconds
and Gullrock Light at 60 seconds.

Bit Titans has its own Windows component. Run `py -3 scripts/build.py --scope bt`, then run
`cmake --install build/windows-release --config Release --component BitTitan --prefix artifacts/BitTitan`.
The component enumerates the six tiles, eight SPIR-V files and 21 sound clips.
From a different working directory run the staged executable with `--check`,
`--playtest DIR`, `--playtest-small DIR` and `--basin-check DIR`.

For Cavern use [the separate deployment instructions](DANGEROUS_CAVERNS_DEPLOYMENT.md).
Keep the 0.4.9 client and private host together when upgrading a test session.

`--skip-build` reuses a just-built Release binary but still tests and packages it.
It cannot prove that source files were not edited after the build. `--build-dir`
selects an existing custom CMake tree and requires `--skip-build`. `--replace`
replaces only a folder bearing this script's generated-output marker; unknown
folders are refused. Nothing is uploaded, released, pushed or published.

## Host requirements

- Windows: x64 Windows 10/11 and a Vulkan-capable graphics driver for graphical
  play. MSVC presets statically link the CRT; no VC redistributable is required
  for those builds. Windows packaging refuses non-MSVC/non-static-runtime builds
  rather than claiming their DLL dependencies are bundled. D3D-only graphics are
  not supported by this shader path
- macOS: the recorded deployment target (11.0 by default) and Metal-capable
  hardware; shaders compile natively at launch
  without Xcode or Vulkan. The current development package is unsigned and
  unnotarized. Gatekeeper approval, if required, belongs to the user
- Linux: compatible C/C++ system libraries, Vulkan loader/driver and supported
  display. Check required ELF symbol versions before using an older distribution

Validation and headless simulation need no graphics window. GPU captures still
need a suitable native driver. The optional Linux development sysroot is never
included. Do not distribute its Mesa/LLVM/X11 stack without a separate review.

Asset lookup is executable-relative in packages. Missing shaders or game files
fail clearly; no development-source fallback is included. Keep the folder intact.
A later explicit `--game` argument may select a different trusted package.

## Evidence and checksums

`BUILD-METADATA.json` records the native compiler ID/version,
configuration, architecture, static-runtime policy, dependency pins,
source/binary hashes, Git identity and a tracked-edits flag without file paths,
and verification scope. It also
captures `ldd`, `otool -L` or `dumpbin /dependents` when available; absence is marked
unavailable and does not prove absence of dynamic dependencies. SDL may load
platform components at runtime, so those reports are not complete GPU inventories.

`SOURCE-MANIFEST.json` hashes tracked source and explicitly approved documentation; it is provenance,
not source code. Run the packager from a Git checkout. Local audit notes are
excluded from the archive, manifest and status metadata.
Keep the corresponding lean source archive separately. Archive `.sha256` and
package `SHA256SUMS` detect accidental changes against trusted values; they are not
signatures. Python packaging verifies them without relying on `sha256sum`.

Archive order and timestamps are stable for fixed inputs. Set `SOURCE_DATE_EPOCH`
for repeatable metadata. ZIP clamps pre-1980 timestamps to its format minimum.
Compiler/system outputs and recorded build information can still differ; this is
not a bit-identical build promise.

## Before any wider release

Run native Windows/macOS/Linux CI, inspect native GPU captures and controls,
exercise F5 reload and focus/window shutdown, and test on clean second machines.
Choose the original-code license and review notices. Signing, notarization,
installers, publication and distribution are separate decisions requiring explicit
authorization. Current verification status is in [CROSS_PLATFORM.md](CROSS_PLATFORM.md).
