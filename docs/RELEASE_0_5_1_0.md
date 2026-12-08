# Birch 0.5.1.0 Alpha

The standard Windows Release executable and existing world-pack directory are unchanged. Only the Dangerous Realm terrain pack needs a new bake for this update.

## Engine contracts

- Item definitions may opt into a fixed-tick cast. Starting the cast validates the action without consuming resources. Only completion commits the action and publishes the item-use fact. Stowing, losing the item, or dying interrupts it.
- Fixed-step projectiles sweep against streamed terrain and game-provided hit regions. The engine owns motion, lifetime, and the optional moving point light. Unknown or out-of-world terrain ends a projectile rather than allowing imaginary hits. The game owns hit effects. The closest active projectile light uses a dedicated render slot, leaving the held spotlight and world fixtures intact.
- Captured primary clicks can be held to repeat opted-in items at their normal cadence. The wand and sword opt in; potions and torches remain single-press.
- Entity Bar and Cast Bar are renderer-facing, reusable UI components. Health is sampled from authored entity attribute bounds. The world provider can hide the weather/date HUD independently of its atmosphere.
- Windows and macOS native renderers can request 8× MSAA, falling back to 4×, 2×, or Off if needed. Existing presets are not silently changed.

## Demo content

Dangerous Realm keeps its volumetric Perlin shapes, with a mostly linear bridge route through Lilac Court and Cinder Hall. Timber and stone use restrained game-owned texture tiles. Soft cave audio, shaded crystal pools, and harmless drifters punctuate the darkness. The weather/date HUD is off here.

The wand has a fast 22-tick wind-up (about 183 ms), then fires a lit bolt for 9 base damage. The held pose follows the same cast and the hit marker/sound only fires on a confirmed hit. Two hidden reliquaries award two and three pages respectively, once all guards in that room are dead. Objective progress is per visit and uses the same objective state as the map.

## Showcase layout pass

The original rock grammar stays as a silhouette around an open rift. The approach
opens onto a bioluminescent shelf, then branches into the lower Rootwell and
the upper Bell Canopy. Both reconnect to the route between the original relic
chambers. Fungal colonies and proximity-reactive flights are game-authored
entities, with spatial ambience at their habitats.

The hit marker stays, with a lower, warmer contact sound. A separate game-authored
wand release plays at successful primary use, including misses, and stays silent
on a cancelled cast. The shared Cast Bar uses an amber fill and the item action's
name and remaining game time; the wand labels its action Arc Bolt.
