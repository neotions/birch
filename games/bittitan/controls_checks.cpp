#include "control_replay.hpp"
#include "profile_client.hpp"
#include "visuals.hpp"
#include <iostream>
#include <numbers>
#include <stdexcept>

namespace bittitan {
#include "profile_checks.inc"

void ControlReplay::check_start_menu() {
    auto &menu = keys.menu;
    menu.open_start();
    using Status = birch::identity::ServerStatus;
    using Card = StartMenu;
    const Status ready{Status::State::online, "127.0.0.1:38121", 2, DominationMatch::seats};
    menu.downtownServer = menu.assaultServer = ready;
    expect(menu.card_focus() == Card::assault && menu.start_wheel().preview == Card::assault &&
               menu.start_wheel().artwork("Olympus") == map_image("Olympus"),
           "Play should open on Olympus Assault");
    check_profile();
    snap("start");
    tap(SDL_SCANCODE_RIGHT);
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
    tick();
    expect(menu.queue.enabled[0] && !menu.queue.enabled[1], "last map excluded");
    tap(SDL_SCANCODE_DOWN);
    tap(SDL_SCANCODE_RETURN);
    tick();
    expect(menu.queue.all() && menu.request == PauseMenu::Request::none,
           "restore all maps without joining");
    for (auto state : {Status::State::checking, Status::State::offline, Status::State::mismatch,
                       Status::State::helperMismatch, Status::State::online}) {
        menu.downtownServer.state = state;
        menu.downtownServer.players = menu.downtownServer.capacity;
        tap(SDL_SCANCODE_RETURN);
        tick();
        expect(!menu.profile_busy() && menu.profileRequest.empty() &&
                   menu.request == PauseMenu::Request::none,
               "a full or unavailable room prompted for a login");
    }
    snap("server-full");
    menu.downtownServer = ready;
#ifdef _WIN32
    tap(SDL_SCANCODE_RETURN);
    tick();
    expect(menu.page == Screen::queue && menu.profileRequest == "LOGIN" &&
               !menu.editing_pilot() && menu.joinAfterLogin == false &&
               menu.request == PauseMenu::Request::none,
           "guest Domination sign-in");
    snap("join-domination");
    tap(SDL_SCANCODE_ESCAPE);
    tick();
    expect(!menu.joinAfterLogin && !menu.profile_busy() && menu.profileRequest.empty(),
           "cancelled join retained destination");
#endif
    menu.accountName = "Scout";
    tap(SDL_SCANCODE_RETURN);
    tick();
    expect(menu.page == Screen::queue && menu.request == PauseMenu::Request::discord &&
               !menu.onlineAssault && menu.downtown,
           "queue should join Domination");
    tap(SDL_SCANCODE_ESCAPE);
    tick();
    menu.request = {};
    menu.accountName.clear();
    menu.downtown = false;
    const auto pad = [&](SDL_GamepadButton button) { tap(stock::gamepad_key(button, true, true)); };
    pad(SDL_GAMEPAD_BUTTON_SOUTH);
    tick();
    const StartMenu layout(renderer, menu.start_wheel());
    const auto queuePoint = [&](float x, float y, bool activate, Uint8 clicks = 1) {
        point(layout.x + x * layout.s, layout.y + y * layout.s, activate, clicks);
    };
    queuePoint(PauseMenu::MapQueue::box(0).w + 8, 220, true);
    expect(menu.queue.all() && menu.card_focus() == PauseMenu::MapQueue::play,
           "queue gap activated");
    for (int i = 0; i < PauseMenu::MapQueue::count; ++i) {
        const auto box = PauseMenu::MapQueue::box(i);
        queuePoint(box.x + 20, box.y + 30, false);
        expect(menu.page == Screen::queue && menu.card_focus() == i && menu.queue.all(),
               "map preview launched or changed selection");
        birch::DrawList preview;
        menu.draw(preview, renderer, prefs.current, game, menu.bindings.prompts);
        expect(preview.images.size() == DominationMatch::rotation.size() &&
                   preview.backdrop == map_image(DominationMatch::map_name(DominationMatch::rotation[i])),
               "queue preview disagrees with selection");
        queuePoint(box.x + 20, box.y + 30, true);
        queuePoint(box.x + 20, box.y + 30, true, 2);
        expect(!menu.queue.enabled[i], "queue double click activated twice");
        pad(SDL_GAMEPAD_BUTTON_SOUTH);
        tick();
    }
    pad(SDL_GAMEPAD_BUTTON_EAST);
    tick();
    expect(menu.at_start() && menu.card_focus() == Card::domination && menu.queue.all() &&
               menu.request == PauseMenu::Request::none,
           "cancelled queue changed title focus or launched a room");
    std::array<bool, Card::itemCount> visited{};
    expect(Card::navigate(Card::signIn, SDL_SCANCODE_TAB, false) == Card::assault &&
               Card::navigate(Card::assault, SDL_SCANCODE_TAB, false) == Card::domination,
           "multiplayer tab order");
    int tabFocus = Card::home;
    for (int n = 0; n < Card::itemCount; ++n) {
        expect(!visited[tabFocus], "repeated item in title tab order");
        visited[tabFocus] = true;
        const int next = Card::navigate(tabFocus, SDL_SCANCODE_TAB, false);
        expect(Card::navigate(next, SDL_SCANCODE_TAB, true) == tabFocus, "title reverse tab order");
        tabFocus = next;
    }
    expect(tabFocus == Card::home, "title tab order did not wrap");
    std::cout << "PASS queue preview, gaps, double click, status, selection and cancel\n";
    pad(SDL_GAMEPAD_BUTTON_DPAD_LEFT);
    pad(SDL_GAMEPAD_BUTTON_DPAD_DOWN);
    tick();
    menu.update(renderer, prefs.current.settings, game, 1);
    expect(layout.box(Card::assault).left == 0 && layout.box(Card::roam).left == 0 &&
               layout.box(Card::gauntlet).left == 0, "title categories share the left margin");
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
    expect(menu.card_focus() == Card::roam && startPreview().backdropLayers.empty(), "partial wheel input");
    sendScroll(-.5F);
    menu.update(renderer, prefs.current.settings, game, 1. / 60);
    const auto moving = layout.box(Card::gauntlet);
    expect(moving.top > 289 && moving.top < 520 && moving.top == layout.box(Card::range).top &&
               layout.hit(layout.x + (moving.left + 50) * layout.s,
                          layout.y + (moving.top + 20) * layout.s) == Card::gauntlet,
           "animated wheel hit test");
    expect(menu.card_focus() == Card::gauntlet, "wheel training");
    menu.update(renderer, prefs.current.settings, game, .075 - 1. / 60);
    const auto halfway = startPreview();
    expect(halfway.backdrop == map_image("Pilot's Gauntlet") &&
               halfway.backdropLayers.size() == 1 &&
               halfway.backdropLayers[0].slot == map_image("Roam") &&
               std::abs(halfway.backdropLayers[0].opacity - .5F) < .01F,
           "wheel crossfades the previous map into training");
    snap("start-scroll");
    sendScroll(-1);
    const auto interrupted = startPreview();
    expect(interrupted.backdrop == map_image("Olympus") &&
               interrupted.backdropLayers.size() == 2 &&
               interrupted.backdropLayers[0].opacity == 1.F &&
               std::abs(interrupted.backdropLayers[1].opacity - .5F) < .01F,
           "rapid scroll retains the visible mix");
    sendScroll(1);
    menu.update(renderer, prefs.current.settings, game, .16);
    expect(startPreview().backdropLayers.empty() && menu.card_focus() == Card::gauntlet,
           "reverse scroll settles on training");
    snap("start-training");
    scroll(-1);
    expect(menu.card_focus() == Card::assault, "wheel wrap");
    scroll(-1, true);
    expect(menu.card_focus() == Card::gauntlet && menu.at_start(), "reverse wheel wrap");
    scroll(-1);
    snap("start-assault");
    const auto hover = layout.box(Card::domination);
    point(layout.x + (hover.left + 50) * layout.s, layout.y + (hover.top + 30) * layout.s, false);
    expect(menu.card_focus() == Card::domination &&
               menu.start_wheel().artwork("Olympus") == map_image("Downtown") &&
               menu.start_wheel().center == 0 && layout.box(Card::assault).top == hover.top,
           "horizontal multiplayer preview");
    menu.update(renderer, prefs.current.settings, game, .16);
    snap("start-domination");
    scroll(-1);
    expect(menu.card_focus() == Card::miniDeathmatch && menu.at_start(),
           "wheel preserves second column into Death Match Mini");
    menu.update(renderer, prefs.current.settings, game, .16);
    expect(startPreview().backdrop == map_image("Uplink"), "Death Match Mini Uplink backdrop");
    pad(SDL_GAMEPAD_BUTTON_DPAD_LEFT);
    tick();
    menu.update(renderer, prefs.current.settings, game, .16);
    expect(menu.card_focus() == Card::roam && menu.at_start(), "horizontal solo selection to Roam");
    snap("start-roam");
    const auto preview = startPreview();
    expect(preview.backdrop && preview.backdrop == map_image("Roam"), "Roam backdrop");
    expect(preview.blurRegions.size() == 2 && !preview.blurRegions.front().fadeRight &&
               preview.blurRegions.front().w >= renderer.width() * .25F &&
               preview.blurRegions.front().w == preview.blurRegions.back().x &&
               preview.blurRegions.back().fadeRight &&
               preview.blurRegions.back().x + preview.blurRegions.back().w == renderer.width(),
           "title backdrop stays blurred on the left before fading to sharp");
    pad(SDL_GAMEPAD_BUTTON_DPAD_LEFT);
    tick();
    menu.update(renderer, prefs.current.settings, game, .16);
    const auto fourth = layout.box(Card::demolition);
    expect(menu.card_focus() == Card::demolition && menu.at_start() &&
               map_image("Breakers") && startPreview().backdrop == map_image("Breakers") &&
               layout.x + (fourth.left + fourth.width) * layout.s <= layout.w,
           "Solo wraps to a visible Demolition card with the Breakers preview");
    pad(SDL_GAMEPAD_BUTTON_DPAD_RIGHT);
    tick();
    scroll(-1);
    pad(SDL_GAMEPAD_BUTTON_DPAD_LEFT);
    tick();
    expect(menu.card_focus() == Card::campaign && menu.start_wheel().center == 2,
           "horizontal training selection");
    scroll(0, false, 1);
    expect(menu.card_focus() == Card::gauntlet && menu.start_wheel().center == 2,
           "horizontal wheel selection");
    const auto click = [&](int index, float inset = 12.F) {
        if (!StartMenu::rows[index].group.empty()) {
            scroll(float(menu.start_wheel().center - StartMenu::index(index)));
        }
        const auto a = layout.box(index);
        point(layout.x + (a.left + a.width * .5F) * layout.s, layout.y + (a.top + inset) * layout.s,
              true);
    };
    click(Card::range, -2);
    expect(menu.at_start() && !menu.startRange, "title gap activated a mode");
#ifdef _WIN32
    click(Card::signIn);
    expect(menu.at_start() && !menu.editing_pilot() && menu.profileRequest == "LOGIN",
           "Play must verify Discord before asking for a name");
    snap("discord-start");
    tap(SDL_SCANCODE_ESCAPE);
    tick();
    expect(!menu.profile_busy() && menu.profileRequest.empty() && menu.at_start() &&
               menu.card_focus() == Card::signIn, "cancel login returns to Play");
#endif
    click(Card::level);
    expect(menu.page == Screen::career, "Level tab");
    snap("level-guest");
    tap(SDL_SCANCODE_ESCAPE);
    tick();
    ClassDatabase db({});
    menu.presets.db = db.db;
    click(Card::classes);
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
            clickClass(631, 160);
            expect(menu.loadout.dropdown == 0, "editor sidearm choices");
            clickClass(477, 201);
            expect(menu.loadout.draft.sidearm == magnumSlot, "editor Magnum choice");
            snap("edit-class-magnum");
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
    expect(menu.card_focus() == Card::classes, "class return focus");
    menu.presets.slots[1].name = "Scout";
    expect(menu.presets.persist(), "save five classes");
    expect(restored.restore() && restored.selected == 1 && restored.slots[1].name == "Scout" &&
               restored.slots[1].kit.primary == 1,
           "reload confirmed class");
    restored.merge(1, {"Sniper", Loadout{}, 2});
    expect(restored.conflicts[1] && restored.slots[1].name == "Scout", "conflicting remote edit");
    restored.merge(2, {"Assault", Loadout{}, 1});
    expect(restored.slots[2].name == "Assault", "unrelated class must still sync");
    const auto installation = std::string(43, 'A') + ".";
    const auto other = std::string(43, 'B') + ".";
    expect(restored.select_owner(installation + "42") && restored.slots[1].name != "Scout",
           "guest isolation");
    restored.remember(installation + "42");
    expect(restored.restore(other + "42") && restored.owner == "guest" &&
               restored.slots[1].name == "Scout",
           "new server inherited an offline profile");
    expect(restored.restore(installation + "43") && restored.owner == "guest",
           "same server with a different user inherited an offline profile");
    expect(restored.restore(installation + "42") && restored.owner == installation + "42",
           "offline account restore");
    expect(career_level(674999) == 54 && career_level(675000) == 55 &&
               career_level(1000000) == 55 && career_level(threshold(30, true), true) == 30,
           "player and gun level caps");
    menu.accountName = "WWWWWWWWWWWWWWWW";
    menu.careerXP = threshold(24) + 500;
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
    click(Card::signIn);
    expect(menu.page == Screen::career && menu.account_label() == "Scout   Lv. 24" &&
               !menu.profile_busy() && menu.profileRequest.empty(),
           "signed-in profile opens Level without another login");
    tap(SDL_SCANCODE_ESCAPE);
    tick();
    click(Card::level);
    expect(menu.page == Screen::career, "signed-in Level tab");
    snap("level");
    tap(SDL_SCANCODE_LEFT);
    tap(SDL_SCANCODE_RETURN);
    tick();
    expect(menu.at_start(), "Level left wraps to Back");
    click(Card::level);
    const auto backCard = AccountLayout::career(2);
    point(layout.x + (backCard.x + backCard.w * .5F) * layout.s,
          layout.y + (backCard.y + backCard.h * .5F) * layout.s, true);
    expect(menu.at_start(), "Level Back card returns to title");
    tick();
    menu.accountName.clear();
    menu.accountAvatar.reset();
    menu.careerXP = 0;
    menu.presets = {};
    expect(Card::navigate(Card::range, SDL_SCANCODE_RIGHT, false) == Card::campaign,
           "campaign navigation");
    std::cout << "PASS career and class navigation" << std::endl;
    click(Card::campaign);
    expect(menu.startCampaign && menu.startOlympus && menu.page == Screen::play,
           "Heavenfall campaign launch");
    menu.startCampaign = menu.startOlympus = false;
    menu.inStandalone = true;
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
    menu.inStandalone = false;
    std::cout << "PASS Heavenfall launch and exit" << std::endl;
    click(Card::roam);
    expect(menu.startRoam && menu.page == Screen::play && !menu.online &&
               menu.request == PauseMenu::Request::none && menu.profileRequest.empty(),
           "Roam should launch solo without a login");
    menu.startRoam = false;
    menu.inStandalone = true;
    tap(SDL_SCANCODE_ESCAPE);
    pad(SDL_GAMEPAD_BUTTON_DPAD_DOWN);
    pad(SDL_GAMEPAD_BUTTON_DPAD_DOWN);
    pad(SDL_GAMEPAD_BUTTON_SOUTH);
    pad(SDL_GAMEPAD_BUTTON_DPAD_DOWN);
    pad(SDL_GAMEPAD_BUTTON_SOUTH);
    tick();
    expect(menu.at_start() && keys.running, "exit Roam to title");
    menu.inStandalone = false;
    click(Card::range);
    expect(menu.startRange && !menu.quit && menu.request == PauseMenu::Request::none,
           "Firing Range mapped to the wrong action");
    menu.startRange = false;
    menu.open_start();
    click(Card::gauntlet);
    expect(menu.startTraining && !menu.quit, "Pilot's Gauntlet mapped to the wrong action");
    menu.startTraining = false;
    menu.open_start();
    click(Card::settings);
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
    std::cout << "PASS solo and training navigation" << std::endl;
    click(Card::miniDeathmatch);
    expect(menu.startMini && !menu.online && menu.request == PauseMenu::Request::none,
           "Uplink should launch locally without a public join request");
    menu.startMini = false;
    menu.open_start();
    click(Card::demolition);
    expect(menu.startDemolition && menu.page == Screen::play && !menu.startMini && !menu.online &&
               menu.request == PauseMenu::Request::none && menu.profileRequest.empty(),
           "Breakers must launch standalone without a public join or login");
    menu.startDemolition = false;
    menu.inStandalone = true;
    menu.ask_leave();
    pad(SDL_GAMEPAD_BUTTON_DPAD_DOWN);
    pad(SDL_GAMEPAD_BUTTON_SOUTH);
    tick();
    expect(menu.at_start() && menu.request == PauseMenu::Request::none,
           "Leaving standalone results should return to title without a disconnect request");
    menu.inStandalone = false;
    menu.accountName = "Scout";
    click(Card::assault);
    expect(menu.onlineAssault && menu.request == PauseMenu::Request::discord && !menu.startAssault,
           "online Assault did not request a dedicated room");
    menu.request = PauseMenu::Request::none;
    menu.onlineAssault = menu.downtown = false;
    menu.open_start();
    click(Card::localAssault);
    expect(menu.startAssault && !menu.online && menu.request == PauseMenu::Request::none,
           "local Assault launch");
    std::cout << "PASS local Olympus Assault launch" << std::endl;
    menu.startAssault = false;
    {
        Arena mountain(Arena::Layout::assault);
        auto battle = std::make_unique<Game>(mountain, Chassis::pilot);
        Controls local;
        local.menu.inStandalone = true;
        local.menu.open(Screen::play);
        const auto poll = [&] { events(local, *battle, sound, renderer, prefs); };
        tap(SDL_SCANCODE_T);
        poll();
        expect(local.menu.page == Screen::titan && local.menu.cancelTitan == TitanClass::walkers &&
                   !local.menu.titanPoints && !local.pending.callDrop,
               "Assault T must open the earned ground Titan picker");
        tap(SDL_SCANCODE_2);
        poll();
        expect(local.paused() && local.menu.preview < 0, "Unearned Titan selected");
        // Simulate a ready card. The simulation still owns the actual balance.
        local.menu.titanPoints = DominationMatch::cost;
        tap(SDL_SCANCODE_2);
        poll();
        expect(!local.paused() && local.menu.preview == int(Chassis::medium),
               "Assault selected the wrong Titan");
        sendButton(SDL_BUTTON_RIGHT, true);
        poll();
        expect(!local.match_input(*battle).callDrop && local.menu.preview < 0 &&
                   local.deployment < 0, "Aim must cancel Assault drop");
        sendButton(SDL_BUTTON_RIGHT, false);
        tap(SDL_SCANCODE_T);
        poll();
        local.menu.titanPoints = DominationMatch::cost;
        tap(SDL_SCANCODE_2);
        sendButton(SDL_BUTTON_LEFT, true);
        poll();
        const auto order = local.match_input(*battle);
        expect(order.callDrop && !order.fire && local.deployment == int(Chassis::medium) &&
                   local.menu.preview < 0, "Fire must confirm Assault drop without shooting");
        battle->step(order, std::exchange(local.deployment, -1));
        expect(!battle->match().roster[1].owns(), "Stale picker bypassed the meter");
        sendButton(SDL_BUTTON_LEFT, false);
        poll();
        std::cout << "PASS Assault picker, meter, aim cancel and fire confirmation" << std::endl;
    }
    menu.open_start();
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
        const auto pixel = center(i, int(TitanClass::vehicles.size()));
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
    {
        Arena field(Arena::Layout::superflat);
        auto roam = std::make_unique<Game>(field, Chassis::pilot);
        for (bool active : {true, false}) {
            keys.key(SDL_SCANCODE_F9, true, *roam, sound);
            keys.key(SDL_SCANCODE_F9, false, *roam, sound);
            roam->step(keys.combat_input(*roam));
            roam->step(keys.combat_input(*roam));
            if (roam->convoys()[1].mule.active() != active)
                throw std::runtime_error("Roam convoy toggle");
        }
    }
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
        for (const auto goal : {Vec3{0, 0, 15}, Vec3{-5.5F, 0, 15}}) {
            for (int i = 0; i < 600; ++i) {
                const auto delta = goal - ship.player().feet;
                const float distance = std::hypot(delta.x, delta.z);
                if (distance < .22F)
                    break;
                ship.step({.forward = -delta.z / distance, .right = -delta.x / distance});
            }
            for (int i = 0; i < 15; ++i)
                ship.step({});
        }
        expect(ship.bomb_drill().near_site(ship.player().feet), "walk to range bomb");
        pad.controller(SDL_GAMEPAD_BUTTON_RIGHT_STICK, ship, sound);
        expect(pad.combat_input(ship).weapon == -1, "bomb interaction must preserve weapon");
        pad.physical(SDL_SCANCODE_F, true, ship, sound);
        for (int i = 0; i < campus::BombDrill::plantTicks; ++i)
            ship.step(pad.combat_input(ship));
        pad.physical(SDL_SCANCODE_F, false, ship, sound);
        expect(ship.bomb_drill().fuse && !pad.combat_input(ship).interact,
               "held F plants the range charge and release ends interaction");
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
        const bool coloredDot = gun.sight == PilotSight::marksman ||
                                game.player().selected == lightARSlot || game.player().selected == f303bSlot;
        if (atCenter(ui) != (!aimed && !shotgun) || (aimed && !coloredDot && !atCenter(fg)))
            throw std::runtime_error("pilot sight/crosshair alignment");
        if (aimed && coloredDot) {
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
                   "sight dot color, size or alignment");
        }
        if (aimed && (gun.sight == PilotSight::prism || gun.shot.id == WeaponId::chargeRifle)) {
            const bool chevron = std::ranges::any_of(fg.vertices, [](const auto &v) {
                return v.color == Color{1.F, .20F, .06F, 1.F};
            });
            expect(!chevron, "unexpected prism sight chevron");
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
        if (i == chargeRifleSlot) {
            const auto &dmr = pilot_gun(railDmrSlot);
            expect(gun.sight == PilotSight::marksman && gun.sight == dmr.sight &&
                       gun.magnification == dmr.magnification &&
                       gun.shot.color == Color{1.F, .045F, .017F, 1.F},
                   "Charge Rifle must use the Rail DMR optic in red");
            snap("charge-rifle-ads");
        }
        if (i == railDmrSlot)
            snap("rail-dmr-ads");
        if (i == model2097Slot)
            snap("model2097-irons");
        if (i == f303bSlot)
            snap("f303b-reflex");
        if (i == magnumSlot)
            snap("magnum-irons");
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
        if (slot == magnumSlot)
            snap("magnum-idle");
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
            if (slot == magnumSlot && j == 7)
                snap("magnum-index");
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
    const float magnum = feedback(magnumSlot, "magnum");
    expect(magnum > dmr && magnum < dmr * 1.2F, "Magnum kick relative to Rail DMR");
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
    menu.onlineAssault = true;
    menu.open(Screen::play);
    tap(SDL_SCANCODE_ESCAPE);
    tick();
    expect(menu.page == Screen::pause && menu.row_count() == 5 && !menu.team_switch_row(),
           "online Assault pause must have five actions without team switching");
    birch::DrawList assaultPause;
    menu.draw(assaultPause, renderer, prefs.current, game, menu.bindings.prompts);
    tap(SDL_SCANCODE_UP);
    tick();
    expect(menu.card_focus() == 4, "Assault pause did not wrap to Quit");
    assaultPause.clear_geometry();
    menu.draw(assaultPause, renderer, prefs.current, game, menu.bindings.prompts);
    tap(SDL_SCANCODE_ESCAPE);
    events(keys, game, sound, renderer, prefs);
    expect(menu.page == Screen::play && keys.running, "Escape failed to resume online Assault");
    menu.onlineAssault = false;
    menu.open(Screen::pause);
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
    tap(SDL_SCANCODE_RETURN);
    tick();
    expect(menu.confirming_exit() && menu.request == PauseMenu::Request::none,
           "match ended without confirmation");
    point(dialogX, leaveY, false);
    snap("confirm-leave");
    point(dialogX, leaveY, true);
    expect(!menu.confirming_exit() && menu.request == PauseMenu::Request::leave && keys.running,
           "confirmed leave did not request a disconnect");
    menu.request = {};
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
    pointer(595, 82, true);
    pointer(477, 201, true);
    expect(menu.loadout.draft.sidearm == magnumSlot && menu.loadout.draft.anti == sideWinderSlot,
           "sidearm dropdown changed anti-Titan slot");
    snap("loadout-magnum");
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
    tap(SDL_SCANCODE_DOWN);
    tap(SDL_SCANCODE_RETURN); // Lighting detail
    tick();
    snap("lighting-detail");
    tap(SDL_SCANCODE_RETURN); // Preview a lower sun map and cancel.
    tap(SDL_SCANCODE_UP);
    tap(SDL_SCANCODE_ESCAPE);
    tick();
    expect(prefs.current.settings.graphics[stock::sunQuality] == 3,
           "cancelled shadow choice changed graphics");
    for (int i = 0; i < 4; ++i)
        tap(SDL_SCANCODE_DOWN);
    tap(SDL_SCANCODE_RETURN); // Advanced
    tap(SDL_SCANCODE_DOWN);
    tap(SDL_SCANCODE_RETURN); // Ray samples
    tap(SDL_SCANCODE_UP);
    tap(SDL_SCANCODE_RETURN);
    tick();
    expect(prefs.current.settings.graphics[stock::airSteps] == 3 &&
               prefs.current.settings.graphics[stock::airLights] == 4 &&
               prefs.current.settings.lighting_index() == -1,
           "custom settings preserve other limits");
    snap("lighting-advanced");
    for (int i = 0; i < 4; ++i)
        tap(SDL_SCANCODE_DOWN);
    tap(SDL_SCANCODE_RETURN); // Advisor
    tick();
    snap("lighting-advisor");
    tap(SDL_SCANCODE_ESCAPE);
    tap(SDL_SCANCODE_ESCAPE);
    for (int i = 0; i < 3; ++i)
        tap(SDL_SCANCODE_DOWN);
    tap(SDL_SCANCODE_RETURN);
    tap(SDL_SCANCODE_DOWN);
    tap(SDL_SCANCODE_RETURN); // Reset to Ultra from Custom.
    tap(SDL_SCANCODE_DOWN);
    tap(SDL_SCANCODE_RETURN);
    tap(SDL_SCANCODE_UP);
    tap(SDL_SCANCODE_RETURN);
    tick();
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
    expect(menu.bindings.translate(SDL_SCANCODE_J) == SDL_SCANCODE_SEMICOLON,
           "last binding page did not edit slot 16");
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
    for (int count : {19, 25, 27, 28, 31, 32, 33, 34, 35}) {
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
                         : count == 35 ? SDL_SCANCODE_SEMICOLON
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
                    : count == 35 ? restored.prompts.slots[magnumSlot] != ";"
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
    expect(menu.confirming_exit() && menu.request == PauseMenu::Request::none,
           "return to title should confirm instead of opening a private lobby");
    tap(SDL_SCANCODE_ESCAPE);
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
