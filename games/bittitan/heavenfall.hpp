#pragma once
#include "birch/physics.hpp"
#include <algorithm>
#include <array>
#include <cmath>

namespace bittitan::orbital {
using birch::Vec3;
inline constexpr int pilots = 16;
inline constexpr float halfLength = 150, halfWidth = 94, dropHeight = 10;
inline constexpr float laneZ[] = {0, -68, 68};

constexpr float grade(float z) {
    return std::clamp((-z - 22) * .36F, 0.F, 9.F) - std::clamp((z - 22) * .36F, 0.F, 9.F);
}
constexpr float hull(float x) {
    const float d = x > 6 ? x - 6 : 6 - x;
    return d <= 6    ? 12.F
           : d <= 30 ? 12.F - (d - 6) / 6
           : d <= 66 ? 8.F - (d - 30) / 3
           : d <= 84 ? -4.F - (d - 66) * (5.F / 18.F)
                     : -9.F;
}
constexpr float cut(float x) {
    return -8.F * std::clamp(std::min(x + 56, 49 - x) / 24, 0.F, 1.F);
}
constexpr float viaduct(float x) {
    return 9.F * std::clamp(std::min(x + 50, 45 - x) / 30, 0.F, 1.F);
}
constexpr float ground(float x, float z) {
    if (z >= 74)
        return hull(x);
    if (z >= -86.5F && z <= -75.5F)
        return 9 + 11 * std::clamp(std::min(x + 60, 51 - x) / 32, 0.F, 1.F);
    if (z >= -22 && z <= 22)
        return z >= 4 && x >= -56 && x <= 49 ? viaduct(x) : cut(x);
    if (z < -22 && z > -47 && x >= -8 && x <= 8)
        return -8 - (z + 22) * (17.F / 25);
    if (z > 22 && z < 47 && x >= -8 && x <= 8)
        return -8 - (z - 22) / 25;
    return grade(z);
}
constexpr Vec3 spawn(int id) {
    const int slot = (id - 1) / 2;
    const float z =
        slot >= 6 ? (slot == 6 ? -8.F : 8.F) : laneZ[slot % 3] + (slot < 3 ? -4.F : 4.F);
    return {(id % 2 ? -1.F : 1.F) * (slot >= 6 ? 144.F : 139.F), grade(z) + .12F, z};
}
inline constexpr std::array posts{Vec3{-75, 0, 0}, Vec3{0, 9, -55}, Vec3{0, 9, 13}, Vec3{0, -9, 55},
                                  Vec3{75, 0, 0}};

// Control points are street centrelines, not patrol destinations. A bot
// joining a fight partway along a street picks it up from its current x.
struct Bend {
    float x, z;
};
inline constexpr std::array orchard{Bend{-116, -55}, Bend{-70, -55}, Bend{-45, -52}, Bend{-32, -52},
                                    Bend{-10, -55},  Bend{10, -55},  Bend{28, -58},  Bend{42, -58},
                                    Bend{65, -55},   Bend{116, -55}};
inline constexpr std::array docks{Bend{-116, 55}, Bend{-70, 55}, Bend{-39, 61}, Bend{-10, 55},
                                  Bend{18, 54},   Bend{46, 60},  Bend{72, 55},  Bend{116, 55}};
inline constexpr std::array outer{Bend{-116, 81}, Bend{-64, 81}, Bend{-38, 85}, Bend{0, 83},
                                  Bend{33, 80},   Bend{66, 81},  Bend{116, 81}};
inline constexpr std::array under{Bend{-116, -13}, Bend{-72, -9}, Bend{-54, -13},
                                  Bend{-32, -15},  Bend{-6, -12}, Bend{14, -11},
                                  Bend{32, -14},   Bend{70, -9},  Bend{116, -13}};
inline constexpr std::array over{Bend{-116, 13}, Bend{-86, 9}, Bend{-55, 14},
                                 Bend{-27, 13},  Bend{-5, 10}, Bend{18, 14},
                                 Bend{48, 12},   Bend{78, 10}, Bend{116, 13}};
constexpr float curve(const auto &path, float x) {
    for (size_t k = 1; k < path.size(); ++k) {
        const auto a = path[k - 1], b = path[k];
        if (x <= b.x)
            return std::lerp(a.z, b.z, std::clamp((x - a.x) / (b.x - a.x), 0.F, 1.F));
    }
    return path.back().z;
}
constexpr float street(float x, float lane, float side) {
    if (lane < 0)
        return side < 0 ? -81.F : curve(orchard, x);
    if (lane > 0)
        return side < 0 ? curve(docks, x) : curve(outer, x);
    return side < 0 ? curve(under, x) : curve(over, x);
}
inline Vec3 route(Vec3 feet, int id, Vec3 pad, int elapsed) {
    const int slot = (id - 1) / 2;
    const float dir = id % 2 ? 1.F : -1.F;
    const float lane = pad.z < -33 ? -68.F : pad.z > 33 ? 68.F : 0.F;
    const float side = pad.z < lane ? -1.F : 1.F;
    if (feet.x * dir < -119) {
        const float x = (feet.z - lane) * side < 11 ? -139.F : -108.F;
        return {x * dir, grade(lane), lane + side * 14};
    }
    const float target = ((elapsed / 1060 + slot / 3 + slot % 3) & 1) ? 55.F : -51.F;
    const float x = feet.x + std::clamp(target * dir - feet.x, -10.F, 10.F);
    const float z = street(x, lane, side);
    return {x, ground(x, z), z};
}
} // namespace bittitan::orbital
