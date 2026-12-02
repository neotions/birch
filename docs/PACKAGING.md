# Local packages and compatibility

Run `py -3 scripts/package.py` on Windows or `python3 scripts/package.py` on
macOS/Linux. Windows defaults to the Visual Studio x64 Release preset; other hosts
default to native Ninja Release. Packaging is native: the script refuses a build
manifest for a different OS, because it executes the result as part of acceptance.

## Outputs

| Host | Output beneath build/package | Launcher |
| --- | --- | --- |
| Windows x64 | birch-0.0.1-fabric-windows-x86_64.zip and folder | run-fabric.cmd (also run-fabric.ps1) |
| Apple silicon Mac | birch-0.0.1-fabric-macos-arm64.tar.gz and folder | run-fabric.command |
| Intel Mac | birch-0.0.1-fabric-macos-x86_64.tar.gz and folder | run-fabric.command |
| Linux x64 | birch-0.0.1-fabric-linux-x86_64.tar.gz and folder | run-fabric.sh |

Packages contain the executable, `games/fabric`, SPIR-V and Metal shader assets,
documentation, five dependency licenses, lock, build metadata, source manifest and
SHA256SUMS. Python is required to build/package, not to play the packaged game.
Windows launchers locate `fabric.exe`; POSIX launchers locate `fabric` and preserve
arguments and spaces. Windows `.cmd` uses normal cmd.exe quoting rules; invoke
`fabric.exe` directly or the PowerShell launcher for arguments containing shell
metacharacters. macOS `.command` can be opened from Finder or Terminal.

The script configures/builds Release, reruns CTest, installs to a temporary staging
directory, checks required assets and absence of the development asset pointer,
then runs the actual launcher for validation and headless simulation from another
working directory. After archiving, it extracts into a fresh path containing
spaces, checks every file hash and runs the extracted launcher again. Only then
are final outputs replaced. These are same-host relocation checks, not proof of
clean-machine or native-GPU compatibility.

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

`BUILD-METADATA.json` records the native CMake-generated compiler ID/version/path,
generator, configuration, architecture, static-runtime policy, dependency pins,
source/binary hashes, Git identity when available and verification scope. It also
captures `ldd`, `otool -L` or `dumpbin /dependents` when available; absence is marked
unavailable and does not prove absence of dynamic dependencies. SDL may load
platform components at runtime, so those reports are not complete GPU inventories.

`SOURCE-MANIFEST.json` hashes authored files; it is provenance, not source code.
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
