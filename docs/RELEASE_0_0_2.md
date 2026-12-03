# Birch Alpha 0.0.2

Preview. No final tag or deployment yet.

- Peaceful Realm is 8,192 × 8,192 × 256, with Spruce Basin, five new structures and new wildlife. Mini remains the four-column home area; XTREME remains the streaming stress realm.
- Warmer lighting, reduced block-seam artifacts, contact shadows and optional native 2× MSAA. The voxel silhouettes and humanoid NPCs stay.
- Sparser wildflowers without dropping any of the ten wild plant species. Wildflowers, garden crops and trees are entities, whether batched or rendered as voxels. Wild flora has no passive hover tag; signs and garden actions keep theirs.
- Rebuilt the realm picker and Escape panel around a neutral translucent menu, local Atkinson Hyperlegible Next, and dropdowns. Custom view distance still accepts 24–2048 whole metres. XYZ and F3 diagnostics are retained.
- View distance streams a lightweight heightfield outside the detailed chunk window in Peaceful and XTREME. Mini stays four columns. This does not expand collision or simulation. Coarse ground yields when its detailed replacement is published, not when a worker finishes.

- Smoothed the camera while sprinting up or down one-voxel terraces. Two-block walls still need a jump, and open gaps still cause a fall.

Use `world_playtest --version` to confirm the native build. Fabric's game API and content schema remain version 1.
