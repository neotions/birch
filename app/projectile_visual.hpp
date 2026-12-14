#pragma once

#include "birch/world_play.hpp"
#include "birch/render.hpp"

#include <algorithm>
#include <array>
#include <limits>

namespace birch::app {

inline void draw_world_projectile(DrawList &opaque, DrawList &translucent, Vec3 center,
                                  Color tint, Vec3 eye, float gain = 1.F) {
    if (!finite(center) || !(gain > 0.F))
        return;
    const auto size = Vec3{.15F, .15F, .15F} * gain;
    const Color core{std::lerp(tint.r, 1.F, .86F * gain), std::lerp(tint.g, 1.F, .86F * gain),
                     std::lerp(tint.b, 1.F, .86F * gain), 1.F};
    const auto first = opaque.vertices.size();
    opaque.box(center-size*.5F,size,core);
    for (auto i = first; i < opaque.vertices.size(); ++i)
        opaque.vertices[i].normal = kEmissiveWorldNormal;

    // A soft octagonal corona around the bright voxel, separate from the
    // point light on terrain. All vertices use the bolt's world depth.
    const auto facing = normalized(eye-center);
    auto right = normalized(cross(Vec3{0.F,1.F,0.F},facing));
    if (right == Vec3{})
        right = {1.F,0.F,0.F};
    const auto up = cross(facing,right);
    if (up == Vec3{})
        return;
    constexpr float diagonal = .70710678F;
    constexpr std::array<Vec3,8> outline{{{1.F,0.F,0.F},{diagonal,diagonal,0.F},
        {0.F,1.F,0.F},{-diagonal,diagonal,0.F},{-1.F,0.F,0.F},
        {-diagonal,-diagonal,0.F},{0.F,-1.F,0.F},{diagonal,-diagonal,0.F}}};
    const auto vertex = [&](Vec3 d, float radius, Color c) {
        c.a *= gain;
        return DrawVertex{center+(right*d.x+up*d.y)*(radius*gain),kEmissiveWorldNormal,c};
    };
    const Color inner{std::lerp(tint.r,1.F,.35F),std::lerp(tint.g,1.F,.35F),
                      std::lerp(tint.b,1.F,.35F),.53F};
    const Color mid{tint.r,tint.g,tint.b,.19F}, edge{tint.r,tint.g,tint.b,0.F};
    for (std::size_t i = 0; i < outline.size(); ++i) {
        const auto a = outline[i], b = outline[(i+1U)%outline.size()];
        const auto band = [&](float r0, float r1, Color c0, Color c1) {
            const auto x = vertex(a,r0,c0), y = vertex(b,r0,c0);
            const auto z = vertex(b,r1,c1), w = vertex(a,r1,c1);
            for (const auto v : {x,y,z,x,z,w})
                translucent.vertices.push_back(v);
        };
        band(.068F,.155F,inner,mid);
        band(.155F,.30F,mid,edge);
    }
}

// Visible wooden shaft, fletching and tip follow the simulated velocity.
inline void draw_world_arrow(DrawList &scene, Vec3 center, Vec3 velocity, Color shaft, bool luminous = false) {
    const auto forward = normalized(velocity);
    if (forward == Vec3{} || !finite(center))
        return;
    auto right = normalized(cross(Vec3{0.F,1.F,0.F},forward));
    if (right == Vec3{})
        right = {1.F,0.F,0.F};
    const auto up = cross(forward,right);
    const auto orient = [&](Vec3 p) { return right*p.x+up*p.y+forward*p.z; };
    const auto first = scene.vertices.size();
    scene.box({-.012F,-.012F,-.49F},{.024F,.024F,.42F},shaft);
    scene.box({-.024F,-.024F,-.085F},{.048F,.048F,.085F},{.69F,.76F,.80F,1.F});
    const auto feathers = luminous ? shaft : Color{.78F,.66F,.47F,1.F};
    scene.box({-.031F,-.006F,-.48F},{.062F,.012F,.095F},feathers);
    scene.box({-.006F,-.031F,-.48F},{.012F,.062F,.095F},feathers);
    for (auto i = first; i < scene.vertices.size(); ++i) {
        auto &v = scene.vertices[i];
        v.position = center+orient(v.position);
        v.normal = luminous ? kEmissiveWorldNormal : orient(v.normal);
    }
}

struct ProjectileVisualFrame {
    Vec3 eye;
    std::optional<PointLight> light{};
    float nearestSquared = std::numeric_limits<float>::infinity();

    void draw(DrawList &opaque, DrawList &translucent, const GameProjectileView &shot, bool arrow) {
        if (arrow)
            draw_world_arrow(opaque, shot.position, shot.velocity, shot.color, shot.light.has_value());
        const auto distanceSquared = lengthSquared(eye - shot.position);
        // A bolt may be spawned at the eye after physics has stepped. At
        // that distance its normal-sized core would straddle the near plane.
        // Reveal core, corona and light together from one position snapshot;
        // do not delay the projectile simulation or move its collision origin.
        const float t = std::clamp((std::sqrt(distanceSquared) - .30F) / .75F, 0.F, 1.F);
        const float gain = t*t*(3.F - 2.F*t);
        if (!arrow || shot.light)
            draw_world_projectile(opaque, translucent, shot.position, shot.color, eye,
                                  arrow ? .82F*gain : gain);
        if (arrow && shot.light && gain > 0.F) {
            // A short taper of light along the shaft helps track a fast shot side-on.
            const auto back = normalized(shot.velocity) * -.19F;
            draw_world_projectile(opaque,translucent,shot.position+back,shot.color,eye,.48F*gain);
            draw_world_projectile(opaque,translucent,shot.position+back*2.F,shot.color,eye,.30F*gain);
        }
        if (gain > 0.F && shot.light && distanceSquared < nearestSquared) {
            nearestSquared = distanceSquared;
            light = shot.light;
            light->color = light->color * gain;
        }
    }
};

} // namespace birch::app
