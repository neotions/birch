# Birch multiplayer session and persistent lobby flow

**Status:** Agreed target design, December 23, 2026. Documentation only; not a claim of implemented or tested behavior.

This defines the application and competitive multiplayer lifecycle discussed for Birch and Bit Titans. The flow is shared by competitive game modes; Domination is the example. Game-specific rules, roster capacity, loadouts and round rules remain game-owned.

## Application and account session

1. Launch the application into the main menu.
2. Choose single-player or multiplayer. Both use the shared game-loading flow.
3. Connect the player's Discord account on entry to this flow. Authenticate at the application level, not separately for every lobby or round.
4. Retain the authenticated session for the lifetime of the open application, including menu returns and changes of game mode. An expired or revoked session must still be handled; persistence is not a bypass of authentication.

## Matchmaking

The player selects a multiplayer mode (for example, Domination) and enters its queue.

- Search for an existing compatible, joinable lobby with available capacity.
- If one exists, assign the player to that lobby.
- Otherwise, create a new lobby and make its match-host capacity available before admitting the player.
- Use the same matchmaking flow across game modes, with the mode as an input rather than a separate matchmaking implementation per mode.

The queue is distinct from the pre-game lobby and from active gameplay.

## Persistent lobby and rounds

On admission, show the current lobby roster and the loadout selection screen. A timed pre-game phase gives players the opportunity to select their loadout. When the countdown expires, begin the match.

At the end of a match, return the connected players to the **same persistent lobby**, retaining its identity and membership. Each new match is a distinct round instance with its own gameplay state. Start another pre-game countdown and repeat until the player leaves multiplayer. Players do not need to re-enter matchmaking between rounds or reauthenticate with Discord.

A lobby's identity is independent of a round ID and the application account session. This logical lifecycle does not prescribe whether successive rounds reuse a host process or receive a newly allocated one.

```mermaid
flowchart TD
    A[Launch application] --> B[Main menu]
    B --> C[Select single-player or multiplayer]
    C --> D[Establish or reuse Discord session]
    D --> E{Selected mode}
    E -->|Single-player| S[Shared game loading]
    E -->|Multiplayer| M[Choose game mode]
    M --> Q[Matchmaking queue]
    Q --> J{Compatible joinable lobby?}
    J -->|Yes| L[Join persistent lobby]
    J -->|No| N[Create lobby and allocate capacity]
    N --> L
    L --> P[Show roster and select loadout]
    P --> T[Pre-game countdown]
    T --> R[Start new round]
    R --> G[Active gameplay]
    G --> F[Round ends]
    F --> K[Return to same lobby]
    K --> P
    K -->|Leave multiplayer| B
    P -->|Leave multiplayer| B
    G -->|Leave multiplayer| B
    S --> B
    B --> X[Close application]
```

## Implementation boundaries and open decisions

The application session owns the authenticated account; a matchmaking coordinator owns assignment and capacity reservations; the persistent lobby owns membership and the pre-game phase; the authoritative match host owns the round simulation. Games supply their loadout and mode rules. These are proposed responsibility boundaries, not new APIs.

The countdown duration, minimum required players, team balancing, late-join eligibility, reconnect grace, empty-lobby cleanup, map rotation, host allocation and direct versus relayed game transport remain separate implementation decisions. In particular, empty-lobby lifetime is not specified by the requirement to keep an occupied lobby persistent across rounds.

The current [Bit Titans hosting guide](../games/bittitan/HOSTING.md) describes existing fixed rooms, admission tickets and online lobby timing. It remains the current operational reference; this target design does not replace it.

## Acceptance criteria for future implementation

- Discord authentication survives returning to the menu and moving between rounds without repeated login while the application session remains valid.
- A player selecting Domination joins an eligible existing lobby; when no such lobby exists, a new one is allocated.
- The same matchmaking path can be exercised with another supported competitive mode.
- The pre-game lobby displays the authoritative roster and lets the player select a loadout before the round starts.
- After a completed round, two or more players return to the same lobby ID, with their membership retained, and enter the next round without matchmaking again.
- Round identity and round gameplay state change independently of the persistent lobby identity.
- Leaving multiplayer releases membership as appropriate and returns to the menu without ending the application account session.

No runtime tests or build are claimed by this design note.
