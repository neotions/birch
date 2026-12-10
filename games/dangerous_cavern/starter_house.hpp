#pragma once

#include "world.hpp"
#include "birch/render.hpp"
#include "birch/world_play.hpp"

namespace dangerous_cavern {

inline bool draw_starter_mentor(birch::DrawList &scene, const birch::WorldFigure &figure) {
    if (figure.name != starterMentorName)
        return false;
    using namespace birch;
    const auto center = (figure.bounds.min + figure.bounds.max) * .5F;
    const Vec3 feet{center.x, figure.bounds.min.y, center.z};
    const Vec3 forward = figure.facing, side{forward.z, 0.F, -forward.x};
    const auto box = [&](Vec3 offset, Vec3 localSize, Color color) {
        const auto p = feet + side * offset.x + Vec3{0.F,offset.y,0.F} + forward * offset.z;
        const Vec3 size{std::abs(side.x) * localSize.x + std::abs(forward.x) * localSize.z, localSize.y,
                        std::abs(side.z) * localSize.x + std::abs(forward.z) * localSize.z};
        scene.box(p - size * .5F, size, color);
    };
    constexpr Color robe{.22F,.32F,.36F,1.F}, trim{.48F,.37F,.22F,1.F};
    constexpr Color hair{.77F,.78F,.75F,1.F}, skin{.73F,.53F,.39F,1.F};
    box({0.F,.52F,0.F},{.49F,1.F,.33F},robe);
    box({0.F,.69F,.17F},{.45F,.08F,.05F},trim);
    box({0.F,1.33F,0.F},{.36F,.36F,.34F},skin);
    box({0.F,1.51F,-.04F},{.39F,.14F,.36F},hair);
    box({0.F,1.17F,.16F},{.30F,.25F,.11F},hair);
    box({0.F,1.04F,.20F},{.18F,.13F,.08F},hair);
    for (float x : {-.075F,.075F})
        box({x,1.39F,.174F},{.031F,.03F,.018F},{.10F,.13F,.13F,1.F});
    box({.28F,.59F,.10F},{.07F,1.18F,.07F},trim);
    box({.25F,.82F,.08F},{.12F,.12F,.12F},skin);
    return true;
}

} // namespace dangerous_cavern
