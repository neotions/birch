# Working on Birch

Start with [Project direction and handoff](docs/PROJECT_DIRECTION.md). It links the design decisions, the implementation boundary and the exact next milestone.

- Prefer native C++20 for the engine. Windows x64 is the primary play target. Do not evolve the Babylon prototype into the shipping engine.
- Keep application wiring thin. Separate terrain sampling, residency policy, worker execution, GPU/physics ownership and simulation. Comment invariants and lifetime rules; preserve unrelated comments and behavior.
- Everything in the game world is an entity. Give all plants, including flowers, crops and trees, identity; never add a plant as renderer-only decoration. Representation, streaming residency and tick frequency do not define entity identity.
- Keep generation/simulation callable without graphics. Measure frame pacing and test on Windows before claiming smooth play.
- Run the relevant tests in [Development](docs/DEVELOPMENT.md). Report what ran and what did not. Preserve the existing Fabric entry point.
