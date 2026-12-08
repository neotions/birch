# Birch 0.5.6 Alpha: Gameplay HUD readability

## UX evidence and decision

In the 1280 by 800 native Lab capture, looking at the shovel put the two-line
interaction in an 82-pixel-wide card. The binding and action sat on the
smallest line. The card already used Birch's proportional UI typeface;
changing the font alone would not improve the hierarchy. The Bag also gave
the current value, limit, duration and control hint similar visual weight.
This is one player's reported friction, reproduced locally; it is not a
claim about its frequency for all players.

- [Xbox Accessibility Guideline 101](https://learn.microsoft.com/en-us/gaming/accessibility/xbox-accessibility-guidelines/101)
  includes in-world prompts and meters in text sizing and recommends an 18 px
  text body at 1080p for PC. Measure the rendered letters, not just a layout token.
- [Xbox Accessibility Guideline 102](https://learn.microsoft.com/en-us/gaming/accessibility/xbox-accessibility-guidelines/102)
  is the contrast reference. Use a predictable dark backing over both snow and
  cave lighting; color alone does not convey a blocked pickup or depleted resource.
- [Godot theme type variations](https://docs.godotengine.org/en/stable/tutorials/ui/gui_theme_type_variations.html)
  show how a shared control can inherit a style and have purposeful overrides.
  Birch exposes small style structs rather than mirroring a full theme editor.

The engine provides ActionPrompt, ValueStyle and the numeric UI mechanics;
the game supplies the action, display name, binding, colors and role treatment.
The native demo's proportional face is retained for gameplay. Berkeley Mono
is optional for the diagnostics surface; no new font or license is required.
The pickup has a primary action with a target label, only when there is a
valid focus result. Keyboard and gamepad share the same interaction.
A blocked pickup displays its reason instead of an active keycap.
Health, resources, damage and slot keys have clearer text hierarchy.
Bar interactions, cast timing, animation and wand effects are unchanged.
