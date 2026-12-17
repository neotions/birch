#pragma once
#include "birch/render.hpp"
#include "game.hpp"

namespace johnmon {
void drawPlate(birch::Renderer &renderer, birch::DrawList &ui, int id);
void draw(birch::Renderer &renderer, birch::DrawList &ui, const Game &game, unsigned ticks);
} // namespace johnmon
