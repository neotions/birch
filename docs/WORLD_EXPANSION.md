# Peaceful World: Spruce Basin and the 8,192-cell map

Peaceful is **8,192 × 8,192 × 256** cells at the established one-third-meter voxel scale, approximately **2.73 km by 2.73 km**. Mini is still the four-column window into the same crossroads. XTREME remains its separate generated stress realm. Storage and streaming keep the same 32³ chunks, 16³ mesh sections and 64×64 columns; no increase to residency radii or worker admission budgets is part of this change.

## Walk the map

- Start at the centered crossroads. The house, birch, active garden and short walk to Birch Pond stay close. The Bakehouse to the west and Trail Shelter north of the village add recognizable roofs without changing the starter loop.
- Follow the Alderfen road past the low shoreline to find the Fen Bird Hide near the swales. The lake floor and common waterline remain unchanged.
- Take the existing direct road to Cairnwatch or its longer turn below Ember Cliff. Look for the Ridge Waystation on that southern approach.
- Follow the new northbound sign to **Spruce Basin**. The road follows the shoulder and climbs to a blue-green bowl with pointed spruce stands. A short western connector from the upper road rejoins the Birchwood approach. The sheltered upper basin uses substantial vertical relief while preserving a slower, level presentation back at the crossroads.
- Look for a squirrel near the woodland approach, a marmot by the southern ridge road and a raven near the lookout. They use the established patrol, wait and notice roles. The humanoid models and crop simulation are unchanged.

Spruce Basin is the fourth land biome; Birch Pond remains a separate landscape landmark, not a replacement biome. The high bowl uses the same warped ground sampler, a smoother blue-green vegetation transition and an enclosed skyline that contrasts with exposed Ember ribs and shallow Alderfen. The far perimeter blends down into detachable slopes: none of the routes relies on the boundary. A future horizontal expansion should add a distinct destination or region, not simply stretch this composition.

## Wild ground cover

Wood sorrel, bluebell and fern favor Birchwood; rush, marsh marigold and loosestrife favor Alderfen; heather and fireweed favor Ember Ridge; mountain avens and cloudberry favor Spruce Basin. An eight-cell candidate tile offers at most one non-solid plant, chosen from deterministic absolute-world positions, with exclusions for paths, pads, water, or trees. Unlike the six crops, none of these plants adds a per-frame simulation or a coefficient-table record.

## Verification

The World tests cover position/edge invariants, deterministic corner meshes, the new landings, walkability and wildlife registration. The 256-cell height describes total coordinate space, not dense committed RAM. The same bounded worker slots still govern running and staged results. A rendered playtest and trace on Windows should judge chunk pop-in and frame pacing separately from static traversal results.
