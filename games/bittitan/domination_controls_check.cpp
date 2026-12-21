#include "controls_checks.hpp"
#if defined(_WIN32) || defined(__linux__)
#include "arena.hpp"
#include "basin.hpp"
#include "controls.hpp"
#include "visuals.hpp"
#include <algorithm>
#include <iostream>
#include <stdexcept>
#include <utility>

namespace bittitan {
// Exercise the real SDL menu, network inputs and local HUD without saving frames.
void DominationControlsCheck::run(birch::Renderer &renderer, stock::PreferencesStore &prefs,
                                  const std::filesystem::path &assets) {
    const auto check = [](bool ok, const char *reason) {
        if (!ok)
            throw std::runtime_error(reason);
    };
    Sound sound(assets, false);
    {
        Arena range(Arena::Layout::range);
        Game rig(range);
        for (int i = 0; i < deploymentCount; ++i) {
            const auto type = Chassis(i);
            rig.deploy(type);
            const bool aircraft = is_aircraft(type);
            check(rig.player().firstPerson == !aircraft, "deployment camera");
            Controls controls;
            controls.key(SDL_SCANCODE_V, true, rig, sound);
            check(controls.consume().toggleCamera == aircraft, "keyboard camera routing");
            controls.controller(SDL_GAMEPAD_BUTTON_NORTH, rig, sound);
            check(controls.consume().toggleCamera == aircraft, "controller camera routing");
            rig.step({.toggleCamera = true});
            check(rig.player().firstPerson, "ground lock or aircraft cockpit");
            rig.step({.toggleCamera = true});
            check(rig.player().firstPerson == !aircraft, "aircraft chase or ground lock");
        }
        std::cout << "PASS pilot and ground Titan cameras locked, Dart and Goliath toggle\n";
    }
    BasinHost host("127.0.0.1", 0, HarborTime::day, true);
    check_pilot_timing(host.arena_);
    check_grunt_lift(*host.alternateArena_);
    BasinClient client(host.arena_, host.invite());
    auto &g = host.game_;
    auto &view = client.view;
    Controls keys;
    keys.menu.downtown = keys.menu.online = true;
    keys.menu.open(Screen::loadout);
    const auto step = [&] {
        if (client.ready()) {
            auto input = keys.network_input(view);
            client.send(input, std::exchange(keys.deployment, -1));
        }
        host.pump();
        host.pump();
        client.poll();
    };
    const auto press = [&](SDL_Scancode code) {
        SDL_Event e{};
        e.type = SDL_EVENT_KEY_DOWN;
        e.key.scancode = code;
        SDL_PushEvent(&e);
        e.type = SDL_EVENT_KEY_UP;
        SDL_PushEvent(&e);
        events(keys, view, sound, renderer, prefs);
    };
    for (int k = 0; k < 120 && !client.ready(); ++k) {
        step();
        SDL_Delay(1);
    }
    check(client.ready() && view.match().local == 1, "Domination connection");
    const auto &seat = view.match().roster[1];
    press(SDL_SCANCODE_DOWN);
    press(SDL_SCANCODE_DOWN);
    press(SDL_SCANCODE_RETURN);
    for (int k = 0; k < 12; ++k)
        step();
    check(seat.ready && !keys.paused(), "initial loadout");
    auto &player = g.squad_.at(1);
    const auto life = player.entity;
    client.send({.toggleCamera = true});
    for (int k = 0; k < 6; ++k)
        step();
    check(player.player.firstPerson && view.player().firstPerson, "network pilot camera lock");
    press(SDL_SCANCODE_L);
    press(SDL_SCANCODE_RIGHT);
    press(SDL_SCANCODE_DOWN);
    press(SDL_SCANCODE_RIGHT);
    press(SDL_SCANCODE_DOWN);
    press(SDL_SCANCODE_RETURN);
    for (int k = 0; k < 12; ++k)
        step();
    check(player.entity == life && seat.current.primary == 1 && seat.current.anti == chargeRifleSlot &&
              view.player().selected == 1 && view.player().ammo == pilot_gun(1).magazine,
          "loadout did not change in place near spawn");
    keys.trigger(true);
    step();
    keys.trigger(false);
    for (int k = 0; k < 8; ++k)
        step();
    check(view.player().ammo < pilot_gun(1).magazine, "spawn shot did not fire");
    press(SDL_SCANCODE_L);
    press(SDL_SCANCODE_RIGHT);
    press(SDL_SCANCODE_DOWN);
    press(SDL_SCANCODE_DOWN);
    press(SDL_SCANCODE_RETURN);
    for (int k = 0; k < 12; ++k)
        step();
    check(seat.next.primary == 2 && seat.current.primary == 1 && view.player().selected == 1,
          "shot at spawn did not defer loadout");
    const auto hit = [&](int from, int to) {
        auto &attacker = g.squad_.at(from);
        g.exchange(attacker);
        g.hit_player(g.squad_.at(to), 5000, ShotKind::rocket, true, 0, {1, 0, 0},
                     WeaponId::rocketLauncher);
        g.exchange(attacker);
    };
    for (int id : {2, 4}) {
        g.match_.roster[id].vehicle = Chassis::goliath;
        g.board(id);
        hit(1, id);
        check(g.squad_.at(id).player.critical && g.dismount(id, true), "enemy ejection");
    }
    hit(2, 1);
    for (int k = 0; k < 8; ++k)
        step();
    check(view.player().armor <= 0 && seat.meter == 20 && view.player().points == 20 &&
              seat.kills == 2 && view.match().feed[0].weapon == WeaponId::rocketLauncher &&
              view.player().killCamTicks > 0,
          "ejection credit, kill feed weapon or death camera on client");
    // Verify L (Loadout) remains accessible during death camera and Space skips it.
    press(SDL_SCANCODE_L);
    check(keys.menu.page == Screen::loadout, "L did not open loadout during death camera");
    press(SDL_SCANCODE_DOWN);
    press(SDL_SCANCODE_DOWN);
    press(SDL_SCANCODE_RETURN);
    check(!keys.paused(), "Confirm did not close loadout during death camera");
    press(SDL_SCANCODE_SPACE);
    for (int k = 0; k < 4; ++k)
        step();
    check(!view.player().killCamTicks && seat.respawn > 0, "Space did not skip death camera");
    auto camera = view.camera();
    birch::DrawList scene, alpha, ui, gun;
    draw_game(view, camera, scene, alpha, ui, gun, 1280, 720);
    check(std::ranges::any_of(ui.vertices,
                              [](const auto &v) {
                                  return v.color.r == 1.F && v.color.g == .12F && v.color.b == .06F;
                              }),
          "missing direction on lethal hit");
    for (int k = 0; k < 315; ++k)
        step();
    check(view.player().armor > 0 && seat.current.primary == 2 && view.player().selected == 2 &&
              view.player().ammo == pilot_gun(2).magazine && view.player().points == 20,
          "next spawn kit or retained points");
    press(SDL_SCANCODE_2);
    for (int k = 0; k < 12; ++k)
        step();
    check(view.player().selected == chargeRifleSlot, "respawn anti-Titan slot");
    press(SDL_SCANCODE_L);
    press(SDL_SCANCODE_DOWN);
    press(SDL_SCANCODE_LEFT);
    press(SDL_SCANCODE_DOWN);
    press(SDL_SCANCODE_RETURN);
    for (int k = 0; k < 12; ++k)
        step();
    check(seat.current.anti == 5 && view.player().selected == 5 && view.player().points == 20 &&
              seat.meter == 20 && seat.deaths == 1,
          "respawn did not reopen loadout changes or keep the active slot and score");
    press(SDL_SCANCODE_T);
    check(keys.menu.page == Screen::titan, "T did not open picker");
    press(SDL_SCANCODE_RETURN);
    keys.trigger(true);
    for (int k = 0; k < 12; ++k)
        step();
    check(seat.drop > 0 && !seat.meter && player.player.armor > 0, "Titan drop not accepted");
    std::cout
        << "PASS live and queued loadouts, first shot, respawn, ejection points, fatal hit arc and drop\n";

    // Exercise the scoring boundary without waiting for an entire round.
    auto &match = g.match_;
    match.flags = {};
    match.flags[0].owner = 0;
    match.score = {299, 0};
    for (int score = 300; score < 600; ++score) {
        match.score_tick();
        check(match.score[0] == score && match.winner < 0 && !match.intermission,
              "Domination ended before 600 points");
    }
    match.score_tick();
    for (int k = 0; k < 8; ++k)
        step();
    check(view.match().score[0] == 600 && view.match().winner == 0 && view.match().intermission,
          "client missed the 600-point victory");
    DominationMatch tied;
    tied.score = {599, 599};
    tied.flags[0].owner = 0;
    tied.flags[1].owner = 1;
    tied.score_tick();
    check(tied.winner < 0 && !tied.intermission, "tie at 600 ended the round");
    tied.flags[2].owner = 1;
    tied.score_tick();
    check(tied.winner == 1 && tied.intermission, "overtime did not resolve");
    std::cout << "PASS Domination first to 600, client victory and overtime\n";
}
} // namespace bittitan
#endif
