# Birch 0.5.8.3: equipment and secondary actions

Birch now validates equipped item handles by slot, ownership, generation and
the item's declared slot mask. Selecting a hotbar item still equips the main
hand. Other slots can be equipped separately; an item instance cannot occupy
two slots. The item-use request identifies the slot, so a game can route a
second-hand action through the same fixed-tick item and event system as the
primary action. Destroyed items cannot leave a usable equipment reference.
Equipment is session state; this update does not add inventory persistence.

An item can declare separate aim requirements, windup and cast labels for its
secondary action. Existing items keep their original behavior unless a game
opts in. The reusable Ability Badge shows the key below an icon, with details
only on hover. It reads UI data and does not dispatch actions or consume a
hotbar slot.

Dangerous Cavern 0.0.3 uses these APIs for the shield, wand light, and longer
sword swing. Class grants, crit tuning, light color and shield behavior are
Cavern rules. Dangerous Cavern 0.0.4 adds world content using the same engine.

The shared demo status strip (world title, version, FPS, coordinates and clock)
uses Berkeley Mono when the developer's local licensed face is installed.
All UI digits use the same font there; other UI text keeps its existing face.
Windows development builds read the original local TTF. On other native
development hosts, `scripts/generate_ui_font.py --private PATH_TO_TTF`
rasterizes the supplied face into an ignored local build artifact.
Packaged builds do not bundle or load the personal font and keep the bundled
fallback. The minimap shows terrain and markers without labels; Map and Bag
buttons size to their icons, labels and padding.

World Settings independently remembers Show FPS, Show Coordinates, and Show
Game Time. Hiding the clock does not affect the day/night cycle or events.

Abilities may declare a cost against a named, entity-owned integer pool.
The fixed-tick commit checks the actor's grant, cooldown and available points
before spending and emitting the event. Disabled actions spend nothing.
Cavern starts Mana (blue), Stamina (yellow), and Focus (green) at 100 for
their respective classes. Flux Ward costs 35 Mana; Keen Strike and Flaming
Arrow cost 30 of their pool. Cavern restores one point per simulation second
while alive. Pools are session state, not part of the XP save.
