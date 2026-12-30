#pragma once

#include "birch/entities.hpp"
#include <algorithm>
#include <array>
#include <cmath>

namespace bittitan::delivery {
// Each dock pair shares a clear air lane. Height is the top of the parcel
// lift. The platform and the courier use the same coordinates.
struct Lane {
    float pickup, drop, y, z, cruise;
    int leg, offset;
};
inline constexpr std::array lanes{
    Lane{108, 46, 10.2F, 44, 12.82F, 412, 181}, Lane{-27.8F, 33.8F, 13.15F, 41, 14.62F, 600, 920},
    Lane{-52, 79, 9.8F, 65, 17.2F, 844, 777}, Lane{-30, 29, 14.9F, -3.5F, 18.8F, 530, 49},
    Lane{-41, 57, 8, 71, 13.4F, 691, 986}};
inline constexpr float belly = .84F;
struct Courier {
    birch::EntityHandle id{};
    birch::Vec3 position{};
    float tilt{}, rpm{}, rotor{};
    int phase{};
    bool loaded{}, parked{};

    void update(const Lane &lane, bool emergency) {
        // Under alarm finish only the current trip, at priority speed.
        // Lock into the receiving rack instead of starting another delivery.
        const int cycle = 2 * lane.leg;
        if (!parked) {
            const int step = emergency ? 2 : 1;
            const int remaining = lane.leg - phase % lane.leg;
            parked = emergency && (remaining <= step || phase % lane.leg == 0);
            if (parked)
                phase = phase % lane.leg == 0 ? phase : (phase + remaining) % cycle;
            else
                phase = (phase + step) % cycle;
        }
        const int elapsed = phase % lane.leg;
        const bool outbound = phase < lane.leg;
        const auto ease = [](float x) {
            const float t = std::clamp(x, 0.F, 1.F);
            return t * t * (3 - 2 * t);
        };
        const float p = float(elapsed) / float(lane.leg);
        rpm = ease((p - .03F) * 20.F) * ease((1.F - p) * 20.F);
        rotor = std::fmod(rotor + rpm * .91F, 6.2831853F);
        const float lift = ease((p - .08F) / .12F) * ease((1.F - p) / .12F);
        const float u = ease((p - .17F) / .75F);
        const float dir = outbound == (lane.drop > lane.pickup) ? 1.F : -1.F;
        const float bob = .075F * std::sin(float(phase) * .077F) * lift;
        tilt = -dir * .136F * std::sin(u * 6.2831853F) * lift;
        position = {std::lerp(lane.pickup, lane.drop, outbound ? u : 1 - u),
                    std::lerp(lane.y + belly, lane.cruise, lift) + bob, lane.z};
        loaded = outbound;
    }
};
} // namespace bittitan::delivery
