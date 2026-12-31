#pragma once
#include "birch/math.hpp"

#include <array>

namespace bittitan::breakers {
using birch::Vec3;

// Survey coordinates on the 360 x 360 overhead. Looking north (-Z), screen
// right is -X. Use the same scale for both axes and keep elevations in metres.
inline constexpr float metresPerPixel = .5F;
constexpr Vec3 at(float u, float v, float y = 0.F) {
    return {(180.F - u) * metresPerPixel, y, (v - 180.F) * metresPerPixel};
}

inline constexpr float halfWidth = 62.5F, halfLength = 71.F;
inline constexpr std::array perimeter{
    at(127, 39), at(146, 39), at(155, 46), at(153, 86), at(165, 105), at(179, 113),
    at(189, 124), at(227, 135), at(241, 149), at(242, 147), at(258, 147), at(259, 169),
    at(256, 170), at(256, 189), at(280, 190), at(280, 201), at(305, 202), at(304, 275),
    at(280, 276), at(277, 262), at(277, 276), at(256, 278), at(254, 281), at(246, 281),
    at(246, 278), at(236, 276), at(227, 276), at(220, 277), at(219, 282), at(213, 282),
    at(210, 277), at(200, 277), at(196, 315), at(191, 321), at(179, 322), at(103, 294),
    at(102, 290), at(104, 287), at(98, 280), at(99, 263), at(79, 252), at(66, 251),
    at(66, 234), at(57, 234), at(56, 167), at(67, 166), at(68, 76), at(111, 76),
    at(112, 85), at(125, 85), at(124, 45),
};

// Ground movement, airborne traversal and Titan placement all use the same
// concave boundary as the retaining wall. A positive margin reserves hull space.
inline bool inside(Vec3 p, float margin = 0.F) {
    bool in = false;
    bool near = false;
    Vec3 a = perimeter.back();
    p.y = 0;
    for (const Vec3 b : perimeter) {
        if ((a.z > p.z) != (b.z > p.z) &&
            p.x < a.x + (p.z - a.z) * (b.x - a.x) / (b.z - a.z))
            in = !in;
        if (margin != 0.F) {
            const auto axis = b - a;
            const float t = std::clamp(dot(p - a, axis) / lengthSquared(axis), 0.F, 1.F);
            if (lengthSquared(p - (a + axis * t)) < margin * margin)
                near = true;
        }
        a = b;
    }
    return near ? margin < 0 : in;
}

// Heights in metres, authored as graded approaches between level pads. Work
// in survey space so the breaks in grade line up with the entrances.
constexpr float elevation(float u, float v) {
    const auto grade = [](float a, float b, float p) {
        // Ease the first and last tenth of a ramp without a steep midsection.
        const float t = std::clamp((p - a) / (b - a), 0.F, 1.F);
        if (t < .1F)
            return 5.F * t * t / .9F;
        if (t > .9F)
            return 1.F - 5.F * (1.F - t) * (1.F - t) / .9F;
        return (t - .05F) / .9F;
    };
    const float north = 4.45F * (1.F - grade(106, 130, v)) +
                        1.45F * (1.F - grade(64, 85, v)) * grade(112, 130, u);
    // The office road peels downhill before the upper house terrace ends.
    const float west = grade(130, 152, v) * (1.F - grade(100, 116, u));
    const float terrace = 2.1F * (1.F - std::max(west, grade(174, 186, v)));
    const float bend = 1.65F * grade(176, 202, u) * (1.F - grade(216, 241, u)) *
                       (1.F - grade(145, 166, v));
    const float south = 3.65F * grade(244, 268, v);
    const float gully = 1.25F * grade(111, 126, u) * (1.F - grade(126, 141, u)) *
                        grade(186, 202, v) * (1.F - grade(213, 231, v));
    // The firing line sits below the loading bay approach. Two grades meet
    // at B, one down the outside bend and one around the south rock.
    const float east = grade(181, 225, u) * grade(170, 201, v);
    return std::lerp(north + terrace + bend + south - gully, -3.4F, east);
}

constexpr float vertex_height(float x, float z) {
    return elevation(180.F - x / metresPerPixel, 180.F + z / metresPerPixel);
}

// The yard mesh splits each metre square along its NW-SE world diagonal.
// Interpolate that actual triangle, including on the rounded grade changes.
inline float ground(float x, float z) {
    const float x0 = std::floor(x), z0 = std::floor(z);
    const float dx = x - x0, dz = z - z0;
    const float a = vertex_height(x0, z0), b = vertex_height(x0 + 1, z0 + 1);
    if (dx > dz)
        return a * (1.F - dx) + b * dz + vertex_height(x0 + 1, z0) * (dx - dz);
    return a * (1.F - dz) + b * dx + vertex_height(x0, z0 + 1) * (dz - dx);
}

inline Vec3 on_ground(float u, float v, float lift = 0.F) {
    auto p = at(u, v);
    p.y = ground(p.x, p.z) + lift;
    return p;
}

constexpr Vec3 pad(float u, float v) {
    return at(u, v, elevation(u, v));
}
inline constexpr std::array sites{pad(78, 209), pad(283, 250), pad(147, 200)};

inline Vec3 spawn(int team, int slot) {
    if (team == 0)
        return on_ground(140.F + 8.F * float(slot), 271.F + 3.F * float(slot), .12F);
    return on_ground(132.F + 8.F * float(slot % 3), 54.F + 10.F * float(slot / 3), .12F);
}
} // namespace bittitan::breakers
