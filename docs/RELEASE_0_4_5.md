# Birch 0.4.5 Alpha: World foundation

**Try it in The Laboratory.** From spawn, head left through the west opening by the main hall into the jump-lane side. Follow the **Terrain seam** marker on the map to the **Terrain seam control**. Aim at the control and press **F** (controller **X**). The gold barrier rises from both sides of the same column boundary. Press again to lower it. **F3** shows the committed terrain revision; pulling the separate partition control does not change it. If somebody enters the space before a raise can commit, the request is rejected instead of trapping them. The old Environment-room partition is still a separate moving entity, not a terrain edit. Captured left-click continues to use the selected item.

## What changed

- Terrain has three deliberately different queries: exact loaded cells for contact and interaction, cartography for the map, and exterior coverage for distant terrain. In the Lab, the navigation map shows the basin; an exterior view is allowed to show the roof. A moving partition is a physics body and is neither surface. An unavailable cell is not air.
- The existing procedural terrain producer feeds one bounded near-column compiler. Meshing and collision use the same resolved palette, exact cells and one-cell neighbor border. Small edits are sparse, session-local overrides, so editing a seam does not overwrite untouched procedural terrain. On the player's fixed tick, only a fully staged local replacement is published. It keeps the old floor under the player until then, checks current occupancy, and rejects old or stale worker inputs.
- The Lab fixture is game data using the engine API, not a rule inside the renderer. Mini, Peaceful Realm, Mountain Vista, and The Laboratory use the same engine capabilities; presentation is chosen separately. Fabric's bounded World continues to work through its existing API.

## Deliberate limits

The map and exterior products describe the immutable base at their declared fidelity; the current near-terrain edit is not a terrain-map redraw or permanent roof change. Edits to the flowing creek's live simulation domain are refused. No world-save format, network compatibility, or new mandatory on-disk pack is introduced. See [World research](BIRCH_WORLD_RESEARCH.md) for the workload and benchmark gates a future packed provider needs to pass.

## Design and verification

The World source answers base-material and bounded map queries independently of residency. The current column producer fills a 64×64 column and its 66×66 one-cell sampling footprint in bulk. An immutable sparse overlay retains up to 8,192 changed cells per mount; reverting to base discards the override. A transaction checks at most 128 cells and 16 affected build columns, then uses the existing bounded worker queue and upload/shape budgets. The current streamed reader distinguishes outside the playable domain, not resident, and known material (including air). It never makes missing contact traversable.

Regression coverage includes a retained floor during an in-flight edit, an actor entering after preflight, x=63/64 plus the unchanged x=66 sentinel, retire/reload, a delayed old nonempty result after explicit collider removal, an alternate signed exterior provider, and an offscreen Vulkan pixel test that sees the old terrain until the replacement commits. These are correctness tests, not a frame-time or storage-speed claim. Keep release testing separate from the subsequent native pack comparison.

**Follow-up stress gate:** repeatedly stream columns in and out while toggling the static seam fixture, and track Jolt broadphase maintenance separately from resident shape bytes. Existing streaming does not periodically rebuild the broadphase tree; stable live shape counts do not prove stable internal node counts. The bounded regression above is not a claim about indefinite high-churn sessions.
