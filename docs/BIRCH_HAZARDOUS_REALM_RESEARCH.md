# Hazardous Realm | 0.4.7.1 design and engine-boundary audit

Hazardous Realm is a 1,024 × 1,024-cell world in the same Birch demo as Peaceful Realm and the Laboratory. At the current 1/3 m voxel size, that is about 341 × 341 m, not 1,024 m square. It demonstrates a dense rainforest, environmental hazards and cures, and a streaming stress case. Dangerous Realm in 0.5 introduces world combat. No enemies, combat loop, or real-world poisonous or medicinal plants are part of this preview.

## Ecology to borrow

Use **Los Amigos, Madre de Dios**, as the primary lowland Peruvian Amazon reference. Use Cocha Cashu in Manu to study the shape and margins of an oxbow, not to make a literal recreation of either station.

| Regional evidence | Authoring choice |
| --- | --- |
| [The Los Amigos field station](https://www.amazonconservation.org/what-we-do/put-science-and-tech-to-work/research-stations/los-amigos-conservation-hub/) describes non-flooded and flooded forests, palm swamps, bamboo thickets and oxbows. [Field work at Cocha Cashu](https://museohn.unmsm.edu.pe/docs/pub_ictio/Osorio_et_al-2011-Ecology_of_Freshwater_Fish.pdf) documents an oxbow and its connection to the Manu River. | Spawn on high terra firme, descend into a narrow muddy floodplain, then encounter a slow crescent of still water and an aguaje-inspired palm stand. Keep a compressed, walkable mosaic, not an alpine valley or an enormous generic lake. |
| [Los Amigos pteridophyte survey](https://revistas.unsaac.edu.pe/index.php/RQ/article/view/100) samples three vegetation formations. [Cocha Cashu palm and vegetation plots](https://onlinelibrary.wiley.com/doi/full/10.1111/btp.70010) span floodplain and terra firme. | Give the high terrace buttress trees and shaded fern patches. Put long palm silhouettes at the waterlogged margin and one dense bamboo gap. Use clumps and layers rather than uniform placement. |
| [Field Museum Los Amigos bat guide](https://fieldguides.fieldmuseum.org/sites/default/files/rapid-color-guides-pdfs/949_peru_bats_of_los_amigos_1.pdf) records short-tailed fruit bats. [Los Amigos amphibian field work](https://pmc.ncbi.nlm.nih.gov/articles/PMC6675106/) describes leaf litter and understory vegetation used by frogs. | Fruit-bat silhouettes cross an opening briefly. Place small frogs in damp litter and in vegetation by the oxbow. Calls and motion should reward stopping and looking, without making animals hostile. |

Spawn at a dry terrace landing. The loop runs under tall canopy, crosses the bamboo gap, and reaches the oxbow margin before returning; an optional shortcut brushes the fictional hazardous plant. Lock world presentation at late night, independent of the player's day/night preference, while continuing the fixed simulation clock. Keep the path readable against the dark canopy. The first preview should show the walk, a recognizable fauna behavior, and the hazard-to-cure sequence.

## Sound is demo content

Begin with a quiet stereo forest bed, separately placed frog calls at the oxbow and a localized creek loop (the existing creek cue can serve as a baseline). Compare identical route passes with the sound on and off. Verify that leaving the world cuts the old sounds. Capture active voices, dropped events, decoded bytes, package growth, and mixing time separately from the flora stress test. Use only recordings whose redistribution terms are verified. Keep source, author, locality, license, and edit notes with each asset.

There is a separate audio boundary: the mixer accepts a fixed SoundCue enum, builds most banks internally, and injects the loon as a special clip. Existing sources carry positions, but the demo cannot register arbitrary rainforest clips or loop policies through that bank API. Don't add frog-specific engine enum entries or disguise a replacement loon clip as extensibility. Use the stock creek cue if no shared audio API work is authorized.

## Game rules to author

- Stingleaf and pale moonberries are fictional. Stingleaf has a distinctive sawtooth silhouette and banded tips. Moonberries have a round pale cluster and live by open riffles. No meaning should rely on color alone.
- Initial tuning target: touching Stingleaf starts one visible **Sting** debuff for 12 seconds, costing 2 Health per second (24 total). Additional contact may refresh, not stack; avoid reapplication every tick while still inside one patch. Avoid scripted damage on the safe route.
- Consume a berry to clear **Sting** immediately. A berry is not a generic antidote to unrelated effects. Start with no automatic recovery of lost Health so the test distinguishes curing from healing. A save system is not required.

## Density and proof

Birch columns are 64 × 64 cells, so the footprint is 16 × 16 columns. World size is not resident set size. Start with repeatable, clustered density ladders of 12 / 24 / 36 root entities per eligible column, staying under the current 42-root budget until measuring. With a 5 × 5 fully occupied detail neighborhood that is 300 / 600 / 900 root entities, not a measured count. Canopy, stems and leaves are geometry belonging to plant roots, not a new ticking entity per leaf. Keep fauna concentrated near habitat and only simulate resident actors.

Run the same seeded landing-to-pool-to-gap route cold and warm at each density. Keep adapter, resolution, 4× AA, render/stream radii and worker settings fixed; capture outside video recording. Report frame p50, p95 and p99, resident roots, column build/mesh times, uploaded bytes, VRAM/RAM, minimum frame-ready lead and collision stalls. Check that dense geometry does not raise column memory limits or lose inspectable plant roots. Also check that repeated visits do not duplicate entities, locked night survives preference changes, and the cure stops subsequent Sting ticks without removing other effects.

### Independent review gates

- Compare geometry and simulation independently: run the same route with matched leaf geometry but no active fauna, then matched residents with heavier canopy coverage. A 36-root column averages about one root per 12.6 square metres at Birch's current scale; measure foliage triangles/coverage separately from root count.
- Current resident-figure refresh scans the entire resident definition list each update even for nonresident homes. Make active work scale with loaded columns, not total map inhabitants. Verify column churn and repeat visits; benchmark the mixer separately from simulation and mesh/upload work.
- Treat provider data and borrowed plant labels as immutable and owned until column workers drain; force a jungle-to-Lab switch while heavy column work is outstanding. A canopy that overhangs a column must have honest section bounds as well as deterministic halo sampling.
- Keep the native Lab flashlight as independent lighting work. The renderer accepts a spotlight regardless of world; any world opt-in belongs to demo configuration.

## Current boundary: no compliant implementation yet

- **World mount and native biome.** `engine/include/birch/world_scene.hpp` provides a concrete `WorldDefinition(WorldMode)` with a closed enum, built-in bounds and fixed population accessors. `WorldPlay` accepts that enum; `ColumnRuntime` and `build_column` depend on the concrete definition. `authored_column_source.inl` still branches on built-in scenes and hard-codes plant provisioning. No registration path accepts a demo-authored biome, voxel provider, placements and world profile. Adding a sixth enum arm with rainforest rules under `engine/` would preserve the boundary problem, not prove this is content.
- **Hazard and cure.** Existing generic registry APIs include Health deltas and an effect scheduler, but timed effects currently multiply existing attributes and explicitly reject Health. The shipped Lua item schema supports Health restoration, movement changes and terrain tools, not removal of a specific effect. Reset clears all effects; that is not a berry cure. The demo cannot register its own per-world simulation handlers into `WorldPlay` today. A "berry" that only heals or a private timer in the render loop would not establish the requested capability.
- **Recommendation, pending approval.** Do the smallest shared extension: let the demo mount a validated immutable world/biome provider via the existing World path, with night as a world presentation rule, and let game-authored events use named timed Health changes and remove a named effect. Keep simulation ownership and renderer engine-wide; keep rainforest sampling, actors, hazards, cure, and density presets in the demo. First prove that an existing world mounts through the same interface without gameplay or visual drift. Do not convert terrain storage or introduce a second World class for this.

No rainforest code, substitute map, or claimed native jungle footage was created before this approval. Separately, the Lighting Chamber stripe fix was matched against the baseline capture: 10,295 anomalous cool pixels in a 112,700-pixel warm floor crop dropped to zero. The lighting clip is not a preview of the new realm.
