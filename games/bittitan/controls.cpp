#include "controls.hpp"
#include "../../app/graphics_lab.hpp"
#include "arena.hpp"
#include "round_view.hpp"
#include <algorithm>
#include <iostream>
#include <utility>

namespace bittitan {
static_assert(pilotSlotKeys.size() == pilotSlots &&
              std::tuple_size_v<decltype(Prompts::slots)> == pilotSlots);
const Prompts &Controls::prompts(Chassis chassis) {
    if (!usingPad || !pad)
        return menu.bindings.prompts;
    auto &labels = padPrompts_;
    labels.pad = true;
    labels.details = menu.bindings.prompts.details;
    labels.bob = menu.bindings.prompts.bob;
    labels.picks = {"RB", "Up", "Right", "Down", "Left", "RS", "LB", "Y", "LS", "X"};
    labels.slots = {"RB",    "Up",    "Right", "Down",  "Left",  "RS",    "RS x2", "RS x3",
                    "RS x4", "RS x5", "RS x6", "RS x7", "RS x8", "RS x9", "RS x10"};
    labels.deploy = "Back";
    labels.left = "LS";
    labels.right = "LS";
    labels.run = "LS";
    labels.optic = "Left";
    labels.gunCycle = "RB";
    labels.reload = pad->button_label(SDL_GAMEPAD_BUTTON_WEST, "X");
    labels.camera = pad->button_label(SDL_GAMEPAD_BUTTON_NORTH, "Y");
    labels.grenade = labels.camera;
    labels.smoke = "Left";
    labels.rise = pad->button_label(SDL_GAMEPAD_BUTTON_SOUTH, "A");
    labels.dive = pad->button_label(SDL_GAMEPAD_BUTTON_EAST, "B");
    labels.thermal = "Up";
    labels.boom = "RS";
    labels.flare = "LS";
    labels.orbit = "LB";
    labels.boost = chassis == Chassis::aircraft ? labels.boom : labels.dive;
    labels.grapple = labels.freeLook = labels.track = "LB";
    labels.cycleTarget = "RS";
    labels.night = "Left";
    labels.fire = "RT";
    labels.aim = "LT";
    return labels;
}

void Controls::cycle_equipment(const Player &player, int direction) {
    const int count = player.chassis == Chassis::goliath ? 3
                      : player.chassis == Chassis::lynx  ? 2
                                                         : 0;
    if (paused() || player.targeting || !count || !direction)
        return;
    const int current = pending.weapon < 0 ? player.selected : pending.weapon;
    pending.weapon = (current + count + direction) % count;
}

void Controls::physical(Key code, bool down, Game &game, Sound &sound) {
    // The deployment picker is a menu with fixed numbered choices.
    const bool matchKey = game.basin() && (code == SDL_SCANCODE_T || code == SDL_SCANCODE_L);
    if (!matchKey &&
        (menu.page != Screen::deploy || code < SDL_SCANCODE_1 || code > SDL_SCANCODE_0))
        code = menu.bindings.translate(code);
    if (code != SDL_SCANCODE_UNKNOWN)
        key(code, down, game, sound);
}

void Controls::range_down(bool pressed, Uint64 now, const Game &game) {
    if (paused() || !game.firing_range() || game.player().chassis != Chassis::pilot) {
        rangeDown_.reset();
        return;
    }
    if (pressed)
        rangeDown_ = now;
    else if (rangeDown_) {
        if (now - *rangeDown_ >= 300)
            pending.weapon = 3;
        else
            pending.ability[0] = true;
        rangeDown_.reset();
    }
}

void Controls::controller(SDL_GamepadButton button, Game &game, Sound &sound) {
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
        if (game.team_match()) {
            const auto &seat = game.match().roster[game.match().local];
            code = !game.match().pilot_only() && seat.can_call() && game.player().armor > 0
                       ? SDL_SCANCODE_T
                       : SDL_SCANCODE_L;
        } else
            code = SDL_SCANCODE_TAB;
        break;
    case SDL_GAMEPAD_BUTTON_SOUTH:
        code = SDL_SCANCODE_SPACE;
        break;
    case SDL_GAMEPAD_BUTTON_WEST:
        code = selecting ? SDL_SCANCODE_0 : SDL_SCANCODE_R;
        break;
    case SDL_GAMEPAD_BUTTON_EAST:
        // Holding descend must not activate boom or change orbit.
        if (is_aircraft(chassis))
            return;
        code = SDL_SCANCODE_C;
        break;
    case SDL_GAMEPAD_BUTTON_NORTH:
        code = selecting                                             ? SDL_SCANCODE_8
               : (game.player().lastStand || game.player().critical) ? SDL_SCANCODE_X
               : chassis == Chassis::pilot && !game.gauntlet()       ? SDL_SCANCODE_G
                                                                     : SDL_SCANCODE_V;
        break;
    case SDL_GAMEPAD_BUTTON_LEFT_SHOULDER:
        code = selecting     ? SDL_SCANCODE_7
               : !gunship    ? SDL_SCANCODE_E
               : game.player().orbit ? SDL_SCANCODE_F
                                     : SDL_SCANCODE_C;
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
        if (!selecting && chassis == Chassis::pilot && game.hero_mode()) {
            if (game.firing_range()) {
                range_down(true, SDL_GetTicks(), game);
                return;
            }
            code = SDL_SCANCODE_Q;
        } else
            code = SDL_SCANCODE_4;
        break;
    case SDL_GAMEPAD_BUTTON_DPAD_LEFT:
        if (!selecting && chassis == Chassis::aircraft)
            return;
        code = !selecting && chassis == Chassis::pilot && game.team_match() ? SDL_SCANCODE_H
               : gunship ? SDL_SCANCODE_N
               : !selecting && chassis == Chassis::lynx ? SDL_SCANCODE_X
                                                        : SDL_SCANCODE_5;
        break;
    case SDL_GAMEPAD_BUTTON_RIGHT_STICK: {
        // The held stick is sampled in consume(). Keep the weapon selected at the charge.
        if (!selecting && game.firing_range() && chassis == Chassis::pilot &&
            game.bomb_drill().near_site(game.player().feet))
            return;
        if (game.team_match() && !is_aircraft(chassis))
            return;
        const int selected = pending.weapon < 0 ? game.player().selected : pending.weapon;
        code = gunship ? SDL_SCANCODE_Q
               : !selecting && chassis == Chassis::aircraft ? SDL_SCANCODE_C
                                                             : SDL_SCANCODE_6;
        if (!selecting && chassis == Chassis::pilot && selected >= 5 && selected + 1 < pilotSlots)
            code = pilotSlotKeys[selected + 1];
        break;
    }
    case SDL_GAMEPAD_BUTTON_LEFT_STICK:
        if (selecting) {
            code = SDL_SCANCODE_9;
            break;
        }
        if (!is_aircraft(chassis))
            return;
        code = SDL_SCANCODE_5;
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

void Controls::translate_menu(SDL_Event &event) {
    // Track the input device before converting a controller button to a key.
    if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN || event.type == SDL_EVENT_MOUSE_WHEEL ||
        event.type == SDL_EVENT_KEY_DOWN || event.type == SDL_EVENT_MOUSE_MOTION ||
        event.type == SDL_EVENT_GAMEPAD_REMOVED)
        usingPad = false;
    if (!pad)
        return;
    if ((event.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN && pad->owns(event.gbutton.which)) ||
        (event.type == SDL_EVENT_GAMEPAD_AXIS_MOTION && pad->owns(event.gaxis.which) &&
         std::abs(int(event.gaxis.value)) > 7000))
        usingPad = true;
    pad->translate(event, true, true);
}

bool Controls::paused() const {
    return menu.page != Screen::play || menu.confirming_exit();
}

bool Controls::scoreboard() const {
    return held_[SDL_SCANCODE_TAB];
}

void Controls::clear() {
    rangeDown_.reset();
    pending = {};
    held_.fill(false);
    trigger_ = false;
    focusing = false;
    releaseFire_ = releaseAim_ = false;
}

void Controls::sync_spawn(const Game &game, int priorSeat) {
    const auto &m = game.match();
    if (priorSeat && priorSeat != m.local) {
        clear();
        deployment = menu.preview = menu.submit = -1;
        menu.open(Screen::play);
    }
    const auto &s = m.roster[m.local];
    const bool picking = game.domination() && m.choosing_spawn();
    const bool cameraDone = s.spawn.joining() ||
                            (!game.player().killCamTicks && !game.player().wreckTicks);
    const bool inPlay = menu.page == Screen::play || menu.page == Screen::titan;
    if (!picking && menu.page == Screen::spawn) {
        clear();
        menu.open(Screen::play);
    } else if (picking && menu.page != Screen::spawn &&
               (s.spawn.descent || (inPlay && cameraDone))) {
        clear();
        deployment = menu.preview = -1;
        menu.open(Screen::spawn);
    }
}

void Controls::key(Key code, bool down, Game &game, Sound &sound) {
    if (!down) {
        if (code >= 0 && code < SDL_SCANCODE_COUNT)
            held_[static_cast<std::size_t>(code)] = false;
        return;
    }
    if (!paused() && game.player().targeting) {
        if (code == SDL_SCANCODE_ESCAPE)
            pending.cancelStrike = true;
        if (code == SDL_SCANCODE_X && (game.player().critical || game.player().lastStand))
            pending.eject = true;
        return;
    }
    if (!paused() && (game.player().lastStand || game.player().critical) &&
        code == SDL_SCANCODE_X) {
        pending.eject = true;
        return;
    }
    if (game.basin() && !game.team_match() && code == SDL_SCANCODE_T && !paused() &&
        game.player().chassis == Chassis::pilot && game.player().armor > 0) {
        menu.titanPoints = DominationMatch::cost;
        menu.locked = false;
        menu.cancelTitan = int(TitanClass::vehicles.size());
        menu.preview = -1;
        menu.open(Screen::titan);
        clear();
        return;
    }
    // The network view marks a dead pilot defeated while the round is still live.
    const bool respawnLoadout =
        code == SDL_SCANCODE_L && game.domination() && game.match().live();
    if (game.team_match() && !paused() && (game.phase() == Phase::active || respawnLoadout)) {
        const auto &state = game.match().roster[game.match().local];
        if (code == SDL_SCANCODE_TAB) {
            held_[SDL_SCANCODE_TAB] = true;
            return;
        }
        if (code == SDL_SCANCODE_L || code == SDL_SCANCODE_T) {
            if (code == SDL_SCANCODE_T &&
                (game.match().pilot_only() || !state.ready || state.owns() ||
                 game.player().armor <= 0 ||
                 (game.match().demolition() && game.match().bombs.intermission)))
                return;
            menu.titanPoints = state.meter;
            menu.cancelTitan = int(titan_cards(game.match()).size());
            if (code == SDL_SCANCODE_L)
                menu.edit_loadout(game.match());
            else {
                menu.preview = -1;
                menu.open(Screen::titan);
            }
            clear();
            return;
        }
        if (game.player().chassis == Chassis::pilot &&
            std::ranges::find(pilotSlotKeys, code) != pilotSlotKeys.end()) {
            const auto weapons = state.current.weapons();
            for (size_t i = 0; i < weapons.size(); ++i)
                if (code == pilotSlotKeys[i])
                    pending.weapon = weapons[i];
            return;
        }
    }
    if (code == SDL_SCANCODE_ESCAPE) {
        menu.open(menu.page == Screen::pause ? Screen::play : Screen::pause);
        clear();
    } else if (game.player().wreckTicks && !paused()) {
        if (code == SDL_SCANCODE_SPACE && game.match().choosing_spawn())
            pending.skipCam = true;
        return;
    } else if (code == SDL_SCANCODE_TAB) {
        if (game.in_first_light() || game.assault_state() || game.match().demolition() ||
            game.gauntlet() || game.mission().olympus() || game.superflat())
            return;
        menu.preview = -1;
        menu.open(menu.page == Screen::deploy ? Screen::play : Screen::deploy);
        clear();
    } else if (menu.page == Screen::deploy) {
        if (code == SDL_SCANCODE_8 || code == SDL_SCANCODE_9 || code == SDL_SCANCODE_0 ||
            (code >= SDL_SCANCODE_1 &&
             code <= (game.open_airspace() ? SDL_SCANCODE_7 : SDL_SCANCODE_5))) {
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
        if (const auto it = std::ranges::find(pilotSlotKeys, code); it != pilotSlotKeys.end()) {
            const int index = static_cast<int>(it - pilotSlotKeys.begin());
            const auto chassis = game.player().chassis;
            if (chassis == Chassis::pilot)
                pending.weapon = index;
            else if (chassis == Chassis::goliath && index == 0)
                cycle_equipment(game.player(), 1);
            else if (index < 3)
                pending.ability[index] = true;
            else if (index == 3 && chassis != Chassis::aircraft)
                pending.core = true;
            else if (index == 4 && is_aircraft(chassis))
                pending.flare = true;
            return;
        }
        switch (code) {
        case SDL_SCANCODE_C:
            if (game.player().chassis == Chassis::goliath) {
                pending.orbit = !game.domination();
                break;
            }
            if (game.player().chassis != Chassis::pilot) {
                pending.lurch = true;
                break;
            }
            [[fallthrough]];
        case SDL_SCANCODE_LCTRL:
            pending.slide = true;
            break;
        case SDL_SCANCODE_F9:
            pending.convoy = true;
            break;
        case SDL_SCANCODE_V:
            if (is_aircraft(game.player().chassis))
                pending.toggleCamera = true;
            break;
        case SDL_SCANCODE_N:
            pending.nightVision = game.player().chassis == Chassis::goliath;
            break;
        case SDL_SCANCODE_B:
            pending.melee = true;
            break;
        case SDL_SCANCODE_F:
            pending.interact = game.in_first_light() || game.campaign_shot() || game.assault_state();
            pending.track = game.player().chassis == Chassis::goliath;
            break;
        case SDL_SCANCODE_Q:
            if (game.hero_mode() && game.player().chassis == Chassis::pilot && !paused())
                pending.ability[0] = true;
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
        case SDL_SCANCODE_H:
            if (!game.gauntlet() && game.player().chassis == Chassis::pilot &&
                game.phase() == Phase::active)
                pending.smoke = true;
            break;
        case SDL_SCANCODE_G:
            if (game.gauntlet()) {
                pending.restart = true;
                sound.new_run();
            } else if (game.player().chassis == Chassis::pilot && game.phase() == Phase::active)
                pending.grenade = true;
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

void Controls::trigger(bool down) {
    trigger_ = down;
    pending.fire |= down;
}

Input Controls::pending_input() const {
    Input input = pending;
    input.freeLook =
        held_[SDL_SCANCODE_LALT] || (pad && pad->held(SDL_GAMEPAD_BUTTON_LEFT_SHOULDER));
    return input;
}

Input Controls::match_input(const Game &game) {
    auto intent = combat_input(game);
    if (!game.team_match() && menu.preview < 0)
        return intent;
    const auto &seat = game.match().roster[game.match().local];
    if (std::exchange(menu.switchTeam, false) && game.domination() && game.match().live() &&
        !game.match().demolition())
        return {.switchTeam = true};
    // Always send a confirmation once. A queued kit may now be eligible at spawn.
    intent.loadout = menu.submit;
    if (seat.ready && menu.submit == seat.next.packed())
        menu.submit = -1;
    if (game.match().choosing_spawn()) {
        Input locked;
        locked.loadout = intent.loadout;
        locked.skipCam = intent.skipCam;
        if (menu.page == Screen::spawn)
            locked.spawnChoice = std::exchange(menu.spawnChoice, -1);
        return locked;
    }
    if (game.domination() && !game.match().live()) {
        clear();
        deployment = menu.preview = -1;
        Input locked;
        locked.loadout = intent.loadout;
        locked.restart = std::exchange(replay, false);
        return locked;
    }
    if (menu.preview >= 0 && !paused()) {
        intent.grenade = intent.smoke = false;
        if (intent.focus || game.player().armor <= 0)
            menu.preview = -1;
        else if (is_aircraft(Chassis(menu.preview)) || intent.fire) {
            intent.callDrop = true;
            deployment = std::exchange(menu.preview, -1);
            trigger(false);
        }
        intent.fire = false;
    }
    return intent;
}

Input Controls::combat_input(const Game &game) {
    const auto &p = game.player();
    if (paused()) {
        Input idle;
        idle.cancelStrike = p.targeting;
        return idle;
    }
    if (rangeDown_ && SDL_GetTicks() - *rangeDown_ >= 300)
        range_down(false, SDL_GetTicks(), game);
    auto input = consume(p.chassis == Chassis::goliath);
    if (!game.team_match() && input.grenade)
        input.grenadeSlot = menu.grenadeSlot;
    // Entering the overhead view with a held trigger must not call a strike.
    // The confirming trigger must also come up before it can fire the primary.
    const bool opening = input.core && p.core_ready() &&
                         (p.chassis == Chassis::heavy || p.chassis == Chassis::lynx);
    const bool fire = input.fire && !releaseFire_;
    const bool aim = input.focus && !releaseAim_;
    releaseFire_ = input.fire && (opening || p.targeting || releaseFire_);
    releaseAim_ = input.focus && (opening || p.targeting || releaseAim_);
    if (p.targeting) {
        Input strike;
        strike.eject = input.eject;
        strike.cancelStrike = input.cancelStrike || aim;
        strike.confirmStrike = fire && !strike.cancelStrike && !strike.eject;
        if (strike.confirmStrike) {
            // Confirm what the pilot saw, even if a later motion packet is queued.
            strike.strikeX = p.strikePoint.x;
            strike.strikeZ = p.strikePoint.z;
        } else {
            strike.yawDelta = std::clamp(input.yawDelta, -1.F, 1.F);
            strike.pitchDelta = std::clamp(input.pitchDelta, -1.F, 1.F);
        }
        return strike;
    }
    input.fire = fire && !opening;
    input.focus = aim && !opening;
    return input;
}

Input Controls::consume(bool gunship) {
    Input input = pending_input();
    pending = {};
    input.forward = static_cast<float>(held_[SDL_SCANCODE_W] - held_[SDL_SCANCODE_S]);
    input.right = static_cast<float>(held_[SDL_SCANCODE_D] - held_[SDL_SCANCODE_A]);
    input.lift = static_cast<float>(held_[SDL_SCANCODE_SPACE] - held_[SDL_SCANCODE_LCTRL]);
    input.sprint = held_[SDL_SCANCODE_LSHIFT];
    input.grenadeHeld = held_[SDL_SCANCODE_G];
    input.slideHeld = held_[SDL_SCANCODE_C] || held_[SDL_SCANCODE_LCTRL];
    input.fire |= trigger_;
    input.focus = focusing;
    // F and right stick already control target tracking in the gunship.
    input.interact |= held_[gunship ? SDL_SCANCODE_E : SDL_SCANCODE_F];
    if (pad) {
        input.forward = std::clamp(input.forward - pad->axis(SDL_GAMEPAD_AXIS_LEFTY), -1.F, 1.F);
        input.right = std::clamp(input.right + pad->axis(SDL_GAMEPAD_AXIS_LEFTX), -1.F, 1.F);
        input.lift = std::clamp(input.lift + float(pad->held(SDL_GAMEPAD_BUTTON_SOUTH)) -
                                    float(pad->held(SDL_GAMEPAD_BUTTON_EAST)),
                                -1.F, 1.F);
        input.sprint |= pad->held(SDL_GAMEPAD_BUTTON_LEFT_STICK);
        input.grenadeHeld |= pad->held(SDL_GAMEPAD_BUTTON_NORTH);
        input.slideHeld |= pad->held(SDL_GAMEPAD_BUTTON_EAST);
        input.interact |=
            pad->held(gunship ? SDL_GAMEPAD_BUTTON_WEST : SDL_GAMEPAD_BUTTON_RIGHT_STICK);
        input.fire |= pad->axis(SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) > .15F;
        input.focus |= pad->axis(SDL_GAMEPAD_AXIS_LEFT_TRIGGER) > .15F;
    }
    return input;
}

void events(Controls &controls, Game &game, Sound &sound, birch::Renderer &renderer,
            stock::PreferencesStore &prefs, birch::app::GraphicsLab *lab, double elapsed) {
    auto *window = renderer.window();
    // Keep fine aiming proportional to the projected view as
    // the optics ease in. A normal look is always unscaled.
    float scale = 1.F;
    const bool targeting = game.player().targeting;
    if (targeting) {
        // Strike motion is sent in fractions of the map. A vertical sweep of
        // the window traverses the full map, independent of zoom and FOV.
        scale = 1.F / (.0021F * std::max(1, int(renderer.height())));
    } else if (game.player().focus.phase() > .001F) {
        constexpr float halfRad = .008726646F;
        const float base = game.viewFov - (is_aircraft(game.player().chassis) ? 1.F : 0.F);
        scale *=
            std::min(1.F, std::tan(game.camera().fov_deg * halfRad) / std::tan(base * halfRad));
    }
    const auto &settings = prefs.current.settings;
    const float sensitivity = .0021F * scale * settings.mouseSensitivity / 100.F;
    if (controls.pad && !controls.paused()) {
        const float look = std::clamp(static_cast<float>(elapsed), 0.F, .1F) *
                           settings.stickLookRate() * (targeting ? .25F : scale);
        controls.pending.yawDelta += controls.pad->axis(SDL_GAMEPAD_AXIS_RIGHTX) * look;
        controls.pending.pitchDelta -= controls.pad->axis(SDL_GAMEPAD_AXIS_RIGHTY) *
                                       (settings.invertY && !targeting ? -look : look);
    }
    SDL_Event event;
    controls.menu.rangePractice = game.firing_range();
    while (SDL_PollEvent(&event)) {
        if (event.type == SDL_EVENT_GAMEPAD_BUTTON_UP && controls.pad &&
            controls.pad->owns(event.gbutton.which) &&
            event.gbutton.button == SDL_GAMEPAD_BUTTON_DPAD_DOWN)
            controls.range_down(false, SDL_GetTicks(), game);
        const bool round = game.domination() && !game.match().live() && !controls.paused();
        if (!round && !controls.menu.panel() && controls.pad &&
            event.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN &&
            controls.pad->owns(event.gbutton.which)) {
            const bool paused = controls.paused();
            controls.controller(static_cast<SDL_GamepadButton>(event.gbutton.button), game, sound);
            if (window && paused != controls.paused())
                SDL_SetWindowRelativeMouseMode(window, !controls.paused());
            if (!paused && controls.paused())
                sound.step(game, true);
            continue;
        }
        controls.translate_menu(event);
        // A double click belongs to its original menu, including the round panel.
        if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN && event.button.button == SDL_BUTTON_LEFT) {
            if (controls.clickedCard && event.button.clicks > 1)
                continue;
            controls.clickedCard = controls.paused() || in_round_panel(game);
        }
        if (round && event.type != SDL_EVENT_QUIT &&
            event.type != SDL_EVENT_WINDOW_CLOSE_REQUESTED &&
            event.type != SDL_EVENT_WINDOW_FOCUS_LOST && event.type != SDL_EVENT_KEY_UP) {
            const auto key = event.type == SDL_EVENT_KEY_DOWN && !event.key.repeat
                                 ? event.key.scancode
                                 : SDL_SCANCODE_UNKNOWN;
            if (key == SDL_SCANCODE_ESCAPE) {
                controls.menu.ask_leave();
                continue;
            }
            if (game.match().opening())
                continue;
            const RoundPanel panel(game.match(), renderer);
            auto &focus = controls.roundFocus;
            if (key == SDL_SCANCODE_TAB && panel.can_switch())
                controls.showRoster = !controls.showRoster;
            if (key == SDL_SCANCODE_LEFT || key == SDL_SCANCODE_UP)
                focus = (focus + panel.buttons() - 1) % panel.buttons();
            if (key == SDL_SCANCODE_RIGHT || key == SDL_SCANCODE_DOWN)
                focus = (focus + 1) % panel.buttons();
            const bool click =
                event.type == SDL_EVENT_MOUSE_BUTTON_DOWN && event.button.button == SDL_BUTTON_LEFT;
            if (click || event.type == SDL_EVENT_MOUSE_MOTION) {
                const auto p =
                    stock::drawable_pointer(renderer, click ? event.button.x : event.motion.x,
                                            click ? event.button.y : event.motion.y);
                if (click && panel.switch_hit(p.x, p.y)) {
                    controls.showRoster = !controls.showRoster;
                    continue;
                }
                const int hit = panel.hit(p.x, p.y);
                if (hit < 0)
                    continue;
                focus = hit;
            }
            if (click || key == SDL_SCANCODE_RETURN || key == SDL_SCANCODE_KP_ENTER ||
                key == SDL_SCANCODE_L) {
                if (key != SDL_SCANCODE_L && focus == panel.buttons() - 1)
                    controls.menu.ask_leave();
                else if (key != SDL_SCANCODE_L && panel.replay() && focus == 0)
                    controls.replay = true;
                else {
                    controls.menu.edit_loadout(game.match());
                }
            }
            continue;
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
            if (controls.menu.page == Screen::spawn)
                controls.menu.spawn_event(event, renderer, game);
            else
                controls.menu.event(event, renderer, prefs, game.match());
            if (std::exchange(controls.menu.cyclePractice, false) && game.firing_range())
                game.practice_hero(Hero((int(game.hero(0)) + 1) % int(Hero::count)));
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
            if (controls.menu.startTraining && !game.firing_range() &&
                game.mission().layout() != Arena::Layout::title) {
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
                        (settings.invertY && !targeting ? -sensitivity : sensitivity);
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
                if (controls.menu.page == Screen::deploy &&
                    event.type == SDL_EVENT_MOUSE_BUTTON_DOWN &&
                    event.button.button == SDL_BUTTON_LEFT) {
                    const auto pixel =
                        stock::drawable_pointer(renderer, event.button.x, event.button.y);
                    int hit = PauseMenu::card_hit(renderer, pixel, deploymentCount);
                    if (hit >= 0)
                        controls.key(SDL_Scancode(SDL_SCANCODE_1 + int(deploymentOrder[hit])), true,
                                     game, sound);
                    break;
                }
                if (!controls.paused() &&
                    event.button.button ==
                        (settings.cavernWarriorLeftHanded ? SDL_BUTTON_RIGHT : SDL_BUTTON_LEFT))
                    controls.trigger(event.type == SDL_EVENT_MOUSE_BUTTON_DOWN);
                if (!controls.paused() &&
                    event.button.button ==
                        (settings.cavernWarriorLeftHanded ? SDL_BUTTON_LEFT : SDL_BUTTON_RIGHT)) {
                    controls.focusing = event.type == SDL_EVENT_MOUSE_BUTTON_DOWN;
                    if (targeting && controls.focusing)
                        controls.pending.cancelStrike = true;
                }
                break;
            default:
                break;
            }
        if (wasSelecting != controls.paused()) {
            if (window)
                SDL_SetWindowRelativeMouseMode(
                    window, !controls.paused() && (!game.domination() || game.match().live()));
            if (controls.paused())
                sound.step(game, true);
        }
    }
}
} // namespace bittitan
