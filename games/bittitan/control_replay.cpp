#include "control_replay.hpp"
#include "birch/path.hpp"
#include "capture.hpp"
#include "controls_checks.hpp"
#include "visuals.hpp"
#include <iostream>
#include <stdexcept>

namespace bittitan {
void ControlReplay::sendKey(Key code, bool down) {
    SDL_Event ev{};
    ev.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
    ev.key.scancode = code;
    ev.key.down = down;
    if (!SDL_PushEvent(&ev))
        throw std::runtime_error(SDL_GetError());
}

void ControlReplay::sendButton(Uint8 button, bool down) {
    SDL_Event ev{};
    ev.type = down ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
    ev.button.button = button;
    if (!SDL_PushEvent(&ev))
        throw std::runtime_error(SDL_GetError());
}

void ControlReplay::tick() {
    events(keys, game, sound, renderer, prefs);
    if (!keys.paused()) {
        const auto feet = game.player().feet;
        game.step(keys.combat_input(game));
        if (game.gauntlet() && game.score().started >= 0) {
            auto delta = game.player().feet - feet;
            runDistance += std::hypot(delta.x, delta.z);
        } else
            runDistance = 0;
    }
    if (movieTick >= 0) {
        sound.step(game);
        std::array<float, 1600> pcm{};
        sound.render(pcm);
        movieAudio.write(reinterpret_cast<const char *>(pcm.data()), sizeof(pcm));
        if (!movieAudio)
            throw std::runtime_error("course movie audio write");
        if ((movieTick % 2) == 0) {
            auto view = game.camera();
            birch::DrawList world, alpha, ui, weapon;
            draw_game(game, view, world, alpha, ui, weapon, renderer.width(), renderer.height());
            present(renderer, game, view, world, alpha, ui, weapon);
            char name[32];
            std::snprintf(name, sizeof(name), "frame-%05d.bmp", movieTick / 2);
            renderer.capture(evidence / name);
        }
        ++movieTick;
    }
}

void ControlReplay::tap(Key k) {
    sendKey(k, true);
    sendKey(k, false);
}

void ControlReplay::deploy(Key k) {
    tap(SDL_SCANCODE_TAB);
    tap(k);
    tick();
}

void ControlReplay::expect(bool ok, const char *why) {
    if (!ok)
        throw std::runtime_error(why);
}

void ControlReplay::snap(const std::string &name) {
    if (evidence.empty())
        return;
    std::filesystem::create_directories(evidence);
    auto cam = game.camera();
    birch::DrawList scene, alpha, ui, fg;
    draw_game(game, cam, scene, alpha, ui, fg, renderer.width(), renderer.height(),
              keys.menu.page == Screen::deploy, keys.menu.bindings.prompts);
    if (keys.menu.panel()) {
        ui.vertices.clear();
        keys.menu.draw(ui, renderer, prefs.current);
    }
    present(renderer, game, cam, scene, alpha, ui, fg);
    renderer.capture(evidence / (name + ".bmp"));
}

void ControlReplay::mouse(float yaw, float pitch) {
    const auto &p = game.player();
    SDL_Event event{};
    event.type = SDL_EVENT_MOUSE_MOTION;
    event.motion.xrel = std::remainder(p.yaw - yaw, 6.2831853F) / .0021F;
    event.motion.yrel = (p.pitch - pitch) / .0021F;
    if (!SDL_PushEvent(&event))
        throw std::runtime_error(SDL_GetError());
}

void check_controls(birch::Renderer &renderer, const std::filesystem::path &evidence, bool film) {
    stock::PreferencesStore prefs({}, defaults());
    prefs.current.settings.window = {renderer.width(), renderer.height()};
    Arena arena;
    upload_arena(renderer, arena);
    Game game(arena);
    Sound sound(birch::path_from_utf8(SDL_GetBasePath()) / "bittitan-foundry-assets", false);
    Controls keys;
    ControlReplay replay{renderer, evidence, film, prefs, arena, game, sound, keys};
    replay.check_bindings();
    // Exercise the same SDL event drain and fixed-tick controls as interactive play,
    // using a private event queue and no desktop window or system input injection.
    if (!SDL_InitSubSystem(SDL_INIT_EVENTS))
        throw std::runtime_error(SDL_GetError());
    if (film) {
        std::filesystem::create_directories(evidence);
        replay.movieAudio.open(evidence / "audio.f32", std::ios::binary);
    }
    replay.check_weapons_and_flight();
    replay.check_movement_and_grapple();
    replay.check_weapon_feedback();
    replay.check_gauntlet();
    replay.check_slide_and_walls();
    replay.check_pause_and_settings();
    SDL_QuitSubSystem(SDL_INIT_EVENTS);
    std::cout << "PASS SDL event replay, eight direct-fire pilot slots and Sparrow lock rejection, "
                 "powered takeoff, "
                 "bank and cockpit\n";
    if (!sound.check())
        throw std::runtime_error("audio decode or playback regression");
    std::cout << "PASS key mapping, held movement, tap fire, four Titan deployments, pilot "
                 "deployment and all nine pilot slots\n";
}
} // namespace bittitan
