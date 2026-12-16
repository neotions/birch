#pragma once
#include "birch/render.hpp"
#include "floor.hpp"

namespace casino {
struct Brawl;
struct Input {
    float x = -1, y = -1;
    bool paused{}, muted{}, photo{};
    bool details{true};
    unsigned watching{};
    std::string interact{"E"}, movement{"WASD"}, sprint{"Shift"}, stats;
};
Action interface_view(birch::DrawList &ui, const Game &game, const Input &input, Place nearby,
                      int width, int height, float seconds, const Brawl *fight = nullptr);
} // namespace casino
