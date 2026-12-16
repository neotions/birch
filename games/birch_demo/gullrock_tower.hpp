#pragma once

#include "birch/world_scene.hpp"
#include <algorithm>
#include <cmath>

namespace birch_demo::gullrock {

// Both worlds use three cells per metre. The painter takes local X/Z cells
// and a column writer so each world can place the tower at its own altitude.
struct Tower {
    birch::MaterialId basalt, granite, red, lime, iron, chalk, light, teal, ochre;

    // Radius and height here are in cells. The shell narrows beneath the
    // corbelled gallery, with inset windows on each of the cardinal faces.
    void paint(auto &ray, int cx, int cz) const {
        const float x = static_cast<float>(cx) + .5F;
        const float z = static_cast<float>(cz) + .5F;
        const float r = std::sqrt(x * x + z * z);
        if (r > 16)
            return;
        const float u = std::min(std::abs(x), std::abs(z));
        for (int y = 60; y < 124; ++y) {
            const float radius = y < 65 ? 16.F : 14.5F - .097F * static_cast<float>(y - 65);
            if (r > radius)
                continue;
            const bool stripe = (y >= 77 && y < 88) || (y >= 100 && y < 111);
            birch::MaterialId id = y < 64 ? basalt : y == 64 ? granite : stripe ? red : lime;
            if (r > radius - 1.5F) {
                const int pane = (y - 67) % 12;
                if (u < 2 && y >= 67 && pane <= 5)
                    id = pane == 0 ? iron : pane == 5 ? chalk : u < 1 ? light : teal;
                if (x > 0 && std::abs(z) < 3 && y < 69)
                    id = y == 68 || u >= 2 ? iron : y == 66 ? light : red;
            }
            ray.put(y, id);
        }
        if (r <= 10)
            ray.put(124, chalk);
        if (r <= 11)
            ray.put(125, iron);
        if (r <= 13)
            ray.fill(126, 129, iron);
        if (r > 11.8F && r <= 13) {
            ray.put(132, iron);
            if (u < 1 || std::abs(u - 5.F) < 1 || std::abs(x * x - z * z) < 20)
                ray.fill(129, 132, iron);
        }
        if (r <= 8) {
            ray.fill(129, 131, red);
            ray.put(131, iron);
            if (r <= 4)
                ray.fill(132, 140, light);
            else if (r > 6.75F && (u < 1 || std::abs(std::abs(x) - std::abs(z)) < 1))
                ray.fill(132, 140, iron);
        }
        if (r <= 9) {
            ray.put(140, iron);
            for (int y = 141; y < 147; ++y)
                if (r <= 9.F - static_cast<float>(y - 141) * 1.5F)
                    ray.put(y, y <= 141 ? ochre : red);
        }
        if (r < 1)
            ray.fill(147, 151, iron);
    }
};
} // namespace birch_demo::gullrock
