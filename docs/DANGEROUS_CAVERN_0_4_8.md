# Dangerous Cavern 0.4.8 · Between Two Flecks

Built against Birch **0.6.8**. The previous Windows playtest was [0.4.7, build 2693993](DANGEROUS_CAVERN_0_4_7.md). See the [deployment record](DANGEROUS_CAVERNS_DEPLOYMENT.md) for the live version.

## What changed on December 13

The new quest starts under the inverted birches in **Hanging Wood**, before the Hart. Follow a falling leaf in the wrong direction. A short iron rail turns up in three places. Look along the path, on the Upfall bank and beside the wheelhouse in Birch Brook. See the [lore thread](../games/dangerous_cavern/LORE_THREAD.md) for the working title **Strange Dimension** and the ending. No new opening quest or portal crossing ships here.

**Strange Matter** is a guaranteed, permanent personal Hart drop, granted even to downed entrants. The separate Dungeon Test character starts with it. The Bag holds it and the Orb of Returning independently of normal inventory capacity. Each has its own 20-minute clock. Only a successful arrival spends the charge. Combat interrupts the one-second gather. Strange Matter faces the player toward the Upfall without opening a gate or starting another hunt. A personal route back to the bell is available even after the shared dungeon resets.

Existing solo Hart wins migrate on load. An Ice Wand can also come from a chest, so it cannot establish a multiplayer win on an old profile. Existing multiplayer characters earn Strange Matter on their next Hart win. Private account records now write DCP6. Deploy the matching native host, account service and client together. Preserve the previous saves with the previous binaries for rollback.

The **native** client uses a second, higher-resolution coverage atlas for large title text, class-colored cards, separate Stats and Objectives, and grouped pause settings. The supported MSAA choices come from the color and depth formats together. The current SDL backend reaches 8×. Walking motion defaults to 10 mm at full stride, with Subtle and Off available.

[Open the interactive UI study](DANGEROUS_CAVERN_0_4_8_UI.html) · [Current deployment](DANGEROUS_CAVERNS_DEPLOYMENT.md) · [Knockwater design study](DANGEROUS_CAVERN_KNOCKWATER_CAVE.html)

**Try the study in a browser.** Choose a class, inspect the Bag, then press **Return home**. Check Stats for the timer. Under Pause, try Interface & motion. Reload to reset the example. The study uses sample values, projected item models and existing artwork. The arrival illustration stands in for a future in-engine shot.

The local browser checks exercised all three choices, item selection, Stats, six settings pages, reduced motion, the Orb timer and reset at 390 × 844, 800 × 900, 1024 × 768, 1280 × 720, 1490 × 1261, 1920 × 1080 and 2560 × 1369. Class cards, the Bag, Stats and grouped menus also have independent native implementations. Full playthroughs and controller checks remain open.

The interactive study below is a design reference. The native menu uses the existing fallen-birch artwork. The new rail shots stay at the player's own eye. Ordinary conversations and purchases keep the normal camera.

## Windows captures

These are frames from the 0.4.8 Release executable. The menu captures use example character data. The cave shots load the packed world and the level 5 test kit.

| Hanging Wood | The Upfall |
| --- | --- |
| [![A golden leaf above the iron rail](images/dc-0-4-8/game-iron-rail.png)](images/dc-0-4-8/game-iron-rail.png) | [![Strange Matter arrival looking up at the portal](images/dc-0-4-8/game-matter.png)](images/dc-0-4-8/game-matter.png) |

[Class selection](images/dc-0-4-8/ui-class.png) · [Strange Matter in the Bag](images/dc-0-4-8/ui-bag.png) · [Stats](images/dc-0-4-8/ui-stats.png)

## Original scope

See the [0.4.8 verification checklist](DANGEROUS_CAVERN_0_4_8_CHECKLIST.md) for the shipped gaps and the [local 0.4.8.1 dialogue and Objectives captures](DANGEROUS_CAVERN_0_4_8_CHECKLIST.md#local-0481-conversations-and-objectives). The list below records intended features.

- Start **Dungeon Test** at level **5** with E ready on a separate test character. Anyone can launch it. Leave ordinary characters, saves and unlocks untouched.
- Give the private **Magic Wand** a few shifting magical colors. Remove the rainbow cycle.
- Correct held item depth across the equipment set. Make wand tips glow while keeping Wandlight close to the hand.
- Rename the starter bow **Shortbow**. Give the **Longbow** a longer draw, faster arrows and stronger hits.
- Replace the Longsword with a **Scimitar**. Hold attack for repeated sweeping slashes.
- Call the Mage resource **Flux** throughout. Render the in-game bar in purple, including the solo and multiplayer HUD. Keep the same resource ID, maximum, regeneration and costs.
- Use **Flux Stun** for Mage R and **Special Attack** for Warrior R throughout the interface. Preserve both abilities’ effects, costs and cooldowns.
- Call Ranger E **Impact Bomb** everywhere it appears. Keep its immediate burst on contact.
- Keep the translucent cards and their number styling. Move Health and the class resource together above the hotbar in play.
- Replace Mage E’s pulsing totem with a single **Flux Bomb** burst. Show a bolt-like orb on the ground inside a circle. The single burst applies 40 damage after 0.3 seconds.
- Give **everyone** an **Orb of Returning**. Home teleport once every **20 minutes**, only outside combat. Build the glow into a distinctive transition.
- Overhaul typography, styling, menus, Bag, prompts and interactions. Add a **Stats** panel and three plain class cards shown together, each with its voxel starter weapon floating above the card.
- Use skippable cinematic shots only for major quest moments. The iron rail shot turns in place.
- Group settings, report supported anti-aliasing and add walking motion controls. 16× MSAA is unavailable with the current backend.
- Improve the cave journal, hints, and physical cues and add **Between Two Flecks**. Defer changes to the opening.
- Add **Strange Matter** in Dungeon Test and on every Hart victory. Preserve existing cooldowns across repeat drops.
- Make normal walking bob perceptible without making it tiresome.

## Release verification

Windows x64 Release ran 295 CTest entries in 227.50 seconds. **294 passed, one skipped, zero failed.** These included the packed motor route through Knockwater, all rail interaction rays, each class at level 5, same-world and cross-world travel, returning multiplayer characters, networking, menus, hit queries, movement, audio, nine GPU entries and Fabric. The optional prebuilt private HUD atlas was absent. The Windows font test ran successfully. A separate Vulkan held-item check found three order-dependent samples within tolerance.

Both Go services passed their tests and `go vet`. Temporary accounts exercised profile migration and a native host restart with Strange Matter, the two discoveries and separate cooldowns. The extracted Windows client rendered Birch Brook and Hanging Wood and identified the older 0.4.7 server as a mismatch.

Still open for hands-on verification are a full human playthrough, a physical controller, a remote Discord sign-in, Metal and a dedicated Linux host run.

## How to check travel

1. Start **Dungeon Test**. Press **B** and select **Strange Matter**. The arrival should face the water above the dry ledge. The hunt stays uncleared. A player who hasn't won the hunt can still take the passage back from the Upfall.
2. Return with the **Orb of Returning**, then walk to the cave mouth. Entering on foot should begin at the Swallow. Both items should show the time left on their own charges.
3. On a regular character, touch the iron in Hanging Wood before the fight. Visit the bank after the Hart falls, then listen at the wheelhouse. Examining iron leaves the travel timers alone.

The packed solo regression loads both worlds, uses the two travel destinations, transfers the player out, then reuses the suspended cave. The network regression starts a return mid-jump, keeps sending controls, and checks that the player lands during the gather and faces the arrival direction. The native account restart test uses temporary profiles. Live characters are never the test fixtures.

Run the focused checks in a built Windows checkout with

```powershell
& .tools/python/cmake/data/bin/ctest.exe --test-dir build/windows-release -C Release --output-on-failure -R 'StrangeMatter|PackedSites|DungeonTest|cavern_campaign_network'
```

## Design notes

The following notes preserve earlier proposals and tuning ideas. The release summary above and the [player guide](../games/dangerous_cavern/README.md) describe the implemented behavior.

## Deferred opening concept · The ninth knock

**Proposed opening.** Build a little wheel repair deck off the existing landing, tucked between the lower fishing platforms and the Hearth steps. Give it a low underside reachable from the bank, a high walk back to the kitchen, peg holes in the rail and a wet line on the beams. From the deck a player should see the wheel, the warm door above it and the water disappearing uphill. Preserve the immediate route out of town. This is a small place worth returning to.

| Beat | What the player does | What makes it stick |
| --- | --- | --- |
| Arrival | The existing Birch Brook shot ends facing the landing. A loose paddle knocks. Iona is already trying to find the bad one. | Match the last shot to the first playable view. The sound comes from the deck. No forced conversation. |
| First favor | Talk to Iona or walk straight to the wheel. Use the brake lever beside a chalk tally of the paddles. | Eight knocks slow to a stop. A ninth answers from upstream. The water in a hanging tin cup ripples. Show the ripple and caption the answer so sound is optional. |
| First choice | Tell Iona what happened. Follow the lamp up to Mara for food, ask Eamon for trail supplies, or head upriver. | The journal records the sound. Iona ties a strip of yellow cloth to the upstream railing. It points toward the river walk without a map pin. |
| First return | Arrive by foot or Orb at the sheltered edge of the landing. | Iona has the offending paddle on a trestle. It was sound all along. Later she recognizes a mark on Ned’s tackle. |

**First lines to try**, kept short enough to deliver while looking at the wheel.

> **Iona**  “Put your hand on that lever. Count with me.”
>
> **Iona**, after the wheel stops  “Eight paddles. You heard nine too.”
>
> **Mara**, at the kitchen door  “She’s had that wheel apart twice. Take her a bowl before she starts again.”
>
> **Ned**, if you heard it  “That knock carried all the way to the wheel?”

Use the [residents and their evening routes](../games/dangerous_cavern/world.cpp). Give each one a job you can interrupt, a relationship, and a line that changes after a deed. Alden has already replaced the paddle. Elin leaves one lamp lit for the person still out. At night a player can find the chalk and work the lever even when Iona has moved. Let Pixel and Echo keep their own business. Give characters familiar ways of addressing each other before adding more names.

Resolve the two similar **Birch Hearth** labels in the [landing](../games/dangerous_cavern/brook_landing.inc) and the [older village](../games/dangerous_cavern/world.cpp). A first-time player should be able to ask for Mara's kitchen or Eamon's supplies and actually find the right door. Keep Nell's High Water separate. Preserve an existing character’s arrival, saved location and quest progress. Offer the favor to returning players without replaying the opening.

**Multiplayer.** Personal discovery and dialogue. A shared wheel can stop briefly for everyone nearby. A second player can witness the answer, revisit it later or walk away. The lever cannot grant another player's quest credit, strand the wheel or become a gate to the cave. Test two players arriving out of order.

## Class, items and travel

### Equipment in hand

![Scimitar in the Swallow](images/dc-0-4-8/scimitar.png)

The Scimitar keeps the old blade's permanent unlock, damage and reach. The Bag shows its broad silver face and the notch behind the tip. In hand you look down the dark spine with the edge facing forward. Tap for one overhand slash or hold to repeat every 450 ms. The grip rises above eye level on the right. The blade cuts steeply down through the reticle on the hit tick and recovers low on the left. At contact the sweep covers 60°. It can catch several enemies but only once each. A wall blocks the covered part of the swing. A shell under the crosshair takes priority over an exposed limb on the same creature.

[Watch a slash loop](images/dc-0-4-8/scimitar.gif) · [Compare timing and damage](../games/dangerous_cavern/CLASS_COMBAT.md)

The Shortbow draws in 400 ms. The Longbow takes 600 ms and sends a 27-damage arrow downrange at 28.5 m/s. Both use the same trajectory settings for the aim preview and the shot. Bullseye keeps the draw time of the equipped bow.

[Ember Wand at rest](images/dc-0-4-8/ember-idle.png) · [Wandlight on at the same spot](images/dc-0-4-8/ember-light.png)

The bright crystal and its halo are independent of the light on the ground. The 3.5 m pool follows the wand tip. A torch still lights 12 m. The held models now use per-pixel depth so a grip cannot paint through a nearer guard when the weapon turns. The GPU check reverses the order of solid triangles and compares the resulting frames.

[Equipment before the depth fix](images/dc-0-4-8/held-items-before.png) · [Revised equipment](images/dc-0-4-8/held-items.png)

**Reproduce the visual check.** From the checkout root after a Windows Release build, run the commands below. The sheet uses the real held models. The loop samples the primary attack every two simulation ticks. The three game captures share a camera in the Swallow.

```powershell
$release = "build/windows-release/Release"
$out = New-Item -ItemType Directory -Force -Path "artifacts/dc048-items/review"
& "$release/render_tests.exe" engine/shaders $out.FullName --held-items
foreach ($shot in "scimitar", "ember-idle", "ember-light") {
    & "$release/dangerous_cavern.exe" --audio-off --frames 116 --cavern-preview $shot --capture "$($out.FullName)/$shot.bmp"
}
```

**Multiplayer compatibility.** Held input uses the V4 movement payload. The existing frame size stays at 12 bytes. Use the matching 0.4.8 client and host. The previous 0.4.7 pair used V3.

**Windows verification, December 13.** The initial equipment pass cleared 242 selected CTest entries across gameplay, engine, GPU and campaign runs. The network suite includes a press before slot confirmation, release, lost input, slot changes and a two-client Knockwater trip. The account restart case ran separately under Go's `TestPackagedNativeAccountDrainAndRestart` and passed with temporary profiles.

After the silver Scimitar and grip revision, four Vulkan tests, nine gameplay and Bag tests and two focused campaign tests passed. The render checks cover the resting edge direction, raised grip, downward motion at contact and low return. They also compare the blade’s direction of travel across the hit tick with the direction of its cutting edge. Reordering the solid triangles changed three of 442,368 sampled pixels above the comparison tolerance. Manual controller play, Metal and a public-server session remain untested.

### Dungeon Test

- [x] Use the [level curve](../games/dangerous_cavern/progression.hpp) at the [equipment unlock level](../games/dangerous_cavern/class_equipment_specs.hpp), currently **1,222 XP**. The separate test character starts at that value once, without a sequence of level-ups.
- [ ] Enter with the selected class, correct full level-5 health, class resource, normal test equipment, shield and E usable immediately. Do not announce four fictitious level-ups. Verify all three classes through the actual title button, including from a machine with no save. Compare normal saves before and after.

### Magic Wand and Flux Bomb

| | Magic Wand | Flux Bomb |
| --- | --- | --- |
| Identity | Keep the [private Magic Wand ID and name](../games/dangerous_cavern/dungeon_items.hpp). A luminous, irregular crystal set into one collar. | Mage’s E. Retain hold to preview, release to throw, quick tap and cancel. Use Flux Stun for R. |
| Light | A steady pearl core. A deep violet edge drifts toward glacier blue, with a brief white flare on impact. Match grip, bolt, trail, impact and observer view. No stacked color bands or hue wheel. | Borrow the wand bolt's bright center and violet spill. On contact, a low orb draws a fine ring that follows the floor. Pull the ring tight once, burst outward in small bright fragments and go dark. No post or lingering pulses. |
| Rules | Owner-only, verified by the server. Teleport on safe impact, no damage. Keep it separate from the ordinary Wand, Ice Wand and the public home Orb. | Try **40 magic damage once**, **3 m** radius, **16 s** cooldown and the current **15 m** throw. That preserves the old five × eight maximum, but instant damage is stronger. Compare with Impact Bomb in a moving group before locking numbers. |

- [ ] Resolve a valid impact against the same surface the preview indicates. On a wall or target, choose a supported nearby point on the accessible side. Never project through a floor or wall. Show a brief anticipation beat before the single damage event. Respect cover and count each exposed enemy once, including multi-part creatures. No retroactive damage for walking into the fading particles.
- [ ] Review class selection, Bag, stats, bindings, HUD, sounds, captions, preview names, replicated effects and docs. Test a miss, interrupted throw, duplicate packet, co-op spectator and simultaneous casts. No additional reward or damage from playing the effect twice.

### Orb of Returning

Both items are permanent personal [Bag](../games/dangerous_cavern/field_bag.hpp) actions. The Orb shows a turquoise core in two brass arcs. Strange Matter has five shards, a suspended lake and inverted trees. Both leave the ten saved quickbar bindings alone. The following animation ideas and quickbar binding remain design notes.

1. **Check.** Use the same validated request through Bag or bar. Show the destination, time left and any reason for refusal. Block in combat, while dead, mounted or already travelling. Define combat from actual hostile engagement and recent hits or attacks, including an active locked encounter. Avoid permanently blocking a whole party because a distant player is fighting.
2. **Gather.** For about a second the brass turns inward. Little squares of light rise from the player's feet and the core brightens until the hand casts a shadow. A teammate sees the local effect. The owner hears the wheel slow. Cancel if combat starts before the move. An unsuccessful return costs nothing.
3. **Hide the handoff.** Cut on the brightest beat to the same round shape in the hub of the Brook wheel. Use a short fade if the shot is unsafe or reduced motion is on. Hold a quiet travel screen if streaming takes longer. Never fly the camera between worlds or show unloaded ground.
4. **Arrive.** Resolve a free, supported spot by the landing, with a safe alternate for simultaneous returns. Commit the move, new saved location and **20-minute** deadline together. Restore control facing the steps. Skipping the shot cannot skip validation, pay twice or leave movement disabled.

Proposed clock is real elapsed time, including time offline, like Fisher’s Supper. The host owns multiplayer time. Store the deadline per character in solo and the private account profile. Migrate old records as ready. Reconnect, restart, death, hotbar edits and the hunt bell must never refresh a spent Orb. Test a full Bag, arrival under load, stale destination, interrupted save, repeated use on the last second and five simultaneous arrivals. Confirm the whole remaining party can continue its hunt.

## Interface direction

Keep the game's existing branding unchanged. Remove the study's added crest and wordmark. Use one readable sans-serif family throughout, including “Choose your class”. Keep navigation neutral. Tint each card border to match its class. Use green for Ranger, purple for Mage and orange for Warrior. Increase the selected border’s contrast and keep a checkmark so color is never the only cue. Reserve gold for the primary action, such as **Choose Mage**.

Give class selection its own quiet, abstract background inspired by the [Upfall](images/knockwater-cave/upfall.png). Break the violet and blue light into short reflections in deep shadow. Let the pattern drift slowly under a fine moving grain. Leave the portal itself unseen. Keep both layers behind the plain cards and stop both when reduced motion is enabled. Retain the fallen birch on the title screen. Keep text legible against daylight, torchlight and spell flashes. Check wrapping, input prompts and stable number widths at every scale.

### Pick a class

Render three equal-width choices in the existing order. Center each **voxel starter weapon** over its own card, leaving a visible gap between the model and the top edge. Keep the card faces plain and free of patterns. Light the selected model and use a separate confirm action. A static pose should read clearly at a glance. Supply keyboard, mouse and controller focus, including a back action that never creates a character.

| Ranger | Mage | Warrior |
| --- | --- | --- |
| Shortbow · Focus | Wand · Flux | Sword · Stamina |
| Line up one very fast shot. | Catch a hit and punish its source. | Commit to a heavy strike at full stamina. |
| R · Bullseye | R · Flux Stun | R · Special Attack |
| E · Impact Bomb | E · Flux Bomb | E · Stun Bomb |

Show the equipment unlock level and that every class can use any weapon. Pull initial health, resources, costs, bindings and cooldowns from [class rules](../games/dangerous_cavern/disciplines.hpp). Existing characters resume directly. Use the actual game models rather than maintaining a second set of shipping silhouettes.

### During play

**Health and class resource.** Place the two translucent cards side by side above the ten slots. Health goes on the left, with Focus, Flux or Stamina on the right. Keep the large current number, smaller maximum and slashed zero. Thicken the fills and scale both cards together on large screens. Breath and temporary effects stay in the corner so the primary meters never shift during combat. Use the corner stack when the bar is hidden or the window is too small. Keep the original layout in other Birch worlds.

[View the Mage at the Fishery](images/dc-0-4-8/hud-mage.png) · [View the Ranger aiming Bullseye](images/dc-0-4-8/hud-ranger.png)

**Local check, December 13.** The Windows Release client rendered both frames offscreen at 1280 × 800 with Vulkan and 4× MSAA. The two earlier HUD captures were taken while the build still displayed 0.4.7. The `damage-feedback` capture confirmed a 16 HP hit and showed 84 / 100 Health. The `bullseye` capture showed 24 / 100 Focus with the release prompt clear. All 30 `PlayerUiRelease` cases passed, including eight viewport sizes and the original corner layout. The shared presentation check now passes. Both modes delegate aiming and tool drawing to the same code, and the check verifies the common camera, input and equipment helpers. Live co-op and controller play remain unverified.

| Surface | First read | Interaction to prove |
| --- | --- | --- |
| Title and loading | Keep the fallen birch artwork. Make mode, character, server status and actual destination legible. | Return after a failed join without losing a name. Read the reason and retry. No misleading Brook card on a cave return. |
| HUD and prompts | Health, resource, R and E, one selected objective and a consistent target verb. | “Lift jaw”, “Call cage”, “Talk to Ned”. If blocked, say why. Keep the colored crosshair and optional held-item details. Show the actual bound button. |
| Bag and shop | Item art and count, selected item, comparison and one main action. Leave the ten-slot bar visible. | Use, equip, assign, compare or buy with the same controls. Keep stack counts, coins and Nell's discount accurate. Failed purchases never play success feedback. |
| Stats | Level and XP to next, health, class resource, active weapon and currently applied damage or reach. | Separate base values, class or level modifiers, conditional effects and timers. Show R/E readiness and Fishing, Cooking and Woodcutting progress. No placeholder skills or invented stats. |
| Journal and dialogue | One immediate task, last discovery, speaker and promised reward. | Selecting a task updates the HUD. Completed steps stay available in history. Preserve focus after a conversation, purchase, travel or controller change. No objective pins underground. |

### Pause and graphics

The supplied pause screenshot puts trace controls between field of view and haze, and Quit beside reset. Keep the first screen short. **Resume · Settings · Controls · Leave game.** Multiplayer says the world is still running. On the next screen use a category rail beside one short page. Keep shortcuts working and restore the previous focus on Back.

| Page | Contents |
| --- | --- |
| Display | Resolution, frame cap, field of view, UI scale |
| Graphics | Render distance, anti-aliasing, haze, supported quality experiments, actual applied values |
| Audio | Master, effects, ambience, output |
| Controls | Bindings, mouse and stick sensitivity, vertical inversion, Warrior handedness |
| Interface and motion | Held details, clock, coordinates, FPS, walking bob, dialogue camera, reduced motion |
| World and diagnostics | World time controls only where authorized. Trace recording and markers stay available via F6/F7. |

Place reset inside settings with confirmation and scope. Preserve current preferences on upgrade. Preview risky display changes with a timed revert. Keep Escape/Back reliable and long lists scrollable at small sizes.

**Graphics investigation for Birch.** [Preferences](../app/preferences.cpp), [menu](../app/world_menu.hpp), [renderer](../engine/src/render.cpp) and the pinned SDL GPU sample-count enum currently reach **8× MSAA**. Check color and depth support jointly and display the effective count after fallback. Investigate true **16×** only if a backend can create and resolve matching targets at a safe cost. Never label 8×, filtering or a render scale as 16× MSAA. Separately compare modest internal resolution scaling with native-resolution UI, finer shadow or contact detail where supported, and distance haze. Keep the lowest supported route. Measure total GPU memory and p95/p99 frame time across the same Brook approach, foliage, narrow stairs and bright water. A failed allocation must leave the previous mode usable.

**Walking.** Normal walking exists in [both modes](../games/dangerous_cavern/cavern_presentation.hpp) with a peak of **4 mm** before damping. Try 8, 10 and 12 mm against the current setting at ordinary and 100° FOV. Start with 10 mm for review. Drive it from actual grounded distance. Ease in and out. Reduce while aiming, hold still for dialogue and disable during swimming, airtime, slides and teleports. Keep the reticle, collision, hit queries and projectile direction stable. Compare a long walk, stairs and fine aiming in solo and network play. Offer Off and the old subtle setting.

## Conversation camera

Extend [Birch CameraSequence](../engine/include/birch/camera_sequence.hpp) and the [game's existing shot director](../games/dangerous_cavern/cavern_camera.hpp). Start with a short turn from the player's own eye. Keep the speaker slightly off-center, with room for their hands, work and captions. Let the first line start during the turn. Hold a stable composition through the exchange. Quick vendor actions and repeated lines should be skippable immediately.

- Birch checks the camera volume and near-plane corners along the entire move against ready terrain and obstructions. Check the view of the speaker too. A clear endpoint alone is insufficient. Keep this bounded, on the game side of rendering, and fail closed when world data is pending.
- DC supplies speaker identity, gaze height, anchor candidates, timing and interruption rules. If a move clips, turn in place. If even that is unsafe, leave the current camera and show dialogue there. Revalidate moving residents. Never cull or punch out voxels to rescue a shot.
- Skip, damage, death, loss of speaker, travel or disconnect ends the shot and restores valid control once. Do not hold up other players or replay transactions. Test a door jamb, low kitchen beam, the stairs, Ned's hut, a moving NPC, another player in frame and camera return at wide FOV. Recheck the opening, bridge and Hart cuts.

## Knockwater quest audit

Walk the packed cave in both directions with a fresh player and a returning one. Compare what the player sees, what F will do, what the [journal](../games/dangerous_cavern/field_bag.hpp) says and what the [expedition](../games/dangerous_cavern/knockwater_runtime.hpp) has committed. The current journal branches on the first two openings and can keep sending a player to Whalefall after the jaw and roots are open. Both track choices currently say “Start hunt with nearby allies”.

| Place | Change to test | Proof of understanding |
| --- | --- | --- |
| Swallow and Flutes | Frame the torch rack against the dark path. Let the log move before declaring the passage open. Carry the odd answering knock into the optional branch. | A newcomer can find a light and choose the Fishery or continue down. |
| Fishery | Give Ned a real conversation. Let a shoal turn toward the chute when the hammer starts. Change each stone's verb when Old Knock catches. Give the reward its own line. | The player can tell which bank matters and when to return to Ned. Supper still grants +15% damage for one real hour, once per player per hunt. |
| Cathedral | Distinguish loading, calling, boarding and travelling. From the lower cage show foam leading behind the falls. On release, briefly follow the log to its landing. | The journal advances only when the walkable bridge commits. Check the foot route, shortcut and late join. |
| Whalefall | A loose tooth shifts under water pressure. Link the lifted jaw to the opening with moving silt, a clack and an updated journal line. | The objective stops saying “Follow the passage into Whalefall” when the jaw opens. |
| Hanging Wood | Fresh splits in the roots mark the Hart’s charge height. A missed charge shakes bark loose along its actual line. | A player can work out where to stand and when to dodge without a waypoint. After success the trail leads to the Tarn. |
| Tarn | Distinguish wet hoofprints from violet echoes by shape, sound and text. Show who is near enough to enter and let the player wait before committing. | Preserve the existing mechanical difference, locked entrants, five-player scaling, withdrawal warning, wipe recovery and defeated-player credit. |
| Upfall and replay | Separate the personal Ice Wand chest from the portal reveal and the route home. Explain what ringing the bell resets. | Players can claim, linger, leave, return and start a fresh hunt without confusion or accidental replay. Keep the portal boundary intact. |

### Build order and ownership

1. **Baseline and small wins.** Capture the current pause screen, walking route, test kit and quest states. Fix the three equipment/test cases, tune walking, and build one class card and one Bag item at real resolution.
2. **Birch foundations.** Reuse layout, text measurement, input focus, model previews, camera queries, display capabilities and safe settings application. Keep neutral defaults for other worlds. No Brook names, spell rules or character saves in the engine. Preserve Fabric.
3. **DC screens and storytelling.** Try the full conversation path with Iona and Ned before converting other speakers. Share one presentation through CavernView for solo and multiplayer. Revise the landing, quests, Bag, Stats and pause screens. Bump the affected world recipe only if its packed content changes.
4. **Travel and persistence.** Ship the Orb through one game rule shared by solo and the host. Test account migration, fractional XP, five-player snapshots within 4,096 bytes, cooldowns, late joins and both real menu return paths. Maintain Linux host compatibility.
5. **Release evidence.** Use the [canonical build and relevant tests](DEVELOPMENT.md), extracted Windows client, gameplay and GPU checks, dark and daylight readability, keyboard and controller runs, then [Butler and the matching host](DANGEROUS_CAVERNS_DEPLOYMENT.md). Record what was observed and what still needs human play.
