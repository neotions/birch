#pragma once

#include "shield.hpp"

namespace dangerous_cavern {
namespace shield_visual {
constexpr birch::Color wood{.39F,.25F,.15F,1.F}, plank{.48F,.33F,.21F,1.F},
    edge{.43F,.46F,.49F,1.F}, boss{.69F,.70F,.70F,1.F};
struct Part { birch::Vec3 at, size; birch::Color color; };
inline constexpr std::array parts{
    Part{{-.21F,-.27F,-.04F},{.42F,.55F,.08F},edge},
    Part{{-.24F,-.18F,-.035F},{.48F,.38F,.07F},edge},
    Part{{-.15F,-.34F,-.035F},{.30F,.12F,.07F},edge},
    Part{{-.075F,-.39F,-.03F},{.15F,.07F,.06F},edge},
    Part{{-.182F,-.235F,-.061F},{.116F,.49F,.024F},wood},
    Part{{-.057F,-.31F,-.061F},{.114F,.57F,.024F},plank},
    Part{{.066F,-.235F,-.061F},{.116F,.49F,.024F},wood},
    Part{{-.075F,-.05F,-.081F},{.15F,.15F,.033F},edge},
    Part{{-.049F,-.025F,-.11F},{.098F,.10F,.039F},boss},
};
}

inline bool draw_shield_pickup(birch::DrawList &scene, const birch::WorldFigure &figure) {
    if (figure.name != StarterShield::name || !figure.solidBox)
        return false;
    const auto center = (figure.bounds.min + figure.bounds.max) * .5F;
    for (const auto &part : shield_visual::parts)
        scene.box(center + part.at, part.size, part.color);
    return true;
}

inline void draw_held_shield(birch::DrawList &draw, float width, float height, float phase) {
    using namespace birch;
    const float scale = height*.48F;
    const float x = width*.5F - std::lerp(.61F,.30F,phase)*height;
    const float y = height*std::lerp(.92F,.65F,phase);
    const auto slab = [&](float left, float top, float w, float h, Color color) {
        draw.rect(x+left*scale, y+top*scale, w*scale, h*scale, color);
    };
    // Flat, stepped profile instead of a circular overlay. The face sits off
    // the crosshair even when raised and uses the same palette as the pickup.
    slab(-.25F,-.31F,.50F,.61F, shield_visual::edge);
    slab(-.28F,-.23F,.56F,.39F, shield_visual::edge);
    slab(-.17F,.22F,.34F,.16F, shield_visual::edge);
    slab(-.098F,.34F,.196F,.11F, shield_visual::edge);
    slab(-.213F,-.272F,.13F,.508F,shield_visual::wood);
    slab(-.075F,-.272F,.15F,.641F,shield_visual::plank);
    slab(.083F,-.272F,.13F,.508F,shield_visual::wood);
    slab(-.088F,-.069F,.176F,.163F,shield_visual::edge);
    slab(-.049F,-.041F,.098F,.109F,shield_visual::boss);
}
} // namespace dangerous_cavern
