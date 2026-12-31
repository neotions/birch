# Bit Titans 0.23.4 on Birch 0.8.1

Launch `bittitan.exe` to open **Play**. In the development build, Multiplayer opens on **Olympus Assault** (6v6). Move right for **Domination** (16v16). Choose **Olympus Assault** in Solo to play against bots offline. The published 0.23.0 client only offers local Assault. **Roam**, **Pilot’s Gauntlet**, **Firing Range** and the **Heavenfall** campaign work offline. Scroll vertically to rotate category rows and horizontally to choose a mode within a row. The arrow keys and D-pad follow the same directions. Hover over a mode to preview its scenery. Click, Enter or A opens it. Esc or B goes back.

In a lobby, during the opening countdown or on the results screen, **Esc** or **B** asks before leaving. **Stay** is selected first. Press Esc or B again to cancel, or choose the second option and confirm with Enter, A or a click. During play, Esc still opens pause. Leaving, returning to the title and quitting from a session all ask first.

Choose **Solo → Death Match Mini** to play **Uplink**. You and three bots face four bots in a pilot-only team deathmatch. The first team to 150 points wins. After ten minutes the leading team wins, with play continuing if tied. Uplink stays out of public rotation. Run `bittitan.exe --uplink-check` to verify the solo roster, routes, weather and bot round.

The compute hall in Peru’s Cordillera Azul links two loading yards, the pipe trench and the gondola station. Take either gallery stair to reach the condenser roof. From there a suspension bridge crosses between the waterfalls to the pressure house on the ridge. Both yards also have a direct climb from the intake approach.

For a low flank, follow the outer ramps past the gondola and under the dish. Cut through the sheltered relay room and take either inside ramp back to the hoist, or cross the switching deck and climb out on the far side. The ridge sits 17.3 m above this deck.

Each round opens as a storm crosses the ridge. Rain, wind, lightning and the sheltered sound mix follow the match clock. The storm clears and returns on a 110-second cycle. The round keeps its day or night setting.

Run `bittitan.exe --uplink-views DIRECTORY` for the opening flyover, pilot views, clear weather and storms. To refresh just this map’s menu image, convert `map-uplink.bmp` to `games/bittitan/materials/map-uplink.png` at the captured resolution and rebuild. Run `bittitan.exe --map-profile uplink` to sample 240 frames on a fixed daytime orbit during the storm. The times include CPU rendering work and waits. They exclude map creation, uploads and the first 30 frames of warmup.

## Demolition

Choose **Solo → Demolition** to play **Breakers** at a Titan salvage yard on Mars.
You and five bot pilots face six bots. Everyone respawns. There are no grunts,
drones, aircraft or online rewards.

Earth attacks first from the south hangar. The amber site is on the west road
beside the office. The teal site is in the east yard past the covered loading bay.
The south approach runs downhill past the freight stack. Follow the low ground
to cross below the tower windows or take the stairs to the upper floor of the
training building. From the north, the wrecked hauler covers the fork downhill.

Hold **F** or the **right stick button** within the ring for
five seconds to plant or defuse on foot. Releasing the control or dying cancels
the action. Every attacker carries a charge. Both sites can be armed at once.

The round starts at **2:30**. The clock stops while any 45-second fuse is
running. Defusing keeps the site in play. Destroying the first site adds two
minutes. Destroy both to win the attack, or
defend at least one until time expires. The teams swap sides for round two.
At 1–1, either team can plant on the central road west of the tower. The first
detonation wins. Two minutes of unarmed overtime without a winner ends in a draw.

Earn **20 points in one life** to call a ground Titan. A pilot kill, plant or
defuse gives five points each. Death clears the meter and keeps your match
points. Press **T**, choose a Titan, aim at open ground and confirm with **Fire**.
A rejected landing keeps your points. Hold **F** to board or dismount. Viper
is excluded because its core launches drones. Titans can patrol the roads.
Dismount to plant, defuse or take the stairs to the upper windows.

Run `bittitan.exe --breakers-check` for road elevation and traversal, bot routes,
match rules and the Titan streak.
`bittitan.exe --breakers-views DIRECTORY` captures the menu backdrop, pilot views
and a top-down projection of the arena mesh in `breakers-plan.bmp`.

## Pilot heroes

In **Classes**, choose a preset and select **Edit class → Hero**. In a match press **L**, then **5** to open Hero. Use the arrows or D-pad to pick an ability and confirm your loadout. Older kits start with Doc. Each hero keeps your weapons, ordnance and grapple.

Press **Q** or tap **D-pad Down** on foot. The hook icon shows grapple charges. The icon and horizontal bar underneath show hero recharge. A full bar turns mint when ready. A striped bar means electronic interference.

| Pilot | Ability | Active | Cooldown |
| --- | --- | --- | --- |
| Doc | Stim restores up to 50 HP. Full health costs no charge. | 3 s | 20 s |
| Ghost | Cloak hides you and your weapon until you fire. | 8 s | 25 s |
| Echo | Scan enemies within 35 m through cover. Allies within 35 m share the scan. Ghost and both Pixels show up. | 4 s | 25 s |
| Pixel | Split sends a moving double to draw fire. Shots pass through it. | 12 s | 25 s |
| Pyro | Hold fire to spray a 12 m cone. Infantry burn for another two seconds. Vehicles take a quarter of the direct damage. | 5 s | 30 s |
| Dexter | Jam enemy radar, locks, scans, cloak and electronic hero activations within 10 m. | 5 s | 30 s |

Cooldowns start on use and keep running through death, boarding and changes of class. A successful activation ends the immediate equip window at spawn. Boarding or dying ends personal effects. A deployed double, reveal or jammer lasts until its original expiry.

The **Firing Range** starts with your selected class. From pause, use **Change hero** to cycle the six abilities without saving over the class. Selecting Doc sets up an injury for Stim. Hold **D-pad Down** for 300 ms to pick weapon 4 instead of using the ability. The nearby practice pilot lets you try the jammer and flames.

## Play and your pilot

Select **Domination** to preview Downtown and New Eden. Your filters last for this session. Select both maps to join the rotation. A full room or a version mismatch leaves you in the menu.

On Windows, Play checks for a saved session in the background. You can start a local mode or edit classes as a guest. When you choose a public room, sign in through Discord in your browser if prompted. Cancel to return to your selection. You can also select **Sign in with Discord** on Play to open your profile without choosing a room.

Returning players keep their Bit Titans pilot. After your first Discord verification, choose a unique pilot name of 3–16 letters, digits, hyphens or underscores with at least one letter or digit. If the name is taken, try another in the same form. Once you have a pilot, the game continues to the room you chose.

Open **Level** or select your portrait to see your full name and progress to level 55. Choose **Rename pilot** to change your name without affecting your classes or XP. Pilot names are unique regardless of case. Your old name stays reserved while any ticket or active session still uses it, including reconnect time. **Sign out** returns you to your local guest classes.

**Classes** holds five editable pilot presets. Select a class and open Rename to change its name. In a match press **L**, then **C** or click the class name to choose another preset. Confirmed edits save to that preset even if equipment changes must wait for a respawn. Cancel leaves the saved kit alone. Open Classes or Level to import guest edits or choose which copy to keep when the same slot changed on two devices.

Official rooms award player and weapon XP. Weapon levels stop at 30. Leaving early keeps earned XP. Solo play and training award none.

## Roam

Choose **Solo → Roam** to start on an empty level field. Run, slide and jump at your own pace. Press **F9** to send a hostile Mule toward you. Press it again to clear the encounter. Press **Esc** or the controller menu button to pause. Choose **Return to title** and confirm to leave.

## Olympus Assault

See the [Assault design guide](ASSAULT.md) for team sizes, objective structure and the rule for balancing environmental advantages across a map.

**Olympus Assault is a 6v6 attack-and-defend mode.** Earth fights uphill through 15 objectives to expose the core at Flight Dispatch. Destroying the core wins the match for Earth. Mars wins if the clock hits zero with the core intact and no attackers on the active objective. Each advance locks in the ground Earth has taken, adds time and moves both teams' reinforcements uphill.

The online room balances arriving pilots across Earth and Mars. Bots cover open seats. In Solo you join Earth with your selected pilot class. Each side also fields 30 grunts, 12 Hornets, 1 Harpoon and 3 Locusts. Use 1–3 for the weapons in that kit, L for loadouts and Tab for the scoreboard. A loadout change outside the equip window takes effect on respawn.

Kills and captures fill the Titan meter. At 20 points, press **T** to select one of the seven ground Titans. Aim at open ground and press **Fire** to confirm or **Aim** to cancel. Covered sites and moving platforms are blocked. A rejected drop keeps your points. The walker lands after 2.5 seconds under a protective dome. Hold **F** nearby to board, hold it again to park, or press **X** during Last Stand to eject. A parked walker stays yours across pilot respawns. Bot pilots earn, drop and board their own Titans.

You can flank ahead at any time, but only the current objective counts. At the freight lift, Earth must take both landings in either order to advance. The segmented strip shows each secured objective and the radar tracks the current fight.

At **Wind Scoop**, Earth lands at the drop zone. Reinforcements spawn at the two gully exits until the point falls, using the original pad if the exits are unsafe. A gunship hovers above the approach. Its twin forward Gatlings target Mars troops within 55 m, prioritizing defenders on the point. After two volleys the belly cannon joins in. It takes three seconds to reload and its blast reaches exposed enemies within 16 m of a ground target. Earth troops are safe. The ship leaves when Earth captures Wind Scoop. The same gunship design attacks the cliff batteries at the freight door with a fresh hull, even if Mars shot down the first ship.

At **Pipe Crossing**, the two tanks under each gallery roof have 480 health apiece. Destroy one to unleash a fireball that hits both teams, including the shooter, across a 75 m radius. Damage falls off with distance and reaches into the trench. The blast cannot damage other tanks. Destroyed tanks stay down until the next match.

At **Flight Dispatch**, two Mars guns deploy beside the exposed core. They take three seconds to arm and only fire inside the command hall. Destroy them individually or shoot straight down the middle at the core.

Hornets patrol the approaches, flanks and active front. Carriers fly replacement drones to each team's reinforcement area. Holding the air above an objective speeds Earth's capture or Mars's rollback by **15%** when that team also leads on the ground. A ground tie still stalls. The two lift landings qualify separately. Air control resets when the front moves and cannot damage the core.

| Sector | Ordered positions | Routes |
| --- | --- | --- |
| Foothills | Wind Scoop → Foothills beacon | Take either gully out of the drop zone. The western rock shelves overlook the wash. |
| Rail Yard | Red Saddle → Pipe Crossing → Rail Yard | Cross under the pipe rack in the haul cut, fight through the galleries or climb above the trench. |
| Freight lift | Haul Cutting → Battery Overlook → Transfer Gallery → both lift landings | Hold F at either amber console to open the door. Use the main car or a service shaft. |
| Loading Station | Canyon Span → Receiving Apron → Loading Station | The two lower bridge walks provide recovery routes. The loading shed, inspection trench and crane walk approach the berth from different heights. |
| Cold Plant | Tank Farm → Command Bridge → Command Center | Follow a compressor flank or push through the front. Destroy the exposed core beside Flight Dispatch to win. |

Grunts deploy in fireteams of five. One grunt contributes a fifth of a pilot’s capture strength, a Titan twice as much. All contributions count. Five uncontested pilots take a standard position in about 30 seconds. Defenders remove partial progress at 55% of the attack rate. Secured ground stays locked.

Earth starts with seven minutes. Each advance earns another 2 minutes 30 seconds. Taking Command Center grants three minutes instead, bringing the total available regulation time to 45 minutes. At zero, any attacker on an unsecured position keeps play going, including a lone grunt. During demolition the whole command hall counts.

Each lift landing awards credit once. The sector grants time when both are secure. The surrounding landings always count and the elevator deck counts while docked. Five alternate routes use a counterweight, grapple ledges, a return car, a fan shaft and a cable. Hold F near shutters, purge valves or the moving cable. The storm is off. R restarts a finished round.

The editor source is [web/map-editor](../../web/map-editor/index.html). Save a station drawing and run `node web/map-editor/export.mjs "path/to/drawing.birch.json"` from the checkout root. Omit the path for the built-in layout. Rebuild the Windows release target `bittitan`. The exporter writes [assault_layout.inc](assault_layout.inc). The 2,260 m layout includes a 5 m elevation grid for the lower mountain. The native builder uses the exported terrain and features to construct the playable route. Station-specific construction such as the shaft openings, bridge approaches and machinery still has native dimensions.

## Heavenfall campaign

Select **Play → Training & Campaign → Heavenfall** or launch `bittitan.exe --heavenfall`.
Ride the commuter train into Central Station above Mars. Look through the window
opposite the platform to see the second ring. Walk out when the doors open and
take the glass bridge. The first volley hits as you cross. Commuters choose their
own exits and are outside weapon targeting and damage.

At the sorting floor, take the ramps down with the crowd or follow the elevated
gallery to the left. Both routes lead through Freight toward the hangar.
Approach Orion and hold **F** or click and hold the right stick to board.
Take the raised firing platform or pass the hoist at ground level. Turn left
onto the avenue. Clear the crossing, follow the column west and cover the
last Titan entering its berth. After ejection, aim at the illuminated grab bar and
press **E** or **LB**. The one-second aiming window slows the scene while you
retain full look speed. A miss retries the ejection.

The launch cradle releases once the hatch seals. After the flight toward Mars,
a Martian news bulletin shows the station attack and reports the outbreak of
war. Press **Space** or **A** to skip the broadcast once the anchor starts.

`--heavenfall-check` exercises both the separate multiplayer map and the campaign
route. `--first-light-views DIRECTORY` drives that solo route with game inputs
and saves first-person and overview shots using the Enthusiast preset. Captures
leave the player's settings unchanged. The old Olympus flight remains
a development fixture under `--olympus-views DIRECTORY`.

## Olympus

Fight for A at the Tank Farm, B at the Launch Cradle, C at the Railhead, D at the Cold Plant and E at the Brake House. Only pilots on the capture floor count. Both teams start on all five levels. Owned flags allow respawns without air superiority. Olympus has pilots and seven ground Titans. Aircraft, ambient infantry and drones are absent.

For a solo walk through the [depot](../../docs/research/bittitan/OLYMPUS.md), launch with `--olympus-demo`. You start at the rim of a volcanic gorge. Turn left to see *Second Shift* suspended above the freight incline. Back up about 15 m from spawn to reach the lit service road. Follow it toward the ship. The inland stairs lead to the Tank Farm and Cold Plant. Drop from the end of the short lookout onto the launch deck or use the switchback stairs. The storm repeats every 126 seconds.

Sprint straight along the **white chevrons** to land at the Brake House. Sprint off the **amber chevrons** without jumping and keep pressing forward to fall through the empty loading bay to the Railhead. Slow down before the amber edge and you land at the Brake House instead. The stairs behind the cable drums lead up to the service gallery. At the Railhead, use the steps on either side of the train to enter the cab or cross through the open freight car.

Two lift cars connect the Railhead, Brake House and launch deck. A striped gate closes across an empty shaft. Walk onto a docked car when the entrance lights turn cyan, or wait on the cyan boarding plate for automatic pickup. The overhead lights count down the three-second stop. Walk back out of the car or leave the plate to get off. Stay aboard or on the plate to continue.

Use the normal pilot weapons, movement, grapple and jump kit. **G** throws a grenade, **H** throws smoke and **R** reloads or restarts after defeat. Choose **Esc → Return to title** and confirm to leave the map. On the solo walk you can capture each flag in six seconds without opposition.

On Windows Vulkan, `bittitan.exe --olympus-views DIRECTORY` captures the rim, depot and storm, walks back and fires the pilot's rifle, then checks three pilot landings, a two-leg freight ascent, walking onto a car, riding down to the middle exit and walking against a closed gate. It also checks all five flag floors and joins a local match to verify bot arrivals. The curved horizon and storm layer use the Vulkan high-altitude sky effect.

**Training → Firing Range** opens the solo alpine campus. Walk straight through the atrium to practice. Press **F** or click the right stick at a hangar pedestal to deploy the machine behind it. **Tab** keeps quick deployment available anywhere. Ground Titans start on the apron and aircraft start in flight.

**Bomb drill.** As a pilot, walk through the atrium and turn right to the marked pedestal. Hold **F** or the right stick for two seconds to plant. The pilot raises a handheld controller and taps the keypad as its progress display fills. The 12-second countdown continues when you leave. Get at least 14 m away to watch the explosion, or release and hold the same control for three seconds to practice defusing. Finish before zero. Leaving the pedestal or releasing the control cancels a partial hold. The station resets after four seconds.

**Olympus tank.** Shoot the banded pressure vessel on the far right beyond the moving targets. It has 480 health and a 75 m blast radius. After eight seconds it returns once you clear the base. Run `bittitan.exe --range-views DIRECTORY` for captures of both drills.

A hit or station interaction selects a lane. Use the square button to restore that lane’s targets. The paired bars beside the moving lane pause or resume travel. Deploying refreshes only the last lane you used. Walking past a station and missing a shot leave that selection alone.

The HUD shows one segment per round in a magazine. Timers, heat and other continuous resources use a rounded meter. Health follows the gear bar. Translucent cards use background blur when the renderer supports color filters. Match results show the map just played, and the next roster shows the upcoming map.

The loading screen and leaderboard show views captured in the game. When the host has yet to identify the map, a Titan appears instead. The upload percentage tracks terrain vertices submitted to the renderer. Map construction and sign-in show an animated bar. After a match, click **Next roster** or press **Tab** to see the upcoming map and teams. Click **Final standings** or press **Tab** again to return.

To refresh the map artwork after a layout change, run `bittitan.exe --map-backdrops DIRECTORY`. Save all ten images at 1920 × 1080, including Roam and the daylight view of Downtown. Use PNG with the capture’s base name in `games/bittitan/materials/`, then rebuild `bittitan`.

## Experimental lighting

Choose **Settings → Graphics → Lighting → Ultra (Experimental)**. The preset
reduces daylight fill, strengthens direct sunlight, requests a 2048² sun map,
and adds short-range contact shading with restrained bloom. Map colors and
voxel shapes stay intact. **Ultra contact AO** controls the shading strength
with Off, Light and Full. Both choices are saved locally. **Standard** is
the default and ignores the AO setting. Alternate vision, targeting, spawn
views and explicit Graphics Lab trials keep their own lighting.

Run `build/windows-release/Release/bittitan.exe --lighting-views DIRECTORY`
for matching 1080p Standard and Ultra views of Downtown and Heavenfall. On
Windows, `./games/bittitan/measure-lighting.ps1` runs the same views offscreen
and samples the process's Windows 3D engine timer. Each setting gets 30 warmup
frames and three batches of 240 frames with one synchronous readback per
batch. This measures average engine time on a single 3D queue. It excludes
presentation and does not measure individual passes or live frame pacing.

Local Windows Release results with Vulkan on a Radeon RX 5700 XT (driver
32.0.21045.35002), 1920 × 1080, 4× MSAA and Full AO for Ultra. Values are
the median of three batch averages in milliseconds per frame.

| Fixed view | Standard | Ultra | Added |
| --- | ---: | ---: | ---: |
| Downtown lift court | 1.905 | 2.955 | 1.050 |
| Heavenfall station | 1.673 | 2.542 | 0.869 |

The larger sun map adds 12 MiB. The single-sample camera map adds 7.91 MiB
at this resolution and can stay cached after returning to Standard.

## Heavenfall

An evacuation train has derailed as Earth and the breakaway Mars colony fight for a rotating habitat. The breach has torn away the cargo side of the ring. Look through the station roof to see the opposite district hanging upside down.

The 8v8 station remains available in development checks. It is outside the public playlist for 0.23.0.

- **Gardens** has a high and a low road. The aqueduct rises 11 metres above the falls. Take the stairs through the apartments to reach it, or slip beneath it through the waterworks.
- **Central Station** splits at the clock. One Titan route drops eight metres to the rails. The other climbs nine metres onto the viaduct. Pilots can climb through the tilted train, cut beneath the wreck or cross the upper galleries.
- **Freight** runs over the back of a ruptured courier. Climb 21 metres up its hull, or take the dock road under the crane. The field clinic connects to the hold. Pilots and Titans have 65% gravity here.

Use the two wide cross streets to switch lanes in a Titan. On foot, look for the illuminated stripes. Wall-run the aqueduct beside the orchard, the blue service plates beneath the train, or the lintels above the freight doors. A higher run crosses the station on the outside of the glass bridge. Jump again to kick clear before the tracks rise. A pilot kill earns 5 points and a Titan kill earns 10, plus 5 if the pilot dies with it. The first side to 400 points wins, or the side ahead after 12 minutes. A tie continues until one side leads. Respawns take five seconds.

All sixteen pilots can field a walker at once. There are seven ground chassis, with no aircraft, grunts or drones. Kills charge the deployment meter. While you have no Titan it also gains one point every six seconds. At 20, press **T**, select a chassis, aim at clear ground and press **Fire**. Leave overhead clearance for the drop. Hold **F** beside the walker to board.

## New Eden

**New Eden - Noctis Labyrinthus - Mars** places the colony in the [Labyrinth of Night](https://www.esa.int/Science_Exploration/Space_Science/Mars_Express/Martian_labyrinth). The Garden sits on the valley floor, surrounded by the high plateaus of western Valles Marineris.

New Eden is a 960 m district in the Domination rotation. Cross the curved viaduct to the Garden, take the apartment stairs to the roof café or follow the suspended ore line up to the Iceworks. On the other side of the valley a glazed footbridge runs above the market road. All twelve buildings have interiors. The apartment block has an upstairs flat. The underground service passage links the Iceworks and power station. Pilots and walkers experience 20% less gravity outside.

The Garden has two walk-through blue gates. Pilots and Titans can fight inside. Fire and splash damage cannot cross the gates. A Sledge strike on C lands on the dome if confirmed outside or on the Garden floor if confirmed inside. The dome separates the blast and radiation on either side.

The optional server-only **24/7** room alternates 16v16 Domination and Team Deathmatch. Domination keeps its flag scoring. In Team Deathmatch the first team to reach 600 kill points wins. A grunt or Locust earns 1, a Hornet or Harpoon 2, a pilot 5 and a vehicle 10. Add 5 when the pilot dies with the vehicle. A tie at the end of a simulation step continues until one team leads.

## Pilot’s Gauntlet · Kilnworks

Under **Training**, choose **Pilot's Gauntlet**. Leave the dispatch bay to start the clock. Run across the roofs above the freight line, cut through the mill and casting shop and finish between the lamps in the loading hall. Press **G** to retry.

The timing lines are 679 metres apart. You can sprint through all five dips, slide down the grades or chain wall kicks above them. Grapple the crane blocks with blue work lights to swing across the factory floor. All nine splits count wide swings and high jumps. Cross the finish over the deck. Falling into the yard ends the run.

The practice target is separate. Each of the 15 amber targets left standing adds two seconds to the raw time. The best adjusted time is saved in `course-kilnworks-01.sqlite` in the Bit Titans profile. Skyhook records stay in their original file.

Run `bittitan.exe --gauntlet-check DIRECTORY` for an offscreen SDL replay of the ground and all-target routes with course views, retry and record checks.

## Domination

Choose **Multiplayer → Domination** to join a shared 16v16 match. A bot covers each open seat and takes over during a brief connection loss.

Domination alternates between Downtown and New Eden. The featured 24/7 room stays on the map selected by the operator.

During live rounds, the ambience control also adjusts distant gunfire and muffled blasts. In Domination, the sound builds as you approach a fight and fades as you leave. Each flag pairs opposing pilots, occupied ground Titans and grunts within 36 m, one per side. Six against one sounds like one pair. The strongest nearby fight sets the level, with the boost fading to zero at 110 m. Team Deathmatch keeps the quiet background mix.

The lobby shows both teams. Select **Choose loadout** or press **L**. Open the weapon list with a click or **Enter**, or cycle weapons with **Left** and **Right**. **Esc** closes the list or discards unconfirmed edits. Choose **Confirm and ready** or press **Space** with the list closed. The first confirmation starts a 15-second online lobby. Private play goes straight to the opening. A two-second flyover leads into three beats at your spawn. Movement, shooting, capture and scoring unlock together. Late arrivals join the current phase.

- Choose a primary, a sidearm and an anti-Titan weapon. The amber graph shows pilot body damage per shot out to 120 m. Move the pointer across it to read the damage at a distance. A dashed line compares a new primary or sidearm with your equipped weapon. Anti-Titan weapons show direct hits against both pilots and Titans.
- From the default AR, press **Left** once for the **F-303B** three-round burst railgun. One burst at 900 RPM drops a full-health Pilot through 45 m if all three rounds land, with straight railgun launch and a 1.35× reflex sight.
- Press **Left** twice from the AR for the **Model 2097** pump-action shotgun. A centered chest shot drops a full-health Pilot through 10 m. Release the trigger and let the pump return before firing again. The graph shows the maximum damage if all 18 pellets land.
- Press **Left** three times from the AR for the **XM64 Compact**, a steady automatic with a 1.15× red dot. It takes four body hits to drop a full-health pilot through 18 m, five through 45 m and seven beyond.
- Press **1** for your primary, **2** for your sidearm or **3** for your anti-Titan weapon. Open **Edit loadout** from the pause menu or press **L**, including while respawning. **Equip now** is available on foot within 5 m of spawn for the first 15 seconds, until you shoot or throw a grenade. Otherwise use **Save for next spawn**.
- In **Edit loadout**, open **Ordnance** (shortcut **4**) and choose **Frag**, **Smoke**, **EMP** or **Sticky**. Equip at spawn or save for the next spawn. Press **G** or controller **Y** to throw. All four share a 12-second recharge and launch at 64 m/s from a standstill.
- **Frag** bounces. Tap to throw or hold to cook the four-second fuse and release to throw. Each segment under the reticle represents one second. Aim higher for distance or bank a throw off a wall.
- **Sticky** sticks to the first surface or unit it hits. Its two-second fuse starts on release. The red light flashes faster as detonation approaches. Frag and Sticky both deal up to 440 damage, falling to zero at 20 m. Cover blocks the blast. Both can kill the thrower.
- **Smoke** bounces for 1.5 seconds before emitting a 20-second cloud with a 10 m radius. Smoke obscures vision and lets bullets pass through. **H** (D-pad left in Domination) throws smoke directly.
- **EMP** pulses on first impact. The pulse travels 20 m through walls and energy barriers. It destroys enemy drones, drains up to 1,000 shield points, slows enemy walkers by 30% and stalls enemy aircraft. Both movement effects last three seconds. Infantry, friendly units and hulls take no damage.
- Outside Domination, pause and activate the **Grenade** row to cycle Frag, Smoke, EMP and Sticky. Switching keeps the remaining recharge. In the Gauntlet, **G** still retries the course.
- Multiplayer hosts and clients need matching builds for the four grenade choices.
- Hold **Tab** for names and scores. The shaded score belongs to your team. A plane below a flag shows which team has air superiority there. The bright line marks an active capture bonus.
- On foot, the thin bar above your weapons tracks Titan deployment progress.
- Radar dots are grunts, triangles are pilots, hollow squares are Titans and planes are air units. Colors match the score strip. Teammates remain visible behind cover. A ring marks a firing position for 1.5 seconds after a muzzle flash reaches the client.
- Match the **A–E diamonds** in your view with the radar and score strip. Blue and red show ownership, ivory shows a neutral flag, and amber corners mark a contest. A pointer marks the capture surface. Distances are in metres. When flags line up, the nearest takes priority and overlapping details fade. Aim through a marker to clear the sight. A small triangle indicates an elevation difference of more than 15 m. Follow edge arrows to turn toward flags outside your view. When you enter a capture ring, its badge moves out of your sight and the score strip highlights that flag.
- Hold A, B, C, D and E to earn one team point per held objective every five seconds. First to 600 wins. A tie plays on until one team leads. Online results also serve as the next lobby. Use **Tab** to switch between final standings and the next roster. Press **L** to change gear and **Esc** from the editor to return. The next opening starts after 15 seconds if a connected Pilot has confirmed a kit. Combat resumes five seconds later. Private results wait for **Play Again** or **Main Menu**.
  - **New Eden** places A under the gantry in the rover workshop, B between the pumps at the Iceworks and C in the Garden. D is outdoors beneath the solar receiver. E is on the shuttle apron west of the terminal.
  - **Cinder Basin** places **A** in the West Desert, **B** on the North Mountain Summit (`+152 m`), **C** on the Central Runway (`0 m`), **D** in the South Valley and **E** in the East Forest.
  - **Fissure** spans a 216 m drop from **B** at Crown to **D** at Tide Dock. **A** at Intake and **E** at Dispatch face each other across the Crosshead bridge at **C**. Stand on an incline pad at either end of your base to ride up to Crown or down to the dock. The vertical lifts beside the bridge also stop at the suspended ship and Falls Gallery. On foot, run straight off either orange launch beam at Crown to land on the bridge. Sprint off the same beam to clear the bridge and reach the dock. If you miss, climb the orange-edged steps on either side of the pier.
  - **Downtown** spans 661 × 661 m. **A** and **E** sit in the West and East Exchange CQC courtyards (`+4 m`), **B** sits between the Citadel’s covered galleries (`+20 m`), **C** holds the covered Sky-Park Station (`+6 m`) above the `-6 m` Subway concourse, and **D** sits under the canopy of the 200 m canal tower’s sky garden (`+184 m`). Titans can cross the atrium. On foot, follow the amber or mint gallery to a striped pad and ride up. Both landings open behind cover. Flank through the planted terraces or push through the inner gates. Step back onto a pad upstairs to descend. Only the upper floor counts toward capturing D.
  - **Headquarters at C** rises directly above Sky-Park Station. C captures on the station floor between the two wings. Stand on the chevrons at either end of the concourse to board a glass elevator. The two cars alternate departures and each ride takes eight seconds. Upstairs, walk around the partition and take either staircase to the rooftop helipad 150 m above C. Use the same chevrons to ride down.
- Stay within the 12 m ring at objective grade. A lone pilot takes six seconds to neutralize an enemy point and six more to claim it. Opposing strength cancels. An occupied walker counts twice. Each grunt contributes one fifth of a pilot, up to four per side on each point. Parked walkers and aircraft cannot capture.
- During Domination or Team Deathmatch, open **Esc → Switch team** to replace a bot on the opposite side. A full team has no open human seats. You keep your loadout, personal stats and Titan meter. Vehicles stay behind and team scores stay unchanged. Choose a new spawn in Domination or redeploy at the new base in Team Deathmatch.
- Start each Domination round at **Home**. When joining a round in progress, confirm your loadout and choose a spawn. Click a symbol on the map or a row in the list, or use the arrow keys and **Enter** or the D-pad and **A**. Home is always available. You can also deploy at any flag your team owns and has air superiority over, even during a ground contest.
- The five-second respawn countdown includes up to 1.5 seconds of death camera. Press **Space** or **A** to skip it. Choose early and the camera will descend from the map into first person as the countdown ends. Take longer and the game waits for your choice, then plays the full descent. Losing the flag or air superiority clears the choice and keeps the time already spent waiting.
- Earn **1** for a grunt, **5** for a pilot or capture and **10** for a vehicle. The killing blow awards the vehicle points. When an enemy ejects in Last Stand or during a Flight countdown, the attacker who forced that state receives them. The kill feed shows the attacker, the weapon used at firing time and the victim. A bracketed chassis after a name means the vehicle was destroyed. A pilot death gets its own entry. Grunt deaths still score but stay out of the feed. Your score and Titan meter survive death. **T** opens the deployment menu on foot. Deployment costs **20** meter points. The meter stops filling while you own a vehicle, including a parked walker.
- For a walker, aim at clear ground and press **Fire** to confirm or **Aim** to cancel. The drop takes 2.5 seconds. Hold **F** near your walker to board. Hold **F** inside it to get out. Only its owner can board it.
- Dart launches in flight. Both teams share one Goliath in Domination (human pilots only; AI pilots do not deploy Goliath). If another pilot claims it first, you keep your 20 points. Blue squares mark visible teammates, including grunts. Hold **E** or controller **X** for 0.8 seconds to eject from a healthy Goliath. This returns you to your pilot in midair and frees the gunship for either team.
- Press **X** or controller **Y** to eject in Last Stand or during the three-second Flight emergency. An aircraft crash is immediately fatal.

Downtown, Cinder Basin, Fissure and New Eden have **60 grunts per team**. In Domination, one squad of five guards home, three take B, C and D, and eight reinforce or flank. Individuals take different routes, pause to cover teammates and spread out to guard the flag. The **Grunt Service Rifle** fires three-round bursts for 10 damage per hit, with at least two seconds between burst starts.

### Piston and Mule

The **Earth Expeditionary Forces (EEF)** use white and cobalt armor with a wide sensor visor. The **Martian Revolutionary Army (MRA)** fits rust-red panels, cooling fins and a single camera eye to the same chassis. Both versions have identical combat stats. Watch the identification lights for blue allies and red enemies. The Piston’s eye turns amber as it lines up a shot.

On all six battle maps, each team sends an eight-wheel **Mule** after one minute of live play. The truck backs into position over 20 seconds and lowers its ramps. It carries up to two tracked **Pistons**. The second rolls off at least three seconds after the first. EMP stops the truck and ramps for five seconds. Destroying the truck costs the enemy any cargo still aboard. A new truck can replace losses 90 seconds after launch, once the previous one has left or its 30-second wreck cooldown has ended.

Watch the camera above the turret. The Piston tracks you inside 45 m and commits to its aim half a second before firing. Its single shell deals 75 damage to infantry or 350 to a Titan. Use the three-second reload to flank it. The ribbed radiator takes double small-arms damage. A Piston has 600 hull and awards **4 points**. A Mule has 3,500 hull and uses the transport rewards. Neither unit captures flags. In Team Deathmatch a Piston adds 4 team points and a Mule adds 10.

Press **F9** in the **Firing Range** or before starting the **Pilot’s Gauntlet** clock to try a delivery. Press **F9** again to clear the drill. The freight bridge drill leaves course records alone.

Ground bots see 55° to either side of their aim. After you break sight, a pilot on foot can watch your last visible position for up to three seconds. If you hit a pilot from out of sight, the hit gives them a direction. They need to see you again and react before returning fire.

Pilots look for nearby cover or step back across the line of fire when they see their opponent shooting toward them. Even a miss can make them move. A hit keeps them on the defensive for about 1.5 seconds. Pilots defending a flag try to stay inside the ring.

On foot, AI pilots engage infantry up to 12 m with a Model 2097, 35 m with an SMG, 45 m with an XM64, 55 m with an AR, Heavy AR, Light AR or LMG, 60 m with an F-303B, 65 m with a DMR and 80 m with a sniper rifle. At 20 m and beyond, they wait at least 0.7 seconds after spotting you, or 1 second with a sniper rifle. Automatic fire comes in 0.25-second bursts with 0.55-second pauses.

When a fight starts inside 10 m, each pilot takes an extra 0.2–0.47 seconds to open fire. Automatic bursts last about 0.17 seconds, with 0.63 seconds between them. Their aim can drift past your shoulder even if you stand still. These adjustments taper off between 10 and 20 m and apply to both teams.

### Reinforcement flights

On Downtown, Cinder Basin, Fissure and New Eden, each team can have one VTOL and one drone carrier in the air. The VTOL brings up to ten grunts down two ropes near a fully secured friendly objective. It uses the team base if no suitable objective is available or in Team Deathmatch. The carrier releases up to eight drones through its side bays high over friendly territory.

A flight launches when five grunts or four drones need replacing, or when the oldest unassigned replacement has waited 30 seconds. The approach takes 20 seconds. After a safe return, that aircraft can launch again in 15 seconds. After a shootdown it takes 30 seconds. Requests keep aging while the aircraft is busy.

Both aircraft have 500 shield and 3,000 hull. Goliath EMP strips the shield and stalls the engines for five seconds. Watch for smoke and a slow descent. Grunts already on ropes continue down during the stall. Shooting down the VTOL cuts the ropes and the fall can kill them. Destroying either ship costs the enemy all troops or drones still aboard.

You can intercept the return flight too. On destruction, everyone who dealt at least 500 damage earns 5 points, including damage to shields. The final hit earns another 10, for up to 15 personal points and normal Titan meter credit. A shootdown adds exactly 10 team points in Team Deathmatch. Domination still scores by flags.

Run `bittitan_host.exe --transport-check` to verify the flight cycle, damage, rewards and multiplayer snapshots.

### The Trash Update · Air superiority

Each team starts with 24 Hornets, six Locusts and two Harpoons. Destroy a Hornet or Harpoon for two personal points or a Locust for one. All three fill your deployment meter while you have no vehicle.

- **Hornets** fly in loose groups of three at staggered heights. Four flights patrol B, C, D and home. Two higher flights cover the flanks, with one assigned to escort an active carrier. Every four seconds, two reserves pick separate objectives to reinforce. In Team Deathmatch, patrols shift toward groups of ground units. Fighters can spot Hornets, Harpoons and Darts within 350 m and fire within 250 m when the intercept is in reach. They approach from the side, spread their attacks across enemy drones and break off long chases to regroup.
- **Locusts** hunt in packs. Each flock marks one exposed ground enemy within 65 m and circles for up to three seconds. After a one-second warning, the scouts take turns firing a total of four pulses, 0.3 seconds apart. Each deals 8 base damage. Hit any scout to scatter its flock. Cloaking or breaking line of sight with every scout also stops further shots. The flock waits five seconds before hunting again.
- **Harpoons** can spot occupied enemy Titans within 220 m. They keep moving during a two-second warning, then dive at up to 55 m/s. Watch for the flashing amber nose. Shoot down the drone (90 HP), take cover, cloak or eject to break the attack. Only one Harpoon can dive on a Titan at a time. A hit deals 450 base damage to that walker alone.

- Stay within 120 m horizontally and 20–300 m above a flag's floor for two seconds. In overlapping zones, only the closest airspace center counts, measured in three dimensions from 160 m above each flag. Switching zones restarts qualification. Once qualified, you can fly out to 145 m. Leaving the altitude band, landing, cloaking or dying ends your influence. Over Downtown D, fly at 204–350 m.
- A Dart counts as three Hornets. Locusts, Harpoons and Goliath have no capture weight. The team with the air advantage neutralizes and captures 33% faster when already pushing the flag on the ground. Tied ground forces still stall. A bright line above the progress bar shows an active bonus.
- Listen for a two-second turbine whine when a Hornet dives. Get behind cover, destroy it or deal 52.5 damage during the run to drive it off. Each flag allows one pass every 20 seconds, including aborted runs.

From a Windows Release build, `bittitan.exe --domination-controls-check` checks all camera toggles, the 600-point victory and overtime, AI firing cadence, next-spawn loadouts, ejection credit, incoming hit feedback, Titan deployment and Domination spawn selection over loopback. Add an output directory to capture the spawn map, overhead view and approach. Run `bittitan_host.exe --domination-check` for the local multiplayer and round check, or `bittitan.exe --domination-views DIRECTORY` to render both daylight openings, load screens, lobbies and the itch.io gallery. In the source checkout, see the [UI guide](UI_GUIDE.md), [kit guide](CLASSES.md), [capture list](ITCH.md) and [verification record](ROUND_CHECKS.md). The variants `--domination-views-small` and `--domination-views-hd` check 800 × 600 and 1280 × 720.

## Deployments

Click a card to choose a chassis. Light, Medium, Heavy and Flight appear from left to right. Pilot is available only for instant switching. The table lists the keyboard and controller shortcuts.

| Key | Controller | Deployment | Health | Shield | Primary and abilities in slot order |
| --- | --- | --- | ---: | ---: | --- |
| 1 | RB | Vector · light | 1,500 | 500 | Twin Carbines · Shotgun Blast · Extended Dash · Conversion · Overdrive |
| 2 | D-pad up | Orion · medium | 2,000 | 1,000 | Rivet Driver · Missile Salvo · Instant Reload · Shield Lance · Escalation |
| 3 | D-pad right | Sledge · heavy | 3,500 | 1,500 | Slag Cannon · Cluster Missile · Titan Mines · Weapon Shield · TACTICAL NUKE |
| 4 | D-pad down | Dart · fighter | 1,500 | 1,000 | Sunbolt · Missile · Napalm Bomb · Cloak |
| 5 | D-pad left | Pilot | 100 | — | Twelve weapon slots and a grapple |
| 6 | Right stick click | Goliath · gunship | 3,500 | 1,500 | Three selectable guns · Cycle gun · Thermal · Skyshield · EMP |
| 7 | LB | Lynx · sniper | 1,500 | 1,000 | Longbow · Skybreaker · Recon Scan · Cloak · Mortar Barrage |
| 8 | Y | Ares · heavy | 2,500 | 1,500 | Minigun · EMP Impact Grenade · Lockdown · Shield Overcharge · Barrage Core |
| 9 | Left stick click | Quasar · medium | 2,000 | 1,000 | Splitter Rifle · Laser Shot · Tripwire · Vortex Shield · Laser Core |
| 0 | X | Viper · medium | 2,000 | 1,000 | Twin Flak · Hydra · Air Search Radar · Jammer · Skyfall Core |

### Titan abilities

Run `bittitan.exe --viper-views DIRECTORY` to capture six seconds of Viper's jammer, crossing flak pass, Skyfall launch and interception on the Cinder Basin runway. Play from `viper-1000.bmp` at 30 fps. The 50 frames starting at `pulse-1000.bmp` show the same opening pass from outside the cockpit. The matching cockpit mix is in `audio.f32` as 48 kHz stereo float PCM.

Inside a Titan, **1** activates Ordinance, **2** Tactical, **3** Defensive and **4** Core. Dash and flares have their own controls. Domination bots use the same kits.

**Core** fills from empty in 120 seconds while piloting a Titan with a Core. Each enemy Titan adds 33%, a pilot adds 15% and a grunt adds 2%, up to 100%. Parking preserves charge. Losing the Titan or dying resets it. The Domination deployment meter is separate.

### Close combat and Last Stand

Press **B** near a target to attack. A pilot alternates kicks and gun-butt strikes once per second, lunges up to 1 m and deals 100 damage to infantry. Pilots cannot hurt Titans with melee. Walkers can punch once every 1.5 seconds and lunge up to 5 m. Moving or landing on enemy infantry crushes them.

| Class | Chassis | Punch | Knockback | Last Stand |
| --- | --- | --- | --- | --- |
| Light | Vector, Lynx | 250 | 5 m | 400 HP |
| Medium | Orion, Quasar, Viper | 350 | 10 m | 500 HP |
| Heavy | Sledge, Ares | 450 | 15 m | 600 HP |
| Flight | Dart, Goliath | None | None | Three-second ejection window |

The first time a walker's health runs out, its health bar switches to caution stripes. Last Stand has no timer. Abilities and shield recharge remain available. An enemy walker can execute you with one punch through any remaining shields. A pilot can finish a walker with a suitable weapon.

Entering Last Stand gives no immediate reward. The finisher earns the Titan kill. Ejecting instead credits the attacker who triggered Last Stand or the Flight countdown. If the countdown expires with the pilot aboard, that attacker earns 48% total. Domination awards 10 points for a Titan and 5 for its pilot to the same attacker.

### Offensive drops

Choose a walker with **T**, aim at the ground and use **Fire** to confirm or **Aim** to cancel. An enemy Titan can occupy the landing site. The ring stays fixed while the incoming rush grows louder over 2.5 seconds. At touchdown a blue dome expands 3 m past the walker. The expansion destroys enemy Titans and kills their occupants, earning the caller 48% Core for each occupied Titan.

The dome blocks attacks across its surface from either direction. Enemy infantry inside take 50 damage per second. Once fully expanded, it keeps hostile Titans out. Hold **F** nearby to board. Protection lasts until you take control or 10 seconds from touchdown, whichever comes first.

### Chassis abilities

- **Viper** alternates flak cannons out to 450 m. An 8 m proximity fuse detonates on hostile air contacts for 72 damage. Fragments deal 36 damage to other exposed enemy air targets within 17 m of the burst. Ground targets require a direct hit for 36 damage. **Hydra** fires one 220-damage missile per visible air target ahead, up to four, and recharges in four seconds. With no targets it stays ready. Focus to prioritize a lock. **Air Search Radar** highlights air contacts within 600 m for eight seconds and widens the Hydra cone. **Jammer** interrupts dives and disrupts targeting within 320 m for four seconds. A purple wave of cells follows Conway’s Game of Life as it expands from the radar. **Skyfall Core** launches eight interceptors for 15 seconds. You can launch before a raid. They patrol above Viper and hunt aircraft, transports and drones within 450 m of the Titan. They retire with their owner and do not count toward air superiority.
- **Vector** alternates between two guns, firing 20 rounds per second from one 48-round magazine. Each round deals 15 damage. Shotgun Blast fires twelve pellets for up to 600 damage at close range. Extended Dash doubles dash distance for ten seconds. Conversion absorbs incoming attacks from all directions for four seconds, refilling up to 500 shield and discarding excess. Overdrive triples fire rate for fifteen seconds. A full magazine lasts 0.8 seconds in Overdrive and takes 1.27 seconds to reload.
- **Orion** fires ten 30-damage rounds per second with a 30-round magazine. Missile Salvo launches six rockets. Instant Reload refreshes Missile Salvo and Shield Lance only. The blue lance returns up to 400 shield based on actual damage to another Titan. Escalation adds 15% fire rate and magazine capacity for this life, then another five percentage points for each subsequent Titan kill, with no gameplay cap. The extra rounds become available on reload.
- **Sledge** hits for 240 damage every 0.6 seconds. Slag rounds deal up to 155 splash damage within 4.25 m. Cluster Missile triggers six secondary explosions after impact. Titan Mines drops two mines that only enemy Titans can trigger, each dealing 500 damage. Shoot a mine for 100 damage to destroy it. Weapon Shield blocks attacks crossing the barrier in front of the gun for seven seconds. Allies can shelter behind it.
- **Ares** takes 0.75 seconds to spin up. Hold **right click** to aim and spin without firing, or hold **left click** to spin up and fire automatically. At full spin, movement speed drops by 35%. The minigun fires 60 rounds per second from a 400-round belt and deals 500 damage per second if every round hits. At 50 m, the spread radius is 2.25 m while mobile and 1.8 m in Lockdown. Reloading takes three seconds.
- Press **1** to fire an impact grenade with a 16 m EMP radius. It removes up to 1,000 shield points without damaging the hull and slows enemy walkers by 30% for three seconds. Cooldown is 15 seconds.
- Press **2** on the ground to enter or leave Lockdown. Both transitions lock controls for three seconds. Once deployed, Ares stays in place, traverses 90° to either side of the starting heading, fires a tighter grouping and takes 40% less damage within 60° of its current aim. Press **3** for 1,500 extra shield points that expire after ten seconds, with a 30-second cooldown. Press **4** when charged for ten seconds of double-rate fire without belt consumption.
- **Lynx** fires one 400-damage Longbow round per second. Skybreaker needs an airborne lock. Recon Scan replaces Overcharge and reveals enemy silhouettes and weak points through cover for eight seconds within 250 m. Weapons still collide with cover.
- **Dart** fires five 60-damage rounds per second with light splash. Drop Napalm Bomb beneath the jet to ignite a 15 m radius for ten seconds. Fire deals 40 damage per second. Dart has no Core in this version.
- **Goliath** cycles three weapons with Ordinance. EMP destroys drones within 200 m in any direction, including through cover. Higher Downtown Hornet patrols now fly near 330 m, within reach of the 400 m orbit.
- **Quasar** runs a shared 10-second energy pool across its abilities. Its **Splitter Rifle** fires 40-round plasma bolts (22 damage at ~8.6 rounds/s) for free while hip-firing, and refracts into a 3-bolt **Split Shot** (3 × 16 damage, 7.5% energy per shot) while aiming; hip-fire weak-point hits restore 2.5% energy. Press **1** for **Laser Shot** (300-damage precision beam, 55% energy, 1-second cooldown). Press **2** for **Tripwire** (three connected laser pylons that trigger on any enemy for 400 damage, 35% energy). Press **3** to raise **Vortex Shield** (drains energy over up to 2.5 seconds while catching up to 1,200 incoming damage; press **3** or **Fire** to reflect 75% of the caught volley back). Press **4** when charged for **Laser Core** (a 0.6-second accretion charge followed by a 3.0-second continuous piercing quasar jet dealing 600 damage per second).

**Cloak** leaves a faint shimmer on Lynx and Dart for six seconds. Attacking reveals you. Cloak breaks locks and stops new acquisition. Use flares against missiles already in flight. Lynx Recon Scan can reveal you through walls. Goliath Thermal requires a clear sight line.

### Primary fire

These figures assume body hits during continuous fire and exclude reloads, splash, weak points and Core bonuses. All Titan weapons, including Dart and Goliath guns, have 70% less vertical kick and horizontal drift. Each weapon keeps its recovery timing.

| Titan | Damage per round | Rounds per second | Damage per second | Magazine |
| --- | ---: | ---: | ---: | ---: |
| Vector, both guns combined | 15 | 20 | 300 | 48 |
| Orion | 30 | 10 | 300 | 30 |
| Sledge | 240 | 1 per 0.6 s | 400 | 6 |
| Lynx | 400 | 1 | 400 | 5 |
| Ares | 8⅓ | 60 | 500 | 400 |
| Quasar (hip-fire Splitter Rifle) | 22 | 60/7 (~8.6) | 189 | 40 |
| Viper (Twin Flak, air / ground) | 72 / 36 | 10 | 720 / 360 | 48 |
| Dart | 60 | 5 | 300 | 32 |

### Overhead strikes

With Core full, press **4** or **D-pad down** in Sledge or Lynx. Move the circle with the mouse or right stick. Fire confirms, Aim or Escape cancels. You remain vulnerable while choosing. Only an accepted strike spends the charge. You can resume combat immediately, and a confirmed strike continues if you eject or die.

- **TACTICAL NUKE** gives eight seconds of warning. The 50 m blast kills enemies and the caller through cover and shields, leaving teammates safe. There is no emergency ejection from the blast. Listen for Geiger clicks around the contaminated ground. Radiation covers the same 50 m radius for two minutes and deals five damage per second. Overlapping zones share a single dose per second.
- **Mortar Barrage** gives three seconds of warning, then rains down 90 rounds over 45 seconds in a 30 m radius. Incoming shells can hit roofs and other solid cover.

### Health and shields

The blue shield takes the first hit. When it breaks, luminous fragments scatter and any remaining damage comes off red health.

Walker shields start recharging after six seconds without damage and refill from empty in three seconds. Dart and Goliath wait twelve seconds and refill in six. Conversion and Shield Lance restore shield only. Pilots have health only.

Red arcs around your crosshair point toward incoming fire on foot, in a Titan and in flight. An arc above the crosshair means ahead, below means behind. The arcs turn as you look around and fade over 1.5 seconds. Pilots get a wider red arc that stays visible through a lethal hit and clears on respawn. You can see up to three incoming directions at once, including hits absorbed by your rechargeable shield.

A blue hit marker means the shield absorbed the hit. Yellow means you damaged a Titan’s health. A larger orange X with capped ends marks a critical hit on a Titan’s exposed cab. Pilot and grunt headshots deal 1.25× direct damage. For example, a 60-damage Rail DMR shot deals 75 to the head. Except for Colossus and Shield Lance, a direct hit on a walker cab or aircraft canopy deals 1.5× damage to the part that gets through the shield. You hear a crack when your own shield breaks.

### Controls

Open **Esc → Settings → Controls → Key bindings** or press **K** while paused. Use Left to browse categories and Right to choose an action. Click a row or press Enter, then press the new key. Enter confirms a swap and Esc cancels it. Controls also offers invert Y, mouse handedness and separate mouse and stick sensitivity. HUD prompts follow your bindings and input device. The controller names below use Xbox labels.

| Action | Keyboard / mouse | Controller |
| --- | --- | --- |
| Move, bank or throttle · look | WASD · mouse | Left stick · right stick |
| Primary · hold focus or zoom | Left · right mouse | RT · LT |
| Aircraft camera · reload or redeploy after defeat | V · R | Y · X |
| Jump, jets, climb or skip kill camera | Space | A |
| Descend or land | Left Ctrl | B |
| Sprint · crouch/slide · grapple | Shift · C or left Ctrl · E | Left stick click · B · LB |
| Pilot hero | Q | D-pad Down (tap) |
| Ordinance · Tactical · Defensive · Core | 1 · 2 · 3 · 4 | RB · D-pad up · right · down |
| Walker dash | C | B |
| Dart free look · Sonic Boom | Hold left Alt · C | Hold LB · right stick click |
| Aircraft flares | 5 | Left stick click |
| Strike confirm · cancel | Fire · Aim or Escape | RT · LT |
| Lynx optic, 3× or 12× | Scroll or X | D-pad left |
| Goliath gun cycle | 1, scroll or X | RB |
| Goliath manual orbit | C | LB outside orbit |
| Goliath camera hold or release · next target | F · Q | LB · right stick click |
| Goliath night vision · thermal override | N · 2 | D-pad left · D-pad up |
| Pause · deployment | Esc · Tab | Start · Back |

**Full Pilot rack** · Keys **1–9**, **0**, **-**, **=**, **[**, **]**, **\\** and **Semicolon** select AR, SMG, Sniper, LMG, Rail DMR, Rocket Launcher, Sparrow, Heavy AR, Charge Rifle, Pistol, Light AR, Side Winder, XM64 Compact, Model 2097, F-303B and M6 Magnum. On a controller use RB and the D-pad for the first five and click the right stick to cycle through the rest.

- **Semicolon · M6 Magnum** carries six rounds and reloads in 1.7 seconds. Each trigger pull kicks straight up. A body hit deals 55 damage through 24 m, 38 through 60 m and 25 beyond. Choose **Classes → Edit class → Sidearm** to take it into a match. Existing classes keep the Pistol.
- **1 · AR** fires 600 rounds per minute.
- **= · Side Winder** fires six mini-rockets per second from a 30-round magazine. Each hit deals 50 damage to Titans or 33.4 to pilots. Its rockets are one third the size of a Rocket Launcher round and travel at two thirds the speed.

- **8 · Heavy AR** fires 500 rounds per minute from a 24-round magazine and uses a 1.45× red dot. Each shot deals 33.4 damage through 50 m and 25 beyond. It kicks harder than the standard AR. Titan armor stops Pilot bullets.
- **9 · Charge Rifle** carries four shots and uses the Rail DMR’s 1.8× sight with a red dot. Hold fire for one second. A red targeting line gives opponents a warning as the meter fills and the whine rises. Release early to cancel without using ammunition. The red beam punches through up to four targets and stops at solid cover. It deals 390 base damage out to 420 m, or 400 against each Titan it hits.
- **- · Light AR** is a low-recoil energy carbine with a 33-round power cell and a 1.20× cyan reflex sight. It fires 12 rounds per second, dealing 20 damage through 35 m and 16.7 beyond.
- **[ · XM64 Compact** fires 750 rounds per minute from a 30-round magazine and reloads in 1.2 seconds. Each round deals 25 damage through 18 m, 20 through 45 m and 14.3 beyond. It kicks less than the SMG but fires more slowly.
- **] · Model 2097** carries six shells, cycles the pump in 0.8 seconds and reloads in 2.4 seconds. The dashed circle shows the spread of the 18 pellets when firing from the hip. Raise the iron sights for a clear view. Each pellet deals 10 damage through 15 m, 7.5 through 25 m, 5 through 35 m and 2.5 through 50 m. Beyond 50 m it deals no damage. Hits below the waist deal half damage. Titan armor stops the pellets.
- **\\ · F-303B** is a bullpup three-round burst railgun with a 30-round magazine (10 bursts), a 1.35× reflex sight and a 1.4-second reload. Each pull fires three straight-launch rail rounds at 900 RPM with a 0.27-second pause between bursts (450 RPM sustained). Each round deals 34 damage through 45 m (102 per full burst) and 25 beyond. Titan armor stops Pilot rail rounds.

**Anti-Titan damage** applies to direct hits. Charge Rifle deals 400, Rocket Launcher 600 and Sparrow 500. The normal 1.5× weak-point bonus applies only to damage reaching the hull. Rocket Launcher and Sparrow keep their usual splash, based on 108 and 155 damage respectively. A direct hit never adds splash to the same target.

Pilot guns kick back into the shoulder, then recover at different rates. The hip-fire flare fades as you aim. The barrel still lights nearby surfaces. A hit gives a short metallic tick and marker. A finishing hit adds a second, lower snap and an orange marker.

While you move on foot, the lower-left HUD shows your horizontal speed in m/s beside **Pilot**. The number disappears when you stop.

### Street movement

- **Walkers** can sprint, tap jump or hold through liftoff for a low, steerable boost. Release to coast. A full burn lasts one second. A second on the ground refills an empty pack.
- **Pilot** — Tap C, left Ctrl or controller B while standing or walking to toggle crouch. You can move at reduced speed while crouched. Tap again, sprint or jump to stand when there is headroom. Press the same crouch control during a sprint to slide. Press Space again with a direction to fire a brief directional jump-kit boost while preserving horizontal momentum. Gravity continues acting during the boost and takes over fully once it ends. Landing or establishing a run on a fresh wall recharges the kit. A turquoise bracket beside the reticle shows the attached side. Hold forward through small gaps, then press Space to kick away.
- **Slide into a jump.** Hold C, left Ctrl or the east face button as you land, or tap up to eight simulation ticks early (133 ms). A running start still gets a single 12% kick. Landing fast carries the speed you already have, even with the stick centered. Steer down a metro ramp to accelerate, pull back to brake, then jump to carry your speed. With a slide queued, a jump just above a walkable floor can wait up to four ticks for contact, saving your jump kit.
- **Grapple** with E or the left bumper on foot. Aim at terrain or a friendly or enemy ground Titan 3–46 m away, tap E and steer across the pull with WASD. A hook on a Titan follows its movement and rotation and releases if the Titan is destroyed. Press E again to coast or Space to release and use an available jump. The line also releases on arrival, obstruction or timeout. The black and yellow line stays attached as you swing past the anchor. You have two charges. Each successful latch spends one and they refill one at a time every five seconds without restarting an active recharge. A miss costs nothing.
- **Ride a Titan** by landing on top of a friendly or enemy ground Titan or letting the grapple pull you all the way in. One pilot can ride outside, look around and fire their own weapons while the driver stays in control. Jump to launch off in the direction you're facing, or tap grapple to let go. Landing costs no grapple charge. A blocked path or destroyed Titan ends the ride.
- **Descent** on pilots uses full unassisted gravity on normal jumps, post-boost falls, ledge drops, grapple releases and ejections. Unpowered walkers keep their separate fall cushion toward 10.5 m/s and brake near a landing. A full Vector burn takes 91 ticks to descend from 8.24 m in the 60 Hz flat-deck replay.
- **Dash** with C. Walkers dash in the direction held with WASD, or forward if no direction is held. Vector stores three charges, Orion two, Sledge and Lynx one each. The blue meter refills one charge every three seconds, independently of jet fuel. Press C again for each dash. On foot, C toggles crouch or starts a sprint slide.

Defeated enemies return after 90 seconds once living players are at least 45 metres from their post. Redeployment resets only your own loadout. The shared NPC kill count lasts for the session.

### Ground Titan feedback

Pilots and ground Titans stay in first person, including while boarding a walker. **V** or controller **Y** switches between cockpit and chase views on Dart and Goliath in manual flight. Goliath retains its orbit sight. Firing produces a short muzzle flare that follows the barrel through recoil. The flare is violet for Lynx and amber for the other walkers. Each walker cycles through three primary reports. In the cockpit a second, quieter sound follows the mount as it moves. The five lights on the mount show spin-up on Ares and primary recovery on other walkers. Lynx has a longer return stroke.

A spark shows contact with an actor, including a deflection on armor. The short double tick and the hit marker indicate confirmed damage or a scored practice plate. Scenery throws dust and fragments. Slag shells keep their explosive impact.

### Flight and counterplay

In manual flight, aim with the mouse to set your bearing. The aircraft turns toward your aim. Bank with **A/D** to turn the camera with the aircraft.

**Damage and crashes.** Blue flashes show shield hits. Red flashes show hull damage. Aircraft trail smoke as the hull deteriorates. At 25% health or below, the screen edges pulse red. Recharging your shield leaves hull damage intact.

**Collision ahead** warns when your current course puts the fuselage or a wing on a collision path. Striking a building or other solid obstacle destroys Dart or Goliath, even with Skyshield active. Normal runway landings and the automatic turn at the map edge remain safe.

After a crash or fatal hit, the camera shows the explosion for 1.5 seconds. You stay down until you press **R** or controller **X** to redeploy, or choose another chassis with **Tab** or **Back**. Both aircraft return in flight.

**Dart** starts in the air. Hold climb and throttle, then release climb to hold altitude. In open air, Space climbs and Ctrl descends at up to 40 m/s. Cruise is 17 m/s, full throttle 54 m/s and brake 10 m/s. Hold free look to glance away without steering and release to recenter. Sonic boom lasts two seconds and refills in three seconds. The 350 m ceiling applies even during a boost. Dart's single flare recharges in ten seconds.

**Air locks.** Hold focus with Dart, Lynx or Sparrow until the lock completes. Dart follows the nose marker. Airborne enemy aircraft, Hornets and Harpoons are eligible; landed aircraft are ineligible. The lock takes 0.75 seconds, pauses briefly behind cover and never transfers progress to another actor. Dart and Lynx keep the 465 m lock limit; a pilot's Sparrow extends lock range (720 m) and flight time against airborne enemy Goliaths so clear near and far orbit passes from Downtown spawn and objectives can be intercepted. Dart can also use its first ability without a completed lock. Lynx's first ability and the pilot's Sparrow require a complete lock. Aircraft receive separate **Tracked** and **Incoming** warnings. A flare breaks tracking. A missed seeker cannot turn around for another pass.

**Titan weak spots.** Aim for the bright amber window at the center of the upper body, from the front or back. Direct hits to the cab deal 1.5× damage to exposed hull. Shields absorb normal damage first. Shoulder hits deal normal damage.

**Domination colors.** During play, blue marks your side and red marks opponents, whichever team you joined. Unowned flags stay neutral. The lobby keeps the team names.

**Pilot aim and recoil.** Each round uses the sight direction after your latest look input, before recovery and the next kick. Pulling against recoil cancels that much of the return on each axis. Pull farther to move your resting aim. The Sniper's bolt cycles with the scope centered. See the [FPS Bible](../../docs/FPS_BIBLE.md) for the range drills and checks.

**Bullet travel and tracers.** Ballistic rounds and visible tracers continue through playable sight lines (640 m for standard pilot, walker and Dart guns; 700 m for Rattler; 800 m for Sniper and Longbow) with drop, bounded lifetime and solid cover collision while keeping the 60 m same-tick close-range sweep. Multiplayer prioritizes relevant travelling tracer segments within the 32-tracer snapshot cap.

**Ground counters.** All seven walkers can contest Dart. At 90 m and above, Lynx's Longbow and Skybreaker and Viper's flak and missiles can reach Goliath. Sledge needs a direct Slag cannon hit for half damage. Orion needs a direct rocket hit. Vector can punish Goliath below 90 m. In the air, watch for player-controlled Darts and other Goliaths.

**Street relay.** Walk onto the ready pad near X −142, Z 0 to start an eight-second protected crossing. Ground players within its 24 m radius and below its 11 m height are safe from aircraft damage and Locust marking. Ground combat continues inside. The pad takes 30 seconds to recover after the field closes.

### Goliath

Goliath enters above Downtown. Cruise is 12 m/s, full throttle 28 m/s and the ceiling is 450 m. Guns fire forward in manual flight.

1. Release bank and altitude controls at 90 m or higher, then press **C** or controller **LB** to enter a 224 m radius orbit. If the circle is blocked, climb or reposition. The side camera faces into the district as the aircraft joins the circle. Press C again, bank or change altitude to resume manual control.
2. **Watch a point or follow a Titan.** In orbit, press F near visible Titans, Hornets or Harpoons to follow one. Q cycles through up to three candidates. With no candidate, F holds a visible terrain point. Press F again to release. Cover and the side camera's travel limits can break tracking. Individual pilots and Locusts stay out of the list.
3. **Choose a gun.** Rattler has a short spin-up, 6× zoom and a heat limit. Rattler rounds deal 8 direct damage and up to 3 splash damage within 1.5 m to other infantry, drones and Titans, whether the round hits terrain or an actor. Hammer uses 4× zoom and reloads its twelve-shot magazine automatically. Colossus is a single-shot cannon with 2× zoom and a six-second reload. All three guns fire along the side sight in orbit and can aim 88° below the horizon. In manual flight they fire straight ahead. A direct Colossus hit deals exactly the target Titan’s maximum hull health. Even one point of shield saves a full-health Titan. A shieldless Titan goes down or enters the Domination emergency window. Skyshield absorbs one direct hit and breaks. Splash damage falls off. Each gun recovers independently while another is selected.
4. **Manage visibility and protection.** Night vision toggles freely. Thermal overrides the current view for ten seconds, then recharges for 25 seconds. Neither mode reveals actors through solid cover. Key 5 or left stick click releases a flare from your two charges. Spend them at least one second apart. One charge returns every twelve seconds without restarting the first recharge. Ability 3 raises Skyshield for three seconds on an eighteen-second cooldown.

Enemy player kills start a death camera (up to 1.5 seconds in Domination, 3.5 seconds elsewhere) that eases toward the attacker's fixed position at the lethal event (or the disabling attacker's position on a delayed critical death) without following a replacement occupant. For aircraft destroyed directly, that includes the opening 1.5-second explosion view. Successful ejections and deaths without a known attacker do not pan. Press Space or A to skip the Domination death camera or the pan, L for Domination loadout, or R/X to redeploy in Harbor.

**Diagnostics.** If a fatal exception closes the desktop game, its version and error message are saved in `%APPDATA%\Birch\BitTitan\last-error.log` on Windows. F3 shows air counts and the latest public and private snapshot sizes in Harbor. F6 toggles CSV recording under the Bit Titans preferences folder in `traces`. F7 marks a sample. The trace includes position, speed, frame time, deployment, orbit, tracking, warnings, optics, flare charges and both payload sizes.

## Local build and checks

For release builds, follow the [patch notes checklist](../../docs/PATCH_NOTES.md) and [Windows promotion procedure](ITCH.md#promote-a-tested-commit).

After setup, run `py -3 scripts/check.py --scope bt` for the Windows game,
host and headless checks. Add `--gpu` for client, small-menu and controls checks.
Use the [engine scope](../../docs/BUILD_SCOPES.md) as well for shared physics or
engine changes. The commands below are individual drills for specific changes.

For a first build, follow [Windows setup](../../docs/DEVELOPMENT.md#windows-1011-x64)
and [build and launch Bit Titans](../../docs/DEVELOPMENT.md#bit-titans).
Build without testing with `py -3 scripts/build.py --scope bt`. The checks below are optional for local play.

### Pilot hero checks

Run these commands from the repository root after a Windows Release build.

```powershell
$bin = 'build/windows-release/Release'
& "$bin/bittitan_host.exe" --pilot-check
& "$bin/bittitan_host.exe" --capacity-check
& "$bin/bittitan.exe" --domination-controls-check artifacts/pilot-controls
& "$bin/bittitan.exe" --domination-views-small artifacts/pilot-hud-small
& "$bin/bittitan.exe" --domination-views-hd artifacts/pilot-hud-hd
& "$bin/bittitan.exe" --domination-views artifacts/pilot-hud
```

The pilot check covers the six range abilities, bot choices, cover, jamming and effect expiry. The capacity check sends 32 simultaneous doubles to 32 viewers. The controls replay connects five clients and captures `echo-subway.bmp` with three silhouettes behind the pillar. It also compares Cinder Basin simulation times with abilities on cooldown, ordinary bots and 32 moving doubles. The view commands capture each ability icon beside the grapple display at 800 × 600, 1280 × 720 and 1920 × 1080.

### Pilot AI experiment

Run `build/windows-release/Release/bittitan_host.exe --pilot-check` to check sight loss and cover at the Downtown subway pillar, then replay an 8 m crossing against two AR pilots. The shooters stay in place. The target either stands still or reverses its strafe every 32 ticks. The check counts survivors at 1.5, 2 and 3 seconds across 48 starting phases. The target never shoots back, so these counts measure time to respond. Use `--domination-check` for accuracy at other ranges and full matches.

In the local Windows Release replay, the largest change was how often a stationary pilot survived the opening bursts. Each row uses the same 48 starting phases before and after tuning.

| Target | Alive at 1.5 s | Alive at 2 s | Alive at 3 s |
| --- | ---: | ---: | ---: |
| Standing still | 0 → 28 | 0 → 3 | 0 → 0 |
| Strafing | 48 → 47 | 38 → 40 | 16 → 21 |

**Future comparison with players.** A useful target for a replacement pilot is how a typical player behaves in the same situation. With opt-in playtests, compare time from first clear sight to first shot, first-burst hit rate, time to reach cover after a hit and survival against two opponents. Group encounters by weapon, distance, target motion and number of attackers. Include encounters where the player never fired. Weight players equally so frequent players do not dominate the results, then test the tuning on separate matches. This experiment uses scripted encounters and collects no player data.

### Fissure checks

Run these from the repository root after building the Windows Release client.

```powershell
& build/windows-release/Release/bittitan.exe --fissure-check
& build/windows-release/Release/bittitan.exe --fissure-views artifacts/fissure
```

The first command compares host and client collision, drives characters against cover and through exits, and checks drops, lift travel, flag heights, airspace and a 16v16 bot match. The second captures the routes and landmarks in clear weather and during the snowstorm. On Windows and Linux, it also joins a local host, shows the lobby and drives a pilot from the west spawn into the A ring.

### Heavenfall checks

From the repository root after building the Windows Release client, run

```powershell
& build/windows-release/Release/bittitan.exe --heavenfall-check
& build/windows-release/Release/bittitan.exe --heavenfall-views artifacts/heavenfall
```

The first check exercises route clearance, a sixteen-client local lobby, simultaneous Titan deployments, scoring, replay and a full bot round. The second renders the three lanes, interiors and orbital skyline, then drives a local client through the countdown and out of the west bay to the wreck. It also captures live Titan engagements as they happen in each lane.

### New Eden checks

Run these from the repository root after building the client and host.

```powershell
$bin = 'build/windows-release/Release'
& "$bin/bittitan_host.exe" --eden-check
& "$bin/bittitan_host.exe" --domination-check
& "$bin/bittitan.exe" --eden-views build/windows-release/eden-views
& "$bin/bittitan.exe" --map-profile downtown
& "$bin/bittitan.exe" --map-profile eden
```

The focused host check covers the featured playlist, score boundaries, Garden, indoor routes and bot activity. The longer Domination check also covers the regular rotation. The view command renders the district and interiors. The profile runs the same 240-frame orbit in both cities after 30 warmup frames. It reports CPU frame time including renderer waits. It excludes load time, active fights and map transitions.

### Olympus cliff performance

Run `build/windows-release/Release/bittitan.exe --map-profile olympus` to sample the opening cliff view with the pilot's rifle and HUD. The profile advances the simulation and measures 240 offscreen frames after 30 warmup frames. CPU wall time includes drawing and renderer waits. It excludes simulation, initial uploads and the one-time cloud texture bake.

On Windows Vulkan at 1920 × 1080 with a Radeon RX 5700 XT, two runs averaged 19.00 and 19.35 ms per frame before caching cloud coverage. With the 1 MiB coverage texture, both runs averaged 3.02 ms and the 95th percentiles were 3.33 and 3.34 ms. Both versions used the same 4,726,806 terrain vertices and 18 storm samples per ray at most. These measurements cover the opening view only. Live frame rates and later storm phases can differ.

With the freight depot, moving cars, shadows and detailed surfaces in place, the same 1080p opening view averaged 3.53 ms over 240 frames. The 95th percentile was 3.84 ms. The static map contained 5,941,122 vertices.

### Focused headless airspace check

With dependencies installed and testing enabled, run from the checkout root. This target exercises flight and takeover, drone behavior, the relay and snapshot bounds without opening a game window. Use the client checks below for rendering, input and sound.

On Windows, use the configured Release tree.

```powershell
py -3 scripts/native_env.py -- cmake --preset windows-release -DBIRCH_SCOPE=bt
py -3 scripts/native_env.py -- cmake --build --preset windows-release --target bittitan_airspace_tests
& build/windows-release/Release/bittitan_airspace_tests.exe
```

On Linux, use the configured Ninja tree.

```sh
cmake --preset release -DBIRCH_SCOPE=bt
cmake --build --preset release --target bittitan_airspace_tests
ctest --test-dir build/release -R '^bittitan_airspace$' --output-on-failure
```

### Client and multiplayer checks

Run these PowerShell commands from the checkout root. The co-op test uses local loopback networking and does not require a public account.

```powershell
py -3 scripts/native_env.py -- cmake --preset windows-release -DBIRCH_SCOPE=bt
py -3 scripts/native_env.py -- cmake --build --preset windows-release --parallel 1 --target bittitan bittitan_coop_acceptance_tests bittitan_motion_tests -- /nodeReuse:false
& build/windows-release/Release/bittitan_motion_tests.exe
& build/windows-release/Release/bittitan.exe --engine-version
& build/windows-release/Release/bittitan.exe --check
& build/windows-release/Release/bittitan.exe --playtest artifacts/bittitan-pilot
& build/windows-release/Release/bittitan.exe --playtest-small artifacts/bittitan-pilot-small
& build/windows-release/Release/bittitan.exe --basin-check artifacts/bittitan-basin
& build/windows-release/Release/bittitan.exe --overhead artifacts/bittitan-basin
& build/windows-release/Release/bittitan.exe --city-views artifacts/bittitan-city/views
py -3 scripts/native_env.py -- ctest --preset windows-release -R '^bittitan_coop_acceptance$' --output-on-failure
```

`--check` replays pilot input, checks the centered sight and hip crosshair during firing and reload, and mixes full magazines with simultaneous hit confirmations at maximum master and effects volume. The two playtest commands also save offscreen sight transitions and 48 kHz stereo float audio for the pilot shots. The five-client check covers the first four sights, the first-person camera lock, the Heavy AR red dot and a Charge Rifle shot seen by another client.

On Windows with Go installed, the Bit Titans target builds the matching native host and helper. Follow the [hosting guide](HOSTING.md) to export the server settings before packaging the public client. The following install stages just the game component without configured server settings.

```powershell
& .tools/python/cmake/data/bin/cmake.exe --install build/windows-release --config Release `
    --component BitTitan --prefix artifacts/birch080/BitTitan
```

The executable loads the adjacent `bittitan-foundry-assets` directory from any working directory. Its materials are local Bit Titans textures. The WAVs are generated by `audio.py` and the SPIR-V files are the shared Birch shaders from this build. Distribution includes the repository license, third-party notices, and dependency lock. The [audio comparison](../../docs/research/bittitan/README.md) is a separate local fixture.

### Pilot movement playtest for 0.8.2

Use matching clients and host. In Cinder Harbor, swing toward a station ramp, release, hold slide, ride the slope and jump toward a second anchor. Try both ramp steepnesses. Repeat with the camera facing across the ramp, then with reverse input. Watch the slide and the cable from a second client. Check the wrist connection at different fields of view, the sight during aim, the slide sound under low ceilings, and the second charge before the first has refilled. Repeat on a controller with inverted look and reduced bob. These are manual checks.

### Movement comparison

Both playtest commands save `pilot-jumps.csv` from the Gauntlet staging deck. The replay taps Space on tick 1 and again on tick 25 for the boosted sample. The glide keeps the 3.64 m peak at tick 45. Descent takes 87 ticks (1.45 s), up from 53 ticks (0.88 s). The last airborne sample falls at 2.86 m/s, down from 5.11 m/s. A single jump descends from 1.91 m in 42 ticks. In the separate Sunspire sprint replay, the longer glide extends double-jump travel from 18.97 m to 24.87 m.

The `--check` flat-deck replay compares the earlier motor tuning with the current combat controls. It measures 60 Hz simulation ticks to 95% forward speed, the first backward movement after reversing, and a stop below 0.1 m/s after release. The pilot sprints and walkers use normal pace. These figures exclude device, network and display latency.

| Deployment | Accelerate | Reverse | Stop |
| --- | --- | --- | --- |
| Pilot | 17 → 8 | 17 → 8 | 18 → 8 |
| Wisp | 46 → 7 | 49 → 7 | 34 → 5 |
| Rivet | 46 → 8 | 49 → 9 | 34 → 6 |
| Bastion | 46 → 10 | 49 → 11 | 34 → 7 |

The walker replay also holds Shift for 100 ticks, then releases movement. The last two columns measure peak height above the flat deck after tapping Space or holding it through a full burn.

| Titan | Walk (m/s) | Run (m/s) | Run stopping distance (m) | Tap (m) | Full burn (m) |
| --- | ---: | ---: | ---: | ---: | ---: |
| Wisp | 7.8 | 14.43 | 0.86 | 1.54 | 8.24 |
| Rivet | 6.6 | 12.21 | 0.95 | 1.29 | 7.36 |
| Bastion | 5.5 | 10.18 | 0.98 | 1.05 | 6.50 |

Birch's optional `birch/particles.hpp` samples a seeded burst from simulation age into caller-owned space for up to 512 particles. Bit Titans uses a 104-spark preset. Only the host's death event is replicated. Dangerous Cavern keeps its existing effects, motor, saves and network format.

### Skyhook checks on 2026-12-14

BitTitan 0.7.1 passed `--check`, `--playtest`, `--playtest-small`, `--basin-check` and 34 focused CTests including the two-process co-op test and Fabric. The SDL replay completed all ten gates on the recovery route and on a 15-hit run with a 26.5 m/s grapple release. The five-client loopback check confirmed one +5 player award, independent scores, respawn and a visible remote grapple. Both 1280 × 720 and 800 × 600 ran offscreen. The full CTest suite, human input feel and separate LAN machines were not tested for this update.

```powershell
python games/bittitan/record.py build/windows-release/Release/bittitan.exe .tools/video-0.5.2/ffmpeg.exe artifacts/bittitan-air/Skyhook.mp4 --gauntlet
```

### Windows verification on 2026-12-14

BitTitan 0.7.0 on Birch 0.6.8 passed `--check`, `--playtest` (1280 × 720), `--playtest-small` (800 × 600), `--capture`, `--overhead` and the five-client `--basin-check`. In the runway encounter the first network confirmation arrived 24 ticks after firing. All five clients agreed on the destruction seed and outcome. Kestrel crossed the 180.6 m summit at 253.9 m. Those figures describe these specific replays.

Run the following from the checkout root to record the native loopback game with its stereo mix. The final four seconds show two close views of Titan kills.

```powershell
python games/bittitan/record.py build/windows-release/Release/bittitan.exe .tools/video-0.5.2/ffmpeg.exe artifacts/bittitan-basin/Cinder-Basin.mp4 --basin
```

All 141 selected CTests passed, including particle sampling, animation, Dangerous Cavern, the two-process Bit Titans test and Fabric. The full suite was not run. The tests use offscreen rendering and local network sockets. Human input feel, speaker playback, separate LAN machines and distribution packages remain unverified.

### Prior 0.6.0 verification on 2026-12-14

The canonical x64 Release binary reported BitTitan 0.6.0 and Birch 0.6.8. The five-client loopback check passed, including a shared Titan kill and enemy replacement with a fresh entity handle. A second pair of clients exercised the paced worker and confirmed that movement stopped when input stopped. The offscreen menu replay, Sunspire, Gauntlet and offline mixer checks passed at 1280 × 720 and 800 × 600. The 34 focused CTests passed with local TCP enabled, including the original two-process check and Fabric. Captures are under `artifacts/bittitan-basin/` locally. Separate PCs, human input feel, speaker output, the full suite and packaged distribution remain unverified.

## Prior 0.4.1 build

0.4.1 is a Birch compatibility update, with no changes to the two missions or their rules. Bit Titans still links the shared Birch physics, renderer, audio and preferences. Its authored arenas do not instantiate the voxel liquid solver. Run the executable with `--engine-version` to identify the linked build configuration, independently of `--version`.

The verified Windows Release executable is `build/windows-release/Release/bittitan-birch-0585.exe`. It reports BitTitan 0.4.1 and Birch 0.5.8.5-alpha. The canonical executable was left untouched.

Native `--playtest` evidence is in `artifacts/bittitan-birch-0585/`. All five deployments cleared Sunspire's three sectors. Both Gauntlet laps crossed nine gates; the all-target finish rendered 15/15 at 42.65 seconds. The missed-jump recovery, persistent best time, wall recharges, stock settings, six pilot loadouts and offline audio checks passed. The shared slide now boosted to 12.01 m/s in the replay. This was native offscreen verification, not an interactive desktop playtest.

## Prior 0.4.0 build

The verified 0.4.0 executable in this checkout is `build/windows-release/Release/bittitan-momentum.exe`. The running 0.3.0 playtest holds the normal `bittitan.exe` filename. Launch the 0.4.0 executable with no arguments to deploy in Rivet. Press **Esc** for the two modes.

**Sunspire assault** crosses an intake trench, a rolling mill and a furnace floor. The two shutter openings sit on opposite sides of the works. Four defenders hold each sector. Clear them and cross its marker to advance. Each of the four Titans and the on-foot pilot can finish the assault.

**Pilot's Gauntlet / Kilnworks** is the timed rooftop course under Training. See [Kilnworks](#pilots-gauntlet--kilnworks) for routes and scoring.

The course uses locally authored industrial geometry and graphics. The control mapping and route were checked against EA's manual and a published Gauntlet walkthrough. The supplied Respawn video could not be played during this revision, so exact geometry and timing against the recording are unverified. [EA PC manual](https://eaassets-a.akamaihd.net/eahelp/manuals/titanfall-2-pc-ww.pdf#page=2) · [Prima course walkthrough](https://primagames.com/eguides/titanfall-2-eguide/single-player-campaign/the-pilots-gauntlet/prologue) · [Requested recording](https://www.youtube.com/watch?v=5KJmHAxhPNA)

## Prior 0.4.0 controls

| Input | Action |
| --- | --- |
| Mouse / left mouse | Aim / fire the selected weapon |
| WASD / Shift | Walk / sprint |
| Q / E / F | Use walker abilities. Kestrel has Q for a missile and E for a flare |
| C in a Titan | Lurch in the movement direction or trigger a sonic boom in flight |
| V | Switch between cockpit and chase views on Dart and Goliath during manual flight |
| Tab | Pause and open deployment, or resume |
| 1–5 in deployment | Start the mission as Wisp, Rivet, Bastion, Kestrel or the pilot |
| 1–5 as the pilot | Equip AR, SMG, Sniper, LMG or Rail DMR |
| 6 as the pilot | Equip the separate Rocket Launcher |
| Right mouse / Space as the pilot | Focus the sight / jump. Press Space again in open air for one extra jump |
| Space in Wisp / Rivet / Bastion | Tap to jump or hold to burn jets for up to one second |
| G in the Gauntlet | Retry from the staging bay |
| W or Space in Kestrel | Begin the takeoff roll |
| A/D, W/S in flight | Bank to turn, increase or decrease forward speed |
| Space / Left Ctrl in flight | Climb / descend. Release to hold altitude. Hold Ctrl for touchdown over the deck |
| R / X on foot | Attach or release grapple / reload |
| R | Reload in a vehicle, or restart after the result |
| Esc | Pause during play, back out of settings or deployment, or resume from pause |
| C or Left Ctrl on foot | Toggle crouch while standing or walking. Slide while sprinting. Press Space during the slide to jump |
| Forward alongside a wall while airborne | Run along the wall. The camera leans away from the wall and a turquoise bracket marks the contact side. Press Space to kick away. Holding a wall run on a fresh surface for three ticks restores one air jump. Kicking preserves that jump |
| Pause menu | Resume current run, Settings, Sunspire assault, Pilot’s Gauntlet, Multiplayer, Quit Bit Titans |

## Deployments

| Slot | Deployment | Armor | Main weapon | Q / E / F |
| --- | --- | ---: | --- | --- |
| 1 | Wisp, light walker | 860 | Pin carbine | Fork arc chains to another defender, Glass fan fires a spread, Leech lance restores armor on a hit |
| 2 | Rivet, medium walker | 1220 | Rivet driver | Fuse rocket, Arc snare temporarily immobilizes defenders, Repulsor pushes nearby defenders |
| 3 | Bastion, heavy walker | 1740 | Slag cannon | Splinter bank, Cinder torpedo, Fault hammer radial blast |
| 4 | Kestrel, fixed-wing aircraft | 980 | Sunbolt gun | Missile, defensive flare |
| 5 | Pilot, first person | 90 | AR by default | Five primary slots plus the Rocket Launcher secondary |

Wisp, Rivet and Bastion stand 6.65, 7.55 and 8.45 game metres tall, against the pilot's 1.72. The legs turn into strafes independently of aim. Steps quicken with travel speed and each planted foot stays in world space while its partner swings. Bastion uses diagonal pairs. Kestrel uses Birch's flight frame and movement proposal. Bit Titans owns its cruise height, wingtip sweeps, runway contacts and encounter boundaries.

| Pilot slot | Weapon | Rounds | Behavior |
| --- | --- | ---: | --- |
| 1 | AR | 28 | Balanced cadence, vented rail and red dot |
| 2 | SMG | 38 | Fastest cycling and quickest equip, compact wire stock |
| 3 | Sniper | 4 | Strongest single primary hit, longest interval and deepest focus |
| 4 | LMG | 72 | Sustained fire, side box and visible feed, slowest reload |
| 5 | Rail DMR | 12 | Semi-auto railgun. Deals 60 damage through 100 m, then 33.4. The rails light up over 300 ms. Click up to five ticks early to queue one follow-up shot. |
| 6 | Rocket Launcher | 1 | Visible rocket travel, splash impact and single-round reload |

Each slot retains its magazine when stowed. Switching interrupts an unfinished reload. The pilot's stow, draw, magazine and support-hand motion share the simulation's weapon timers.

Infantry fire short bursts. Lancers telegraph charged volleys and make a powered sidestep during recovery. Bulwarks launch an explosive charge, then deploy two luminous shutters that absorb part of incoming damage. The defenders evaluate cover and firing positions against mission collision, follow navigable legs around obstructions, and check visibility again at release.

The pilot base speed is 6.85 m/s. Sprint and wall kicks carry momentum through a jump. Ground contact recharges the air jump. In the Gauntlet, an established wall run also recharges it. Releasing forward, reaching the wall edge or kicking lets the pilot carry speed into the next transfer. Shots have an aim impulse layered over mouse input that decays during recovery. Sniper has its own synthesized crack, low body and short reflected tail. The six pilot weapons retain their earlier damage and cadence.

The Sunbolt gun fires five times per second with reduced aim kick and long, glowing gold trails. All gun rounds check for impacts along the path of the visible tip. Rockets and hostile rounds keep their physical projectile travel.

The pilot gloves, arm segments and grip lugs share each visible item's transform through aiming, kick, switching and reload. The scope uses a separate foreground projection during deep zoom. World aim stays aligned with the camera.

Bit Titans uses Dangerous Cavern's stock action bar, armor icon, value bars, neutral cards, menu controls and readout style. The Windows development build picks up the same local Berkeley Mono font when available and uses the stock fallback elsewhere. The deployment and race summaries use game-owned layouts.

Six original opaque tiles use Birch's mipmapped voxel array for concrete, painted and bare steel, deck tread and the two accent finishes. Pour joints, drain slots, rivet marks and scuffs are cuts in the surface mesh. During a wall bank Birch's fixed-up camera requires rotating dynamic geometry, which retains the larger modeled details and uses vertex colors for its fine surface finish.

## Prior solo build and recording workflow

Build the opt-in target from the checkout root. Keep the adjacent `bittitan-foundry-assets` directory with the executable.

```powershell
py -3 scripts/build.py --scope bt
& build/windows-release/Release/bittitan.exe --version
& build/windows-release/Release/bittitan.exe --engine-version
& build/windows-release/Release/bittitan.exe --check
& build/windows-release/Release/bittitan.exe --playtest artifacts/bittitan-momentum/play
& build/windows-release/Release/bittitan.exe --playtest-small artifacts/bittitan-momentum/small
& build/windows-release/Release/bittitan.exe --capture artifacts/bittitan-momentum/stills
& build/windows-release/Release/bittitan.exe --sweep artifacts/bittitan-momentum/sweep
python games/bittitan/record.py build/windows-release/Release/bittitan.exe .tools/video-0.5.2/ffmpeg.exe artifacts/bittitan-momentum/Pilots-Gauntlet.mp4 --gauntlet
```

Normal play uses the executable with no arguments. Capture uses the same game simulation and drawing code at fixed ticks, an offscreen Vulkan renderer and the native stereo mix. The recording script encodes at 30 fps and removes its intermediate frames. All replay movement, attacks, releases, health changes and sector advances go through regular game inputs and rules.

## Windows Release evidence for 0.4.0

The native Release candidate completed both modes on Windows x64. Evidence is in `artifacts/bittitan-momentum/`. Use the candidate filename for the commands above while the canonical name still points to 0.3.0.

- The course start-to-finish separation measured 98 m in 0.3.0 and 294 m in 0.4.0. The all-target SDL run travelled 321.66 m horizontally through nine gates in 42.57 seconds, including both shear walls, the slide tunnel, the shaft double jump, the flume jump and the raised finish. The recovery run missed the flume jump and climbed back before its next beam. Its raw 34.22 seconds became 64.22 with 15 missed plates. Retry cleared the run and a slower submission retained the saved best after reopening the test database.
- A single jump retained its 10.29 m/s launch and 1.91 m apex at tick 22. Descent fell from 22 to 15 ticks. The two-jump descent fell from 30 to 21 ticks. Passive exits increased from 0 to 2.75 m/s outward on both walls. Kick separation speed increased from 5.00–5.16 to 6.45 m/s. The course replay now presses the shaft boost 23 ticks after takeoff and uses the recharged boost between the shear walls.
- Both walls passed separate SDL tests for spending a boost, sustaining contact, kicking, spending the restored boost and rejecting another press. Releasing a one-tick contact and immediately moving back toward it did not restore a charge. All five deployments also finished Sunspire.
- Both modes produced native frames of the six pilot items during stow, draw, idle, aim transition, full aim, first firing impulse, measured shoulder-kick peak and two reload poses. The 1280 × 720 run loaded local Berkeley Mono. The 800 × 600 run used the stock fallback. Keyboard focus, settings, deployment, Esc and preservation of the current run passed. The visible gloves follow the items in the sampled poses. Item geometry and the edge of the screen obscure parts of the rear glove in some first-person views.
- Identical-camera tile comparisons changed 422,449 close-view and 175,876 normal-view pixels in Sunspire and 671,115 and 375,871 in the Gauntlet by at least 4/255. A real rocket impact illuminated 25,659 surface pixels by at least 12/255. Reversing terrain draw order through 568 pairs of moving player-camera frames at 768 × 432 changed at most four pixels per frame by 16/255, with zero near-plane contacts. This included 128 banked Gauntlet frames. The `camera-sweeps.jpg` and `tiles.jpg` sheets show the captures.
- All 60 selected Birch CTests passed. The Gauntlet MP4 decodes all 1,388 frames at 960 × 540, 30 fps with 48 kHz stereo. Its SDL run uses eased turns and hit every target in 44.38 seconds. These checks ran offscreen. Desktop input feel, live speaker output, and text sizing outside the two sampled resolutions require an interactive playtest.

## Prior Windows Release evidence for 0.3.0

- The canonical `bittitan.exe --playtest` passed. From the normal staging spawn, the SDL replay transferred left to right, kicked, crossed the tunnel while sliding, spent its air jump over the open gap and landed on the finish deck. The all-target run took 941 simulation ticks, or 15.68 seconds. The zero-hit run took 650 ticks, or 10.83 seconds raw and 40.83 adjusted. Retry cleared the clock and targets. The record survived a database close and reopen and a slower submission.
- The three walkers, Kestrel and the pilot each defeated all 12 defenders and crossed the new route. Rivet took 2,458 ticks, Wisp 2,148, Bastion 2,739, the pilot 1,943 and Kestrel 1,483. A separate defeat replay observed 66 unobstructed enemy releases, attacks after repositioning and actual player damage.
- With the same flat sprint run-up, the previous pilot motor profile travelled 6.44 m. The new single jump covered 7.86 m and the double jump 14.29 m. A third press failed in midair. Wisp, Rivet and Bastion took 6, 9 and 12 ticks to launch and covered 6.16, 4.30 and 3.15 m respectively.
- Before the Rail DMR change, first-frame and burst renders exercised ordinary attacks in both modes. Consecutive rounds retained positive gaps. At identical effects gain and shot strength, the native stereo mix peaked at −11.35 dBFS for Sniper and −11.49 dBFS for DMR. From 160 to 320 ms their left-channel RMS levels were −31.89 and −52.07 dBFS. The measured camera impulse was 0.098 and 0.043 radians respectively. Both settled below 0.001 radians within 45 ticks.
- Vulkan rendered the comparison views at 1280 × 720, 4× MSAA. The moving explosion light raised 25,512 surface pixels by at least 12/255, peaking at 146/255. Reversing static triangle order over 288 paired player-camera frames produced 120 differing pixel comparisons in total. The worst frame had four. There were zero near-plane contacts.
- The clean Gauntlet MP4 contains 612 frames at 960 × 540 and 30 fps with native 48 kHz stereo audio. Its separate SDL run limited mouse-turn speed and hit all 15 targets in 18.22 seconds. The capture includes the approach to the start and the result. The rebuilt Sunspire capture contains 1,068 frames over 35.60 seconds, including pilot, Rivet and Kestrel gameplay. Both MP4s decoded end to end. The previous Sunspire MP4 and the exact prior 0.2.1 executable were preserved.
- All 59 selected Birch tests passed. The run covered relevant settings, preferences, animation, audio, lighting and player UI cases. The full repository and Cavern suites were outside this run. The checks used an offscreen Windows Vulkan renderer and the native mixer. Live speaker output and hands-on control feel remain for desktop playtesting.

## Prior 0.2.1 verification

The paired blue loading walls on Saffron Quay provide a run on either side. Jump while moving forward beside a sustained vertical surface. Wall runs accelerate toward 16 m/s and preserve faster entries from a grapple or slide. The camera leans away from the wall as you drift down. Releasing forward, losing contact, kicking away or reaching 86 ticks ends the run. You keep your speed in the air and can transfer to a different wall. The pilot uses Birch’s first-person slide with a 1.02 m collision shape. A clean sprint entry briefly adds 12% speed, and Space carries the remaining momentum into a jump. The engine checks standing clearance before rising. Bit Titans still owns its wall-run and jump tuning.

Escape opens pause, returns to pause from deployment or settings, and resumes from pause. Within a setting it cancels the editor first. Resume keeps the current position, health, ammunition, enemies and encounter. Only the deployment choices start a new run. Quit is a separate pause-menu action.

Bit Titans uses Birch's WorldPreferences store, menu layout, choice editor, audio levels and live renderer settings. Settings include resolution, windowed or borderless on the current monitor, frame cap, draw distance, FOV, haze, day/night, AA, vertical-look inversion, master/effects/shore gain, stereo/mono and optional FPS, coordinate and mission-time readouts. Normal launches keep preferences in a Bit Titans-specific SQLite database under SDL's per-user preferences directory. The borderless toggle applies to the current session. The whole mission is resident, so streamed terrain quality and worker counts have no work to control. Birch world trace markers and calendar simulation belong to the world host.

The Windows Release target linked to `build/windows-release/Release/bittitan.exe`. Its executable code section matched the 0.2.1 candidate used for the native checks. The prior passing 0.2.0 executable and MP4 retained their original hashes.

- `--playtest DIRECTORY` exercised the SDL event path. The pilot entered a slide at 10.73 m/s, travelled 2.15 m and jumped at 9.21 m/s planar speed. The left wall replay kicked off after 14 contact ticks. The right wall replay released after 56. Both camera-bank signs passed.
- The pause replay opened settings, applied a stock frame cap and FOV, visited deployment, returned with Escape, held 40 paused updates, checked mission and actor state and resumed exactly one tick later. The explicit Quit action ended the test. Real desktop fullscreen switching, the live speaker mix and manual play feel were left for the PC playtest.
- `--sweep DIRECTORY` rendered 144 consecutive pilot views and 144 shoulder-camera views in the aqueduct. Each pose was rendered twice with reversed static triangle submission order. Originally 1,047,986 pixel comparisons differed by 16 or more on a color channel, with 24,486 in the worst frame. The repaired surface mesh removes buried and overlapping coplanar box faces and insets paving layers into their substrate. The final sweep counted 416 differing comparisons, at most 11 per frame and zero near-plane contacts.
- All five deployments cleared the mission in native replay. All 57 selected existing Birch tests passed, including stock menu and preference tests. The full repository and Cavern suites were outside this run.

## Prior 0.2.0 verification

During the 0.2.0 iteration, Windows temporarily locked the canonical filename. The final x64 Release objects linked as `build/windows-release/Release/bittitan-verification.exe` in the same folder and passed the following checks through their normal application entry point. This executable also supports interactive play with no arguments. The later 0.2.1 executable superseded that verification build.

- `--check` completed all three encounters and the victory restart on every deployment. Wisp took 2,115 simulation ticks, Rivet 2,646, Bastion 3,247, Kestrel 1,495 and the pilot 1,948. Each run defeated 12 defenders. An idle pilot took hostile damage, lost at tick 808 and restarted.
- The opening encounter produced 42 unobstructed releases observed in flight. A defender initially behind cover moved to a visible firing position. The checks observed Titan windup, volley, recovery, repositioning and Bulwark shielding in the mission.
- Walker replays checked grounded motion, relative speed, planted contacts, both camera reticles against actual targets and all nine ability triggers. Kestrel tested takeoff, forward translation, banking, landing, cockpit and closed-sector boundaries. The gate test sampled 247.3 metres of flight and a peak of 19.98 metres above the spawn deck.
- SDL key and mouse events passed through the interactive input handler for every pilot slot. Each case equipped, focused, fired, reloaded and verified its own magazine. The aircraft replay also exercised powered takeoff, D banking and V through that handler.
- The GPU capture used Vulkan at 1280 × 720 with 4× MSAA. The static scene contained 19,476 triangles. With actors and particles excluded, switching on a live rocket's single Birch moving point light brightened 26,186 surface pixels by at least 12/255. Peak gain was 92/255.
- All 35 selected existing Birch CTests passed, covering physics, hit queries, lighting, lab animation, aircraft, audio, UI and both Fabric checks. The Cavern and full repository suites were outside this run.
- The delivered MP4 decoded end to end as 1,068 frames, 960 × 540, 30 fps, 35.60 seconds, with 48 kHz stereo AAC. It includes the quay, aqueduct and relay in ground, pilot and fixed-wing gameplay. Human keyboard/mouse feel and live speaker output require an interactive playtest.

The local HUD uses Birch text, rectangles, value bars and hit markers. A future generic magazine readout could accept current rounds, capacity and normalized reload progress, with Bit Titans retaining input, timing, colors and slot names. All changes for this revision live in Bit Titans. Its version is independent of Birch.
