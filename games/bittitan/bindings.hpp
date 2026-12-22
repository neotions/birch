#pragma once
#include "../../app/world_menu.hpp"
#include "birch/input_actions.hpp"
#include "prompts.hpp"
#include <charconv>

namespace bittitan {
inline constexpr std::array pilotSlotKeys{
    SDL_SCANCODE_1, SDL_SCANCODE_2, SDL_SCANCODE_3,     SDL_SCANCODE_4,
    SDL_SCANCODE_5, SDL_SCANCODE_6, SDL_SCANCODE_7,     SDL_SCANCODE_8,
    SDL_SCANCODE_9, SDL_SCANCODE_0, SDL_SCANCODE_MINUS, SDL_SCANCODE_EQUALS,
    SDL_SCANCODE_LEFTBRACKET};

class KeyBindings {
    static constexpr int previousSize = 19;
    static constexpr int airspaceSize = previousSize + 6;
    static constexpr int heavySize = airspaceSize + 2;
    static constexpr int pistolSize = heavySize + 1;
    static constexpr int meleeSize = pistolSize + 3;
    static constexpr int size = meleeSize + 1;
    using Map = birch::InputActions<SDL_Scancode, size>;
    using Action = Map::Action;
    Map bindings{std::array{Action{"Forward / throttle", SDL_SCANCODE_W},
                            Action{"Back / brake", SDL_SCANCODE_S},
                            Action{"Left / bank left", SDL_SCANCODE_A},
                            Action{"Right / bank right", SDL_SCANCODE_D},
                            Action{"Jump / jets / climb / skip", SDL_SCANCODE_SPACE},
                            Action{"Slide / descend", SDL_SCANCODE_LCTRL},
                            Action{"Sprint", SDL_SCANCODE_LSHIFT},
                            Action{"Slide / dash / boom / orbit", SDL_SCANCODE_C},
                            Action{"Dart / Goliath camera", SDL_SCANCODE_V},
                            Action{"Change deployment", SDL_SCANCODE_TAB},
                            Action{"Grenade / retry Gauntlet", SDL_SCANCODE_G},
                            Action{"Reload / redeploy", SDL_SCANCODE_R},
                            Action{"Grapple", SDL_SCANCODE_E},
                            Action{"Slot 1 / Ordinance / cycle gun", SDL_SCANCODE_1},
                            Action{"Slot 2 / Tactical", SDL_SCANCODE_2},
                            Action{"Slot 3 / Defensive", SDL_SCANCODE_3},
                            Action{"Slot 4 / Core", SDL_SCANCODE_4},
                            Action{"Slot 5 / aircraft flares", SDL_SCANCODE_5},
                            Action{"Slot 6", SDL_SCANCODE_6},
                            Action{"Slot 7 / Sparrow", SDL_SCANCODE_7},
                            Action{"Dart free look", SDL_SCANCODE_LALT},
                            Action{"Night vision", SDL_SCANCODE_N},
                            Action{"Track / release", SDL_SCANCODE_F},
                            Action{"Cycle target", SDL_SCANCODE_Q},
                            Action{"Cycle gun / optic", SDL_SCANCODE_X},
                            Action{"Slot 8 / Heavy AR", SDL_SCANCODE_8},
                            Action{"Slot 9 / Charge Rifle", SDL_SCANCODE_9},
                            Action{"Slot 10 / Pistol", SDL_SCANCODE_0},
                            Action{"Slot 11 / Light AR", SDL_SCANCODE_MINUS},
                            Action{"Slot 12 / Side Winder", SDL_SCANCODE_EQUALS},
                            Action{"Melee", SDL_SCANCODE_B},
                            Action{"Slot 13 / XM64 Compact", SDL_SCANCODE_LEFTBRACKET}}};
    int focus{};
    bool listening{};
    SDL_Scancode conflict{};
    std::string hint;
    static bool valid(SDL_Scancode key) {
        return (key >= SDL_SCANCODE_A && key <= SDL_SCANCODE_0) ||
               (key >= SDL_SCANCODE_SPACE && key <= SDL_SCANCODE_SLASH) ||
               (key >= SDL_SCANCODE_RIGHT && key <= SDL_SCANCODE_UP) ||
               (key >= SDL_SCANCODE_KP_DIVIDE && key <= SDL_SCANCODE_KP_PERIOD) ||
               key == SDL_SCANCODE_TAB || key == SDL_SCANCODE_LSHIFT ||
               key == SDL_SCANCODE_RSHIFT || key == SDL_SCANCODE_LCTRL ||
               key == SDL_SCANCODE_RCTRL || key == SDL_SCANCODE_LALT || key == SDL_SCANCODE_RALT ||
               key == SDL_SCANCODE_BACKSPACE;
    }
    void store(std::string &saved) const {
        saved.clear();
        for (auto key : bindings.keys())
            saved += std::to_string(static_cast<int>(key)) + ",";
    }
    void cancel() {
        listening = false;
        conflict = {};
        hint.clear();
    }
    std::string label(SDL_Scancode key) const {
        auto k = bindings.physical(key);
        if (k == SDL_SCANCODE_LCTRL)
            return "Ctrl";
        if (k == SDL_SCANCODE_LSHIFT)
            return "Shift";
        if (k == SDL_SCANCODE_LALT)
            return "Alt";
        return SDL_GetScancodeName(k);
    }

  public:
    bool active{};
    Prompts prompts;
    void restore(std::string_view data) {
        bindings.reset();
        auto keys = bindings.keys();
        for (int i = 0; i < size; ++i) {
            // Keep the player's pre-airspace bindings, including old actions rebound
            // to a new default. Give the new action an unused key in that case.
            if (data.empty() && (i == previousSize || i == airspaceSize || i == heavySize ||
                                 i == pistolSize || i == pistolSize + 1 || i == meleeSize)) {
                for (int j = i; j < size; ++j) {
                    const auto used = [&](SDL_Scancode key) {
                        return std::find(keys.begin(), keys.begin() + j, key) != keys.begin() + j;
                    };
                    if (!used(keys[j]))
                        continue;
                    for (int k = SDL_SCANCODE_A; k <= SDL_SCANCODE_0; ++k) {
                        const auto candidate = static_cast<SDL_Scancode>(k);
                        if (!used(candidate) && !bindings.find(candidate)) {
                            keys[j] = candidate;
                            break;
                        }
                    }
                }
                break;
            }
            if (data.empty())
                return;
            int value{};
            const auto *end = data.data() + data.size();
            const auto parsed = std::from_chars(data.data(), end, value);
            if (parsed.ec != std::errc{} || parsed.ptr == end || *parsed.ptr != ',' || value <= 0 ||
                value >= SDL_SCANCODE_COUNT || !valid(static_cast<SDL_Scancode>(value)))
                return;
            keys[i] = static_cast<SDL_Scancode>(value);
            data.remove_prefix(parsed.ptr + 1 - data.data());
        }
        if (data.empty())
            bindings.restore(keys);
    }
    SDL_Scancode translate(SDL_Scancode key) const {
        if (key == SDL_SCANCODE_RSHIFT && !bindings.find(key) &&
            bindings.physical(SDL_SCANCODE_LSHIFT) == SDL_SCANCODE_LSHIFT)
            return SDL_SCANCODE_LSHIFT;
        return bindings.translate(key);
    }
    void refresh(const birch::app::WorldSettings &s) {
        for (size_t i = 0; i < prompts.slots.size(); ++i)
            prompts.slots[i] = label(pilotSlotKeys[i]);
        prompts.freeLook = label(SDL_SCANCODE_LALT);
        prompts.night = label(SDL_SCANCODE_N);
        prompts.track = label(SDL_SCANCODE_F);
        prompts.cycleTarget = label(SDL_SCANCODE_Q);
        prompts.optic = prompts.gunCycle = label(SDL_SCANCODE_X);
        prompts.reload = label(SDL_SCANCODE_R);
        prompts.grapple = label(SDL_SCANCODE_E);
        prompts.orbit = prompts.boom = prompts.boost = label(SDL_SCANCODE_C);
        prompts.thermal = prompts.slots[1];
        prompts.flare = prompts.slots[4];
        prompts.camera = label(SDL_SCANCODE_V);
        prompts.retry = prompts.grenade = label(SDL_SCANCODE_G);
        prompts.run = label(SDL_SCANCODE_LSHIFT);
        prompts.deploy = label(SDL_SCANCODE_TAB);
        prompts.left = label(SDL_SCANCODE_A);
        prompts.right = label(SDL_SCANCODE_D);
        prompts.rise = label(SDL_SCANCODE_SPACE);
        prompts.dive = label(SDL_SCANCODE_LCTRL);
        prompts.fire = s.cavernWarriorLeftHanded ? "RMB" : "LMB";
        prompts.aim = s.cavernWarriorLeftHanded ? "LMB" : "RMB";
        prompts.details = s.showHeldDetails;
        prompts.bob = s.walkingBob == birch::app::WalkingBob::off      ? 0.F
                      : s.walkingBob == birch::app::WalkingBob::subtle ? .4F
                                                                       : 1.F;
    }
    void open() {
        active = true;
        focus = 0;
        cancel();
    }
    void event(const SDL_Event &e, birch::Renderer &r, std::string &saved) {
        namespace ui = birch::app;
        const auto key =
            e.type == SDL_EVENT_KEY_DOWN && !e.key.repeat ? e.key.scancode : SDL_SCANCODE_UNKNOWN;
        const bool click =
            e.type == SDL_EVENT_MOUSE_BUTTON_DOWN && e.button.button == SDL_BUTTON_LEFT;
        const bool enter = key == SDL_SCANCODE_RETURN || key == SDL_SCANCODE_KP_ENTER;
        if (e.type == SDL_EVENT_WINDOW_FOCUS_LOST) {
            cancel();
            return;
        }
        if (listening) {
            if (key == SDL_SCANCODE_ESCAPE || click) {
                cancel();
                return;
            }
            if (!key)
                return;
            if (conflict) {
                if (!enter) {
                    cancel();
                    return;
                }
                bindings.bind(focus, conflict, true);
            } else if (!valid(key)) {
                hint = "Reserved key. Try another or press Esc.";
                return;
            } else if (!bindings.bind(focus, key)) {
                conflict = key;
                hint = "Swap with " + std::string(bindings.label(*bindings.find(key))) +
                       "? Enter / Esc";
                return;
            }
            store(saved);
            cancel();
            return;
        }
        if (key == SDL_SCANCODE_ESCAPE) {
            active = false;
            return;
        }
        if (key == SDL_SCANCODE_UP || key == SDL_SCANCODE_DOWN || key == SDL_SCANCODE_TAB)
            focus = (focus + size + 2 + (key == SDL_SCANCODE_UP ? -1 : 1)) % (size + 2);
        if (click) {
            auto hit = ui::menu_hit(ui::menu_layout(r, size + 2, 29.F), r, e.button.x, e.button.y);
            if (hit < 0)
                return;
            focus = hit;
        }
        if (!click && !enter)
            return;
        if (focus == size + 1)
            active = false;
        else if (focus == size) {
            bindings.reset();
            saved.clear();
            hint = "Default bindings restored.";
        } else {
            listening = true;
            hint = "Press a key to bind it. Esc cancels.";
        }
    }
    void draw(birch::DrawList &ui, const birch::Renderer &r) const {
        namespace menu = birch::app;
        const auto panel = menu::menu_layout(r, size + 2, 29.F);
        menu::menu_panel(ui, panel, "Key bindings",
                         "Pilot / Titan       Select an action to rebind it");
        for (int i = 0; i < size; ++i)
            menu::menu_row(ui, panel, i, bindings.label(i), {},
                           listening && i == focus ? "Press a key"
                                                   : SDL_GetScancodeName(bindings.keys()[i]),
                           {}, i == focus);
        menu::menu_row(ui, panel, size, "Restore default bindings", {}, {}, {}, focus == size);
        menu::menu_row(ui, panel, size + 1, "Back", "Esc", {}, {}, focus == size + 1);
        menu::menu_text(ui, panel, 18, panel.header + panel.rows * panel.step + 6,
                        hint.empty() ? "Enter changes a key. Conflicts offer a swap." : hint, 1.32F,
                        menu::menuMuted);
    }
};
} // namespace bittitan
