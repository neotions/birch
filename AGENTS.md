# Working on Birch

Read the [Birch engineering standards](docs/ENGINEERING_STANDARDS.md) before making, researching, or reviewing a change. They are the shared source for engine philosophy, coding standards, and evidence requirements.

Start with [Project direction and handoff](docs/PROJECT_DIRECTION.md). It links the design boundaries, evidence and open work. See the [documentation index](docs/DOCS_INDEX.md) before editing active instructions or historical notes.

- Use the existing checkout and canonical `build/windows-release/Release/`; no worktrees or alternate release folders.
- Prefer native C++20 for the engine. Windows x64 is the primary play target. Do not evolve the Babylon prototype into the shipping engine.
- Never add a HUD label unless the user explicitly asks for it. This includes floating names, markers with text, and gameplay hints.
- Run the relevant tests in [Development](docs/DEVELOPMENT.md). Report what ran and what did not. Preserve the existing Fabric entry point.
