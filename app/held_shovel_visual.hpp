#pragma once

#include "birch/render.hpp"

#include <algorithm>
#include <array>
#include <optional>

namespace birch::app {

namespace shovel_visual {
struct Box { Vec3 center, size; Color color; };
inline constexpr Color ash{.48F,.31F,.18F,1}, iron{.40F,.45F,.49F,1},
                       edge{.62F,.67F,.69F,1}, grip{.23F,.25F,.26F,1};
// A flared, stepped spade, with an open D grip at its opposite end. The
// pickup and the held view are presentations of exactly the same little model.
inline constexpr std::array<Box,9> parts{{
    {{0,.065F,0},{.17F,.038F,.054F},grip},
    {{-.065F,.12F,0},{.038F,.11F,.05F},grip},
    {{ .065F,.12F,0},{.038F,.11F,.05F},grip},
    {{0,.18F,0},{.17F,.033F,.05F},grip},
    {{0,.406F,0},{.047F,.425F,.047F},ash},
    {{0,.613F,0},{.068F,.092F,.065F},iron},
    {{0,.717F,0},{.261F,.148F,.060F},iron},
    {{0,.813F,0},{.189F,.045F,.053F},iron},
    {{0,.852F,0},{.103F,.039F,.047F},edge},
}};

inline Box load(Color material) { return {{0,.766F,.126F},{.197F,.197F,.197F},material}; }

inline Color shade(Color c, float light) { return {c.r*light,c.g*light,c.b*light,c.a}; }

template<class Project>
inline void project_box(DrawList &ui, Box box, Project project) {
    const auto lo = box.center - box.size * .5F, hi = box.center + box.size * .5F;
    auto face = [&](Vec3 a,Vec3 b,Vec3 c,Vec3 d,float light) {
        std::array<Vec3,4> p{project(a),project(b),project(c),project(d)};
        // DrawList::rect uses clockwise screen-space triangles (Y down).
        if (cross(p[1]-p[0],p[2]-p[0]).z < 0.F)
            std::swap(p[1],p[3]);
        for (int i : {0,1,2,0,2,3})
            ui.vertices.push_back({p[i],{0,0,1},shade(box.color,light)});
    };
    face({hi.x,lo.y,lo.z},{hi.x,hi.y,lo.z},hi,{hi.x,lo.y,hi.z},.74F);
    face({lo.x,lo.y,hi.z},{hi.x,lo.y,hi.z},hi,{lo.x,hi.y,hi.z},.91F);
    face({lo.x,hi.y,lo.z},{hi.x,hi.y,lo.z},hi,{lo.x,hi.y,hi.z},1.F);
}
} // namespace shovel_visual

inline void draw_shovel_pickup(DrawList &scene, Vec3 base, Vec3 boundsSize = {.261F, .872F, .065F}) {
    // Keep the fixture congruent with the targetable pickup bounds.
    const float scale = std::min({boundsSize.x / .261F, boundsSize.y / .872F, boundsSize.z / .065F});
    for (const auto &box : shovel_visual::parts)
        scene.box(base + (box.center - box.size * .5F) * scale, box.size * scale, box.color);
}

// Project the same voxel geometry into the antialiased scene foreground.
// The held item cannot cross the camera near plane or appear behind a wall.
// No terrain edits, material decisions, physics shapes or item state live here.
inline void draw_held_shovel(DrawList &foreground, float width, float height,
                             std::optional<Color> carriedMaterial = {}) {
    if (!(width > 0.F && height > 0.F))
        return;
    const float s = std::min(width*.26F,height*.35F);
    const auto project = [=](Vec3 p) -> Vec3 {
        return {width*.885F + s*(.94F*p.x - .39F*p.y - .5F*p.z),
                height*.93F + s*(.14F*p.x - p.y + .25F*p.z),0.F};
    };
    for (const auto &box : shovel_visual::parts)
        shovel_visual::project_box(foreground, box, project);
    if (carriedMaterial)
        shovel_visual::project_box(foreground, shovel_visual::load(*carriedMaterial), project);
}

} // namespace birch::app
