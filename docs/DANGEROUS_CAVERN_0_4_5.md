# Dangerous Cavern 0.4.5

## The Swallow

Birch 0.6.5 and Dangerous Cavern 0.4.5 combine the work planned for 0.4.4 with the new approach to Knockwater. There is one client and host update.

![The Swallow, original art direction](images/knockwater-cave/swallow.png)

The last public trail still leads to the lookout. Search past the ridge for the longer climbing spur. A white trunk caught between two granite outcrops foreshadows the uprooted birch at the entrance. A stepped feeder spills into a pool. Follow the gravel shelf beside the water and under the rising lip of rock. The unmarked entrance, dungeon transition and route back to the village remain available in both modes.

The original picture appears on the title and arrival screens. The trail uses solid terrain, liquid cells, trees and finer drawn details for the orange jewelweed, woven trap, roots and branches. The packed rock retains its normal material beneath the overhang. Sixteen measurements of the authored roof control the daylight falloff. This is a static skylight approximation. It cannot follow arbitrary edits or cast moving tree shadows.

## Playing this build

- Press **B** for the bag. Inspect a stack, equip gear, drink a potion or toggle the shield with **G**. Drag an item onto the bar, press a number, or use X and the direction controls to move it. Occupied positions swap. Selection stays with the item.
- Use **F** at a potion display to browse the two prices before buying. Talk to Nell separately for High Water. The host rechecks the display, capacity and balance at purchase.
- Press **J** to see discovered objectives. Select an active entry to track a short reminder. The map stays free of quest pins.
- Press **V** in the pause menu to toggle the right-hand equipment description. The choice is saved locally.
- Listen for two new overnight themes. Look for changes in the residents' routes, wildlife retreating or resting and inverted growth near the Upfall.

## Engine and game API review

| Birch capability | Dangerous Cavern use | Limit |
| --- | --- | --- |
| Renderer backdrop and ChoiceForm | Original title art, loading stages and class portraits | Aspect-fill crops the outer edges on some displays |
| Terrain layers and packed section decoration | Low-opacity grain on stone, plants and wood, scattered grass from the meadow technique | Far terrain keeps its palette. Grass has no collision |
| LightingVolume roof profile | One shared daylight transition across the entrance, water and figures | One static roof along +X, configurable depth. Existing worlds use the enclosed mode |
| Scene clock, resident tracks and observer distance | Evening routes, changing greetings, night bats and wildlife reactions | Bounded local tracks, no off-screen pathfinding |
| ObjectiveStore and ActionBar | Journal state and a per-character permutation of ten positions | Tracking lasts for the current play session |
| SaveSlot and private campaign snapshots | Slot order stored with solo rewards and in authenticated DCP3 account records | Older profiles start with the original layout. World packs are Brook 12 and Knockwater 6 |

### Reproduction

Use the canonical Windows Release executable with `--capture-menu title|class|loading|bag|journal|shop --capture FILE.bmp` for isolated UI fixtures. For the playable terrain choose a view with `--frames 180 --cavern-preview mouth --capture FILE.bmp --trace FILE.csv`. Repeat with `bend` and `bank` along the approach. The packaged artwork must match the PNG above byte for byte. Check the traversable lane and the full trip with `dangerous_cavern_tests.exe --gtest_filter=*PackedCaveApproach*:*PackWalks*`.

## Windows verification, 12 December 2026

Release build on the existing checkout. The game suite passed all 81 tests. Three CTest selections passed 65 engine, input, audio and Fabric checks, five rendering and presentation checks, and six campaign and Fishery checks. A further two-client regression confirmed a bar swap is private and rejects unowned gear, absent potions and remote shop purchases. Both Go suites passed, including a separate account test with the native executable and temporary profiles.

For the outdoor comparison, launch each extracted version with 1,040 frames and a CSV trace, then compare the last 600 ready frames. These are offscreen frame intervals in milliseconds on one Windows machine. The entrance changed camera and terrain, so its measurement is for orientation only.

| View | 0.4.3 median | 0.4.5 median | 0.4.3 p95 | 0.4.5 p95 |
| --- | ---: | ---: | ---: | ---: |
| Town | 0.977 | 1.021 | 1.012 | 1.055 |
| Woods | 0.852 | 0.882 | 0.883 | 0.916 |
| Woods at night | 0.771 | 0.796 | 0.821 | 0.835 |
| Mouth | 0.980 | 0.856 | 1.012 | 0.884 |

The ZIP was extracted outside the build directory. All eight menu captures and four world starts succeeded. The package check verified the pinned public configuration, title artwork, checksum and exclusion of private profiles and host binaries. Live status after the upgrade was online with five available slots. Manual checks still needed include a human walk and listening pass, a remote friend's Discord sign-in and macOS Metal rendering. The Windows traces do not measure GPU execution time independently.

## Workshop backlog

The original skilling and cutscene notes remain design topics. Neither ships in this build.


### Skilling

Introduce skilling. Decide the first skills, progression and their relationship to the economy in the next workshop.

### In-engine cutscenes

Give Birch a reusable cutscene API. The game stages its existing world and characters from a different camera angle, with the familiar feel of RuneScape's in-engine scenes.

- Start with the Hollow Hart. Try a low shot over the Tarn following ripples up to the antlers. Return control before the first attack.
- Consider a second story moment and a short introduction when a character starts.
- Birch should own camera tracks, timing, skipping and reliable restoration of player controls. DC should own the shots, triggers, pacing and multiplayer rules.
