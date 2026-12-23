#pragma once
#include "birch/physics.hpp"
#include <algorithm>
#include <array>
#include <cmath>

namespace bittitan::eden {
using birch::Vec3;
enum class Use {
    garage,
    shop,
    pumps,
    clinic,
    market,
    power,
    canteen,
    terminal,
    apartments,
    crew,
    pioneer
};
struct Building {
    Use use;
    float x, z, w, d, h, base;
};
// Coordinates are in game metres. Entrances and gravity share the same shell.
inline constexpr std::array<Building, 11> buildings{{{Use::garage, -288, -58, 54, 54, 19, 28},
                                                     {Use::shop, -292, 76, 36, 28, 8, 28},
                                                     {Use::pumps, -88, -288, 62, 50, 20, 48},
                                                     {Use::clinic, 106, -148, 36, 28, 8, 16},
                                                     {Use::market, 108, 52, 42, 30, 9, 0},
                                                     {Use::power, 112, 288, 60, 48, 18, -18},
                                                     {Use::canteen, -88, 152, 38, 28, 8, -8},
                                                     {Use::terminal, 288, 65, 56, 58, 21, 28},
                                                     {Use::apartments, -104, -58, 40, 30, 12, 6},
                                                     {Use::crew, -78, -142, 38, 30, 8, 24},
                                                     {Use::pioneer, -146, -202, 30, 24, 7, 48}}};
inline constexpr std::array<Vec3, 5> objectives{
    {{-288, 28, -58}, {-88, 48, -288}, {0, 0, 0}, {112, -18, 288}, {239, 28, 65}}};
// The west viaduct bows out over the wash. The dock on the east
// shoulder ties into a straight causeway under the glazed crossing.
inline float bridge_z(float x) {
    if (x >= -120 || x <= -248)
        return 0;
    const float t = (-x - 120) / 128;
    return 288 * t * t * (1 - t) * (1 - t);
}
inline float flank_x(float side, float z) {
    const float t = std::clamp((std::abs(z) - 84) / 170, 0.F, 1.F);
    float depth = z < 0 ? (side < 0 ? 38.F : -43.F) : (side < 0 ? -38.F : 41.F);
    return side * (352 + depth * 16 * t * t * (1 - t) * (1 - t));
}
inline float spine_x(float z) {
    float t = std::clamp((std::abs(z) - 96) / 192, 0.F, 1.F);
    return (z < 0 ? -22.F : -45.F) * 16 * t * t * (1 - t) * (1 - t);
}
// Follow the same bends as the road mesh. Aim ahead on each leg so
// patrols can keep moving while the pilot turns to engage an enemy.
inline Vec3 route(Vec3 feet, int flag, Vec3 post) {
    const Vec3 target = objectives[flag];
    const float x = feet.x, z = feet.z, u = std::abs(x), v = std::abs(z), side = x < 0 ? -1.F : 1.F;
    if (std::hypot(target.x - x, target.z - z) < 18)
        return post;
    const bool outer = flag == 1 || flag == 3;
    if (v > 248) {
        if (outer && target.z * z > 0) {
            if (std::abs(target.z - z) > 6)
                return {x, 0, target.z};
            return post;
        }
        if (u < 344)
            return {side * 352, 0, std::copysign(288.F, z)};
    }
    if (u > 326 || (u > 300 && v > 95)) {
        if (u > 362 && v < 35)
            return {side * 352, 0, 0};
        if (outer) {
            float aim = std::clamp(z + std::copysign(19.F, target.z - z), -288.F, 288.F);
            return {flank_x(side, aim), 0, aim};
        }
        if (target.x * side > 0 && v < 100) {
            if (std::abs(target.z - z) > 5)
                return {side * 352, 0, target.z};
            return post;
        }
        if (v > 5) {
            float aim = std::copysign(std::max(0.F, v - 19), z);
            return {flank_x(side, aim), 0, aim};
        }
    }
    // Cross the terminal via its two truck doors. The eastern flag is
    // on the apron, offset by 49 m from the junction at the terminal.
    if (u > 211 && u <= 326 && v > 8 && v <= 100) {
        if (!outer && target.x * side > 0 && std::abs(z - target.z) < 5)
            return post;
        if (x > 222 && x < 282 && z > 42)
            return {288, 28, 65};
        if (u > 266 && u < 311) {
            if (!outer && target.x * side > 0)
                return {side * 288, 28, target.z};
            return {side * 288, 28, 0};
        }
    }
    if (v > 95 && x < 24 && x > -69) {
        float aim = std::copysign(std::min(288.F, v + 21), z);
        return {spine_x(aim), 0, aim};
    }
    if (outer && u > 288)
        return {side * 352, 0, 0};
    if (!outer && target.x * side > 0 && u > 268) {
        if (std::abs(u - 288) > 5)
            return {side * 288, 28, 0};
        return {side * 288, 28, target.z};
    }
    if (flag == 2 && u < 107)
        return post;
    float direction = outer ? side : std::copysign(1.F, flag == 2 ? -x : target.x);
    float aim = x + direction * 23;
    return {aim, 0, bridge_z(aim)};
}

inline constexpr float stair_rise(Use use) {
    return use == Use::apartments ? 6.F : use == Use::crew || use == Use::pioneer ? 8.F : 0.F;
}
inline constexpr int sectors = 20;
inline constexpr float gate = 66, half = gate * .15838444F, lintel = 15;
struct Rib {
    float scale, y;
};
inline constexpr std::array<Rib, 7> ribs{
    {{1, 15}, {.946F, 27}, {.819F, 38.5F}, {.65F, 47.5F}, {.44F, 54}, {.22F, 58}, {0, 59}}};
inline constexpr float groundLimit = 480, flightLimit = 560;
inline float grade(float x, float z) {
    const float apron = 28 * std::clamp((std::abs(x) - 120) / 128, 0.F, 1.F);
    return std::lerp(apron, z < 0 ? 48.F : -18.F, std::clamp((std::abs(z) - 104) / 144, 0.F, 1.F));
}
inline bool tunnel(Vec3 p) {
    return std::abs(p.x - 40) < 8 && std::abs(p.z) < 248 && p.y < grade(p.x, p.z) - .1F;
}
// Aircraft can turn beyond the playable streets. Keep their ejected pilots on the district side.
inline Vec3 landing(Vec3 p) {
    constexpr float edge = groundLimit - 2;
    return {std::clamp(p.x, -edge, edge), p.y, std::clamp(p.z, -edge, edge)};
}
inline float radial(Vec3 p) {
    // Support planes of the twenty pressure panels, folded into one quadrant.
    float x = std::abs(p.x), z = std::abs(p.z);
    if (z > x)
        std::swap(x, z);
    return std::max({x, .95105652F * x + .30901699F * z, .80901699F * x + .58778525F * z}) / gate;
}
// Every second belt is half a bay out of phase. Intersect the two families
// of triangle planes so pressure follows the actual facets, including the crown.
inline constexpr float secant = 1.01246513F;
inline float ceiling(Vec3 p) {
    const float even = radial(p);
    const float odd =
        radial({p.x * .98768834F + p.z * .15643447F, 0, p.z * .98768834F - p.x * .15643447F});
    float h = ribs.back().y;
    for (size_t i = 1; i < ribs.size(); ++i) {
        const auto a = ribs[i - 1], b = ribs[i];
        const float u = i % 2 ? even : odd, v = i % 2 ? odd : even;
        h = std::min(h, a.y + (b.y - a.y) * (a.scale - u) / (a.scale - b.scale * secant));
        if (b.scale > 0)
            h = std::min(h, b.y - (b.y - a.y) * (v - b.scale) / (a.scale * secant - b.scale));
    }
    return h;
}
inline bool garden(Vec3 p) {
    const float r = radial(p);
    return r < 1 && p.y >= -.05F && p.y < ceiling(p);
}
inline constexpr float terminal_rib(int index) {
    return 21.F - .25F * float(index) * float(index);
}
inline float gravity(Vec3 feet) {
    const auto p = feet + Vec3{0, .3F, 0};
    if (garden(p) || tunnel(feet))
        return 1;
    for (auto b : buildings) {
        // The solar field is outdoors. Only the relay room is pressurized.
        if (b.use == Use::power)
            b = {Use::power, b.x - 19, b.z + 16, 18, 12, 6, b.base};
        const float u = std::abs(p.x - b.x), v = std::abs(p.z - b.z);
        if (u >= b.w / 2 || v >= b.d / 2 || p.y < b.base)
            continue;
        // Pressure stops at the sloping roof, including the lower wings.
        if (b.use == Use::pumps)
            b.h = std::lerp(20.F, 16.5F, std::clamp((u - 5) / 6, 0.F, 1.F));
        if (b.use == Use::garage)
            b.h += std::fmod(p.x - b.x + 27, 18.F) / 3;
        if (b.use == Use::terminal) {
            float bay = v / 7.5F;
            int i = int(bay);
            b.h = std::lerp(terminal_rib(i), terminal_rib(i + 1), bay - float(i));
        }
        if (p.y < b.base + b.h)
            return 1;
    }
    return .8F;
}
// The curtain has no physical surface for actors, grapples or cameras.
inline float curtain(Vec3 a, Vec3 b, float pad = 0) {
    if (a.x == b.x)
        return 2;
    float first = 2;
    for (float x : {-gate, gate}) {
        if ((a.x < x && b.x < x) || (a.x > x && b.x > x))
            continue;
        const float t = (x - a.x) / (b.x - a.x);
        const auto p = a + (b - a) * t;
        if (t >= 0 && t <= 1 && p.y >= -pad && p.y <= lintel + pad && std::abs(p.z) <= half + pad)
            first = std::min(first, t);
    }
    return first;
}
} // namespace bittitan::eden
