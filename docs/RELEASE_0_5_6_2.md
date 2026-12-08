# Birch 0.5.6.2: baseline and packaging cleanup

This source milestone consolidates the 0.5.6-alpha Windows baseline and
incorporates the [independent review summary](RELEASE_0_5_6_1.md#independent-review).
The executable still identifies as **0.5.6-alpha**; this cleanup does not
change the engine, game behavior, or world packs.

- Packaging now checks the installed world-lighting shader. Release archives
  stage only approved public docs, hash Git-tracked source and approved docs,
  and record a tracked-edits flag rather than working-tree paths.
- The package regression proves an audit fixture is absent from ZIP contents
  and the source manifest, even if tracked in the test fixture.
- Local audit artifacts and old worktrees are not release inputs. Keep local
  audit material in place and out of published history.
- The current hosted workflow is Windows and Linux Release. A native
  second-machine check and broader platform validation remain separate.

The minimap and distant-terrain decode stalls, upload waits and GPU accounting,
engine/demo boundaries, and format backlog remain follow-up engineering work.
Do not treat a recorded finding or passing prebuilt test as a fix.
