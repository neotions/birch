# Bit Titans multiplayer scaling

**Design proposal for Bit Titans only.** Source review at `86d482c`. No live
inventory or load test. The first deployment milestone is a **standalone Go
matchmaking service**. Prove that player 33 can join a second Domination
match while the first 32 keep playing, then restart matchmaking without
interrupting either match. Match sizes stay unchanged.

## What runs together

The [hosting guide](../../../games/bittitan/HOSTING.md) distinguishes the
published 0.23.0 build from development builds with online Assault. Confirm
the running image digest, arguments, enabled modes, node resources and
volume before estimating production headroom. The [network sketch](../../../Networking%20Stack.md)
depicts a possible multi-node deployment. The [0.22.0 manifest](../../../replicas/bit-titan/0.22.0/server.yaml)
specifies a single replica with a local volume and a Recreate rollout.

```mermaid
flowchart LR
    Client["BT client"] <--> Helper["Local Go helper"]
    Helper <-->|"TLS over TCP 38121"| Gateway
    subgraph Process["One bittitan_accounts process on the server"]
        Gateway["Gateway and live game relay"] --> Accounts["Accounts and careers"]
        Gateway --> Directory["One entry per mode"]
        Directory --> Supervisors["Room supervisors"]
    end
    Accounts --> DB[("One SQLite connection")]
    Supervisors --> D["Domination · 32"]
    Supervisors --> A["Assault · 12 in development"]
    Supervisors -.-> F["Featured · 32 if enabled"]
    Gateway <-->|"Loopback game traffic"| D
    Gateway <--> A
    Gateway <-.-> F
```

Each room is a separate C++ process. The [supervisors](../../../services/dcaccounts/competitive.go)
restart a failed room independently. Restarting the Go process interrupts
every match. The default development configuration offers 44 seats across
two modes. Empty Assault seats cannot take Domination players.

## What breaks as demand grows

| Constraint in the checkout | Player impact |
| --- | --- |
| The [directory](../../../services/dcaccounts/internal/matchmaking/directory.go) stores one instance per mode. [Placement](../../../services/dcaccounts/account_gateway.go) checks that instance. | A full room ends placement. Registering a second room under the same key would replace the first. |
| The [helper](../../../services/dcaccounts/multiplayer.go) expects a fixed capacity per mode. The [Play menu](../../../games/bittitan/pause.hpp) blocks joins on a full status. | Returning 64 as Domination capacity would make the current helper report offline. Reporting only a full first room would hide free seats. |
| The [listener](../../../services/dcaccounts/transport.go) shares 96 concurrent handlers across long-lived relays, login, probes and other requests. Overflow connections close. | Two full Domination rooms and full Assault would use 76 handlers at one tunnel per pilot, leaving 20 for everything else. Three full Domination rooms alone would use all 96. These are arithmetic bounds, not throughput measurements. |
| [PLAY routing](../../../services/dcaccounts/host.go) looks up the mode's current room. Grants live in that room's Go object. | Sending reconnects to the least busy room or another gateway loses the route to the original match. |
| A [profile lock](../../../services/dcaccounts/host.go) protects the [account store](../../../services/dcaccounts/identity_bittitan.go). The [room pipe reader](../../../services/dcaccounts/campaign.go) processes rewards synchronously. | Reusing the profile blocks another writer. Separate profiles split accounts. Slow writes can delay ticket replies. A reward error can terminate the room reader and trigger a room restart. |

## Target deployment

Today [the Go entry point](../../../services/dcaccounts/main.go) serves as
both the desktop helper and the server launcher. The [server image](../../../replicas/bit-titan/Dockerfile)
ships that program alongside the native host. Split deployment by which
components must be able to start, stop and scale independently.

### Service flowchart

This is the proposed end state. Thick arrows carry live gameplay. Dashed
arrows show optional reports and the later automation of room capacity.

```mermaid
flowchart TB
    C["BT client + local helper"]
    D["Discord"]
    subgraph Public["Public endpoints"]
        G["Go gateway + relay"]
        F["Go feedback service"]
    end
    subgraph Private["Private BT services"]
        A["Go accounts"]
        M["Go matchmaking + room registry"]
        O["Room orchestrator"]
        K["K3s API"]
        R["Room workers · one C++ host per match"]
    end
    C <-->|"Sign-in and join"| G
    C <==>|"TLS · TCP 38121"| G
    G <-->|"Sessions and profiles"| A
    A <-->|"OAuth"| D
    A --> DB[("Account database")]
    G <-->|"Reserve or cancel a seat"| M
    M -.->|"Request capacity"| O
    O -.->|"Start or drain"| K
    K -.->|"Manage workers"| R
    R -->|"Register, heartbeat, confirm seat"| M
    G <-->|"Ticket and reconnect"| R
    G <==>|"Live game traffic"| R
    R <-->|"Name checks and reward receipts"| A
    C -.->|"HTTPS · form or opt-in crash report"| F
    F --> Inbox[("Private feedback inbox")]
```

| Unit | Responsibility |
| --- | --- |
| Gateway | Keep the public endpoint, validate sessions through accounts, obtain placements, and relay gameplay to the issuing instance. Keep established connections and reconnect grants independent of matchmaking. |
| Accounts | Own identity, name reservations, sessions, classes and progression. Remain the sole database writer. Coordinate ticket issuance with renames and check outstanding name use even on draining rooms. |
| Matchmaking | Own the live room directory, availability, placement policy and short-lived reservations. Start with one active allocator. Keep credentials, gameplay packets, SQLite and cluster access out of this process. |
| Room worker | Run one authoritative native simulation with a small supervisor for its private pipe and loopback socket. Issue and redeem tickets, enforce capacity, own reconnectable sessions and report rewards. |
| Orchestrator, later | Start or drain workers within operator limits. Use fixed room counts until the placement and failure tests pass. |
| Feedback, later | Accept submitted messages and opted-in crash diagnostics independently of login, placement and play. |

### Sequence across all services

One room represents the selected worker and its native host. The capacity
branch assumes a worker becomes ready before the queue deadline. If the
player cancels or times out, release the request and any pending seat.

```mermaid
sequenceDiagram
    participant C as BT client + helper
    participant G as Gateway
    participant A as Accounts
    participant D as Discord
    participant M as Matchmaker
    participant O as Orchestrator
    participant K as K3s
    participant R as Room worker
    participant F as Feedback

    Note over C,D: Sign in
    C->>G: Sign in or restore session
    G->>A: Validate session
    opt Fresh Discord login
        C->>D: Authorize in browser
        D-->>C: Authorization code
        C->>G: Submit code
        G->>A: Complete login
        A->>D: Exchange code and verify identity
        D-->>A: Verified identity
    end
    A-->>G: Session and pilot profile
    G-->>C: Ready to play

    Note over C,R: Find a match
    C->>G: Join Domination
    G->>M: Reserve seat by request ID, build and mode
    opt All compatible rooms full
        M-->>G: Queued
        G-->>C: Waiting for capacity
        M->>O: Request another room
        O->>K: Start one worker within limits
        K->>R: Launch supervisor and native host
        R->>M: Register instance, build, mode and seats
    end
    M-->>G: Instance ID, reservation and expiry
    G->>A: Coordinate ticket with pilot name reservation
    A-->>G: Authorized pilot ID and name
    G->>R: Request ticket for reserved seat
    R-->>G: Single-use ticket
    G->>A: Confirm ticket issued
    G-->>C: Ticket and instance-bound relay grant
    C->>G: Connect with grant
    G->>R: Relay ticket to issuing room
    R->>R: Validate ticket and capacity
    R->>M: Confirm admission and updated occupancy

    Note over C,R: Play and reconnect
    par Live match
        C->>G: Player inputs
        G->>R: Relay inputs
        R-->>G: Authoritative snapshots
        G-->>C: Relay snapshots
    and Room health
        R->>M: Heartbeat and available seats
    end
    opt Connection interrupted
        C->>G: Present valid reconnect grant
        G->>R: Route resume proof to original instance
        R-->>G: Resume accepted
        G-->>C: Continue match
    end
    R->>A: Submit reward with unique receipt
    A-->>R: Confirm XP recorded once

    Note over C,F: Independent reporting paths
    opt Player submits home menu form
        C->>F: Reviewed message over HTTPS
        F-->>C: Submission confirmation
    end
    opt Crash uploads enabled at capture and delivery
        C->>F: Send approved fields on next launch
        F-->>C: Report ID
    end
```

## First milestone · deploy matchmaking separately

Build `bittitan_matchmaker` as a Go executable with its own image, internal
K3s Service, Deployment, readiness probe and rollback version. Keep it
private. The existing Go server can initially supervise rooms and act as
their adapter. It must be possible to update matchmaking without rebuilding
the native host, publishing a client or restarting the server. The initial
experiment can run all processes on one machine.

1. **Register rooms.** Authenticate internal calls. After the
   [native handshake](../../../games/bittitan/host_main.cpp), register each
   instance ID with mode, compatible build, eligible maps and seat count.
   Send ordered heartbeats with occupancy and drain state. Ignore stale
   updates. Stop placing on expired or draining instances. A missed heartbeat
   alone never releases name claims or terminates an existing match.
2. **Place new players.** After session verification the gateway submits a
   unique request ID and playlist constraints. Prefer the fullest compatible
   healthy room with space. Atomically reserve a seat and return its instance
   ID, reservation ID and expiry. Repeating a request returns its existing
   result. Distinguish full rooms from unavailable service. Never retry an
   ambiguous placement with a new ID.
3. **Join and reconnect.** The gateway requests a ticket from the chosen
   room through the existing account coordination. The room checks admission.
   Reconcile the reservation with the room's admission acknowledgement and
   occupancy in one update. Cancel failed placements and expire abandoned
   ones. Bind PLAY and reconnect grants to the exact issuing instance.
   A replacement on the same port must reject old grants.
4. **Recover safely.** During a matchmaking outage, fail new placements
   promptly. Sign-in, active relays and valid reconnects continue. On restart,
   rebuild the directory from fresh registrations and reconcile outstanding
   reservations with the gateway before reopening placement. Keep unknown
   seats unavailable until reconciled or expired. Never run two independent
   allocators for the same seats.

## Rehearsal and release gates

1. **Measure the existing path.** In an isolated BT rehearsal, run the same
   build and hardware at idle, 32 Domination pilots and 32 plus 12 Assault
   pilots. Add a burst of logins, status checks, reconnects and round rewards.
   Record per-room CPU, memory, missed 120 Hz ticks, relay bandwidth, handler
   occupancy and refusals, database waits, and p95/p99 join and reward times.
   Use real tunnels. The native capacity fixture alone bypasses the gateway.
2. **Compare before switching.** Feed the matchmaker room updates and
   compare its read-only recommendations with the current single-room
   selector. Switch placement authority once, then enable a second
   Domination instance in rehearsal. Keep one instance per mode by default.
3. **Keep old clients working.** Report the best eligible room's occupancy
   and its existing capacity. Report full only when all compatible healthy
   rooms are full. Verify the existing helper and Play menu can still join
   when the first room fills and the second has space.
4. **Protect shared resources.** Budget active relays separately from
   short requests and bound handshakes. Preserve room for health checks
   and reconnects. Verify name reuse against all relevant instances, including
   draining rooms. Keep one account writer and the existing instance, round
   and sequence reward receipts. Measure contention before changing databases.

**Acceptance**

- Fill A, place player 33 in B and race two joins for the last available
  seat. A duplicate request must consume only one reservation.
- Stop matchmaking mid-join. Verify both matches continue, a pilot in A
  reconnects to A while B has space, and new placements return unavailable.
  Restart only the matchmaker and prove that the pending join cannot
  consume two seats. Test expired heartbeats and out-of-order reports.
- Restart B and prove A and Assault continue, B's old grant fails, and
  sign-in works. Replay a receipt and verify XP changes once.
- Test a slow store, a failed write and a full listener. Compare the same
  metrics at 76 pilots. Record any lost rewards or missed admissions.

**Rollback.** Pause placements, drain B, and settle or expire outstanding
reservations. Disable the new allocator before restoring single-room
selection. Rehearse this switch with A still serving live traffic.

## Subsequent deployment milestones

1. Give accounts and the gateway distinct server entry points and images.
   Keep desktop helper commands in the client package. Verify an account
   rollout leaves established matches connected. Preserve unacknowledged
   rewards durably across outages and replay them by receipt.
2. Deploy room workers independently. Verify registration, admission,
   reconnect, name reservations and reward delivery across two nodes.
   Drain a worker and replace it without restarting the gateway.
3. Add a bounded, cancellable wait queue and request extra workers when
   compatible rooms fill. Show queue state only in the BT menu. Test a
   cancellation racing a placement, worker startup failure and scale-down
   with reconnectable players. Measure relay and database pressure before
   adding gateway replicas or migrating storage.

## Deferred BT feedback service

Keep the **in-game home menu** form and **automatic crash uploads** out of
the match relay and account database. Plan a separate Go HTTPS endpoint
with independent storage and limits. A form submission sends only the
reviewed message. Crash uploads require a separate Settings toggle, **off
by default**. Capture only approved diagnostic fields locally, check consent
at capture and again before upload, and discard queued uploads on opt-out.
Never upload earlier crashes retroactively. The [BT exception log](../../../games/bittitan/main.cpp)
does not cover native faults. Prove local crash capture separately before
enabling delivery. A feedback outage must leave login, play and reconnects
unchanged. No website or Dangerous Cavern changes are in scope.
