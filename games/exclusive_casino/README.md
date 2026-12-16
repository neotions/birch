# Exclusive Casino

Welcome to floor 88. Membership is exclusive to anyone with a pulse.

This standalone Windows demo uses Birch's native renderer, character motor, collision
world and audio mixer. It builds separately from Fabric and Birch Demo. All chips
and rewards are fictional. Each launch starts a new night with 200 chips.

## Build and run

From the repository root after [Birch setup](../../docs/DEVELOPMENT.md), run

```powershell
py -3 scripts/native_env.py -- cmake --preset windows-release
py -3 scripts/native_env.py -- cmake --build --preset windows-release --target exclusive_casino
& '.\build\windows-release\Release\Exclusive Casino.exe'
```

Keep `exclusive-casino-assets` beside the executable. The build copies Birch's
shipped shaders and synthesizes the game cues there. No world packs are needed.

## One night at the club

Walk with **WASD** and look with the **mouse**. Hold **Shift** to run, tap
**Ctrl** while running to slide, and press **Space** to jump.
Approach a machine, table, guest,
bar or velvet rope and press **E** or click. Choose actions with **1 / 2 / 3** or
click their buttons. Change the bet with the **left and right arrows**. **Esc**
leaves a station or opens the pause menu on the floor. **M** toggles sound,
**H** hides the HUD for photos and **F11** toggles fullscreen during play.

On a controller, move and look with the sticks. Hold the left stick button to
run. Use the bottom face button to jump, the right button to slide, the left
button to interact and Start to pause. At a table, the bottom, left and top
buttons select actions 1, 2 and 3. Left and right on the D-pad change bets.

Open **Esc → Settings** for Birch's display, graphics, sound, controls, motion,
HUD and diagnostics pages. The windows always overlook a night skyline. Game
time measures your visit. Walking bob also controls camera sway after drinks.
Open **Controls** to rebind keys. Selecting an assigned key swaps the two
bindings. Preferences and optional F6 frame traces live under
`%APPDATA%\Birch\Exclusive Casino`. The scripted routes use temporary settings.

## Games

* **Severance Slots** returns the stake for a pair, three times the stake for
  two sevens, twelve times for a triple and twenty-four times for three sevens.
* **Blackjack** uses a fresh deck per hand. Hit, stand or double on your first
  two cards. A natural pays 3 to 2. The dealer stands on all 17s. Esc during
  your turn stands and shows the outcome.
* **Roulette** has 37 pockets. Bet red or black for even money, or zero for
  35 to 1. Bets settle before you can leave.
* **Craps** is by the windows behind roulette. Choose Pass Line or Don't Pass.
  Pass wins on a come-out 7 or 11 and loses on 2, 3 or 12. Don't Pass reverses
  that, with a push on 12. Any other number becomes the point. On Pass you
  want that point again before a 7. On Don't Pass you want the 7 first.
  Press **1** to roll again or **2** or **Esc** to auto-roll to settlement.
  The same bet stays in play until it resolves.

Seven other guests circulate, take stools, play their own hands, and react
to the results. The middle of each table stays open for you. Finish one round
at each game and visit the VIP Lounge on the left. The elevator by the entrance
prints a receipt and lets you end the night.

## House privileges

**House Credit** is behind the slots on the right, just before the bar. Borrow
up to 100 chips at a time, with a 500-chip limit and no interest. Use **2**
to repay up to 100 or **3** to pay as much as possible. When out of playable
chips, you can take an advance at the table or call Mom for a bailout.
The HUD shows the balance owed and how many of the four **Casino Goons** are
watching. Every 100 chips adds another fifth of each goon's attention while
they can see you. They stay at their posts. Paying off the debt gets them
to look away. All debt clears at the end of the visit.

**Liquid Assets** serves free cocktails. The first two drinks give +20 and
+45 luck. The third and fourth bring it down to -55 and -90. The magnitude
is the percentage chance to sample two outcomes and keep the better one
(positive) or worse one (negative). At blackjack the comparison is between
the opening hands of two shuffled decks. The selected deck then plays in order.
At craps this applies to each roll. One level fades every two settled bets,
or **2** at the bar lets you rest until sober.

**Lana and Bryce** stand by the windows left of the center aisle. Stare at
Lana for 3.5 seconds to start a fight. Looking away during the warning
cancels it. Face Bryce and use **1** or left click to punch, **2** or right
click for a stamina-powered special. Move clear when he winds up, or leave
the window lounge to end the fight. No chips change hands.

The encounter uses Dangerous Cavern's melee discipline, damage feedback
and training-ground timing with Birch's local collision queries. It needs
no terrain streaming or changes to Dangerous Cavern.

## Checks

```powershell
py -3 scripts/native_env.py -- cmake --build --preset windows-release --target exclusive_casino_tests
py -3 scripts/native_env.py -- ctest --preset windows-release -R exclusive_casino_rules
& '.\build\windows-release\Release\Exclusive Casino.exe' --capture artifacts/casino
& '.\build\windows-release\Release\Exclusive Casino.exe' --playtest artifacts/casino-window
```

The test target checks payouts, settlement, luck, movement, guest interactions,
combat, credit balances and goon sight lines.
Both scripted routes mix audio offline, walk the aisle, reposition at stations,
exercise settings, key and click handlers, check VIP redemption, finish a fight,
borrow and repay chips, and check out. They save
BMP frames to the given directory. Capture uses offscreen Vulkan at 1440 by 900.
Playtest uses a native 1024 by 768 window. Run without arguments for live input
and audio output.
