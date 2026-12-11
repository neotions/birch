# Birch 0.6: implementation handoff

**Scope:** turn the existing networking research into an implementation brief. This is not an instruction to start a coding agent, deploy a server, pick a production transport, or publish a release.

**Start here:** [Engineering Standards](ENGINEERING_STANDARDS.md), [Project Direction](PROJECT_DIRECTION.md), [local instance support](RELEASE_0_5_8_4.md), and [the boundary remediation handoff](BIRCH_ENGINE_GAME_BOUNDARY_HANDOFF.md). The [original Birch 0.6 netcode research](https://chatgpt.com/library?file_id=libfile_fde3_f-3bba7e35d00481919272259af527af80_d72f6d2bac388191889862fdef88bbef&account_id=personal) is the longer rationale. The newer Switchyard stress findings below amend its suggested build order; they do not reopen transport research.

## What we already know

The first Switchyard prototype was a tiny headless game using Birch entity/event APIs and two clients over localhost TCP. It was kept out of Dangerous Cavern. The initial run reported 850 checks: one winner on a contested action, the same public lamp state for both players, private charge visible only to its owner, and no double application after retry. The follow-up reported 7,200 seeded steps passing, but all ten delayed-message trials showed one peer's partial message could hold up the other. That was a shortcut in the toy host loop, not a measured engine limitation.

The next pass ran 160 sessions across eight impairment and host-pause cases. Contested rounds still had exactly one winner and duplicate effects did not occur. The important failures and limits:

| Observation from the prototype | Requirement for 0.6 |
|---|---|
| A dropped success reply followed by a retry returned “duplicate,” leaving the player unsure whether they succeeded. | Retain and replay the original committed result for a bounded window. “Already seen” is not enough. |
| Waiting for a partial TCP frame stalled another peer. | Frame per peer without blocking simulation; bound incoming work, outgoing queues and catch-up. |
| The later click won 20/20 asymmetric-delay trials when it completed first at the host. | Document arrival-order bias. Same-tick tie rules remove socket-order preference, not latency itself. |
| After an artificial pause, 20/20 runs drained 32 queued reads plus one action and its retry. | Use as a toy recovery result only. It does not measure internet packet loss, capacity, or six-player Patelserver performance. |

Evidence above is from the prior session and 0.6 research activity, not a rerun. The Switchyard source/trace bundle was not found in the Windows checkout during handoff authoring. Recover the original if available before claiming exact reproduction; do not use the toy as production code by default.

## First agent assignment: one pickup, one authority, two actors

**Deliverable:** a small native C++20 headless acceptance harness backed by a real Birch pickup rule. First use an in-process queue and one authoritative world with two actors. Then, in a separate change, let two loopback processes drive exactly that path. Do not begin by putting sockets in Cavern or by rewriting the world runtime. Leave the contested mount/seat transition for John to co-design or write after this proves the shared pattern, as noted in Project Direction.

1. Trace the actual path through [WorldPlay::tick](../engine/src/world_play.cpp), [WorldPlay::take_world_item](../engine/src/world_items.cpp), [entity handles](../engine/include/birch/entities.hpp), and [gameplay fact/command dispatch](../engine/include/birch/gameplay_rules.hpp). The current pickup helper is single-player. It gets the actor from `player_`. Identify the state that really needs per-actor ownership and leave the existing single-player path working through the same explicit rule. A private test-only pickup implementation or one `WorldPlay` world per peer doesn't count.
2. Define the smallest typed registration seam. A game registers `Pickup` and supplies an authoritative handler and, where needed, an audience for emitted state. Prefer explicit C++ registration or a wrapper such as `host_command(...)`. A decorator or macro can be syntax later, only if it clarifies an enforced contract. The connection/session supplies the actor; a client cannot put an actor ID in its request and gain authority over it. Use an actor/session/world context separate from the payload.
3. Resolve the accepted intent on the simulation owner. Validate the target lifetime and world, availability, actor eligibility, and actual reach against ready authoritative world state. Only then commit the pickup and inventory transfer once. Both clients see the item leave shared world state; only the winner sees the private inventory result. A late join reconstructs current committed state rather than replaying reward events. Use one logical mutation; presentation can show a receipt and a snapshot without applying it twice.
4. Characterize single-player through the same rule, then run two actor fixtures: same-tick contested pickup, stale target after despawn, out-of-range request, different instance/visit, loss of acknowledgement, repeated request and late join. Use seeded ordering cases for repeatability. Keep the harness small and understandable enough for John to modify. Report what changed, what did not, and the exact command and results before expanding the scope.

```mermaid
sequenceDiagram
    participant C as Client
    participant I as Birch session ingress
    participant T as Authoritative tick
    participant G as Registered game rule
    C->>I: Pickup intent with request ID and target
    I->>T: Complete request plus bound actor and visit
    T->>G: Validate current world and actor state
    G-->>T: Commit result or reject without mutation
    T-->>C: Original receipt on first send or replay
    T-->>C: Public item state and permitted private state
```

## Contracts to preserve

**Authority and audience.** The host is the referee, not just a relay. It owns committed movement, entity lifetime, hit outcomes, health, costs, loot, and instance membership. The client owns local camera/settings and can later predict local movement or start cancellable animation. Predicted effects never spend mana or apply damage. Cavern describes game actions, fields and policies; Birch supplies delivery, session binding, ordering and replication. Keep write authority separate from audience: public chest state, owner-only inventory/resources, omitted server state. Default omitted unless explicitly declared. Use stable network IDs and world/instance incarnation or generation; never expose recyclable local registry indices alone.

**Ordering and receipts.** Complete requests are admitted to a bounded host tick queue. A tick uses a cutoff and processes commands in a documented order; every command reads the state left by the previous one. No ordering by connection age, first byte or client wall clock. For requests eligible in the same host tick, use a deterministic tie policy that does not permanently prefer the first socket, such as rotating priority, with per-peer FIFO for its own ordered actions. Do not wait for a hypothetical older request. Define the difference between admitted, rejected and queued-for-next-tick. A bounded receipt cache is scoped to the server-bound actor/session and command identity; check that an accepted retry has the same action/payload and return the original outcome, not another commit. If the receipt has expired, give an explicit resync/unknown result without treating the same ID as a new action. Define a monotonic retirement policy so replay of an evicted ID cannot double-award.

**Independent progress.** A partial frame, slow reader, large initial snapshot or overloaded queue on one peer cannot block unrelated accepted work. Separate reliable committed actions and receipts from supersedable movement. Meter join/terrain traffic independently when it exists; drop stale cosmetics. Bound bytes, work and queue age, with explicit recovery outcomes for overload. Record when a command arrives, is admitted, and commits; report p95/p99 tick, oldest queue age, command confirmation time, snapshot age/underrun, and per-peer bytes. Keep trace buffers bounded and test from loopback or authorized LAN only. No server exposure in this assignment.

**Instances and terrain.** [Local transfer](../engine/src/world_transfer.cpp) is prior art, not multiplayer authority. Later, the host prepares a shared destination snapshot and relevant collision bases, validates membership, and publishes one new visit/incarnation. Old-visit intents do not execute in the new room; an already committed retry can return its original receipt without moving the actor again. Keep progress and entity state once per shared instance, not once per connection. Stream voxel state and revisioned deltas, never meshes. Distinguish unknown collision from empty space, and install dependent terrain/collision edits coherently before predicting across them. A seed can help reproduce immutable base terrain; it is not an authoritative run state or substitute for a join baseline.

## Build order after the first proof

| Gate | What's in | Do not add yet |
|---|---|---|
| A. Actor-scoped pickup and headless loopback | Real same-rule pickup, two actors, public/private projection, receipt replay, tick fairness, isolated peer I/O and bounded queues. | Cavern multiplayer menu, mesh changes, second server stack. |
| B. Two Windows clients in the Lab | Independent movement, lever/lamp, contested item; add one revisioned terrain edit and a late join when the earlier cases pass. Keep seat handoff separate and pair with John on it. | Rollback physics, MMO shard, permanent world saves. |
| C. One Cavern co-op path | Two players enter the same ready instance, fight a small live encounter, collect its authoritative reward and exit without item/XP duplication. Use existing Cavern rules, including global hit/XP ownership. | Generated portal progression, PvP rewind, full dungeon overhaul, accounts and social features. |
| D. Measure six before sizing | One headless process, one party, staged LAN then authorized remote test. Measure tick under movement/combat and loading, process memory, bytes per peer and real network conditions. | Infrastructure purchases, public ports, a throughput claim from toy TCP tests. |

Use 120 Hz simulation and 20 Hz snapshot targets as baselines, not release promises. At 120 Hz the tick envelope is approximately 8.33 ms. Measure tail latency, missed budget, and play feel rather than assuming CPU or RAM is the bottleneck. Keep local presentation responsive; compare interpolation/prediction only after authority is correct. For initial impairments reuse the original matrix ideas: asymmetric delay, jitter, burst loss, duplicated actions, a partial read, slow consumer, lost reply, and an artificial host pause. Label modeled impairment, actual transport measurements, and human play separately.

Native C++20 server first so collision, movement and action semantics remain shared. The earlier paper shortlists GameNetworkingSockets for a later transport spike; it is not a dependency decision. Use explicitly encoded fields and versioned, bounded messages, not dumps of C++ struct memory. TCP is useful for the loopback harness, not proof it's right for live movement. Ordinary gRPC remains an option for auxiliary RPCs, not a requirement for the simulation. No Go/Rust auxiliary service, accounts, Discord, matchmaker, or friends API for 0.6's first slice. A code boundary is sufficient until an auxiliary feature actually needs its own lifetime.

## Operating rules and handback

Use John's existing Windows checkout and canonical Release location; no worktrees. Verify the agreed local Codex model/effort before coding; stop and report if it is not available. Check the [source-closure issue](BIRCH_ENGINE_GAME_BOUNDARY_HANDOFF.md) before choosing a branch or claiming a reproducible build. Boundary cleanup can proceed separately; do not grow game-policy branches in the shared host to unblock netcode. Keep source local; don't stage, push, deploy or alter real profiles without the applicable authorization.

Return the proposed registration shape and real code path, the exact verified baseline, a small source diff, acceptance commands/results, representative measured timing under impairment, and unresolved tradeoffs. Include a failing-before/passing-after case where feasible. For the first review, show John the picker transaction and the two actor results so he can help write the next rule. Do not label a headless fixture “playable multiplayer.”
