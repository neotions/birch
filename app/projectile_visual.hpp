#pragma once

#include "birch/world_play.hpp"
#include "birch/world_glow.hpp"

#include <algorithm>
#include <limits>

namespace birch::app {

inline void draw_world_projectile(DrawList &opaque, DrawList &translucent, Vec3 center,
                                  Color tint, Vec3 eye, float gain = 1.F) {
    draw_world_glow(opaque, translucent, center, tint, eye, {}, gain);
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
