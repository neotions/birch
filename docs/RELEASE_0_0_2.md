# Birch 0.0.2

Release preview. No final tag or deployment yet.

- Peaceful Realm is 8,192 × 8,192 × 256, with Spruce Basin, five new structures and new wildlife. Mini remains the four-column home area; XTREME remains the streaming stress realm.
- Warmer lighting, reduced block seam artifacts, contact shadows and optional native 2× MSAA. The voxel silhouettes and humanoid NPCs stay.
- Sparser wildflowers without dropping any of the ten wild plant species. World plants, including garden crops and trees, have entity identity independently of their render representation and update frequency.
- Redesigned realm picker and Escape panel, locally bundled Nunito Sans, typed render distance, XYZ, and F3 diagnostics. Press **4** in the native pause menu and enter **24–2048** whole metres. The browser field applies with the view settings. This changes how far the camera can draw, not how many chunks stream in.
- The first plan for reducing visible chunk pop-in is in the [research notes](../wiki/Research-next.md#1-chunk-appearance-and-handoff). Coarse distant coverage is not implemented in this preview.

Use `world_playtest --version` to confirm which native World build you launched. Fabric's game API and content schema remain version 1.
