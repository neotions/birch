# Dangerous Cavern 0.4.3 running list

Started December 11, 2026 against [Into the Dark](RELEASE_0_6_4.md)
with Dangerous Cavern 0.4.2 and Birch 0.6.4.

## Windows playtest build, December 12

This update pairs **Dangerous Cavern 0.4.3** with **Birch 0.6.4.1**. The game
owns the targeting colors, arrow preview and combat rules. The shared host
exposes an optional aim drawing hook with the usual white reticle by default.

### Aiming and interaction

Hold right-click with the Bow or Longbow for a small gold ring of voxel
dots at the first predicted impact. An open arc shows the end of a clear
flight. The cue disappears where streaming cannot confirm the path.
It samples stationary hit regions and the equipped bow's speed, acceleration
and lifetime. Moving targets may dodge. Rangers retain their zoom. Wandlight
keeps its right-click binding.

| Crosshair | Target |
| --- | --- |
| Red | Enemy, including an armored region |
| Green | Friendly NPC or chest |
| Purple | Other interaction or pickup |
| Blue | Plant or wildlife |
| White | No target |

### Combat

- **Bullseye** replaces the Ranger's fire arrow. Press R for 30 Focus and
  release within seven seconds. The cyan arrow flies twice as fast and
  deals one guaranteed 1.5× critical on a damaging hit. The Bow deals 27
  base damage and the Longbow 29.7 with the ability. Neither applies a burn.
  Both keep the 400 ms draw, usual range and nine-second ability cooldown.
  The aiming ring turns cyan and reflects the new trajectory.
- **Flux Ward** costs 35 Mana and absorbs the next hit within four seconds.
  That hit stuns its source for one second, interrupting movement and attacks.
  Existing shots stay in flight.
- **Keen Strike** costs 30 Stamina. Pressing R locks in the multiplier
  before the cost. It is 1.5x up to 50%, 1.75x at 75% and 2x at 100%,
  with linear scaling between. The next damaging sword hit within seven
  seconds uses it. Misses and blocks preserve the charge.
- The wand remains at 12 base damage. Ordinary critical hits are unchanged.

### Verification

The Windows test suite includes real packed-terrain arrow impacts with both
bows, cover and missing terrain, the ward against a leaping Slate Skipper,
the Stamina curve and real sword hits. To inspect the cue, run the Release
client with `--frames 18 --cavern-preview bow-aim --capture bow-aim.bmp --audio-off`.
Use `bullseye` for the charged bow, and `ned-south` and `fishery-shelf` for green and purple reticles.

## Remaining ideas

### Combat feedback · December 12

- [ ] **Sword glow during Keen Strike.** While the special is armed,
  make the blade visibly glow with the same luminous quality as the wand
  and its missiles. Match the glow to the actual empowered state so the
  player can tell at a glance whether the next strike still has the bonus.
  The existing `update_sword_glow` already tracks the timer. Check how the
  blade is drawn and lit before changing the ability.

The Fishery crash and alpha diagnostics are tracked in the earlier
[DC 0.4.2.1 and Birch 0.6.4.1 patch list](DANGEROUS_CAVERN_0_4_2_1.md).

## Open checks from 0.4.2

These are playtest questions. Move a finding into the appropriate list above
when it calls for a change.

- [ ] Can a friend join over the internet through Discord and reconnect with
  their character intact? Repeat with five players.
- [ ] Does a first successful [Knockwater run](RELEASE_0_6_4.md#first-clear-playtest)
  take 18–22 minutes? Record where players first lose the route.
- [ ] Can players read attack warnings in Hanging Wood with a weapon drawn,
  both alone and with a teammate carrying the torch?
- [ ] How does the Hart fight feel with five entrants? Record fight time,
  starting levels and ending XP. The [automated probe](RELEASE_0_6_4.md#hart-balance-probe)
  reached the level cap during the fight.
- [ ] Collect hardware GPU timings and validate the water and lighting on Metal.
