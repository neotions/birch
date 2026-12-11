# Dangerous Cavern combat resources

| Discipline | Starting pool | What fills it | What spends it | Effect |
| --- | ---: | --- | --- | --- |
| Ranged | 50 Focus | +8 after a committed enemy attack misses | −12 per damaging hostile hit; Flaming Arrow costs 30 | A bow released at 0 / 50 / 100 Focus has 0% / 15% / 30% crit chance. |
| Melee | 100 Stamina | +8 after a committed miss or an absorbed hit | −12 per damaging hostile hit; Keen Strike costs 30 | At a valid shield raise, Stamina is the percent chance that the next hit will be blocked. Crit chance is unchanged. |
| Magic | 100 Mana | 5 per simulation second, one point every 0.2 s | Flux Ward costs 35; a launched wand bolt costs 4 | A blocked/cancelled start, interrupted cast, or Wandlight toggle does not spend Mana. |

Focus and Stamina do not refill while idling. A hostile projectile counts as avoided when it expires or hits cover, not when a streaming failure terminates it. A timed telegraph counts at most once, not on every frame; merely standing near an enemy or outside the Night Shade aura awards nothing. A move cancelled before the attack came out does not count as a miss. Rates are first-pass game tuning, not Birch mechanics.

Focus crit odds are snapped at arrow release, so a player taking damage while the arrow is in the air does not alter that shot. The shield shows the raise even if low Stamina makes it fail; a valid full-Stamina raise is reliable. Melee retains its guaranteed Keen Strike after ability activation. A shared per-run shield roll stream prevents an instance crossing from restarting the sequence. The current points, not a per-room copy, transfer with the player using Birch's existing resource-pool support.
