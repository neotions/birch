# Birch 0.5.7.2 alpha: critical hits

- Pass HitProcs to EntityRegistry::applyHit after resolving contact. Games set
  odds in basis points (1500 = 15%); the default is off. Critical hits deal
  150% of health damage before attribute clamping. Heals and other attributes
  are unchanged. Misses and rejected hits don't consume a roll.
- The simulation owns a seeded, dedicated proc stream. EntityHitConfirmed
  carries the amount actually applied and its proc. Rules, floating numbers,
  hit markers and audio do not roll or reconstruct that outcome independently.
  A crit wins when multiple outgoing hits share a tick's feedback pulse.
- Dangerous Realm enables 15% for wand, bow, and sword. Existing casts, base
  damage, and neutral lab behavior are unchanged. Crits have a warm capped
  marker, 32% larger damage numbers, and a separate quiet contact cue.
