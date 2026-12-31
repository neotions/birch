#pragma once
#include "arena.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <span>
#include <stdexcept>
#include <string_view>
#include <utility>
#include <vector>

namespace bittitan::map_geometry {
using birch::Color;
using birch::Vec3;
inline constexpr Color coal{.095F, .125F, .165F}, iron{.19F, .255F, .31F}, stone{.51F, .535F, .54F},
    chalk{.85F, .84F, .76F}, foam{.85F, .95F, .94F}, amber{1.F, .63F, .12F},
    vermilion{.88F, .235F, .125F}, mint{.12F, .81F, .80F}, pine{.13F, .34F, .27F},
    glass{.10F, .235F, .325F}, asphalt{.205F, .238F, .27F};
inline constexpr Color porcelain{.81F, .87F, .86F}, solar{.095F, .205F, .32F}, ice{.35F, .89F, .98F};
inline constexpr Vec3 up{0, 1, 0}, east{1, 0, 0}, north{0, 0, 1};
inline Color tint(Color c, float f) {
    return {std::min(1.F, c.r * f), std::min(1.F, c.g * f), std::min(1.F, c.b * f)};
}
inline Color mix(Color a, Color b, float t) {
    return {std::lerp(a.r, b.r, t), std::lerp(a.g, b.g, t), std::lerp(a.b, b.b, t)};
}
inline unsigned hash(unsigned n) {
    n ^= n >> 16;
    n *= 0x7feb352du;
    n ^= n >> 15;
    n *= 0x846ca68bu;
    return n ^ (n >> 16);
}

// Each block is an independent visual range and a single static collision mesh.
// Trim, paint and glazing never add physics bodies. All playable surfaces, including
// raised infrastructure, come from the same footprints on both host and client.
struct Block {
    birch::DrawList *draw;
    std::vector<Arena::Lamp> *lights{};
    birch::SectionMesh shape{};
    using Kind = Arena::Lamp::Kind;
    bool downtown{};
    float floorY{};
    void glow(Vec3 p, Vec3 normal, float w, float h, Color c, Kind kind = Kind::panel) {
        if (lights)
            lights->push_back({p, normal, c, w, h, 0, kind});
    }
    void bulb(Vec3 p, Color c, float size, float radius = 0, Kind kind = Kind::bulb) {
        if (lights)
            lights->push_back({p, {}, c, size, size, radius, kind});
    }
    // Offices share a floor's light temperature. Groups of adjacent bays stay
    // occupied together, with a few individual desk lights on quieter floors.
    void window(Vec3 p, Vec3 normal, float w, float h, unsigned floor, unsigned bay) {
        if (!lights)
            return;
        const unsigned row = hash(floor), room = hash(floor + bay * 17);
        const bool busy = row % 5 < 2;
        const bool suite = hash(floor + (bay / 3) * 73) % 10 < (busy ? 8U : 2U);
        if (room % 10 >= (downtown ? (suite ? 10U : 4U) : (suite ? 8U : 1U)))
            return;
        constexpr std::array palette{Color{1, .59F, .24F}, Color{1, .76F, .43F},
                                     Color{1, .87F, .65F}, Color{.42F, .78F, 1},
                                     Color{.69F, .88F, 1}};
        const auto c = palette[((room % 7 == 0 ? room : row) >> 8) % palette.size()];
        glow(p, normal, w, h, tint(c, .67F + .037F * float((room >> 16) % 10)), Kind::window);
    }
    void quad(Vec3 a, Vec3 b, Vec3 c, Vec3 d, Color low, Color high, bool solid = false,
              bool visible = true) {
        if (solid) {
            const auto i = static_cast<unsigned>(shape.collisionVertices.size());
            shape.collisionVertices.insert(shape.collisionVertices.end(), {a, b, c, d});
            shape.collisionIndices.insert(shape.collisionIndices.end(),
                                          {i, i + 1, i + 2, i, i + 2, i + 3});
        }
        if (!draw || !visible)
            return;
        const auto n = normalized(cross(b - a, c - a));
        draw->vertices.insert(
            draw->vertices.end(),
            {{a, n, low}, {b, n, low}, {c, n, high}, {a, n, low}, {c, n, high}, {d, n, high}});
    }
    void plane(float x, float y, float z, float w, float d, Color color, bool solid = false) {
        const Vec3 p{x - w * .5F, y, z + d * .5F};
        quad(p, p + east * w, p + east * w - north * d, p - north * d, color, color, solid);
    }
    // Positive horizontal coordinates advance to the right as viewed from the street.
    void panel(Vec3 p, Vec3 normal, float w, float h, Color base, Color top) {
        if (!draw)
            return;
        auto tangent = cross(normal, up) * (w * .5F);
        quad(p + tangent, p - tangent, p - tangent + up * h, p + tangent + up * h, base, top);
    }
    void box(float x, float y, float z, float w, float h, float d, Color color,
             bool solid = false) {
        if (!draw && !solid)
            return;
        const float a = x - .5F * w, b = x + .5F * w, l = z - .5F * d, r = z + .5F * d, t = y + h;
        const Color foot = tint(color, h > 3 ? .78F : .94F);
        quad({a, y, r}, {b, y, r}, {b, t, r}, {a, t, r}, foot, color, solid);
        quad({b, y, l}, {a, y, l}, {a, t, l}, {b, t, l}, foot, color, solid);
        quad({b, y, r}, {b, y, l}, {b, t, l}, {b, t, r}, foot, color, solid);
        quad({a, y, l}, {a, y, r}, {a, t, r}, {a, t, l}, foot, color, solid);
        plane(x, t, z, w, d, tint(color, 1.06F), solid);
        const bool underside = y > floorY + .12F;
        if (underside || solid)
            quad({a, y, l}, {b, y, l}, {b, y, r}, {a, y, r}, foot, foot, solid, underside);
    }
    // Collision-only volumes. Facade boards stand proud of the structural wall, so
    // pilots run and hook on an invisible face at the outer edge of the boards.
    void hull(float x, float y, float z, float w, float h, float d) {
        auto *const visual = draw;
        draw = nullptr;
        box(x, y, z, w, h, d, {}, true);
        draw = visual;
    }
    void hull_drum(Vec3 base, float radius, float height, int sides) {
        auto *const visual = draw;
        draw = nullptr;
        drum(base, radius, height, {}, true, sides);
        draw = visual;
    }
    void bar(Vec3 a, Vec3 b, float width, Color color, bool solid = false) {
        if (!draw && !solid)
            return;
        const auto axis = normalized(b - a);
        const auto u = normalized(cross(axis, std::abs(axis.y) > .95F ? east : up)) * (width * .5F);
        const auto v = cross(axis, u);
        const std::array ring{u + v, v - u, -u - v, u - v};
        for (int i = 0; i < 4; ++i) {
            auto p = ring[i], q = ring[(i + 1) % 4];
            quad(a + p, a + q, b + q, b + p, color, color, solid);
        }
    }
    void drum(Vec3 base, float radius, float height, Color color, bool solid = false,
              int sides = 12) {
        if (!draw && !solid)
            return;
        auto last = base + east * radius;
        for (int i = 1; i <= sides; ++i) {
            const float a = float(i) * 2.F * std::numbers::pi_v<float> / float(sides);
            const Vec3 next = base + Vec3{radius * std::cos(a), 0, radius * std::sin(a)};
            const auto lift = up * height;
            quad(next, last, last + lift, next + lift, tint(color, .8F), color, solid);
            if (solid) {
                const auto k = static_cast<unsigned>(shape.collisionVertices.size());
                shape.collisionVertices.insert(shape.collisionVertices.end(),
                                               {base + lift, next + lift, last + lift});
                shape.collisionIndices.insert(shape.collisionIndices.end(), {k, k + 1, k + 2});
            }
            if (draw)
                for (auto p : {base, next, last})
                    draw->vertices.push_back({p + lift, up, color});
            last = next;
        }
    }
};

void lettering(Block &b, Vec3 center, Vec3 normal, std::string_view word, float unit, Color color);
void finish(Block &b, Arena &arena, std::vector<Arena::Section> &sections, size_t begin, int ix,
            int iz);
void ramp_z(Block &b, float x0, float x1, float z0, float z1, float yNorth, float ySouth,
            float floorY, Color c, bool stairs = false);
void ramp_x(Block &b, float x0, float x1, float z0, float z1, float yWest, float yEast,
            float floorY, Color c);
void wallrun_strip(Block &b, Vec3 center, Vec3 normal, float span, Color accent);
} // namespace bittitan::map_geometry
