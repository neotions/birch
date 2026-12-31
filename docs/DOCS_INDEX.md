# Documentation and evidence index

## Start with the current contract

| Need | Canonical entry |
| --- | --- |
| Select a build, test suite or deprecated demo | [Build scopes and executable inventory](BUILD_SCOPES.md) |
| Brief project summary, principles, priorities | [Project direction](PROJECT_DIRECTION.md) |
| Unified update on `main` | [Birch 0.8.0 and the 0.22.0 games](RELEASE_0_8_0.md) · [Plan](RELEASE_0_8_0_PLAN.md) · [Operator walkthrough](../replicas/bit-titan/RELEASE_0_22.md) |
| Engineering philosophy, coding and evidence standards | [Engineering standards](ENGINEERING_STANDARDS.md) |
| Worked code reviews and a reusable audit prompt | [Birch SWE Bible](BIRCH_SWE_BIBLE.md) and [Find and remove AI slop](FIND_AND_REMOVE_AI_SLOP.md) |
| What owns world data, entities, logic and rendering | [Architecture](ARCHITECTURE.md) |
| How a draw reaches the GPU, terrain uploads, shaders and frame captures | [Native renderer](renderer.md) |
| Graphics audit, lighting budgets, advisor and measurement limits | [Birch 0.8.1 graphics](GRAPHICS_0_8_1.md) |
| Bit Titans menus, focus, controls and map previews | [Bit Titans UI guide](../games/bittitan/UI_GUIDE.md) |
| Bit Titans Assault team sizes, objectives and environmental balance | [Assault design guide](../games/bittitan/ASSAULT.md) |
| Bit Titans multiplayer capacity and room routing | [Dedicated matchmaking service and deployment plan](research/bittitan/MULTIPLAYER_SCALING.md) |
| Bit Titans aiming, recoil, shot timing and range drills | [FPS Bible](FPS_BIBLE.md) |
| Bit Titans heavy reinforcements | [Piston and Mule design proposal](research/bittitan/PISTON_AND_MULE.md) |
| Player release notes and itch.io devlogs | [Patch notes checklist](PATCH_NOTES.md) · [Bit Titans 0.23.2](../games/bittitan/patch-notes/0.23.2.md) |
| How to build, run, or package | [Development](DEVELOPMENT.md), [native playtest](NATIVE_WORLD_PLAYTEST.md), [packaging](PACKAGING.md) |
| What was actually tested | [Testing](TESTING.md), [platform records](CROSS_PLATFORM.md), release notes below |
| Dangerous Cavern Windows publishing and server upgrades | [Butler deployment guide](DANGEROUS_CAVERNS_DEPLOYMENT.md) |
| Birch Brook implementation and verification | [DC 0.4.6.3 and Birch 0.6.6](DANGEROUS_CAVERN_0_4_6_RELEASE.md) |
| Field equipment, Bag, swimming and dedicated hosting | [DC 0.4.7 and Birch 0.6.7](DANGEROUS_CAVERN_0_4_7.md) · [Linux staging](../games/dangerous_cavern/HOSTING_LINUX.md) |
| Between Two Flecks, travel items and interface | [DC 0.4.8 and Birch 0.6.8](DANGEROUS_CAVERN_0_4_8.md) · [Interactive UI study](DANGEROUS_CAVERN_0_4_8_UI.html) |
| Player reports, local fixes and acceptance gaps | [DC 0.4.8 verification checklist](DANGEROUS_CAVERN_0_4_8_CHECKLIST.md) · [Translucent dialogue and objectives preview](DANGEROUS_CAVERN_0_4_8_HUD.html) |
| Current playtest feedback | [Dangerous Cavern 0.4.9 running list](DANGEROUS_CAVERN_0_4_9.md) |
| 0.5.1 development build | [DC 0.5.1 · From Ice to Sea](DANGEROUS_CAVERN_0_5_1_PLAN.md) · [Valley route map](images/dc-0-5-1-valley.svg) · [Birch 0.7.1 · Weather from the coast to the snowline](BIRCH_NEXT_ENVIRONMENT_PLAN.md) |
| Dangerous Cavern planning | [Strange Dimension · 0.5.0 foundation and 0.5.1 crossing](DANGEROUS_CAVERN_0_5_0_PLAN.md) |
| Current Windows candidate | [Birch 0.7.0 changes and evidence](RELEASE_0_7_0.md) · [Integration plan](RELEASE_0_7_0_PLAN.md) · [Cavern input timing](CAVERN_INPUT_TIMING.md) |
| Previous playtest feedback and ideas | [Dangerous Cavern 0.4.6 running list](DANGEROUS_CAVERN_0_4_6.md) |
| Independent review | [Independent review summary](RELEASE_0_5_6_1.md#independent-review) |
| Baseline cleanup | [0.5.6.2 source and packaging](RELEASE_0_5_6_2.md) |
| Shorter developer tour | [Wiki source](../wiki/Home.md) |

## Evidence levels

- **Local verified:** an identified Windows build or named test and captured
  result. It does not become a clean package or a published release.
- **Source-verified:** a contract, config setting, or command read from code
  and scripts. It does not imply runtime coverage or passing CI.
- **Historical:** a dated test, release note or design note. Preserve its
  version, inputs, caveats and numbers; don't relabel them as current.
- **Proposal / open:** researched design or unresolved defect; needs new
  implementation or evidence before it is called complete.

The latest Windows playtest build is [Birch 0.6.8 and Dangerous Cavern 0.4.8](DANGEROUS_CAVERN_0_4_8.md). See the [deployment record](DANGEROUS_CAVERNS_DEPLOYMENT.md) for the verified Windows channel and host.
Local executables and verification do not imply publication. See [GitHub Releases](https://github.com/neotions/birch/releases) for published archives.

## Release notes
Entries record their own scope; the list is not a claim of public tags or archives.

| Note | Record |
| --- | --- |
| [0.6.8](DANGEROUS_CAVERN_0_4_8.md) | Between Two Flecks, travel items, grouped settings, title text and held item rendering |
| [0.6.7](DANGEROUS_CAVERN_0_4_7.md) | Field equipment, item stacks, water exits, walking motion and Linux dedicated hosting |
| [0.6.6](DANGEROUS_CAVERN_0_4_6_RELEASE.md) | Camera sequences, liquid queries, key bindings and the new Birch Brook |
| [0.6.5.1](DANGEROUS_CAVERN_0_4_5_1.md) | Terrain memory, slower leveling and Ranger changes |
| [0.6.5](DANGEROUS_CAVERN_0_4_5.md) | The Swallow, custom hotbars and resident schedules. [Previous combat update](DANGEROUS_CAVERN_0_4_3.md) |
| [0.6.4.1](DANGEROUS_CAVERN_0_4_2_1.md) | Cavern 0.4.2.1 with the Fishery streaming fix, crash reports and night water |
| [0.6.4](RELEASE_0_6_4.md) | Into the Dark, water and cave lighting, Sunken Cathedral, permanent equipment and High Water |
| [0.6.3](RELEASE_0_6_3.md) | Cavern 0.4.1 with improved steps, sensitivity controls, co-op names and wand audio |
| [0.6.2](RELEASE_0_6_2.md) | Cavern 0.3.1: one presentation for solo and co-op, client prediction and interpolation |
| [0.5.8.3](RELEASE_0_5_8_3.md) | Equipment slots, secondary action timing and standalone ability badge |
| [0.5.8.2](RELEASE_0_5_8_2.md) | Local save-slot primitive; Cavern XP on restart |
| [0.5.8.1](RELEASE_0_5_8_1.md) | Standalone Cavern, native time console and XP, Peaceful Realm water |
| [0.5.7.2](RELEASE_0_5_7_2.md) | Hit proc resolution and critical feedback |
| [0.5.7.1](RELEASE_0_5_7_1.md) | Audit remediation, round two and re-review checklist |
| [0.5.7](RELEASE_0_5_7.md) | Audit remediation, Phase 1 and matched minimap benchmark |
| [0.5.6.1](RELEASE_0_5_6_1.md) | Birch 0.5.6.1: documentation only |
| [0.5.6](RELEASE_0_5_6.md) | Birch 0.5.6 Alpha: Gameplay HUD readability |
| [0.5.5.0](RELEASE_0_5_5_0.md) | Birch 0.5.5.0 Alpha: Mountain Vista |
| [0.5.4.1](RELEASE_0_5_4_1.md) | Birch 0.5.4.1 Alpha: Mountain Vista prop plane |
| [0.5.4](RELEASE_0_5_4.md) | Birch 0.5.4 Alpha |
| [0.5.3.1](RELEASE_0_5_3_1.md) | Birch 0.5.3.1 Alpha |
| [0.5.3](RELEASE_0_5_3.md) | Birch 0.5.3 Alpha |
| [0.5.2.1](RELEASE_0_5_2_1.md) | Birch 0.5.2.1 Alpha: Dangerous Realm |
| [0.5.2](RELEASE_0_5_2.md) | Birch 0.5.2 Alpha |
| [0.5.1.0](RELEASE_0_5_1_0.md) | Birch 0.5.1.0 Alpha |
| [0.5.0.0](RELEASE_0_5_0_0.md) | Birch 0.5.0.0 Alpha |
| [0.4.9.4](RELEASE_0_4_9_4.md) | Birch 0.4.9.4 Alpha |
| [0.4.9.3](RELEASE_0_4_9_3.md) | Birch 0.4.9.3 Alpha: Per-entity aggro |
| [0.4.9.2](RELEASE_0_4_9_2.md) | Birch 0.4.9.2 Alpha: Behavior API |
| [0.4.9.1](RELEASE_0_4_9_1.md) | Birch 0.4.9.1 Alpha: Night Shade observation |
| [0.4.9](RELEASE_0_4_9.md) | Birch 0.4.9 Alpha: Animation foundation |
| [0.4.8.1](RELEASE_0_4_8_1.md) | Birch 0.4.8.1 Alpha: Laboratory Explosion Chamber |
| [0.4.8.0](RELEASE_0_4_8_0.md) | Birch 0.4.8.0 Alpha: Objectives |
| [0.4.7.4](RELEASE_0_4_7_4.md) | Birch 0.4.7.4 Alpha: item interfaces |
| [0.4.7.0](RELEASE_0_4_7_0.md) | Birch 0.4.7.0 Alpha |
| [0.4.6.1](RELEASE_0_4_6_1.md) | Birch 0.4.6.1 Alpha |
| [0.4.6](RELEASE_0_4_6.md) | Birch 0.4.6 Alpha: Hit Lane |
| [0.4.5.3](RELEASE_0_4_5_3.md) | Birch 0.4.5.3 Alpha: builds and prereleases |
| [0.4.5.2](RELEASE_0_4_5_2.md) | Birch 0.4.5.2 Alpha: Anti-aliasing |
| [0.4.5.1](RELEASE_0_4_5_1.md) | Birch 0.4.5.1 Alpha: Shovel and item attributes |
| [0.4.5](RELEASE_0_4_5.md) | Birch 0.4.5 Alpha: World foundation |
| [0.4.4](RELEASE_0_4_4.md) | Birch 0.4.4.1 Alpha |
| [0.4.3](RELEASE_0_4_3.md) | Birch 0.4.3 Alpha · Events Update |
| [0.4.2](RELEASE_0_4_2.md) | Birch 0.4.2.1 Alpha |
| [0.4.1](RELEASE_0_4_1.md) | Birch 0.4.1 Alpha |
| [0.4.0](RELEASE_0_4_0.md) | Birch 0.4.0: The Player Update |
| [0.3.4](RELEASE_0_3_4.md) | Birch 0.3.4-alpha |
| [0.3.3](RELEASE_0_3_3.md) | Birch 0.3.3-alpha |
| [0.3.2](RELEASE_0_3_2.md) | Birch 0.3.2-alpha |
| [0.3.1](RELEASE_0_3_1.md) | Birch 0.3.1-alpha |
| [0.0.2](RELEASE_0_0_2.md) | Birch Alpha 0.0.2 |

## Research and historical shelf

- **Weather:** [Rainwatch Bend solo demo](RAINWATCH_BEND.md) · [Cloud measurements, native sky comparisons and weather design](BIRCH_WEATHER_RESEARCH.md).
- **Dangerous Cavern:** [Knockwater Cave](DANGEROUS_CAVERN_KNOCKWATER_CAVE.html) · [Playtest evidence](KNOCKWATER_PLAYTEST.md) · [Game guide](../games/dangerous_cavern/README.md) · [Host a friend](../games/dangerous_cavern/HOSTING.md)
  proposes a new first dungeon with an optional hunt at the Fishery and a
  deeper boss guarding the Upfall. Includes concept art, route and encounter
  maps, and a pacing model.
- **Worlds:** [terrain file proposal](BIRCH_WORLD_RESEARCH.md), [early native design](NATIVE_WORLD_DESIGN.md),
  [distant terrain experiment](DISTANT_TERRAIN_EXPERIMENT.md), [terrain/noise](TERRAIN_NOISE.md),
  [World expansion](WORLD_EXPANSION.md), [Crossroads and garden](CROSSROADS_GARDEN.md),
  [Hazardous Realm](BIRCH_HAZARDOUS_REALM_RESEARCH.md).
- **Gameplay and presentation:** [BitTitan pilot sound, sights and hit feedback](research/bittitan/README.md),
  [hit queries](BIRCH_HIT_QUERIES_RESEARCH.md),
  [item attribute proposal](BIRCH_ITEM_ATTRIBUTES_RESEARCH.md), [movement slide](BIRCH_MOVEMENT_SLIDE_RESEARCH.md),
  [voxel burst research](BIRCH_VOXEL_BLAST_RESEARCH.md), [mob AI](BIRCH_0_5_3_MOB_AI_RESEARCH.md),
  [sound proposal](RELEASE_0_3_4_PROPOSAL.md), [Descent boss proposal](DANGEROUS_CAVERN_BOSS_PROPOSAL.md), [lighting](LIGHTING.md),
  [voxel textures](VOXEL_TEXTURES.md), [surface style research](BIRCH_SURFACE_STYLE_RESEARCH.md),
  [optional shadows, blur and blending](BIRCH_OPTIONAL_EFFECTS_RESEARCH.md), [type shortlist](BIRCH_TYPOGRAPHY.md).
- **History and portability:** [0.0.1 architecture](ARCHITECTURE_0_0_1.md),
  [0.0.1 verification](VERIFICATION.md), [earlier docs audit](DOCUMENTATION_AUDIT.md),
  [frame manuscript](ANATOMY_OF_A_BIRCH_FRAME.md), [browser adapter](WEB_WORLD.md),
  [third-party notices](THIRD_PARTY_NOTICES.md).

Update active commands and contracts with the behavior they explain. Add dated
evidence to the release note, not to evergreen headings. Archive old claims
rather than silently rewriting measurements. Link to the canonical page
instead of making another copy in the wiki.

- [Birch 0.5.8.4 / Dangerous Cavern 0.0.5](RELEASE_0_5_8_4.md)
