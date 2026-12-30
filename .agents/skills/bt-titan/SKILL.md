---
name: bt-titan
description: Design, add, rebalance, or debug a Bit Titans walker chassis, including its kit, movement, Core, deployment, and boarding. Use for a whole Titan or chassis-specific behavior.
---

# Work on a Titan

Follow root AGENTS.md. Paths below are relative to `games/bittitan/`. For a design request, stop at the proposal and acceptance cases. For an edit, trace the closest existing chassis through the affected paths. Keep changes local to the requested behavior.

## Define the kit

Name the role, weight, engagement range, main attack, abilities, Core, and a usable counter. Compare against a specific walker under the same conditions. Express costs in meter, health, shield, range, or simulation ticks. Check `CLASSES.md` against current code. Its proposed perks are design ideas.

## Follow the chassis through play

- In `game.hpp`, preserve existing numeric `Chassis` IDs. A new walker belongs before aircraft in `deploymentOrder`, with Pilot last. Update count assertions, `bays` and `weight_class`. In `domination.hpp`, `TitanClass::walkers` stops at the first aircraft. Make bot eligibility deliberate.
- In `game.cpp`, `frames` is indexed by **enum value**, independently of menu order. Check the frame dimensions, armor, shields, magazine and weapon slots. Give a new walker a valid `walker_drive` path. Its fallback table only covers the original three.
- Follow an existing kit through `titan_abilities.inc`, `titan_fields.inc`, `titan_effects.inc` and the firing path as applicable. Keep charge, cooldown, hit and cleanup decisions in simulation. Check owner death, ejection and parked state for lingering effects or free resets.
- Trace allowed modes, spawn clearance, meter debit, dismount and reboarding in `domination.inc` and relevant Assault paths. Check `basin.cpp` and `team_wire.inc` for bounds, chassis-specific pose fields and packet budgets. Match both ends of any encoding change.
- Check chassis-indexed colors, cockpit, silhouette and muzzle origins in `visuals.cpp`, selection in the menus, and cues in `sound.cpp`. Follow `UI_GUIDE.md` for changed controls. Add HUD labels only by explicit request.

## Prove the change

Extend the relevant cases in `titan_checks.inc`, `domination_checks.inc` or `snapshot_checks.inc`. For a new chassis, cover a legal drop, a rejected drop retaining meter, one full ability cycle, park and reboard, and an unchanged neighboring chassis. Compare local and remote results when replicated state changes.

Run `py -3 scripts/check.py --scope bt --gpu` from the root for client/game checks, including `run_game_checks()`. For host-only work use `py -3 scripts/check.py --scope bt`. Report the actual checks, matched play observations and unplayed cases separately.
