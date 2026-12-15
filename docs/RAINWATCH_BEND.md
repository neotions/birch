# Rainwatch Bend

**Solo world for Birch Demo 0.7.0** · 14 December 2026

Choose **9** in the world picker or run `world_playtest.exe --rainwatch-bend`. The [weather research](BIRCH_WEATHER_RESEARCH.md) informed the four-minute cycle. The design and acceptance targets below accompany the [native implementation](../games/birch_demo/rainwatch_bend.cpp).

## The first four minutes

You arrive on a timber deck above a bend in a rainforest river. The afternoon sun hangs just above the far trees. A few familiar stepped clouds drift across it. The opposite bank fades behind a grey curtain. A band of ripples works its way across the water. The first drops reach the handrail a full minute after the rain touched the far shore.

Walk twelve metres back under the open-sided roof. The drops stop at the eaves. You can still see rain on the steps and hear it striking the boards overhead. As the shower grows louder, the palms on the opposite shore come back into view.

**The first view is the demo.** Someone who never moves should see the whole passage. Someone who walks can get ahead of the rain, meet it on the water, or hear it pass over a roof. No quest, instructions, fail state or weather control panel is needed.

| Fair afternoon at entry | Same deck at 120 s |
| --- | --- |
| ![Sun above the river viewed through the gap in the timber railing](images/rainwatch/bend-sun.png) | ![The rain has crossed the oxbow and reached the lookout](images/rainwatch/bend-shower.png) |
| **Jetty at 90 s** | **Under the roof at 120 s** |
| ![Drops over the edge of the landing](images/rainwatch/bend-jetty.png) | ![Dry boards inside the shelter, with rain beyond the eaves](images/rainwatch/bend-shelter.png) |

These Windows Vulkan captures show the packed world on Current before the crosswind adjustment. Use `--rainwatch-bend --frames 15 --weather-second 120 --still --capture storm.bmp --audio-off` for the rainy deck. The earlier [fair](images/rainwatch/fair.png) and [overcast](images/rainwatch/bank.png) sky studies remain available.

## A walk with four places to stop

Borrow the [original Mountain Vista](RELEASE_0_3_3.md#mountain-vista) idea of a deck that immediately explains the landscape. Borrow [Hazardous Realm's](../games/birch_demo/hazardous_realm.cpp) clay path, layered foliage, broad roots, bamboo and palms along still water. Open the middle of the forest to the sky. Let the upper canopy frame the edges, with warm wood against deep green and a pale strip of clay visible in the rain.

Start with **1,024 × 1,024 cells** horizontally, 192 cells high. At one third of a metre per cell this is about 341 m square, 64 m high and 16 × 16 streaming columns. Use local metres, with east along +X and south along +Z. Elevations are walking surfaces. Coordinates are layout targets for a first blockout.

| Place | X, Z · elevation | What to build and what it proves |
| --- | --- | --- |
| Lookout and rain shelter | 252, 165 · 30 m | Face west, level, across the water. Leave the view open from the outer rail. Put an 8 × 6 m pitched timber roof at 264, 165, behind the eye. One step across the drip line should make the shelter test obvious. |
| Bamboo Gap | 222, 108 · 21 m | The north trail winds between two stands of bamboo. Frame a second glimpse of the western shore. Keep clear air overhead in the middle of the gap. |
| Oxbow Landing | 192, 165 · 12 m | A low jetty ends over a still pool at 10 m elevation. Look west across 120 m of water to the palm bank at X = 72. Keep ripples visible beside the jetty. |
| Creek Crossing | 216, 222 · 15 m | A plank bridge and a short climb through ferns lead back to the roof. Keep the brook audible after the rain, so the clearing has its own sound. |

![Proposed central trail around the oxbow, including the westward sightline from spawn](images/rainwatch/bend.svg)

The dashed line across the water marks the view from the lookout. Keep that western silhouette legible in the exterior terrain view even when fine foliage is outside the streaming radius. Use the following centreline for the first walk, rounding bends and grading the path in single-cell steps. Keep the tread about 3 m wide with a way out of the water on both sides.

- **Outward** — (252,165) → (248,136) → (232,124) → (222,108) → (204,122) → (207,152) → (192,165).
- **Return** — (209,178) → (202,201) → (216,222) → (239,211) → (257,192) → (264,165) → (252,165).

The horizontal polyline is 303 m. At the [tested level walking speed](../tests/world_boundary_regression.cpp) of 5.6 m/s, the landing is about 25 seconds away and the whole walk about 54 seconds. These are estimates before slopes, turns and stops. Try leaving when the far bank disappears at 40 seconds, waiting for the rain at the jetty, then taking the south trail back to shelter. Nothing checks the player's route.

## The weather cue sheet

Use a fixed **16:45 solar angle** for this world so the westward view keeps its warm backlight. Use four minutes of *active simulation* for one repeatable passage. The sky changes smoothly throughout. A player returning to the picker can start it again. Pause freezes it. Respawning at the deck keeps the current weather.

**Watch the cloud just right of the sun.** It moves left across the lookout view in the first five seconds. The [Rainwatch profile](../games/birch_demo/rainwatch_bend.hpp) moves clouds 9.6 m/s north and 2.8 m/s east while the rain front travels 3 m/s east. Cloud tiles fade out at 3,200 m independently of terrain distance. The sky keeps moving across the four-minute repeat.

| Active time | What the player can observe |
| --- | --- |
| 0–12 s | Familiar fair sky, gentle drift, insects and creek. Clean reference view at entry. |
| 12–40 s | High ribbons drift across the light. Broader grey banks build. The sun softens and the water loses its blue reflection. |
| 40–80 s | Rain reaches the west palms, then crosses the oxbow. The air and water beyond the moving edge change while the deck stays dry. |
| 80–100 s | Rain arrives at the jetty. The player on the deck sees twenty seconds of wet landing and dry boards. |
| 100–156 s | The rain reaches the lookout. The roof offers shelter within a few steps. The far bank reappears first. By 136 s the landing is dry again. |
| 156–205 s | Nearby rain ends. Mist lifts and light returns to the water. Let the forest bed come back gradually. |
| 205–240 s | Quiet fair weather. Continue cloud motion through the repeat with no snap or reseeding. |

For a first test, move the leading edge east at **3 m/s** from X = −48 m at entry. At any X, onset is `(X + 48) / 3` seconds. Ramp up over 8 seconds, hold 36 seconds and fade over 12. The band is 168 m wide. Roof, drops, ripples and audio all sample this same passage at their own positions. This is a compressed showpiece, with no claim to forecast real weather.

**Why a moving band matters here.** A switch from dry to rainy everywhere would lose the moment when the jetty is wet and the lookout is dry. A single Birch cloud tile is also wider than this entire world. Use broad changes in the sky above the valley and a finer continuous rain field on the ground.

## Acceptance targets

1. **Walk the dry world.** Add a complete packed world in the native picker, working shortcut **9** and proposed flag `--rainwatch-bend`. Check the view at Standard quality before detailing the forest. Test both directions, real stairs, roof collision, shore exits and the western silhouette. Keep the normal movement, pause, settings, diagnostics and return controls. Hide the bag, action bar and map for this short walk. Keep the player's preferences intact.
2. **Move the sky.** Add an opt-in native weather sample and drive the current clouds and atmosphere from it. Verify the first view against the fair reference, then watch the whole cycle from a stationary camera. At this stage the clouds must move, the sun must soften and the water must follow the sky. Leave all other worlds on their current path.
3. **Make the front readable.** Add distant rain over the water, near drops, rings at exposed water contacts, and a rain loop. At 90 seconds show rain at the landing and none at the deck. At 120 seconds show wet air outside and dry air under the roof in the same frame. At 140 seconds show the landing clear while the deck is still wet. Test sound muted as well as enabled. The visual sequence must stand on its own.
4. **Prove the walk.** Record a full fixed-view cycle and a walking pass through all four places, including a turn back under the roof. Repeat across the four-minute seam. Check the packed build and switch to Hazardous Realm and Mountain Vista and back. Require clean audio teardown, unchanged lighting and stationary legacy clouds in the other worlds. Use the [performance and regression gates](BIRCH_WEATHER_RESEARCH.md#acceptance-gates) before adding detail.

**Keep the first release small.** No multiplayer or protocol work, saves, combat, pickups, status effects, vehicles, weather penalties or objectives. Defer thunder, lightning, snow, persistent puddles, simulated flooding, bending trees and simulated cloud interiors. If the scene is expensive, thin distant streaks and ripple density first. Preserve the moving edge, the clouds and the shelter contrast.
