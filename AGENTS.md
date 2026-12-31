# Working on Birch

Read the [Birch engineering standards](docs/ENGINEERING_STANDARDS.md) before making, researching, or reviewing a change. They are the shared source for engine philosophy, coding standards, and evidence requirements.

Start with [Project direction and handoff](docs/PROJECT_DIRECTION.md). It links the design boundaries, evidence and open work. See the [documentation index](docs/DOCS_INDEX.md) before editing active instructions or historical notes.

- Use the existing checkout and canonical `build/windows-release/Release/`; no worktrees or alternate release folders.
- Prefer native C++20 for the engine. Windows x64 is the primary play target. Do not evolve the Babylon prototype into the shipping engine.
- **Linux GCC can fail the build on implicit int-to-float conversions.** When writing C++ arithmetic, check the range and precision of ticks, indices and counts. Convert bounded integer operands before mixing them with floats, including in headers and `.inc` files. Casting only the result leaves the implicit conversion in place. See the [actual failed expression and fix](docs/ENGINEERING_STANDARDS.md#gcc-numeric-conversions).
- For Bit Titans host or shared C++ changes, run `py -3 scripts/check_bt_host.py` on the working tree before reporting completion. Fix conversion errors and rerun the check. Before pushing, also run `py -3 scripts/check_bt_host.py HEAD` on the outgoing commit. A Windows build alone does not verify Linux compatibility.
- Never add a HUD label unless the user explicitly asks for it. This includes floating names, markers with text, and gameplay hints.
- For every player release, [prepare versioned itch.io patch notes](docs/PATCH_NOTES.md) before building, verify the live channel before posting and record the devlog URL or pending status.
- Follow [build scopes](docs/BUILD_SCOPES.md). For Bit Titans use `py -3 scripts/check.py --scope bt`. For Dangerous Cavern use `py -3 scripts/check.py --scope dc`. For a build alone use `scripts/build.py` with the same scope. Add `--gpu` to checks for graphics changes.
- The default check is engine-only. For shared engine changes check both games independently or use `--scope active`. For changes to just one game, skip the other game. Run only relevant checks and report what ran and what did not.
- Fabric, Birch Demo worlds, Exclusive Casino, JohnMon, Kilnfall and Babylon are deprecated. Only use `--scope legacy`, `scripts/package.py`, demo captures or demo tests on explicit request. Preserve the Fabric entry point and shared fixtures.
- Run one build or check at a time in the canonical directory. Select the scope on each run. Do not infer active targets from old executables in Release.
