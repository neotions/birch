#pragma once

#include "birch/physics.hpp"
#include "birch/weather.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace bittitan::uplink {
using birch::Vec3;

// 4 vs 4 pilot-only covert compute cluster set in the Cordillera Azul cloud forest, Peru.
inline constexpr int pilots = 8;
inline constexpr int scoreLimit = 150;             // 30 pilot kills at 5 points per kill.
inline constexpr int matchDuration = 10 * 60 * 60; // 10 minutes at 60 Hz.
inline constexpr float halfLength = 54.F, halfWidth = 56.F;
inline constexpr float gorgeKillY = -18.F;

// Rolling tropical cloud-forest squall. A clear fair-weather window opens each
// 110-second cycle before dark cloud banks, 19 m/s gusts, a west-to-east rain
// curtain and four forked lightning strikes sweep across the ridge and clear east.
inline constexpr birch::WeatherProfile weatherProfile{.periodSeconds = 110,
                                                      .cloudPhases = {20.F, 36.F, 80.F, 98.F},
                                                      .bankCoverage = {.76F, .92F, .44F},
                                                      .direction = {12.F / 13.F, 0.F, -5.F / 13.F},
                                                      .cloudSpeed = 12.5F,
                                                      .frontSpeed = 8.F,
                                                      .frontOrigin = -304.F,
                                                      .rise = 7.F,
                                                      .hold = 31.F,
                                                      .fade = 11.F,
                                                      .horizon = {.13F, .19F, .26F},
                                                      .zenith = {.038F, .065F, .118F},
                                                      .keyGain = .13F,
                                                      .ambientGain = .63F,
                                                      .diskGain = .03F,
                                                      .cloudDirection =
                                                          Vec3{4.F / 5.F, 0.F, -3.F / 5.F},
                                                      .cloudDistance = 3200.F,
                                                      .wind = {2.8F, 0.F, -1.6F},
                                                      .gustSpeed = 16.2F};

inline constexpr std::array lightningSeconds{48.F, 58.F, 68.F, 77.F};

inline constexpr std::array<Vec3, 4> lightningSites{
    {{-94.F, -18.F, 138.F}, {112.F, 16.F, -124.F}, {86.F, -22.F, 152.F}, {-118.F, 12.F, -108.F}}};
static_assert(lightningSites.size() == lightningSeconds.size());

// First contact is in the squall. Audio, the moving rain front and the sky all
// follow match time, including pauses and the wrap back to the fair interval.
inline constexpr int openingWeatherTicks = 45 * 60;
[[nodiscard]] constexpr int storm_tick(int simTick) noexcept {
    return std::max(0, openingWeatherTicks + simTick);
}

inline constexpr Vec3 dishCenter{0.F, 12.8F, 40.F};
inline constexpr Vec3 dishAim{-.48F, .8F, -.36F};
inline constexpr Vec3 dishFocus = dishCenter + dishAim * 7.55F;
inline constexpr float bridgeY = 3.85F, poolY = 2.06F;

// Both outer loops start at the original lane elevation. Keep collision,
// rain impacts and AI waypoints on the same grades, even at the landings.
inline constexpr float exchangeY = -6.5F, ridgeY = 10.8F, roofY = 8.4F;
inline constexpr float climbX = 28.5F, climbHalf = 2.4F, stairX = 19.9F;
[[nodiscard]] constexpr float spillway_y(float z) noexcept {
    return std::lerp(roofY, ridgeY, std::clamp((-z - 12.35F) / 19.65F, 0.F, 1.F));
}
[[nodiscard]] constexpr float stair_y(float z) noexcept {
    return std::lerp(bridgeY, roofY, std::clamp((-z - 1.8F) / 8.6F, 0.F, 1.F));
}

// Convert BitTitan's 60 Hz simulation tick into Birch's 120 Hz weather clock.
[[nodiscard]] inline birch::WeatherSample sample_storm(int simTick) noexcept {
    const auto ticks =
        static_cast<std::uint64_t>(storm_tick(simTick)) * (birch::kWorldTicksPerSecond / 60ULL);
    return birch::sample_weather(weatherProfile, ticks);
}

// Ground-level deck elevation across the three lanes and two arrival compounds:
// - North rainforest & cooling-basin terrace (z <= -19.5): +2.0 m
// - North pipe-cut trench (-19.5 < z < -12.5) & Center compute hall / plazas: 0.0 m
// - South cantilever cliffside catwalk & gondola station (z >= 15.5): -1.2 m
// - West (EEF) & East (MRA) arrival compounds (|x| >= 32): +1.2 m
[[nodiscard]] constexpr float ground(float x, float z) noexcept {
    const float ax = x < 0.F ? -x : x;
    if (z < -25.5F && ax <= 33.F) {
        if (z <= -46.5F)
            return ridgeY;
        if (ax >= climbX - climbHalf && ax <= climbX + climbHalf)
            return std::lerp(2.F - (ax - 24.F) * .1F, ridgeY, (-z - 25.5F) / 21.F);
    }
    if (z >= 24.5F && ax < 24.F) {
        if (ax >= 20.35F && ax <= 23.75F)
            return std::lerp(-1.2F, exchangeY, std::min(1.F, (z - 24.5F) / 13.5F));
        if (z >= 32.F && ax >= 2.6F && ax <= 5.6F)
            return std::lerp(-1.2F, exchangeY, std::min(1.F, (z - 32.F) / 13.F));
        if (z >= 38.F)
            return exchangeY;
    }
    if (ax >= 32.F)
        return 1.2F;
    // Smooth approach ramps connecting the +/-1.2 m arrival compounds to the three lanes.
    if (ax > 24.F) {
        const float u = (ax - 24.F) / 8.F;
        if (z <= -15.5F)
            return std::lerp(2.0F, 1.2F, u);
        if (z >= 15.5F)
            return std::lerp(-1.2F, 1.2F, u);
        return std::lerp(0.F, 1.2F, u);
    }
    // Cross-plaza ramps (|x| in [19.2, 24]) stepping up to North terrace and down to South catwalk.
    // Leaving |x| in [16.0, 19.2] flat at 0.0 m keeps the North pipe-cut entrance flush with both
    // plazas.
    if (ax >= 16.F && z > 12.5F)
        return std::lerp(0.F, -1.2F, std::min(1.F, (z - 12.5F) / 3.F));
    if (ax >= 19.2F) {
        if (z <= -19.5F)
            return 2.0F;
        if (z < -13.5F)
            return std::lerp(0.F, 2.0F, (-13.5F - z) / 6.F);
        return 0.F;
    }
    // Central span (|x| < 19.2): North terrace, pipe cut, indoor compute hall, South catwalk.
    if (z <= -19.5F)
        return 2.0F;
    if (z >= 15.5F || (ax > 3.2F && z > 12.4F))
        return -1.2F;
    if (ax <= 3.2F && z > 12.0F)
        return std::lerp(0.F, -1.2F, (z - 12.0F) / 3.5F);
    return 0.F;
}

struct SurfaceInfo {
    float groundY{};
    float roofY{1000.F}; // < 500 m when covered by an indoor roof or veranda canopy.
    bool water{};
    [[nodiscard]] constexpr bool sheltered(float y) const noexcept {
        return roofY < 500.F && y < roofY - .12F;
    }
};

// Authoritative shelter and water truth shared by rain streaks, splash rings,
// mist curtains and muffled indoor storm audio.
[[nodiscard]] constexpr SurfaceInfo surface_at(float x, float z) noexcept {
    const float ax = x < 0.F ? -x : x, az = z < 0.F ? -z : z;
    const float g = ground(x, z);
    if (ax <= 2.2F && z <= -12.35F && z > -46.5F)
        return {g, spillway_y(z), false};
    if (z <= -46.5F && ax <= 33.F) {
        if (ax <= 5.3F)
            return {ridgeY, ridgeY + 4.25F, false};
        return {ridgeY, 1000.F, false};
    }
    if (z <= -1.8F && z >= -10.4F && ax >= stairX - 1.6F && ax <= stairX + 1.6F)
        return {g, stair_y(z), false};
    if (ax >= 16.35F && ax <= stairX + 1.6F && z >= -13.8F && z <= -10.4F)
        return {g, roofY, false};
    if (z >= 44.5F && z <= 50.F && ax <= 6.5F)
        return {exchangeY, -2.25F, false};
    if (ax <= 16.35F && az <= 12.35F) {
        const float dx = ax - 3.9F, dz = az - 3.6F;
        const float top = (dx * dx + dz * dz <= 1.55F * 1.55F)   ? 10.65F
                          : ax >= 8.F && ax <= 14.F && az <= 2.F ? 11.4F
                                                                 : 8.4F;
        return {g, top, false};
    }
    if (ax <= 17.2F && az >= 4.3F && az <= 8.7F)
        return {g, 3.8F, false};
    if (ax <= 4.8F && z >= -30.8F && z <= -22.2F)
        return {2.F, 5.88F, false};
    if (x >= 7.77F && x <= 12.23F && z >= 27.14F && z <= 30.26F)
        return {-1.2F, 1.7F, false};
    if (ax <= 6.7F && z >= 21.5F && z <= 31.3F)
        return {-1.2F, bridgeY, false};
    if (ax <= 1.7F && z >= 12.32F && z <= 21.5F)
        return {g, bridgeY, false};
    if (ax >= 6.7F && ax < 20.3F && z >= 21.5F && z <= 24.1F)
        return {g, std::lerp(bridgeY, -1.2F, (ax - 6.7F) / 13.6F), false};
    if (ax >= 16.32F && ax <= 34.5F && az <= 1.8F)
        return {g, std::lerp(bridgeY, 1.2F, std::max(0.F, (ax - 24.F) / 10.5F)), false};
    if (ax >= 35.F && ax <= 48.6F && az <= 10.8F)
        return {1.2F, 5.28F, false};
    if (ax >= 5.6F && ax <= 18.6F && z >= -34.2F && z <= -28.8F)
        return {poolY, 1000.F, true};
    if (ax <= 1.815F && z >= 35.27F && z <= 40.325F)
        return {g, -.92F, false};
    if (z > 24.5F && ax <= 24.F) {
        if ((ax <= 6.8F && z <= 32.F) || (ax >= 20.35F && ax <= 23.75F && z <= 38.F) ||
            (ax >= 2.6F && ax <= 5.6F && z >= 32.F && z <= 45.F) || (z >= 38.F && z <= 50.F))
            return {g, 1000.F, false};
        return {-68.F, 1000.F, false};
    }
    if (z < -35.2F && z > -46.5F && ax < 26.1F)
        return {-19.F, 1000.F, false};
    if (z > 26.F && ax > 24.F)
        return {-68.F, 1000.F, false};
    return {g, 1000.F, false};
}

[[nodiscard]] constexpr bool sheltered(Vec3 point) noexcept {
    return surface_at(point.x, point.z).sheltered(point.y);
}

// Five tactical landmarks kept compatible with DominationMatch::flag_pos queries
// and bot patrol anchors in Death Match Mini.
inline constexpr std::array<Vec3, 5> objectives{{
    {-33.F, 1.2F, 0.F},  // West gatehouse threshold
    {0.F, 2.0F, -25.5F}, // North rainforest cooling pavilion
    {0.F, 0.F, 0.F},     // Center indoor cryo-compute core
    {0.F, -1.2F, 20.F},  // South cliffside gondola & uplink catwalk
    {33.F, 1.2F, 0.F},   // East transformer threshold
}};

// Eight sightline-screened pads per team (4 opening pads behind the spawn blast
// wall + 4 covered flank alcoves for live respawns when enemies push a courtyard).
[[nodiscard]] constexpr Vec3 spawn_pad(int team, int index) noexcept {
    const float side = team ? 1.F : -1.F;
    switch (index & 7) {
    case 0:
        return {side * 46.F, 1.32F, -16.F};
    case 1:
        return {side * 46.F, 1.32F, -5.5F};
    case 2:
        return {side * 46.F, 1.32F, 5.5F};
    case 3:
        return {side * 46.F, 1.32F, 16.F};
    case 4:
        return {side * 42.F, 1.32F, -21.5F};
    case 5:
        return {side * 42.F, 1.32F, 21.5F};
    case 6:
        return {side * 28.0F, ground(28.0F, -20.5F) + .12F, -20.5F};
    default:
        return {side * 28.0F, ground(28.0F, 20.2F) + .12F, 20.2F};
    }
}

[[nodiscard]] constexpr Vec3 spawn(int seat) noexcept {
    const int team = (seat - 1) & 1;
    const int slot = (seat - 1) / 2;
    return spawn_pad(team, slot);
}

// Keep the bend between the pump cabinets and the root buttresses. Both
// directions use the same strip, including the return to the valve house.
[[nodiscard]] constexpr float intake_path(float ax) noexcept {
    if (ax <= 9.F || ax >= 17.5F)
        return -24.2F;
    const float t = std::min({1.F, (ax - 9.F) / 2.7F, (17.5F - ax) / 2.7F});
    return -24.2F - 1.61F * t;
}

[[nodiscard]] constexpr float ridge_path(float ax) noexcept {
    return -49.7F - 1.9F * std::clamp(std::min((ax - 7.F) / 3.F, (19.F - ax) / 3.F), 0.F, 1.F);
}

[[nodiscard]] inline Vec3 route(Vec3 feet, int id, int elapsed) noexcept {
    const int slot = (id - 1) / 2;
    const float dir = (id & 1) ? 1.F : -1.F;
    const float ax = std::abs(feet.x), az = std::abs(feet.z);
    const float side = feet.x < 0.F ? -1.F : 1.F;
    const int phase = elapsed < 840 && slot == 0   ? 5
                      : elapsed < 840 && slot == 3 ? 6
                                                   : (elapsed / 840 + slot) % 7;
    const bool gallery = phase == 4;
    const float lane = phase == 0 || phase == 5   ? -24.2F
                       : phase == 1               ? ((slot & 1) ? 6.5F : -6.5F)
                       : phase == 2 || phase == 6 ? 19.5F
                       : phase == 3               ? -15.5F
                                                  : 0.F;
    const auto target = [](float x, float z) { return Vec3{x, ground(x, z), z}; };
    if (ax > 35.9F) {
        // Round the blast door before committing to a diagonal. Crossing its
        // corner directly from the inner pads used to strand both pilots.
        const float exit = feet.z >= 0 ? 1.F : -1.F;
        if (az >= 15.F) {
            if (ax > 41.F && az < 19.55F)
                return target(side * 43.F, exit * 20.25F);
            return target(side * 34.7F, exit * 20.15F);
        }
        if (az < 9.8F)
            return target(side * 42.F, exit * 11.7F);
        return target(side * 35.F, exit * 10.7F);
    }
    // Commit to a flank once off the main platform. Do not leave a bridge
    // midway just because the patrol phase changed. Both teams use the same
    // landmarks in reverse order.
    if (feet.z < -25.55F && ax > 25.5F) {
        if (side == dir && (feet.z > -46.5F || ax > 27.8F))
            return target(side * climbX, -22.2F);
        if (side != dir && feet.z > -48.8F)
            return target(side * climbX, -50.F);
    }
    if (feet.z < -46.45F && feet.y > 9.5F) {
        if (ax < 1.1F && ((slot & 1) || feet.z > -49.F))
            return {0.F, ridgeY, -40.F};
        const float x = feet.x + std::clamp(dir * climbX - feet.x, -2.5F, 2.5F);
        return target(x, ridge_path(std::abs(x)));
    }
    // Half the gallery patrols take the stairs. Finish climbing onto the
    // flat landing before turning inboard, even after the phase changes.
    if (side != dir && feet.y >= bridgeY - .15F) {
        if (ax > 16.35F && ax <= 21.6F && feet.z < -10.8F && feet.z > -13.9F)
            return {side * 13.8F, roofY, -11.5F};
        if (std::abs(ax - stairX) < 1.6F && feet.z <= -1.75F && feet.z >= -10.8F)
            return {side * stairX, roofY, -11.6F};
        if ((slot & 1) && az < 1.8F && std::abs(ax - stairX) < .48F)
            return {side * stairX, roofY, -11.6F};
    }
    if (ax < 2.25F && feet.y > 8.F && feet.z < -9.F)
        return {0.F, roofY, -8.F};
    if (feet.y >= 8.15F && ax < 16.35F && feet.z < -5.F)
        return {dir * 18.F, roofY, -8.F};
    if (phase == 5 && side != dir && feet.z < -19.9F && ax >= 20.F) {
        if (std::abs(ax - climbX) > .72F)
            return target(side * climbX, -22.4F);
        return target(side * climbX, -49.9F);
    }

    if (feet.z > 24.48F && feet.y < -.3F) {
        if (ax < 5.6F && feet.z < 45.1F)
            return target(side * 4.1F, 19.5F);
        if (feet.z < 40.4F && ax > 19.F)
            return target(side * 22.F, side == dir ? 19.5F : 41.1F);
        if (feet.z > 39.F) {
            if (side != dir) {
                if (ax > 16.4F)
                    return target(side * 16.F, 41.F);
                if (ax > 10.2F)
                    return target(side * 9.9F, 47.F);
                if (slot & 1)
                    return ax > 4.55F ? target(side * 4.1F, 47.F) : target(side * 4.1F, 32.F);
            } else {
                if (ax > 21.55F)
                    return target(side * 22.F, 19.5F);
                if (ax > 15.8F)
                    return target(side * 22.F, 41.F);
                if (ax > 9.65F)
                    return target(side * 16.F, 41.F);
            }
            return target(dir * 10.F, 47.F);
        }
    }
    if (phase == 6 && side != dir && ax > 19.F && ax <= 25.F && feet.z > 16.F) {
        if (std::abs(ax - 22.F) > .45F)
            return target(side * 22.F, 20.F);
        return target(side * 22.F, 41.F);
    }
    // Once on the crossing, commit to the far landing even if the patrol
    // changes mid-span. Choosing a side from the sign of x turns at the hub.
    const float door = feet.z < 0 ? -6.5F : 6.5F;
    if (az < 1.85F && (feet.y > 3.18F || (ax > 24.F && feet.y > ground(feet.x, feet.z) + .21F)))
        return target(dir * 35.1F, 0.F);
    if (gallery && side != dir && ax > 19.8F && az < 14.F) {
        if (ax < 34.42F)
            return target(side * 35.15F, door);
        if (az > 1.15F)
            return target(side * 35.15F, 0.F);
        return {dir * 20.F, bridgeY, 0.F};
    }
    if (ax > 24.F) {
        if (ax > 32.F && az > 16.F)
            return target(side * 23.F, feet.z < 0 ? -22.F : 19.5F);
        // The two retaining walls on the approaches have no ground-level
        // crossover. Stay on the current grade until the open plaza.
        if (az > 15.5F)
            return target(side * 21.5F, feet.z < 0 ? -23.8F : 19.5F);
        return target(side * 21.5F, feet.z < 0 ? -6.5F : 6.5F);
    }
    if (feet.y > 3.18F && feet.z > 10.F && ax < 2.F)
        return {0, bridgeY, 3.F};
    const float goalX = ((elapsed / 1140 + slot) & 1) ? 21.5F * dir : -4.5F * dir;
    const bool inHall = ax < 16.6F && az < 12.4F;
    if (inHall) {
        if (ax < 2.F && feet.z * lane > 0 && (phase == 2 || phase == 3))
            return target(0, lane);
        return target(phase == 1 ? goalX : side * 21.5F, door);
    }
    if (ax >= 19.8F && std::abs(feet.z - lane) > 1.4F) {
        if (gallery)
            return target(side * 21.5F, az > 14.F ? door : -door);
        return target(side * 21.5F, lane);
    }
    if (ax < 19.8F && std::abs(feet.z - lane) > 5.F) {
        if (ax < 1.7F && phase == 1)
            return target(0, door);
        return target(side * 21.5F, feet.z);
    }
    const float lookahead = phase == 0 ? 3.F : 11.F;
    const float x = feet.x + std::clamp(goalX - feet.x, -lookahead, lookahead);
    return target(x, phase == 0 ? intake_path(std::abs(x)) : gallery ? door : lane);
}

} // namespace bittitan::uplink
