# Dangerous Cavern 0.4.6 running list

Started December 12, 2026 against [0.4.5.1](DANGEROUS_CAVERN_0_4_5_1.md). This is the original feedback list. See the [0.4.6 release notes](DANGEROUS_CAVERN_0_4_6_RELEASE.md) for the implemented skills, verification and remaining playtests.

## 1. Fix the held wand

![The purple shaft appears over the front of the collar beneath the glowing crystal](images/cavern-wand-collar-before.png)

- [ ] Keep the purple shaft tucked **under** the wide collar. The collar should read as one continuous band with the crystal seated on top. Preserve the wand's silhouette, colors, glow and casting motion.
- [ ] Check the ordinary Wand and Ice Wand at rest, during charge, at release and while lowering the hand. Compare a charged frame against the screenshot. Check solo and multiplayer at normal and wide fields of view.

The [held model](../app/dangerous_item_visual.hpp) overlaps the shaft and collar by 0.026 m. The foreground projects faces onto a flat layer and sorts them by center depth. A long shaft face can paint over the nearer collar. Start with the joins and draw order in the held model. Keep damage, wandlight and spell timing unchanged.

## 2. Skilling

- [ ] Pick three starter skills. Candidates for discussion are **Fishing** at the river bend, **Woodcutting** around the forester's cabin and **Mining** at the flooded prospect. The selection is open.
- [ ] For each skill, decide what the player does, what they take home and what the next level lets them do. Work out how the rewards fit the bag, shop and chest-only coin economy.
- [ ] Decide how skill XP and shared gathering spots work in solo and co-op. Keep the new combat XP curve separate from this decision.

## 3. In-engine cutscenes

- [ ] **Hollow Hart.** Open low over the Tarn, follow the hoof ripples and lift the camera until the antlers emerge. Use the actual arena, water, lighting and actors. Give control back before the first attack warning.
- [ ] **Second story moment.** Choose one more scene. The timber falling into place in the Sunken Cathedral is a candidate.
- [ ] **New character opening.** Consider a short introduction to Birch Brook. Decide when it plays and how returning players skip it.
- [ ] **Birch API.** Support timed camera tracks, cuts, skipping, interruption and reliable restoration of the player's camera and controls. Test skipping mid-shot and leaving the world during playback.
- [ ] **Dangerous Cavern.** Own the shots, triggers and encounter rules. Decide how a co-op group starts and skips the Hart scene without exposing a player to an attack while their camera is occupied.

These carry forward the [0.4.5 workshop notes](DANGEROUS_CAVERN_0_4_5.md#workshop-backlog).

## 4. Bring Pixel and Echo to Birch Brook

- [ ] Bring over [Peaceful Realm's two black cats](RELEASE_0_3_1.md). **Pixel** has green eyes and takes longer naps. **Echo** has orange eyes and walks a little farther. Keep their original voxel models and show each cat's name when the player aims at them.
- [ ] Try placing them on opposite sides of the path outside the starting house, echoing their spots at the Cove. Give them room to wander and rest without blocking the doorway. Check that both cats are visible to players arriving together in co-op.

## 5. Interaction prompts, Controls and keybindings

![The Prospector's chest says Search without showing which key to press](images/cavern-chest-prompt-before.png)

- [ ] **Show the key beside the action.** Reuse Birch's [ActionPrompt](../engine/include/birch/ui_components.hpp) from pickups. Keep **Prospector's chest** as the title and show **[F] Search** below it, with F drawn as a distinct keycap. Show the current binding or the controller button when playing on a gamepad.
- [ ] **Add Controls to the pause menu.** Let players look up movement, combat, interaction, hotbar and menu controls at a glance. Show each action's current binding and make it clear which bindings can be changed.
- [ ] **Let players rebind keys.** Select an action, press a new key, and flag conflicts before replacing an existing binding. Support cancel, restore defaults and saving changes across restarts.
- [ ] **Birch API.** Let games register actions and defaults, query presses and held input, change bindings and request the current display label. Dangerous Cavern supplies the actions and wording. Gameplay, the Controls screen and HUD prompts should all read the same bindings.
- [ ] **Playtest in solo and co-op.** Rebind Interact from F to an unused key. Check that the chest prompt updates immediately, only the new key searches, and the choice survives a restart. Confirm a teammate can keep F and that switching to a controller shows the correct button.

## Other open feedback

- [ ] **Keen Strike glow.** The blade already changes color while armed. Finish the [requested glow](DANGEROUS_CAVERN_0_4_3.md#remaining-ideas) on the Sword and Longsword so the next-hit bonus is as legible as the wand's glow. Keep it through a miss and clear it on a damaging hit or expiry.
- [ ] **Playtest the slower leveling curve.** Record level, time and deaths at the Cathedral, Tarn and Hart on a fresh character. Compare a direct run with one that includes Old Knock. Check the [remaining co-op and darkness questions](DANGEROUS_CAVERN_0_4_3.md#open-checks-from-042) with friends.

**Parked for later.** The class workshop and E abilities, portal crossing and generated dungeons remain separate decisions. The wand damage increase is still on hold.
