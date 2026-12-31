---
name: bt-weapon
description: Add, tune, or fix Bit Titans Pilot guns, sidearms, anti-Titan weapons, or chassis weapons. Covers firing, damage, accuracy, recoil, ammo, and weapon selection.
---

# Work on a Bit Titans weapon

Follow root AGENTS.md and read `docs/FPS_BIBLE.md` for shot timing, aim and range drills. Game paths below start at `games/bittitan/`. For a proposal, describe the tradeoff and how to measure it. For an edit, compare with a weapon in the same role and change only the affected paths.

## Identify the weapon

- Separate the stable `WeaponId` used for attribution from a Pilot rack index, loadout position or Titan frame slot. In `game.hpp` and `game.cpp`, preserve existing IDs, align `weapon_name` with the enum and reuse a matching `ShotKind` when possible.
- For a Titan, start with the chassis entry in `frames` and its fire or ability path. For a Pilot, trace `pilot_gun`, `PilotClass` in `domination.hpp`, `loadout.cpp` and `Game::queue_loadout` in `domination.inc`. Verify current and next-spawn choices.
- **Check capacity before adding a Pilot gun.** The current 16 rack entries exhaust four-bit slot indices. Check `pilotSlots`, per-slot arrays, `basin.cpp` poses, `team_wire.inc` roster codes and packet budgets. A seventeenth gun needs a compatible encoding or explicit migration. Preserve existing choices and range checks.
- If class codes change, verify `packed()`, `unpack()`, `valid()` and `ValidKit` in `services/dcaccounts/internal/accounts/career.go` from the repo root. Check career credit and saved classes against old codes, new codes and rejected values.

## Create the kill feed silhouette

Every new weapon requires a kill feed silhouette keyed to its stable `WeaponId`. Start from the actual weapon model in a neutral side view, muzzle right. For Pilot guns use the hand-free model from `draw_loadout_item` in `visuals.cpp`. Compare the outline at feed size with similar weapons and preserve distinguishing features such as the optic, magazine and muzzle. Include a labeled preview with the weapon review. When the feed supports icons, verify the confirmed kill shows the correct silhouette even after a weapon swap.

## Trace one shot

Follow input, equip delay, aim, trigger cadence, ammo, ray or projectile, confirmed damage and attribution. Compare damage bands just below and above a boundary, shots to kill, reload exposure and target type. For bursts or pellets count actual impacts. Keep simulation authoritative. Check that `visuals.cpp` and `sound.cpp` agree with the accepted shot, including when the weapon cannot fire. Add no HUD labels unless requested.

## Verify

Add a focused regression in `game_checks.cpp` or `titan_checks.inc` as applicable. Exercise a hit, a blocked or rejected shot, and an unchanged weapon. Cover switching during reload and remote attribution where affected. For aim changes compare the displayed point and impact through recoil and recovery using the range drill.

Run `py -3 scripts/check.py --scope bt --gpu` from the root for client/game checks. The GPU suite registers `bittitan_client`, which runs the in-game checks. For host-only changes use `py -3 scripts/check.py --scope bt`. Report measured values, test results and any unverified feel or live play.
