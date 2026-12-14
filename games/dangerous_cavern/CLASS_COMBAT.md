# Dangerous Cavern combat resources

The [0.4.8 development HUD](../../docs/DANGEROUS_CAVERN_0_4_8.md#during-play) pairs Health with Focus, **Flux** or Stamina above the hotbar. The Mage’s Flux bar is purple. Timed effects stay in the upper left. Solo and multiplayer use the same layout. The [0.4.7 release](../../docs/DANGEROUS_CAVERN_0_4_7.md) uses the previous names.

| Discipline | Starting pool | What fills it | What spends it | Effect |
| --- | ---: | --- | --- | --- |
| Ranged | 50 Focus | 5 per simulation second, plus 8 after a committed enemy attack misses | −12 per damaging hostile hit. Bullseye costs 30 | An ordinary arrow released at 0 / 50 / 100 Focus has 0% / 15% / 30% crit chance. |
| Melee | 100 Stamina | +8 after a committed miss or an absorbed hit | −12 per damaging hostile hit; Special Attack costs 30 | At a valid shield raise, Stamina is the percent chance that the next hit will be blocked. Crit chance is unchanged. |
| Magic | 100 Flux | 5 per simulation second, one point every 0.2 s | Flux Stun costs 35; a launched wand bolt costs 4 | A blocked/cancelled start, interrupted cast, or Wandlight toggle does not spend Flux. |

Bullseye arms one release for seven seconds with a nine-second cooldown. The arrow flies straight at 57 m/s from the Shortbow and 85.5 m/s from the Longbow. Each bow keeps its own draw time and range. A damaging hit uses one guaranteed 1.5× critical in place of the ordinary Focus roll. A miss spends the charge.

| Bow | Base damage | Draw | Arrow speed | Range |
| --- | ---: | ---: | ---: | ---: |
| Shortbow | 18 | 400 ms | 19 m/s | 30 m |
| Longbow | 27 | 600 ms | 28.5 m/s | 39 m |

The Scimitar replaces the Longsword on the existing permanent unlock. Hold primary attack for an overhand slash every 450 ms. Each slash hits after 10 simulation ticks, with 41.4 base damage and 3.42 m reach. The game samples the 60° arc at contact, starting under the reticle. Each ray stops at the first enemy, armor or solid terrain. Multiple visible enemies can take damage, each at most once per swing. Releasing stops further swings. The ordinary Sword and the heavy swing retain their single forward hit.

Special Attack snapshots the Stamina percentage before paying 30. A damaging sword strike within seven seconds uses 1.5× through 50%, increasing linearly to 2× at full Stamina. Ordinary critical hits keep their existing multiplier.

One charged Scimitar slash applies the same multiplier to every enemy it catches and spends the charge once. A fully blocked slash or a miss leaves the charge armed for the remaining time.

Wandlight reaches 3.5 m from the crystal. The tip glows even when the light is off. Torches retain their 12 m radius and airborne bolts have their own light.

Flux Stun blocks one hit within four seconds. The source of that hit loses movement and attacks for 120 simulation ticks. Already released projectiles continue to fly. An unused charge expires quietly.

Focus and Flux recover one point every 0.2 seconds, including while idle. Stamina recovers through combat. A hostile projectile counts as avoided when it expires or hits cover. Streaming failures and attacks cancelled before release grant nothing. Each timed telegraph can award the avoidance bonus once. Merely standing near an enemy or outside the Night Shade aura grants no bonus.

Focus crit odds are snapped at arrow release, so a player taking damage while the arrow is in the air does not alter that shot. The shield shows the raise even if low Stamina makes it fail; a valid full-Stamina raise is reliable. Melee retains its guaranteed Special Attack after ability activation. A shared per-run shield roll stream prevents an instance crossing from restarting the sequence. The current points, not a per-room copy, transfer with the player using Birch's existing resource-pool support.

## Class equipment

Reach combat level 5 to unlock your class equipment. Hold **E** or the controller's **left bumper** to preview the landing area, then release to throw. Tap to throw at your current aim. Right-click or press the controller's east button during the preview to cancel. The Bag shows your equipment and current binding.

| Class | Equipment | Effect | Cooldown |
| --- | --- | --- | ---: |
| Ranger | Impact Bomb | Bursts on contact and deals 30 damage within 3 m | 12 s |
| Warrior | Stun Bomb | Stops ordinary enemies from moving and attacking for 2 s within 3.5 m | 14 s |
| Mage | Flux Bomb | A violet orb settles on the ground. After 0.3 s it bursts once for 40 magic damage within 3 m. | 16 s |

Throw up to 15 m. Solid terrain stops the throw and shields enemies from area effects. Old Knock and the Hollow Hart are immune to Stun Bomb. Equipment uses its own cooldown and has no resource cost.
