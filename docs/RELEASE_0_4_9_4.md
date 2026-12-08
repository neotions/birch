# Birch 0.4.9.4 Alpha

Mountain Vista, Peaceful Realm, and The Laboratory are authored and mounted by Birch Demo. They are not separate engines or new saves. The existing procedural recipes, level geometry, and material IDs are retained. Demo-owned Mini and XTREME also keep their existing launch paths.

Birch takes an immutable scene source and optional playable window. It owns residency, revisioned edits, the shared column compiler, physics and render publication. The demo composes the Lab wings before mounting and supplies the streaming limits it previously selected by engine mode. There is still one set of worker, mesh and collider code. Existing fixture APIs are not rewritten in this release.

This version does not introduce a packed world file, change the loading priority algorithm, or migrate existing data to a new format.

Fixed an entity-capacity error when opening Hazardous Realm at higher Terrain Detail settings. Resident capacity follows the mounted bounds and the rainforest recipe, not the generic maximum per column. Terrain and foliage density are unchanged.
