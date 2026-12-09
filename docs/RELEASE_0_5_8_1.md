# Birch 0.5.8.1 and Dangerous Cavern 0.0.2

**Verified local Windows alpha.** Birch Demo and Dangerous Cavern remain separate executables in the same monorepo. This record does not indicate a public tag, a published archive, or Linux/macOS verification.

| Component | What changed |
| --- | --- |
| Birch engine | Session clock changes are separate from simulation ticks. Games can despawn their own actors without recording a kill, listen for confirmed hits, and show the reusable XP bar from the player entity's optional experience attribute. |
| Native console | Press the backtick/tilde key to open. `time set day` jumps to 08:00 and `time set night` jumps to 22:00. The clock keeps running when play resumes. The commands do not reset inventory, experience, or the world. Worlds with authored fixed time reject clock changes. |
| Birch Demo | Peaceful Realm has visible current flecks in Crossroads Creek. They follow the flow, accelerate down drops, and fade where it joins the still pond. The day/night cycle defaults on and remains a setting. Tideglass Atoll is an experimental picker world, not a separate shipped game. |
| Dangerous Cavern | Birch Brook's crossings connect to solid land and water meets the banks. The low valley has more relief; the cave is higher, hidden off the trail. Bring a torch into the woods after dark. Night Shades and a highwayman appear from 19:00 to 06:00. Time commands update their presence immediately. |
| Cavern progression | 1 XP per point of applied damage to a Cavern enemy, not attempted damage. The bar sits directly below the action bar. Level 2 starts at 83 XP; there is no third-level threshold yet. XP is session state, not yet a character save. |

The engine owns entity state, time, despawn validation, the hit fact, and the UI component. Cavern owns the spawn schedule, darkness, enemy placement and XP rules. The console lives in the shared native host.

## Windows verification

Built the native executables and tested the canonical Release pack. The tests cover dawn/dusk and console-driven spawn transitions, stale actor handles, starter-torch pickup and light, real wand damage granting XP, walkable crossings, and the continuous walk from town through the cave. Native captures verified the creek animation and both console lighting transitions; the standalone executable opened successfully.

```powershell
ctest --test-dir build/windows-release -C Release -R '^(WorldMenu\.|DangerousCavern\.)' --output-on-failure
```

- Birch Demo: `build/windows-release/Release/world_playtest.exe`
- Dangerous Cavern: `build/windows-release/Release/dangerous_cavern.exe`

See the [Cavern game guide](../games/dangerous_cavern/README.md), [native controls](NATIVE_WORLD_PLAYTEST.md), and [engine contracts](ARCHITECTURE.md).
