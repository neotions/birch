#pragma once

#include "arena.hpp"
#include "game.hpp"

#include <numbers>

namespace bittitan::flight {

struct Profile {
    float throttle, brake, climb, ceiling, response, turnScale;
    float deckClearance, wingClearance, chaseDistance;
};
inline constexpr Profile dart{48, 10, 18, 370, .044F, 1.F, 1.2F, 5, 16};
inline constexpr Profile goliath{28, 8, 12, 450, .021F, .4F, 3, 14, 34};
inline constexpr float gunshipEntry = 400.F;
inline constexpr float colossusPitchMin = -std::numbers::pi_v<float> / 3.F;
inline constexpr float orbitPitchMax = .22F;
// At the 450 m ceiling even the steepest Colossus sightline to the street exceeds 500 m.
inline constexpr float colossusOrbitRange = 560.F;
inline float orbit_pitch_min(const Player &p) {
    return p.selected == 2 ? colossusPitchMin : -1.50F;
}

// Prediction and the host must agree even while a look input is awaiting acknowledgement.
inline float look_pitch(const Player &p, float delta) {
    if (p.orbit)
        return std::clamp(p.pitch + delta, orbit_pitch_min(p), orbitPitchMax);
    return std::clamp(p.pitch + delta, -1.35F, is_aircraft(p.chassis) ? 1.35F : 1.48F);
}
inline constexpr float orbitRadius = 112.F;
inline constexpr float orbitFloor = 90.F;
inline constexpr float halfPi = std::numbers::pi_v<float> * .5F;
inline float wrap(float angle) {
    return std::remainder(angle, 4.F * halfPi);
}

inline Vec3 side_mount(const Player &p) {
    return p.flight.position +
           birch::flight_frame(p.flight).transform({3.5F * p.orbitSide, -.65F, 0});
}

inline Vec3 district(Vec3 position) {
    return position.x < 0 ? Vec3{-414, 0, -Arena::spacing * .5F}
                          : Vec3{Arena::spacing * 2.5F, 0, Arena::spacing * .5F};
}

// A conservative corridor around the entire hull covers the short chords
// between samples. The approach and actual motion still use per-tick probes.
inline bool clear_circle(const Arena &arena, Vec3 center, float altitude) {
    if (altitude < orbitFloor)
        return false;
    center.y = altitude;
    Vec3 from = center + Vec3{orbitRadius, 0, 0};
    constexpr int segments = 24;
    for (int i = 1; i <= segments; ++i) {
        const float a = 4.F * halfPi * float(i) / segments;
        const auto to = center + Vec3{std::cos(a), 0, std::sin(a)} * orbitRadius;
        if (!Arena::in_bounds(to, 16.F) || arena.physics().sweep_sphere(from, to, 16.F))
            return false;
        from = to;
    }
    return true;
}

inline void leave_orbit(Player &p) {
    p.orbit = false;
    p.tracking = p.targetCount = 0;
    p.yaw = p.flight.heading;
    p.pitch = p.flight.pitch;
}

inline void orbit_input(Player &p, const Input &in, const Arena &arena) {
    p.orbitBlocked = std::max(0, p.orbitBlocked - 1);
    const bool manual = std::abs(in.right) > .15F || std::abs(in.lift) > .15F;
    if (p.orbit) {
        if (in.ability[2] || manual)
            leave_orbit(p);
        return;
    }
    if (!in.ability[2] || manual || p.orbitBlocked)
        return;
    const auto center = district(p.flight.position);
    if (p.flight.grounded || !clear_circle(arena, center, p.flight.position.y)) {
        p.orbitBlocked = 90;
        return;
    }
    const auto side = birch::flight_frame(p.flight).right;
    p.orbitSide = dot(center - p.flight.position, Vec3{side.x, 0, side.z}) < 0.F ? -1.F : 1.F;
    p.orbitCenter = center;
    p.orbit = true;
    p.tracking = p.targetCount = 0;
    p.cruiseHeight = p.flight.position.y;
    p.yaw = wrap(p.flight.heading + p.orbitSide * halfPi);
    p.pitch = std::max(orbit_pitch_min(p), -std::atan2(p.flight.position.y, orbitRadius));
}

// Steer onto the circle from the current pose. Intercept from outside,
// open out from inside and lead the turn slightly as the throttle rises.
inline float orbit_bank(const Player &p, float speed) {
    const auto &state = p.flight;
    auto offset = state.position - p.orbitCenter;
    offset.y = 0;
    const float radius = length(offset);
    if (radius < 1.F)
        return 0.F;
    const auto radial = offset / radius;
    const auto tangent = Vec3{-radial.z, 0, radial.x} * p.orbitSide;
    const auto desired = tangent - radial * ((radius - orbitRadius) / 44.F);
    const float error = wrap(std::atan2(desired.x, -desired.z) - state.heading);
    return std::clamp(error * 2.5F + p.orbitSide * speed / orbitRadius, -1.F, 1.F);
}

inline void side_camera(Player &p, float turn) {
    const auto base = p.flight.heading + p.orbitSide * halfPi;
    constexpr float traverse = 1.14F;
    p.yaw += turn;
    if (p.tracking) {
        const auto to = p.lockPoint - side_mount(p);
        const float desired = std::atan2(to.x, -to.z);
        const float pitch = std::atan2(to.y, std::hypot(to.x, to.z));
        if (std::abs(wrap(desired - base)) > traverse ||
            pitch < orbit_pitch_min(p) || pitch > orbitPitchMax) {
            p.tracking = p.targetCount = 0;
        } else {
            p.yaw = desired;
            p.pitch = pitch;
        }
    }
    p.yaw = wrap(base + std::clamp(wrap(p.yaw - base), -traverse, traverse));
    p.pitch = look_pitch(p, 0.F);
}

inline bool blocked(const Arena &arena, const birch::FlightState &state,
                    const birch::FlightState &next, bool heavy) {
    static constexpr std::array<Vec3, 5> dartHull{
        {{0, 0, 2.6F}, {4.5F, 0, 0}, {-4.5F, 0, 0}, {0, .2F, -3.F}, {}}};
    static constexpr std::array<Vec3, 11> heavyHull{{{0, 0, 8},
                                                     {0, 0, 4},
                                                     {},
                                                     {0, 0, -4},
                                                     {0, 1, -9},
                                                     {6, 0, 1},
                                                     {-6, 0, 1},
                                                     {10, 0, 1},
                                                     {-10, 0, 1},
                                                     {13, 0, 0},
                                                     {-13, 0, 0}}};
    const std::span<const Vec3> hull =
        heavy ? std::span<const Vec3>{heavyHull} : std::span<const Vec3>{dartHull};
    const auto fa = birch::flight_frame(state), fb = birch::flight_frame(next);
    for (const auto offset : hull) {
        const auto a = state.position + fa.transform(offset);
        const auto b = next.position + fb.transform(offset);
        const float radius = heavy ? (offset.x == 0 ? 1.95F : 1.2F) : .45F;
        if (lengthSquared(b - a) > .0000001F && arena.physics().sweep_sphere(a, b, radius))
            return true;
    }
    return false;
}
} // namespace bittitan::flight
