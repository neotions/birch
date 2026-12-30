---
name: birch-test
description: Select and run Birch checks, investigate test failures, and report verification for Bit Titans, Dangerous Cavern, or shared engine changes. Includes GPU, input, and formatting coverage.
---

# Check Birch changes

Follow root AGENTS.md and `docs/BUILD_SCOPES.md`. Work from the existing checkout root. Identify the requested behavior and an unchanged or rejected case. Use the named scope for a targeted request and disclose any remaining coverage gaps.

## Choose coverage

| Change | Windows command |
| --- | --- |
| Bit Titans only | `py -3 scripts/check.py --scope bt` |
| Dangerous Cavern only | `py -3 scripts/check.py --scope dc` |
| Shared engine or common build change | `py -3 scripts/check.py --scope active` |
| Engine suite alone | `py -3 scripts/check.py --scope engine` |

- The default is engine only. For shared changes cover both games and engine via `active` or sequential scopes. Skip unrelated games. Legacy checks require an explicit request.
- Add `--gpu` for graphics or client input. Also use it when relying on BT's `bittitan_client`, menu or controls checks. See `cmake/tests/BitTitan.cmake` and `cmake/tests/Cavern.cmake`. Headless Linux BT fixtures cannot verify Windows client behavior.
- For shared tooling and source changes run `py -3 scripts/check.py --format-only` separately. This checks pinned formatting and Python syntax. It does not run the game suites.

## Execute and interpret

1. Run one build or check at a time in the canonical Windows tree. Preserve active play sessions. The check configures, builds `birch_checks`, verifies selection and runs CTest. No preliminary build is needed.
2. If coverage is uncertain, list registered tests immediately after the check with `py -3 scripts/native_env.py -- ctest --preset windows-release -N`. Check Go detection for account coverage. A listing alone proves registration only.
3. For failures, retain the original diagnostic, command and test name. Reproduce a specific failure against the same build with CTest's `-R` filter and `--output-on-failure` if useful. After a fix rerun the scoped check. Flag missing tests, blocked GPU setup or flaky results explicitly.
4. Report platform, commands, pass/fail counts where available, skipped coverage and remaining risks. Separate automated results from offscreen captures and live play. For shared Cavern combat changes exercise overworld, dungeon and return before claiming the route verified.
