#include "birch/path.hpp"
#include "brawl.hpp"
#include "music.hpp"
#include "scene.hpp"
#include "settings.hpp"

#include <SDL3/SDL.h>
#include <algorithm>
#include <filesystem>
#include <iostream>

namespace casino {
namespace {
using birch::path_from_utf8;
namespace fs = std::filesystem;
struct Visit {
    Floor floor;
    Patrons patrons{floor.physics};
    Brawl fight{floor.physics};
    Game game;
    Input input;
    Menu menu;
    float yaw{}, pitch = .055F;
    float stride{}, bob{}, crouch{};
    unsigned tick{};
    bool quit{}, jump{}, slide{};
    Visit(unsigned seed, app::PreferencesStore &store) : game(seed), menu(store) {}
    void look(float dx, float dy) {
        yaw += dx;
        pitch = std::clamp(pitch + (menu.options.invertY ? dy : -dy), -1.48F, 1.48F);
    }
    Vec3 facing() const {
        return {std::sin(yaw), 0, std::cos(yaw)};
    }
    Vec3 aim() const {
        return facing() * std::cos(pitch) + Vec3{0, std::sin(pitch), 0};
    }
    void step(Action action, Vec3 walk = {}, bool run = false) {
        game.cue = Cue::silent;
        if (input.paused) {
            if (action == Action::back || action == Action::first)
                input.paused = false;
            else if (action == Action::second)
                quit = true;
            return;
        }
        if (game.place == Place::floor && action == Action::back) {
            input.paused = true;
            jump = slide = false;
            return;
        }
        ++tick;
        const auto fighting = fight.active();
        if (game.place == Place::floor) {
            auto &motor = *floor.motor;
            motor.fixed_step(
                {.direction = walk, .jump_pressed = jump, .sprint = run, .slide_pressed = slide});
            jump = slide = false;
            const auto velocity = motor.velocity();
            const float speed = std::hypot(velocity.x, velocity.z);
            stride += speed * .026F;
            float amplitude = motor.grounded() && !motor.lowered() ? speed * .0065F : 0.F;
            bob += (amplitude - bob) * .12F;
            crouch += ((motor.lowered() ? .74F : 0.F) - crouch) * .22F;
            if (!fighting && action == Action::first) {
                game.visit(floor.nearby(facing()));
                input.photo = false;
            }
        } else if (game.place == Place::lift && action == Action::second)
            quit = true;
        else
            game.step(action);
        const auto feet = floor.motor->position();
        const auto cue = fight.step(feet, feet + Vec3{0, 1.63F - crouch, 0}, aim(),
                                    game.place == Place::floor && !input.photo, action);
        if (cue != Cue::silent && game.place == Place::floor)
            game.cue = cue;
        patrons.step(feet);
        floor.goons.step(floor.physics, feet + Vec3{0, 1.63F - crouch, 0}, tick, game.debt);
    }
    void paint(birch::Renderer &renderer, Scene &scene, birch::DrawList &ui) {
        auto &s = menu.options;
        const float seconds = tick / 120.F;
        const float motion = static_cast<float>(s.walkingBob) * .5F;
        const bool moving = game.place == Place::floor && !input.photo;
        const float sway = game.buzz > 2 && moving ? (game.buzz - 2) * .011F * motion : 0;
        const float lift = moving ? motion * bob * std::sin(stride) : 0;
        const auto eye = floor.motor->position() + Vec3{0, 1.63F - crouch + lift, 0};
        const auto forward = facing();
        auto view = camera(eye, aim() + Vec3{forward.z * std::sin(seconds * 1.6F),
                                             .55F * std::cos(seconds * 2.1F),
                                             -forward.x * std::sin(seconds * 1.6F)} *
                                            sway);
        view.fov_deg = menu.store.current.fov;
        view.haze_scale = app::hazeScale[s.haze];
        view.far_distance = static_cast<float>(s.renderDistance);
        view.atmosphere.horizon = {.12F, .065F, .18F, 1};
        view.atmosphere.zenith = {.015F, .015F, .048F, 1};
        ui.vertices.clear();
        if (input.paused)
            menu.draw(renderer, ui, tick);
        else {
            menu.hud(input, tick, floor.motor->position());
            input.watching = floor.goons.watching;
            interface_view(ui, game, input, floor.nearby(forward), renderer.width(),
                           renderer.height(), seconds, &fight);
            if (fight.active())
                fight.incoming.draw(ui, static_cast<float>(renderer.width()),
                                    static_cast<float>(renderer.height()), eye, aim(), fight.clock);
        }
        scene.draw(renderer, view, ui, seconds, game.vip, patrons, fight, floor.goons);
    }
};
Action key_action(SDL_Scancode key) {
    switch (key) {
    case SDL_SCANCODE_ESCAPE:
        return Action::back;
    case SDL_SCANCODE_E:
    case SDL_SCANCODE_RETURN:
    case SDL_SCANCODE_SPACE:
    case SDL_SCANCODE_1:
        return Action::first;
    case SDL_SCANCODE_2:
        return Action::second;
    case SDL_SCANCODE_3:
        return Action::third;
    case SDL_SCANCODE_LEFT:
    case SDL_SCANCODE_MINUS:
        return Action::lower;
    case SDL_SCANCODE_RIGHT:
    case SDL_SCANCODE_EQUALS:
        return Action::higher;
    default:
        return Action::none;
    }
}
bool exploring(const Visit &v) {
    return !v.input.paused && v.game.place == Place::floor;
}
Action event_action(Visit &v, const SDL_Event &event, birch::Renderer &renderer,
                    bool controller = false) {
    auto window = renderer.window();
    if (event.type == SDL_EVENT_QUIT)
        v.quit = true;
    if (v.input.paused)
        return v.menu.handle(renderer, event);
    const auto &s = v.menu.options;
    if (event.type == SDL_EVENT_WINDOW_FOCUS_LOST && exploring(v))
        return Action::back;
    if (event.type == SDL_EVENT_MOUSE_MOTION && exploring(v)) {
        v.look(event.motion.xrel * s.mouseLookRate(), event.motion.yrel * s.mouseLookRate());
    }
    if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN) {
        if (exploring(v)) {
            const auto button = s.cavernWarriorLeftHanded ? SDL_BUTTON_RIGHT : SDL_BUTTON_LEFT;
            if (v.fight.active() && event.button.button != (button) &&
                (event.button.button == SDL_BUTTON_LEFT || event.button.button == SDL_BUTTON_RIGHT))
                return Action::second;
            return event.button.button == button ? Action::first : Action::none;
        }
        if (event.button.button != SDL_BUTTON_LEFT)
            return Action::none;
        birch::DrawList hit;
        Input point = v.input;
        const auto cursor = app::drawable_pointer(renderer, event.button.x, event.button.y);
        point.x = cursor.x;
        point.y = cursor.y;
        return interface_view(hit, v.game, point, Place::floor, renderer.width(), renderer.height(),
                              v.tick / 120.F);
    }
    if (event.type == SDL_EVENT_KEY_DOWN && !event.key.repeat) {
        const auto key =
            controller ? event.key.scancode : v.menu.keys.translate(event.key.scancode);
        if (exploring(v)) {
            if (key == SDL_SCANCODE_SPACE) {
                v.jump = true;
                return Action::none;
            }
            if (key == SDL_SCANCODE_LCTRL || key == SDL_SCANCODE_RCTRL)
                v.slide = true;
        }
        if (key == SDL_SCANCODE_F11 && window)
            SDL_SetWindowFullscreen(window, !(SDL_GetWindowFlags(window) & SDL_WINDOW_FULLSCREEN));
        if (key == SDL_SCANCODE_H && exploring(v) && !v.fight.active())
            v.input.photo = !v.input.photo;
        if (key == SDL_SCANCODE_M)
            v.input.muted = !v.input.muted;
        return key_action(key);
    }
    return Action::none;
}
void play(birch::Renderer &renderer, Scene &scene, Visit &v, birch::AudioMixer &mixer) {
    auto device = birch::open_audio_device(mixer);
    if (!device)
        std::cerr << "No audio device. Playing silently.\n";
    const auto window = renderer.window();
    if (!window)
        throw std::runtime_error("Playing requires a display");
    SDL_SetWindowMinimumSize(window, 640, 360);
    SDL_SetWindowRelativeMouseMode(window, true);
    app::WorldGamepad gamepad(true);
    const auto &settings = v.menu.options;
    birch::DrawList ui;
    auto previous = SDL_GetTicksNS();
    double accumulator = 0;
    Action pending{};
    while (!v.quit) {
        const auto frameStart = SDL_GetTicksNS();
        SDL_Event event{};
        while (SDL_PollEvent(&event)) {
            if (event.type == SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED && event.window.data1 > 0 &&
                event.window.data2 > 0)
                renderer.prepare_window_targets();
            const bool controller = event.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN;
            if (controller && gamepad.owns(event.gbutton.which) && !v.input.paused) {
                auto button = event.gbutton.button;
                SDL_Scancode key{};
                if (exploring(v)) {
                    if (button == SDL_GAMEPAD_BUTTON_NORTH && v.fight.active())
                        key = SDL_SCANCODE_2;
                    if (button == SDL_GAMEPAD_BUTTON_WEST)
                        key = SDL_SCANCODE_E;
                    if (button == SDL_GAMEPAD_BUTTON_EAST)
                        key = SDL_SCANCODE_LCTRL;
                } else {
                    if (button == SDL_GAMEPAD_BUTTON_WEST)
                        key = SDL_SCANCODE_2;
                    if (button == SDL_GAMEPAD_BUTTON_NORTH)
                        key = SDL_SCANCODE_3;
                }
                if (key != SDL_SCANCODE_UNKNOWN) {
                    event = {};
                    event.key.type = SDL_EVENT_KEY_DOWN;
                    event.key.scancode = key;
                }
            }
            gamepad.translate(event, !exploring(v), true);
            auto action = event_action(v, event, renderer, controller);
            if (action != Action::none)
                pending = action;
        }
        const auto now = SDL_GetTicksNS();
        const double dt = std::min(.125, double(now - previous) * 1.e-9);
        accumulator += dt;
        previous = now;
        const bool *keys = SDL_GetKeyboardState(nullptr);
        auto held = [&](SDL_Scancode key) { return keys[v.menu.keys.physical(key)]; };
        if (exploring(v)) {
            auto amount = settings.stickLookRate() * static_cast<float>(dt);
            v.look(gamepad.axis(SDL_GAMEPAD_AXIS_RIGHTX) * amount,
                   gamepad.axis(SDL_GAMEPAD_AXIS_RIGHTY) * amount);
        }
        const auto forward = v.facing();
        const bool run = held(SDL_SCANCODE_LSHIFT) || keys[SDL_SCANCODE_RSHIFT] ||
                         gamepad.held(SDL_GAMEPAD_BUTTON_LEFT_STICK);
        const auto walk =
            forward * (float(held(SDL_SCANCODE_W) - held(SDL_SCANCODE_S)) -
                       gamepad.axis(SDL_GAMEPAD_AXIS_LEFTY)) +
            Vec3{forward.z, 0, -forward.x} * (float(held(SDL_SCANCODE_D) - held(SDL_SCANCODE_A)) +
                                              gamepad.axis(SDL_GAMEPAD_AXIS_LEFTX));
        constexpr double tick = 1. / 120;
        while (accumulator >= tick) {
            const bool wasExploring = exploring(v);
            v.step(pending, walk, run);
            pending = Action::none;
            if (exploring(v) != wasExploring)
                SDL_SetWindowRelativeMouseMode(window, exploring(v));
            accumulator -= tick;
            birch::SoundSnapshot snapshot{.session = 1, .tick = v.tick, .paused = v.input.paused};
            snapshot.sources[0] = {1, {}, birch::SoundCue::none, .58F, 1};
            snapshot.count = 1;
            if (device) {
                auto levels = settings.sound;
                if (v.input.muted)
                    levels.master = 0;
                mixer.publish(snapshot, levels);
                if (v.game.cue != Cue::silent)
                    mixer.enqueue({.session = 1,
                                   .tick = v.tick,
                                   .gameCue = static_cast<birch::GameSoundId>(v.game.cue)});
            }
        }
        if (!exploring(v)) {
            float x{}, y{};
            SDL_GetMouseState(&x, &y);
            auto p = app::drawable_pointer(renderer, x, y);
            v.input.x = p.x;
            v.input.y = p.y;
        }
        v.menu.frame(v.tick, v.floor.motor->position(), static_cast<float>(dt * 1000.));
        if ((SDL_GetWindowFlags(window) & SDL_WINDOW_MINIMIZED) != 0)
            SDL_Delay(40);
        else
            v.paint(renderer, scene, ui);
        int cap = settings.targets[settings.target];
        if (cap) {
            const auto deadline = frameStart + SDL_NS_PER_SECOND / cap;
            const auto end = SDL_GetTicksNS();
            if (end < deadline)
                SDL_DelayNS(deadline - end);
        }
    }
}
void check_audio(birch::AudioMixer &mixer) {
    std::array<float, 4096> pcm{};
    for (birch::GameSoundId id = 1; id <= static_cast<unsigned>(Cue::thump); ++id) {
        mixer.publish({.session = id}, {});
        mixer.enqueue({.session = id, .gameCue = id});
        mixer.render(pcm);
        if (mixer.diagnostics().lastMixedGameCue != id ||
            std::ranges::none_of(pcm, [](float s) { return std::abs(s) > .001F; }))
            throw std::runtime_error("Missing sound cue " + std::to_string(id));
    }
    birch::SoundSnapshot test{.session = 42};
    test.sources[0] = {1, {}, birch::SoundCue::none, 1, 1};
    test.count = 1;
    mixer.publish(test, {});
    for (int i = 0; i < 16; ++i)
        mixer.render(pcm);
    if (std::ranges::none_of(pcm, [](float s) { return std::abs(s) > .001F; }) ||
        mixer.diagnostics().clipping)
        throw std::runtime_error("Music mix failed");
    std::cout << "Mixed twelve game cues and the lounge loop offline\n";
}
void capture(birch::Renderer &renderer, Scene &scene, Visit &v, const fs::path &dir) {
    fs::create_directories(dir);
    birch::DrawList ui;
    auto snap = [&](const char *file) {
        SDL_PumpEvents();
        if (renderer.window())
            renderer.prepare_window_targets();
        v.paint(renderer, scene, ui);
        renderer.capture(dir / file);
    };
    auto press = [&](SDL_Scancode key) {
        SDL_Event e{};
        e.type = SDL_EVENT_KEY_DOWN;
        e.key.scancode = key;
        v.step(event_action(v, e, renderer));
    };
    auto click = [&](float x, float y) {
        SDL_Event e{};
        e.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
        e.button.button = SDL_BUTTON_LEFT;
        const float scale = std::min(renderer.width() / 1050.F, renderer.height() / 825.F);
        e.button.x = renderer.width() * .5F + scale * x;
        e.button.y = renderer.height() * .5F + scale * y;
        v.step(event_action(v, e, renderer));
    };
    auto move = [&](Vec3 at, float yaw, float pitch) {
        if (!v.floor.motor->teleport(at))
            throw std::runtime_error("Capture position blocked");
        v.yaw = yaw;
        v.pitch = pitch;
    };
    for (int i = 0; i < 50; ++i)
        v.step(Action::none);
    snap("entrance.bmp");
    press(SDL_SCANCODE_ESCAPE);
    snap("pause.bmp");
    press(SDL_SCANCODE_K);
    snap("controls.bmp");
    press(SDL_SCANCODE_RETURN);
    press(SDL_SCANCODE_P);
    if (v.menu.keys.physical(SDL_SCANCODE_W) != SDL_SCANCODE_P)
        throw std::runtime_error("Could not rebind forward");
    press(SDL_SCANCODE_DELETE);
    press(SDL_SCANCODE_ESCAPE);
    press(SDL_SCANCODE_S);
    snap("settings.bmp");
    press(SDL_SCANCODE_5);
    press(SDL_SCANCODE_HOME);
    press(SDL_SCANCODE_RETURN);
    press(SDL_SCANCODE_I);
    press(SDL_SCANCODE_8);
    snap("audio.bmp");
    if (v.menu.store.current.fov != 65 || !v.menu.options.invertY ||
        v.menu.options.sound.master != 1.F || v.tick != 50)
        throw std::runtime_error("Settings failed or world advanced during pause");
    press(SDL_SCANCODE_I);
    snap("input.bmp");
    press(SDL_SCANCODE_ESCAPE);
    press(SDL_SCANCODE_ESCAPE);
    if (!exploring(v))
        throw std::runtime_error("Pause did not release");
    press(SDL_SCANCODE_H);
    snap("floor.bmp");
    for (int i = 0; i < 538; ++i)
        v.step(Action::none, v.facing());
    if (v.floor.motor->position().z < 8)
        throw std::runtime_error("Blocked aisle");
    move({0, .03F, 8.8F}, .061F, .08F);
    snap("skyline.bmp");
    press(SDL_SCANCODE_H);
    move({0, .03F, 6.8F}, pi, -.03F);
    snap("lobby.bmp");
    move({6.6F, .03F, 2.25F}, 1.14F, .14F);
    snap("bar.bmp");
    move({7.42F, .03F, 3.9F}, pi / 2, 0);
    press(SDL_SCANCODE_E);
    click(-158, 222);
    if (v.game.drinks != 1)
        throw std::runtime_error("Bar control failed");
    snap("order.bmp");
    click(-158, 222);
    snap("warning.bmp");
    click(-158, 222);
    if (luck[v.game.buzz] >= 0)
        throw std::runtime_error("Missing luck penalty");
    snap("over.bmp");
    press(SDL_SCANCODE_ESCAPE);
    snap("tipsy.bmp");
    press(SDL_SCANCODE_E);
    click(193, 222);
    if (v.game.buzz != 0)
        throw std::runtime_error("Could not rest");
    press(SDL_SCANCODE_ESCAPE);
    move({-6.6F, .03F, 8.7F}, 0, 0);
    press(SDL_SCANCODE_E);
    if (v.game.place != Place::influencer)
        throw std::runtime_error("Guest unreachable");
    snap("brandi.bmp");
    for (int i = 0; i < 3; ++i)
        press(SDL_SCANCODE_E);
    for (auto kind : {Place::slots, Place::blackjack, Place::roulette, Place::craps, Place::club}) {
        const auto it = std::find_if(v.floor.stations.begin(), v.floor.stations.end(),
                                     [&](auto &s) { return s.kind == kind; });
        move(it->local({0, .03F, -2.15F}), it->angle, -.12F);
        if (kind == Place::slots)
            snap("cabinet.bmp");
        if (kind == Place::roulette)
            snap("table.bmp");
        if (kind == Place::craps)
            snap("dice-table.bmp");
        press(SDL_SCANCODE_E);
        if (v.game.place != kind)
            throw std::runtime_error("Playtest station unreachable");
        if (kind == Place::club)
            click(0, 219);
        else if (kind == Place::craps)
            click(-145, 266);
        else
            click(kind == Place::roulette ? -215.F : 0.F, 266);
        for (int i = 0; i < 320; ++i)
            v.step(Action::none);
        if (kind == Place::slots)
            snap("slots.bmp");
        if (kind == Place::blackjack)
            snap("blackjack.bmp");
        if (kind == Place::roulette)
            snap("roulette.bmp");
        if (kind == Place::craps) {
            snap("craps.bmp");
            if (v.game.phase == Phase::point)
                click(145, 266);
        }
        if (kind == Place::club)
            snap("club.bmp");
        if (v.game.phase == Phase::player)
            press(SDL_SCANCODE_2);
        for (int i = 0; i < 12000 && v.game.busy(); ++i)
            v.step(Action::none);
        press(SDL_SCANCODE_ESCAPE);
    }
    if (v.game.rounds != game_names.size() || !v.game.vip)
        throw std::runtime_error("VIP route failed");
    // Exercise Don't Pass and its follow-up buttons even when the first
    // Pass Line wager settled immediately on the come-out roll.
    const auto dice = std::find_if(v.floor.stations.begin(), v.floor.stations.end(),
                                   [](const auto &s) { return s.kind == Place::craps; });
    move(dice->local({0, .03F, -2.15F}), dice->angle, -.12F);
    press(SDL_SCANCODE_E);
    for (int trial = 0; trial < 12 && v.game.phase != Phase::point; ++trial) {
        click(145, 266);
        for (int i = 0; i < 96; ++i)
            v.step(Action::none);
    }
    if (v.game.phase != Phase::point || v.game.choice != 1)
        throw std::runtime_error("Don't Pass point not established");
    snap("point.bmp");
    const auto balance = v.game.chips;
    click(-145, 266);
    if (v.game.chips != balance || v.game.phase != Phase::rolling)
        throw std::runtime_error("Point roll did not retain the original bet");
    for (int i = 0; i < 96; ++i)
        v.step(Action::none);
    if (v.game.phase == Phase::point)
        press(SDL_SCANCODE_2);
    for (int i = 0; i < 12000 && v.game.busy(); ++i)
        v.step(Action::none);
    if (v.game.phase != Phase::result)
        throw std::runtime_error("Unsettled line bet");
    press(SDL_SCANCODE_ESCAPE);
    const auto chips = v.game.chips;
    move(Brawl::date + Vec3{0, .03F, -2.6F}, 0, -.12F);
    for (unsigned i = 0; i < 240; ++i)
        v.step(Action::none);
    snap("stare.bmp");
    for (unsigned i = 240; i < Brawl::stareLimit; ++i)
        v.step(Action::none);
    if (!v.fight.active())
        throw std::runtime_error("Window fight did not trigger");
    for (int i = 0; i < 300 && v.fight.state != Brawl::State::windup; ++i)
        v.step(Action::none);
    auto delta = v.fight.at - v.floor.motor->position();
    v.yaw = std::atan2(delta.x, delta.z);
    for (int i = 0; i < 52; ++i)
        v.step(Action::none);
    snap("fight.bmp");
    for (int i = 0; i < 31; ++i)
        v.step(Action::none);
    snap("hurt.bmp");
    press(SDL_SCANCODE_2);
    for (int i = 0; i < 14; ++i)
        v.step(Action::none);
    snap("punch.bmp");
    for (int i = 0; i < 390 && v.fight.active(); ++i) {
        if (i % 63 == 49)
            press(SDL_SCANCODE_1);
        else
            v.step(Action::none);
    }
    if (v.fight.outcome != Brawl::End::won || chips != v.game.chips)
        throw std::runtime_error("Fight did not finish cleanly");
    snap("truce.bmp");
    const auto desk = creditDesk.local({0, .03F, -3.05F});
    move(desk, pi / 2, .02F);
    for (int i = 0; i < 450; ++i)
        v.step(Action::none);
    snap("desk.bmp");
    press(SDL_SCANCODE_E);
    if (v.game.place != Place::credit)
        throw std::runtime_error("Credit desk unreachable");
    for (int i = 0; i < 5; ++i)
        click(-237, 216);
    if (v.game.debt != Game::creditLimit || v.game.chips != chips + Game::creditLimit)
        throw std::runtime_error("Credit advance failed");
    snap("loans.bmp");
    press(SDL_SCANCODE_ESCAPE);
    for (int i = 0; i < 150; ++i)
        v.step(Action::none);
    if (v.floor.goons.watching < 2)
        throw std::runtime_error("Goons failed to notice debt");
    snap("goons.bmp");
    v.yaw = 2.218F;
    v.pitch = -.09F;
    snap("staredown.bmp");
    v.yaw = pi / 2;
    press(SDL_SCANCODE_E);
    click(0, 216);
    if (v.game.debt != 400)
        throw std::runtime_error("Partial repayment failed");
    snap("repay.bmp");
    click(237, 216);
    if (v.game.debt != 0 || v.game.chips != chips)
        throw std::runtime_error("Debt did not clear");
    press(SDL_SCANCODE_ESCAPE);
    move(spawn, pi, 0);
    press(SDL_SCANCODE_E);
    snap("receipt.bmp");
    click(153, 230);
    if (!v.quit)
        throw std::runtime_error("Could not check out");
    std::cout << "Captured settings, four games, both craps bets, VIP, bar, fight and credit on "
              << renderer.driver() << "\n";
}
} // namespace
} // namespace casino

int main(int argc, char **argv) {
    using namespace casino;
    try {
        const bool offscreen = argc == 3 && std::string_view(argv[1]) == "--capture";
        const bool record = offscreen || (argc == 3 && std::string_view(argv[1]) == "--playtest");
        if (argc != 1 && !record)
            throw std::runtime_error("Usage: exclusive_casino [--capture DIR | --playtest DIR]");
        if (offscreen)
            SDL_SetHintWithPriority(SDL_HINT_VIDEO_DRIVER, "offscreen", SDL_HINT_OVERRIDE);
        const auto assets = path_from_utf8(SDL_GetBasePath()) / "exclusive-casino-assets";
        birch::app::PreferencesStore prefs(record ? fs::path{} : preference_path(), defaults());
        if (!prefs.error().empty())
            std::cerr << prefs.error() << '\n';
        Visit visit(record ? 711 : std::random_device{}(), prefs);
        auto &settings = prefs.current.settings;
        birch::Renderer renderer(
            "Exclusive Casino", assets, record && !offscreen ? 1024 : settings.window.width,
            record && !offscreen ? 768 : settings.window.height, true, settings.antialiasing);
        visit.menu.editor.group_settings(renderer, false, false);
        Scene scene(renderer, visit.floor);
        birch::AudioMixer mixer(assets, lounge_music(), {}, {}, {}, sounds(assets));
        if (record) {
            check_audio(mixer);
            capture(renderer, scene, visit, path_from_utf8(argv[2]));
        } else
            play(renderer, scene, visit, mixer);
        return 0;
    } catch (const std::exception &error) {
        std::cerr << "Exclusive Casino: " << error.what() << "\n";
        return 1;
    }
}
