#include "../../app/graphics_lab.hpp"
#include "../../app/performance_hud.hpp"
#include "../../app/world_gamepad.hpp"
#include "../shared/identity/account_join.hpp"
#include "../shared/identity/discord_oauth.hpp"
#include "arena.hpp"
#include "basin.hpp"
#include "birch/content.hpp"
#include "birch/path.hpp"
#include "capture.hpp"
#include "game.hpp"
#include "pause.hpp"
#include "record_store.hpp"
#include "sound.hpp"
#include "traversal_checks.hpp"
#include "visuals.hpp"
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <fstream>
#include <utility>

#include <algorithm>
#include <charconv>
#include <chrono>
#include <iostream>
#include <stdexcept>
#include <thread>

namespace bittitan {
namespace {
#ifdef _WIN32
struct BasinAccounts {
    static constexpr auto alternateStatus = L"domination-status";
    static constexpr auto alternateRoom = "domination";
    static constexpr auto helper = L"bittitan_accounts.exe";
    static constexpr auto version = BITTITAN_VERSION;
};
#endif
using Key = SDL_Scancode;

class Controls {
  public:
    PauseMenu menu;
    bool diagnostics{};
    stock::MetricHistory frames, speed;
    stock::WorldGamepad *pad{};
    bool usingPad{};
    const Prompts &prompts(Chassis chassis) {
        if (!usingPad || !pad)
            return menu.bindings.prompts;
        auto &labels = padPrompts_;
        labels.pad = true;
        labels.details = menu.bindings.prompts.details;
        labels.bob = menu.bindings.prompts.bob;
        labels.picks = {"RB", "Up", "Right", "Down", "Left", "RS", "LB"};
        labels.slots = {"RB", "Up", "Right", "Down", "Left", "RS", "RS x2", "RS x3", "RS x4"};
        labels.deploy = "Back";
        labels.left = "LS";
        labels.right = "LS";
        labels.run = "LS";
        labels.optic = "Left";
        labels.gunCycle = "LS";
        labels.reload = pad->button_label(SDL_GAMEPAD_BUTTON_WEST, "X");
        labels.camera = pad->button_label(SDL_GAMEPAD_BUTTON_NORTH, "Y");
        labels.rise = pad->button_label(SDL_GAMEPAD_BUTTON_SOUTH, "A");
        labels.dive = pad->button_label(SDL_GAMEPAD_BUTTON_EAST, "B");
        labels.thermal = "Down";
        labels.boom = "Right";
        labels.boost = chassis == Chassis::aircraft ? labels.boom : labels.dive;
        labels.grapple = labels.freeLook = labels.track = "LB";
        labels.cycleTarget = "RS";
        labels.night = "Left";
        labels.fire = "RT";
        labels.aim = "LT";
        return labels;
    }
    void cycle_equipment(const Player &player, int direction) {
        const int count = player.chassis == Chassis::goliath ? 3
                          : player.chassis == Chassis::lynx  ? 2
                                                             : 0;
        if (paused() || !count || !direction)
            return;
        const int current = pending.weapon < 0 ? player.selected : pending.weapon;
        pending.weapon = (current + count + direction) % count;
    }
    void physical(Key code, bool down, Game &game, Sound &sound) {
        // The deployment picker is a menu with fixed numbered choices.
        if (menu.page != Screen::deploy || code < SDL_SCANCODE_1 || code > SDL_SCANCODE_7)
            code = menu.bindings.translate(code);
        if (code != SDL_SCANCODE_UNKNOWN)
            key(code, down, game, sound);
    }
    void controller(SDL_GamepadButton button, Game &game, Sound &sound) {
        usingPad = true;
        const auto chassis = game.player().chassis;
        const bool selecting = menu.page == Screen::deploy;
        const bool gunship = !selecting && chassis == Chassis::goliath;
        Key code{};
        switch (button) {
        case SDL_GAMEPAD_BUTTON_START:
            code = SDL_SCANCODE_ESCAPE;
            break;
        case SDL_GAMEPAD_BUTTON_BACK:
            if (game.domination()) {
                const auto &seat = game.match().roster[game.match().local];
                code = seat.ready && seat.meter == DominationMatch::cost && game.player().armor > 0
                           ? SDL_SCANCODE_T
                           : SDL_SCANCODE_L;
            } else
                code = SDL_SCANCODE_TAB;
            break;
        case SDL_GAMEPAD_BUTTON_SOUTH:
            code = SDL_SCANCODE_SPACE;
            break;
        case SDL_GAMEPAD_BUTTON_WEST:
            code = SDL_SCANCODE_R;
            break;
        case SDL_GAMEPAD_BUTTON_EAST:
            // Holding descend must not also activate boom or thermal.
            if (is_aircraft(chassis))
                return;
            code = SDL_SCANCODE_C;
            break;
        case SDL_GAMEPAD_BUTTON_NORTH:
            code = game.player().critical ? SDL_SCANCODE_X : SDL_SCANCODE_V;
            break;
        case SDL_GAMEPAD_BUTTON_LEFT_SHOULDER:
            code = selecting ? SDL_SCANCODE_7 : gunship ? SDL_SCANCODE_F : SDL_SCANCODE_E;
            break;
        case SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER:
            code = SDL_SCANCODE_1;
            break;
        case SDL_GAMEPAD_BUTTON_DPAD_UP:
            code = SDL_SCANCODE_2;
            break;
        case SDL_GAMEPAD_BUTTON_DPAD_RIGHT:
            code = SDL_SCANCODE_3;
            break;
        case SDL_GAMEPAD_BUTTON_DPAD_DOWN:
            code = gunship ? SDL_SCANCODE_C : SDL_SCANCODE_4;
            break;
        case SDL_GAMEPAD_BUTTON_DPAD_LEFT:
            code = gunship                                  ? SDL_SCANCODE_N
                   : !selecting && chassis == Chassis::lynx ? SDL_SCANCODE_X
                                                            : SDL_SCANCODE_5;
            break;
        case SDL_GAMEPAD_BUTTON_RIGHT_STICK: {
            if (game.domination() && !is_aircraft(chassis))
                return;
            const int selected = pending.weapon < 0 ? game.player().selected : pending.weapon;
            code = gunship ? SDL_SCANCODE_Q : SDL_SCANCODE_6;
            if (!selecting && chassis == Chassis::pilot && selected >= 5 &&
                selected + 1 < pilotSlots)
                code = static_cast<Key>(SDL_SCANCODE_1 + selected + 1);
            break;
        }
        case SDL_GAMEPAD_BUTTON_LEFT_STICK:
            if (!gunship)
                return;
            code = SDL_SCANCODE_X;
            break;
        default:
            return;
        }
        // Held pad state is sampled independently, never retire a keyboard hold.
        const bool held = held_[code];
        key(code, true, game, sound);
        if (!paused())
            held_[code] = held;
    }

    bool paused() const {
        return menu.page != Screen::play;
    }
    bool running{true};
    Input pending{};
    int deployment{-1};

    bool scoreboard() const {
        return held_[SDL_SCANCODE_TAB];
    }
    void clear() {
        pending = {};
        held_.fill(false);
        trigger_ = false;
        focusing = false;
    }
    void key(Key code, bool down, Game &game, Sound &sound) {
        if (!down) {
            if (code >= 0 && code < SDL_SCANCODE_COUNT)
                held_[static_cast<std::size_t>(code)] = false;
            return;
        }
        if (game.domination() && !paused()) {
            const auto &state = game.match().roster[game.match().local];
            if (code == SDL_SCANCODE_TAB) {
                held_[SDL_SCANCODE_TAB] = true;
                return;
            }
            if (code == SDL_SCANCODE_L || code == SDL_SCANCODE_T) {
                if (code == SDL_SCANCODE_T &&
                    (!state.ready || state.meter < DominationMatch::cost || state.owns() ||
                     game.player().armor <= 0))
                    return;
                menu.kit = state.next;
                menu.preview = -1;
                menu.open(code == SDL_SCANCODE_L ? Screen::loadout : Screen::titan);
                clear();
                return;
            }
            if (code == SDL_SCANCODE_X && game.player().critical) {
                pending.eject = true;
                return;
            }
            if (game.player().chassis == Chassis::pilot && code >= SDL_SCANCODE_1 &&
                code <= SDL_SCANCODE_9) {
                if (code == SDL_SCANCODE_1)
                    pending.weapon = state.current.primary;
                if (code == SDL_SCANCODE_2)
                    pending.weapon = state.current.anti;
                return;
            }
        }
        if (code == SDL_SCANCODE_ESCAPE) {
            menu.open(menu.page == Screen::pause ? Screen::play : Screen::pause);
            clear();
        } else if (game.player().wreckTicks && !paused()) {
            return;
        } else if (code == SDL_SCANCODE_TAB) {
            menu.open(menu.page == Screen::deploy ? Screen::play : Screen::deploy);
            clear();
        } else if (menu.page == Screen::deploy) {
            if (code >= SDL_SCANCODE_1 &&
                code <= (game.basin() ? SDL_SCANCODE_7 : SDL_SCANCODE_5)) {
                if (game.basin())
                    deployment = code - SDL_SCANCODE_1;
                else
                    game.deploy(static_cast<Chassis>(code - SDL_SCANCODE_1));
                sound.new_run();
                menu.open(Screen::play);
                clear();
            }
        } else {
            if (code >= 0 && code < SDL_SCANCODE_COUNT)
                held_[static_cast<std::size_t>(code)] = true;
            if (code >= SDL_SCANCODE_1 && code < SDL_SCANCODE_1 + pilotSlots) {
                const int index = code - SDL_SCANCODE_1;
                const auto chassis = game.player().chassis;
                if (chassis == Chassis::pilot)
                    pending.weapon = index;
                else {
                    const int count = chassis == Chassis::aircraft ? 2 : 3;
                    if (index < count)
                        pending.ability[index] = true;
                    else if (index == count && chassis != Chassis::goliath)
                        pending.lurch = true;
                }
                return;
            }
            switch (code) {
            case SDL_SCANCODE_C:
                if (game.player().chassis != Chassis::pilot) {
                    pending.lurch = true;
                    break;
                }
                [[fallthrough]];
            case SDL_SCANCODE_LCTRL:
                pending.slide = true;
                break;
            case SDL_SCANCODE_V:
                pending.toggleCamera = true;
                break;
            case SDL_SCANCODE_N:
                pending.nightVision = game.player().chassis == Chassis::goliath;
                break;
            case SDL_SCANCODE_F:
                pending.track = game.player().chassis == Chassis::goliath;
                break;
            case SDL_SCANCODE_Q:
                pending.cycleTarget = game.player().chassis == Chassis::goliath;
                break;
            case SDL_SCANCODE_X:
                cycle_equipment(game.player(), 1);
                break;
            case SDL_SCANCODE_SPACE:
                if (game.player().killCamTicks > 0)
                    pending.skipCam = true;
                else
                    pending.jump = true;
                break;
            case SDL_SCANCODE_E:
                if (game.phase() == Phase::active && game.player().chassis == Chassis::pilot)
                    pending.grapple = true;
                break;
            case SDL_SCANCODE_G:
                if (game.gauntlet()) {
                    pending.restart = true;
                    sound.new_run();
                }
                break;
            case SDL_SCANCODE_R:
                if (game.phase() == Phase::active)
                    pending.reload = true;
                else {
                    pending.restart = true;
                    sound.new_run();
                }
                break;
            default:
                break;
            }
        }
    }
    bool focusing{};
    void trigger(bool down) {
        trigger_ = down;
        pending.fire |= down;
    }
    Input pending_input() const {
        Input input = pending;
        input.freeLook =
            held_[SDL_SCANCODE_LALT] || (pad && pad->held(SDL_GAMEPAD_BUTTON_LEFT_SHOULDER));
        return input;
    }
    Input consume(bool gunship = false) {
        Input input = pending_input();
        pending = {};
        input.forward = static_cast<float>(held_[SDL_SCANCODE_W] - held_[SDL_SCANCODE_S]);
        input.right = static_cast<float>(held_[SDL_SCANCODE_D] - held_[SDL_SCANCODE_A]);
        input.lift = static_cast<float>(held_[SDL_SCANCODE_SPACE] - held_[SDL_SCANCODE_LCTRL]);
        input.sprint = held_[SDL_SCANCODE_LSHIFT];
        input.slideHeld = held_[SDL_SCANCODE_C] || held_[SDL_SCANCODE_LCTRL];
        input.fire |= trigger_;
        input.focus = focusing;
        // F and right stick already control target tracking in the gunship.
        input.interact = held_[gunship ? SDL_SCANCODE_E : SDL_SCANCODE_F];
        if (pad) {
            input.forward =
                std::clamp(input.forward - pad->axis(SDL_GAMEPAD_AXIS_LEFTY), -1.F, 1.F);
            input.right = std::clamp(input.right + pad->axis(SDL_GAMEPAD_AXIS_LEFTX), -1.F, 1.F);
            input.lift = std::clamp(input.lift + float(pad->held(SDL_GAMEPAD_BUTTON_SOUTH)) -
                                        float(pad->held(SDL_GAMEPAD_BUTTON_EAST)),
                                    -1.F, 1.F);
            input.sprint |= pad->held(SDL_GAMEPAD_BUTTON_LEFT_STICK);
            input.slideHeld |= pad->held(SDL_GAMEPAD_BUTTON_EAST);
            input.interact |= pad->held(gunship ? SDL_GAMEPAD_BUTTON_WEST
                                                : SDL_GAMEPAD_BUTTON_RIGHT_STICK);
            input.fire |= pad->axis(SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) > .15F;
            input.focus |= pad->axis(SDL_GAMEPAD_AXIS_LEFT_TRIGGER) > .15F;
        }
        return input;
    }

  private:
    Prompts padPrompts_;
    std::array<bool, SDL_SCANCODE_COUNT> held_{};
    bool trigger_{};
};

void events(Controls &controls, Game &game, Sound &sound, birch::Renderer &renderer,
            stock::PreferencesStore &prefs, birch::app::GraphicsLab *lab = nullptr,
            double elapsed = 0.) {
    auto *window = renderer.window();
    // Keep fine aiming proportional to the projected view as
    // the optics ease in. A normal look is always unscaled.
    float scale = 1.F;
    if (game.player().focus.phase() > .001F) {
        constexpr float halfRad = .008726646F;
        const float base = game.viewFov - (is_aircraft(game.player().chassis) ? 1.F
                                           : game.player().firstPerson ||
                                                   game.player().chassis == Chassis::pilot ||
                                                   game.player().chassis == Chassis::lynx
                                               ? 0.F
                                               : 6.F);
        scale *=
            std::min(1.F, std::tan(game.camera().fov_deg * halfRad) / std::tan(base * halfRad));
    }
    const auto &settings = prefs.current.settings;
    const float sensitivity = .0021F * scale * settings.mouseSensitivity / 100.F;
    if (controls.pad && !controls.paused()) {
        const float look =
            std::clamp(static_cast<float>(elapsed), 0.F, .1F) * settings.stickLookRate() * scale;
        controls.pending.yawDelta += controls.pad->axis(SDL_GAMEPAD_AXIS_RIGHTX) * look;
        controls.pending.pitchDelta -=
            controls.pad->axis(SDL_GAMEPAD_AXIS_RIGHTY) * (settings.invertY ? -look : look);
    }
    SDL_Event event;
    while (SDL_PollEvent(&event)) {
        if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN || event.type == SDL_EVENT_MOUSE_WHEEL ||
            event.type == SDL_EVENT_KEY_DOWN || event.type == SDL_EVENT_MOUSE_MOTION)
            controls.usingPad = false;
        if (controls.pad) {
            if (event.type == SDL_EVENT_GAMEPAD_AXIS_MOTION &&
                controls.pad->owns(event.gaxis.which) && std::abs(int(event.gaxis.value)) > 7000)
                controls.usingPad = true;
            if (event.type == SDL_EVENT_GAMEPAD_REMOVED)
                controls.usingPad = false;
            const bool edge = event.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN;
            if (edge && controls.pad->owns(event.gbutton.which) && !controls.menu.panel()) {
                const bool paused = controls.paused();
                controls.controller(static_cast<SDL_GamepadButton>(event.gbutton.button), game,
                                    sound);
                if (window && paused != controls.paused())
                    SDL_SetWindowRelativeMouseMode(window, !controls.paused());
                if (!paused && controls.paused())
                    sound.step(game, true);
                continue;
            }
            controls.pad->translate(event, true, true);
        }
        if (event.type == SDL_EVENT_WINDOW_FOCUS_LOST && controls.menu.bindings.active)
            controls.menu.bindings.event(event, renderer, prefs.current.keyBindings);
        if (!controls.paused() && event.type == SDL_EVENT_KEY_DOWN && !event.key.repeat &&
            (event.key.scancode == SDL_SCANCODE_F6 || event.key.scancode == SDL_SCANCODE_F7)) {
            controls.menu.trace_key(event.key.scancode);
            continue;
        }
        if (!controls.paused() && event.type == SDL_EVENT_KEY_DOWN &&
            event.key.scancode == SDL_SCANCODE_F3 && !event.key.repeat) {
            controls.diagnostics = !controls.diagnostics;
            continue;
        }
        if (lab && lab->event(event) && event.type != SDL_EVENT_WINDOW_FOCUS_LOST)
            continue;
        const bool wasSelecting = controls.paused();
        if (controls.menu.panel() && event.type != SDL_EVENT_QUIT &&
            event.type != SDL_EVENT_WINDOW_CLOSE_REQUESTED &&
            event.type != SDL_EVENT_WINDOW_FOCUS_LOST) {
            const auto before = prefs.current;
            controls.menu.event(event, renderer, prefs);
            auto &currentSettings = prefs.current.settings;
            if (before.settings.antialiasing != currentSettings.antialiasing) {
                try {
                    renderer.set_antialiasing(currentSettings.antialiasing);
                } catch (const std::exception &error) {
                    std::cerr << error.what() << '\n';
                    currentSettings.antialiasing = before.settings.antialiasing;
                }
            }
            if (event.type == SDL_EVENT_KEY_DOWN || event.type == SDL_EVENT_MOUSE_BUTTON_DOWN) {
                prefs.persist_changes(before);
                controls.menu.bindings.refresh(currentSettings);
                apply_view_settings(game, sound, prefs.current);
                sound.step(game, true);
            }
            if (controls.menu.startTraining) {
                controls.menu.startTraining = false;
                game.start_gauntlet();
                sound.new_run();
                controls.clear();
            }
            if (controls.menu.quit)
                controls.running = false;
        } else
            switch (event.type) {
            case SDL_EVENT_QUIT:
            case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
                controls.running = false;
                break;
            case SDL_EVENT_WINDOW_FOCUS_LOST:
                if (!controls.paused())
                    controls.menu.open(Screen::pause);
                controls.clear();
                break;
            case SDL_EVENT_KEY_DOWN:
            case SDL_EVENT_KEY_UP:
                if (!event.key.repeat)
                    controls.physical(event.key.scancode, event.type == SDL_EVENT_KEY_DOWN, game,
                                      sound);
                break;
            case SDL_EVENT_MOUSE_MOTION:
                if (!controls.paused() && (!window || SDL_GetWindowRelativeMouseMode(window))) {
                    controls.pending.yawDelta += event.motion.xrel * sensitivity;
                    controls.pending.pitchDelta -=
                        event.motion.yrel *
                        (prefs.current.settings.invertY ? -sensitivity : sensitivity);
                }
                break;
            case SDL_EVENT_MOUSE_WHEEL: {
                const auto y = event.wheel.direction == SDL_MOUSEWHEEL_FLIPPED ? -event.wheel.y
                                                                               : event.wheel.y;
                controls.cycle_equipment(game.player(), (y < 0.F) - (y > 0.F));
                break;
            }
            case SDL_EVENT_MOUSE_BUTTON_DOWN:
            case SDL_EVENT_MOUSE_BUTTON_UP:
                if (!controls.paused() &&
                    event.button.button ==
                        (settings.cavernWarriorLeftHanded ? SDL_BUTTON_RIGHT : SDL_BUTTON_LEFT))
                    controls.trigger(event.type == SDL_EVENT_MOUSE_BUTTON_DOWN);
                if (!controls.paused() &&
                    event.button.button ==
                        (settings.cavernWarriorLeftHanded ? SDL_BUTTON_LEFT : SDL_BUTTON_RIGHT))
                    controls.focusing = event.type == SDL_EVENT_MOUSE_BUTTON_DOWN;
                break;
            default:
                break;
            }
        if (wasSelecting != controls.paused()) {
            if (window)
                SDL_SetWindowRelativeMouseMode(window, !controls.paused());
            if (controls.paused())
                sound.step(game, true);
        }
    }
}

void check_controls(birch::Renderer &renderer, const std::filesystem::path &evidence = {},
                    bool film = false) {
    stock::PreferencesStore prefs({}, defaults());
    prefs.current.settings.window = {renderer.width(), renderer.height()};
    Arena arena;
    upload_arena(renderer, arena);
    Game game(arena);
    Sound sound(birch::path_from_utf8(SDL_GetBasePath()) / "bittitan-foundry-assets", false);
    Controls keys;
    for (auto key :
         {SDL_SCANCODE_W, SDL_SCANCODE_D, SDL_SCANCODE_LSHIFT, SDL_SCANCODE_V, SDL_SCANCODE_1,
          SDL_SCANCODE_2, SDL_SCANCODE_3, SDL_SCANCODE_SPACE, SDL_SCANCODE_R, SDL_SCANCODE_C})
        keys.key(key, true, game, sound);
    keys.trigger(true);
    keys.trigger(false);
    const auto first = keys.consume(), second = keys.consume();
    if (!first.jump || !first.reload || !first.fire || !first.toggleCamera || !first.lurch ||
        first.ability != std::array{true, true, true} || second.forward != 1 || second.right != 1 ||
        !second.sprint || second.jump || second.fire || second.toggleCamera || second.lurch ||
        second.ability != std::array<bool, 3>{})
        throw std::runtime_error("held and edge control routing");
    for (auto key :
         {SDL_SCANCODE_1, SDL_SCANCODE_2, SDL_SCANCODE_3, SDL_SCANCODE_4, SDL_SCANCODE_5}) {
        keys.key(SDL_SCANCODE_TAB, true, game, sound);
        keys.key(key, true, game, sound);
        if (keys.paused() || game.player().chassis != static_cast<Chassis>(key - SDL_SCANCODE_1) ||
            game.player().firstPerson != (key == SDL_SCANCODE_5) || keys.consume().forward != 0)
            throw std::runtime_error("chassis deploy control");
    }
    keys.key(SDL_SCANCODE_TAB, true, game, sound);
    keys.key(SDL_SCANCODE_6, true, game, sound);
    keys.key(SDL_SCANCODE_7, true, game, sound);
    if (!keys.paused() || game.player().chassis != Chassis::pilot)
        throw std::runtime_error("Harbor deployment escaped into Sunspire");
    keys.key(SDL_SCANCODE_TAB, true, game, sound);
    keys.controller(SDL_GAMEPAD_BUTTON_RIGHT_STICK, game, sound);
    keys.controller(SDL_GAMEPAD_BUTTON_RIGHT_STICK, game, sound);
    if (keys.consume().weapon != 6)
        throw std::runtime_error("gamepad Sparrow selection");
    for (int clicks : {3, 4, 5}) {
        for (int i = 0; i < clicks; ++i)
            keys.controller(SDL_GAMEPAD_BUTTON_RIGHT_STICK, game, sound);
        if (keys.consume().weapon != (clicks == 5 ? 5 : clicks + 4))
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
    for (int i = 0; i < pilotSlots; ++i) {
        keys.key(static_cast<Key>(SDL_SCANCODE_1 + i), true, game, sound);
        game.step(keys.consume());
        if (game.player().selected != i)
            throw std::runtime_error("pilot slot key");
    }
    // Exercise the same SDL event drain and fixed-tick controls as interactive play,
    // using a private event queue and no desktop window or system input injection.
    if (!SDL_InitSubSystem(SDL_INIT_EVENTS))
        throw std::runtime_error(SDL_GetError());
    const auto sendKey = [&](Key code, bool down) {
        SDL_Event ev{};
        ev.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
        ev.key.scancode = code;
        ev.key.down = down;
        if (!SDL_PushEvent(&ev))
            throw std::runtime_error(SDL_GetError());
    };
    const auto sendButton = [&](Uint8 button, bool down) {
        SDL_Event ev{};
        ev.type = down ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
        ev.button.button = button;
        if (!SDL_PushEvent(&ev))
            throw std::runtime_error(SDL_GetError());
    };
    int movieTick = -1;
    std::ofstream movieAudio;
    if (film) {
        std::filesystem::create_directories(evidence);
        movieAudio.open(evidence / "audio.f32", std::ios::binary);
    }
    double runDistance = 0;
    const auto tick = [&]() {
        events(keys, game, sound, renderer, prefs);
        if (!keys.paused()) {
            const auto feet = game.player().feet;
            game.step(keys.consume());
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
                draw_game(game, view, world, alpha, ui, weapon, renderer.width(),
                          renderer.height());
                present(renderer, game, view, world, alpha, ui, weapon);
                char name[32];
                std::snprintf(name, sizeof(name), "frame-%05d.bmp", movieTick / 2);
                renderer.capture(evidence / name);
            }
            ++movieTick;
        }
    };
    const auto tap = [&](Key k) {
        sendKey(k, true);
        sendKey(k, false);
    };
    const auto deploy = [&](Key k) {
        tap(SDL_SCANCODE_TAB);
        tap(k);
        tick();
    };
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
        checkSight(false);
        tap(static_cast<Key>(SDL_SCANCODE_1 + i));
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
            // Sunspire has no airborne lock candidates.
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
    // Steer before the faster jet reaches Sunspire's automatic gate turn.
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
    const auto expect = [](bool ok, const char *why) {
        if (!ok)
            throw std::runtime_error(why);
    };
    auto snap = [&](const std::string &name) {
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
    };
    // All course inputs go through the same event drain and movement tick as a desktop run.
    auto mouse = [&](float yaw, float pitch) {
        const auto &p = game.player();
        SDL_Event event{};
        event.type = SDL_EVENT_MOUSE_MOTION;
        event.motion.xrel = std::remainder(p.yaw - yaw, 6.2831853F) / .0021F;
        event.motion.yrel = (p.pitch - pitch) / .0021F;
        if (!SDL_PushEvent(&event))
            throw std::runtime_error(SDL_GetError());
    };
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
    tap(SDL_SCANCODE_2);
    tap(SDL_SCANCODE_3);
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
    const auto reviewGrips = [&](bool training) {
        if (evidence.empty() || film)
            return;
        const auto advance = [&](int n) {
            while (n-- > 0)
                tick();
        };
        for (int slot = 0; slot < pilotSlots; ++slot) {
            if (training) {
                tap(SDL_SCANCODE_G);
                tick();
            } else
                deploy(SDL_SCANCODE_5);
            const std::string prefix = std::string(training ? "gauntlet" : "mission") + "-grip-" +
                                       std::to_string(slot + 1) + "-";
            tap(static_cast<Key>(SDL_SCANCODE_1 + (slot + 1) % pilotSlots));
            advance(48);
            tap(static_cast<Key>(SDL_SCANCODE_1 + slot));
            tick();
            const int equip = pilot_gun(slot).equip;
            advance(equip / 4);
            snap(prefix + "stow");
            advance(equip / 2);
            snap(prefix + "draw");
            advance(equip);
            snap(prefix + "idle");
            sendButton(SDL_BUTTON_RIGHT, true);
            advance(4);
            snap(prefix + "aiming");
            advance(30);
            snap(prefix + "aimed");
            sendButton(SDL_BUTTON_LEFT, true);
            if (slot == chargeRifleSlot) {
                advance(chargeTicks - 1);
                snap(prefix + "charging");
            }
            tick();
            sendButton(SDL_BUTTON_LEFT, false);
            if (slot == 6) {
                expect(!game.sounds().primary, "Sparrow requires a lock");
                snap(prefix + "unlocked");
                sendButton(SDL_BUTTON_RIGHT, false);
                tick();
                continue;
            }
            expect(game.sounds().primary, "grip check dry shot");
            snap(prefix + "kick");
            float strongest = 0;
            for (int sample = 0; sample < 8; ++sample) {
                const float shoulder = game.player().kick.phase();
                if (shoulder > strongest) {
                    strongest = shoulder;
                    snap(prefix + "shoulder");
                }
                tick();
            }
            sendButton(SDL_BUTTON_RIGHT, false);
            advance(14);
            tap(SDL_SCANCODE_R);
            tick();
            const int duration = game.reload_duration();
            expect(game.player().reloadTicks > 0, "grip check reload");
            advance(duration * 4 / 10);
            snap(prefix + "reload");
            advance(duration * 47 / 100);
            snap(prefix + "reseat");
        }
    };
    reviewGrips(false);
    // Compare identical flat sprint inputs with the shipping 0.2.1 motor profile.
    {
        birch::MotorConfig old;
        old.radius = .36F;
        old.standing_height = 1.72F;
        old.max_speed = 7.4F;
        old.jump_height = 1.35F;
        old.gravity = 29;
        old.ground_acceleration = 38;
        old.air_acceleration = 19;
        birch::CharacterMotor previous(arena.physics(), old, Arena::player_spawn());
        float start = 0, oldRange = 0;
        for (int t = 0; t < 150; ++t) {
            if (t == 44)
                start = previous.position().z;
            previous.fixed_step({{0, 0, -1}, t == 44, true}, stepSeconds);
            if (t > 45 && previous.grounded()) {
                oldRange = start - previous.position().z;
                break;
            }
        }
        float single = 0;
        for (int attempt = 0; attempt < 2; ++attempt) {
            deploy(SDL_SCANCODE_5);
            sendKey(SDL_SCANCODE_W, true);
            sendKey(SDL_SCANCODE_LSHIFT, true);
            for (int i = 0; i < 44; ++i)
                tick();
            const float initial = game.player().feet.z;
            tap(SDL_SCANCODE_SPACE);
            tick();
            for (int i = 1; i < 150 && game.player().airborne; ++i) {
                if (attempt && (i == 30 || i == 35))
                    tap(SDL_SCANCODE_SPACE);
                float vy = game.player().velocity.y;
                tick();
                if (attempt && i == 30)
                    expect(game.player().traversal.airJumpUsed && game.player().velocity.y > vy + 6,
                           "air jump not applied");
                if (attempt && i == 35)
                    expect(game.player().velocity.y < vy, "third jump accepted");
            }
            float range = initial - game.player().feet.z;
            if (!attempt)
                single = range;
            expect(!game.player().airborne &&
                       (attempt ? range > single + 3.F : range > oldRange + 1.F),
                   "horizontal jump reach");
            std::cout << "PASS pilot " << (attempt ? "double" : "single") << " reach " << range
                      << " m, previous single " << oldRange << " m\n";
            tick();
            expect(!game.player().traversal.airJumpUsed, "air jump did not rearm on landing");
        }
        float prior = 100.F;
        for (int i = 0; i < 3; ++i) {
            deploy(static_cast<Key>(SDL_SCANCODE_1 + i));
            sendKey(SDL_SCANCODE_W, true);
            sendKey(SDL_SCANCODE_LSHIFT, false);
            for (int j = 0; j < 20; ++j)
                tick();
            const auto walk = -game.player().velocity.z;
            sendKey(SDL_SCANCODE_LSHIFT, true);
            for (int j = 0; j < 31; ++j)
                tick();
            expect(walk > 5.F && -game.player().velocity.z > walk * 1.8F, "SDL walker sprint");
            if (!film)
                snap("run-" + std::to_string(i + 1));
            tap(SDL_SCANCODE_SPACE);
            float launch = 0, peak = 0;
            int delay = 0;
            for (int t = 0; t < 110; ++t) {
                float beforeZ = game.player().feet.z;
                tick();
                auto &p = game.player();
                if (!delay && p.velocity.y > 2) {
                    delay = t + 1;
                    launch = beforeZ;
                }
                peak = std::max(peak, p.feet.y);
                if (delay && !p.airborne && t > delay + 1)
                    break;
            }
            float range = launch - game.player().feet.z;
            expect(delay == 6 + 3 * i && peak > .85F && peak < 1.7F && range > 1.2F &&
                       range < prior && game.player().jetFuel == Player::jetCapacity,
                   "walker jump profile");
            prior = range;
            std::cout << "PASS " << frame(game.player().chassis).name << " jump delay " << delay
                      << " ticks, peak " << peak << " m, reach " << range << " m\n";
        }
    }
    tap(SDL_SCANCODE_ESCAPE);
    tick();
    for (int i = 0; i < 3; ++i)
        tap(SDL_SCANCODE_DOWN);
    tap(SDL_SCANCODE_RETURN);
    tick();
    expect(game.gauntlet() && game.player().chassis == Chassis::pilot && !keys.paused(),
           "Gauntlet menu entry");
    reviewGrips(true);
    {
        std::ofstream jumps;
        if (!evidence.empty() && !film) {
            jumps.exceptions(std::ios::failbit | std::ios::badbit);
            jumps.open(evidence / "pilot-jumps.csv");
            jumps << "jumps,tick,height_m,vertical_mps,grounded\n";
        }
        measure_gauntlet(game, sendKey, tap, tick, jumps.is_open() ? &jumps : nullptr);
    }
    tap(SDL_SCANCODE_G);
    tick();
    mouse(0, 1.2F);
    tap(SDL_SCANCODE_E);
    tick();
    expect(!game.player().hook.active && !game.player().hook.cooldown, "sky miss spent grapple");
    const Vec3 pad = course::anchors.front() - game.camera().eye;
    mouse(0, std::atan2(pad.y, -pad.z));
    tap(SDL_SCANCODE_E);
    tick();
    sendKey(SDL_SCANCODE_A, true);
    for (int i = 0; i < 19; ++i)
        tick();
    sendKey(SDL_SCANCODE_A, false);
    expect(game.player().hook.active && game.player().velocity.x > 3.F &&
               game.player().velocity.z < -10.F,
           "grapple steering");
    tap(SDL_SCANCODE_SPACE);
    tick();
    expect(!game.player().hook.active && game.player().hook.charges() == 1 &&
               game.player().velocity.y > 8.F,
           "jump release or first grapple charge");
    const auto again = course::anchors.front() - game.camera().eye;
    mouse(std::atan2(again.x, -again.z), std::atan2(again.y, std::hypot(again.x, again.z)));
    tap(SDL_SCANCODE_E);
    tick();
    expect(game.player().hook.active && game.player().hook.charges() == 0,
           "second latch during recharge");
    tap(SDL_SCANCODE_E);
    tick();
    tap(SDL_SCANCODE_E);
    tick();
    expect(!game.player().hook.active && game.player().hook.cooldown > Hook::recharge,
           "third latch before recharge");
    const auto feedback = [&](int slot, const std::string &name, int rounds = 1) {
        tap(SDL_SCANCODE_G);
        tick();
        tap(static_cast<Key>(SDL_SCANCODE_1 + slot));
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
        const int burst = (rounds - 1) * pilot_gun(slot).shot.cooldownTicks;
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
    tap(SDL_SCANCODE_ESCAPE);
    tick();
    for (int i = 0; i < 3; ++i)
        tap(SDL_SCANCODE_DOWN);
    tap(SDL_SCANCODE_RETURN);
    tick();
    snap("staging");
    const auto rows = course::plates;
    auto lookAt = [&](float yaw, float pitch) {
        if (film) {
            for (int turn = 0; turn < 35; ++turn) {
                const auto &p = game.player();
                float dy = std::remainder(yaw - p.yaw, 6.2831853F), dp = pitch - p.pitch;
                if (std::abs(dy) + std::abs(dp) < .008F)
                    break;
                mouse(p.yaw + std::clamp(dy, -.155F, .155F), p.pitch + std::clamp(dp, -.09F, .09F));
                tick();
            }
        }
        mouse(yaw, pitch);
        tick();
    };
    auto takeVisible = [&] {
        sendKey(SDL_SCANCODE_W, false);
        sendKey(SDL_SCANCODE_D, false);
        sendKey(SDL_SCANCODE_A, false);
        for (int i = 0; i < 23; ++i)
            tick();
        for (int i = 0; i < course::count; ++i) {
            if (game.score().down[i])
                continue;
            const auto point = rows[i] + Vec3{0, 1.2F, 0};
            auto delta = point - game.camera().eye;
            if (lengthSquared(delta) > 35.F * 35.F ||
                arena.physics().raycast(game.camera().eye, delta))
                continue;
            lookAt(std::atan2(delta.x, -delta.z),
                   std::atan2(delta.y, std::hypot(delta.x, delta.z)));
            sendButton(SDL_BUTTON_LEFT, true);
            sendButton(SDL_BUTTON_LEFT, false);
            tick();
            for (int j = 0; j < 12; ++j)
                tick();
        }
        lookAt(0, 0);
    };
    int oldBest = 0;
    for (int lap = 0; lap < 2; ++lap) {
        if (lap && film)
            movieTick = 0;
        tap(SDL_SCANCODE_G);
        tick();
        expect(game.score().started < 0 && game.score().hits == 0 && game.score().best == oldBest,
               "retry staging or personal best");
        bool preSpent = false, wallRefilled = false, flumeClear = false, shaftClear = false;
        int bridgeTick = -100, shaftLaunchTick = -100;
        bool passedLow = false, usedAirJump = false, bankBoost = false, bridgeJump = false,
             recovery = false, rejoined = false;
        bool firstJump = false, kick = false, secondWall = false, slide = false, bigJump = false,
             doubleJump = false, lastJump = false, firstWall = false;
        bool hooked = false, released = false;
        std::array<bool, 14> galleries{};
        sendKey(SDL_SCANCODE_LSHIFT, true);
        for (int t = 0; t < 5100 && game.phase() == Phase::active; ++t) {
            auto p = game.player();
            float x = p.feet.x - course::origin, z = p.feet.z;
            if (lap && !p.airborne) {
                constexpr std::array<float, 14> stands{-1.F,   -36.F,  -56.F,  -80.F,  -103.F,
                                                       -119.F, -145.F, -158.F, -172.F, -199.F,
                                                       -213.F, -236.F, -257.F, -311.F};
                for (size_t i = 0; i < stands.size(); ++i)
                    if (!galleries[i] && z <= stands[i]) {
                        galleries[i] = true;
                        takeVisible();
                    }
            }
            sendKey(SDL_SCANCODE_W, true);
            float targetX = kick ? -1.68F : lap && !preSpent ? 0.F : 1.68F;
            if (z < -34)
                targetX = z < -55 ? 2.1F : 0.F;
            if (z < -99)
                targetX = z > -121   ? -4.F
                          : z > -137 ? 4.F
                          : z > -153 ? 1.F
                          : z > -178 ? 2.F
                          : z > -207 ? -2.F
                          : z > -221 ? 1.F
                          : z > -237 ? -4.F
                                     : 2.8F;
            if (z < -259 && z > -300)
                targetX = -3.F;
            if (lap && !hooked && z < -263.F) {
                auto delta = course::anchors.back() - game.camera().eye;
                mouse(std::atan2(delta.x, -delta.z),
                      std::atan2(delta.y, std::hypot(delta.x, delta.z)));
                tap(SDL_SCANCODE_E);
                tick();
                expect(game.player().hook.active && game.player().hook.anchor.z < -291.F,
                       "final grapple missed");
                hooked = true;
                continue;
            }
            if (hooked && !released && z < -278.F) {
                std::cout << "Skyhook release at " << x << "," << p.feet.y << "," << z << " speed "
                          << length(p.velocity) << " active " << p.hook.active << "\n";
                snap("skyhook");
                expect(p.hook.active && p.feet.y > 9.F, "grapple lost tension");
                tap(SDL_SCANCODE_E);
                mouse(0, -.13F);
                tick();
                expect(!game.player().hook.active && game.player().velocity.z < -14.F,
                       "grapple release lost momentum");
                released = true;
                continue;
            }
            sendKey(SDL_SCANCODE_A, x < targetX - .10F);
            sendKey(SDL_SCANCODE_D, x > targetX + .10F);
            if (!firstJump && z < (lap ? -6.F : -10.F)) {
                tap(SDL_SCANCODE_SPACE);
                firstJump = true;
            }
            if (lap && firstJump && !preSpent && z < -8.F) {
                tap(SDL_SCANCODE_SPACE);
                tick();
                preSpent = game.player().traversal.airJumpUsed;
                continue;
            }
            if (preSpent && p.traversal.wallSide == -1 && p.traversal.wallTicks >= 3 &&
                !p.traversal.airJumpUsed)
                wallRefilled = true;
            if (p.traversal.wallSide == -1)
                firstWall = true;
            if (!kick && p.traversal.wallSide == -1 && z < -19.3F) {
                tap(SDL_SCANCODE_SPACE);
                kick = true;
            }
            if (kick && !bankBoost && !p.traversal.wallSide && z < -20.85F) {
                tap(SDL_SCANCODE_SPACE);
                bankBoost = true;
            }
            if (z < -181 && z > -191 && !p.airborne && p.feet.y < 2.8F) {
                expect(game.score().gate == 6, "catch floor bypassed gate");
                recovery = true;
            }
            if (lap && z < -189.8F && z > -190.5F && p.feet.y >= 3.38F)
                flumeClear = true;
            if (z < -75.85F && z > -76.5F && p.feet.y >= 1.98F)
                shaftClear = true;
            if (recovery && z < -192 && !p.airborne && p.feet.y > 3.F)
                rejoined = true;
            if (lap && !bridgeJump && z < -180.45F) {
                tap(SDL_SCANCODE_SPACE);
                bridgeJump = true;
                bridgeTick = game.tick();
            }
            if (lap && bridgeJump && game.tick() - bridgeTick == 23)
                tap(SDL_SCANCODE_SPACE);
            if (kick && p.traversal.wallSide == 1) {
                if (!secondWall && lap)
                    snap("wall-transfer");
                secondWall = true;
            }
            if (z < -51.5F && z > -54 && p.traversal.low && p.traversal.sliding)
                passedLow = true;
            if (bigJump && z > -76 && p.traversal.airJumpUsed)
                usedAirJump = true;
            if (!slide && z < -48.7F) {
                tap(SDL_SCANCODE_LCTRL);
                slide = true;
            }
            if (p.traversal.sliding && z < -52.F && z > -52.2F && lap)
                snap("low-passage");
            if (!bigJump && z < -65.25F) {
                tap(SDL_SCANCODE_SPACE);
                bigJump = true;
                shaftLaunchTick = game.tick();
            }
            if (bigJump && !doubleJump && game.tick() - shaftLaunchTick >= 23) {
                tap(SDL_SCANCODE_SPACE);
                doubleJump = true;
            }
            if (!lastJump && z < -85.1F) {
                tap(SDL_SCANCODE_SPACE);
                lastJump = true;
            }
            const Vec3 prev = game.player().feet;
            tick();
            if (lap && !evidence.empty() && !film) {
                for (auto [line, name] :
                     std::array<std::pair<int, const char *>, 4>{{{-105, "press-hall"},
                                                                  {-166, "quench-flume"},
                                                                  {-212, "fan-gallery"},
                                                                  {-270, "return-gantry"}}})
                    if (prev.z > line && game.player().feet.z <= line)
                        snap(name);
            }
        }
        auto s = game.score();
        if (!lap && !(recovery && rejoined))
            std::cout << "Recovery flags " << recovery << " " << rejoined << "\n";
        auto p = game.player();
        std::cout << "Gauntlet lap " << lap + 1 << " at " << p.feet.x - course::origin << ","
                  << p.feet.y << "," << p.feet.z << " gates " << s.gate << " wall " << firstWall
                  << "/" << secondWall << " sliding " << passedLow << " air boost " << usedAirJump
                  << " kick " << kick << " double " << doubleJump << " raw " << s.raw << " hits "
                  << s.hits << " adjusted " << s.adjusted() << " best " << s.best << " path "
                  << runDistance << " m, shaft/flume high " << shaftClear << "/" << flumeClear
                  << " recharged " << wallRefilled << " recovery " << recovery << "/" << rejoined
                  << "\n";
        expect(game.phase() == Phase::victory &&
                   s.gate == static_cast<int>(course::splits.size()) && firstWall && kick &&
                   secondWall && doubleJump && usedAirJump && passedLow,
               "SDL course finish and transfers");
        expect(!lap || (wallRefilled && shaftClear && flumeClear && released),
               "fast line missed a physical transfer");
        expect(lap || (recovery && rejoined), "missed flume jump did not recover");
        expect((lap ? s.hits == course::count : s.hits == 0) && s.raw > 0 &&
                   s.adjusted() == s.raw + (15 - s.hits) * 120,
               "course clock or missed-target penalty");
        oldBest = oldBest ? std::min(oldBest, s.adjusted()) : s.adjusted();
        expect(s.best == oldBest, "personal record");
        if (lap) {
            snap("finish");
            if (film) {
                for (int hold = 0; hold < 50; ++hold)
                    tick();
                movieTick = -1;
            }
        }
    }
    deploy(SDL_SCANCODE_5);
    expect(!game.gauntlet() && game.defenders().size() == 4, "return to Sunspire");
    if (!evidence.empty()) {
        const auto testFile =
            evidence / ("record-test-" + std::to_string(SDL_GetTicksNS()) + ".sqlite");
        {
            CourseRecord record(testFile);
            expect(record.best() == 0 && record.submit(oldBest) && record.submit(oldBest + 120),
                   "record insert/update");
        }
        {
            CourseRecord reopened(testFile);
            expect(reopened.best() == oldBest, "record lost on reopen");
        }
        std::filesystem::remove(testFile);
        std::cout << "PASS adjusted record survives reopen and slower submission\n";
    }
    tap(SDL_SCANCODE_C);
    tick();
    expect(!game.player().traversal.low, "stationary slide accepted");
    sendKey(SDL_SCANCODE_W, true);
    sendKey(SDL_SCANCODE_LSHIFT, true);
    for (int t = 0; t < 42; ++t)
        tick();
    const auto entry = game.player().feet;
    const float preSpeed = std::hypot(game.player().velocity.x, game.player().velocity.z);
    tap(SDL_SCANCODE_LCTRL);
    tick();
    expect(game.player().traversal.low && game.player().traversal.sliding, "sprint slide rejected");
    const float boosted = std::hypot(game.player().velocity.x, game.player().velocity.z);
    expect(boosted > preSpeed * 1.08F && boosted < preSpeed * 1.15F,
           "clean sprint entry has no bounded boost");
    for (int t = 0; t < 12; ++t)
        tick();
    snap("slide");
    const float distance = length(game.player().feet - entry);
    const float slideSpeed = std::hypot(game.player().velocity.x, game.player().velocity.z);
    expect(distance > 1.4F && slideSpeed < boosted &&
               game.camera().eye.y - game.player().feet.y < 1.1F,
           "slide drag or eye height");
    tap(SDL_SCANCODE_SPACE);
    tick();
    expect(game.player().velocity.y > 2.F && game.player().traversal.sliding == 0 &&
               std::hypot(game.player().velocity.x, game.player().velocity.z) > slideSpeed * .87F,
           "slide jump failed to carry momentum");
    sendKey(SDL_SCANCODE_W, false);
    sendKey(SDL_SCANCODE_LSHIFT, false);
    std::cout << "PASS SDL sprint slide " << preSpeed << " to " << slideSpeed << " m/s, "
              << distance << " m before jump, takeoff " << game.player().velocity.y
              << " m/s; boost " << boosted << " m/s\n";
    for (int sign : {-1, 1}) {
        deploy(SDL_SCANCODE_5);
        const Key side = sign > 0 ? SDL_SCANCODE_D : SDL_SCANCODE_A;
        sendKey(side, true);
        sendKey(SDL_SCANCODE_LSHIFT, true);
        for (int t = 0; t < 81; ++t)
            tick();
        sendKey(side, false);
        sendKey(SDL_SCANCODE_W, true);
        for (int t = 0; t < 20; ++t)
            tick();
        tap(SDL_SCANCODE_SPACE);
        tick();
        bool seen = false;
        int steps = 0;
        for (int t = 0; t < 80; ++t) {
            tick();
            const auto &m = game.player().traversal;
            if (m.wallSide == sign) {
                seen = true;
                ++steps;
                if (sign > 0 && (steps == 4 || steps == 13))
                    mouse(steps == 4 ? -.98F : 0.F, 0);
                if (steps == 14) {
                    snap(sign < 0 ? "wall-left" : "wall-right");
                    const auto view = game.camera();
                    expect(view.roll == m.lean && view.roll * sign < -.08F &&
                               view.axes().right.y * sign > .07F,
                           "camera must lean away from the wall");
                    if (sign < 0)
                        break;
                }
            } else if (seen)
                break;
        }
        if (!seen)
            std::cerr << "wall replay sign " << sign << " pos " << game.player().feet.x << ","
                      << game.player().feet.y << "," << game.player().feet.z << "\n";
        expect(seen && steps >= 14, "airborne wall run");
        if (sign < 0) {
            auto n = game.player().traversal.wallNormal;
            tap(SDL_SCANCODE_SPACE);
            tick();
            expect(game.player().velocity.y > 4 && dot(game.player().velocity, n) > 2.F &&
                       !game.player().traversal.wallSide,
                   "wall kick impulse");
        }
        for (int t = 0; t < 100; ++t)
            tick();
        expect(!game.player().traversal.wallSide, "unlimited wall contact");
        expect(game.player().traversal.lean == 0.F, "camera stayed banked after wall run");
        std::cout << "PASS SDL " << (sign < 0 ? "left wall with kick" : "right wall and release")
                  << ", " << steps << " contact ticks\n";
    }
    deploy(SDL_SCANCODE_2);
    sendButton(SDL_BUTTON_LEFT, true);
    sendButton(SDL_BUTTON_LEFT, false);
    tick();
    const auto before = game.player();
    const auto savedTick = game.tick(), savedKills = game.kills(), savedSector = game.sector();
    const auto savedEnemy = game.defenders().front();
    tap(SDL_SCANCODE_ESCAPE);
    tick();
    expect(keys.menu.page == Screen::pause, "Escape failed to pause");
    snap("pause");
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
    for (int count : {19, 25}) {
        auto oldMap = prefs.current.keyBindings;
        size_t end = 0;
        for (int i = 0; i < count; ++i)
            end = oldMap.find(',', end) + 1;
        oldMap.resize(end);
        const Key used = count == 19 ? SDL_SCANCODE_N : SDL_SCANCODE_8;
        oldMap.replace(0, oldMap.find(','), std::to_string(used));
        restored.restore(oldMap);
        restored.refresh(prefs.current.settings);
        expect(restored.translate(used) == SDL_SCANCODE_W &&
                   restored.translate(SDL_SCANCODE_W) == SDL_SCANCODE_R &&
                   (count == 19 ? restored.prompts.night != "N"
                                : restored.prompts.slots[heavyARSlot] != "8"),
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
    tap(SDL_SCANCODE_DOWN);
    tap(SDL_SCANCODE_DOWN);
    tap(SDL_SCANCODE_RETURN);
    tick();
    expect(keys.menu.page == Screen::deploy, "pause deployment selection");
    snap("deployment");
    tap(SDL_SCANCODE_ESCAPE);
    tick();
    expect(keys.menu.page == Screen::pause && keys.running, "selection back");
    for (int i = 0; i < 40; ++i)
        tick();
    expect(game.tick() == savedTick && game.kills() == savedKills && game.sector() == savedSector &&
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
    for (int i = 0; i < 4; ++i)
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
    tap(SDL_SCANCODE_RETURN);
    tick();
    expect(keys.menu.page == Screen::timeOfDay, "private city clock choice");
    tap(SDL_SCANCODE_DOWN);
    tap(SDL_SCANCODE_RETURN);
    tick();
    expect(keys.menu.request == PauseMenu::Request::host && keys.menu.address == "127.0.0.1" &&
               keys.menu.launchTime == HarborTime::cycle,
           "Explore Cinder Harbor must open a private city");
    keys.menu.request = {};
    tap(SDL_SCANCODE_DOWN);
    tap(SDL_SCANCODE_RETURN);
    tick();
    expect(keys.menu.request == PauseMenu::Request::host && keys.menu.downtown,
           "local Domination menu");
    keys.menu.request = {};
    tap(SDL_SCANCODE_DOWN);
    tap(SDL_SCANCODE_RETURN);
    tick();
    expect(!keys.running, "explicit quit did not exit");
    std::cout << "PASS SDL pause, stock settings, deployment back, exact frozen run, Resume and "
                 "explicit Quit\n";
    SDL_QuitSubSystem(SDL_INIT_EVENTS);
    std::cout << "PASS SDL event replay, eight direct-fire pilot slots and Sparrow lock rejection, "
                 "powered takeoff, "
                 "bank and cockpit\n";
    if (!sound.check())
        throw std::runtime_error("audio decode or playback regression");
    std::cout << "PASS key mapping, held movement, tap fire, four Titan deployments, pilot "
                 "deployment and all nine pilot slots\n";
}

void play(birch::Renderer &renderer, Arena &arena, const std::filesystem::path &assets,
          stock::PreferencesStore &prefs, CourseRecord &record, std::string invite) {
    Game solo(arena);
    solo.load_best(record.best());
    Sound sound(assets, true);
    stock::WorldGamepad controller(true);
    bool wasSliding = false, wasBoosting = false;
    Controls controls;
    controls.pad = &controller;
    controls.menu.bindings.restore(prefs.current.keyBindings);
    controls.menu.bindings.refresh(prefs.current.settings);
    apply_view_settings(solo, sound, prefs.current);
    birch::app::GraphicsLab lab{"BitTitan"};
    auto *window = renderer.window();
    if (!window)
        throw std::runtime_error("Interactive play requires a window");
    SDL_SetWindowMinimumSize(window, 800, 550);
    controls.menu.open(Screen::pause);
    using Request = PauseMenu::Request;
    auto &menu = controls.menu;
#if defined(_WIN32) || defined(__linux__)
    std::unique_ptr<Arena> basin;
    std::unique_ptr<BasinHost> host;
    std::jthread worker;
#ifdef _WIN32
    birch::identity::AccountJoin<BasinAccounts> account;
    std::optional<birch::identity::ServerStatusProbe<BasinAccounts>> probe;
    std::optional<birch::identity::ServerStatusProbe<BasinAccounts>> downtownProbe;
    bool browserOpened{};
#endif
    bool signingIn{};
    std::unique_ptr<BasinClient> client;
    if (!invite.empty())
        menu.request = Request::join;
    auto leave = [&](std::string message) {
        client.reset();
#ifdef _WIN32
        account.stop();
        browserOpened = false;
#endif
        signingIn = false;
        worker = std::jthread{};
        host.reset();
        menu.online = menu.hosting = menu.downtown = false;
        menu.preview = menu.submit = -1;
        controls.clear();
        controls.deployment = -1;
        menu.open(message.empty() ? Screen::pause : Screen::lobby);
        menu.feedback(std::move(message));
        SDL_SetWindowRelativeMouseMode(window, false);
        sound.new_run();
        apply_view_settings(solo, sound, prefs.current);
    };
#else
    (void)invite;
#endif
    birch::DrawList scene, translucent, ui, foreground;
    using Clock = std::chrono::steady_clock;
    auto previous = Clock::now();
    double accumulated = 0, averaged = .016;
    while (controls.running) {
        const auto now = Clock::now();
        const auto elapsed = std::chrono::duration<double>(now - previous).count();
        previous = now;
        averaged = std::lerp(averaged, elapsed, .06);
        const bool wasSelecting = controls.paused();
        Game *activeGame = &solo;
#if defined(_WIN32) || defined(__linux__)
        if (client && client->ready())
            activeGame = &client->view;
#endif
        auto &game = *activeGame;
#if defined(_WIN32) || defined(__linux__)
#ifdef _WIN32
        if (menu.page == Screen::lobby && !signingIn && !client) {
            if (!probe)
                probe.emplace();
            menu.server = probe->poll(5, true);
            if (!downtownProbe)
                downtownProbe.emplace();
            menu.downtownServer = downtownProbe->poll(12, true, true);
        } else {
            probe.reset();
            downtownProbe.reset();
        }
#endif
        menu.publicBytes = client ? client->publicBytes : 0;
        menu.privateBytes = client ? client->privateBytes : 0;
        if (signingIn || (client && !client->ready())) {
            // Modal while joining. A second Host action must never replace
            // the server still owned by the current worker.
            SDL_Event event;
            bool cancel = false;
            while (SDL_PollEvent(&event)) {
                if (lab.event(event) && event.type != SDL_EVENT_WINDOW_FOCUS_LOST)
                    continue;
                if (event.type == SDL_EVENT_QUIT || event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED)
                    controls.running = false;
                if (event.type == SDL_EVENT_KEY_DOWN && event.key.scancode == SDL_SCANCODE_ESCAPE)
                    cancel = true;
            }
            if (cancel) {
                leave({});
                continue;
            }
        } else
#endif
            events(controls, game, sound, renderer, prefs, &lab, elapsed);
        menu.update(renderer, prefs.current.settings, game, elapsed);
        if (game.domination())
            menu.locked = !game.match().available(DominationMatch::team(game.match().local));
        if (!controls.running)
            break;
        auto request = std::exchange(menu.request, Request::none);
#if defined(_WIN32) || defined(__linux__)
        try {
            if (request == Request::leave) {
                leave({});
                continue;
            }
#ifdef _WIN32
            if (request == Request::discord) {
                std::string error;
                if (!account.start(birch::identity::PartyLogin::discord,
                                   birch::identity::configuredServer, menu.pilotName, error,
                                   menu.downtown))
                    throw std::runtime_error(error);
                signingIn = true;
            }
            if (signingIn) {
                std::string url, ticket, error;
                account.poll(url, ticket, error);
                if (!error.empty())
                    throw std::runtime_error(error);
                if (!url.empty()) {
                    if (!SDL_OpenURL(url.c_str()))
                        throw std::runtime_error("Could not open Discord in your browser.");
                    browserOpened = true;
                }
                if (ticket.empty()) {
                    stock::draw_loading(renderer, menu.downtown ? "Domination" : "Cinder Harbor",
                                        browserOpened
                                            ? "Finish Discord sign-in in your browser. Esc cancels."
                                            : "Contacting server... Esc cancels.");
                    SDL_Delay(8);
                    continue;
                }
                signingIn = false;
                invite = std::move(ticket);
                request = Request::join;
            }
#else
            if (request == Request::discord)
                throw std::runtime_error("Discord play requires the Windows build.");
#endif
            if (request == Request::copy && host)
                menu.feedback(SDL_SetClipboardText(host->invite().c_str())
                                  ? "Invite copied."
                                  : "Clipboard unavailable.");
            if (request == Request::host || request == Request::join) {
                if (request == Request::host) {
                    host = std::make_unique<BasinHost>(menu.address, 0, menu.launchTime,
                                                       menu.downtown);
                    invite = host->invite();
                    worker = std::jthread([server = host.get()](std::stop_token stop) {
                        try {
                            server->run(stop);
                        } catch (const std::exception &error) {
                            std::cerr << "Basin host: " << error.what() << '\n';
                        }
                    });
                } else if (invite.empty()) {
                    std::unique_ptr<char, decltype(&SDL_free)> text(SDL_GetClipboardText(),
                                                                    SDL_free);
                    if (text && std::string_view(text.get()).size() <= 128)
                        invite = text.get();
                }
                if (!birch::identity::decode_opaque_invite(invite)) {
                    invite.clear();
                    throw std::runtime_error("Copy a BitTitan invite first.");
                }
                if (!basin || basin->downtown() != menu.downtown) {
                    stock::draw_loading(renderer, menu.downtown ? "Domination" : "Cinder Harbor",
                                        menu.downtown ? "Building Downtown..."
                                                      : "Preparing the landing strip...");
                    basin = std::make_unique<Arena>(menu.downtown ? Arena::Layout::downtown
                                                                  : Arena::Layout::basin);
                    upload_arena(renderer, *basin);
                }
                client = std::make_unique<BasinClient>(*basin, std::exchange(invite, {}));
                apply_view_settings(client->view, sound, prefs.current);
                accumulated = 0;
            }
            if (client) {
                const bool initial = !client->ready();
                const bool updated = client->poll();
                if (initial) {
                    if (!client->ready()) {
                        stock::draw_loading(renderer,
                                            menu.downtown ? "Domination" : "Cinder Harbor",
                                            "Connecting...");
                        SDL_Delay(5);
                        continue;
                    }
                    menu.online = true;
                    menu.hosting = bool(host) && !menu.downtown;
                    controls.clear();
                    menu.open(menu.downtown ? Screen::loadout : Screen::play);
                    SDL_SetWindowRelativeMouseMode(window, !menu.downtown);
                    sound.new_run();
                    continue;
                }
                if (updated && game.player().wreckTicks) {
                    controls.clear();
                    controls.deployment = -1;
                    if (menu.page == Screen::deploy) {
                        menu.open(Screen::play);
                        SDL_SetWindowRelativeMouseMode(window, true);
                    }
                }
                if (updated)
                    sound.step(game, controls.paused());
                accumulated += std::min(.15, elapsed);
                while (accumulated >= stepSeconds) {
                    auto intent = controls.paused() ? Input{} : controls.consume(game.player().chassis == Chassis::goliath);
                    if (game.domination()) {
                        intent.loadout = std::exchange(menu.submit, -1);
                        if (menu.preview >= 0 && !controls.paused()) {
                            if (intent.focus || game.player().armor <= 0)
                                menu.preview = -1;
                            else if (is_aircraft(Chassis(menu.preview)) || intent.fire) {
                                controls.deployment = std::exchange(menu.preview, -1);
                                controls.trigger(false);
                            }
                            intent.fire = false;
                        }
                    } else
                        intent.interact = false;
                    client->send(intent, std::exchange(controls.deployment, -1));
                    accumulated -= stepSeconds;
                }
            }
        } catch (const std::exception &error) {
            invite.clear();
            leave(error.what());
            continue;
        }
#else
        if (request != Request::none)
            menu.feedback("Multiplayer requires Windows or Linux.");
#endif
        if (!menu.online) {
            if (controls.paused() || wasSelecting)
                accumulated = 0;
            else
                accumulated += std::min(.15, elapsed);
            while (accumulated >= stepSeconds) {
                const bool active = game.phase() == Phase::active;
                game.step(controls.consume());
                if (active && game.gauntlet() && game.phase() == Phase::victory) {
                    if (!record.submit(game.score().adjusted()))
                        std::cerr << "Gauntlet record could not be saved\n";
                    game.load_best(record.best());
                }
                sound.step(game);
                accumulated -= stepSeconds;
            }
        }
        const auto &pilot = game.player();
        const bool feedback = !controls.paused() && pilot.armor > 0 &&
                              pilot.chassis == Chassis::pilot;
        if (feedback && !wasSliding && pilot.traversal.sliding &&
            controller.held(SDL_GAMEPAD_BUTTON_EAST))
            controller.rumble(14500, 6300, 65);
        if (feedback && !wasBoosting && pilot.jetTicks && controller.held(SDL_GAMEPAD_BUTTON_SOUTH))
            controller.rumble(8000, 12500, 55);
        wasSliding = pilot.traversal.sliding;
        wasBoosting = pilot.jetTicks != 0;
        auto camera = game.camera(controls.pending_input());
        camera.graphics = lab.resolve();
        scene.vertices.clear();
        translucent.vertices.clear();
        ui.vertices.clear();
        foreground.vertices.clear();
        auto prompts = controls.prompts(pilot.chassis);
        prompts.preview = menu.preview;
        prompts.scoreboard = controls.scoreboard();
        const auto casters = draw_game(
            game, camera, scene, translucent, ui, foreground, renderer.width(), renderer.height(),
            controls.menu.page == Screen::deploy, prompts);
        if (controls.menu.panel()) {
            ui.vertices.clear();
            controls.menu.draw(ui, renderer, prefs.current);
        } else if (!controls.paused()) {
            controls.frames.add(static_cast<float>(elapsed * 1000));
            controls.speed.add(length(pilot.velocity));
            if (controls.diagnostics) {
                const auto style = ui.text_style;
                ui.text_style = birch::DrawList::TextStyle::personal;
                const stock::DebugPanel panel{ui, 12, 45, 302};
                panel.box(game.basin() ? 208.F : 166.F);
                panel.frames(controls.frames, elapsed * 1000);
                char label[120]{};
                std::snprintf(label, sizeof(label), "SPEED   %.1f m/s    /    0-100 m/s", double(length(pilot.velocity)));
                panel.line(74, label, stock::debugMint);
                panel.graph(92, controls.speed, 100.F, stock::debugMint);
                std::snprintf(label, sizeof(label), "XYZ   %.1f  %.1f  %.1f     View %.0f m",
                              double(pilot.feet.x), double(pilot.feet.y), double(pilot.feet.z), double(game.drawDistance));
                panel.line(140, label);
                if (game.basin()) {
                    const AirPopulation air(game);
                    std::snprintf(label, sizeof(label), "AIR   %d Hornets   %d Locusts", air.hornets,
                                  air.locusts);
                    panel.line(160, label, stock::debugMint);
                    std::snprintf(label, sizeof(label), "NET   %u public   %u private   / 4096 B",
                                  menu.publicBytes, menu.privateBytes);
                    panel.line(180, label);
                }
                ui.text_style = style;
            }
            auto &currentSettings = prefs.current.settings;
            std::string read = stock::status_readouts(
                currentSettings.showFps
                    ? std::to_string(std::lround(1. / std::max(averaged, .001))) + " FPS"
                    : "",
                currentSettings.showCoordinates
                    ? "XYZ " + std::to_string(std::lround(game.player().feet.x)) + " " +
                          std::to_string(std::lround(game.player().feet.y)) + " " +
                          std::to_string(std::lround(game.player().feet.z))
                    : "",
                currentSettings.showGameTime ? std::to_string(game.tick() / 60) + " s" : "");
            if (!read.empty())
                stock::draw_status_hud(ui, static_cast<float>(renderer.width()), "BitTitan", read);
        }
        const auto fps = static_cast<float>(1. / std::max(averaged, .001));
        lab.draw(ui, static_cast<float>(renderer.width()), static_cast<float>(renderer.height()),
                 fps, renderer.graphics_status());
        present(renderer, game, camera, scene, translucent, ui, foreground, false, casters);
        if (const int cap = stock::WorldSettings::targets[prefs.current.settings.target]) {
            const double rest =
                1. / cap - std::chrono::duration<double>(Clock::now() - now).count();
            if (rest > 0)
                SDL_DelayNS(static_cast<Uint64>(rest * 1.e9));
        }
    }
}
} // namespace
} // namespace bittitan

int main(int argc, char **argv) {
    using namespace bittitan;
    std::filesystem::path database;
    try {
        const std::string_view option = argc > 1 ? argv[1] : "";
        const bool courseFilm = argc == 3 && option == "--record-gauntlet";
        const bool small = argc == 3 && option == "--playtest-small";
        const bool playtest = courseFilm || small || (argc == 3 && option == "--playtest");
        const bool check = playtest || (argc == 2 && option == "--check");
        if (argc == 2 && option == "--version") {
            std::cout << "BitTitan " BITTITAN_VERSION "\n";
            return 0;
        }
        if (argc == 2 && option == "--engine-version") {
            std::cout << "Birch " BIRCH_VERSION "\n";
            return 0;
        }
        if (argc == 2 && option == "--identity-status") {
            birch::identity::DiscordOAuthProvider discord;
            birch::identity::GuestIdentityProvider guest("Pilot");
            std::cout << "BitTitan " BITTITAN_VERSION " | identity="
                      << (discord.configured() ? "discord+guest" : "guest") << "\n";
            return 0;
        }
        std::string invite;
#if defined(_WIN32) || defined(__linux__)
        if (argc >= 3 && option == "--coop-host") {
            std::uint16_t port{};
            std::string_view number = argv[2];
            const auto end = number.data() + number.size();
            auto [ptr, ec] = std::from_chars(number.data(), end, port);
            if (ec != std::errc{} || ptr != end)
                return 2;
            int arg = 3;
            std::string_view address = "127.0.0.1";
            if (arg < argc && std::string_view(argv[arg]) != "--time")
                address = argv[arg++];
            auto time = HarborTime::day;
            if (arg < argc) {
                if (arg + 2 != argc || std::string_view(argv[arg]) != "--time")
                    return 2;
                time = parse_harbor_time(argv[arg + 1]);
            }
            BasinHost host(address, port, time);
            std::cout << "Cinder Harbor invite=" << host.invite() << std::endl;
            host.run({});
            return 0;
        }
        if (argc == 3 && option == "--coop-join")
            invite = argv[2];
#endif
#if defined(_WIN32) || defined(__linux__)
        const bool basinFilm = argc == 3 && option == "--record-basin";
#else
        const bool basinFilm = false;
#endif
        const bool basinCheck = argc == 3 && option == "--basin-check";
        const bool overhead = argc == 3 && option == "--overhead";
        const bool cityViews =
            argc == 3 && (option == "--city-views" || option == "--domination-views");
        const bool record = argc == 3 && option == "--record";
        const bool sweep = argc == 3 && option == "--sweep";
        const bool capture = argc == 3 && (option == "--capture" || record || sweep || overhead ||
                                           basinCheck || basinFilm || cityViews);
        if (argc != 1 && !capture && !check && invite.empty()) {
            std::cerr
                << "bittitan [--check | --playtest DIR | --playtest-small DIR | --capture "
                   "DIR | --sweep DIR | "
                   "--coop-host PORT [IPv4] [--time day|night|cycle] | --coop-join INVITE | "
                   "--overhead DIR | --domination-views DIR | --city-views "
                   "DIR | --basin-check "
                   "DIR | --record-basin DIR | --record DIR | --record-gauntlet DIR | --version | "
                   "--engine-version]\n";
            return 2;
        }
        if ((capture || check) &&
            !SDL_SetHintWithPriority(SDL_HINT_VIDEO_DRIVER, "offscreen", SDL_HINT_OVERRIDE))
            throw std::runtime_error("Could not select offscreen video");
        const auto assets = birch::path_from_utf8(SDL_GetBasePath()) / "bittitan-foundry-assets";
        const auto checkout = assets.parent_path().parent_path().parent_path().parent_path();
        if (!small &&
            std::filesystem::is_regular_file(assets.parent_path() / "birch-development-root.txt") &&
            std::filesystem::is_regular_file(checkout / "games/bittitan/CMakeLists.txt"))
            stock::load_development_hud_font(checkout);
        if (!capture && !check) {
            char *dir = SDL_GetPrefPath("Birch", "BitTitan");
            if (dir) {
                database = birch::path_from_utf8(dir) / "preferences.sqlite";
                SDL_free(dir);
            }
        }
        stock::PreferencesStore prefs(database, defaults());
        auto size = prefs.current.settings.window;
        birch::Renderer renderer("BitTitan", assets,
                                 (overhead || cityViews)               ? 1920
                                 : small                               ? 800
                                 : sweep                               ? 768
                                 : (record || courseFilm || basinFilm) ? 960
                                                                       : size.width,
                                 overhead                              ? 1920
                                 : cityViews                           ? 1080
                                 : small                               ? 600
                                 : sweep                               ? 432
                                 : (record || courseFilm || basinFilm) ? 540
                                                                       : size.height,
                                 true, prefs.current.settings.antialiasing);
        load_materials(renderer, assets);
#if defined(_WIN32) || defined(__linux__)
        if (cityViews && option == "--domination-views") {
            capture_downtown(renderer, birch::path_from_utf8(argv[2]));
            return 0;
        }
        if (basinFilm) {
            record_basin(renderer, birch::path_from_utf8(argv[2]), assets);
            return 0;
        }
        if (basinCheck) {
            check_basin(renderer, birch::path_from_utf8(argv[2]));
            return 0;
        }
#endif
        if (cityViews) {
            capture_city(renderer, birch::path_from_utf8(argv[2]));
            return 0;
        }
        if (overhead) {
            capture_basin(renderer, birch::path_from_utf8(argv[2]));
            return 0;
        }
        if (check) {
            if (!run_game_checks())
                return 1;
            check_controls(renderer,
                           playtest ? birch::path_from_utf8(argv[2]) : std::filesystem::path{},
                           courseFilm);
            return 0;
        }
        Arena arena;
        upload_arena(renderer, arena);
        if (sweep)
            sweep_run(renderer, arena, birch::path_from_utf8(argv[2]));
        else if (record)
            record_run(renderer, arena, birch::path_from_utf8(argv[2]), assets);
        else if (capture)
            capture_run(renderer, arena, birch::path_from_utf8(argv[2]));
        else {
            CourseRecord highScore(
                database.empty() ? database : database.parent_path() / "course-skyhook-01.sqlite");
            play(renderer, arena, assets, prefs, highScore, invite);
        }
        return 0;
    } catch (const std::exception &error) {
        std::cerr << "BitTitan: " << error.what() << '\n';
        // Desktop launches may have no visible console. Keep only the latest
        // fatal exception for interactive runs, separate from automated checks.
        if (!database.empty()) {
            std::ofstream log(database.parent_path() / "last-error.log");
            log << "BitTitan " BITTITAN_VERSION "\n" << error.what() << '\n';
        }
        return 1;
    }
}
