#include "control_replay.hpp"
#include "birch/path.hpp"
#include "capture.hpp"
#include "controls_checks.hpp"
#include "lighting.hpp"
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

void ControlReplay::point(float px, float py, bool click, Uint8 clicks) {
    SDL_Event event{};
    if (click) {
        event.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
        event.button.button = SDL_BUTTON_LEFT;
        event.button.clicks = clicks;
        event.button.x = px;
        event.button.y = py;
    } else {
        event.type = SDL_EVENT_MOUSE_MOTION;
        event.motion.x = px;
        event.motion.y = py;
    }
    expect(SDL_PushEvent(&event), "menu pointer");
    events(keys, game, sound, renderer, prefs);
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
    if(game.gauntlet())game.deploy(Chassis::pilot);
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
    if (keys.menu.page == Screen::timeOfDay) {
        keys.menu.draw(ui, renderer, prefs.current, game, keys.menu.bindings.prompts);
        renderer.draw({{0, 0, 0}, {0, 0, 1}, 78, 48}, {}, ui);
        renderer.capture(evidence / (name + ".bmp"));
        return;
    }
    const auto casters =
        keys.menu.start_backdrop()
            ? draw_start_scene(game, cam, scene, alpha, renderer.width(), renderer.height())
            : draw_game(game, cam, scene, alpha, ui, fg, renderer.width(), renderer.height(),
                        keys.menu.page == Screen::deploy, keys.menu.bindings.prompts);
    apply_lighting(cam, game, prefs.current.settings);
    if (keys.menu.panel()) {
        ui.clear_geometry();
        keys.menu.draw(ui, renderer, prefs.current, game, keys.menu.bindings.prompts);
    }
    present(renderer, game, cam, scene, alpha, ui, fg, false, casters);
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

static void check_award_feedback(birch::Renderer &renderer, const std::filesystem::path &evidence,
                                 Arena &arena) {
    Game game(arena, Chassis::medium);
    const auto sample = [&](const char *name) {
        auto camera = game.camera();
        birch::DrawList scene, alpha, ui, gun;
        const int w = renderer.width(), h = renderer.height();
        draw_game(game, camera, scene, alpha, ui, gun, w, h);
        if (name && !evidence.empty()) {
            std::filesystem::create_directories(evidence);
            present(renderer, game, camera, scene, alpha, ui, gun);
            renderer.capture(evidence / name);
        }
        // Only the newest row. The previous award sits 34 logical pixels higher
        // and can still be fading when the Titan is destroyed.
        const float scale = std::min(w / 1080.F, h / 640.F);
        const float rowTop = h * .5F - (20.F + 17.F) * scale;
        float top = float(h), bottom = 0;
        for (const auto &v : ui.vertices) {
            const float x = v.position.x, y = v.position.y;
            if (x < w * .52F || x > w * .62F || y < rowTop || y > h * .5F || v.color.r != 1.F ||
                v.color.g < .8F || v.color.b > .55F)
                continue;
            ControlReplay::expect(std::abs(x - std::round(x)) < .001F &&
                                      std::abs(y - std::round(y)) < .001F,
                                  "fractional score geometry");
            top = std::min(top, y);
            bottom = std::max(bottom, y);
        }
        return std::max(0.F, bottom - top);
    };
    ControlReplay::expect(sample(nullptr) == 0.F, "score before a confirmed award");
    for (int t = 0; t < 1200 && game.player().awards.front().points != 10; ++t)
        game.step(combat_replay_input(game, arena));
    ControlReplay::expect(game.player().awards.front().points == 10, "missing Titan award");
    const int awarded = game.tick();
    const auto at = [&](int age, const char *name = nullptr) {
        for (int i = game.tick() - awarded; i < age; ++i)
            game.step({});
        return sample(name);
    };
    const float start = at(0), peak = at(2, "award-impact.bmp");
    const float settled = at(10, "award-settled.bmp");
    ControlReplay::expect(settled > 0 && start > settled && peak > start &&
                              peak > settled * 1.25F && at(25) == settled && at(68) == 0.F,
                          "score did not pop, settle and expire");
    std::cout << "PASS pixel-aligned score " << peak << " to " << settled << " px\n";
}

void check_controls(birch::Renderer &renderer, const std::filesystem::path &evidence,
                    ControlCheck mode) {
    const bool film = mode == ControlCheck::film;
    stock::PreferencesStore prefs({}, defaults());
    prefs.current.settings.window = {renderer.width(), renderer.height()};
    Sound sound(birch::path_from_utf8(SDL_GetBasePath()) / "bittitan-foundry-assets", false);
    Controls keys;
    // Exercise the same SDL event drain and fixed-tick controls as interactive play,
    // using a private event queue and no desktop window or system input injection.
    if (!SDL_InitSubSystem(SDL_INIT_EVENTS))
        throw std::runtime_error(SDL_GetError());
    if (mode != ControlCheck::gauntlet && !film) {
        // Like a normal launch, draw the title before preparing a playable arena.
        Arena deck(Arena::Layout::title);
        upload_arena(renderer, deck);
        Game title(deck);
        ControlReplay start{renderer, evidence, film, prefs, deck, title, sound, keys};
        start.check_start_menu();
    }
    Arena arena;
    upload_arena(renderer, arena);
    if (mode == ControlCheck::all)
        check_award_feedback(renderer, evidence, arena);
    Game game(arena);
    ControlReplay replay{renderer, evidence, film, prefs, arena, game, sound, keys};
    if (mode == ControlCheck::gauntlet || film) {
        std::filesystem::create_directories(evidence);
        if (film)
            replay.movieAudio.open(evidence / "audio.f32", std::ios::binary);
        replay.check_gauntlet();
        SDL_QuitSubSystem(SDL_INIT_EVENTS);
        return;
    }
    if (mode == ControlCheck::menus) {
        replay.check_pause_and_settings();
        SDL_QuitSubSystem(SDL_INIT_EVENTS);
        return;
    }
    replay.check_bindings();
    replay.check_weapons_and_flight();
    replay.check_movement_and_grapple();
    replay.check_weapon_feedback();
    replay.check_gauntlet();
    replay.check_slide_and_walls();
    replay.check_pause_and_settings();
    SDL_QuitSubSystem(SDL_INIT_EVENTS);
    std::cout << "PASS SDL event replay, pilot weapons and Sparrow lock rejection, "
                 "powered takeoff, "
                 "bank and cockpit\n";
    if (!sound.check())
        throw std::runtime_error("audio decode or playback regression");
    std::cout << "PASS key mapping, held movement, tap fire, four Titan deployments, pilot "
                 "deployment and all " << pilotSlots << " pilot slots\n";
}
} // namespace bittitan
