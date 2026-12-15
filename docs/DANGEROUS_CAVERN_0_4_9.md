# Dangerous Cavern 0.4.9 running list

December 13, 2026 · [0.4.8.1 playtest](DANGEROUS_CAVERNS_DEPLOYMENT.md)

The [0.4.9 candidate record](RELEASE_0_7_0.md#dangerous-cavern-049) separates automated checks from remaining play verification. These checkboxes track final play acceptance.

## Dungeon Test and the Upfall · December 14

These additions are part of **0.4.9**. Keep them separate from the earlier candidate evidence.

- [ ] **Starting gear.** After choosing a class in Dungeon Test, select any combination of the seven test weapons. Default to the existing full kit. Keep the torch, potions, shield, ability kits and Strange Matter available. Check a single weapon, a mixed set and the full kit. Backing out must leave the Play character untouched.
- [ ] **Starting point.** Choose the Swallow or the Upfall bank facing the portal. Starting on the bank must not spend a travel charge, finish the hunt, change a checkpoint in Play or grant the Hart chest.
- [ ] **Jump through the Upfall.** In Dungeon Test, anyone can jump into [Strange Dimension](DANGEROUS_CAVERN_0_5_0_PLAN.md) and walk back into the light behind the landing. In Play and Multiplayer, only neotions enters. Show everyone else skippable credits, then return them to the original Birch Brook spawn. Check that walking up to the water, jumping away from the opening and another player crossing have no effect on the observer.
- [ ] **Identity.** In Multiplayer, use the verified Discord username. A typed name, guest ticket or utility wand grants no access. In Play on Windows, try the local Discord desktop connection with activity enabled, then disable it or disconnect and check the credits fallback. Confirm no username reaches saves or presence output.
- [ ] **Round trip.** Take the bank, return light and home routes. Rejoin from the preview at the bank. Check the same XP, inventory, timers, rail and hunt flags. Leave another player in the cave throughout.

### Local verification on December 14

**Dungeon Test loading fix.** Starting directly at the Upfall streams the entrance and bank together. Knockwater counted 256 possible plant roots per retained column even though all its flora are already counted as residents. This exceeded the 65,536 entity limit before the first playable frame. Knockwater now reserves zero extra plant roots. The Windows build loaded the bank at Standard, High and Ultra. Use `--cavern-preview dungeon-test-upfall --frames 180 --audio-off` to repeat the menu's spawn path. The older `upfall` preview stages a camera shot and skips that path.

The Windows Release build produced the game, host and account helper at 0.4.9. Use the three together. No public build or host was updated.

- **Gameplay.** All 18 focused tests passed on the revised shore, including six Upfall cases, menu checks, Strange Matter landings, the return to Brook, the rail quest and Hart replay. The movement test walks from the bank, jumps from the shallow step, transfers an Ice Wand and timber and brings both back. Shore checks cover footing, headroom, plant roots and the open return area.
- **Campaign.** 15 checks passed, including all campaign wire cases. Four loopback tests failed during setup or connection, including the new two-player jump test. This environment denied a separate local TCP connection. Repeat with working loopback to verify the second player stays put, normal credits, the skip command and both timers.
- **Identity.** 11 account helper tests passed, including the guest and typed-name exclusions, local Discord disconnect and Windows pipe cases. The browser callback test could not connect to the local listener. A real Discord session remains untested.
- **Rendering.** Captured the setup screen, bank and credits offscreen. After removing the city, road, rail, arch and lightning, captured the new landing, an inverted birch over the water and the violet return light. The play acceptance items above still require hands-on checks.

## Combat HUD and inspection

- [ ] **Active buffs** — Make it easy to see which buffs are active, what each does and how long it has left. Try compact icons and timers in the translucent HUD style. Check readability with several effects active during combat.
- [ ] **Monster inspection** — Aim at a monster and press the middle mouse button to open its attributes directly below the weapon attributes panel. Keep the weapon details visible for comparison. Check that changing targets or losing sight of the monster never leaves the wrong stats on screen.

### Proposed mob roles

- [ ] **Classify mobs by how they fight.** Show one primary role in the middle-click panel, with a short clue about the creature's behavior. Keep level and boss status separate. Use the same roles when comparing encounter results.

| Mob | Proposed role | What the player should expect |
| --- | --- | --- |
| Slate Skipper | Skirmisher | Leaps across gaps to close distance. |
| Creelback | Defender | Guards its front and punishes close approaches with a claw sweep. |
| Night Shade | Harrier | Pressures players who hang back with ranged attacks. |
| Hollow Hart | Charger | Commits to a rush that can carry it into the ribs. |

Try comparing fights with a lone Defender against fights where a Skirmisher pressures the player from another angle. Track time to clear, damage taken and XP at similar player levels before changing the creatures' stats.

## Dungeon balance and leveling

- [ ] **Knockwater balance** — Use the December 13 two-player run as a first reference. Both players were in the cave at 3:02:28 pm and defeated the Hart 16 minutes 4 seconds later. The fight took 1 minute 42 seconds on the first attempt. The elapsed time includes two disconnects inside the cave. Compare room and boss times across uninterrupted runs and party sizes before adjusting encounters.
- [ ] **Level formula** — Document the current XP cost per level and cumulative thresholds. Compare expected and actual levels at cave entry, the Cathedral, the Hart and the clear. Check solo and shared XP awards, then establish or correct the formula and verify each level boundary.

The December 13 trace recorded timing and player counts but omitted character levels and XP. Capture starting levels, XP earned per encounter and levels reached at each milestone in future playtests.

## Regression checks

Check both in solo and multiplayer.

- [ ] **Damage indicator** — Verify the on-screen damage indicator still appears during combat and remains easy to see.
- [ ] **Zoom** — Aim at a distant landmark and activate zoom. Verify the landmark looks larger and the view returns to normal when zoom ends.

## Birch Brook and exploration

- [ ] **Footsteps** — Walking makes no audible footstep sounds.
- [ ] **Fish on land** — Two fish appeared on the grass beside the river, between the water and the stacked timber. [Riverbank screenshot](images/dc-0-4-9-fish-on-land.png)
- [ ] **Cooking** — After cooking trout, the player couldn't find any cooked trout in the bag. The cooking steps and how to tell when the fish is done were also unclear.
- [ ] **Town lights** — At night, lights pop into view only about 10 feet ahead of the player.

## Multiplayer and Knockwater Cave

- [ ] **Repeated disconnects** — During the December 13 two-player run, the host saw three drops to one player before the Hart. Investigate both the first disconnect and why the session did not resume within the 15-second grace period. See the run notes below.
- [ ] **Torch visibility** — A teammate couldn't see the player's lit torch. Check the held torch, flame and light on nearby terrain separately from the teammate's view.
- [ ] **Cave bat** — A bat stayed motionless overhead near the hanging formations. [Cave screenshot](images/dc-0-4-9-cave-bat.png)
- [ ] **Hollow Hart hitbox** — Hits felt inconsistent with the boss's visible model. The affected attacks and poses are still unknown.

### December 13 multiplayer run

Times are Eastern on 0.4.8.1, Windows build 2701248. The event log counts connected players. The one-second trace supplied area counts and progression. The intervals measure how long the host saw one connection. They include any time spent returning to the game.

| Player count fell to one | Back to two | Gap | Last shared location |
| --- | --- | ---: | --- |
| 3:01:25 pm | 3:01:58 pm | 32.9 s | Birch Brook |
| 3:05:55 pm | 3:06:14 pm | 18.7 s | Knockwater, first passage open |
| 3:14:32 pm | 3:15:09 pm | 37.5 s | Knockwater, jaw open and roots still closed |

The local itch launch continued through the first two gaps. During the third, itch recorded an exit at 3:15:02 pm and a relaunch at 3:15:04 pm, about 30 seconds after the initial drop. Both players were back in the cave before the Hart fight. It began at 3:16:50 pm and ended in victory at 3:18:32 pm on attempt one.

Across 2,599 samples through 3:23:58 pm, the counter advanced exactly 120 ticks per sample. The largest interval was 1.031 seconds. Peak reported tick p99 was 4.052 ms, with zero recorded queue age and no diagnostic drops. There is no evidence of a server-wide stall. The trace cannot identify which connection closed or why.

For the next reproduction, correlate a temporary connection number across the client, relay and host. Record the last snapshot age, first close reason, resume attempts and outcome. Keep account identifiers, addresses and authentication data out of diagnostics.
