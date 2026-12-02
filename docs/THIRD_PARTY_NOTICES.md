# Third-party notices and provenance

No public open-source license has been selected for the original Birch source,
Fabric level/rules, shader source, palette, geometry or compact HUD glyphs. These
remain all rights reserved; see `LICENSE` in the package or repository root. No
external art, model, audio or font files are used by this slice.

The executable includes these statically linked or header-only components:

| Component | Pinned source version | License | Exact notice |
| --- | --- | --- | --- |
| SDL3 | 3.2.28 | zlib | `third_party/licenses/SDL3.txt` |
| Jolt Physics | 5.3.0 | MIT | `third_party/licenses/Jolt.txt` |
| Lua | 5.4.8 | MIT | `third_party/licenses/Lua.txt` |
| sol2 | 3.3.1 | MIT | `third_party/licenses/sol2.txt` |
| yaml-cpp | 0.8.0 | MIT | `third_party/licenses/yaml-cpp.txt` |

Keep each upstream copyright/license text unchanged when redistributing the binary.
The lockfile `third_party/dependencies.lock.json` carries each exact archive,
SHA256 and official upstream source URL. It is included in the binary package.
The root license does not replace any third-party license.

CMake, Ninja, clang-format, glslang, SPIR-V tools and the optional Debian Linux
prefix are development tools, not copied into the game package. The optional
prefix's package notices are under `.tools/sysroot/usr/share/doc` on the developer
host. Do not ship the entire prefix as a shortcut to Linux compatibility.

The package dynamically depends on host C/C++ system libraries and loads host
platform/graphics components at runtime. `BUILD-METADATA.json` records the binary's
linked library report and ELF symbol version requirements. A future decision to
bundle any of those libraries or drivers needs its own compatibility and license
review; this script does not bundle them.

`SOURCE-MANIFEST.json` records the hashes of the source files used for local package
provenance. The binary archive is not a full source distribution. Preserve the
corresponding source bundle and dependency lock alongside it for rebuilds.
