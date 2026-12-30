# Bit Titans UI guide

One reward card sits to the right of the reticle. New awards within three seconds
add to the bright yellow point total and replay its bounce. Eligible official
matches show base player XP in white beside the total. Account milestones
settle separately. Display the latest six contributions in order, filling three
rows down the left column before starting the right column. Older awards still
count toward the totals.
Legacy co-op snapshots only carry three point values.

One yellow line above the breakdown updates from **Double Kill** to **Triple Kill**,
then **Multi Kill x4**, **Multi Kill x5** and so on. Each kill within three
seconds of the last continues the streak. Markers add no bonus points. Captures do not extend
the chain. A Titan and its pilot destroyed together pay both rewards but count
once toward the streak. Keep the breakdown upright, fixed-width and still.

Confirmed infantry headshots use a short crack and a yellow hitmarker that
snaps inward. A kill on that tick adds a brief punch to the score bounce and
flashes any earned XP yellow. The feedback adds no points or XP.

**Use Settings as the default for menus.** Put choices in a left column and
show the current choice on the right. Use Pilot loadout when the player needs
to inspect something before acting. Most menus use a dark sheet over the
game. Map selection uses the whole screen.

Keep the opening [Bit Titans title screen](start_menu.hpp) and its full
scene. The two-column layout starts when the player opens a menu from
that screen or pauses a session.

Play arranges categories in horizontal rows beneath the fixed navigation.
Keep the title, category headings and first tiles on a shared left margin
as the wheel turns. Blur the backdrop most on the left and fade to a
sharp image on the right. Draw all menu content after that filter.
Vertical scrolling rotates whole rows through the center, wrapping at
either end. Horizontal scrolling selects a mode within the centered row.
Hover changes the highlight and full-screen map preview without shifting
the list under the pointer. Only a click or confirmation opens a mode.
Use the same animated rectangles for drawing and hit testing. Keep gaps
inactive and restore the selection when leaving a submenu.
Use rounded black cards with charcoal selection and a white focus mark
on Play and the queue. Keep color in the map artwork.

On Play, the Discord symbol sits beside **Sign in with Discord**. After
sign-in the same button shows the symbol, a circular Discord picture and
the pilot name. The pilot's initial fills in while the picture loads or if
it's unavailable. Select the button to open Level and see the full name and XP.

Multiplayer opens with **Olympus Assault** selected on the left and the Olympus
backdrop visible. Confirm to join its dedicated room. Move right to **Domination**
to open the queue with one toggle per map in the public rotation.
Keep at least one map selected.
Until the service can honor a subset, require an explicit return to all
maps before joining.
Check availability and capacity before sending a guest to Discord. Remember
the selected room while signing in. Restore returning pilots directly.
Only a new pilot needs a name after Discord verification. Keep a rejected
draft editable. Cancel returns to the previous selection.

Roam launches offline on a flat field. Preserve the pilot movement controls,
pause and exit confirmation. Private hosting, invite handling and Play vs AI
are absent from the release menu.

Level offers pilot renaming and sign-out, or sign-in for a guest. Keep
renaming a pilot separate from renaming a class. Present guest imports and
class conflicts only when the player opens Classes or Level. A background
restore must never take over a menu or interrupt play.

In Classes, scroll
through five saved kits or hover over the list to preview equipment.
Select an item to open its section in Edit class. The Hero tile opens all
six abilities and their cooldowns. Attachment slots stay inactive. In a
match, Hero is the fifth equipment choice above Back. The bottom panel shows
the selected item's stats. For primary weapons and sidearms, move the
pointer across the damage graph to inspect a range. The dashed line
compares the draft primary weapon with the one saved in that class.
Saving on the title screen never readies a match seat. In a match use C,
the top controller face button or the class name to reopen the list.

### Pilot ability controls

Use Q or D-pad Down on foot. The range distinguishes a tap from a 300 ms
hold for weapon 4. Keep Goliath target cycling and vehicle controls intact.
Pair the yellow grapple hook and charge count with the selected hero's icon
and horizontal bar below. Leave the jump kit and weapon rack unobstructed.
The range pause menu cycles temporary heroes without editing a saved class.

## Two reference screens

### Settings · choose a category, then change a value

![Settings in the Windows client. Display is selected and its four controls are visible.](../../docs/images/bittitan-ui/settings.png)

The muted title identifies the whole menu. The brighter heading names the
open page. A short pale line and a grey fill mark Display. The thin vertical
rule separates navigation from controls. The background stays recognizable
through the dim layer around the sheet.

### Pilot loadout · inspect a choice, then commit

![Pilot loadout with the selected rifle, damage graph and ready action.](../../docs/images/bittitan-ui/loadout.png)

The left column keeps the equipped items visible. The right column gives the
weapon room, aligns values to the right and puts the action at the lower
right. Use this arrangement for equipment comparisons.

## Choose the content

| Screen | Left column | Right column |
| --- | --- | --- |
| Domination queue | Map filters and Back | Server status, selected count and queue action |
| Pause | Actions available in this session | Current map or activity, session state and the consequence of the focused action |
| Settings and bindings | Categories | Controls, current values, conflicts and reset actions |
| Level | Rename pilot, Sign out and Back | Pilot name, player level, lifetime XP and progress |
| Classes | Five presets, Rename and Back | Kit summary and weapon levels |
| Loadout | Equipment slots and equipped items | Item preview, comparisons and when changes take effect |

Keep the menu stable while focus moves. Leave space when a page only needs
two rows. Avoid shrinking the whole sheet to a narrow list, repeating a
heading in every row, or filling the preview area with decorative cards.

## Layout and type

All dimensions below are logical units before scaling. These are the
[Settings measurements](../../app/pause_pages.hpp). Use a single scale for
the sheet and let either available width or height limit it.

| Element | Settings reference |
| --- | --- |
| Sheet | 678 wide, 464 high at seven rows. Left column 202, body 476. Maximum scale 1.2. |
| Surface | One `menu_sheet` in popup mode. Radius 12, inset border 1, soft offset shadow. |
| Divider | One unit wide, inset 16 at the top and bottom. |
| Headings | Left inset 22, size 2.45. Right inset 22, size 2.7. First horizontal rule at 58. |
| Navigation | First row at 66. Step 52, height 48, horizontal inset 12. Label inset 23, size 1.64. |
| Current item | Radius 6, pale line 2 wide inset 8 vertically. A dimmer fill keeps the page identifiable when focus moves right. |
| Body | Inset 16 for rules, 22–27 for text. Label size 1.84, value 1.65, secondary text about 1.35. |
| Footer | Settings reserves the bottom 34 for feedback. With a primary action, put the rule at 388 and the 162 × 40 button at (292, 404) in the body. |

Use the built-in Atkinson Hyperlegible Next atlas for menus.
`TextStyle::modern` and the older name `nunito` select the same style.
Sizes are `DrawList::text` scales. Measure with `text_width` in the active
style, including with the optional local digit font. Use sentence case for
actions and keep the spelling of maps, modes and weapons consistent.

## Colour and focus

Use the [shared menu colours and controls](../../app/world_menu.hpp). The
values below are normalized channels before compositing.

| Role | Value | Use |
| --- | --- | --- |
| Primary | `menuText` · 0.95 / 0.96 / 0.99 | Page titles, labels, focused choices |
| Secondary | `menuMuted` · 0.72 / 0.75 / 0.80 | Navigation title, keys and supporting text |
| Accent | `menuAccent` · 0.79 / 0.87 / 0.99 | Current page line and values |
| Focus | Neutral 0.56 at 38% opacity | Row under pointer or keyboard focus |
| Selected page | Neutral 0.48 at 18% opacity | Page still open while another control has focus |
| Rule | Neutral 0.78 at 15% opacity | Column divider and section boundaries |

Use thin rules between related values. Give editable fields a subtle outline.
Use a light fill with dark text for a primary button, as in loadout. Reserve
team colours for teams and amber for existing match or comparison signals.
Pair colour changes with text, shape or position. Keep the gameplay HUD
clear of extra labels and menu instructions.

## Interaction

- **Browse.** Pointer movement and arrow keys move focus. Preview the
  focused choice without starting a session or committing a change.
  Tab advances and Shift+Tab reverses where rows use sequential navigation.
- **Select.** Click the visible target or press Enter. Where the right
  column contains controls, Left and Right move between columns. Keep the
  active category marked while editing a value.
- **Return.** Esc cancels an edit before leaving the page. Back returns to
  the previous screen with its original focus. A paused solo run stays
  frozen. In multiplayer make it clear that the match continues.
- **Leave.** Ask before ending a run or disconnecting, including during
  countdowns, results and map rotation. Start on Stay. Esc or B dismisses
  the question and preserves focus.
  Keep sign-in and initial loading cancellable in one step.
- **Controller.** Use the existing D-pad, south-button confirm and
  east-button cancel translations. Show the active input's prompts.
- **Pointer.** Convert window coordinates to drawable pixels once. Draw
  and hit-test from the same rectangles. Gaps and margins are inert.
- **Feedback.** Keep errors with the affected control. A server check,
  capacity limit, version mismatch or pending edit should be explicit.
  Preserve the draft and make cancellation easy.

## Applied examples

### Queue for Domination

Use the [public rotation](domination.hpp) for the displayed map order.
Pair each map with its [in-game capture](round_view.hpp). Keep the toggle
inside the same hit target as the preview. The gap between previews is
inactive. The primary button offers to select all maps when any are excluded.
Show the selected room's status and keep an unavailable room from starting sign-in.

### In a match

![Domination menu open in a live Fissure match with team scores and the current deployment.](../../docs/images/bittitan-ui/match-pause.png)

Keep Resume first and Quit last. Show the current map, scores and deployment
while the player browses. Mark their team in text. Esc resumes play from this screen.

## Implementation notes

Use [MenuSheet](menu_sheet.hpp) for a new Bit Titans page. It takes the
Settings size and scale from `PausePages::layout`. A longer left column
reduces its row spacing to keep both headings and the footer in place.
Use the same layout for pointer tests. Keep saved action IDs independent
of display order when grouping key bindings.

The [renderer](../../engine/include/birch/render.hpp) owns uploaded images.
The menu submits one-based slots and drawable rectangles in `DrawList::images`
each frame. Inset images draw above UI geometry. Leave fallback text under
the image for missing artwork and keep controls outside its bounds. An empty
image list leaves existing draws unchanged. `clear_geometry()` clears these
commands. The `render` test checks both images, invalid rectangles and the gap.

## Check a change

Run the native menu replays from the checkout root after rebuilding the
Windows client.

```powershell
& build/windows-release/Release/bittitan.exe --menu-check-small artifacts/ui-small
& build/windows-release/Release/bittitan.exe --menu-check artifacts/ui-standard
& build/windows-release/Release/bittitan.exe --playtest artifacts/ui-controls
& build/windows-release/Release/bittitan.exe --domination-controls-check artifacts/ui-lobby
& build/windows-release/Release/bittitan.exe --fissure-views artifacts/ui-match
```

Review both 800 × 550 and 1280 × 720. Check a long label, a narrow gap,
cancel and return, the longest feedback message and the brightest map.
Confirm the selected action reaches the requested session. Record physical
controller testing separately from replayed button translations.

Settings and loadout come from the native 1280 × 720 replay.
The match example comes from a 1920 × 1080 local host and client run. See
[Settings drawing](../../app/world_menu.hpp), [Pilot loadout](loadout.cpp)
and [menu input](pause.hpp) when updating this guide.
