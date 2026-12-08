#pragma once

#include "birch/render.hpp"
#include "birch/world_play.hpp"
#include "held_shovel_visual.hpp"

namespace birch::app {
struct DefaultFigureDraw {
    bool operator()(DrawList &, const WorldFigure &) const noexcept { return false; }
};

template<class Override = DefaultFigureDraw>
inline void draw_figures(DrawList &scene, std::span<const WorldFigure> figures, Override draw = {}) {
    for (const auto &figure : figures) {
        if (draw(scene, figure))
            continue;
        const auto size = figure.bounds.max - figure.bounds.min;
        const auto center = figure.bounds.min + size * .5F;

        if (figure.solidBox) {
            scene.box(figure.bounds.min, size, figure.color);
            continue;
        }
        if (figure.terrainToolPickup) {
            draw_shovel_pickup(scene, {center.x, figure.bounds.min.y, center.z}, size);
            continue;
        }
        if (figure.pickup) {
            scene.box(figure.bounds.min, size, figure.color);
            scene.box(center + Vec3{-.065F, .13F, -.065F}, {.13F, .08F, .13F},
                      {.38F, .65F, .28F, 1.F});
            continue;
        }
        if (!figure.model.empty()) {
            const Vec3 anchor{center.x, figure.bounds.min.y, center.z};
            const Vec3 f = figure.facing, side{f.z, 0, -f.x};
            for (const auto &part : figure.model) {
                const auto stride = figure.stride * static_cast<float>(part.stridePhase);
                const auto origin = anchor + side * part.center.x +
                                    Vec3{0, part.center.y + .026F * std::max(0.F, stride), 0} +
                                    f * (part.center.z + .049F * stride);
                const Vec3 extent{std::abs(side.x) * part.size.x + std::abs(f.x) * part.size.z,
                                  part.size.y,
                                  std::abs(side.z) * part.size.x + std::abs(f.z) * part.size.z};
                scene.box(origin - extent * .5F, extent, part.color);
            }
            continue;
        }
        if (figure.gardenHalf) {
            scene.box({center.x - .028F, figure.bounds.min.y, center.z - .028F},
                      {.056F, size.y * .8F, .056F}, {.26F, .48F, .20F, 1});
            // Leaf pairs appear at growth thresholds on both render adapters.
            const auto leafPairs = std::min(3U, figure.stage / 2);
            for (unsigned pair = 0; pair < leafPairs; ++pair) {
                const float y =
                    figure.bounds.min.y + size.y * (.25F + .16F * static_cast<float>(pair));
                const float length = size.x * .48F;
                if (pair % 2 == 0)
                    scene.box({center.x - length, y, center.z - .024F}, {2 * length, .035F, .048F},
                              figure.color);
                else
                    scene.box({center.x - .024F, y, center.z - length}, {.048F, .035F, 2 * length},
                              figure.color);
            }
            scene.box({figure.bounds.min.x, figure.bounds.max.y - .09F, figure.bounds.min.z},
                      {size.x, .09F, size.z}, figure.color);
            continue;
        }
        if (figure.animal != Animal::human) {
            const auto h = size.y, w = size.x;
            auto part = [&](float across, float up, float forward, float width, float height,
                            float depth, Color color) {
                const Vec3 f = figure.facing, side{f.z, 0, -f.x};
                const auto origin = Vec3{center.x, figure.bounds.min.y, center.z} +
                                    f * (forward * w) + side * (across * w);
                const Vec3 extent{(std::abs(side.x) * width + std::abs(f.x) * depth) * w,
                                  height * h,
                                  (std::abs(side.z) * width + std::abs(f.z) * depth) * w};
                scene.box(origin + Vec3{-extent.x * .5F, up * h, -extent.z * .5F}, extent, color);
            };
            part(0, .25F, 0, .60F, .43F, .78F, figure.color);
            part(0, .55F, .32F, .42F, .30F, .33F, figure.color);
            for (float side : {-.19F, .19F}) {
                if (figure.animal == Animal::raven) {
                    part(side, 0, .02F, .09F, .26F, .12F, {.16F, .16F, .16F, 1});
                    part(side * 1.45F, .30F, -.11F, .18F, .29F, .55F, {.15F, .19F, .25F, 1});
                } else {
                    for (float end : {-.23F, .22F})
                        part(side, 0, end, .12F, .3F, .13F, figure.color);
                }
                if (figure.animal == Animal::hare || figure.animal == Animal::deer)
                    part(side, .8F, .32F, .09F, .2F, .12F, figure.color);
            }
            if (figure.animal == Animal::fox)
                part(0, .34F, -.43F, .22F, .22F, .45F, figure.color);
            if (figure.animal == Animal::squirrel)
                part(0, .43F, -.40F, .31F, .51F, .28F, figure.color);
            if (figure.animal == Animal::marmot)
                part(0, .35F, .30F, .50F, .34F, .27F, {.78F, .64F, .45F, 1});
            if (figure.animal == Animal::raven) {
                part(0, .55F, .48F, .16F, .13F, .23F, {.12F, .15F, .18F, 1});
                part(0, .42F, -.49F, .30F, .10F, .40F, figure.color);
            }
            if (figure.animal == Animal::goose)
                part(0, .60F, .48F, .19F, .10F, .20F, {.9F, .53F, .19F, 1});
            if (figure.animal == Animal::badger)
                part(0, .76F, .34F, .12F, .10F, .34F, {.85F, .83F, .75F, 1});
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
