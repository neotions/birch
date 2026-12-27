#pragma once
#include "../../app/performance_hud.hpp"
#include "../../app/world_gamepad.hpp"
#include "pause.hpp"

namespace birch::app {
class GraphicsLab;
}

namespace bittitan {
using Key = SDL_Scancode;

class Controls {
  public:
    PauseMenu menu;
    bool diagnostics{}, showRoster{}, replay{};
    int roundFocus{};
    stock::MetricHistory frames, speed;
    stock::WorldGamepad *pad{};
    bool usingPad{};
    const Prompts &prompts(Chassis chassis);
    void cycle_equipment(const Player &player, int direction);
    void physical(Key code, bool down, Game &game, Sound &sound);
    void controller(SDL_GamepadButton button, Game &game, Sound &sound);
    void translate_menu(SDL_Event &event);
    bool paused() const;
    bool scoreboard() const;
    void clear();
    void sync_spawn(const Game &game, int priorSeat);
    void key(Key code, bool down, Game &game, Sound &sound);
    void trigger(bool down);
    Input pending_input() const;
    Input network_input(const Game &game);
    Input combat_input(const Game &game);
    Input consume(bool gunship = false);

    bool running{true};
    Input pending{};
    int deployment{-1};
    bool focusing{}, clickedCard{};

  private:
    Prompts padPrompts_;
    std::array<bool, SDL_SCANCODE_COUNT> held_{};
    bool trigger_{};
    std::optional<Uint64> rangeDown_;
  public:
    void range_down(bool pressed, Uint64 now, const Game &game);
    bool releaseFire_{}, releaseAim_{};
};

void events(Controls &controls, Game &game, Sound &sound, birch::Renderer &renderer,
            stock::PreferencesStore &prefs, birch::app::GraphicsLab *lab = nullptr,
            double elapsed = 0.);
} // namespace bittitan
