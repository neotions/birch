#pragma once
#include "game.hpp"
#include "prompts.hpp"
#include <SDL3/SDL.h>

namespace bittitan {
struct LoadoutMenu {
    enum class Action { none, confirm, cancel, classes };
    Loadout draft{};
    std::string className;
    bool titleEdit{};
    int tab{}, focus{}, dropdown{-1}, distance{60};
    Action event(const SDL_Event &event, const birch::Renderer &renderer);
    void draw(birch::DrawList &ui, const birch::Renderer &renderer, const Game &game,
              const Prompts &keys, const Loadout *saved = nullptr) const;
};
} // namespace bittitan
