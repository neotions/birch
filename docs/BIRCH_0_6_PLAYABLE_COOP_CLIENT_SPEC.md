# Dangerous Cavern: playable multiplayer client

**Status:** Historical spec for the retired co-op prototype. Its menu, CLI, and test routes have been removed. Co-op is unavailable pending integration with the authored Dangerous Cavern campaign.  
**Baseline:** `birch-0.6-netcode` at `48a87a1` (Birch 0.6.0, Dangerous Cavern 0.2.0). Recheck the tip before implementing. Extends the [game integration handoff](BIRCH_0_6_GAME_MULTIPLAYER_HANDOFF.md) and [engine handoff](BIRCH_0_6_NETCODE_HANDOFF.md).

## 1. Goal and first milestone

Run one headless Dangerous Cavern server and two interactive Windows game windows on one PC. The players join as guests, see each other move in Birch Brook, enter Wren’s Shelf together, fight the same guardian with normal controls, open one shared chest, and return. This is a specific co-op route, not a promise that the entire campaign supports co-op. The normal single-player launch must continue to work unchanged.

**The server already exists.** At baseline, `dangerous_cavern.exe --coop-host` runs the authoritative world and accepts localhost connections. `--coop-join` completes admission, prints the result, and exits. Headless tests exercised real game rules over loopback. They did not run two player-facing game windows. Keep the server and the protocol; build the interactive client and any narrowly scoped capabilities it actually needs.

## 2. Player flow

1. From the title screen choose **Co-op**, then **Host Local** or **Join**. Host Local starts one headless local host and joins it through the same client path as the second player. Join accepts an invite and stays in the game window. An explicit diagnostic mode may preserve the old join-and-exit smoke check; it must not be what the player-facing Join button calls.
2. Show **Connecting → Loading Birch Brook → In game**. Never hand over input until the client has a control grant, a current snapshot, and a ready local view of that zone. Reuse the existing loading screen and input bindings. Show actionable errors for incompatible builds, refused invites, connection failures, or a failed load. The UI stays responsive and Cancel returns to the menu.
3. Both get a known test loadout using the existing weapon and input rules. No class balancing in this milestone. Both can move independently, turn, see one another, fight and use **F** on the chest when the prompt appears.
4. Esc opens the local menu; it does not stop the host simulation for the other player. A client can leave without ending the other player's session. Stopping an owned host is a separate, clearly labeled action.
5. On connection loss show **Reconnecting** and stop sending new gameplay commands. A valid resume reattaches to the same actor and reconciles pending actions. If the grace window expires, return to Join with an explanation. Do not silently start a new character or drop into single-player.

## 3. Responsibilities and data flow

```mermaid
flowchart LR
    A["Window A: input, camera, HUD"] -->|Typed intent| H["Existing headless Cavern host"]
    B["Window B: input, camera, HUD"] -->|Typed intent| H
    H -->|Shared snapshots and A's private state| A
    H -->|Shared snapshots and B's private state| B
```

| Area | Owner | Requirement |
|---|---|---|
| Transport, admission, scheduling | Birch | Reuse session transport, per-peer queues, host tick, control grants, visit IDs, bounded receipts and public / owner-private delivery. No Cavern enums or rules in engine code. |
| Movement and world state | Host | Add actor-scoped movement input and replicated pose if missing. Use the shared Birch motor/collision path where applicable. The host chooses the actor from the connection grant and steps authoritative simulation once at the configured cadence, independent of client count. Use a monotonic tick schedule; frame rate and a fixed sleep alone are not timing guarantees. |
| Combat, travel, XP, loot | Cavern host | Reuse Cavern rules and confirmed-hit path. Host resolves hits, health, clearance, chest/key and XP. Clients cannot award loot or write XP. Don't duplicate these rules in renderer, zone code, or UI. |
| Cameras, animation, entities, HUD | Cavern client using Birch rendering/UI | Render the other player and host-owned enemies, chest state and travel transitions from snapshots. Local look and presentation can respond immediately; interpolate remote poses, and reconcile local movement against host state if predicted. Never predict rewards. |
| Session and saves | Game/app | Guest and resume state is separate from normal single-player saves. Do not persist session loot into single-player profiles. No Discord requirement. |

### Required client/host contract

- **Control:** Carry the current visit, control generation, and appropriate monotonic sequences through the existing envelopes. Route move/look to the actor’s input state. Movement is supersedable; bound queued input, coalesce superseded state without dropping gameplay edges, and neutralize held controls on focus loss, timeout, travel, or disconnect. A menu must not keep a client running forward.
- **Commands and receipts:** Attacks, interaction, and travel requests use reliable results. A retry of the same action keeps its original ID and payload; use the cached receipt or authoritative resync rather than applying it again. Don't flash hit/loot confirmation twice when a reply is replayed. A stale visit or control grant cannot perform a new action.
- **Views:** Shared snapshots need stable entity IDs, zone/visit and ordered snapshot versions, visible actor poses, enemy state and chest/key state. Owner-only fields include that actor’s health/resources for their HUD, inventory, XP, and private rewards; never send another actor’s private payload. Client snapshots replace/reconcile the view; don't simulate a second authoritative Cavern world inside each game window.
- **Travel:** The host keeps one shared encounter state. Coordinate a party transition only when the authoritative destination is ready and the chosen client-loading/readiness policy is satisfied. Document the condition and timeout; keep players out of undefined zones, and discard previous-visit rendering and fresh intents. Return and re-entry do not reset the chest or repeat rewards.
- **Threading:** The current `SessionLoopbackClient` has timed/blocking calls. Run network I/O off the SDL/render loop with bounded queues and clean cancellation/teardown, or add an equivalent generic nonblocking client seam. Apply received view updates on the game thread. Instrument queue depths, tick time and input-to-confirmation latency; report measurements as localhost results only.

## 4. Implementation order and source anchors

1. **Connect and render the same place.** Start at [Cavern main](../games/dangerous_cavern/main.cpp), [co-op session and projections](../games/dangerous_cavern/coop_session.hpp), [session transport](../engine/include/birch/net_loopback.hpp), and [session scheduler](../engine/include/birch/net_session.hpp). Build the Cavern-owned client runtime around the existing rendering path. Inspect current projections before adding fields; the existing chest/attack/travel rules alone do not wire up actor movement or remote rendering.
2. **Complete one play loop.** Connect input, actor-scoped movement, visuals, combat and interaction feedback. Reuse [dungeon rewards](../games/dangerous_cavern/dungeon_rewards.hpp). Verify the default HUD/controls and both views, not just host counters.
3. **Verify recovery and regressions.** Build in the normal Windows Release folder. Keep [the existing headless acceptance suite](../tests/cavern_coop_acceptance_tests.cpp), add only missing focused coverage, then run the interactive acceptance below. Keep localhost as the default bind. After localhost passes, a separate LAN gate may enable explicit interface binding and verify two actual PCs; no automatic firewall changes, public endpoint, or account work.
4. **Port only proven generic pieces to BitTitan later.** Its pilot/match rules and visuals belong to BitTitan. No parallel rewrite, no merges or pushes as part of this spec, and no changes to another agent’s in-flight work without coordination.

## 5. Acceptance: what “playable” means

| Check | Pass condition |
|---|---|
| Actual entry point | Two ordinary Windows clients join one host using menu controls. Both remain responsive and playable. Normal single-player still launches and loads its own save. |
| Two distinct players | Move A, then B. Each sees the other’s motion; both stop when input stops. Pause or unfocus A; B keeps playing. Show evidence from both windows. |
| Combat and feedback | Both can hit the same guardian through normal input. Confirmed hits show readable feedback. Guardian health agrees across views; XP matches each player’s effective damage, not the other player’s. |
| One shared chest | Clear the room, see the F prompt in both windows, interact through the UI. Both see the same open chest; party key increments once. Retries don't duplicate rewards; a failed full-bag bonus grant remains claimable. |
| Leave and return | Return to Birch Brook and re-enter. Cleared state, chest and key persist. No previous-zone actors or effects remain in the new view. |
| Resume and failure | Reconnect one client within grace after a lost confirmation. Same actor and current state return, the other player keeps playing, and rewards aren't repeated. Refused join or expired resume exits cleanly to the menu. |
| Evidence | Record exact commit, executable and automated results; include a short two-window interactive capture without editorial overlays. Do not count scripted snapshots or headless passes as a desktop playtest. |

**Out of scope:** WAN/public hosting, Discord and durable accounts, persistent cross-host characters, matchmaking, full dungeon/portal progression, and BitTitan gameplay. The first release decision is based on how the two-window Cavern loop plays, not on adding more services.
