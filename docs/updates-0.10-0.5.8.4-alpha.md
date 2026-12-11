# Updates: Dangerous Cavern 0.1.0 / Birch 0.5.8.4-alpha

The requested filename uses `0.10`; the game itself displays **0.1.0**. Birch still reports **0.5.8.4-alpha** in F3. The regular HUD and title screen show only the Cavern version. This is not Birch's separate 0.6 netcode milestone.

## Birch engine changes

| Change | What changed and where the boundary is |
|---|---|
| Shared first-person slide | `CharacterMotor` owns the grounded sprint entry, small speed kick, drag, stand-up clearance, and jump momentum. Cavern and Kilnfall opt in with their own input and tuning. Other worlds remain off; mounts and Titans don't inherit a pilot move. The stock entry gain measured 12%. The goal is a repeatable slide-jump, not speed stacking from repeated taps. |
| Entity bar statuses | Birch's reusable `EntityBar` accepts optional timed status data and an opt-in thin voxel style. It only draws what the game supplies. The existing default style remains available. |
| Resource spending | Added a generic, validated way to spend a specified amount from an existing ability resource pool. Birch does not know what Mana, a wand, or the price is. |

## Dangerous Cavern game changes

| Change | What I did |
|---|---|
| Starting menu | Replaced the generic mode picker with a native title screen and an illustrated Birch Brook backdrop. **Play** is primary; **Dungeon Test** and **Exit** remain available. Existing mode and class selection behavior stays intact. |
| Class health | Mage **100**, Ranger **110**, Warrior **121**. The two 10% steps are compounded. Both game instances use the same health limits, so crossing zones doesn't heal you or change your cap. |
| Mage controls | Right-click toggles Wandlight. The held crystal itself has a small colored halo that ramps during a primary cast and fades after release. The wand's timing, pose, and projectile behavior remain the same. |
| Ranger controls | Hold right-click with a bow to aim in; releasing it eases back to the saved field of view. Left click still draws and releases the arrow. |
| Warrior controls | The alternate button is the equipped shield, with no Warrior heavy-swing fallback. **Warrior mouse buttons** in Settings switches between right-handed (left swing/right block) and left-handed (right swing/left block). Menus and the other classes keep their usual buttons. |
| Ranger Focus | Starts at **50/100**. A resolved hostile miss gives **+8**; taking damage costs **12**. No passive refill. Normal bow crit chance scales linearly from off at 0, to normal at 50, to double at 100. The chance is sampled on release. |
| Warrior Stamina | Starts at **100/100**. Dodges and successful blocks give **+8**; damage costs **12**. No passive refill. Stamina governs the shield's chance to absorb a hit, not crits. At full Stamina, an otherwise valid block works; below full, the shield can fail. |
| Mage Mana | Starts full; Mana still refills normally and Flux Ward still costs Mana. A successfully launched wand bolt now costs **4 Mana**; Wandlight is free. The ordinary attack is gated before a dry cast and checked again when it commits. |
| Wand impacts and audio | Smaller, colored versions of Kilnfall's in-game missile burst: a brief hot core, voxel fragments, and a short point light. No new cast flash. Flux, Ice, and Fire have separate cast cues. The first pitched drafts were rejected; replacements use shaped noise and short transients: compressed air, brittle fracture, and dry ignition. All three decoded successfully; in-game sound is pending review. The shared hit-confirm sound and the score are unchanged. |
| Dungeon lighting | Lowered unlit dungeon ambient from **0.20 to 0.10** without reducing the lamps, beam, or bolt lights. Added game-side dust motes near fixtures and falling droplets in the Cistern. |
| Enemy health bars | Thin translucent voxel strips over enemies, without a floating HP fraction. Names appear when aimed at. Active effects such as **Frozen** and **Burning** add a small colored badge with time remaining. No changes to the player's health HUD. |
| Experience and levels | **One XP per point of eligible damage actually dealt** stays. The overworld and dungeon now call one game-owned XP rule; zones only say which enemies qualify. No extra XP sources, automatic enemy scaling, class stat sheet, or level perks. Level 2 stays at **83 XP**; later cumulative thresholds are widened: **0, 83, 201, 371, 611, 941, 1,371, 1,901, 2,531, 3,261** for levels 1–10. A clean solo clear at roughly 824 XP now reaches level 5 instead of level 6. Saved total XP remains intact; the visible level is derived from the new table. |

**R ability balance:** Existing ability prices were retained rather than changing them indirectly during the resource pass. A cooldown-only alternative for Ranger or Warrior is not a decision yet.

## Research and design, not part of the build

- **Giant and AI audit.** In the real Quarry approach, the Superior Giant was visible around 14 m and stayed still through four normal wand casts (130 to 76 HP). It and the other Giant approached and attacked when the player crossed the room boundary. The old tests teleported beyond the problem or removed enemies. The first fixes to try are hostile-hit wake-up and legal approach routes, not higher HP. The global combat rule belongs in Cavern, not one dungeon branch or Birch.
- **Animation audit.** The Giant's strike display lasts one tick and snaps back. Birch already did phased, pivoted movement on the Lab lever. Try a game-authored stance, shoulder/fist arc and follow-through first. Decide whether Birch needs reusable multikey or rigid-part tools after that proof. The audit did not rewrite AI or NPC animation.
- **Replacement cavern.** Agreed direction: one huge vertical cavern with a central waterfall you can see moving; a descent, a zipline through spray, a plunge pool with moving foam, one obvious sluice wheel that visibly drains its side channel, four encounters/keys, and an empty portal chamber. Use the existing lift mechanic for the exit from the portal. More particles should mark places and actions (mist, torch dust, impacts), not make every dark surface noisy. The current dungeon has not been replaced by this design.
- **Overworld encounter.** Added a daytime Wood Troll on the wooded side opposite the cave trail. Follow West Ridge to the signed Old Cut junction. In a native replay on the final packed world, the route was walkable from Birch Hearth, the Troll patrolled and chased, its club dealt 18 damage, and a sprint out of the windup took no damage and registered one avoidance. It despawned at dusk.
- **Classes.** Three in 0.1.0. Priest and Rogue are ideas for later, as are new class gear and the green healing wand.
- **Music.** Three original cues delivered as MP3, loop-ready WAV, and MIDI. Birch Brook stayed unchanged. The revised woods and cavern tracks remove the flute, with more rhythmic momentum in the cavern and the quieter break preserved. The cues have not been integrated into the game.

## Verification and remaining checks

- Windows engine tests measured a clean slide-entry boost and checked no stacking, jump carry, and standing clearance. Kilnfall passed native SDL input checks and both Gauntlet replays. Cavern's packed dungeon movement regression passed; this is not proof of subjective feel or live mouse/controller input.
- The native Windows title render was inspected at 1280×800. Native input harness checked keyboard navigation, controller mapping, and hit regions at four sizes. The darker Cistern was inspected in a real offscreen Vulkan render. Class base HP and three focused EntityBar tests passed, including removal of an expired badge.
- The replacement audio files decoded; their feel still needs a gameplay listen. Wand impact and halo visuals still need a final onscreen play check. Eight focused native Cavern tests passed, covering transferable Focus, the Warrior block endpoints, Mana only on fired bolts, existing ability behavior, and encounter regressions. The final normal Windows Release binary launched. The XP threshold test and the normal town-route combat XP test passed. Live mouse feel and subjective wand sound are still playtest questions.
- The reported intermittent/missing overworld XP or floating damage numbers were not declared fixed. Verify real hits in town/woods, in the dungeon, and again after a return. No prior play session was closed. The normal Release launcher now opens the verified 0.1.0.

## Itch build

- Local archive: artifacts/itch/Dangerous-Cavern-0.1.0-windows-x64.zip, 9,091,127 bytes.
- The archive contains the exact Windows Release executable, both matching world packs, a top-level Play action, shaders, UI assets, sound, and notices. No source, saved games, private fonts, or debug files.
- The installed itch Butler validated the x64 native Play action and the Visual C++ prerequisite. The extracted archive rendered the title, Birch Hearth, and Cistern under Vulkan. This was a local package check, not an upload or a launch through an online itch project.
- Developer credit: **Birch Labs**. Use artifacts/itch/Dangerous-Cavern-cover.png as the separate Flux wand cover image.

## Follow-up candidate: startup and sound

The original itch ZIP predates these fixes and is not the upload candidate.
The vertical waterfall-cavern redesign (including the single sluice wheel and
portal exit lift) is not part of either build.

- **Game:** Play always asks for a class, preselecting the saved choice when
  present. Confirming another class changes the class, not stored XP. Ranger,
  Mage and Warrior start with their bow, wand or sword selected respectively.
  The table offers healing and damage potions and a torch, not weapons.
- **Game:** Birch Brook, the woods and the dungeon now select their own score.
  Music obeys master and ambience volume and is silent with `--audio-off`.
  Flux, Ice and Fire use new 48 kHz Foley with shaped tails.
- **Engine:** No engine source changes in this pass.
- **Verified:** The Windows review executable entered Play with a fresh and an
  existing profile, and entered Dungeon Test. The music backend selected the
  town and dungeon cues. Two game regressions covered starter placement, all
  three loadouts and saved-class replacement. This did not assess the woods
  transition or subjective sound quality during combat.


### Vertical cavern and revised cast audio

The new layout uses its own packed world and recipe revision. The previous
Waterworks pack is not loaded by this build. It starts in a suspended gallery
and descends by zipline past a central animated waterfall to the basin. A
single wheel controls the side crossing; the crossing does not unlock until
the terrain change commits. The climb leads through a broad Giant arena and
an upper gallery to the four-key portal seal. The portal chamber is empty and
its lift returns to Birch Brook using the existing mount and travel mechanics.

The new room geometry, encounter placement, wheel, and water presentation are
game code. The water curtain and foam are animated presentation; the crossing
is collision-checked, and the puzzle does not introduce a fluid solver. Flux,
Ice, and Fire use new smooth cast cues; cast timing and hit confirmations are
unchanged. Replace old releases only after checking the new packed route.
### Combat review candidate (not the next cavern layout)

John rejected the vertical layout and liked the mushroom and wand cast sounds.
Keep the latter unchanged and hold that itch package. The combat candidate
works independently of a replacement layout.

- **Cavern:** Mage mana recovers at five points per second instead of one.
  Cast time and the four-mana cost are unchanged. Each level adds 10% of
  starting class HP and direct weapon damage. Fixed-period Burning does not
  scale; refreshing it keeps the same non-stacking tick schedule.
- **Cavern:** Giant and Burrower attacks have distinct preparation and
  follow-through poses. Lantern and Spore Bell have more visible preparation.
  Positional cues play at enemy wind-up, and only confirmed player HP loss
  makes the centered hurt cue and directional marker. A ward absorb does not.
- **Cavern:** One upper-room Lightning Shade commits to a marked 1.55 m
  ground circle for 0.9 s, then strikes once for 16 HP. Its flash is
  a local light, not a screen flash. Existing Lantern Shades remain.
- **Birch:** Reusable live health capacity travels atomically with wounds.
  Custom short sounds can optionally be positioned; prior centered cue
  registrations are unchanged. Birch contains no Cavern combat policy.