#pragma once

#include "knockwater_layout.hpp"
#include "../../app/world_figures.hpp"

#include <cmath>
#include <span>

namespace dangerous_cavern::knockwater {

// The cave can have three populated floors in one streamed column. Tiny
// resident models lose detail in the haze, independently of their lifetime
// in the simulation. Never apply this to props, gear, players or combatants.
inline bool distant_resident(birch::DrawList &draw, const birch::WorldFigure &figure, Vec3 eye) {
    if (figure.model.empty())
        return false;
    const auto size = figure.bounds.max - figure.bounds.min;
    if (size.x > .9F || size.y > .62F || size.z > .9F)
        return false;
    const auto anchor = figure.bounds.min + Vec3{size.x * .5F, 0, size.z * .5F};
    const auto d2 = lengthSquared(anchor - eye);
    if (d2 <= 31.F * 31.F)
        return false;
    if (d2 < 41.F * 41.F) {
        const auto start = draw.vertices.size();
        birch::app::draw_figures(draw, std::span{&figure, 1U});
        const float t = (41.F - std::sqrt(d2)) * .1F;
        const float scale = t * t * (3.F - 2.F * t);
        for (auto &v : std::span{draw.vertices}.subspan(start))
            v.position = anchor + (v.position - anchor) * scale;
    }
    return true;
}
} // namespace dangerous_cavern::knockwater
