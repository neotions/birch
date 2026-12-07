# Birch 0.4.0: The Player Update

0.3 makes the world feel alive. 0.4 is about what it feels like to explore and interact with that world as an entity, not just a camera attached to WASD. 0.5.0 is Dangerous Realm, the first realm built around these foundations. We use 0.3, 0.4, and 0.5 in conversation and keep the full version numbers in release artifacts.

## Scope

- Release priorities: one Laboratory world, health as the first player attribute, and settings that survive a restart.
- Items: pick up, hold, and use an item.
- Attributes: start with health. Register defaults and bounds, and attach attributes only to entities that need them.
- Temporary effects: buffs and debuffs that change values, with explicit duration and expiration.
- Movement and other player improvements: revisit the feel of hills, banks, and transitions between walking, wading, and swimming in the worlds we already have.
- Swimming: buoyancy and vertical controls are a start, not enough on their own. Make it possible to propel and steer the character deliberately at the surface and underwater. Test crossing the pond, turning underwater, surfacing on demand, and climbing out.
- Controller support: analog movement and camera look, core actions (jump, interact, swim, and pause), and picker/menu navigation. Include an invert vertical look setting. Map controller and keyboard/mouse to the same player actions; test a controller-only loop from choosing a world through returning to the menu.

## One entity model

Plants, animals, characters, and items share world identity without needing the same capabilities. A plant can grow without a health bar or a combat level. A player character is an entity with movement and interaction capabilities; the camera follows it. Human input, NPC behavior, and future agent controllers should be able to request actions through the same rules wherever they control the same kind of character. Inspectable levels and conditions should come from the simulation's data, not separate UI labels.

## Experiment: author in Lua, execute in C++

Lua registers content at load time: what attributes exist, their ranges, which entities have them, and what effects an item applies. C++ validates those definitions, holds the authoritative state, and applies effects and expiration on fixed simulation ticks. Health is a gameplay definition for this experiment, not a field every engine entity needs. Don't call into Lua on item use, on expiration, or once per entity per tick for this slice.

This is an experiment, not a permanent boundary. If adding a slightly different second item fits the same definitions, keep the model. If the definitions start turning into a programming language of their own, reconsider where narrowly scoped behavior should execute rather than extending the schema by default.

## First playable test

Pick up a berry and use it to restore some health and briefly increase movement speed. See the health change and active buff in the same state exposed through inspection, feel the speed change, and verify it returns to normal on expiration. Then add a second item through definitions alone as a test of the boundary. Enemy design and Dangerous Realm content are not requirements for 0.4.

## First hazard: running out of breath

Use Birch Pond as the first environmental hazard test. Breath drains when the character's head is submerged, not when wading with their head above water. Show breath while underwater. Surfacing stops drowning damage and restores breath; lost health does not recover just because the character surfaced. If breath runs out underwater, the hazard reduces health through the shared attribute system. Use the simulation's water query, not camera position or the underwater tint. In the playtest, verify safe wading, a short dive, surfacing after taking damage, and health reaching zero on a longer dive. Leave breath duration, damage rate, and what happens at zero health open for tuning.

## New world: The Laboratory

Add one new world in 0.4: The Laboratory. The player spawns inside one enclosed building that looks like an actual lab, not a blank test grid. Keep the first version small. Start with a lane of marked gaps and landing platforms so a player can quickly retry jumps and compare how takeoff and landing feel. Leave room for future mechanic tests without committing to a full test suite or a much bigger map. The Laboratory uses the same player and engine systems as the other worlds; the layout is the test fixture, not a separate movement implementation.

## Local preferences database

Use one SQLite database (`preferences.sqlite3`) per native profile. For development, the existing Play Birch launcher should use a stable, Git-ignored path inside the checkout, outside build output, and resolve it before calling any platform path helper. A distributed build should use Birch's per-user [SDL preferences directory](https://wiki.libsdl.org/SDL3/SDL_GetPrefPath). Keep SQLite behind an app-level `PreferencesStore`; the simulation, renderer, and audio mixer consume validated settings, not SQL. The browser build need not use this backend.

- Load preferences once before the world picker, and share the same in-memory settings across world sessions. Right now most `WorldSettings` values and FOV are initialized in the world session; lift their ownership rather than adding persistence to each world.
- Start with the actual menu controls: FOV, FPS display/cap, render distance and terrain quality, haze, day/night default, and audio levels/mono. Save invert-Y when controller support lands. Store stable setting keys and values, not menu indices or derived values: save the selected FPS cap or Unlimited, and the worker choice (including Auto), not the detected worker count. Route picker changes and direct FOV shortcut changes through the same settings owner as the pause menu. Keep draw distance separate from the terrain-detail preset. Suggested precedence: compiled defaults, then saved preferences, then command-line overrides for the current run only. Scripted runs, captures, and benchmarks should neither read nor write personal preferences by default. Persistence tests should use a disposable test profile.
- Use a small versioned schema and transactional writes on accepted menu changes, coalescing slider edits when needed. No reads or writes in render, simulation, or audio loops. Missing or invalid values fall back individually. If opening, migrating, or saving fails, keep Birch playable, report the failure, and do not silently replace an unreadable database. Reset to Defaults resets preferences only.
- One local profile. No position, inventory, world, or session saves; no accounts, sync, or telemetry. Return to Main Menu still starts a fresh world on re-entry.

## Build order and playable checks

1. **Preferences first.** Change the volume, FOV, and terrain settings. Return to the picker, switch worlds, and restart Birch. The preferences should survive; the world should start fresh. Verify CLI overrides do not get saved and an unavailable preferences file does not block launch.
2. **Laboratory next.** Launch it from the existing picker. Retry a jump without reloading the world, then use a compact basin with a dry exit to test steering, diving, and surfacing. Keep the approved dry movement pace as the comparison point. The same controls and physics run in Peaceful Realm and Mountain Vista.
3. **Player attributes.** Connect health and breath to the shared entity system, then run the basin cases and confirm the same behavior in Birch Pond. A short dive costs no health, staying under after breath is exhausted does, and surfacing stops further damage. Treat breath timing and the zero-health outcome as tuning decisions. Once that loop works, use the berry and one timed effect to validate the Lua/C++ boundary before expanding items or effects.

Controller support remains planned: complete the picker-to-play-to-menu loop on controller and confirm invert-Y survives a restart. Keep combat and Dangerous Realm content out of 0.4.

## 0.4.0 Alpha playtest

- Choose **The Laboratory** in the native picker. The amber jump lane starts ahead of the spawn. Follow the blue floor stripe to the right for the basin and its two stair exits. The two berries sit on the dry floor near the basin approach. R returns you to the realm spawn, with the same session health and items.
- Use WASD or the left stick. Use the mouse or right stick to look. Space or the south face button jumps and swims up. C or the east face button dives. In swimming depth, aim up or down and move forward or back to steer vertically. Daylight, wading, and normal dry pace remain independent of look angle.
- Aim at a berry and use [Interact](NATIVE_WORLD_PLAYTEST.md) to pick it up. Use Q or the right shoulder to consume it. Birchberry gives up to 26 health and 18% faster horizontal movement for 8 simulation seconds. Cloudberry gives up to 12 health.
- Start or Escape opens pause. On the controller, use the D-pad, south face button to confirm, and east face button to go back. Invert Vertical Look affects mouse and controller and is stored with preferences.
- Health starts at 100. The breathing point is 1.60 m above the feet. Ten seconds underwater exhausts breath, followed by 10 health lost per submerged second. Surfacing refills breath and clears damage timing. At zero health you can still move, surface, and use a berry. Recovery and tuning remain open.
- The development launcher stores settings in `.birch-profile/preferences.sqlite3` at the checkout root. Scripted runs keep settings in memory by default. The native `--profile DIRECTORY` option selects a disposable or alternate preferences directory explicitly.

## 0.4.0.1 Alpha hotfix

- Laboratory startup now reserves enough worker memory for the voxel mesh and the packed draw vertices. The new budget applies to Laboratory columns.
- The Windows desktop shortcut opens one Alpha diagnostics console alongside the game. Clean quits close it automatically. On an error, press **C** to copy the output and exit code to your clipboard, or **Q** or **Esc** to close the console. Direct command-line runs retain their usual exit behavior.
- Follow-up fixes can use an optional fourth number after the three-part release version, such as **0.4.0.1 Alpha** and **0.4.0.2 Alpha**.

## Existing world: Mountain Vista

Moved to [0.3.3](RELEASE_0_3_3.md).
