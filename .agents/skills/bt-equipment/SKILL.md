---
name: bt-equipment
description: Create, rebalance, or fix Bit Titans equipment such as grenades, Pilot gadgets, perks, hero abilities, and Titan defenses. Use for gear selection, activation, cooldown, and persistence across boarding or respawn.
---

# Work on Bit Titans equipment

Follow root AGENTS.md. Game paths below start at `games/bittitan/`. Read `CLASSES.md` for ownership and tradeoffs. Check current code for selectable gear, especially ordnance. Separate proposed equipment from shipped options.

## Decide who owns it

Identify the owner (seat, Pilot, or vehicle), slot or replacement, conflicts, input, resource cost, windup, release, duration and recharge. Specify what survives switching, boarding, parking, ejection, death and respawn. For design work give one useful case and one counterplay case. For implementation trace the nearest existing item through only the relevant paths.

- **Pilot gear.** Start at `PilotClass` in `domination.hpp`. Follow `loadout.cpp`, `controls.cpp` and `Game::queue_loadout` in `domination.inc`. Keep menu drafts, accepted gear and queued gear distinct. Preserve the Pilot inventory when boarding. For hero abilities trace `HeroSpec` and `pilot_heroes.inc`.
- **Ordnance.** Match `ordnanceSlots` to `grenades` in `game.hpp`. In `game.cpp` follow held input, `throwSlot`, `throw_grenade`, `advance_grenade`, and interruption or death. Commit each use once in simulation. Confirm that held or replayed input cannot duplicate the effect.
- **Titan gear.** Trace the frame and kit state through `titan_abilities.inc`, `titan_fields.inc` or `titan_effects.inc`. Validate chassis restrictions, cooldown and cleanup on the vehicle. Check the parked and occupied paths.
- **Compatibility.** All four ordnance codes currently fit exactly in two bits. Before adding a fifth, inspect input and `equipment_pose` in `basin.cpp`, roster fields in `team_wire.inc`, and both decoders. Preserve old class IDs including the appended sticky block and sidearm offsets. Match any class encoding change to `ValidKit` in the repo's `services/dcaccounts/internal/accounts/career.go` and its service tests.
- Keep presentation tied to the confirmed outcome. Check `UI_GUIDE.md` for input changes. Add HUD labels only if explicitly requested.

## Verify

Exercise equip, use, retry during cooldown, recharge and use again. Include an incompatible choice or interruption. Check remote state, respawn and saved presets when affected. Select regressions from `controls_checks.cpp`, `profile_checks.inc`, `hero_checks.inc`, `titan_checks.inc` and `snapshot_checks.inc`.

From the root run `py -3 scripts/check.py --scope bt --gpu` for client, input or in-game checks. Use `py -3 scripts/check.py --scope bt` for host-only changes. Report the lifecycle cases actually observed and any unchecked paths.
