#pragma once

#include "birch/render.hpp"
#include "birch/world_play.hpp"

namespace birch::app {
inline void draw_figures(DrawList &scene, std::span<const WorldFigure> figures) {
    for (const auto &figure : figures) {
        const auto size = figure.bounds.max - figure.bounds.min;
        const auto center = figure.bounds.min + size * .5F;
        if (figure.gardenHalf) {
            scene.box({center.x - .028F, figure.bounds.min.y, center.z - .028F},
                      {.056F, size.y * .8F, .056F}, {.26F, .48F, .20F, 1});
            scene.box({figure.bounds.min.x, figure.bounds.max.y - .09F, figure.bounds.min.z},
                      {size.x, .09F, size.z}, figure.color);
            continue;
        }
        const auto feet = figure.bounds.min.y;
        scene.box({center.x - .18F, feet, center.z - .115F}, {.14F, .6F, .23F},
                  {.19F, .22F, .26F, 1});
        scene.box({center.x + .04F, feet, center.z - .115F}, {.14F, .6F, .23F},
                  {.19F, .22F, .26F, 1});
        scene.box({center.x - .235F, feet + .6F, center.z - .16F}, {.47F, .61F, .32F},
                  figure.color);
        scene.box({center.x - .185F, feet + 1.21F, center.z - .185F}, {.37F, .35F, .37F},
                  {.75F, .57F, .42F, 1});
        scene.box({center.x - .205F, feet + 1.52F, center.z - .205F}, {.41F, .11F, .41F},
                  {.25F, .21F, .17F, 1});
        const Vec3 front{center.x + figure.facing.x * .18F, feet + 1.40F,
                         center.z + figure.facing.z * .18F};
        const Vec3 side{-figure.facing.z, 0, figure.facing.x};
        const Vec3 eye{.036F, .034F, .036F};
        for (const float edge : {-.082F, .082F})
            scene.box(front + side * edge - eye * .5F, eye, {.17F, .13F, .10F, 1});
    }
}
} // namespace birch::app
