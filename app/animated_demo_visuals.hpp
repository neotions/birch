#pragma once

#include "../games/birch_demo/animations.hpp"
#include "birch/render.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

namespace birch::app {
inline void draw_held_flashlight(DrawList &foreground, DrawList &model, float width, float height, float fov,
                                 const birch_demo::FlashlightPose &pose) {
    const auto r = normalized(cross(Vec3{0.F, 1.F, 0.F}, pose.direction));
    const auto u = cross(pose.direction, r);
    const auto view = [&](Vec3 p) {
        return pose.lens + r * p.x + u * p.y + pose.direction * p.z;
    };
    const float focal = height * .5F / std::tan(fov * std::numbers::pi_v<float> / 360.F);
    const auto project = [&](Vec3 p) {
        return Vec3{width * .5F + focal * p.x / p.z, height * .5F - focal * p.y / p.z, 0.F};
    };
    constexpr Color brass{.77F, .57F, .21F, 1.F}, grip{.23F, .25F, .27F, 1.F};
    const auto rgb = AnimationTrack<Vec3>{{.37F, .42F, .43F}, {.96F, .90F, .72F}}.sample(pose.gain);
    const Color lens{rgb.x, rgb.y, rgb.z, 1.F};
    model.vertices.clear();
    // The emitting face lies at z=0 in the same local frame as the beam.
    model.box({-.048F, -.043F, -.37F}, {.096F, .086F, .24F}, grip);
    model.box({-.049F, -.044F, -.24F}, {.098F, .088F, .12F}, brass);
    model.box({-.064F, -.057F, -.15F}, {.128F, .114F, .13F}, grip);
    model.box({-.053F, -.048F, -.02F}, {.106F, .096F, .02F}, lens);
    struct Face { std::size_t start; float depth; };
    std::array<Face, 24> faces;
    std::size_t count = 0;
    for (std::size_t i = 0; i < model.vertices.size(); i += 6) {
        const auto a = model.vertices[i];
        const auto n = r * a.normal.x + u * a.normal.y + pose.direction * a.normal.z;
        if (dot(n, view(a.position)) >= 0.F)
            continue;
        faces[count++] = {i, view((a.position + model.vertices[i + 2].position) * .5F).z};
    }
    std::sort(faces.begin(), faces.begin() + static_cast<std::ptrdiff_t>(count),
              [](auto a, auto b) { return a.depth > b.depth; });
    for (std::size_t face = 0; face < count; ++face) {
        const auto start = faces[face].start;
        const auto n = model.vertices[start].normal;
        const float shade = n.y > 0.F ? 1.F : (n.z < 0.F ? .78F : .87F);
        for (std::size_t t = 0; t < 6; t += 3) {
            const auto a = project(view(model.vertices[start + t].position));
            auto b = project(view(model.vertices[start + t + 1].position));
            auto c = project(view(model.vertices[start + t + 2].position));
            if (cross(b - a, c - a).z < 0.F)
                std::swap(b, c);
            auto color = model.vertices[start].color;
            color.r *= shade;
            color.g *= shade;
            color.b *= shade;
            for (const auto point : {a, b, c})
                foreground.vertices.push_back({point, {0.F, 0.F, 1.F}, color});
        }
    }
}

inline bool draw_animated_lab_fixture(DrawList &scene, const WorldFigure &figure,
                                     WorldLeverLink link,
                                     const birch_demo::AnimationPresentation &animation) {
    const bool lever = figure.entity == link.lever;
    if ((!lever && figure.entity != link.lamp) || figure.model.size() < 3)
        return false;
    const auto center = (figure.bounds.min + figure.bounds.max) * .5F;
    const Vec3 anchor{center.x, figure.bounds.min.y, center.z};
    const auto f = figure.facing;
    const Vec3 side{f.z, 0.F, -f.x};
    const auto orient = [&](Vec3 p) {
        return side * p.x + Vec3{0.F, p.y, 0.F} + f * p.z;
    };

    const float angle = lever ? animation.lever_angle() : 0.F;
    const auto sin = std::sin(angle), cos = std::cos(angle);
    const auto rotate = [&](Vec3 p) {
        return Vec3{p.x, p.y * cos + p.z * sin, -p.y * sin + p.z * cos};
    };
    constexpr Vec3 pivot{0.F, .30F, .10F};
    for (std::size_t i = 0; i < figure.model.size(); ++i) {
        auto part = figure.model[i];
        // Keep the body bolted to the wall. Only the cuboid arm and grip pivot.
        const bool moves = lever && i >= 2;
        if (moves) {
            part.center = i == 2 ? Vec3{0.F, 0.F, .10F} : Vec3{0.F, 0.F, .235F};
            part.size = i == 2 ? Vec3{.10F, .10F, .22F} : Vec3{.21F, .13F, .12F};
        } else if (!lever && i > 0) {
            constexpr AnimationTrack<Vec3> rim{{.41F, .34F, .24F}, {.97F, .62F, .16F}};
            constexpr AnimationTrack<Vec3> core{{.27F, .25F, .20F}, {1.F, .90F, .47F}};
            const auto tint = (i == 1 ? rim : core).sample(animation.indicator());
            part.color = {tint.x, tint.y, tint.z, 1.F};
        }
        const auto first = scene.vertices.size();
        scene.box(part.center - part.size * .5F, part.size, part.color);
        for (std::size_t v = first; v < scene.vertices.size(); ++v) {
            auto &vertex = scene.vertices[v];
            vertex.position = anchor + orient(moves ? pivot + rotate(vertex.position) : vertex.position);
            vertex.normal = orient(moves ? rotate(vertex.normal) : vertex.normal);
        }
    }
    return true;
}
} // namespace birch::app
