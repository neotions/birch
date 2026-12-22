#include "controls_checks.hpp"
#if defined(_WIN32) || defined(__linux__)
#include "arena.hpp"
#include "basin.hpp"
#include "controls.hpp"
#include "loading.hpp"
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
        bool running = true;
        Loading loading(renderer, running);
        Arena title(Arena::Layout::title);
        Game menuGame(title);
        upload_arena(renderer, title);
        auto cam = menuGame.camera();
        birch::DrawList scene, alpha;
        auto casters =
            draw_start_scene(menuGame, cam, scene, alpha, renderer.width(), renderer.height());
        present(renderer, menuGame, cam, scene, alpha, {}, {}, false, casters);
        auto cancelled = loading.prepare_map(Arena::Layout::range);
        SDL_Event escape{};
        escape.type = SDL_EVENT_KEY_DOWN;
        escape.key.scancode = SDL_SCANCODE_ESCAPE;
        check(SDL_PushEvent(&escape), "queue cancel");
        bool returned = false;
        try {
            loading.finish(std::move(cancelled), "Firing Range");
        } catch (const Loading::Cancelled &) {
            returned = true;
        }
        check(returned && running, "cancel did not return to menu");
        bool failed = false;
        try {
            auto fault = loading.prepare([]() -> std::unique_ptr<Arena> {
                throw std::runtime_error("map fixture failed");
            });
            loading.finish(std::move(fault), "Firing Range");
        } catch (const std::runtime_error &error) {
            failed = std::string_view(error.what()) == "map fixture failed";
        }
        check(failed && running, "map build failure did not reach the menu");
        auto mission =
            loading.finish(loading.prepare_map(Arena::Layout::training), "Pilot's Gauntlet");
        Game solo(*mission);
        solo.start_gauntlet();
        solo.step({.forward = 1});
        const auto feet = solo.player().feet;
        auto map = loading.finish(loading.prepare_map(Arena::Layout::mountain), "Cinder Basin");
        const auto previousLayer = renderer.terrain_layer();
        bool interrupted = false;
        try {
            upload_arena(renderer, *map, [&](size_t submitted) {
                check(submitted > 0 && submitted <= map->geometry().vertices.size(),
                      "invalid terrain progress");
                throw Loading::Cancelled{};
            });
        } catch (const Loading::Cancelled &) {
            interrupted = true;
        }
        check(interrupted && renderer.terrain_layer() == previousLayer &&
                  solo.player().feet == feet && solo.tick() == 1 && solo.gauntlet(),
              "cancelled upload lost the paused run");
        size_t uploaded = 0;
        upload_arena(renderer, *map, [&](size_t count) {
            check(count > uploaded, "terrain progress did not advance");
            uploaded = count;
        });
        check(uploaded == map->geometry().vertices.size(), "incomplete terrain progress");
        std::cout << "PASS title, cancelled and failed builds, retry, interrupted upload and saved solo run\n";
    }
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
            const auto north = controls.consume();
            check(north.toggleCamera == aircraft && north.grenade == (type == Chassis::pilot),
                  "controller camera and grenade routing");
            rig.step({.toggleCamera = true});
            check(rig.player().firstPerson, "ground lock or aircraft cockpit");
            rig.step({.toggleCamera = true});
            check(rig.player().firstPerson == !aircraft, "aircraft chase or ground lock");
        }
        std::cout << "PASS pilot and ground Titan cameras locked, Dart and Goliath toggle\n";
    }
    {
        const auto selected = BasinHost::opening_map(true, {});
        BasinHost fresh("127.0.0.1", 0, HarborTime::day, true, selected);
        const auto first = fresh.world().match().map;
        BasinClient pilot(fresh.arena_, fresh.invite());
        for (int i = 0; i < 120 && !pilot.ready(); ++i) {
            fresh.pump();
            pilot.poll();
            SDL_Delay(1);
        }
        check((first == DominationMatch::Map::downtown || first == DominationMatch::Map::eden) &&
                  first == selected && pilot.ready() && pilot.view.match().map == first &&
                  !fresh.arena_.mountain() &&
                  fresh.arena_.downtown() == (first == DominationMatch::Map::downtown) &&
                  fresh.arena_.eden() == (first == DominationMatch::Map::eden),
              "private opening map disagrees with terrain or first snapshot");
        std::cout << "PASS private Domination started on " << DominationMatch::map_name(first)
                  << '\n';
    }
    BasinHost host("127.0.0.1", 0, HarborTime::day, true, DominationMatch::Map::mountain);
    check_pilot_timing(host.arena_);
    check_pilot_timing(*host.alternateArena_);
    check_grunt_lift(*host.alternateArena_);
    BasinClient client(host.arena_, host.invite());
    auto &g = host.game_;
    auto &view = client.view;
    Controls keys;
    keys.menu.downtown = keys.menu.online = true;
    keys.menu.open(Screen::play);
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
    check(!seat.ready && !view.match().live(), "admission bypassed the loadout");
    press(SDL_SCANCODE_TAB);
    check(!keys.showRoster, "lobby toggled unavailable standings");
    press(SDL_SCANCODE_RETURN);
    check(keys.menu.page == Screen::loadout, "roster did not open loadout");
    press(SDL_SCANCODE_RETURN);
    press(SDL_SCANCODE_DOWN);
    press(SDL_SCANCODE_ESCAPE);
    check(keys.menu.page == Screen::loadout && keys.menu.loadout.draft.primary == 0,
          "cancel dropdown changed weapon or left loadout");
    press(SDL_SCANCODE_ESCAPE);
    check(!keys.paused() && !seat.ready, "back confirmed a kit");
    press(SDL_SCANCODE_L);
    press(SDL_SCANCODE_LEFT);
    press(SDL_SCANCODE_DOWN);
    press(SDL_SCANCODE_DOWN);
    press(SDL_SCANCODE_DOWN);
    press(SDL_SCANCODE_DOWN);
    press(SDL_SCANCODE_RETURN);
    for (int k = 0; k < 12; ++k)
        step();
    check(seat.ready && !keys.paused(), "initial loadout");
    check(view.match().opening(), "private confirmation should skip the lobby");
    for (int k = 0; k < DominationMatch::openingTicks + 12 && !view.match().live(); ++k)
        step();
    check(view.match().live() && view.match().localEquipTicks > 0, "private opening or equip timer");
    auto &player = g.squad_.at(1);
    check(seat.current.primary == xm64Slot && player.player.selected == xm64Slot &&
              view.player().selected == xm64Slot && view.player().ammo == 30,
          "XM64 Compact lobby choice did not reach the host and client");
    const auto life = player.entity;
    client.send({.toggleCamera = true});
    for (int k = 0; k < 6; ++k)
        step();
    check(player.player.firstPerson && view.player().firstPerson, "network pilot camera lock");
    press(SDL_SCANCODE_L);
    press(SDL_SCANCODE_RIGHT);
    press(SDL_SCANCODE_RETURN);
    press(SDL_SCANCODE_DOWN);
    press(SDL_SCANCODE_RETURN);
    press(SDL_SCANCODE_DOWN);
    press(SDL_SCANCODE_RIGHT);
    press(SDL_SCANCODE_SPACE);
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
    check(view.player().ammo < pilot_gun(1).magazine && !view.match().localEquipTicks,
          "spawn shot did not close equip timer");
    press(SDL_SCANCODE_L);
    press(SDL_SCANCODE_RIGHT);
    press(SDL_SCANCODE_SPACE);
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
    press(SDL_SCANCODE_SPACE);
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
    check(view.player().selected == pistolSlot && g.squad_.at(1).player.selected == pistolSlot,
          "slot 2 did not equip the pistol");
    press(SDL_SCANCODE_3);
    for (int k = 0; k < 12; ++k)
        step();
    check(view.player().selected == chargeRifleSlot, "respawn anti-Titan slot");
    press(SDL_SCANCODE_L);
    press(SDL_SCANCODE_DOWN);
    press(SDL_SCANCODE_LEFT);
    press(SDL_SCANCODE_SPACE);
    for (int k = 0; k < 12; ++k)
        step();
    check(seat.current.anti == 5 && view.player().selected == 5 && view.player().points == 20 &&
              seat.meter == 20 && seat.deaths == 1,
          "respawn did not reopen loadout changes or keep the active slot and score");
    const int ammo = view.player().ammo;
    press(SDL_SCANCODE_G);
    for (int k = 0; k < 6; ++k)
        step();
    check(!view.match().localEquipTicks && view.player().ammo == ammo &&
              view.player().cooldown[1] > 0 &&
              std::ranges::any_of(view.projectiles(), [](const auto &shot) {
                  return shot.effect == ShotKind::frag;
              }), "network grenade, ammo or spawn window");
    const int recharge = player.player.cooldown[1];
    press(SDL_SCANCODE_G);
    for (int k = 0; k < 4; ++k)
        step();
    check(player.player.cooldown[1] < recharge, "grenade fired again during recharge");
    std::cout << "PASS grenade throw, replicated arc, equip timer and recharge\n";
    press(SDL_SCANCODE_T);
    check(keys.menu.page == Screen::titan, "T did not open picker");
    press(SDL_SCANCODE_RETURN);
    keys.trigger(true);
    for (int k = 0; k < 12; ++k)
        step();
    check(seat.drop > 0 && !seat.meter && player.player.armor > 0, "Titan drop not accepted");
    std::cout << "PASS live and queued loadouts, first shot, respawn, ejection points, fatal hit "
                 "arc and drop\n";

    // Exercise the scoring boundary without waiting for an entire round.
    auto &match = g.match_;
    match.flags = {};
    match.flags[0].owner = 0;
    match.score = {299, 0};
    for (int score = 300; score < 600; ++score) {
        match.score_tick();
        check(match.score[0] == score && match.winner < 0 && !match.results(),
              "Domination ended before 600 points");
    }
    match.score_tick();
    for (int k = 0; k < 8; ++k)
        step();
    check(view.match().score[0] == 600 && view.match().winner == 0 && view.match().results(),
          "client missed the 600-point victory");
    DominationMatch tied;
    tied.score = {599, 599};
    tied.flags[0].owner = 0;
    tied.flags[1].owner = 1;
    tied.score_tick();
    check(tied.winner < 0 && !tied.results(), "tie at 600 ended the round");
    tied.flags[2].owner = 1;
    tied.score_tick();
    check(tied.winner == 1 && tied.results(), "overtime did not resolve");
    std::cout << "PASS Domination first to 600, client victory and overtime\n";
    const auto finished = view.match().round;
    const auto finalName = view.match().standings[1].name;
    press(SDL_SCANCODE_TAB);
    check(keys.showRoster, "missing next roster");
    const RoundPanel panel(view.match(), renderer);
    const auto toggle = [&] {
        SDL_Event click{};
        click.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
        click.button.button = SDL_BUTTON_LEFT;
        click.button.x = panel.left + 665 * panel.scale;
        click.button.y = panel.top + 454 * panel.scale;
        check(SDL_PushEvent(&click), "queue roster switch");
        events(keys, view, sound, renderer, prefs);
    };
    toggle();
    check(!keys.showRoster && !keys.paused() && !keys.replay,
          "standings click activated an action");
    toggle();
    check(keys.showRoster, "roster click did not switch views");
    press(SDL_SCANCODE_L);
    press(SDL_SCANCODE_RIGHT);
    press(SDL_SCANCODE_SPACE);
    for (int k = 0; k < 12; ++k)
        step();
    check(view.match().results() && view.match().standings[1].name == finalName &&
              view.match().score[0] == 600 && seat.next.packed() == keys.menu.loadout.draft.packed(),
          "results changed during edit");
    press(SDL_SCANCODE_RETURN);
    for (int k = 0; k < 30 && !view.match().opening(); ++k)
        step();
    check(view.match().round == finished + 1 && view.match().opening() &&
              view.match().map == DominationMatch::Map::eden &&
              seat.current.packed() == keys.menu.loadout.draft.packed(),
          "private Play Again lost kit or started a second lobby");
    std::cout << "PASS roster, back, results edit and private replay into New Eden\n";
}
} // namespace bittitan
#endif
