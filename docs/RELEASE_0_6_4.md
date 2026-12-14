# Into the Dark

**Birch 0.6.4 · Dangerous Cavern 0.4.2 · Windows x64 playtest**

Use `Dangerous-Cavern-0.4.2-windows-x64-multiplayer.zip` for every player
and the server. The [player guide](../games/dangerous_cavern/README.md)
describes the controls and [hosting guide](../games/dangerous_cavern/HOSTING.md)
covers the coordinated upgrade and backup. The new account pipe and campaign
snapshots require matching binaries. Do not mix this package with a running
0.4.1 account service or campaign host.

## Changes players can see

* A level now brings a chime, gold sparks and a short banner showing the
  new level and the total base stat increase earned in that update. Joining,
  resuming and moving between worlds do not replay past level-ups.
* The sandstone-red dome has given way to a 46 m limestone descent. The
  cage saves part of the walk. Either the side shelf or a short swim takes
  you behind the falls to release the timber. Everybody shares the bridge.
  Look for a torch by the entrance and watch for visible light sources.
  Swapping to a sword or bow leaves you with the landmarks and your party.
* The Fishery stays optional. Resolve Old Knock and speak to Ned to claim
  **Fisher's Supper** once per hunt. Direct weapon attacks gain 15% for
  one real hour, including time offline. A new supper refreshes the hour.
  The effect uses the authority's clock and stacks with a Damage Potion.
* The Slate Skipper checks its leap and landing. Creelback's shell and
  striking claws follow its animated body. A shell deflection produces
  sparks and a clack. The Hollow Hart locks 780 health for one entrant
  and adds 400 for each additional entrant, up to 2,380 for five.
* At the mill, Nell offers **High Water**. Follow Old Cut beyond the
  troll to the abandoned cabin, flooded prospect, grotto and return trail.
  The fishing bend is another place to look for supplies. Coins come from
  chests. Healing and Damage Potions cost four and six coins, or three
  and five after returning the manifest.
* Each of four dungeon caches rolls a 15% chance for a missing Longsword,
  Longbow or Ice Wand. A successful roll on a full collection adds five
  coins. The Hart chest guarantees the Ice Wand to eligible entrants.
  Ember Wand remains available in Dungeon Test. All classes can wield the
  new weapons. Class abilities and the controls for R are unchanged.
* The Upfall shows the future depths through a sealed passage. A completed
  hunt opens the shortcut. Ring the entrance bell with the party ready
  to start another hunt. The bell never refills supply chests.

## Storage and ownership

The game owns encounter rules, models, economy, audio, recipes, saved
progress, authentication and network projection. The Brook pack revision
is `0xB` and Knockwater is revision 5. The character's private view carries
the purse, claims, permanent gear, discount, timers and reward messages.
A public held-light flag lets other players illuminate nearby terrain.
The campaign retains the 4,096-byte per-snapshot limit.

Solo uses compare-and-replace writes in `provisions.sqlite3` alongside
the existing class, XP and Hart saves. A previous solo victory preserves
the Ice Wand and the passage. The private Go service reads older profiles
and writes DCP2 records with class, fractional XP, purse, unlock bits and
supper expiry. Purchases save even when XP stays constant. Potions and
personal claims follow players across travel and reconnects during a run.
A fresh solo game or host restart resets those supplies. The multiplayer
portal belongs to the current host session.

Birch supplies generic water classification, current and turbulence,
contact effects, lighting volumes with eight local slots, haze, occlusion
queries, held and projectile lights, and oriented hit regions. Windows
uses Vulkan. The source includes the corresponding Metal changes.
Water remains slightly translucent. The last art pass removed the white
river pattern and projected violet shimmer. Nearby lights tint water
locally. Impact spray and the drifting foam clue stay close to the falls.

## Measured on Windows

Built the existing checkout in `build/windows-release/Release` using the
Windows Release preset. Validation included Vulkan shader compilation and
SPIR-V validation, offscreen lighting and render tests, packed routes and
water, collision and hit queries, controller and audio checks, the
multiplayer and account suites and the Fabric entry point.

The final `ctest --preset windows-release --output-on-failure -j 4` run
registered 393 tests. **391 passed, one failed and one skipped**. All 82
Cavern-related entries passed, including both Cathedral approaches,
the complete motor traversal, chest and shop interactions, the level
cue and two-client bootstrap. Fabric validation and its headless run
also passed. The Go suite passed with `DC_TEST_GAME` pointing at the
extracted game.

Two older test fixtures were corrected. Cove checks the actual cat
names in Mountain Vista, which has its own wildlife. Tideglass now
waits for the streaming footprint on arrival and approaches the
lighthouse beacon from the gallery. **The separate Tideglass glider
test still fails** when the tail contacts the ramp at tick 240. The
[earlier test record](RELEASE_0_5_7_1.md) documents prior failures in
that demo. The collision assertion remains in place. The optional
licensed HUD atlas test skipped on this machine.

### Matched frame traces

Ryzen 9 5900X, Radeon RX 5700 XT, Windows x64, Vulkan, 1280×800, 4× MSAA,
standard terrain, four workers. For each camera, compare the local 0.4.1
multiplayer package with 0.4.2 Release. Use the same camera in both runs.

```powershell
& $game --frames 1000 --trace $csv --cavern-preview $camera
```

Run order for each camera was old, new, new, old, old, new. Use the
last 120 ready frame records with zero pending jobs per run. Columns
give the median of each run statistic in milliseconds, except worst
which is the maximum across the three sampled windows.

| Camera | Version | Median | p95 | p99 | Worst | Peak resident CPU / GPU MiB¹ |
| --- | --- | ---: | ---: | ---: | ---: | ---: |
| fishery | 0.4.1 | 2.368 | 2.983 | 4.315 | 9.365 | 179 / 411 |
| fishery | 0.4.2 | 1.071 | 1.263 | 1.537 | 3.454 | 201 / 464 |
| upfall | 0.4.1 | 1.660 | 1.822 | 3.107 | 3.281 | 117 / 262 |
| upfall | 0.4.2 | 0.479 | 0.640 | 0.942 | 1.927 | 130 / 299 |
| woods-night | 0.4.1 | 1.118 | 1.355 | 1.370 | 1.754 | 96 / 303 |
| woods-night | 0.4.2 | 0.771 | 0.946 | 1.068 | 5.018 | 98 / 305 |

¹ Median of the three sampled maxima reported by the terrain counters.
The new cave uses more resident memory. No collision stalls appeared in
the sampled frames. The first pass exceeded the 5% threshold in the two
cave views. The entity stage was building many small distant plants and
reallocating draw lists. Reusing capacity and tapering tiny resident
models from 31 to 41 m brought both median and p95 below the baselines.
These are offscreen F6 frame times. The trace reports CPU submission time
and resident GPU bytes. It does not measure hardware GPU execution time.

### Hart balance probe

The packed arena test enters at 1,499 XP, applies one ordinary bow hit
per three draw and recovery cycles per player and staggers players by
0.1 seconds. This exercises phases, actual damage, XP and level scaling.
The players stand still with extra health. Human aim and survival are
outside this measurement.

| Entrants | Hit count | Fight | XP gained per player | Final level |
| ---: | ---: | ---: | ---: | ---: |
| 1 | 27 | 59.56 s | 780 | 8 |
| 2 | 40 | 43.73 s | 1,180 | 9 |
| 5 | 76 | 34.53 s | 2,264.8–2,380 | 10 |

Later attackers can miss opening XP before they participate. The five-player
group reaches the current cap during the fight. Keep this in view during
the first human party runs. No additional scaling has been applied.

## First-clear playtest

Time the first successful traversal with unfamiliar players. Start at the
entrance torch rack and stop on the Hart kill. Pause the clock for the
optional Fishery detour, retries and time outside the cave. Note the first
place a player asks where to go. Avoid giving directions until then.

| Split | Cumulative target | What to watch |
| --- | ---: | --- |
| Leave the Swallow | 2 min | Found the torch and recognized how to light it |
| Reach the Cathedral lip | 5 min 30 s | Found a route through the Flutes |
| Cross the timber | 9 min | Found the foam trail and released the timber from the far side |
| Leave Whalefall | 12 min 30 s | Could tell a claw hit from a deflection |
| Leave Hanging Wood | 16 min | Saw attacks while using a weapon in the dark |
| Defeat the Hart | 20 min | Record entrants, level at first contact, fight time and ending XP |

For a second pass, have one player carry the light while a partner fights.
Swap roles halfway through. At the Tarn, wait for the full party on one
attempt and deliberately start alone on another. Record any encounter
where the warning cannot be seen without the torch.

## Package verification and remaining playtests

The local archive `Dangerous-Cavern-0.4.2-windows-x64-multiplayer.zip`
has 57 entries and is 65,317,694 bytes. Its SHA-256 is
`c6146d0c8cabdd17027d721048b60a7be9d389534ff432040705b4a2c676b474`.

The local itch archive contains the game, host, Go account service,
public settings, both packs, assets, licenses and guides. Its SHA-256
sidecar sits next to the ZIP. The packaging check compares the executable,
settings and pack hashes against Release and rejects private profiles,
keys and development files. The extracted game loaded the Brook, the
Fishery level-up, the Cathedral and the Upfall on Vulkan from a different
working directory. Two loopback clients exercised disconnect and resume.
The account test also restored a disposable character after a host restart,
including fractional XP, the purse and all unlocks.

Still needed before public sign-off are unfamiliar human runs against the
18–22 minute target, live five-player play over the internet, a real Discord
consent round trip, a human review of all warnings in the dark, hardware GPU
timings and native Metal validation. The existing host was left alone.
No upload or server cutover was performed.
