#include "control_replay.hpp"
#include "visuals.hpp"
#include <iostream>
#include <numbers>
#include <stdexcept>

namespace bittitan {
void ControlReplay::check_start_menu() {
    auto &menu = keys.menu;
    menu.open_start();
    snap("start");
    tap(SDL_SCANCODE_RETURN);
    tick();
    expect(menu.page == Screen::queue && menu.queue.all() &&
               menu.request == PauseMenu::Request::none,
           "Domination queue");
    snap("domination-queue");
    tap(SDL_SCANCODE_UP);
    tap(SDL_SCANCODE_RIGHT);
    tap(SDL_SCANCODE_RETURN);
    tick();
    expect(!menu.queue.enabled[1] && !menu.queue.all(), "exclude New Eden");
    snap("queue-filter");
    tap(SDL_SCANCODE_LEFT);
    tap(SDL_SCANCODE_RETURN);
    tap(SDL_SCANCODE_LEFT);
    tap(SDL_SCANCODE_RETURN);
    tick();
    expect(menu.queue.enabled[2], "last map excluded");
    tap(SDL_SCANCODE_DOWN);
    tap(SDL_SCANCODE_RETURN);
    tick();
    expect(menu.queue.all() && menu.request == PauseMenu::Request::none,
           "restore all maps without joining");
#ifdef _WIN32
    tap(SDL_SCANCODE_RETURN);
    tick();
    expect(menu.page == Screen::queue && menu.enteringAccount && menu.joinAfterLogin == false &&
               menu.request == PauseMenu::Request::none,
           "guest Domination sign-in");
    snap("join-domination");
    tap(SDL_SCANCODE_ESCAPE);
    tick();
    expect(!menu.joinAfterLogin && !menu.enteringAccount, "cancelled join retained destination");
#endif
    menu.accountName = "Scout";
    tap(SDL_SCANCODE_RETURN);
    tick();
    expect(menu.page == Screen::queue && menu.request == PauseMenu::Request::discord &&
               !menu.featured && menu.downtown,
           "queue should join Domination");
    tap(SDL_SCANCODE_ESCAPE);
    tick();
    menu.request = {};
    menu.accountName.clear();
    tap(SDL_SCANCODE_DOWN);
    tap(SDL_SCANCODE_RETURN);
    tick();
    expect(menu.page == Screen::mapPicker && menu.downtown, "title Domination map selection");
    snap("random-picker");
    tap(SDL_SCANCODE_RETURN);
    tick();
    expect(menu.at_start() && menu.request == PauseMenu::Request::host && menu.downtown &&
               !menu.launchMap,
           "title Domination vs AI");
    menu.request = {};
    menu.downtown = false;
    tap(SDL_SCANCODE_RETURN);
    tick();
    expect(menu.page == Screen::mapPicker && menu.downtown, "reopen map picker");
    for (int i = 0; i < 4; ++i)
        tap(SDL_SCANCODE_DOWN);
    tick();
    snap("fissure-picker");
    tap(SDL_SCANCODE_RETURN);
    tick();
    expect(menu.at_start() && menu.request == PauseMenu::Request::host &&
               menu.launchMap == DominationMatch::Map::fissure && menu.downtown,
           "Play vs AI should launch Fissure");
    menu.request = {};
    menu.downtown = false;
    menu.launchMap.reset();
    const auto pad = [&](SDL_GamepadButton button) { tap(stock::gamepad_key(button, true, true)); };
    pad(SDL_GAMEPAD_BUTTON_SOUTH);
    tick();
    const MapPickerLayout sheet(renderer, menu.row_count());
    const float left = 60 * sheet.s;
    const auto row = [&](int i) { return (sheet.rowTop(i) + sheet.rowHeight(i) * .5F) * sheet.s; };
    point(float(sheet.split + 1), row(3), true);
    point(left, (sheet.rowTop(2) - 2) * sheet.s, true);
    expect(menu.card_focus() == 0 && menu.request == PauseMenu::Request::none, "map gap activated");
    using Map = DominationMatch::Map;
    constexpr std::array expected{Map::downtown, Map::mountain, Map::eden, Map::fissure,
                                  Map::olympus};
    for (int i = 0; i < int(expected.size()); ++i) {
        point(left, row(i + 1), false);
        expect(menu.page == Screen::mapPicker && menu.card_focus() == i + 1 &&
                   menu.request == PauseMenu::Request::none,
               "preview started a match");
        birch::DrawList pickerUi;
        menu.draw(pickerUi, renderer, prefs.current, game, menu.bindings.prompts);
        expect(pickerUi.images.size() == 1, "single map preview");
        const auto &preview = pickerUi.images.front();
        expect(preview.slot && preview.x == sheet.split && preview.y == 0 &&
                   preview.x + preview.w == renderer.width() && preview.h == renderer.height(),
               "map preview must fill the right pane");
        if (i == 1) {
            snap("basin-picker");
            point((sheet.actionX() + 40) * sheet.s,
                  (sheet.actionY() + .5F * sheet.actionH) * sheet.s, true);
        } else if (i == 2) {
            pad(SDL_GAMEPAD_BUTTON_DPAD_RIGHT);
            pad(SDL_GAMEPAD_BUTTON_SOUTH);
            tick();
        } else {
            point(left, row(i + 1), true);
            point(left, row(i + 1), true, 2);
        }
        expect(menu.at_start() && menu.request == PauseMenu::Request::host &&
                   menu.launchMap == expected[i],
               "map selection did not match preview");
        menu.request = {};
        menu.downtown = false;
        menu.launchMap.reset();
        tap(SDL_SCANCODE_RETURN);
        tick();
    }
    point(left, row(int(expected.size()) + 1), true);
    expect(menu.at_start() && menu.card_focus() == 1 && menu.request == PauseMenu::Request::none,
           "Back lost title focus or launched a map");
    pad(SDL_GAMEPAD_BUTTON_SOUTH);
    pad(SDL_GAMEPAD_BUTTON_DPAD_DOWN);
    pad(SDL_GAMEPAD_BUTTON_EAST);
    tick();
    expect(menu.at_start() && menu.card_focus() == 1 && menu.request == PauseMenu::Request::none,
           "cancelled a map with gamepad");
    std::cout << "PASS map preview, gap, five launch targets, double click, action and cancel\n";
    const StartMenu layout(renderer, menu.start_wheel());
    expect(layout.box(0).left == 0 && layout.box(1).left == 0 && layout.box(4).left == 0,
           "title categories share the left margin");
    const auto sendScroll = [&](float amount, bool flipped = false, float horizontal = 0.F) {
        SDL_Event event{};
        event.type = SDL_EVENT_MOUSE_WHEEL;
        event.wheel.x = horizontal;
        event.wheel.y = amount;
        event.wheel.direction = flipped ? SDL_MOUSEWHEEL_FLIPPED : SDL_MOUSEWHEEL_NORMAL;
        expect(SDL_PushEvent(&event), "wheel input");
        tick();
    };
    const auto scroll = [&](float amount, bool flipped = false, float horizontal = 0.F) {
        sendScroll(amount, flipped, horizontal);
        menu.update(renderer, prefs.current.settings, game, 1);
    };
    const auto startPreview = [&] {
        birch::DrawList ui;
        menu.draw(ui, renderer, prefs.current, game, menu.bindings.prompts);
        return ui;
    };
    scroll(-.5F);
    expect(menu.card_focus() == 1 && startPreview().backdropLayers.empty(), "partial wheel input");
    sendScroll(-.5F);
    menu.update(renderer, prefs.current.settings, game, 1. / 60);
    const auto moving = layout.box(4);
    expect(moving.top > 289 && moving.top < 520 && moving.top == layout.box(5).top &&
               layout.hit(layout.x + (moving.left + 50) * layout.s,
                          layout.y + (moving.top + 20) * layout.s) == 4,
           "animated wheel hit test");
    expect(menu.card_focus() == 4, "wheel training");
    menu.update(renderer, prefs.current.settings, game, .075 - 1. / 60);
    const auto halfway = startPreview();
    expect(halfway.backdrop == map_image("Pilot's Gauntlet") &&
               halfway.backdropLayers.size() == 1 &&
               halfway.backdropLayers[0].slot == map_image("New Eden") &&
               std::abs(halfway.backdropLayers[0].opacity - .5F) < .01F,
           "wheel crossfades the previous map into training");
    snap("start-scroll");
    sendScroll(-1);
    const auto interrupted = startPreview();
    expect(interrupted.backdrop == map_image("Downtown") &&
               interrupted.backdropLayers.size() == 2 &&
               interrupted.backdropLayers[0].opacity == 1.F &&
               std::abs(interrupted.backdropLayers[1].opacity - .5F) < .01F,
           "rapid scroll retains the visible mix");
    sendScroll(1);
    menu.update(renderer, prefs.current.settings, game, .16);
    expect(startPreview().backdropLayers.empty() && menu.card_focus() == 4,
           "reverse scroll settles on training");
    snap("start-training");
    scroll(-1);
    expect(menu.card_focus() == 0, "wheel wrap");
    scroll(-1, true);
    expect(menu.card_focus() == 4 && menu.at_start(), "reverse wheel wrap");
    scroll(-1);
    const auto hover = layout.box(6);
    point(layout.x + (hover.left + 50) * layout.s, layout.y + (hover.top + 30) * layout.s, false);
    expect(menu.card_focus() == 6 &&
               menu.start_wheel().artwork("Olympus") == map_image("Olympus") &&
               menu.start_wheel().center == 0 && layout.box(0).top == hover.top &&
               layout.box(3).top == hover.top,
           "horizontal multiplayer preview");
    menu.update(renderer, prefs.current.settings, game, .16);
    snap("start-featured");
    scroll(-1);
    expect(menu.card_focus() == 2 &&
               menu.start_wheel().artwork("Olympus") == map_image("Heavenfall") &&
               layout.box(1).top == layout.box(2).top && menu.at_start(),
           "wheel preserves second column");
    snap("start-ai");
    const auto preview = startPreview();
    expect(preview.backdrop == map_image("Heavenfall"), "AI backdrop");
    expect(preview.blurRegions.size() == 2 && !preview.blurRegions.front().fadeRight &&
               preview.blurRegions.front().w >= renderer.width() * .25F &&
               preview.blurRegions.front().w == preview.blurRegions.back().x &&
               preview.blurRegions.back().fadeRight &&
               preview.blurRegions.back().x + preview.blurRegions.back().w == renderer.width(),
           "title backdrop stays blurred on the left before fading to sharp");
    pad(SDL_GAMEPAD_BUTTON_DPAD_LEFT);
    tick();
    expect(menu.card_focus() == 1 && menu.start_wheel().center == 1, "horizontal AI selection");
    scroll(0, false, 1);
    expect(menu.card_focus() == 2 && menu.start_wheel().center == 1, "horizontal wheel selection");
    const auto click = [&](int index, float inset = 12.F) {
        if (!StartMenu::rows[index].group.empty()) {
            scroll(float(menu.start_wheel().center - StartMenu::index(index)));
        }
        const auto a = layout.box(index);
        point(layout.x + (a.left + a.width * .5F) * layout.s, layout.y + (a.top + inset) * layout.s,
              true);
    };
    click(2, -2);
    expect(menu.at_start() && !menu.leaveRange, "title gap activated a mode");
#ifdef _WIN32
    click(12);
    expect(menu.at_start() && menu.enteringAccount, "Play opens Discord directly");
    snap("discord-start");
    tap(SDL_SCANCODE_RETURN);
    tick();
    expect(menu.enteringAccount && menu.profileRequest.empty(), "empty login name");
    SDL_Event login{};
    login.type = SDL_EVENT_TEXT_INPUT;
    login.text.text = "Scout";
    expect(SDL_PushEvent(&login), "Discord name input");
    tap(SDL_SCANCODE_RETURN);
    tick();
    expect(menu.loginPending && menu.profileRequest == "LOGIN Scout" &&
               menu.request == PauseMenu::Request::none, "login requested a match");
    snap("discord-pending");
    tap(SDL_SCANCODE_ESCAPE);
    tick();
    expect(!menu.loginPending && menu.profileRequest.empty() && menu.at_start(),
           "cancel login returns to Play");
    menu.cancelLogin = false;
#endif
    click(10);
    expect(menu.page == Screen::career, "Level tab");
    snap("level-guest");
    tap(SDL_SCANCODE_ESCAPE);
    tick();
    ClassDatabase db({});
    menu.presets.db = db.db;
    click(11);
    expect(menu.page == Screen::classes, "Classes tab");
    scroll(1);
    expect(menu.classSlot == 4 && menu.presets.selected == 0, "wheel previews last class");
    scroll(-1);
    expect(menu.classSlot == 0, "wheel wraps to first class");
    snap("classes");
    const float classScale = std::min(renderer.width() / 814.F, renderer.height() / 628.F);
    point(renderer.width() * .5F + 278 * classScale, renderer.height() * .5F - 254 * classScale,
          true);
    expect(menu.page == Screen::loadout && menu.loadout.titleEdit, "class header edit button");
    tap(SDL_SCANCODE_ESCAPE);
    tick();
    const auto clickClass = [&](float x, float y) {
        point(renderer.width() * .5F + (x - 376) * classScale,
              renderer.height() * .5F + (y - 293) * classScale, true);
    };
    clickClass(552, 190);
    clickClass(385, 360);
    clickClass(655, 324);
    expect(menu.page == Screen::classes, "gaps between equipment panels must be inactive");
    for (int item = 0; item < 4; ++item) {
        clickClass(item < 2 ? 385.F : 655.F, item % 2 ? 475.F : 210.F);
        expect(menu.page == Screen::loadout && menu.loadout.tab == item && menu.loadout.titleEdit,
               "class preview opens the matching editor");
        if (item == 0) {
            snap("edit-class");
            clickClass(105, 315);
            expect(menu.loadout.dropdown >= 0 && menu.loadout.tab == 4, "pilot hero choices");
            snap("edit-class-heroes");
            clickClass(510, 278);
            expect(menu.loadout.dropdown < 0 && menu.loadout.draft.hero == Hero::pixel,
                   "select Pixel");
            clickClass(435, 180);
            expect(menu.loadout.dropdown < 0, "inactive attachment slot");
            clickClass(380, 90);
            expect(menu.loadout.dropdown >= 0, "editor primary options");
            snap("edit-class-options");
            tap(SDL_SCANCODE_ESCAPE);
            tick();
        } else if (item == 2) {
            clickClass(364, 510);
            expect(menu.loadout.distance == 30, "editor sidearm graph range");
            snap("edit-class-sidearm");
        } else if (item == 1)
            snap("edit-class-anti");
        else
            snap("edit-class-ordnance");
        tap(SDL_SCANCODE_ESCAPE);
        tick();
        expect(menu.page == Screen::classes && menu.classSlot == 0 && menu.submit < 0,
               "cancel class item edit");
    }
    tap(SDL_SCANCODE_DOWN);
    tap(SDL_SCANCODE_RETURN);
    tap(SDL_SCANCODE_RIGHT);
    tick();
    snap("edit-class-comparison");
    clickClass(105, 315);
    clickClass(510, 235);
    clickClass(105, 115);
    tick();
    expect(menu.page == Screen::classes && menu.presets.selected == 1 &&
               menu.presets.slots[1].kit.primary == 1 && menu.submit < 0,
           "title class edit must not ready a pilot");
    Presets restored;
    restored.db = db.db;
    expect(restored.restore() && restored.selected == 1 && restored.slots[1].kit.primary == 1 &&
               restored.slots[1].kit.hero == Hero::echo,
           "homepage editor persisted the active kit");
    snap("classes-edited");
    tap(SDL_SCANCODE_ESCAPE);
    tick();
    expect(menu.card_focus() == 11, "class return focus");
    menu.presets.slots[1].name = "Scout";
    expect(menu.presets.persist(), "save five classes");
    expect(restored.restore() && restored.selected == 1 && restored.slots[1].name == "Scout" &&
               restored.slots[1].kit.primary == 1,
           "reload confirmed class");
    restored.merge(1, {"Sniper", Loadout{}, 2});
    expect(restored.conflicts[1] && restored.slots[1].name == "Scout", "conflicting remote edit");
    restored.merge(2, {"Assault", Loadout{}, 1});
    expect(restored.slots[2].name == "Assault", "unrelated class must still sync");
    expect(restored.select_owner("42") && restored.slots[1].name != "Scout", "guest isolation");
    restored.remember("42");
    expect(restored.restore() && restored.owner == "42", "offline account restore");
    expect(career_level(674999) == 54 && career_level(675000) == 55 &&
               career_level(1000000) == 55 && career_level(threshold(30, true), true) == 30,
           "player and gun level caps");
    menu.accountName = "WWWWWWWWWWWWWWWW";
    menu.careerXP = threshold(24) + 500;
    menu.aiUsed = 1025;
    snap("discord-fallback");
    // Exercise the same RGB payload as the profile helper without a live account.
    std::string portrait;
    for (int y = 0; y < 24; ++y)
        for (int x = 0; x < 24; ++x) {
            const bool sun = (x - 14) * (x - 14) + (y - 9) * (y - 9) <= 16;
            portrait += y >= 11 + std::abs(x - 7) / 2 || y >= 12 + std::abs(x - 19) / 2 ? "23244e"
                        : sun                                                           ? "fff4b8"
                        : y < 8                                                         ? "8666d9"
                        : y < 12                                                        ? "f28191"
                                                                                        : "ffb66d";
        }
    menu.accountAvatar = ProfileAvatar::decode(portrait);
    expect(menu.accountAvatar && menu.accountAvatar->pixels.front().a == 0 &&
               menu.accountAvatar->pixels[9 * 24 + 14].r == 1 &&
               !ProfileAvatar::decode(portrait.substr(6)) &&
               !ProfileAvatar::decode("!" + portrait.substr(1)),
           "Discord thumbnail decoding and circular crop");
    menu.accountName = "Scout";
    snap("discord-profile");
    click(12);
    expect(menu.page == Screen::career && menu.account_label() == "Scout   Lv. 24" &&
               !menu.enteringAccount && menu.profileRequest.empty(),
           "signed-in profile opens Level without another login");
    tap(SDL_SCANCODE_ESCAPE);
    tick();
    click(10);
    expect(menu.page == Screen::career, "signed-in Level tab");
    snap("level");
    tap(SDL_SCANCODE_ESCAPE);
    tick();
    menu.accountName.clear();
    menu.accountAvatar.reset();
    menu.aiUsed = menu.careerXP = 0;
    menu.presets = {};
    expect(StartMenu::navigate(5, SDL_SCANCODE_RIGHT, false) == 13, "campaign navigation");
    click(13);
    expect(menu.startCampaign && menu.startOlympus && menu.page == Screen::play,
           "Second Shift campaign launch");
    menu.startCampaign = menu.startOlympus = false;
    menu.inOlympus = true;
    tap(SDL_SCANCODE_ESCAPE);
    tap(SDL_SCANCODE_DOWN);
    tap(SDL_SCANCODE_DOWN);
    tap(SDL_SCANCODE_RETURN);
    tick();
    expect(menu.confirming_exit() && !menu.at_start(), "campaign exited on first selection");
    pad(SDL_GAMEPAD_BUTTON_DPAD_DOWN);
    pad(SDL_GAMEPAD_BUTTON_EAST);
    tick();
    expect(!menu.confirming_exit() && !menu.at_start() && menu.card_focus() == 2,
           "cancel lost the campaign pause selection");
    pad(SDL_GAMEPAD_BUTTON_SOUTH);
    pad(SDL_GAMEPAD_BUTTON_DPAD_DOWN);
    pad(SDL_GAMEPAD_BUTTON_SOUTH);
    tick();
    expect(menu.at_start() && keys.running, "confirmed campaign exit did not return to title");
    menu.inOlympus = false;
    click(2);
    expect(menu.request == PauseMenu::Request::host && menu.downtown &&
               menu.launchMap == DominationMatch::Map::heavenfall && !menu.featured,
           "title Heavenfall team deathmatch");
    menu.request = {};
    click(3);
    expect(menu.page == Screen::lobby && menu.card_focus() == 2, "title private match");
    snap("lobby-private");
    tap(SDL_SCANCODE_UP);
    tick();
    expect(menu.card_focus() == 6, "private menu exposed public servers");
    tap(SDL_SCANCODE_DOWN);
    tick();
    expect(menu.card_focus() == 2, "private menu wrap");
    tap(SDL_SCANCODE_ESCAPE);
    tick();
    expect(menu.at_start(), "lobby back to title");
    click(7);
    expect(menu.page == Screen::settings, "title settings");
    tap(SDL_SCANCODE_ESCAPE);
    tick();
    expect(menu.at_start() && game.tick() == 0, "title advanced solo run");
    // Leaving a session before starting solo must still return to the title.
    menu.online = true;
    menu.open(Screen::play);
    tap(SDL_SCANCODE_ESCAPE);
    tick();
    expect(menu.page == Screen::pause && !menu.start_backdrop(), "online pause used title");
    menu.online = false;
    menu.open(Screen::pause);
    expect(menu.at_start(), "online exit lost title");
    tap(SDL_SCANCODE_ESCAPE);
    tap(SDL_SCANCODE_ESCAPE);
    tick();
    expect(menu.at_start(), "Escape launched a hidden mission");
#ifdef _WIN32
    click(6);
    expect(menu.enteringAccount && menu.joinAfterLogin == true, "remember featured destination");
    expect(SDL_PushEvent(&login), "featured login name");
    tap(SDL_SCANCODE_RETURN);
    tick();
    menu.resume_join(renderer);
    expect(menu.loginPending && menu.request == PauseMenu::Request::none,
           "featured join started before sign-in");
    // Simulate the profile helper completing without contacting Discord.
    menu.profileRequest.clear();
    menu.loginPending = false;
    menu.accountName = "Scout";
    menu.resume_join(renderer);
#else
    menu.accountName = "Scout";
    click(6);
#endif
    expect(menu.at_start() && menu.request == PauseMenu::Request::discord && menu.featured &&
               menu.featured_name() == "Olympus 24/7" && !menu.startOlympus,
           "title featured server");
    menu.request = {};
    menu.accountName.clear();
    menu.featured = false;
    menu.featuredServer.map = "Fissure";
    expect(menu.featured_name() == "Fissure 24/7", "curated server map");
    menu.featuredServer.map.clear();
    tap(SDL_SCANCODE_ESCAPE);
    tick();
    menu.open(Screen::play);
    menu.open(Screen::pause);
    tap(SDL_SCANCODE_RETURN);
    events(keys, game, sound, renderer, prefs);
    expect(!keys.paused(), "resume after title");
    Controls picker;
    auto &cards = picker.menu;
    cards.titanPoints = DominationMatch::cost;
    const float scale = std::min(renderer.width() / 1080.F, renderer.height() / 640.F);
    const auto center = [&](int i, int n) {
        const float step = (renderer.width() - 46.F * scale) / n;
        return Vec3{23.F * scale + (i + .5F) * step, renderer.height() * .5F, 0};
    };
    for (int i = 0; i < deploymentCount; ++i) {
        expect(PauseMenu::card_hit(renderer, center(i, deploymentCount), deploymentCount) == i,
               "instant deployment hit box");
        if (deploymentOrder[i] == Chassis::pilot)
            continue;
        cards.open(Screen::titan);
        cards.preview = -1;
        const auto pixel = center(i, 8);
        SDL_Event e{};
        e.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
        e.button.button = SDL_BUTTON_LEFT;
        e.button.x = pixel.x;
        e.button.y = pixel.y;
        for (Uint8 count = 1; count <= 2; ++count) {
            e.button.clicks = count;
            expect(SDL_PushEvent(&e), "queue Titan card click");
            sendButton(SDL_BUTTON_LEFT, false);
        }
        events(picker, game, sound, renderer, prefs);
        expect(!picker.paused() && cards.preview == int(deploymentOrder[i]) &&
                   !picker.pending.fire && picker.deployment == -1,
               "card click fired or called wrong Titan");
    }
    cards.open(Screen::titan);
    cards.preview = -1;
    tap(SDL_SCANCODE_5);
    events(picker, game, sound, renderer, prefs);
    expect(cards.page == Screen::titan && cards.preview == -1, "pilot in call-in picker");
    tap(SDL_SCANCODE_ESCAPE);
    events(picker, game, sound, renderer, prefs);
    expect(!picker.paused() && cards.preview == -1, "cancel Titan selection");
    std::cout << "PASS instant card geometry, eight double clicks, Pilot exclusion and cancel\n";
    std::cout << "PASS title navigation, mouse hit targets, multiplayer, solo and resume\n";
}

void ControlReplay::check_bindings() {
    for (auto key : {SDL_SCANCODE_W, SDL_SCANCODE_D, SDL_SCANCODE_LSHIFT, SDL_SCANCODE_V,
                     SDL_SCANCODE_1, SDL_SCANCODE_2, SDL_SCANCODE_3, SDL_SCANCODE_4,
                     SDL_SCANCODE_SPACE, SDL_SCANCODE_R, SDL_SCANCODE_C})
        keys.key(key, true, game, sound);
    keys.trigger(true);
    keys.trigger(false);
    const auto first = keys.consume(), second = keys.consume();
    if (!first.jump || !first.reload || !first.fire || first.toggleCamera || !first.lurch ||
        !first.core || second.core || first.ability != std::array{true, true, true} ||
        second.forward != 1 || second.right != 1 || !second.sprint || second.jump || second.fire ||
        second.toggleCamera || second.lurch || second.ability != std::array<bool, 3>{})
        throw std::runtime_error("held and edge control routing");
    for (auto key :
         {SDL_SCANCODE_1, SDL_SCANCODE_2, SDL_SCANCODE_3, SDL_SCANCODE_4, SDL_SCANCODE_5}) {
        keys.key(SDL_SCANCODE_TAB, true, game, sound);
        keys.key(key, true, game, sound);
        if (keys.paused() || game.player().chassis != static_cast<Chassis>(key - SDL_SCANCODE_1) ||
            game.player().firstPerson != (key != SDL_SCANCODE_4) || keys.consume().forward != 0)
            throw std::runtime_error("chassis deploy control");
    }
    keys.key(SDL_SCANCODE_TAB, true, game, sound);
    keys.key(SDL_SCANCODE_6, true, game, sound);
    keys.key(SDL_SCANCODE_7, true, game, sound);
    if (!keys.paused() || game.player().chassis != Chassis::pilot)
        throw std::runtime_error("Harbor deployment escaped into the test deck");
    keys.key(SDL_SCANCODE_TAB, true, game, sound);
    keys.controller(SDL_GAMEPAD_BUTTON_RIGHT_STICK, game, sound);
    keys.controller(SDL_GAMEPAD_BUTTON_RIGHT_STICK, game, sound);
    if (keys.consume().weapon != 6)
        throw std::runtime_error("gamepad Sparrow selection");
    constexpr int cycle = pilotSlots - 5;
    for (int clicks = 3; clicks <= cycle + 1; ++clicks) {
        for (int i = 0; i < clicks; ++i)
            keys.controller(SDL_GAMEPAD_BUTTON_RIGHT_STICK, game, sound);
        if (keys.consume().weapon != 5 + (clicks - 1) % cycle)
            throw std::runtime_error("gamepad pilot weapon cycle");
    }
    for (int slot : Loadout::ordnanceSlots) {
        keys.menu.grenadeSlot = slot;
        keys.controller(SDL_GAMEPAD_BUTTON_NORTH, game, sound);
        const auto input = keys.combat_input(game);
        if (!input.grenade || input.grenadeSlot != slot || input.smoke)
            throw std::runtime_error("pilot grenade controller throw");
    }
    keys.menu.grenadeSlot = Loadout::fragSlot;
    Player gunship;
    gunship.chassis = Chassis::goliath;
    keys.cycle_equipment(gunship, -1);
    if (keys.consume().weapon != 2)
        throw std::runtime_error("Goliath reverse gun wrap");
    keys.cycle_equipment(gunship, 1);
    keys.cycle_equipment(gunship, 1);
    if (keys.consume().weapon != 2 || keys.consume().weapon != -1)
        throw std::runtime_error("Goliath cycle edge accumulation");
    Player lynxPlayer;
    lynxPlayer.chassis = Chassis::lynx;
    keys.cycle_equipment(lynxPlayer, 1);
    if (keys.consume().weapon != 1)
        throw std::runtime_error("Lynx scope selection");
    lynxPlayer.selected = 1;
    keys.cycle_equipment(lynxPlayer, 1);
    if (keys.consume().weapon != 0)
        throw std::runtime_error("Lynx scope wrap");
    keys.cycle_equipment(game.player(), 1);
    if (keys.consume().weapon != -1)
        throw std::runtime_error("Goliath control leaked to pilot");
    {
        Arena range(Arena::Layout::range);
        Game ship(range, Chassis::goliath);
        Controls pad;
        pad.controller(SDL_GAMEPAD_BUTTON_NORTH, ship, sound);
        pad.controller(SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, ship, sound);
        pad.controller(SDL_GAMEPAD_BUTTON_DPAD_UP, ship, sound);
        pad.controller(SDL_GAMEPAD_BUTTON_DPAD_RIGHT, ship, sound);
        pad.controller(SDL_GAMEPAD_BUTTON_DPAD_DOWN, ship, sound);
        pad.controller(SDL_GAMEPAD_BUTTON_LEFT_STICK, ship, sound);
        pad.controller(SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, ship, sound);
        const auto guns = pad.combat_input(ship);
        expect(guns.toggleCamera && guns.weapon == 1 &&
                   guns.ability == std::array{false, true, true} && guns.core && guns.flare &&
                   guns.orbit && !guns.lurch,
               "independent Goliath weapon, Thermal, Skyshield, EMP, flare and orbit");
        ship.deploy(Chassis::aircraft);
        pad.controller(SDL_GAMEPAD_BUTTON_RIGHT_STICK, ship, sound);
        pad.controller(SDL_GAMEPAD_BUTTON_DPAD_DOWN, ship, sound);
        pad.controller(SDL_GAMEPAD_BUTTON_DPAD_RIGHT, ship, sound);
        pad.controller(SDL_GAMEPAD_BUTTON_LEFT_STICK, ship, sound);
        const auto jet = pad.combat_input(ship);
        expect(jet.lurch && jet.flare && jet.ability[2] && !jet.core && !jet.track,
               "Dart boom, flare and cloak are independent, Core unavailable");
        ship.deploy(Chassis::heavy);
        for (int t = 0; t < 7200; ++t)
            ship.step({});
        pad.trigger(true);
        pad.key(SDL_SCANCODE_4, true, ship, sound);
        ship.step(pad.combat_input(ship));
        expect(ship.player().targeting && !pad.combat_input(ship).confirmStrike,
               "held fire confirmed a strike on entry");
        pad.trigger(false);
        pad.key(SDL_SCANCODE_ESCAPE, true, ship, sound);
        ship.step(pad.combat_input(ship));
        expect(!pad.paused() && !ship.player().targeting && ship.player().core_ready(),
               "Escape must cancel targeting without pausing or spending Core");
        pad.controller(SDL_GAMEPAD_BUTTON_DPAD_DOWN, ship, sound);
        ship.step(pad.combat_input(ship));
        pad.trigger(true);
        const auto strike = pad.combat_input(ship);
        expect(strike.confirmStrike && !strike.fire && strike.strikeX == ship.player().strikePoint.x &&
                   strike.strikeZ == ship.player().strikePoint.z,
               "confirm the displayed strike location");
        ship.step(strike);
        expect(!ship.player().targeting && !ship.player().core_ready() &&
                   !pad.combat_input(ship).fire,
               "confirmation must not fire the primary on return");
        ship.deploy(Chassis::pilot);
        pad.clear();
        pad.physical(SDL_SCANCODE_Q, true, ship, sound);
        expect(pad.consume().ability[0] && !pad.consume().ability[0], "single pilot Q press");
        pad.range_down(true, 1000, ship);
        pad.range_down(false, 1299, ship);
        const auto tap = pad.consume();
        expect(tap.ability[0] && tap.weapon < 0, "range hero tap");
        pad.range_down(true, 2000, ship);
        pad.range_down(false, 2300, ship);
        const auto hold = pad.consume();
        expect(!hold.ability[0] && hold.weapon == 3, "range slot four hold");
        pad.range_down(true, 3000, ship);
        pad.clear();
        pad.range_down(false, 3070, ship);
        expect(!pad.consume().ability[0], "cancelled range press");
    }
    for (int i = 0; i < pilotSlots; ++i) {
        keys.key(pilotSlotKeys[i], true, game, sound);
        game.step(keys.consume());
        if (game.player().selected != i)
            throw std::runtime_error("pilot slot key");
    }
}

void ControlReplay::check_weapons_and_flight() {
    // Verify the submitted picture as well as the zoom. A lowered or offset
    // model with the hip crosshair left on top must fail this replay.
    const auto checkSight = [&](bool aimed) {
        auto cam = game.camera();
        birch::DrawList scene, alpha, ui, fg;
        draw_game(game, cam, scene, alpha, ui, fg, renderer.width(), renderer.height());
        const auto atCenter = [&](const birch::DrawList &list) {
            return std::ranges::any_of(list.vertices, [&](const birch::DrawVertex &v) {
                return std::abs(v.position.x - renderer.width() * .5F) < 6 &&
                       std::abs(v.position.y - renderer.height() * .5F) < 3;
            });
        };
        const bool shotgun = game.player().selected == model2097Slot;
        const auto &gun = pilot_gun(game.player().selected);
        const bool cyanDot = game.player().selected == railDmrSlot ||
                             game.player().selected == lightARSlot || game.player().selected == f303bSlot;
        if (atCenter(ui) != (!aimed && !shotgun) || (aimed && !cyanDot && !atCenter(fg)))
            throw std::runtime_error("pilot sight/crosshair alignment");
        if (aimed && cyanDot) {
            // Exclude the matching weapon accents at model depth and the translucent halo.
            float left = static_cast<float>(renderer.width()), right = 0;
            float top = static_cast<float>(renderer.height()), bottom = 0;
            for (const auto &v : fg.vertices) {
                if (v.position.z != 0.F || v.color != gun.shot.color)
                    continue;
                left = std::min(left, v.position.x);
                right = std::max(right, v.position.x);
                top = std::min(top, v.position.y);
                bottom = std::max(bottom, v.position.y);
            }
            const auto readable = [&](float size) {
                return size >= renderer.height() * .0045F && size <= renderer.height() * .0055F;
            };
            expect(std::abs(left + right - renderer.width()) <= 2.F &&
                       std::abs(top + bottom - renderer.height()) <= 2.F &&
                       readable(right - left) && readable(bottom - top),
                   "cyan sight color, size or alignment");
        }
        if (aimed && gun.sight == PilotSight::prism) {
            const bool chevron = std::ranges::any_of(fg.vertices, [](const auto &v) {
                return v.color == Color{1.F, .20F, .06F, 1.F};
            });
            expect(chevron == (gun.shot.id == WeaponId::chargeRifle), "prism sight chevron");
        }
        if (shotgun) {
            // Sample the middle of every dash and gap at the projected spread radius.
            constexpr float pi = std::numbers::pi_v<float>;
            const Vec3 center{renderer.width() * .5F, renderer.height() * .5F, 0};
            const float radius = center.y * pilot_gun(model2097Slot).shot.radius /
                                 std::tan(cam.fov_deg * pi / 360.F);
            const auto covered = [&](Vec3 point) {
                for (size_t n = 0; n + 2 < ui.vertices.size(); n += 3) {
                    const auto a = ui.vertices[n].position - point;
                    const auto b = ui.vertices[n + 1].position - point;
                    const auto c = ui.vertices[n + 2].position - point;
                    if (cross(b - a, c - a).z > 0 && cross(a, b).z >= -.001F &&
                        cross(b, c).z >= -.001F && cross(c, a).z >= -.001F)
                        return true;
                }
                return false;
            };
            for (int n = 0; n < 2 * scatterPellets; ++n) {
                const float angle = n * pi / scatterPellets;
                const auto point = center + Vec3{std::cos(angle), std::sin(angle), 0} * radius;
                expect(covered(point) == (!aimed && n % 2 == 0), "Model 2097 dashed crosshair");
            }
        }
    };
    for (int i = 0; i < pilotSlots; ++i) {
        deploy(SDL_SCANCODE_5);
        game.start_gauntlet(); // Keep the sight and reload replay free of incoming fire.
        checkSight(false);
        tap(pilotSlotKeys[i]);
        sendButton(SDL_BUTTON_RIGHT, true);
        for (int t = 0; t < 55; ++t)
            tick();
        constexpr float halfRad = .008726646F;
        const float zoom =
            std::tan(game.viewFov * halfRad) / std::tan(game.camera().fov_deg * halfRad);
        if (game.player().selected != i || game.camera().fov_deg >= 72.F ||
            std::abs(zoom - pilot_gun(i).magnification) > .01F)
            throw std::runtime_error("SDL pilot switch/focus");
        const auto &gun = pilot_gun(i);
        const bool optic = gun.sight != PilotSight::launcher;
        checkSight(optic);
        if (i == model2097Slot)
            snap("model2097-irons");
        if (i == f303bSlot)
            snap("f303b-reflex");
        sendButton(SDL_BUTTON_LEFT, true);
        if (i == chargeRifleSlot)
            for (int t = 0; t < chargeTicks; ++t)
                tick();
        sendButton(SDL_BUTTON_LEFT, false);
        if (i != chargeRifleSlot)
            tick();
        if (i == 6) {
            // the test deck has no airborne lock candidates.
            if (game.sounds().primary || game.player().ammo != game.magazine() ||
                game.player().lockTicks)
                throw std::runtime_error("Sparrow fired without a lock");
            sendButton(SDL_BUTTON_RIGHT, false);
            tick();
            continue;
        }
        if (!game.sounds().primary || game.player().ammo != game.magazine() - 1)
            throw std::runtime_error("SDL pilot fire");
        checkSight(optic);
        if (gun.shot.id == WeaponId::sniper) {
            for (int t = 0; t < gun.shot.cooldownTicks / 2; ++t)
                tick();
            checkSight(true);
            snap("sniper-aimed-bolt");
        }
        if (i == pistolSlot) {
            // Real SDL motion can arrive on a render frame without a simulation step.
            const auto &p = game.player();
            const float scale =
                std::tan(game.camera().fov_deg * halfRad) / std::tan(game.viewFov * halfRad);
            const auto kicked = game.camera().axes().forward;
            mouse(p.yaw - p.aimDrift / scale, p.pitch - p.aimKick / scale);
            events(keys, game, sound, renderer, prefs);
            const auto preview = game.camera(keys.pending_input()).axes().forward;
            expect(length(preview - kicked) > .01F, "pilot SDL look preview missing");
            tick();
            expect(length(game.camera().axes().forward - preview) < .0001F &&
                       !keys.pending.yawDelta && !keys.pending.pitchDelta,
                   "pilot SDL correction changed or repeated on commit");
        }
        tap(SDL_SCANCODE_R);
        tick();
        if (!game.player().reloadTicks)
            throw std::runtime_error("SDL pilot reload press");
        for (int t = 0; t < game.reload_duration(); ++t) {
            tick();
            if (t == 30)
                checkSight(false);
        }
        if (game.player().ammo != game.magazine())
            throw std::runtime_error("SDL pilot reload completion");
        sendButton(SDL_BUTTON_RIGHT, false);
        tick();
    }
    deploy(SDL_SCANCODE_4);
    sendKey(SDL_SCANCODE_LALT, true);
    events(keys, game, sound, renderer, prefs);
    if (!keys.consume().freeLook || !keys.consume().freeLook)
        throw std::runtime_error("Dart free look must be held");
    sendKey(SDL_SCANCODE_LALT, false);
    sendKey(SDL_SCANCODE_LCTRL, true);
    events(keys, game, sound, renderer, prefs);
    const auto descend = keys.consume();
    if (descend.lift != -1 || descend.freeLook)
        throw std::runtime_error("SDL Ctrl must descend, Alt release must exit free look");
    sendKey(SDL_SCANCODE_LCTRL, false);
    sendKey(SDL_SCANCODE_W, true);
    sendKey(SDL_SCANCODE_SPACE, true);
    // Steer before the faster jet reaches the test deck's automatic gate turn.
    for (int t = 0; t < 68; ++t)
        tick();
    if (game.player().flight.grounded || game.player().flight.position.y < 3.F)
        throw std::runtime_error("SDL takeoff");
    sendKey(SDL_SCANCODE_SPACE, false);
    sendKey(SDL_SCANCODE_W, false);
    sendKey(SDL_SCANCODE_D, true);
    for (int t = 0; t < 16; ++t)
        tick();
    if (game.player().flight.bank > -.2F)
        throw std::runtime_error("SDL bank");
    sendKey(SDL_SCANCODE_D, false);
    tap(SDL_SCANCODE_V);
    tick();
    if (!game.player().firstPerson)
        throw std::runtime_error("SDL aircraft cockpit");
    tap(SDL_SCANCODE_V);
    tick();
    snap("dart-cruise");
    const float oldYaw = game.player().yaw;
    mouse(oldYaw + .46F, -.20F);
    events(keys, game, sound, renderer, prefs);
    const auto preview = game.camera(keys.pending_input());
    const auto direction = normalized(preview.target - preview.eye);
    expect(game.player().yaw == oldYaw &&
               std::abs(std::remainder(std::atan2(direction.x, -direction.z) - oldYaw - .46F,
                                       6.2831853F)) < .0001F &&
               std::abs(direction.y - std::sin(-.20F)) < .0001F,
           "SDL mouse preview between flight ticks");
    tick();
    expect(keys.pending.yawDelta == 0.F && keys.pending.pitchDelta == 0.F,
           "SDL flight preview repeated mouse travel");
    sendButton(SDL_BUTTON_LEFT, true);
    for (int n = 0; n < 4; ++n)
        tick();
    sendButton(SDL_BUTTON_LEFT, false);
    expect(game.player().ammo == game.magazine() - 1, "SDL Sunbolt");
    snap("dart-gun");
    tap(SDL_SCANCODE_1);
    tap(SDL_SCANCODE_5);
    tap(SDL_SCANCODE_C);
    for (int n = 0; n < 9; ++n)
        tick();
    expect(game.player().cooldown[1] && game.player().flareTicks && game.player().lurch.active,
           "SDL missile, flare or sonic boom");
    snap("dart-boom");
    deploy(SDL_SCANCODE_2);
    sendKey(SDL_SCANCODE_D, true);
    sendKey(SDL_SCANCODE_C, true);
    for (int n = 0; n < 20; ++n)
        tick();
    expect(game.player().feet.x < -5 && !game.player().lurch.active &&
               game.player().lurch.stamina / Lurch::charge == 1,
           "SDL one lurch per press");
    sendKey(SDL_SCANCODE_D, false);
    sendKey(SDL_SCANCODE_C, false);
}

void ControlReplay::check_weapon_feedback() {
    const auto feedback = [&](int slot, const std::string &name, int rounds = 1) {
        tap(SDL_SCANCODE_G);
        tick();
        tap(pilotSlotKeys[slot]);
        mouse(0, .26F);
        for (int j = 0; j < 40; ++j)
            tick();
        const auto before = game.camera();
        Sound mix(birch::path_from_utf8(SDL_GetBasePath()) / "bittitan-foundry-assets", false);
        std::vector<float> pcm;
        auto collect = [&] {
            mix.step(game);
            std::array<float, 1600> block{};
            mix.render(block);
            pcm.insert(pcm.end(), block.begin(), block.end());
        };
        for (int j = 0; j < 8; ++j) {
            tick();
            collect();
        }
        sendButton(SDL_BUTTON_LEFT, true);
        if (slot == chargeRifleSlot) {
            for (int t = 1; t < chargeTicks; ++t) {
                tick();
                collect();
            }
            snap(name + "-charging");
        }
        tick();
        collect();
        const auto count = slot == model2097Slot ? scatterPellets : 1;
        expect(game.sounds().primary && game.tracers().size() == size_t(count),
               "first visible round");
        auto after = game.camera();
        const float kick = std::asin(normalized(after.target - after.eye).y) -
                           std::asin(normalized(before.target - before.eye).y);
        const auto &tracer = game.tracers().front();
        auto [a, b] = tracer.segment();
        if (slot == chargeRifleSlot)
            expect(tracer.trail == Trail::beam && length(b - course::anchors.front()) < 1.5F,
                   "laser crossed the grapple anchor");
        else if (slot == railDmrSlot || slot == f303bSlot)
            expect(tracer.speed == 72.F && tracer.drop == 0 && tracer.drag == 0 &&
                       tracer.long_trail() && length(a - tracer.from) < .001F && length(b - a) > 15.F,
                   "Rail weapon straight launch and luminous trail");
        else
            expect(length(a - tracer.from) > 15.F && tracer.speed >= 20.F && length(b - a) < 1.2F &&
                       length(b - a) > .25F && tracer.width > .02F,
                   "short first-frame tracer");
        snap(name + "-first-shot");
        const int burst = pilot_gun(slot).shot_tick(rounds - 1);
        for (int j = 0; j < burst + 45; ++j) {
            if (j == burst)
                sendButton(SDL_BUTTON_LEFT, false);
            tick();
            collect();
            if (slot == railDmrSlot && (j == 7 || j == 18))
                snap(j == 7 ? "dmr-recharging" : "dmr-ready");
            if (slot == model2097Slot && j == 21)
                snap(name + "-pump");
            if (slot == f303bSlot && (j == 4 || j == 12))
                snap(j == 4 ? "f303b-burst" : "f303b-recharging");
        }
        expect(game.player().ammo == game.magazine() - rounds, "pilot sound replay shot count");
        expect(game.player().aimKick < .001F && game.player().aimDrift < .001F,
               "aim did not recover");
        const auto peak =
            std::abs(*std::ranges::max_element(pcm, {}, [](float s) { return std::abs(s); }));
        expect(peak > .31F && peak < .99F, "mixed pilot shot level");
        if (!evidence.empty()) {
            std::ofstream file(evidence / (name + ".f32"), std::ios::binary);
            file.write(reinterpret_cast<const char *>(pcm.data()),
                       static_cast<std::streamsize>(pcm.size() * sizeof(float)));
            expect(bool(file), "audio evidence write");
        }
        std::cout << "PASS " << name << " aim impulse " << kick << " rad, mixer peak " << peak
                  << "\n";
        return kick;
    };
    const auto arKick = feedback(0, "ar", 6);
    expect(feedback(heavyARSlot, "heavy-ar", 5) > arKick * 1.3F, "heavy AR kick");
    expect(feedback(lightARSlot, "light-ar", 7) < arKick, "light AR low energy recoil");
    expect(feedback(xm64Slot, "xm64", 8) < arKick * .6F, "XM64 Compact recoil");
    expect(feedback(model2097Slot, "model2097") > arKick * 2.F, "Model 2097 recoil");
    expect(feedback(f303bSlot, "f303b", 3) < arKick, "F-303B burst recoil");
    feedback(chargeRifleSlot, "charge-rifle");
    feedback(1, "smg", 9);
    feedback(3, "lmg", 6);
    auto sniper = feedback(2, "sniper"), dmr = feedback(4, "dmr");
    expect(sniper > dmr * 1.35F && dmr > .055F && sniper < .13F, "sniper/DMR feedback order");
    // Initial and burst frames on both levels, with the projectiles in camera view.
    for (bool training : {true, false}) {
        if (training) {
            tap(SDL_SCANCODE_G);
            tick();
        } else
            deploy(SDL_SCANCODE_5);
        mouse(0, .12F);
        tick();
        sendButton(SDL_BUTTON_LEFT, true);
        tick();
        snap(training ? "training-discharge" : "mission-discharge");
        const auto cadence = pilot_gun(0).shot.cooldownTicks;
        for (int i = 0; i < cadence; ++i)
            tick();
        sendButton(SDL_BUTTON_LEFT, false);
        const auto &traces = game.tracers();
        expect(game.sounds().primary && !traces.empty() &&
                   game.player().ammo == game.magazine() - 2 && traces.back().age == 0,
               "second fast shot missing");
        snap(training ? "training-burst" : "mission-burst");
    }
}

void ControlReplay::check_pause_and_settings() {
    deploy(SDL_SCANCODE_2);
    sendButton(SDL_BUTTON_LEFT, true);
    sendButton(SDL_BUTTON_LEFT, false);
    tick();
    const auto before = game.player();
    const auto savedTick = game.tick(), savedKills = game.kills();
    const auto savedEnemy = game.defenders().front();
    tap(SDL_SCANCODE_ESCAPE);
    tick();
    expect(keys.menu.page == Screen::pause, "Escape failed to pause");
    snap("pause");
    // Exercise the pause entry and the same scaled hit targets at both replay sizes.
    auto &menu = keys.menu;
    menu.online = menu.downtown = true;
    tap(SDL_SCANCODE_UP);
    tick();
    snap("online-pause");
    tap(SDL_SCANCODE_UP);
    tap(SDL_SCANCODE_RETURN);
    tick();
    expect(menu.confirming_exit() && menu.request == PauseMenu::Request::none,
           "pause disconnected without confirmation");
    snap("leave-match");
    const auto dialog = stock::menu_layout(renderer, 2, stock::dialogStep);
    const float dialogX = dialog.left() + 30 * dialog.scale;
    const float leaveY = dialog.rowTop(1) + dialog.rowHeight() * .5F;
    point(dialogX, dialog.rowTop(1) - dialog.scale, true);
    point(dialogX, leaveY, true, 2);
    expect(menu.confirming_exit() && menu.request == PauseMenu::Request::none,
           "gap or double click confirmed leave");
    point(dialogX, dialog.rowTop(0) + dialog.rowHeight() * .5F, true);
    expect(!menu.confirming_exit() && menu.card_focus() == 4 &&
               menu.request == PauseMenu::Request::none,
           "Stay did not restore the pause selection");
    menu.hosting = true;
    tap(SDL_SCANCODE_RETURN);
    tick();
    expect(menu.confirming_exit() && menu.request == PauseMenu::Request::none,
           "host ended the session without confirmation");
    point(dialogX, leaveY, false);
    snap("end-session");
    point(dialogX, leaveY, true);
    expect(!menu.confirming_exit() && menu.request == PauseMenu::Request::leave && keys.running,
           "confirmed end session did not request a disconnect");
    menu.request = {};
    menu.hosting = false;
    tap(SDL_SCANCODE_DOWN);
    tap(SDL_SCANCODE_DOWN);
    tap(SDL_SCANCODE_DOWN);
    tap(SDL_SCANCODE_DOWN);
    tap(SDL_SCANCODE_RETURN);
    tick();
    expect(menu.page == Screen::loadout, "pause loadout entry");
    snap("loadout");
    const auto pointer = [&](float x, float y, bool click) {
        const float s = std::min(renderer.width() / 814.F, renderer.height() / 628.F);
        const float px = renderer.width() * .5F + (x - 376.F) * s;
        const float py = renderer.height() * .5F + (y - 293.F) * s;
        point(px, py, click);
    };
    pointer(595, 82, true);
    expect(menu.loadout.dropdown == 0, "primary dropdown");
    snap("loadout-options");
    pointer(477, 201, true);
    pointer(286, 300, false);
    expect(menu.loadout.draft.primary == 1 && menu.loadout.distance == 10,
           "SMG selection or damage graph coordinate");
    snap("loadout-smg");
    pointer(40, 154, true);
    pointer(553, 73, true);
    pointer(469, 284, true);
    expect(menu.loadout.draft.anti == sideWinderSlot, "anti-Titan dropdown");
    snap("loadout-anti");
    pointer(52, 213, true);
    snap("loadout-pistol");
    pointer(46, 273, true);
    snap("loadout-grenade");
    pointer(595, 82, true);
    expect(menu.loadout.dropdown == 0, "grenade dropdown");
    snap("loadout-ordnance-options");
    pointer(477, 201, true);
    expect(menu.loadout.draft.ordnance == Loadout::smokeSlot &&
               menu.loadout.draft.anti == sideWinderSlot, "smoke dropdown changed anti-Titan slot");
    snap("loadout-smoke");
    pointer(595, 82, true);
    pointer(477, 241, true);
    expect(menu.loadout.draft.ordnance == Loadout::empSlot, "EMP dropdown");
    snap("loadout-emp");
    pointer(595, 82, true);
    pointer(477, 281, true);
    expect(menu.loadout.draft.ordnance == Loadout::stickySlot, "sticky dropdown");
    snap("loadout-sticky");
    pointer(69, 333, true);
    pointer(480, 317, true);
    expect(menu.loadout.draft.hero == Hero::pyro && menu.loadout.draft.ordnance == Loadout::stickySlot,
           "hero selection changed ordnance");
    snap("loadout-hero");
    pointer(69, 393, true);
    expect(menu.page == Screen::play && menu.submit < 0, "Back submitted the draft");
    menu.edit_loadout(game.match());
    expect(menu.loadout.draft.primary == 0 && menu.loadout.tab == 0 &&
               menu.loadout.draft.ordnance == Loadout::fragSlot,
           "reopening the editor kept discarded changes");
    pointer(595, 82, true);
    pointer(477, 441, true);
    expect(menu.loadout.draft.primary == xm64Slot, "XM64 Compact dropdown");
    snap("loadout-xm64");
    pointer(595, 82, true);
    pointer(477, 481, true);
    pointer(278, 300, false);
    expect(menu.loadout.draft.primary == model2097Slot && menu.loadout.distance == 8,
           "Model 2097 dropdown and close-range graph");
    snap("loadout-model2097");
    pointer(595, 82, true);
    pointer(477, 521, true);
    expect(menu.loadout.draft.primary == f303bSlot, "F-303B dropdown");
    snap("loadout-f303b");
    pointer(638, 553, true);
    expect(menu.page == Screen::play && Loadout::unpack(menu.submit).primary == f303bSlot,
           "pointer confirmation lost the selection");
    menu.submit = -1;
    menu.online = menu.downtown = false;
    menu.open(Screen::pause);
    std::cout << "PASS pause loadout, weapon dropdowns, graph pointer and cancel\n";
    tap(SDL_SCANCODE_DOWN);
    tap(SDL_SCANCODE_RETURN);
    tick();
    expect(keys.menu.page == Screen::settings, "settings unavailable");
    snap("settings");
    tap(SDL_SCANCODE_F8);
    tick();
    expect(menu.confirming_exit() && keys.running, "settings quit bypassed confirmation");
    tap(SDL_SCANCODE_ESCAPE);
    tick();
    expect(menu.page == Screen::settings && !menu.confirming_exit() && keys.running,
           "quit cancel left settings");
    tap(SDL_SCANCODE_DOWN); // Graphics
    tap(SDL_SCANCODE_RIGHT);
    for (int i = 0; i < 3; ++i)
        tap(SDL_SCANCODE_DOWN);
    tap(SDL_SCANCODE_RETURN);
    tick();
    snap("lighting-options");
    tap(SDL_SCANCODE_DOWN);
    tap(SDL_SCANCODE_RETURN);
    tap(SDL_SCANCODE_DOWN);
    tap(SDL_SCANCODE_RETURN);
    tap(SDL_SCANCODE_UP);
    tap(SDL_SCANCODE_RETURN);
    tick();
    expect(prefs.current.settings.enhancedLighting && prefs.current.settings.contactLevel == 1,
           "Ultra lighting and light contact shading");
    snap("lighting-ultra");
    if (!evidence.empty() && renderer.graphics_status().depthSupported)
        expect(renderer.graphics_status().active.contactOcclusion == .45F,
               "lighting selection did not reach the renderer");
    tap(SDL_SCANCODE_RETURN);
    tap(SDL_SCANCODE_DOWN);
    tap(SDL_SCANCODE_RETURN);
    tap(SDL_SCANCODE_UP);
    tap(SDL_SCANCODE_RETURN);
    tap(SDL_SCANCODE_UP);
    tap(SDL_SCANCODE_RETURN);
    tap(SDL_SCANCODE_LEFT);
    tap(SDL_SCANCODE_UP); // Display
    tick();
    expect(!prefs.current.settings.enhancedLighting && prefs.current.settings.contactLevel == 2,
           "return to standard lighting");
    std::cout << "PASS Ultra lighting, contact shading and Standard reset\n";
    tap(SDL_SCANCODE_RIGHT);
    tap(SDL_SCANCODE_DOWN);
    tap(SDL_SCANCODE_RETURN);
    tap(SDL_SCANCODE_DOWN);
    tap(SDL_SCANCODE_RETURN);
    tick();
    expect(prefs.current.settings.target == 1, "stock frame cap selection");
    tap(SDL_SCANCODE_DOWN);
    tap(SDL_SCANCODE_RETURN);
    tap(SDL_SCANCODE_HOME);
    tap(SDL_SCANCODE_RETURN);
    tick();
    expect(game.viewFov != defaults().fov, "FOV preference not applied to gameplay");
    tap(SDL_SCANCODE_L);
    tap(SDL_SCANCODE_HOME);
    tap(SDL_SCANCODE_RETURN);
    tick();
    expect(prefs.current.settings.mouseSensitivity == 10, "mouse sensitivity choice");
    tap(SDL_SCANCODE_K);
    tick();
    expect(keys.menu.bindings.active, "key bindings page");
    snap("bindings");
    tap(SDL_SCANCODE_LEFT);
    for (int i = 0; i < 5; ++i)
        tap(SDL_SCANCODE_DOWN);
    tap(SDL_SCANCODE_RIGHT);
    tap(SDL_SCANCODE_UP);
    tap(SDL_SCANCODE_RETURN);
    tap(SDL_SCANCODE_J);
    tick();
    expect(menu.bindings.translate(SDL_SCANCODE_J) == SDL_SCANCODE_BACKSLASH,
           "last binding page did not edit slot 15");
    snap("bindings-slots");
    const MenuSheet bindingSheet(renderer, 8);
    const auto railX = bindingSheet.body.x - 90 * bindingSheet.s;
    point(railX, bindingSheet.rail.rowTop(6) + 10 * bindingSheet.s, true);
    expect(prefs.current.keyBindings.empty() &&
               menu.bindings.translate(SDL_SCANCODE_BACKSLASH) == SDL_SCANCODE_BACKSLASH,
           "reset bindings by mouse");
    point(railX, bindingSheet.rail.rowTop(0) + 10 * bindingSheet.s, false);
    point(bindingSheet.body.left() + 10 * bindingSheet.s,
          bindingSheet.body.rowTop(0) + 10 * bindingSheet.s, true);
    tap(SDL_SCANCODE_ESCAPE);
    tick();
    expect(menu.bindings.active && prefs.current.keyBindings.empty(), "cancel binding by pointer");
    tap(SDL_SCANCODE_RETURN);
    tap(SDL_SCANCODE_R);
    tap(SDL_SCANCODE_RETURN);
    tick();
    KeyBindings restored;
    restored.restore(prefs.current.keyBindings);
    expect(restored.translate(SDL_SCANCODE_R) == SDL_SCANCODE_W &&
               restored.translate(SDL_SCANCODE_W) == SDL_SCANCODE_R &&
               keys.menu.bindings.prompts.reload == "W",
           "remap, conflict swap and persistence");
    // Old layouts may already use a newly added weapon's default key.
    for (int count : {19, 25, 27, 28, 31, 32, 33, 34}) {
        auto oldMap = prefs.current.keyBindings;
        size_t end = 0;
        for (int i = 0; i < count; ++i)
            end = oldMap.find(',', end) + 1;
        oldMap.resize(end);
        const Key used = count == 19   ? SDL_SCANCODE_N
                         : count == 25 ? SDL_SCANCODE_8
                         : count == 27 ? SDL_SCANCODE_0
                         : count == 31 ? SDL_SCANCODE_LEFTBRACKET
                         : count == 32 ? SDL_SCANCODE_RIGHTBRACKET
                         : count == 33 ? SDL_SCANCODE_H
                         : count == 34 ? SDL_SCANCODE_BACKSLASH
                                       : SDL_SCANCODE_MINUS;
        oldMap.replace(0, oldMap.find(','), std::to_string(used));
        restored.restore(oldMap);
        restored.refresh(prefs.current.settings);
        expect(restored.translate(used) == SDL_SCANCODE_W &&
                   restored.translate(SDL_SCANCODE_W) == SDL_SCANCODE_R &&
                   (count == 19   ? restored.prompts.night != "N"
                    : count == 25 ? restored.prompts.slots[heavyARSlot] != "8"
                    : count == 27 ? restored.prompts.slots[pistolSlot] != "0"
                    : count == 31 ? restored.prompts.slots[xm64Slot] != "["
                    : count == 32 ? restored.prompts.slots[model2097Slot] != "]"
                    : count == 33 ? restored.prompts.smoke != "H"
                    : count == 34 ? restored.prompts.slots[f303bSlot] != "\\"
                                  : restored.prompts.slots[lightARSlot] != "-"),
               "legacy bindings migrated without duplicate shortcuts");
    }
    tap(SDL_SCANCODE_ESCAPE);
    tap(SDL_SCANCODE_DELETE);
    tap(SDL_SCANCODE_Y);
    tick();
    expect(prefs.current.keyBindings.empty() &&
               keys.menu.bindings.translate(SDL_SCANCODE_R) == SDL_SCANCODE_R &&
               prefs.current.settings.mouseSensitivity == 100,
           "reset preferences and bindings");
    std::cout << "PASS grouped settings, sensitivity, bindings, conflict swap, restore and reset\n";
    tap(SDL_SCANCODE_ESCAPE);
    tick();
    expect(keys.menu.page == Screen::pause && keys.running, "settings back");
    for (int i = 0; i < 40; ++i)
        tick();
    expect(game.tick() == savedTick && game.kills() == savedKills &&
               game.player().feet == before.feet && game.player().ammo == before.ammo &&
               game.player().armor == before.armor &&
               game.defenders().front().id == savedEnemy.id &&
               game.defenders().front().feet == savedEnemy.feet,
           "pause changed live run");
    tap(SDL_SCANCODE_RETURN);
    tick();
    expect(keys.menu.page == Screen::play && game.tick() == savedTick + 1 && keys.running,
           "resume current run");
    tap(SDL_SCANCODE_ESCAPE);
    tick();
    tap(SDL_SCANCODE_ESCAPE);
    tick();
    expect(keys.menu.page == Screen::play && keys.running, "Escape closed game");
    tap(SDL_SCANCODE_ESCAPE);
    tap(SDL_SCANCODE_UP);
    tap(SDL_SCANCODE_UP);
    tap(SDL_SCANCODE_RETURN);
    tap(SDL_SCANCODE_RETURN);
    tick();
    expect(keys.menu.grenadeSlot == Loadout::empSlot && keys.paused(), "pause EMP selector");
    snap("pause-emp");
    tap(SDL_SCANCODE_RETURN);
    tick();
    expect(keys.menu.grenadeSlot == Loadout::stickySlot && keys.paused(), "pause sticky selector");
    snap("pause-sticky");
    tap(SDL_SCANCODE_ESCAPE);
    tick();
    tap(SDL_SCANCODE_ESCAPE);
    tick();
    for (int i = 0; i < 3; ++i)
        tap(SDL_SCANCODE_DOWN);
    tap(SDL_SCANCODE_RETURN);
    tick();
    expect(keys.menu.page == Screen::lobby, "multiplayer entry");
    menu.accountName = "Scout";
    keys.menu.downtownServer = {birch::identity::ServerStatus::State::online, "127.0.0.1:38121", 2,
                                DominationMatch::seats};
    snap("multiplayer");
    tap(SDL_SCANCODE_RIGHT);
    tick();
    expect(menu.card_focus() == 5 && menu.request == PauseMenu::Request::none,
           "featured lobby tile");
    snap("lobby-featured");
    tap(SDL_SCANCODE_DOWN);
    tap(SDL_SCANCODE_DOWN);
    tick();
    expect(menu.card_focus() == 1, "lobby pilot row");
    snap("lobby-name");
    tap(SDL_SCANCODE_RETURN);
    tick();
    expect(keys.menu.editingName, "pilot name editor");
    tap(SDL_SCANCODE_RETURN);
    tick();
    expect(keys.menu.editingName && menu.pilotName == "Pilot", "empty pilot name accepted");
    snap("pilot-name");
    const StartMenu lobby(renderer, menu.start_wheel());
    const auto back = LobbyLayout::tiles[6];
    point(lobby.x + (back.x + 15) * lobby.s, lobby.y + (back.y + 12) * lobby.s, true);
    expect(!menu.editingName && menu.page == Screen::lobby, "Back should cancel the draft");
    tap(SDL_SCANCODE_RETURN);
    SDL_Event name{};
    name.type = SDL_EVENT_TEXT_INPUT;
    name.text.text = "Sky Pilot";
    SDL_PushEvent(&name);
    tap(SDL_SCANCODE_RETURN);
    tap(SDL_SCANCODE_RETURN);
    tick();
    expect(keys.menu.pilotName == "Sky Pilot" && keys.menu.request == PauseMenu::Request::discord,
           "configured server join action");
    keys.menu.request = {};
    menu.accountName.clear();
    keys.menu.downtownServer.state = birch::identity::ServerStatus::State::mismatch;
    tap(SDL_SCANCODE_RETURN);
    tick();
    expect(keys.menu.request == PauseMenu::Request::none, "version mismatch must block sign-in");
    snap("server-error");
    tap(SDL_SCANCODE_DOWN);
    tap(SDL_SCANCODE_RIGHT);
    tap(SDL_SCANCODE_RETURN);
    tick();
    expect(keys.menu.page == Screen::mapPicker && keys.menu.request == PauseMenu::Request::none,
           "host map choice");
    snap("host-map");
    tap(SDL_SCANCODE_UP);
    tap(SDL_SCANCODE_UP);
    tick();
    snap("heavenfall-picker");
    tap(SDL_SCANCODE_RETURN);
    tick();
    expect(menu.request == PauseMenu::Request::host && menu.downtown &&
               menu.launchMap == DominationMatch::Map::heavenfall && !menu.featured,
           "shared Heavenfall host");
    menu.request = {};
    tap(SDL_SCANCODE_ESCAPE);
    for (int i = 0; i < 4; ++i)
        tap(SDL_SCANCODE_UP);
    tap(SDL_SCANCODE_RETURN);
    tick();
    expect(keys.menu.page == Screen::mapPicker && keys.menu.downtown, "opening map choice");
    for (int i = 0; i < 3; ++i)
        tap(SDL_SCANCODE_DOWN);
    tap(SDL_SCANCODE_RETURN);
    tick();
    expect(keys.menu.request == PauseMenu::Request::host && keys.menu.downtown &&
               keys.menu.launchMap == DominationMatch::Map::eden,
           "local Domination menu");
    keys.menu.request = {};
    tap(SDL_SCANCODE_DOWN);
    tap(SDL_SCANCODE_RETURN);
    tick();
    expect(keys.menu.startRange && !keys.paused(), "Firing Range menu entry");
    keys.menu.startRange = false;
    tap(SDL_SCANCODE_ESCAPE);
    tap(SDL_SCANCODE_UP);
    tap(SDL_SCANCODE_RETURN);
    tick();
    expect(keys.running && menu.confirming_exit(), "quit bypassed confirmation");
    snap("quit-confirm");
    tap(SDL_SCANCODE_RETURN);
    tick();
    expect(keys.running && !menu.confirming_exit() && menu.page == Screen::pause,
           "default quit choice must stay paused");
    tap(SDL_SCANCODE_RETURN);
    tap(SDL_SCANCODE_DOWN);
    tap(SDL_SCANCODE_RETURN);
    tick();
    expect(!keys.running, "explicit quit did not exit");
    std::cout << "PASS SDL pause, stock settings, exact frozen run, Resume and "
                 "explicit Quit\n";
}
} // namespace bittitan
