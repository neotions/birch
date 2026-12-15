# Birch

**Birch is a native C++20 engine for living voxel worlds.** Watch a loon dive beneath a pond, take a prop plane over a mountain ridge, or move a block and see collision change with it. Those are all things you can try in Birch Demo, and they exercise the same engine.

![A prop plane banking over a forested valley in Mountain Vista](docs/images/mountain-vista-flight.png)

*Mountain Vista, captured in the native demo.*

## Play the demo

**Have a Windows ZIP?** Extract the whole folder and open `world_playtest.exe`. Keep the assets and world packs beside it. You need 64-bit Windows and a Vulkan-capable graphics driver, but you don't need Python, Visual Studio, or the source tree.

[GitHub Releases](https://github.com/neotions/birch/releases) lists published builds. It may be behind the source or local alpha; a world described here may not be in an older ZIP.

| Start here | Try this |
| --- | --- |
| **Peaceful Realm** | Follow the creek to the pond and watch for the loon. |
| **Mountain Vista** | Take off from the meadow or cross the ravine by zipline. |
| **The Laboratory** | Try terrain edits, lighting, and the mechanics in isolation. |
| **Hazardous Realm** | Explore a dense rainforest at night. Bring a flashlight. |
| **Gullrock Light** | Press **8** for the lighthouse island. **F5** speeds up the storm and day–night cycle. **F12** opens the Graphics Lab. |
| **Rainwatch Bend** | Press **9** in the picker. Watch a shower cross the river, then step back under the timber roof. |
| **Dangerous Realm** | Follow the cave route and fight through the encounters. |

Mini and XTREME Mode give the same engine two very different terrain workloads.

**Dangerous Cavern** is the first standalone RPG built on Birch. Explore Birch Brook and the woods beyond, or bring a torch and test the nighttime encounters. It has a separate executable and preferences, not another picker entry. [Dangerous Cavern 0.0.2](games/dangerous_cavern/README.md) · [Birch 0.5.8.1 release record](docs/RELEASE_0_5_8_1.md).

**Controls:** WASD and mouse to move and look, Space to jump, F to interact, M for map, B for bag, Esc to pause. In Mountain Vista, press F to board the plane, hold W for takeoff, steer with the mouse, and roll with A/D. [Full controls and tracing](docs/NATIVE_WORLD_PLAYTEST.md).

## How Birch works

The game decides what's in a world and what it means. The engine makes it work: a game defines what a berry cures or how a plane handles; Birch validates item use, applies effects, and runs movement and collision. Plants, animals, items, and players have entity identities even when the renderer draws them in batches.

```mermaid
flowchart LR
    Game["Game: worlds, rules, tuning"] --> Engine["Birch: reusable systems"]
    Input["Player input"] --> Engine
    Engine --> State["Live world and entity state"]
    State --> View["Rendering, audio, and UI"]
```

[Engine architecture](docs/ARCHITECTURE.md) follows a frame and shows how terrain moves from a world pack into the running game.

## Build from source on Windows

Install Python 3.12+ and Visual Studio 2022 or Build Tools with **Desktop development with C++** and a Windows SDK. From the repository root:

```powershell
py -3 scripts/bootstrap.py
py -3 scripts/native_env.py -- cmake --preset windows-release
py -3 scripts/native_env.py -- cmake --build --preset windows-release --target world_playtest
py -3 scripts/native_env.py -- cmake --build --preset windows-release --target birch_world_packs
py -3 scripts/run.py --world
```

The executable is `build/windows-release/Release/world_playtest.exe`. Bake packs on the first build and after changes to authored pack data; they don't need to be rebuilt for every code edit. [Development and tests](docs/DEVELOPMENT.md) · [Packaging](docs/PACKAGING.md) · [Platform verification](docs/CROSS_PLATFORM.md).

## Project status

Birch is in alpha, with Windows as the primary play target. Multiplayer is not shipped. The [WebAssembly experiment](docs/WEB_WORLD.md) is a separate target, not the current native demo in a browser. **Fabric: The Tideline** is a separate timed movement course in the repository, with YAML content and Lua rules.

- [Project direction](docs/PROJECT_DIRECTION.md): what Birch is trying to prove and what's next.
- [Architecture](docs/ARCHITECTURE.md): engine contracts, data flow, and ownership.
- [Release and evidence index](docs/DOCS_INDEX.md): tested builds, benchmarks, and research.
- [Source](engine/include/birch): engine interfaces; [Birch Demo](games/birch_demo): worlds and rules.

[License](LICENSE) · [Third-party notices](docs/THIRD_PARTY_NOTICES.md). The original code and game content are not licensed as open source.
