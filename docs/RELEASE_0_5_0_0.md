# Birch 0.5.0.0 Alpha

## Packed demo worlds

The native demo selects a world in its own catalog and hands one immutable source to
Birch. The renderer and streaming scheduler ask the same world interface for terrain
regardless of the source. Exact material samples, navigation surface and exterior surface
remain distinct; a roof is not a cave floor.

- Peaceful Realm, Mountain Vista, The Laboratory, Hazardous Realm (including its density
  variants), and Dangerous Realm are configured for complete bakes.
- Mini bakes its playable window and one-column halo. Outside that footprint it retains
  its parent recipe; the playable window is unchanged.
- XTREME bakes its spawn neighborhood and uses its deterministic authored recipe beyond
  that neighborhood. A complete XTREME bake would cover 1,048,576 columns.
- These are immutable base-world assets, not saved games. Session edits still go through
  Birch's existing terrain overlay. The format does not claim to persist worlds yet.
- Game definitions, callbacks, and encounter/item rules are still registered by Birch Demo.
  The pack stores the sampled world data, not executable gameplay scripts.

Build `birch_world_packs` in the regular Windows Release build before running the native
game. Packaging also invokes that target, and installs the resulting assets beside the
existing executable. The build does not generate another playable executable or switch
release folders.

## Dangerous Realm

A dark cave volume uses seeded 3D Perlin noise. The lit spawn pocket is a deliberately
authored landmark against the noisy volume, not a replacement heightmap. Night Shades
and cave giants are game entities; the Lab observation Shade remains passive.

The five item definitions belong to the demo game: wand, healing potion, sword, torch,
and damage potion. The damage potion boosts subsequent attacks rather than duplicating
the wand as another ranged attack. Item-use events and health changes use shared engine
capabilities, while presentation uses animation tracks and never decides whether a hit
lands. The torch rides the held item's emitter rather than a global light toggle.

## Verification targets

Before handing off, confirm the canonical executable's version and a ready frame in
Dangerous Realm and in the most demanding affected old preset (Hazardous Realm Ultra).
Check that the Lab fixture, Mountain Vista deck, Peaceful Realm terrain and map, and
Mini halo preserve their behavior; test XTREME both inside and outside baked coverage.
Compare typed map/exterior samples and exact terrain, including a column seam. Record
the measured bake sizes and times before making storage-performance claims.

### Initial Windows bake

The nine packs occupy 1,856,687,010 bytes (1.73 GiB) in total. Peaceful Realm is
1,446,919,860 bytes for 16,384 columns; Mountain Vista is 376,984,179 bytes for
4,096 columns. Dangerous Realm is 2,180,337 bytes for all 16 columns. All nine
passed 96 authored-versus-packed voxel and typed view samples apiece. These are
asset sizes and parity counts, not cold storage or gameplay performance claims.

An offline sample using independent level-1 Zstd compression retained about 67%
of Peaceful frame bytes and 59% of Vista frame bytes (256 frames each). The
current format uses a dependency-free run dictionary. Adding a codec should be
a separate measured comparison of disk bytes, decode time, and cold startup.

## Open Perlin terrain and confirmed-hit feedback

Dangerous Realm's signed 3D Perlin field now describes the rock itself. The
bounds taper into open space instead of forming a rectangular shell. The starter
shelf and encounter route stay playable; falls into the void return to the shelf
without restoring health. Only the Dangerous Realm pack was revised for this
geometry change.

Games call EntityRegistry::applyHit after resolving contact with an eligible
target. A committed attribute change produces an EntityHitConfirmed fact.
WorldPlay filters by the local actor and coalesces same-tick confirmations into
one HUD and audio pulse; ordinary health changes, walls, and misses do not
trigger either. The reusable UI marker does not detect hits. Birch Demo supplies
its own hit-confirm WAV to the mixer, centered on the effects bus and dry even
underwater. Other games can provide their own clip or leave the cue silent.
