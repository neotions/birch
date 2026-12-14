#pragma once

#include "birch/render.hpp"

namespace birch::ui {

enum class UiIcon {
    map, bag, leap, breath, overlap, shield, flame, sword, target, packageOpen, chart, scroll
};
void draw_icon(DrawList &ui, UiIcon icon, float x, float y, float size);

} // namespace birch::ui
