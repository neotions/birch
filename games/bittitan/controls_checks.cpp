#include "control_replay.hpp"
#include "visuals.hpp"
#include <iostream>
#include <stdexcept>

namespace bittitan {
void ControlReplay::check_start_menu() {
    auto &menu = keys.menu;
    menu.open_start();
    snap("start");
    tap(SDL_SCANCODE_RETURN);
    tick();
    expect(menu.page == Screen::lobby && menu.card_focus() == 5 && menu.start_backdrop() &&
               menu.request == PauseMenu::Request::none,
           "title should open multiplayer without joining");
    snap("start-lobby");
    tap(SDL_SCANCODE_ESCAPE);
    tap(SDL_SCANCODE_DOWN);
    tap(SDL_SCANCODE_RETURN);
    tick();
    expect(menu.page == Screen::timeOfDay && menu.downtown, "title Domination map selection");
    tap(SDL_SCANCODE_RETURN);
    tick();
    expect(menu.at_start() && menu.request == PauseMenu::Request::host && menu.downtown &&
               !menu.launchMap,
           "title Domination vs AI");
    menu.request = {};
    menu.downtown = false;
    const StartMenu layout(renderer);
    const auto click = [&](float top) {
        SDL_Event e{};
        e.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
        e.button.button = SDL_BUTTON_LEFT;
        e.button.x = layout.x + StartMenu::width * layout.s * .5F;
        e.button.y = layout.y + top * layout.s;
        expect(SDL_PushEvent(&e), "title click");
        tick();
    };
    click(StartMenu::rows[2].top - 2);
    expect(menu.at_start() && !menu.leaveRange, "title gap activated a mode");
    click(StartMenu::rows[2].top + 12);
    expect(menu.request == PauseMenu::Request::host && menu.downtown &&
               menu.launchMap == DominationMatch::Map::heavenfall && !menu.edenPlaylist,
           "title Heavenfall team deathmatch");
    menu.request = {};
    click(StartMenu::rows[3].top + 12);
    expect(menu.page == Screen::timeOfDay, "title City Roam");
    tap(SDL_SCANCODE_ESCAPE);
    tick();
    expect(menu.at_start(), "time back to title");
    click(StartMenu::rows[7].top + 12);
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
        if (atCenter(ui) == aimed || (aimed && !atCenter(fg)))
            throw std::runtime_error("pilot sight/crosshair alignment");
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
        const bool optic = pilot_gun(i).sight != PilotSight::launcher;
        checkSight(optic);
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
        expect(game.sounds().primary && game.tracers().size() == 1, "first visible round");
        auto after = game.camera();
        const float kick = std::asin(normalized(after.target - after.eye).y) -
                           std::asin(normalized(before.target - before.eye).y);
        const auto &tracer = game.tracers().front();
        auto [a, b] = tracer.segment();
        if (slot == chargeRifleSlot)
            expect(tracer.trail == Trail::beam && length(b - course::anchors.front()) < 1.5F,
                   "laser crossed the grapple anchor");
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
    feedback(chargeRifleSlot, "charge-rifle");
    feedback(1, "smg", 9);
    feedback(3, "lmg", 6);
    auto sniper = feedback(2, "sniper"), dmr = feedback(4, "dmr");
    expect(sniper > dmr * 1.9F && sniper < .13F, "sniper/DMR feedback order");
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
        SDL_Event event{};
        if (click) {
            event.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
            event.button.button = SDL_BUTTON_LEFT;
            event.button.x = px;
            event.button.y = py;
        } else {
            event.type = SDL_EVENT_MOUSE_MOTION;
            event.motion.x = px;
            event.motion.y = py;
        }
        expect(SDL_PushEvent(&event), "loadout pointer");
        events(keys, game, sound, renderer, prefs);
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
    pointer(69, 333, true);
    expect(menu.page == Screen::play && menu.submit < 0, "Back submitted the draft");
    menu.edit_loadout(game.match());
    expect(menu.loadout.draft.primary == 0 && menu.loadout.tab == 0,
           "reopening the editor kept discarded changes");
    pointer(595, 82, true);
    pointer(477, 441, true);
    expect(menu.loadout.draft.primary == xm64Slot, "XM64 Compact dropdown");
    snap("loadout-xm64");
    pointer(638, 553, true);
    expect(menu.page == Screen::play && Loadout::unpack(menu.submit).primary == xm64Slot,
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
    for (int count : {19, 25, 27, 28, 31}) {
        auto oldMap = prefs.current.keyBindings;
        size_t end = 0;
        for (int i = 0; i < count; ++i)
            end = oldMap.find(',', end) + 1;
        oldMap.resize(end);
        const Key used = count == 19   ? SDL_SCANCODE_N
                         : count == 25 ? SDL_SCANCODE_8
                         : count == 27 ? SDL_SCANCODE_0
                         : count == 31 ? SDL_SCANCODE_LEFTBRACKET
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
    tick();
    for (int i = 0; i < 3; ++i)
        tap(SDL_SCANCODE_DOWN);
    tap(SDL_SCANCODE_RETURN);
    tick();
    expect(keys.menu.page == Screen::lobby, "multiplayer entry");
    keys.menu.server = {birch::identity::ServerStatus::State::online, "127.0.0.1:38121", 2, 5};
    snap("multiplayer");
    tap(SDL_SCANCODE_DOWN);
    tap(SDL_SCANCODE_RETURN);
    tick();
    expect(keys.menu.editingName, "pilot name editor");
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
    keys.menu.server.state = birch::identity::ServerStatus::State::mismatch;
    tap(SDL_SCANCODE_RETURN);
    tick();
    expect(keys.menu.request == PauseMenu::Request::none, "version mismatch must block sign-in");
    for (int i = 0; i < 3; ++i)
        tap(SDL_SCANCODE_DOWN);
    tap(SDL_SCANCODE_RETURN);
    tick();
    expect(keys.menu.page == Screen::timeOfDay && keys.menu.request == PauseMenu::Request::none,
           "host clock choice");
    snap("time-of-day");
    tap(SDL_SCANCODE_UP);
    tap(SDL_SCANCODE_UP);
    tap(SDL_SCANCODE_RETURN);
    tick();
    expect(menu.request == PauseMenu::Request::host && menu.downtown &&
               menu.launchMap == DominationMatch::Map::heavenfall && !menu.edenPlaylist,
           "shared Heavenfall host");
    menu.request = {};
    tap(SDL_SCANCODE_RETURN);
    tap(SDL_SCANCODE_DOWN);
    tap(SDL_SCANCODE_RETURN);
    tick();
    expect(keys.menu.request == PauseMenu::Request::host && keys.menu.address == "127.0.0.1" &&
               keys.menu.launchTime == HarborTime::night,
           "local night host action");
    keys.menu.request = {};
    tap(SDL_SCANCODE_ESCAPE);
    tap(SDL_SCANCODE_UP);
    tap(SDL_SCANCODE_UP);
    tap(SDL_SCANCODE_UP);
    tap(SDL_SCANCODE_UP);
    tap(SDL_SCANCODE_RETURN);
    tick();
    expect(keys.menu.page == Screen::timeOfDay, "private city clock choice");
    tap(SDL_SCANCODE_DOWN);
    tap(SDL_SCANCODE_RETURN);
    tick();
    expect(keys.menu.request == PauseMenu::Request::host && keys.menu.address == "127.0.0.1" &&
               keys.menu.launchTime == HarborTime::cycle,
           "City Roam must open a private city");
    keys.menu.request = {};
    tap(SDL_SCANCODE_DOWN);
    tap(SDL_SCANCODE_RETURN);
    tick();
    expect(keys.menu.page == Screen::timeOfDay && keys.menu.downtown, "opening map choice");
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
    expect(!keys.running, "explicit quit did not exit");
    std::cout << "PASS SDL pause, stock settings, exact frozen run, Resume and "
                 "explicit Quit\n";
}
} // namespace bittitan
