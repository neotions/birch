#pragma once

#include "birch/render.hpp"

#include <array>
#include <numbers>

namespace birch {

// Core side and halo radius in metres. A zero core keeps the caller's own solid model.
// Intensity scales emission before atmospheric fog and the opacity of the halo.
struct WorldGlow {
    float coreSize{.15F}, radius{.30F}, intensity{1.F};
};

// Bound the apparent radius as a fraction of view height. Only the translucent
// footprint changes with the lens. Never inflate the depth-writing geometry.
inline float glow_radius(const CameraView &view, Vec3 center, float metres, float minHeight,
                         float maxHeight) noexcept {
    const float depth = dot(center - view.eye, normalized(view.target - view.eye));
    if (!(depth > .07F && depth < view.far_distance && view.fov_deg > 0.F && view.fov_deg < 180.F &&
          minHeight >= 0.F && maxHeight >= minHeight))
        return 0.F;
    const float span = 2.F * depth * std::tan(view.fov_deg * std::numbers::pi_v<float> / 360.F);
    return std::clamp(metres, minHeight * span, maxHeight * span);
}

inline void draw_world_glow(DrawList &opaque, DrawList &translucent, Vec3 center, Color tint,
                            Vec3 eye, WorldGlow glow = {}, float gain = 1.F) {
    if (!finite(center) || !finite(eye) || !finite({tint.r, tint.g, tint.b}) ||
        !finite({glow.coreSize, glow.radius, glow.intensity}) || !(glow.coreSize >= 0.F) ||
        glow.radius <= 0.F || glow.intensity <= 0.F || !(gain > 0.F && gain <= 1.F))
        return;
    const auto facing = normalized(eye - center);
    if (facing == Vec3{})
        return;
    auto right = normalized(cross(Vec3{0, 1, 0}, facing));
    if (right == Vec3{})
        right = {1, 0, 0};
    const auto up = cross(facing, right);
    const auto emit = [&](float white, float alpha) {
        return Color{std::lerp(tint.r, 1.F, white) * glow.intensity,
                     std::lerp(tint.g, 1.F, white) * glow.intensity,
                     std::lerp(tint.b, 1.F, white) * glow.intensity, alpha};
    };
    const auto core = emit(.86F * gain, 1.F);
    if (glow.coreSize > 0.F) {
        const auto size = Vec3{1, 1, 1} * (glow.coreSize * gain);
        const auto first = opaque.vertices.size();
        opaque.box(center - size * .5F, size, core);
        for (auto &v : std::span{opaque.vertices}.subspan(first))
            v.normal = kEmissiveWorldNormal;
    }

    // The inner rim tucks under a voxel. For a distant or modelled source,
    // fill the gap with a hot centre at the same depth as the rest of the halo.
    const float rim = glow.coreSize * (.068F / .15F);
    const float inner = std::clamp(rim, glow.radius * .115F, glow.radius * .25F);
    const float mid = std::lerp(inner, glow.radius, .375F);
    const float opacity = gain * glow.intensity;
    const auto hot = emit(.86F * gain, gain);
    // Preserve tiny distant sources. As the halo grows in view, taper its
    // outer half more steeply so the polygon boundary disappears.
    const float soften = std::clamp((glow.radius * gain / length(eye - center) - .035F) / .125F,
                                    0.F, 1.F);
    const auto bright = emit(.35F, std::min(1.F, std::lerp(.53F, .39F, soften) * opacity));
    const auto color = emit(0.F, std::min(1.F, std::lerp(.19F, .125F, soften) * opacity));
    const auto tail = emit(0.F, color.a * std::lerp(.5F, .13F, soften));
    const float shoulder = std::lerp(mid, glow.radius, .5F);
    const auto clear = emit(0.F, 0.F);
    constexpr float d = .70710678F;
    constexpr std::array<Vec3, 8> ring{
        {{1, 0}, {d, d}, {0, 1}, {-d, d}, {-1, 0}, {-d, -d}, {0, -1}, {d, -d}}};
    auto &out = translucent.vertices;
    const auto vertex = [&](Vec3 axis, float radius, Color c) {
        return DrawVertex{center + axis * (radius * gain), kEmissiveWorldNormal, c};
    };
    auto a = right;
    for (std::size_t i = 1; i <= ring.size(); ++i) {
        const auto p = ring[i % ring.size()];
        const auto b = right * p.x + up * p.y;
        const auto x = vertex(a, inner, bright), y = vertex(b, inner, bright);
        const auto u = vertex(a, mid, color), v = vertex(b, mid, color);
        const auto s = vertex(a, glow.radius, clear), t = vertex(b, glow.radius, clear);
        if (inner > rim)
            out.insert(out.end(), {vertex({}, 0, hot), x, y});
        out.insert(out.end(), {x, y, v, x, v, u});
        if (soften > 0.F) {
            const auto m = vertex(a, shoulder, tail), n = vertex(b, shoulder, tail);
            out.insert(out.end(), {u, v, n, u, n, m, m, n, t, m, t, s});
        } else {
            out.insert(out.end(), {u, v, t, u, t, s});
        }
        a = b;
    }
}

// Projected foreground models already have a screen-space depth and supply
// their own solid geometry. Use the same halo profile in drawable pixels.
inline void draw_projected_glow(DrawList &layer, Vec3 center, Color tint, float radiusPixels,
                                float intensity = 1.F, float gain = 1.F) {
    const auto first = layer.vertices.size();
    draw_world_glow(layer, layer, center, tint, center + Vec3{0, 0, 1},
                    {0, radiusPixels, intensity}, gain);
    // The world emission marker selects the text atlas in the foreground pass.
    for (auto &vertex : std::span{layer.vertices}.subspan(first))
        vertex.normal = {0, 0, 1};
}

} // namespace birch
