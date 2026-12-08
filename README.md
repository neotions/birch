# Birch

Birch is a Windows-first C++20 voxel game engine. It is built to make worlds
that can be explored, changed and simulated, not just rendered. The engine runs
the reusable systems; games own their worlds, rules and presentation.

**Birch Demo** is the native showcase. Its world picker opens Peaceful Realm,
Mini, XTREME Mode, Mountain Vista, The Laboratory, Hazardous Realm and Dangerous
Realm in the same executable. **Fabric: The Tideline** is a separate timed
movement course with YAML content and Lua rules. **Three Roads** is an earlier
Babylon browser reference. The [experimental WebAssembly target](docs/WEB_WORLD.md)
shares portable C++ with native play, not the entire current demo.

## Start here

- [Developer handbook](wiki/Home.md) for architecture, controls and research.
- [Project summary and direction](docs/PROJECT_DIRECTION.md) for what exists,
  what we want to prove and what remains open.
- [Release and evidence index](docs/DOCS_INDEX.md) for tested versions and
  historical notes. For public downloads, check [GitHub Releases](https://github.com/neotions/birch/releases);
  a local Windows build is not a public release.

## Build and play on Windows

Install Python 3.12+ and Visual Studio 2022 or Build Tools with **Desktop
development with C++** and a Windows SDK. From the existing checkout:

```powershell
py -3 scripts/bootstrap.py
py -3 scripts/check.py --preset windows-release
py -3 scripts/run.py --world
```

The installed development executable is
`build/windows-release/Release/world_playtest.exe`. Keep its adjacent packs
and assets in place. On a fresh checkout, explicitly build the world packs
before opening native worlds; see [Development](docs/DEVELOPMENT.md#birch-world-and-mini)
for the command and what it costs. Use the [native playtest guide](docs/NATIVE_WORLD_PLAYTEST.md)
for controls and F6 capture. No new worktree or alternate Release path is needed.

Use `py -3 scripts/run.py` without `--world` to open Fabric.
[Native packaging](docs/PACKAGING.md) and [platform verification](docs/CROSS_PLATFORM.md)
distinguish build, package and native graphics tests.

## Source map

| Location | Responsibility |
| --- | --- |
| [engine/include/birch](engine/include/birch) and [engine/src](engine/src) | World and entity contracts, physics, streaming, simulation, rendering and shared components |
| [games/birch_demo](games/birch_demo) | World definitions, placements, item and encounter rules, pack recipes |
| [app](app) | Native executable, input, presentation and instrumentation; remaining integration debt is documented |
| [games/fabric](games/fabric) | Separate authored movement course and its Lua rules |
| [tests](tests), [scripts](scripts), [docs](docs/DOCS_INDEX.md) | Regression tests, repeatable tooling and versioned evidence |

The code and original game content are not licensed as open source. See
[LICENSE](LICENSE) and [third-party notices](docs/THIRD_PARTY_NOTICES.md).
