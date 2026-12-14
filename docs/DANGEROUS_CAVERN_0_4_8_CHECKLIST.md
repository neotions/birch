# Dangerous Cavern 0.4.8 verification checklist

December 13, 2026 · [Release notes](DANGEROUS_CAVERN_0_4_8.md) · [Deployment record](DANGEROUS_CAVERNS_DEPLOYMENT.md)

**Live** is [itch build 2700842](../artifacts/dc0481/distribution/status.log), game and server 0.4.8.1, Birch 0.6.8. The original 0.4.8 reports below remain open for hands-on confirmation. Local checks describe what was exercised before publication.

- [x] **Delivery.** All 73 downloaded client files matched the staged hashes. The downloaded client rendered ten views. Its helper reported the upgraded service online at 0/5. The old helper recognized the mismatch.

Check a box only for the specific observation named. A screenshot proves appearance in one view. An automated cast proves the rules it exercises. Neither proves that a player can use the feature in every mode. Keep a failed live observation even when a local regression test turns green.

## Player reports and local fixes

- [ ] **0.4.8 report. Dungeon Test E.** A player reported that E does nothing. Reproduced in the solo frame loop. Mouse-up cleanup discarded aim and queued throws before simulation. The previous Flux preview bypassed that path. Level 5 and a ready icon were insufficient evidence.
- [x] **Automated E tap and hold.** With the old cleanup, both new tests failed. With independent mouse cleanup, both tests saw a Mage projectile land and its cooldown start. The tests send synthetic E events through the gameplay handler in the packed cave. See the local [before](../artifacts/dc0481/before-input.log) and [after](../artifacts/dc0481/after-input.log) logs.
- [ ] **Hands-on E.** From the title screen choose Dungeon Test with each class. With mouse buttons up, tap E, then hold and release E. Check aim, landing, one effect, cooldown, right-click cancel, menu and focus changes, rebound key and controller. Repeat after a zone change. Check locked E below level 5 and check two clients against a matching private host.
- [ ] **0.4.8 report. Dialogue.** Nell awards High Water through fleeting HUD text. The quest can change without a readable conversation or an explicit choice. Ned also uses brief messages. Shop prices compete with speech. The player screenshot is the acceptance case.
- [ ] **0.4.8 report. Objectives.** The 0.4.8 J page lists goals and hints. It lacks the expanded quest record and personal tracker in 0.4.8.1.
- [x] **Design approval.** The player approved the simple translucent version before implementation and later authorized the tested update for itch.

## Approved design reference

[Nell](DANGEROUS_CAVERN_0_4_8_HUD.html#nell) · [Quest offer](DANGEROUS_CAVERN_0_4_8_HUD.html#offer) · [Tracker](DANGEROUS_CAVERN_0_4_8_HUD.html#field) · [Objectives](DANGEROUS_CAVERN_0_4_8_HUD.html#book) · [Ned](DANGEROUS_CAVERN_0_4_8_HUD.html#ned) · [Warm iron](DANGEROUS_CAVERN_0_4_8_HUD.html#rail) · [Return to Nell](DANGEROUS_CAVERN_0_4_8_HUD.html#return)

The player requested the translucent charcoal cards from the menu and on-screen HUD. Use the [native HUD surface](../engine/include/birch/ui_style.hpp), large white text and the existing key prompts. The offer stays in the conversation. Objectives opens one list with the selected task expanded. The scenes are independent examples and do not change the game.

## 0.4.8.1 conversations and Objectives

**F** talks to Nell. The first reply asks about the missing crate. The next page offers **Accept quest** or **Not now**. **Esc** leaves. Looking at a potion display still opens the shop. The speaker stays in view and the conversation waits for input. Combat can interrupt it.

Accepting a quest tracks its current task. **J** opens Objectives, **↑ / ↓** changes the selected entry and **F** tracks it or stops tracking. Selectable rows and replies also accept clicks. In Hanging Wood, read the discovery after the camera settles and use **J** to open its entry.

The captures below use the packed game world and the Windows renderer. The preview moves the character into range and scripts the interaction. The journal preview opens the accepted entry in code. It does not exercise a physical J key.

| Scene | What the capture can establish |
| --- | --- |
| [Nell](images/dc-0-4-8-1/short-nell.png) and [offer](images/dc-0-4-8-1/short-nell-offer.png) | Nell remains visible at the counter. Speech and both answers fit. The price strip and ordinary HUD stay hidden. |
| [After acceptance](images/dc-0-4-8-1/short-nell-accept.png) and [Objectives](images/dc-0-4-8-1/short-nell-journal.png) | High Water shows the next stop, the trail and the permanent discount. |
| [Ned from the north](images/dc-0-4-8-1/native-ned-north.png) and [south](images/dc-0-4-8-1/native-ned-south.png) | Ned stays visible and faces the player from either approach to the hut. |
| [Warm iron](images/dc-0-4-8-1/native-warm-iron.png) | The first rail discovery has its own readable card and journal action. |

Reproduce a frame from the checkout root with the canonical Release client. Use `nell`, `nell-offer`, `nell-accept`, `nell-journal`, `ned-north`, `ned-south` or `warm-iron` for the view. A cavern preview disables player profile loading.

```powershell
& ./build/windows-release/Release/dangerous_cavern.exe --audio-off --frames 15 --cavern-preview nell-offer --preview-size 1051x495 --capture "$PWD/offer.bmp"
```

## 0.4.8.1 bag and chest pickup

**F** opens a chest. Use **↑ / ↓** or click a row to select it. **F** or **Enter** takes that row, **R** takes everything that fits and **Esc** leaves the rest. Clickable actions appear along the bottom. On a controller the corresponding controls are the D-pad, south button, right shoulder and east button.

**B** opens the bag. Select a potion, skilling supply or spare torch, then click **Delete one** or press **Delete** or **Backspace**. The next choice is **Confirm deletion** or **Cancel**. Enter confirms. A second Delete or Backspace cancels. On a controller press the right stick to start or cancel deletion and the south button to confirm. The last torch, permanent equipment and travel items are protected.

The [Birch Loot Panel](../engine/include/birch/loot_panel.hpp) presents the available rows. [Dangerous Cavern](../games/dangerous_cavern/trail_rewards.hpp) owns the rolled contents, personal claims and transfer rules for four Brook caches, four Knockwater caches and the Hart chest. Taking a clue or manifest advances High Water. Opening a chest or taking its coins leaves that choice available.

Reproduce pickup with `loot`, `loot-coins`, `loot-all`, `loot-bag` or `loot-delete`. The last two views take all and select the potion on a local preview character. The deletion preview stops at confirmation.

```powershell
& ./build/windows-release/Release/dangerous_cavern.exe --audio-off --frames 15 --cavern-preview loot-bag --preview-size 1280x720 --capture "$PWD/loot-bag.bmp"
```

- [x] **Native pickup.** The [full strongbox](images/dc-0-4-8-1/chest-loot.png) shows the Lucide open package, two coins, a potion and a note. [Taking just the coins](images/dc-0-4-8-1/chest-loot-coins.png) leaves two rows.
- [x] **Native bag.** At [1280×720](images/dc-0-4-8-1/chest-bag-potion.png) and [1051×495](images/dc-0-4-8-1/bag-compact.png) the world remains visible through the bag. The health bar no longer covers the backpack tab. [Confirmation](images/dc-0-4-8-1/chest-bag-delete.png) is separate from drinking the potion. [Full inventory](images/dc-0-4-8-1/bag-populated.png), [Stats](images/dc-0-4-8-1/bag-stats.png) and [Nell's shop](images/dc-0-4-8-1/bag-shop.png) use sample inventory in the menu renderer.
- [x] **Personal loot.** [Two local clients on an isolated host](../artifacts/dc0481/loot-network.log) opened the same strongbox. One took the coins, the other took everything. The first reconnected, found the potion and note, took them and deleted one potion. The second player's count stayed unchanged. The test also rejected duplicate requests and a request from the previous connection.
- [x] **Partial pickup.** [Packed cave regression](../artifacts/dc0481/loot-hud-verification.log) checked that closing the panel left a rare item in place, the same offer survived a changed roll and a full bag left the potion in the chest. Combat and distance invalidated pickup. These are run or host-session claims.
- [x] **Final local build.** [Windows Release](../artifacts/dc0481/loot-hud-final.log) built the client, matching host, tests and Fabric. [213 selected CTests passed](../artifacts/dc0481/loot-hud-verification.log), including 16 GPU cases, five chest previews, campaign networking, Fabric validation and headless startup. The [input and icon checks](../artifacts/dc0481/loot-hud-input.log) and `python scripts/generate_ui_icons.py --check` also passed. The CTest selection below supersedes the earlier runs and overlaps them.
- [ ] **Hands-on.** Start at the cabin on the local client. Try mouse and controller selection, a rebound interact key, a full bag, leaving one item, returning after travel and canceling deletion. Repeat on two physical clients with the matching host.

## Superseded first study

The player declined the illustrated offers and Bag-style journal. The following checks apply only to that earlier design.

[Open the interactive storyboard](DANGEROUS_CAVERN_0_4_8_DIALOGUE.html). The scenery comes from local game captures. The panels, text and example quest states belong only to this earlier browser design study.

Use **F** or click to reply. **Esc** leaves a conversation or declines an offer. After acceptance, **J** opens Objectives and **↑ / ↓** changes the selected quest. The **Design preview** menu and **← / →** jump between staged scenes. These jumps simulate discoveries and bypass gameplay. Bag and Stats are shown for context.

**Browser checks only.** The [standalone preview](../artifacts/dc0481/DC-0.4.8-Dialogue-Review.html) passed simulated reply, decline, accept, tracking, journal, turn-in, Fishery and rail interactions at 720 × 540, 800 × 500, [1051 × 495](../artifacts/dc0481/check-1051,495.txt), 1280 × 800 and 1920 × 1080. The checks covered horizontal fit and button labels at all five sizes, plus vertical fit at the three largest widths. Smaller windows can scroll. The mockup uses staged backgrounds and does not test in-game camera movement.

| Scene | Decision to review |
| --- | --- |
| [Nell](DANGEROUS_CAVERN_0_4_8_DIALOGUE.html#nell) and [High Water](DANGEROUS_CAVERN_0_4_8_DIALOGUE.html#offer) | Speech waits for a reply. The separate offer names the task and shows the permanent discount before acceptance. Only the shop displays purchase controls. |
| [On the trail](DANGEROUS_CAVERN_0_4_8_DIALOGUE.html#track), [journal](DANGEROUS_CAVERN_0_4_8_DIALOGUE.html#journal) and [return](DANGEROUS_CAVERN_0_4_8_DIALOGUE.html#reward) | Track one objective, revisit the latest clue and check the exact new prices. |
| [Ned](DANGEROUS_CAVERN_0_4_8_DIALOGUE.html#ned) and [a caught gill](DANGEROUS_CAVERN_0_4_8_DIALOGUE.html#banks) | Ask what is below the hut. Get a different reply once the west line is free. |
| [Warm iron](DANGEROUS_CAVERN_0_4_8_DIALOGUE.html#rail) and [Between Two Flecks](DANGEROUS_CAVERN_0_4_8_DIALOGUE.html#mystery) | Give the discovery time to register, then let the player reread the clue without revealing the ending. |

## Local 0.4.8.1 verification

The matching client and host use private campaign snapshot `ownerViewV13` and commands `intentV8`. Conversation replies and loot requests must match the current offer. A 0.4.8 host cannot run the new multiplayer interactions.

- [x] [Windows Release build](../artifacts/dc0481/dialogue-build6.log) completed in `build/windows-release/Release/`. [201 selected CTests passed](../artifacts/dc0481/dialogue-verification.log), including 11 GPU cases, campaign bootstrap, campaign networking, the shared presentation check and Fabric validation and headless startup. This run overlaps the earlier 39 tests below.
- [x] **Contact and consent.** The packed Nell previews confirm the quest stays inactive on first contact and on the offer page, then activates on confirmation. Automated tests cover declining and returning, turn-in, combat cancellation, stale replies after combat, out-of-range replies, two clients and duplicate rewards.
- [x] **Inputs.** A frame may take one reply after a page is presented. Holding the dismissal click cannot become an attack until release. The shared input test checks these two rules. The journal tests exercise selection, clicks, tracking and layout. The Fishery and iron previews cover interaction and the recorded views above.
- [x] **Shared presentation.** The first integration run flagged an unclassified modal hook. The check now requires both the local and multiplayer adapters to return the same conversation component. It passed on the final build.
- [x] Client, host and accounts helper reported 0.4.8.1 locally. The client reported Birch 0.6.8.
- [x] [39 selected Windows Release CTests passed](../artifacts/dc0481/verification.log), including the two E regressions, class equipment, held attacks, UI, campaign networking and Fabric validation and headless startup. [Flux Bomb frame](../artifacts/dc0481/flux-bomb.png) and [landing log](../artifacts/dc0481/flux-bomb.log). The frame shows the effect. The assertion checks the cooldown.
- [x] The Go report service passed `go test -count=1 ./...`, `go vet ./...` and formatting checks on the two changed files.
- [x] **Complete game test binaries.** All [158 game tests](../artifacts/dc0481/distribution/dangerous_cavern_tests.log) passed, including the packed Knockwater route. [Campaign networking](../artifacts/dc0481/distribution/cavern_campaign_network_tests.log) passed 47 cases. The one skipped case needs the account service to launch the probe. It passed through `TestPackagedNativeAccountDrainAndRestart` with the staged native host. These cases overlap the CTest runs.
- [x] **Package.** The [Windows ZIP](../artifacts/itch/Dangerous-Cavern-0.4.8.1-windows-x64.zip) matched all 73 staged client files. [Butler validation](../artifacts/dc0481/distribution/validate.log) and the [dry run](../artifacts/dc0481/distribution/dry-run.log) passed. The extracted executable reported 0.4.8.1, rendered five world scenes and displayed both loading cards, the mismatch screen, title and bag.
- [x] **Accounts.** Both Go suites and vet passed. The native profile restart fixture first looked for the host beside the public client. The private stage includes the host, and [the rerun there](../artifacts/dc0481/distribution/stage-login-final.log) passed, including return to Knockwater, progress after restarting and the fresh Mage with a private item grant in an isolated fixture.
- [ ] Repeat the hands-on checks above and play through co-op using a real Discord login on a second PC. Local evidence under `artifacts` is specific to this checkout.

Run the same selection after building the game, local host, gameplay tests, campaign network tests, player release tests and Fabric.

```powershell
ctest --test-dir build/windows-release -C Release --output-on-failure -j 4 -R '^(CavernLoot\.|CavernDialogue\.|ConversationFixture\.|CavernInterface\.|TrailRewards\.|ClassEquipment\.|CavernCamera\.|DungeonRewards\.|Knockwater\.|CavernSkilling\.|CavernMenu\.|DangerousCavern\.|ScimitarSweep\.|cavern_(loot|flux-|nell|ned-|fishery-|warm-iron$|campaign_network$|campaign_bootstrap$|presentation_unity$)|validate_fabric$|headless_fabric$|ReleasePreferences\.|PlayerUiRelease\.|WorldGamepad\.|WorldMenu\.)'
```

## 0.4.8 audit

| Area | Evidence from 0.4.8 | Still to check |
| --- | --- | --- |
| Dungeon Test | Automated class test covers separate profile selection, starting XP, level, health, resource and a direct cast. | Exercise the full input path above. Check normal saves before and after. |
| Class selection and text | [Native class frame](images/dc-0-4-8/ui-class.png). Three weapons above plain cards. The title uses a larger text atlas. | Legibility at the player's scaling, extreme aspect ratios and controller selection. |
| Class labels and HUD | Flux, Flux Stun, Special Attack, Impact Bomb and the relocated vitals appear in the local screens. [Mage](images/dc-0-4-8/hud-mage.png) and [Ranger](images/dc-0-4-8/hud-ranger.png) are earlier HUD captures. | Verify all resources, remaps and clutter under live combat on both clients. |
| Flux Bomb | Direct tests for ground support, single burst, damage and cancellation. | The live E failure blocks the ordinary solo route. Verify visible aim, cast and enemy hits. |
| Weapons | Longbow draw, damage and speed tested. Scimitar repeat, cover and sweep tests passed. [Visual audit](images/dc-0-4-8/held-items.png). | Review the slash in play, special attacks and remote views. |
| Wandlight and Magic Wand | [Ember Wand capture](images/dc-0-4-8/ember-light.png) and tests of wand light versus projectile light. | Review all tips in daylight and darkness. Check the private wand on the authorized account and absence on another. |
| Bag, Stats and settings | [Bag](images/dc-0-4-8/ui-bag.png) and [Stats](images/dc-0-4-8/ui-stats.png) use sample data. Menu navigation has automated coverage. | Compare actual solo and co-op numbers, potion effects, hotbar, discounts, controller and saved settings. |
| Orb of Returning and Strange Matter | Automated tests cover independent deadlines, inventory pressure, five Upfall landings, Hart drops and profile restart. [Portal view](images/dc-0-4-8/game-matter.png). | Play through interrupted travel, reconnect and repeated hunts with friends. The proposed wheel cutscene is unverified. |
| Between Two Flecks | [Hanging Wood](images/dc-0-4-8/game-iron-rail.png). Packed interaction rays and quest state changes tested. | Find all three rails without developer directions. Check timing, readability, repeated touches and co-op independence. |
| Quest cameras | Camera interruption tests and an in-place rail shot exist. | Major NPC conversation framing, obstruction, skip, damage and input return need hands-on checks. |
| Walking and graphics | Motion choices exist. Vulkan render and anti-aliasing checks passed. | Judge bob in play. 16× MSAA is unavailable on this backend. Metal and Linux remain unqualified for this release. |
| Shipping | Windows 0.4.8 had 294 CTest passes, one optional private-atlas skip and no failures. Both Go suites passed. All 73 itch files matched and the host replied online. | No full human playthrough or remote Discord join was established by those checks. |

## Dialogue and objectives acceptance pass

These boxes require the native game. Browser previews cannot close them.

- [x] Inspect native frames of Nell and the High Water offer at **1051 × 495**, [1280 × 800](../artifacts/dc0481/native-nell-offer.png) and [2560 × 1369](../artifacts/dc0481/wide-nell-offer.png). The replies fit, Nell's face is visible and the price strip, weapon and interaction prompt are gone during dialogue.
- [ ] Walk up without a scripted camera. Check that the conversation waits as long as needed. Try keyboard, controller and clicks at different distances and heights.
- [ ] Leave the offer. Check that no quest starts, coins move or quest reward is granted. Accept exactly once. Verify the correct step, location and reward in the journal and tracker.
- [ ] Open the cabin, prospect and grotto chests in order and out of order. A clue must never send the player back for an item they already found. Return the manifest and verify the permanent prices of 3 and 5 coins.
- [ ] Talk to Ned before the hammer, after the chute, with one gill free and after each outcome. Verify the right bank hint and one hour of +15% damage only once per hunt.
- [ ] Verify committed progress from the Flutes through the cathedral, jaw, roots, Tarn and Upfall. Keep undiscovered lore hidden. Completed entries should retain the result. Do not add underground pins.
- [ ] Repeat on a second client. Declining, accepting, skipping and disconnecting cannot advance a friend's personal quest. Check focus, damage interruption, controller and keyboard.
