# Bit Titans current player navigation map

**Source baseline:** `main`, Bit Titans 0.20.3 on Birch 0.7.1 as described by the game README. Source/documentation review only; not a new runtime playtest.

This is the current player-facing navigation and session flow for Bit Titans, not the proposed matchmaking flow in [Persistent multiplayer lobbies](PERSISTENT_MULTIPLAYER_LOBBIES.md). It covers title, mode and map choices, dedicated and LAN admission, training, settings, in-session menus, deployment, match results and return paths. Individual graphics sliders, weapon choices and movement/combat actions are grouped rather than drawn as separate screens. Other Birch games have separate launch paths.

```mermaid
flowchart TD
    Launch[Launch Bit Titans] --> Title[Title screen]
    Title --> Online[Online]
    Title --> AI[Play vs AI]
    Title --> Heaven[Heavenfall]
    Title --> Roam[City Roam]
    Title --> MP[Multiplayer menu]
    Title --> Gauntlet[Pilot's Gauntlet]
    Title --> Range[Firing Range]
    Title --> Settings[Settings]
    Title --> Exit[Quit to desktop]

    subgraph Admission["Multiplayer menu and admission"]
        Online --> Dom[Domination / Discord]
        MP --> Dom
        MP --> Eden[New Eden 24/7 / Discord]
        MP --> City[City Roam / Discord]
        MP --> Name[Edit pilot name]
        Name -->|Save or cancel| MP
        MP --> Clipboard[Join from clipboard]
        MP --> Local[Host on this PC]
        MP --> LAN[Host on LAN]
        MP --> AI
        MP -->|Back| Origin[Return to originating menu]
        LAN --> IP[Enter LAN IPv4]
        IP --> HostPicker[Host map picker]
        Local --> HostPicker
        Dom --> Check{Server available and compatible?}
        Eden --> Check
        City --> Check
        Check -->|Full or incompatible| MP
        Check -->|Join| Discord[Discord browser sign-in]
        Discord --> Ticket[Admission ticket and connection]
        Discord -->|Cancel or fail| MP
        Ticket -->|Failure or cancel| MP
        Clipboard --> Guest[Invite admission]
        Guest -->|Invalid or failed| MP
    end

    subgraph LaunchChoices["Map selection and loading"]
        AI --> AIMap[Random or Downtown / Cinder Basin / New Eden / Fissure]
        Roam --> RoamMap[Downtown or New Eden: day / night / cycle]
        HostPicker -->|City map and lighting| LoadRoam[Load City Roam]
        HostPicker -->|Heavenfall| LoadBattle[Load competitive battle]
        AIMap --> LoadBattle
        Heaven --> LoadBattle
        RoamMap --> LoadRoam
        Ticket -->|City Roam| LoadRoam
        Ticket -->|Domination or New Eden 24/7| LoadBattle
        Guest -->|Roam invite| LoadRoam
        Guest -->|Battle invite| LoadBattle
        AIMap -->|Back| Origin
        RoamMap -->|Back| Origin
        HostPicker -->|Back| Origin
        LoadBattle -->|Cancel or failed join| Origin
        LoadRoam -->|Cancel or failed join| Origin
    end

    subgraph Battle["Competitive match"]
        LoadBattle --> Phase{Host phase on arrival}
        Phase -->|Pre-game or new private match| Lobby[Team roster and pre-game lobby]
        Phase -->|Already active| Late[Late join: choose loadout]
        Phase -->|Results| Results[Online results and next roster]
        Lobby --> Kit[Choose loadout]
        Kit -->|Confirm and ready| Ready{Session type}
        Kit -->|Cancel| Lobby
        Ready -->|Online: first ready starts timer| Timer[15-second lobby countdown]
        Ready -->|Private| Opening[Five-second opening]
        Timer --> Opening
        Opening --> BattlePlay[Active battle]
        Late --> Spawn[Choose spawn in Domination or base in TDM]
        Spawn --> BattlePlay
        BattlePlay -->|Defeat| Death[Death camera and respawn]
        Death --> Spawn
        Death -->|Edit loadout| EditKit[Edit loadout / equip now or save for next spawn]
        EditKit -->|During respawn| Spawn
        EditKit -->|During live play| BattlePlay
        BattlePlay -->|L| EditKit
        BattlePlay -->|T if eligible| TitanPick[Titan picker and placement if applicable]
        TitanPick -->|Deploy or cancel| BattlePlay
        BattlePlay -->|Round ends: online| Results
        Results <-->|Tab| Standings[Final standings]
        Results -->|L| NextKit[Edit next-round loadout]
        NextKit --> Results
        Results -->|15-second intermission and ready player| Opening
        BattlePlay -->|Round ends: private| PrivateResults[Private results]
        PrivateResults -->|Play Again| Lobby
        PrivateResults -->|Main Menu| Title
    end

    subgraph OtherPlay["Roam and training"]
        LoadRoam --> RoamPlay[City Roam: no round timer]
        RoamPlay -->|Tab| Deploy[Change deployment]
        Deploy --> RoamPlay
        RoamPlay -->|T| RoamTitan[Free Titan call-in]
        RoamTitan --> RoamPlay
        RoamPlay -->|Defeat and redeploy| RoamPlay
        Gauntlet --> Course[Timed course]
        Course --> Finish[Finish or failed run]
        Finish -->|Retry| Course
        Course -->|G retry| Course
        Range --> Practice[Firing Range practice]
    end

    subgraph Menus["In-session navigation"]
        BattlePlay -->|Esc| Pause{Pause menu by session}
        RoamPlay -->|Esc| Pause
        Course -->|Esc| Pause
        Finish -->|Esc| Pause
        Practice -->|Esc| Pause
        Pause -->|Private or solo| SoloPause[Solo pause]
        Pause -->|Network session| NetPause[Network pause: world continues]
        SoloPause -->|Resume| Resume[Resume originating activity]
        SoloPause --> Settings
        SoloPause --> Gauntlet
        SoloPause --> MP
        SoloPause --> Roam
        SoloPause --> AI
        SoloPause --> Range
        SoloPause --> Exit
        NetPause -->|Resume| Resume
        NetPause --> Settings
        NetPause -->|Competitive| EditKit
        NetPause -->|Roam| Deploy
        NetPause -->|Competitive: switch team if eligible| Spawn
        NetPause -->|Host only| Copy[Copy invite]
        Copy --> NetPause
        NetPause -->|Leave world or end hosted world| Origin
        NetPause --> Exit
        Resume -->|Same context| BattlePlay
        Resume -->|Same context| RoamPlay
        Resume -->|Same context| Course
        Resume -->|Same context| Practice
        Origin -->|Started at title| Title
        Origin -->|Opened from paused solo activity| SoloPause
    end

    subgraph Preferences["Settings and bindings"]
        Settings --> Categories[Display / Graphics / Audio / Controls / Interface and motion / World and diagnostics]
        Categories -->|Controls| Keys[Key bindings and remapping]
        Keys -->|Back| Categories
        Categories -->|Back| Settings
        Settings -->|Opened at title| Title
        Settings -->|Opened from pause| Pause
    end
    Title -. K shortcut .-> Keys
```

Return arrows to a shared screen represent context-sensitive navigation, not a free choice to switch unrelated activities. Private competitive play proceeds directly from ready to the opening; network play stays live behind menus. The current dedicated entry points target named rooms, and the online results/next-roster screen already supports consecutive rounds. Generic find-or-create matchmaking and application-lifetime Discord authentication are targets in the companion proposal, not established by this map.

## Source references

- [Title actions](../games/bittitan/start_menu.hpp)
- [Pause and multiplayer routing, map selection and settings](../games/bittitan/pause.hpp)
- [Menu rendering and labels](../games/bittitan/menu_pages.cpp)
- [Settings categories](../app/pause_pages.hpp)
- [Player guide and round lifecycle](../games/bittitan/README.md)
- [Dedicated server rooms and sign-in](../games/bittitan/HOSTING.md)
- [UI guide](../games/bittitan/UI_GUIDE.md)

No build, menu replay, controller test or live multiplayer playtest was run for this documentation snapshot.
