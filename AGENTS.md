# Working on Birch

Read the [Birch engineering standards](docs/ENGINEERING_STANDARDS.md) before making, researching, or reviewing a change. They are the shared source for engine philosophy, coding standards, and evidence requirements.

Start with [Project direction and handoff](docs/PROJECT_DIRECTION.md). It links the design boundaries, evidence and open work. See the [documentation index](docs/DOCS_INDEX.md) before editing active instructions or historical notes.

- Use the existing checkout and canonical `build/windows-release/Release/`; no worktrees or alternate release folders.
- Prefer native C++20 for the engine. Windows x64 is the primary play target. Do not evolve the Babylon prototype into the shipping engine.
- Before pushing Bit Titans host or shared C++ changes, run `py -3 scripts/check_bt_host.py HEAD` on the outgoing commit. Fix [GCC conversion errors](docs/ENGINEERING_STANDARDS.md#gcc-numeric-conversions) before pushing, even when Windows passes.
- Never add a HUD label unless the user explicitly asks for it. This includes floating names, markers with text, and gameplay hints.
- Follow [build scopes](docs/BUILD_SCOPES.md). For Bit Titans use `py -3 scripts/check.py --scope bt`. For Dangerous Cavern use `py -3 scripts/check.py --scope dc`. For a build alone use `scripts/build.py` with the same scope. Add `--gpu` to checks for graphics changes.
- The default check is engine-only. For shared engine changes check both games independently or use `--scope active`. For changes to just one game, skip the other game. Run only relevant checks and report what ran and what did not.
- Fabric, Birch Demo worlds, Exclusive Casino, JohnMon, Kilnfall and Babylon are deprecated. Only use `--scope legacy`, `scripts/package.py`, demo captures or demo tests on explicit request. Preserve the Fabric entry point and shared fixtures.
- Run one build or check at a time in the canonical directory. Select the scope on each run. Do not infer active targets from old executables in Release.
