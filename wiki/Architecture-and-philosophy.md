# Architecture and development philosophy

Birch Demo is one game with several worlds. Editing Mountain Vista's runway or
Dangerous Realm's combat does not create a different engine. The
[engine contracts](../docs/ARCHITECTURE.md) are the source-oriented reference.

- **Identity before representation.** Players, items, plants, animals and
  vehicles have identity and capabilities. A plant may use streamed mesh
  geometry and does not need its own render draw or a per-frame tick.
- **Mechanism versus meaning.** The engine schedules simulation, validates
  edits, and owns resources; the game defines rules and content. A ward may
  apply an effect through a shared API; the engine need not know what a ward is.
- **Make performance observable.** CPU workers build independent results.
  The owner thread checks freshness, commits budgets and admits collision and
  geometry. Compare wall intervals, tick progress and observed stalls rather
  than assuming a faster average is smoother.
- **Measure the boundary honestly.** The native host still composes some
  game-specific paths. Keep the default demo as a usage example, not a claim
  that every gameplay rule is already configurable everywhere.

## Review record

[PR #7 review and wiki audit](Review-7-and-wiki-audit.md) is historical. Use
the [0.5.6.1 review summary](../docs/RELEASE_0_5_6_1.md#independent-review) for current review questions.
