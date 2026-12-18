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
    BasinHost host("127.0.0.1", 0, HarborTime::day, true);
    check_pilot_timing(host.arena_);
    BasinClient client(host.arena_, host.invite());
    auto &g = host.game_;
    auto &view = client.view;
    Sound sound(assets, false);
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
    press(SDL_SCANCODE_L);
    press(SDL_SCANCODE_RIGHT);
    press(SDL_SCANCODE_DOWN);
    press(SDL_SCANCODE_RIGHT);
    press(SDL_SCANCODE_DOWN);
    press(SDL_SCANCODE_RETURN);
    for (int k = 0; k < 12; ++k)
        step();
    check(seat.next.primary == 1 && seat.next.anti == chargeRifleSlot &&
              view.player().selected == 0,
          "kit not queued or changed before death");
    auto &player = g.squad_.at(1);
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
    check(view.player().armor > 0 && seat.current.primary == 1 && view.player().selected == 1 &&
              view.player().ammo == pilot_gun(1).magazine && view.player().points == 20,
          "next spawn kit or retained points");
    press(SDL_SCANCODE_2);
    for (int k = 0; k < 12; ++k)
        step();
    check(view.player().selected == chargeRifleSlot, "respawn anti-Titan slot");
    press(SDL_SCANCODE_T);
    check(keys.menu.page == Screen::titan, "T did not open picker");
    press(SDL_SCANCODE_RETURN);
    keys.trigger(true);
    for (int k = 0; k < 12; ++k)
        step();
    check(seat.drop > 0 && !seat.meter && player.player.armor > 0, "Titan drop not accepted");
    std::cout
        << "PASS next-spawn primary and anti-Titan, ejection points, fatal hit arc, T and drop\n";
}
} // namespace bittitan
#endif
