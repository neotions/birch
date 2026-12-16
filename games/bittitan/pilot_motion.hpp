#pragma once

#include "birch/physics.hpp"
#include "locomotion.hpp"

#include <algorithm>
#include <cmath>

namespace bittitan::pilot {
using birch::Vec3;

// Both velocity and steering live in world space. A taut line limits the
// outward part of the next step, leaving tangential momentum for the release.
inline Vec3 tether_velocity(Vec3 v, Vec3 steering, Vec3 line, float slack) {
    const float radial = dot(v, line);
    const float tension = std::max(0.F, -radial - std::max(0.F, slack) / stepSeconds);
    const float reel = std::clamp(23.F - radial, 0.F, 42.F * stepSeconds);
    const Vec3 tangent = steering - line * dot(steering, line);
    return v + line * std::max(tension, reel) + tangent * (18.F * stepSeconds);
}

// Preserve the incoming speed budget. Alternating strafe cannot pump it higher.
inline Vec3 steer(Vec3 flat, Vec3 direction, float target) {
    const float amount = length(direction);
    if (amount < .001F)
        return flat;
    const auto wish = direction / amount;
    const auto gain = std::clamp(target * amount - dot(flat, wish), 0.F, 28.F * stepSeconds);
    const auto next = flat + wish * gain;
    // A lateral correction is a turn, even when its first tick points slightly
    // back against the last strafe. Deliberate braking takes the stock path.
    return gain > 0.F && lengthSquared(next) > .0001F ? normalized(next) * length(flat) : flat;
}

inline void grade_response(birch::MotorMedium &medium, Vec3 flat, Vec3 normal, int slideTicks) {
    const float speed = length(flat);
    if (speed < .01F || normal.y < .70F)
        return;
    // Positive along the downhill tangent. Cross-slope travel has zero grade.
    const float grade = dot(flat, normal) / (speed * normal.y);
    constexpr float tenDegrees = .176327F; // tan(10 degrees)
    const float w = std::clamp(grade / tenDegrees, 0.F, 1.F);
    const float blend = w * w * (3.F - 2.F * w);
    const float drag = std::lerp(slideTicks <= 6 ? .8F : 5.5F, 1.6F, blend);
    const float gain = 16.F * grade / (1.F + grade * grade) - drag;
    medium.slide_acceleration = std::min(gain, std::max(0.F, 27.F - speed) / stepSeconds);
    // At most 92 extra ticks plus the ordinary 0.71 s slide.
    medium.sustain_slide = grade >= tenDegrees && slideTicks < 92;
}
} // namespace bittitan::pilot
