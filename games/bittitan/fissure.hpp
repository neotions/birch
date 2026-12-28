#pragma once
#include "birch/physics.hpp"
#include <algorithm>
#include <array>
#include <cmath>

namespace bittitan::fissure {
using birch::Vec3;

inline constexpr float groundHalfX = 304.F, groundMinZ = -156.F, groundMaxZ = 216.F;
inline constexpr float flightHalfX = 340.F, flightMinZ = -210.F, flightMaxZ = 440.F;
inline constexpr float fighterCeiling = 420.F;
inline constexpr Vec3 orbitCenter{0.F, 0.F, 120.F};

// Five stacked combat horizons above glacial sea level (0 m).
inline constexpr float seaY = 0.F;
inline constexpr float dockY = 4.F;
inline constexpr float shipY = 58.F;
inline constexpr float undertrussY = 102.F;
inline constexpr float midY = 112.F;
inline constexpr float fallsY = 166.F;
inline constexpr float crownY = 220.F;

inline constexpr std::array<float, 5> cageStops{dockY, shipY, midY, fallsY, crownY};

// Five equal Domination flags: A Intake, B Crown, C Crosshead, D Tide Dock, E Dispatch.
inline constexpr std::array<Vec3, 5> objectives{{
    {-188.F, midY, 0.F},
    {0.F, crownY, -82.F},
    {0.F, midY, 0.F},
    {0.F, dockY, 76.F},
    {188.F, midY, 0.F},
}};

// Cantilevered orange summit diving beams at B Crown (x = +-46, z = -34..-5).
// Normal run (6.85 m/s) lands on C's deck (z = -18..+18); sprint (10.72 m/s)
// clears C's seaward edge and lands on D's catch apron (z = +26..+54).
inline constexpr float diveX = 46.F;
inline constexpr float diveTipZ = -5.F;
inline constexpr float bridgeHalfZ = 18.F;
inline constexpr float apronMinZ = 26.F, apronMaxZ = 54.F;

// The suspended Petrel orbital corvette sits inland of the dive corridor at z = -46.
inline constexpr float shipZ = -46.F;
inline constexpr float fallsZ = -66.F;

// Outer protected rail inclines connect each team's mid-level hub to B Crown and D Tide Dock.
// Wide 16x16 m platforms carry infantry, bots, grunts and heavy walkers (Sledge/Ares).
struct Incline {
    static constexpr int dwell = 240, travel = 300, leg = dwell + travel;
    static constexpr int cycle = 2 * leg;
    static constexpr int phaseOffset = 720; // Arrives at Mid at t = 6.0 s for opening rollout.
    static constexpr float midX = 214.F, destX = 88.F;
    static constexpr float midZ = 57.F;
    static constexpr float halfPad = 7.2F;

    int car; // 0: West->Crown, 1: West->Dock, 2: East->Crown, 3: East->Dock
    int phase;

    explicit Incline(int elapsed, int index) : car(index), phase((elapsed + phaseOffset) % cycle) {}

    float side() const noexcept {
        return car < 2 ? -1.F : 1.F;
    }
    bool upper() const noexcept {
        return (car & 1) == 0;
    }
    Vec3 mid_pos() const noexcept {
        return {side() * midX, midY, upper() ? -midZ : midZ};
    }
    Vec3 dest_pos() const noexcept {
        return {side() * destX, upper() ? crownY : dockY, upper() ? -82.F : 76.F};
    }
    bool at_mid() const noexcept {
        return phase < dwell;
    }
    bool at_dest() const noexcept {
        return phase >= leg && phase < leg + dwell;
    }
    bool boarding_mid() const noexcept {
        return phase == dwell - 1;
    }
    bool boarding_dest() const noexcept {
        return phase == leg + dwell - 1;
    }
    float progress() const noexcept {
        if (phase < dwell)
            return 0.F;
        if (phase < leg) {
            const float t = float(phase - dwell) / float(travel);
            return t * t * (3.F - 2.F * t);
        }
        if (phase < leg + dwell)
            return 1.F;
        const float t = float(phase - leg - dwell) / float(travel);
        return 1.F - t * t * (3.F - 2.F * t);
    }
    Vec3 sample(float u) const noexcept {
        const auto a = mid_pos(), b = dest_pos();
        // Roll clear of both boarding canopies before changing elevation.
        const float v = std::clamp((u - .145F) / .71F, 0.F, 1.F);
        return {std::lerp(a.x, b.x, u), std::lerp(a.y, b.y, v), std::lerp(a.z, b.z, u)};
    }
    Vec3 position() const noexcept {
        return sample(progress());
    }
    // Exit apron immediately beside each station bay so departing riders clear cleanly.
    Vec3 mid_exit() const noexcept {
        return {side() * midX, midY, upper() ? -40.F : 40.F};
    }
    Vec3 dest_exit() const noexcept {
        return {side() * (destX - 12.F), upper() ? crownY : dockY, upper() ? -82.F : 76.F};
    }
};

// Inner exposed vertical hoist cages at both bridge abutments serve all five vertical levels.
struct Cage {
    static constexpr int dwell = 120, travel = 180, leg = dwell + travel;
    static constexpr int legs = 8, cycle = legs * leg;
    static constexpr float towerX = 100.F, towerZ = -30.F;
    static constexpr float halfPad = 5.2F;

    // 8-leg path: 0 -> 1 -> 2 -> 3 -> 4 -> 3 -> 2 -> 1 -> 0
    static constexpr std::array<int, 8> fromStop{0, 1, 2, 3, 4, 3, 2, 1};
    static constexpr std::array<int, 8> toStop{1, 2, 3, 4, 3, 2, 1, 0};

    int sideIndex; // 0: West (-1), 1: East (+1)
    int legIndex;
    int time;

    explicit Cage(int elapsed, int index) : sideIndex(index) {
        // West starts at Mid (stop 2) heading up; East starts at Mid (stop 2) heading down.
        const int offset = index == 0 ? 2 * leg : 6 * leg;
        const int p = (elapsed + offset) % cycle;
        legIndex = p / leg;
        time = p % leg;
    }

    float side() const noexcept {
        return sideIndex == 0 ? -1.F : 1.F;
    }
    int current_stop() const noexcept {
        return fromStop[legIndex];
    }
    int next_stop() const noexcept {
        return toStop[legIndex];
    }
    bool dwelling() const noexcept {
        return time < dwell;
    }
    bool departing() const noexcept {
        return time == dwell - 1;
    }
    // A retracting landing slides out from the solid waiting bay. The
    // vertical shaft is clear of floors all the way from dock to summit.
    static constexpr float landingX = 86.F;
    Vec3 position() const noexcept {
        const auto ease = [](float t) {
            t = std::clamp(t, 0.F, 1.F);
            return t * t * (3.F - 2.F * t);
        };
        constexpr int slide = 32;
        const int ticks = time - dwell;
        const float reach = ease(float(std::min(ticks, travel - ticks)) / slide);
        const float rise = ease(float(ticks - slide) / (travel - 2 * slide));
        return {side() * std::lerp(landingX, towerX, reach),
                std::lerp(cageStops[current_stop()], cageStops[next_stop()], rise), towerZ};
    }
};

inline bool in_bounds(Vec3 p, float margin, bool aircraft = false) noexcept {
    if (aircraft)
        return std::abs(p.x) < flightHalfX - margin && p.z > flightMinZ + margin &&
               p.z < flightMaxZ - margin;
    return std::abs(p.x) < groundHalfX - margin && p.z > groundMinZ + margin &&
           p.z < groundMaxZ - margin;
}

inline int level_band(float y) noexcept {
    if (y < 42.F)
        return 0; // Dock
    if (y > 180.F)
        return 2; // Crown
    return 1;     // Mid / Bridge / Petrel / Falls
}

// Authoritative team spawn pads tucked behind solid rock turns at mid-height.
inline Vec3 spawn_pad(int id, bool grunt) noexcept {
    const float side = ((id - 1) & 1) ? 1.F : -1.F;
    if (grunt) {
        const int n = (id - 1) / 2;
        const int lane = n % 3;
        const int rank = n / 3;
        const float pz = lane == 0 ? 0.F : (lane == 1 ? -16.F : 16.F);
        const float px = side * (224.F + float(rank % 5) * 3.5F);
        // Four files share the original 3.2 m strip inside the blast screens.
        return {px, midY + .12F, pz - 3.2F + float(rank / 5) * (3.2F / 3.F)};
    }
    const int n = (id - 1) / 2;
    const int exit = n % 3;
    const int slot = n / 3;
    const float pz = exit == 0 ? float(slot - 1) * 4.2F
                               : (exit == 1 ? -15.F - float(slot) * 2.2F : 15.F + float(slot) * 2.2F);
    const float px = side * (258.F + float(slot) * 4.2F);
    return {px, midY + .12F, pz};
}

// Multi-level route guidance for bots and grunts across A, B, C, D, E and the four inclines.
inline Vec3 route(Vec3 feet, int flag, Vec3 post, int team) noexcept {
    const Vec3 target = objectives[flag];
    const int curBand = level_band(feet.y);
    const int dstBand = level_band(target.y);
    const float side = feet.x < 0.F ? -1.F : 1.F;
    const float teamSide = team ? 1.F : -1.F;

    if (curBand == dstBand) {
        // On Mid horizon: route around the bridge offset winch housings cleanly.
        if (curBand == 1) {
            if (std::abs(feet.x) > 251.F && std::abs(feet.z) < 12.F)
                return {side * 255.F, midY, std::copysign(15.F, feet.z)};
            if (std::abs(feet.x) > 224.F)
                return {side * 219.F, midY, std::copysign(14.F, feet.z)};
            if (std::abs(feet.x) > 203 && std::abs(feet.z) > 18)
                return {side * 214, midY, 0};
            if (std::abs(feet.x) > 122 && std::abs(feet.z) > 9)
                return {side * std::clamp(std::abs(feet.x), 132.F, 218.F), midY,
                        std::copysign(7.F, feet.z)};
            if (std::abs(feet.x) < 118.F && std::abs(feet.z) > 15.F)
                return {feet.x, midY, 0.F};
            // On the Crosshead deck, gently bias around the offset winch housings.
            if (std::abs(feet.x) < 42.F && std::abs(target.x - feet.x) > 12.F) {
                const float laneZ = feet.x < 0.F ? 9.F : -9.F;
                if (std::abs(feet.z - laneZ) > 5.F)
                    return {feet.x + std::copysign(12.F, target.x - feet.x), midY, laneZ};
            }
            if (std::abs(feet.x) > 246.F && std::abs(feet.z) > 22.F)
                return {side * 238.F, midY, std::copysign(14.F, feet.z)};
        }
        // On Crown: route between incline stations (x = +-88, z = -82) and B ring (0, -82).
        if (curBand == 2) {
            if (feet.x < -30.F && feet.x > -63.F && std::abs(feet.z + 82.F) < 6.F)
                return {-30.F, crownY, -73.F};
            if (std::abs(feet.z + 82.F) > 20.F)
                return {std::clamp(feet.x, -86.F, 86.F), crownY, -82.F};
        }
        // On Tide Dock: stay on dry concrete piers & shore paths between x = +-96 and D ring.
        if (curBand == 0) {
            if (feet.z < 52.F)
                return {std::clamp(feet.x, -76.F, 76.F), dockY, 64.F};
        }
        return post;
    }

    // Need to change levels via outer protected rail inclines (carry pilots, bots, grunts &
    // Titans!).
    if (curBand == 1) {
        // Choose own side's incline unless already deep on the far side.
        const float useSide = std::abs(feet.x) > 90.F ? side : teamSide;
        const bool goUp = dstBand == 2;
        const int carIdx = (useSide < 0.F ? 0 : 2) + (goUp ? 0 : 1);
        const Incline inc(0, carIdx);
        const auto pad = inc.mid_pos();
        // If on the Crosshead bridge, first exit to the abutment before turning into the incline
        // bay.
        if (std::abs(feet.x) < 130.F)
            return {useSide * 150.F, midY, 0.F};
        // Leave the bunker around its central blast shield. Approach the
        // car squarely between its uprights, on the supported side of the cut.
        if (std::abs(feet.x) > 251.F && std::abs(feet.z) < 12.F)
            return {useSide * 255.F, midY, goUp ? -15.F : 15.F};
        if (std::abs(feet.x) > 229.F)
            return {useSide * 225.F, midY, std::copysign(14.F, feet.z)};
        if (std::abs(feet.x - pad.x) > 4.F || feet.z * pad.z < 0)
            return {pad.x, midY, 0.F};
        return pad;
    }

    // Currently at Crown (2) or Tide Dock (0), heading to Mid (1) or the opposite extreme.
    // Ride the nearest incline back to Mid!
    const float useSide = std::abs(feet.x) > 24.F ? side : teamSide;
    const bool atCrown = curBand == 2;
    const int carIdx = (useSide < 0.F ? 0 : 2) + (atCrown ? 0 : 1);
    const Incline inc(0, carIdx);
    return inc.dest_pos();
}

// Approximate local playable floor height for radar/UI/drone guidance.
inline float ground(float x, float z) noexcept {
    if (z < -42.F && std::abs(x) < 118.F)
        return crownY;
    if (z > 24.F && std::abs(x) < 148.F)
        return dockY;
    if (std::abs(z) <= 22.F && std::abs(x) <= 130.F)
        return midY;
    if (std::abs(x) >= 124.F)
        return midY;
    return seaY;
}

// Deterministic Patagonian mountain snowstorm cycle driven solely from replicated match elapsed
// ticks (60 Hz). Starts clear at t = 0 so opening flyovers and backdrops stay crisp, then rolls
// a howling snow squall down from Cordillera Darwin every 150 seconds.
inline float storm_intensity(int elapsed) noexcept {
    if (elapsed <= 0)
        return 0.F;
    constexpr float period = 150.F;
    const float s = std::fmod(float(elapsed) / 60.F, period);
    auto smooth = [](float edge0, float edge1, float x) {
        const float t = std::clamp((x - edge0) / (edge1 - edge0), 0.F, 1.F);
        return t * t * (3.F - 2.F * t);
    };
    const float rise = smooth(35.F, 58.F, s);
    const float clear = 1.F - smooth(105.F, 128.F, s);
    return rise * clear;
}

// Analytic shelter check for Fissure interiors so wind-driven snow stays outside hangars,
// tunnels, the Petrel hull, the Crosshead undertruss and heated sheds, and howling wind ducks
// naturally indoors.
inline bool sheltered(Vec3 p) noexcept {
    // Inside Petrel orbital corvette interior spine (y = 58..66.4 m, z = -54..-38).
    if (std::abs(p.x) < 62.F && p.y >= shipY - 1.F && p.y <= shipY + 9.F &&
        std::abs(p.z - shipZ) < 8.5F)
        return true;
    // Beneath Crosshead bridge deck (walkable undertruss corridor, y = 101..111.5 m).
    if (std::abs(p.x) < 124.F && p.y >= undertrussY - 1.F && p.y <= midY - .5F &&
        std::abs(p.z) < 17.5F)
        return true;
    // Inside rock-carved Falls Gallery behind the waterfall (y = 165..173 m).
    if (std::abs(p.x) < 96.F && p.y >= fallsY - 1.F && p.y <= fallsY + 7.5F &&
        std::abs(p.z - fallsZ) < 6.F)
        return true;
    // Inside twin Tide Dock concrete hangar bays (x = +-36 +- 16, y = 4..24 m, z = 58..94).
    if (std::abs(std::abs(p.x) - 36.F) < 16.5F && p.y >= dockY - .5F && p.y <= dockY + 21.F &&
        p.z >= 58.F && p.z <= 94.F)
        return true;
    // Inside E Dispatch barrel-vaulted rescue hangar (x = 166..210, y = 112..129 m, |z| < 21).
    if (p.x >= 166.F && p.x <= 210.F && p.y >= midY - .5F && p.y <= midY + 17.5F &&
        std::abs(p.z) < 21.5F)
        return true;
    // Inside B Crown east heated de-icing shed (x = 30..70, y = 220..232 m, z = -94..-70).
    if (p.x >= 30.F && p.x <= 70.F && p.y >= crownY - .5F && p.y <= crownY + 12.2F &&
        p.z >= -94.F && p.z <= -70.F)
        return true;
    // Inside Earth & Mars staging bunkers (|x| = 248..296, y = 112..124 m, |z| < 29).
    if (std::abs(p.x) >= 248.F && std::abs(p.x) <= 296.F && p.y >= midY - .5F &&
        p.y <= midY + 12.5F && std::abs(p.z) < 29.F)
        return true;
    return false;
}
} // namespace bittitan::fissure
