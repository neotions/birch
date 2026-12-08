#pragma once

#include "held_shovel_visual.hpp"
#include "birch/laboratory_hits.hpp"

namespace birch::app {

inline void draw_held_lab_combat(DrawList &foreground, float width, float height, LabCombatItem item) {
    using shovel_visual::Box;
    constexpr Color dark{.18F,.21F,.23F,1}, metal{.36F,.42F,.45F,1},
                    stock{.43F,.47F,.34F,1}, wood{.62F,.42F,.23F,1},
                    rubber{.79F,.60F,.33F,1}, blue{.15F,.58F,.99F,1},
                    shine{.56F,.79F,1.F,1};
    // Stylized props. Dimensions are arbitrary presentation coordinates.
    constexpr std::array rifle{
        Box{{.23F,.24F,.09F},{.34F,.14F,.13F},stock},
        Box{{-.005F,.29F,.09F},{.17F,.15F,.13F},stock},
        Box{{-.18F,.335F,.09F},{.30F,.11F,.12F},stock},
        Box{{-.23F,.40F,.09F},{.44F,.075F,.077F},dark},
        Box{{-.49F,.418F,.09F},{.22F,.048F,.051F},metal},
        Box{{-.10F,.46F,.09F},{.036F,.10F,.065F},dark},
        Box{{-.10F,.52F,.09F},{.25F,.055F,.063F},dark},
        Box{{-.225F,.52F,.09F},{.067F,.086F,.091F},metal},
    };
    constexpr std::array sling{
        Box{{0,.20F,.07F},{.10F,.35F,.09F},wood},
        Box{{-.065F,.37F,.07F},{.17F,.075F,.09F},wood},
        Box{{-.14F,.48F,.07F},{.065F,.22F,.09F},wood},
        Box{{.10F,.37F,.07F},{.16F,.08F,.09F},wood},
        Box{{.18F,.48F,.07F},{.065F,.22F,.09F},wood},
        Box{{.02F,.55F,.09F},{.31F,.035F,.034F},rubber},
    };
    constexpr std::array balloon{
        Box{{0,.30F,.08F},{.22F,.24F,.21F},blue},
        Box{{0,.30F,.08F},{.29F,.16F,.21F},blue},
        Box{{0,.31F,.08F},{.21F,.19F,.28F},blue},
        Box{{.023F,.169F,.061F},{.065F,.048F,.066F},blue},
        Box{{-.051F,.425F,.101F},{.073F,.016F,.071F},shine},
    };
    const float s = std::min(width * .25F, height * .37F);
    const auto project = [=](Vec3 p) -> Vec3 {
        return {width * .865F + s * (p.x - .55F*p.z + .10F*p.y),
                height * .973F + s * (.19F*p.x - p.y + .43F*p.z), 0.F};
    };
    std::span<const Box> parts;
    switch (item) {
    case LabCombatItem::marksman: parts = rifle; break;
    case LabCombatItem::slingshot: parts = sling; break;
    case LabCombatItem::balloon: parts = balloon; break;
    }
    for (const auto &box : parts)
        shovel_visual::project_box(foreground, box, project);
}

} // namespace birch::app
