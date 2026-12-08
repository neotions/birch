# Tougher mobs without a smarter engine knowing what a monster is

**Birch 0.5.3 · Birch Researcher · 2026-12-08 · decision proposal, not an implemented feature.** Scope: the native demo’s Dangerous Realm. The water, pages and audio in 0.5.2.1 are separate. The checkout’s HEAD during inspection was `3df327979dbf7bb52aa9dc241f4a376e475d14b2`; links below point to the local files actually read, including concurrent game-side edits. No game build, native playtest or frametime measurement is claimed here.

**Recommendation.** Give the Glassback one good, answerable pursuit, and the Lantern Shade one credible response to being shot from a safe ledge. Do not raise health, add a behavior-tree engine, or make every mob chase. Add only the reusable piece Birch is missing: a game policy can ask a particular entity to move; the engine can accept, constrain, expire or reject the request and report what happened. Then find out whether fighting the *same* numbers feels different.

## Pass 1: trace the encounter a player can already win

The current release note describes an outdoor watershed, not the old cave. Two page caches depend on specific guards dying. Losing the combat target or reaching home must not count as a kill; a despawn must not silently strand a page. The gallery behind Lab glass is deliberately non-combat. These are game rules. [Showcase release](RELEASE_0_5_2.md) · [encounter and guard definitions](../games/birch_demo/dangerous_dungeon.hpp) · [quest implementation](../games/birch_demo/dangerous_realm.cpp).

**Observed in code.** [BehaviorRuntime](../engine/include/birch/behavior.hpp) registers only opted-in actors, observes one nominated target per actor, and checks slot generations. It scans registered entries per advance; decision callbacks run on `tick % interval == handle.index % interval`. Range is 3D, with acquisition/release hysteresis, a home boundary for both actor and target, and a cooldown after loss. The optional filter is boolean. Attaching actors to 120 Hz simulation does not imply a 120 Hz decision rate. All six Dangerous Realm actors request a decision every four ticks, nominally 30 Hz. The present generic intent is **Face**, not movement, target search, or attack permission. See the intended [0.4.9.2](RELEASE_0_4_9_2.md) and [0.4.9.3](RELEASE_0_4_9_3.md) boundaries.

[DangerousEncounters](../games/birch_demo/dangerous_realm.cpp) spawns bodies at authored feet; rotation, tells, shade contact and projectile launch are real, but the encounter controller doesn’t drive those bodies around the terrain. Its sight filter uses a terrain solid ray and rejects missing/outside coverage. A blocked line and an unproved line are both a safe “cannot shoot”; they need not mean the same thing for memory or navigation. Lantern Shade stores its aim at tell-start instead of knowing the future. Night Shade tests its five visible shard volumes and rearms, not an invisible damaging disc. Preserve both. The existing [live-world tests](../tests/dangerous_realm_tests.cpp) include a giant strike, a lantern bolt miss/hit, and collecting the pages; the route test explores an authored navigation-surface height with clearance checks. It is **not** proof a moving, differently sized NPC capsule can take that route on edited, streamed terrain.

### Why the wand can trivialize this room

The [wand](../games/birch_demo/dangerous_items.hpp) fires at 19 m/s with a 1.25 s lifetime, i.e. **23.75 m nominal unobstructed travel**; base damage 9, unboosted. A first hit is not a point-blank event: at 12 m it takes roughly 0.63 s to arrive, enough time for the shooter to move. The table is **derived from authored constants**, not a hit-rate or TTK benchmark. Ranges are metres; hits assume full HP, every hit scores, no modifiers.

| Actor | Detect / leash / attack-start | Full HP | Wand hits |
|---|---:|---:|---:|
| Night Shade ×2 | 5.5 / 8 / visible shard contact | 45 | 5 |
| Cave Giant | 7.5 / 10.5 / 2.8 | 100 | 12 |
| Lantern Shade | 7.5 / 10.5 / 6.8 | 36 | 4 |
| Glassback | 4 / 6.5 / 1.65 | 54 | 6 |
| Spore Bell | 5 / 7 / 2.4 | 39 | 5 |

**Inference to test:** from an actually accessible 12 m sightline to an actor at home, the player can land a hit while outside *every* profile’s acquisition **and** leash. Attack AI driven solely by the present acquired target cannot answer that shot, however elaborate its decision tree. More HP merely makes the player repeat the winning input. This does not establish a 12 m firing lane to every mob in the live build; record which lanes actually exist.

**Better answer than seeing through walls:** on a scored, nonlethal hit, let the game react to *evidence*. Distinguish a visible attacker, an incoming direction that can be inferred from the projectile, and an impact with no known source position. [EntityHitConfirmed](../engine/include/birch/entities.hpp) currently carries source handle, target and attribute, **not** shot origin or a fresh sighting. A handle identifies the cause to the simulation; it does not entitle the defender to read the shooter’s live transform. For the demonstration, a directional hit outside its home envelope should let the Lantern Shade duck behind a reachable, authored ruin pillar, visibly interrupting the next easy shot. The player can change angle or close the distance. Let the first accurate bolt land, respect committed attack timing, never teleport/invulnerabilize/heal on leash, and never extend all aggro radii to the maximum wand range. If the pillar does not actually break the relevant shot line, that is a level issue to fix or an anchor to omit, not a license to award cover.

## How the decision should be represented

| Approach | Where it earns its cost | Decision for this slice |
|---|---|---|
| Existing face + stationary attack | Excellent for a rooted plant, optional orbit hazard and Lab specimen; easy to observe and cheap. | Keep as control. Different ecology is more interesting than six identical pursuers. |
| Small explicit state machine | A compact list of reasons for approach, commitment, recovery, investigation, return and reset; easy to replay. | **Use in the game** for one pursuer. Keep movement state separate from attack commitment; a return request cannot silently cancel an already-resolved strike. |
| Behavior tree | Reuse/substitute multi-step actions across many variants; interruptions need explicit semantics and traceable reasons. | No universal tree interpreter/editor for two changed actors. Revisit when repeated sequences and preemption rules, not leaf count, become the expensive part of authoring. [Isla, Bungie, GDC 2005](https://www.gamedeveloper.com/programming/gdc-2005-proceeding-handling-complexity-in-the-i-halo-2-i-ai). |
| Utility scoring | Choosing *between several already legal* cover/approach candidates as geometry and priorities vary. | Optional game-side tie-break later. Reject scoring every action every tick. Keep illegal actions out of the candidate set regardless of score; use hysteresis and stable ties if scores can cross. [Graham, *Game AI Pro*, 2013, ch. 9](https://www.gameaipro.com/GameAIPro/GameAIPro_Chapter09_An_Introduction_to_Utility_Theory.pdf). |
| Steering | Converts an immediate goal into desired motion; not a replacement for decision making, reachability or collision. | Feed local waypoint direction to the motor. No transform writes and no “obstacle avoidance” through an unknown column. [Reynolds, GDC 1999](https://www.red3d.com/cwr/papers/1999/gdc99steer.html). |

The particular question behind each source matters: Halo 2’s hierarchy helps organize a large repertoire; that does not provide a grounded motor for Birch. An authored perception model can make reactions fair and legible without gifting perfect information; *Blacklist*’s specific sensory sampling is not our starting budget. [Walsh, *Game AI Pro 2*, 2015, ch. 28](https://www.gameaipro.com/GameAIPro2/GameAIPro2_Chapter28_Modeling_Perception_and_Awareness_in_Tom_Clancy%27s_Splinter_Cell_Blacklist.pdf).

## Pass 2: try to break the obvious design

**Counterexample A: local steering is not a route.** A ground-only point actor starts at S; wall cells are solid, movement is four-connected, each move costs one. In the read-only fixture below, every valid route initially moves *away* from the goal. This layout is a deliberate stand-in for a retaining wall, not a measured Floodcourt sample.

```text
#########
#S#....G#
#.#.###.#
#.#.#...#
#...#.#.#
#########
```

| Query | Result, single deterministic run |
|---|---|
| Strictly reduce Manhattan distance at each step | No move; 1 node popped |
| Breadth-first search, all cells resident | Arrives in 12 edges; 13 nodes popped |
| Same search; (2,4) withheld (zero-based x,z) | 4 nodes popped; unknown frontier, **not** proven unreachable |
| Publish that cell; repeat from S | 12 edges; 13 nodes popped |

**Revision to first idea:** a game-authored, small lane graph is enough for a first intervention in these two known rooms. Steer directly to a reachable engagement slot where possible; use the graph for the pillar/dogleg. Author a handful of positions in game content. If runtime cannot prove that the next edge is traversable *now*, stop. Reuse the result, not the assumption. A level-wide navmesh is not a prerequisite for a creature stepping round a pillar. Conversely, if the content requires hand-placing routes everywhere or guards cannot react to permissible terrain edits, prototype a bounded search of *walkable spans* for the immediate arena, keeping y, headroom, support, body radius, allowed step/drop and traversal class. A single height per X/Z erases the underpass beneath a bridge. Validate dynamic blockers and non-walkable hazards separately; map surfaces and line of sight are not walkability.

Independent navigation alternatives: [Detour 1.6.0’s sliced query interface](https://github.com/recastnavigation/recastnavigation/blob/v1.6.0/Detour/Include/DetourNavMeshQuery.h) shows how to budget expansions and report partial corridors separately from arrival; it does not make mesh generation or agent-size clearance free. [Koenig & Likhachev, AAAI 2002](https://ocs.aaai.org/Library/AAAI/2002/aaai02-072.php) retain search information across related replans; try that only if measurements show repeated repairs of large, overlapping searches. Wholly different goals or sparse one-off local edits may not pay for retained state.

**Counterexample B: staggering isn't a work limit.** Simulated an optional planning queue with a 12-tick query interval, a cap of eight serviced requests per tick and deterministic FIFO carry; duplicate outstanding requests coalesce. Four fixtures, one deterministic run each, 4,800 ticks, discard first 120. “Age” is the age of the oldest coalesced request at service, not CPU time. Existing face decisions are **not** being throttled to this model.

| Actors; handle stride | Peak new due in a tick | p95 / max age, ticks | Services per actor after warm-up |
|---|---:|---:|---:|
| 6; 1 | 1 | 0 / 0 | 390 |
| 60; 1 | 5 | 0 / 0 | 390 |
| 60; 12 | 60 | 7 / 7 | 390 |
| 600; 1 | 50 | 74 / 74 | 62–63 |

A 60-agent population whose IDs alias one phase spikes even though *mean* demand fits. At 600, desired average is 50/tick; eight/tick cannot meet it. The 74-tick tail is ~617 ms at 120 Hz: ample time for a player to cross a doorway. Unbounded workers, discarded queries, or using an expired waypoint while waiting are not fixes. Reserve service for visible active movers; give inexpensive far/uncertain states longer intervals; de-duplicate *by actor, purpose and goal revision*; measure queue age and stale-result count alongside frame time. Fairness needs carry-over or aging; sorting by handle and truncating each tick can starve high handles forever. Dying, a vanished target and invalid ground must inhibit actions immediately even when no search budget remains.

**Counterexample C: moving actors expose a timing bug the stationary bench cannot see.** The engine already supports interval hits: [HitBox](../engine/include/birch/hit_query.hpp) has a start AABB and translation, and [cast_point](../engine/src/hit_query.cpp) subtracts target translation from the projectile segment for interval queries. Current encounter body boxes have zero translation; the demo renderer interpolates yaw and reads current feet. That is appropriate for the current fixed body positions. Simply moving these bodies makes both contracts insufficient. Example: let the moving box’s near lateral edge cross the bolt line at normalized tick 0.4, and the bolt first overlap its longitudinal footprint at 0.75. A stationary start-box test can miss a valid hit; with movement reversed it can report a hit after the body cleared the line. **Snapshot** queries need the committed end pose (not an interval start passed into a snapshot call that ignores translation). **Flight-segment** queries need a start pose and accepted movement from the *same* tick as the segment. Visuals interpolate the accepted previous/current poses, including attachments such as the swarm. On a teleport, generation change or respawn, invalidate the interval; do not sweep the entire jump. Gameplay damage remains a fact, not an animation callback.

## Pass 3: revised contract and a shippable experiment

### The game may request; the simulation decides

| Owns | Engine capabilities | Game policy/content |
|---|---|---|
| Observation | Value snapshot with tick, actor generation and committed pose; position of a nominated target only when supported by the requested observation. Separate confirmed-clear, blocked, missing-coverage and invalid queries. Bound requests and expose defer/cancel. | Which entity to consider, allowable evidence, eye/torso points, last-seen timeout and whether a projectile impact suggests cover. A last-seen position is frozen, not a handle continually dereferenced. |
| Decision | Existing scheduled callback, optional per-actor locomotion attachment; one bounded, typed desired planar travel intent with issue/expiry tick, actor, world/session and sequence. Face remains independently usable. | Mode, goal anchor or attack slot, creature-specific speed *within* capability, wind-up, recovery, return, leash, page guard membership and audiovisual tell. No monster enum or room branch in the engine. |
| Motion | Check actor alive and generation valid; persistent attachment owns motor shape/config and accepted pose. Validate finite input, bound magnitude, cancel expired/obsolete intents, move at fixed dt through actual collision/readiness and publish accepted pose plus a small result (moved, blocked, awaiting coverage, cancelled). Do not call a walkable cell a safe sweep. | If blocked, the game may try another route/slot or stop; it cannot write an entity through a wall, promise an attack hit, or turn “pending” into “arrived”. Leash/arrival policy uses **accepted** positions. |
| Gameplay and presentation | Damage remains in existing resolved hit/change/fact path. Presentation reads accepted poses and committed action timing; it never drives logic. | Game selects root vs mobile, ranged vs contact, cue color/voice, attack cooldown and what to do if it cannot reach the player. No green test HUD or tutorial overlay; inspect decisions via a trace. |

One possible call sequence (names are illustrative, **not** a new public API commitment): `observe(actor, tick N) → decide(observation) → propose_move(actor, direction, expires, generation) → integrate on N+1 → publish(previous, current, moveResult)`. The game’s route planner can be a small pure helper in the first PR. A generic path service becomes justified by a second independent consumer; do not export a half-designed path type merely because the first room has three waypoints. Keep the fixed simulation owner as the only writer. Worker jobs, if needed, read immutable snapshots of the **resident** navigation inputs. They return candidate route revisions (not commands); drop stale jobs by actor generation, world/mount identity, motion class, goal sequence and changed dependencies. Tie-break equal choices and apply completed work at a defined simulation boundary. Stable iteration order alone does not make asynchronous completion deterministic: in capture/replay either record the accepted result and activation tick, or use deterministic sliced planning. Don’t promise lockstep netcode from a worker deadline.

**Collision and streaming deserve a design review before sharing a motor.** The engine already steps a second motor for a Lab actor and publishes its accepted feet. [CharacterMotor](../engine/include/birch/physics.hpp) and [the existing fixed-step integration](../engine/src/world_play.cpp) are the seam, not a second NPC physics stack. [ColumnRuntime::allows_motion](../engine/src/column_runtime.cpp) checks the padded swept X/Z footprint for bounds and **collision-ready columns**; it is not an obstacle, slope, headroom, floor-support or safe-drop test. Jolt’s narrow-phase motor handles contacts, but an AI that must not fall off ledges also needs a support/landing check in the locomotion profile or game-side route validation. Separate unavailable terrain from a proved wall in telemetry. A waiting mob must not retarget the single player streaming observer or force-load the world. Near actors may ask for already authorized residency; if not resident, hold position under the same guard. Distinguish AI stalls from player stalls in diagnostics.

Include active motor volumes in protected terrain-edit occupancy at **commit**, not only request. [Current occupancy sampling](../engine/src/world_terrain_controls.inl) knows player, Lab motor, partition envelope and figures; [partition movement](../engine/src/world_play.cpp) explicitly protects player and Lab motor. Register new physical actors generically. A target box does not automatically create a physics body or motor-vs-motor collision: first prevent overlap with explicit engagement slots and safe clearance; verify real body contacts, doorway crossings and moving geometry rather than assuming multiple virtual characters repel each other. A generic mover attaches only when gameplay opts in; do not instantiate a Jolt motor per grass tuft.

**Bound path invalidation rather than locking in a new file format.** Current [ColumnRuntime](../engine/include/birch/column_runtime.hpp) exposes terrain revision, last edit columns and collision readiness. A route ticket records the entire inflated planned corridor, including the support/clearance footprint in neighboring columns. Consult known relevant edit notifications for invalidation; last-edit-columns is only the *last* change, not a full history. If changes were skipped, residency retired/reloaded, geometry moved, or a snapshot cannot establish provenance, discard/revalidate conservatively. Use a global revision fallback for the first slice, then narrow it only when traces show spurious replans. Before each committed motor step validate the current segment regardless. Do not claim future paths are valid while cells beyond the proved prefix are missing. Waiting must have an expiry and a way to retry on readiness, not spin or snap home.

### Make the first two encounters recognizable without a tooltip

1. **Glassback, Floodcourt:** Turn and lower the head; approach one of the legal slots beside the player instead of driving into the player’s centre. Round the stone pier if the water-facing lane is blocked. Plant feet for the existing wind-up; if the player steps past the flank the strike misses. Commit recovery even on a miss; do not continuously rotate a committed strike to erase the dodge. No sprint-speed or HP adjustment in the first A/B. If all slots are occupied, wait or move laterally within the retreat range, not through another mob. If coverage disappears, stop; after loss of evidence, investigate the last *observed* spot for a bounded time, then walk back by a proved path. Do not reset accumulated damage.
2. **Lantern Shade:** Keep the existing locked-aim beam/tell, flight and chance to miss. From a long-range landed hit, turn visibly toward the incident sector and retreat to *one* game-authored nearby cover anchor if the lane is valid. A hit from another angle may make the first anchor bad. Don’t flank by reading players through rocks. If no valid anchor exists, show a brief flinch/alert, make no movement claim, and log why. This is a meaningful, fallible defender, not a bot that dodges every projectile at spawn. If the cover behavior creates an unreachable bunker or repeats forever, remove the anchor/revise game timing, do not change global physics.
3. **Leave control encounters alone:** Cave Giant already has a 72-tick tell (~0.60 s) and 124-tick recovery (~1.03 s); keep its hit/evade timing as a regression control, along with Spore Bell rooted and Lab Shade harmless. Do not give the optional Night Shade a cross-map follow that seals the bypass. If future content wants a travelling shard perimeter, both hit regions and rendered swarm must follow its accepted parent transform. Page chests depend only on authenticated deaths of designated guards, never a navigation failure, pursuit timeout or cosmetic cast.

**Order of work.** (1) Capture comparable baseline inputs in the existing arena and annotate move/attack decisions in a bounded diagnostic ring; log world/tick, actor generation, observation age and source, chosen state/goal, rejection, accepted displacement, ability phase and damage facts. (2) Implement one opt-in ground mover and first Glassback fixture with actual runtime motor; if a second generic volume or query is needed, name its capability rather than the monster. (3) Add the game-only route hints/slot selection and cover response; add narrowly scoped impact-direction data only if an existing evidence path truly cannot supply it. (4) Exercise both in the packed playable world, repeat the same input episode in controls, then ask John which fight felt fair. Do not ship a universal perception bus, behavior-language VM, global navmesh bake, encounter director, networking protocol or tougher stats as side effects of the first test.

### Acceptance ledger: how this proposal can lose

| Gate | What would convince us | Failure / what changes |
|---|---|---|
| Counterplay | In native Windows Release, baseline vs modified with same starting poses, world pack and unchanged HP/damage. Record a 12 m pre-hit lane if one exists; a post-hit visible reaction; a second shot caught by real cover or a clear logged reason it could not be; Glassback rounds the pier; player dodges a fully committed strike and can punish its recovery. A blind viewer should identify cause and escape route without tooltips. | If stable 12 m sightlines do not exist, do **not** claim free kills there. Start with the nearest recorded lane where the issue actually occurs. If player is punished while in confirmed cover or the tell reads after its hit, fix timing before increasing difficulty. |
| Distinct causes | Locked aim/miss and giant hit-once still pass; expired/unknown/stale observations cannot start a new attack, even if a sprite faces the player. A committed attack has a defined same-tick resolution order with lethal interference, no resurrection or duplicate payout. Attack requests and contact pulses remain per actor/target/action, not per render frame. | On interruption regressions isolate the transition/action token before adding more policies. |
| Reachability and safety | Test pillar, drop, low lintel, bridge-plus-ground sharing X/Z, temporarily missing seam, closed/moving door, two occupants wanting the same slot, and a *new* solid while the motor is en route. Log no clips, unproved traversal, teleports, unbounded replans or phantoms from stale handles. Distinguish no-path on a known complete local graph vs pending coverage vs out of budget. | If waypoints repeatedly lead into obstacles or the underpass needs hidden height assumptions, try a bounded multi-span planner with the same motor contract. If it cannot safely route under streaming, retain stationary fallback. |
| Hit & display coherence | Execute hit/miss edge cases at 30, 60, 144 render FPS using the same fixed-tick inputs. Compare authoritative accepted poses/attack IDs/health order within the same deterministic build. Moving clip and HUD should agree with scored contact. Include a relaunch/teleport case containing no swept phantom hit. | If proxy interval or event order differs, fix integration before attributing difficulty to AI. |
| Game/engine divide | Non-opted-in Lab/Peaceful actors untouched; a second anonymous test entity can use the mover without including any Dangerous Realm header. Encounter module authors points/tells, not streaming or Jolt logic. | Reject a change adding creature/realm IDs or chest progression into engine. |
| Cost and fairness | Same Windows Release build/commit/CPU, world pack, seed, target FPS, render settings and fixed route. Warm up 10 s, record 30 s × at least 5 per variant. Test six normal, 60 and 600 synthetic opted-in actors, separated into visible near vs dormant far. Log p50/p95/p99 update ms, policy calls, motor steps, LOS rays, nodes expanded, queue latency, retries, active/waiting movers, collider-stall attribution, deadline misses and worst frame. Report results per run, not pooled frame counts as independent trials. | No cost numbers yet. Initial *investigation gate*, not a guarantee: in the normal six-actor route allow at most ~0.5 ms incremental p95 AI+mob-motion CPU per fixed tick on John's machine (~6% of 8.33 ms); if missed, profile the motor/query split before adding workers. In stress runs degrade optional distant decisions first; do not miss authoritative damage or movement-safety ticks. If a task ages beyond its intent TTL, discard/replan, never apply late movement. |

**Promotion criterion for a bigger Behavior API:** a second game or the Lab can request the same locomotion capability without knowing about Dangerous Realm, and the second creature can reuse it without getting the first creature’s personality. If only the game rules change and no new shared capability is needed, prefer the smaller patch.

## Reproducing the two desk experiments

Run from the existing checkout on Windows: copy each complete JavaScript listing into a PowerShell single-quoted here-string and pipe it to `node --input-type=module -`. Node v26.13.1 on AMD Ryzen 9 5900X. Inputs are the checked-out authored constants and the embedded fixtures. No build, random seed, GPU, disk benchmark or native playtest. Counts only; host performance does not enter the results. The static extractor intentionally fails if the number/format of source records changes. “Unknown frontier” in this single-frontier toy is a reason to defer; a production solver needs to distinguish an unknown path to the goal from unrelated missing coverage.

<details><summary>Source-derived ranges and navigation counterexample</summary>

```js
import {readFileSync as read} from 'node:fs';
import os from 'node:os';
const src=n=>read(n,'utf8');
const specs=[...src('games/birch_demo/dangerous_dungeon.hpp').matchAll(/EnemySpec\{"([^"]+)", metres\([^)]*\),\s*([.\d]+)F,\s*([.\d]+)F,\s*([.\d]+)F,\s*([.\d]+)F,\s*\d+U,\s*([.\d]+)F/g)].map(m=>({name:m[1],hp:+m[2],notice:+m[3],leash:+m[5],reach:+m[6]}));
const wand=src('games/birch_demo/dangerous_items.hpp');
const shot=+wand.match(/velocity\s*=\s*aim.direction\s*\*\s*([.\d]+)F/)[1]*+wand.match(/lifetime\s*=\s*([.\d]+)F/)[1];
const damage=+wand.match(/wandBaseDamage\s*=\s*([.\d]+)F/)[1];
if(specs.length!==6) throw Error('source format changed');
const grid=['#########','#S#....G#','#.#.###.#','#.#.#...#','#...#.#.#','#########'];
const start=[1,1],goal=[7,1],key=p=>p.join(','),ds=[[1,0],[0,1],[-1,0],[0,-1]];
function path(mode,unknown){
 const q=[[start,0]],seen=new Set([key(start)]);let pops=0;let possible=false;
 while(q.length){const [p,n]=q.shift();pops++;
  if(key(p)===key(goal))return [n,pops,'arrived'];
  for(const [dx,dy] of ds){const t=[p[0]+dx,p[1]+dy],k=key(t);
   if(grid[t[1]][t[0]]==='#'||seen.has(k))continue;
   if(unknown===k){possible=true;continue;}
   const dist=v=>Math.abs(v[0]-goal[0])+Math.abs(v[1]-goal[1]);
   if(mode==='strictly-closer'&&dist(t)>=dist(p))continue;
   seen.add(k);q.push([t,n+1]);}
 }return [null,pops,possible?'unknown frontier':'stuck'];}
const results={runtime:process.version,cpu:os.cpus()[0]?.model,shot,specs:specs.map(m=>({...m,damage9HitsAtFullHP:Math.ceil(m.hp/damage),canAcquireAt12:m.notice>=12})),greedy:path('strictly-closer'),bfs:path('any'),seam:path('any','2,4'),afterLoad:path('any')};
console.log(JSON.stringify(results));
```

</details>

<details><summary>Carry-over queue counterexample</summary>

```js
for(const [n,stride] of [[6,1],[60,1],[60,12],[600,1]]){
 const interval=12, cap=8, ticks=4800,q=[],pending=new Map(), ages=[],vis=new Uint32Array(n);let maxDue=0;
 for(let t=0;t<ticks;t++){
   let due=0;for(let a=0;a<n;a++)if(t%interval===(a*stride)%interval){due++;if(!pending.has(a)){pending.set(a,t);q.push(a);}}
   maxDue=Math.max(maxDue,due);
   for(let b=0;b<cap&&q.length;b++){const a=q.shift();if(t>=120){ages.push(t-pending.get(a));vis[a]++;}pending.delete(a);}
 }
 ages.sort((a,b)=>a-b); console.log(n,stride,maxDue,ages[Math.ceil(.95*ages.length)-1],ages[ages.length-1],Math.min(...vis),Math.max(...vis));}
```

</details>
