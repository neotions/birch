#pragma once

#include "../games/birch_demo/lab_night_shade.hpp"
#include "birch/render.hpp"

namespace birch::app {
// Draw transformed voxel boxes. Translucent elements use a separately sorted
// no-depth-write pass, so they don't punch holes in other translucent surfaces.
template<class Parts>
inline void draw_animated_voxel_parts(DrawList &scene, Parts &parts, Vec3 eye, bool translucent) {
    std::sort(parts.begin(), parts.end(), [&](const auto &a, const auto &b) {
        return lengthSquared(a.center - eye) > lengthSquared(b.center - eye);
    });
    for (const auto &part : parts) {
        const auto first = scene.vertices.size();
        scene.box(-part.size * .5F, part.size, part.color);
        for (auto i = first; i < scene.vertices.size(); ++i) {
            auto &v = scene.vertices[i];
            v.position = part.center + birch_demo::lab_night_shade::rotate_y(v.position, part.yaw);
            v.normal = birch_demo::lab_night_shade::rotate_y(v.normal, part.yaw);
        }
        if (!translucent)
            continue;
        // Do not blend the shell's far faces a second time.
        auto next = first;
        for (auto i = first; i < scene.vertices.size(); i += 6) {
            const auto &v = scene.vertices[i];
            if (dot(eye - v.position, v.normal) > 0.F) {
                if (next != i)
                    for (std::size_t j = 0; j < 6; ++j)
                        scene.vertices[next + j] = scene.vertices[i + j];
                next += 6;
            }
        }
        scene.vertices.resize(next);
    }
}

inline void draw_lab_night_shade(DrawList &scene, const WorldPlay &play,
                                 const birch_demo::lab_night_shade::Exhibit &exhibit, Vec3 eye) {
    if (lengthSquared(play.position() - birch_demo::lab_night_shade::viewer) > 144.F)
        return;
    if (auto parts = exhibit.sample(play))
        draw_animated_voxel_parts(scene, *parts, eye, true);
}
} // namespace birch::app
