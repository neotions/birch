#pragma once

#include "game.hpp"

#include <algorithm>
#include <array>
#include <cmath>

namespace bittitan::navigation {

struct Pin {
    int flag{};
    Vec3 badge{}, direction{};
    float spread{};
    Vec3 position() const {
        return badge + Vec3{spread, 0, 0};
    }
    float range{}, height{}, edge{}, opacity{}, detail{};
};

inline float fade(float value, float start, float end) {
    const float t = std::clamp((value - start) / (end - start), 0.F, 1.F);
    return t * t * (3.F - 2.F * t);
}

// The foot of the pin tracks the capture surface. Keep its screen offset
// constant, even as the crosshair or another flag passes over it.
constexpr float lift = 44.F;
inline auto project(const Game &g, const birch::CameraView &view, float w, float h) {
    const auto &m = g.match();
    const auto &p = g.player();
    const auto origin = is_aircraft(p.chassis) ? p.flight.position : p.feet;
    const auto [forward, right, up] = view.axes();
    const Vec3 center{w * .5F, h * .5F, 0};
    const float focal = center.y / std::tan(view.fov_deg * .00872664626F);
    const float zoom = p.focus.phase();
    std::array<Pin, DominationMatch::flagCount> pins{};
    for (int k = 0; k < DominationMatch::flagCount; ++k) {
        auto &pin = pins[k];
        pin.flag = k;
        const auto at = m.flag_pos(k);
        pin.range = length(at - origin);
        pin.height = at.y - origin.y;
        if (g.in_capture_ring(p, k))
            continue;
        const auto delta = at - view.eye;
        const float depth = dot(delta, forward);
        Vec3 ray{dot(delta, right), -dot(delta, up), 0};
        if (depth <= 0.F) {
            ray.y -= depth;
            if (lengthSquared(ray) < .001F)
                ray = {0, 1, 0};
        }

        // Clip the lifted badge itself. Changing to an edge arrow must never
        // remove the lift in a single frame. Taper the corners around the radar
        // and the bottom panels, independently of kill feed and warning updates.
        const Vec3 pivot = center - Vec3{0, lift, 0};
        const float bottom = h - (p.orbit ? 173.F : 128.F);
        float clip = std::max(std::abs(ray.x) / (center.x - 32.F),
                              ray.y / (ray.y < 0 ? 106.F - pivot.y : bottom - pivot.y));
        clip = std::max(clip, (std::abs(ray.x) + 2.F * ray.y) /
                                  (center.x + 2.F * (bottom - pivot.y) - 176.F));
        const float scale = focal / std::max({.07F, depth, focal * clip});
        pin.badge = pivot + ray * scale;
        pin.direction = normalized(ray);
        pin.edge = depth <= .07F ? 1.F : fade(clip * scale, .92F, 1.F);

        // Slide along the closer face of the radar. Equal offsets meet
        // exactly at its corner, including when the camera reverses.
        const float radarBottom = is_aircraft(p.chassis) ? 314.F : 281.F;
        const float inset = std::min(198.F - pin.badge.x, radarBottom - pin.badge.y);
        pin.edge = std::max(pin.edge, fade(inset, -15.F, 0.F));
        if (inset > 0.F)
            pin.badge += Vec3{inset, inset, 0};

        // Fade into the sight instead of jumping to the other side of it.
        const Vec3 offset = pin.badge - center;
        pin.opacity = fade(length(offset), 12.F + zoom * 5.F, 23.F + zoom * 15.F);
        pin.detail = (1.F - pin.edge) *
                     fade(length(offset + Vec3{0, 20, 0}), 12.F + zoom * 6.F, 22.F + zoom * 15.F);
    }

    // Keep the closest readable objective on a shared sightline. Dim just
    // the range first, then the farther diamond if the symbols also coincide.
    std::ranges::sort(pins, [](const Pin &a, const Pin &b) {
        return a.range == b.range ? a.flag < b.flag : a.range < b.range;
    });
    for (auto &pin : pins) {
        if (pin.opacity == 0.F)
            continue;
        for (const auto &nearer : pins) {
            if (pin.flag == nearer.flag)
                break;
            if (nearer.opacity == 0.F)
                continue;
            const float x = pin.position().x - nearer.position().x;
            const float dy = std::abs(pin.badge.y - nearer.badge.y);
            // Limit separation to a small horizontal nudge.
            // The force goes to zero at a crossing, with no left/right flip.
            const float push = std::max(0.F, 29.F - std::abs(x)) * std::clamp(x / 12.F, -1.F, 1.F);
            pin.spread = std::clamp(pin.spread + push * (1.F - fade(dy, 10.F, 32.F)) *
                                                     nearer.opacity * (1.F - pin.edge),
                                    -16.F, 16.F);
            const float dx = std::abs(pin.position().x - nearer.position().x);
            const float clear = fade(dx + dy, 22.F, 28.F);
            pin.opacity *= std::lerp(1.F, clear, nearer.opacity);
            const float text = fade(std::max(dx / 48.F, dy / 42.F), .83F, 1.10F);
            pin.detail *= std::lerp(1.F, text, nearer.opacity);
        }
    }
    return pins;
}
} // namespace bittitan::navigation
