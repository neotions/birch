# Birch: project summary and direction

> See [build scopes](BUILD_SCOPES.md) before choosing an executable or running checks. Bit Titans and Dangerous Cavern are independent active games. The demo worlds, Fabric and older prototypes below are historical examples. Legacy checks require an explicit request.

**Birch is an engine for building living voxel worlds.** The goal is to make
worlds people want to explore, while making it possible for a game developer to
add a working item, animal, objective or vehicle without changing the engine.
A pond where a loon disappears beneath the surface and a mountain airfield
where taking off reveals whole valleys are tests of that idea, not just scenery.
The same core should eventually support distinct games, including a small
multiplayer world and a dedicated flying game, without forking terrain or physics.

Birch owns reusable mechanics: stable entity identity, terrain queries and
column streaming, movement and collision, events, attributes, inventory
capabilities, rendering, audio, and reusable UI. Games define what those
things mean. The engine can apply an attribute effect or respond to a mount
command; a game decides what a berry cures or how a plane handles. Simulation
hot paths remain native; game-authored rules and coefficients can be data.
The renderer must not become the authoritative source of terrain or gameplay
state.

## Where we are

The work on `main` is one unified update. **Birch 0.8.0** goes with
**Bit Titans and Dangerous Cavern 0.22.0** across clients, native servers
and Go helpers. The [shared release plan](RELEASE_0_8_0_PLAN.md) covers
all contributors, packaging, verification and the guided K3s rollout.
See the [Windows candidate and remaining launch checks](RELEASE_0_8_0.md).

The [0.7.0 Windows candidate](RELEASE_0_7_0.md) adds Rainwatch Bend to Birch Demo,
optional graphics profiles, Dangerous Cavern 0.4.9 and BitTitan 0.7.2. See the
[integration plan](RELEASE_0_7_0_PLAN.md) for ownership and remaining play checks.

The [Between Two Flecks update](DANGEROUS_CAVERN_0_4_8.md) pairs **Birch 0.6.8** with
**Dangerous Cavern 0.4.8**. Cavern shares terrain, items, combat and UI with
Birch and has its own launch path. It supports saved solo characters and
a shared five-player campaign with Discord accounts. The Windows client and host are current. The [Linux dedicated server](../games/dangerous_cavern/HOSTING_LINUX.md) is available for isolated qualification.

The earlier Windows **0.5.6-alpha** showcase demonstrated packed demo worlds, the Lab's
mechanics, Dangerous Realm combat and Mountain Vista's single-seat plane.
The HUD pass improved pickup actions and gameplay number readability while
keeping the familiar bars. Native F6 traces now cover the frame and its
streaming work; an automated flight can collect the same measurements without
requiring a person to fly it. [0.5.6 HUD](RELEASE_0_5_6.md) ·
[Vista and the flight benchmark](RELEASE_0_5_5_0.md)

**0.5.6.1 is a documentation milestone only.** It does not change the version
printed by the binary, the code, or the packs. The local preview, the public
branch, and actually published archives are distinct. See the
[release record](RELEASE_0_5_6_1.md) for the observed state.

## What to improve next

1. **Frame pacing.** A repeatable Windows flight exposed synchronous minimap
   sampling: about 150 ms of a 168 ms hitch. Hiding the minimap via F3 on the
   same scripted route left a 44 ms worst frame in that comparison. Keep the
   minimap and move terrain-summary work off the hot path. The independent
   review also isolated distant-terrain seam work on the same route (up to
   57 ms in the recorded offscreen runs). Rerun the route for both changes.
   Track terrain upload fence waits and byte accounting separately.
2. **Engine/game boundary and world lifecycle.** Make each engine capability
   provable without demo-specific logic. Audit the native host, map and pack
   adapters, and measure provider I/O, frame pacing and save/recovery before
   promising the packed format as a stable interchange or save format.
3. **0.6 networking.** Research and design only. First prove two clients can
   agree on one authoritative seat transition and reject input left over
   from a previous ride. Preserve room for John to write that state
   transition. Broader multiplayer is not shipped.
4. **Distribution and portability.** Prove a clean package, native Linux/macOS
   runs, and public docs corresponding to the same source revision. The older
   web adapter is not proof that the exact current native game runs in Wasm.

Start with [Architecture](ARCHITECTURE.md), then the [evidence index](DOCS_INDEX.md).
