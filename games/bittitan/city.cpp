#include "assault.hpp"
#include "arena.hpp"
#include "surface_mesh.hpp"
#include "first_light_orbit.hpp"
#include "first_light_delivery.hpp"
#include "eden.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <span>
#include <stdexcept>
#include <utility>

namespace bittitan {
namespace {
using birch::Color;
using birch::Vec3;
constexpr float block = Arena::spacing, half = block * .5F;
constexpr float artExtent = city_layout::extent / city_layout::scale;
constexpr float quay = -3.F * block - 16.F;
constexpr Color coal{.095F, .125F, .165F}, iron{.19F, .255F, .31F}, stone{.51F, .535F, .54F},
    chalk{.85F, .84F, .76F}, foam{.85F, .95F, .94F}, amber{1.F, .63F, .12F},
    vermilion{.88F, .235F, .125F}, mint{.12F, .81F, .80F}, pine{.13F, .34F, .27F},
    glass{.10F, .235F, .325F}, asphalt{.205F, .238F, .27F};
constexpr Color porcelain{.81F, .87F, .86F}, solar{.095F, .205F, .32F}, ice{.35F, .89F, .98F};
constexpr Vec3 up{0, 1, 0}, east{1, 0, 0}, north{0, 0, 1};
Color tint(Color c, float f) {
    return {std::min(1.F, c.r * f), std::min(1.F, c.g * f), std::min(1.F, c.b * f)};
}
Color mix(Color a, Color b, float t) {
    return {std::lerp(a.r, b.r, t), std::lerp(a.g, b.g, t), std::lerp(a.b, b.b, t)};
}
unsigned hash(unsigned n) {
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
        glow(p, normal, w, h, tint(c, .67F + .037F * ((room >> 16) % 10)), Kind::window);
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
            const float a = i * 2.F * std::numbers::pi_v<float> / sides;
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

// Five-stroke station lettering built into the street signs and rooftop beacons.
void lettering(Block &b, Vec3 center, Vec3 normal, std::string_view word, float unit, Color color) {
    if (!b.draw)
        return;
    // Raise large lettering off the backing so distant strokes survive depth rounding.
    center += normal * (unit * .34F);
    const auto along = cross(normal, up);
    auto row = [&](char c) -> std::array<int, 5> {
        switch (c) {
        case 'A':
            return {2, 5, 7, 5, 5};
        case 'B':
            return {6, 5, 6, 5, 6};
        case 'C':
            return {7, 4, 4, 4, 7};
        case 'D':
            return {6, 5, 5, 5, 6};
        case 'E':
            return {7, 4, 6, 4, 7};
        case 'F':
            return {7, 4, 6, 4, 4};
        case 'G':
            return {7, 4, 5, 5, 7};
        case 'H':
            return {5, 5, 7, 5, 5};
        case 'I':
            return {7, 2, 2, 2, 7};
        case 'K':
            return {5, 5, 6, 5, 5};
        case 'L':
            return {4, 4, 4, 4, 7};
        case 'M':
            return {5, 7, 7, 5, 5};
        case 'N':
            return {5, 7, 7, 5, 5};
        case 'O':
            return {7, 5, 5, 5, 7};
        case 'P':
            return {7, 5, 7, 4, 4};
        case 'R':
            return {6, 5, 6, 5, 5};
        case 'S':
            return {7, 4, 7, 1, 7};
        case 'T':
            return {7, 2, 2, 2, 2};
        case 'U':
            return {5, 5, 5, 5, 7};
        case 'V':
            return {5, 5, 5, 5, 2};
        case 'Y':
            return {5, 5, 2, 2, 2};
        case '0':
            return {7, 5, 5, 5, 7};
        case '1':
            return {2, 6, 2, 2, 7};
        case '2':
            return {7, 1, 7, 4, 7};
        default:
            return {};
        }
    };
    float x = 1.F - 2.F * word.size();
    for (char c : word) {
        auto bits = row(c);
        for (int y = 0; y < 5; ++y)
            for (int i = 0; i < 3; ++i)
                if (bits[y] & (4 >> i)) {
                    auto p = center + along * ((x + i) * unit) + up * ((4 - y) * unit);
                    b.panel(p, normal, unit * .95F, unit * .95F, color, color);
                    if (unit > .2F)
                        b.glow(p + up * (unit * .475F) + normal * .06F, normal, unit * .95F,
                               unit * .95F, color);
                }
        x += 4;
    }
}

void tree(Block &b, float x, float z, float h, unsigned seed, float y = 0) {
    b.box(x, y, z, .44F, h * .72F, .44F, {.30F, .21F, .165F}, true);
    if (!b.draw)
        return;
    const Color leaf =
        seed % 8 == 0 ? Color{.91F, .48F, .13F} : mix(pine, {.49F, .67F, .29F}, (seed % 11) * .07F);
    for (int i = 0; i < 4; ++i) {
        const float radius = h * (i == 3 ? .21F : .18F), a = i * 2.094F + seed % 36;
        const Vec3 center{x + (i == 3 ? 0 : radius * .78F * std::cos(a)),
                          y + h * (i == 3 ? .92F : .735F),
                          z + (i == 3 ? 0 : radius * .78F * std::sin(a))};
        for (int j = 0; j < 6; ++j) {
            auto edge = [&](int n) {
                const float f = a + n * 1.04719755F;
                return center + Vec3{std::cos(f), 0, std::sin(f)} * radius;
            };
            const auto p = edge(j), q = edge(j + 1);
            for (const float sign : {1.F, -1.F}) {
                const auto top = center + up * (radius * sign * 1.12F);
                const auto l = sign > 0 ? q : p, r = sign > 0 ? p : q;
                auto n = normalized(cross(r - l, top - l));
                for (auto v : {l, r, top})
                    b.draw->vertices.push_back({v, n, tint(leaf, sign > 0 ? 1.16F : .82F)});
            }
        }
    }
}

void vehicle(Block &b, float x, float z, unsigned seed, bool alongX = false) {
    constexpr std::array colors{chalk, iron, vermilion, amber, glass, mint};
    const auto paint = colors[seed % colors.size()];
    auto part = [&](float a, float y, float f, float w, float h, float d, Color c,
                    bool solid = false) {
        if (alongX)
            b.box(x + f, y, z + a, d, h, w, c, solid);
        else
            b.box(x + a, y, z + f, w, h, d, c, solid);
    };
    part(0, .16F, 0, 2.15F, .87F, 4.85F, paint, true);
    part(0, 1, .16F, 1.88F, .65F, 2.9F, glass, true);
    part(0, 1.65F, .16F, 1.94F, .1F, 2.96F, paint);
    for (float s : {-1.F, 1.F}) {
        for (float t : {-1.F, 1.F})
            part(s * .99F, 0, t * 1.45F, .32F, .66F, .77F, coal);
        part(s * .74F, .66F, -2.43F, .52F, .16F, .08F, foam);
        part(s * .74F, .66F, 2.43F, .52F, .21F, .08F, vermilion);
    }
}

// Storefronts have real recessed entrances below a continuous upper floor.
// The local facade frame lets the same kit turn both ways around a corner.
struct Facade {
    Block &b;
    Vec3 base, normal;
    float width;
    Vec3 at(float x, float y, float depth) const {
        return base + cross(normal, up) * x + up * y + normal * depth;
    }
    void pane(float x, float y, float w, float h, float depth, Color c, Color top) const {
        b.panel(at(x, y, depth), normal, w, h, c, top);
    }
    void solid(float x, float y, float w, float h, float depth, float thick, Color c,
               bool physical = false) const {
        const auto p = at(x, y, depth);
        b.box(p.x, p.y, p.z, normal.x ? thick : w, h, normal.x ? w : thick, c, physical);
    }
    // Raised trim on axis-aligned walls. The back is buried in the existing wall.
    void relief(float x, float y, float w, float h, float projection, Color color) const {
        solid(x, y, w, h, projection * .5F, projection, color);
    }
    void shop(unsigned seed, Color accent, bool station) const {
        const int bays = static_cast<int>(width / 6);
        const float stride = (width - 1.F) / bays;
        for (int i = 0; i < bays; ++i) {
            const float x = (i - (bays - 1) * .5F) * stride;
            pane(x, .32F, stride - .34F, 3.75F, .045F, coal, glass);
            for (int s : {-1, 1}) {
                pane(x + s * stride * .23F, .6F, stride * .43F, 3.28F, .083F, tint(glass, .82F),
                     seed % 2 ? Color{.45F, .65F, .73F} : Color{.88F, .64F, .35F});
                pane(x + s * stride * .23F, 2.98F, stride * .43F, .12F, .095F, iron, iron);
            }
            if ((i + seed) % 3 == 0) {
                solid(x, 3.75F, stride - .1F, .27F, .85F, 1.78F, accent, true);
                solid(x, 3.42F, stride - .1F, .38F, 1.69F, .12F, accent);
            }
        }
        solid(0, 4.34F, width, .92F, .12F, .32F, coal);
        pane(0, 4.41F, width, .14F, .31F, accent, accent);
        b.glow(at(0, 4.47F, .41F), normal, width - .15F, .16F, accent);
        for (int i = 0; i < bays; ++i) {
            const float x = (i - (bays - 1) * .5F) * stride;
            if ((seed + i) % 3 == 0)
                continue;
            for (float s : {-1.F, 1.F})
                b.glow(at(x + s * stride * .23F, 2.01F, .15F), normal, stride * .40F, 2.08F,
                       seed % 2 ? Color{.38F, .73F, 1.F} : Color{1.F, .61F, .29F},
                       Block::Kind::window);
        }
        const auto text =
            std::array{"PORT", "BOLT", "CAFE", "BANK", "TIDE", "CITY", "LIFT", "DOCK"};
        lettering(b, at(0, 4.61F, .32F), normal, station ? "METRO" : text[seed % text.size()],
                  .115F, foam);
    }
    // Tie floors together with asymmetric, stepped shells. The openings alternate
    // ends between floors so the white ribs wrap from one bay into the next.
    void shell(float y, float h, float side, Color accent) const {
        const float edge = width * .5F;
        const float step = h * .09F;
        const float spine = width * .13F;
        const float x = side * (edge - spine * .5F);
        relief(x, y, spine, h, .58F, porcelain);
        relief(x, y + .09F * h, spine * .52F, .82F * h, .64F, coal);
        relief(x, y + .14F * h, spine * .22F, .72F * h, .67F, accent);
        b.glow(at(x, y + .5F * h, .7F), normal, spine * .2F, .71F * h, accent);
        for (int i = 0; i < 4; ++i) {
            const float atX = side * (edge - spine - (i + .5F) * step);
            const float rise = step * (4 - i);
            relief(atX, y, step, rise, .58F, porcelain);
            relief(atX, y + h - rise, step, rise, .58F, porcelain);
        }
        const float run = width - spine - 4 * step;
        const float mid = -side * (width - run) * .5F;
        relief(mid, y, run, step, .58F, porcelain);
        relief(mid, y + h - step, run, step, .58F, porcelain);
        relief(mid, y + h - step * .59F, run, step * .33F, .65F, solar);
        relief(-side * (edge - run * .19F), y + h - step * .59F, run * .38F, step * .33F, .69F,
               accent);
    }
    void grid(unsigned seed, int floors, float y, Color frame, Color accent, bool tower) const {
        if (!b.draw)
            return;
        const int bays = std::max(3, int(width / (tower ? 3.85F : 4.7F)));
        const float step = (width - 1.25F) / bays;
        const Color sky = mix({.25F, .46F, .56F}, {.62F, .8F, .85F}, (seed % 7) / 7.F);
        const float height = floors * 3.6F;
        if (tower) {
            pane(0, y + .18F, width - 1.1F, height - .36F, .04F, tint(glass, .90F), sky);
            for (int i = 1; i < bays; ++i)
                pane((i - bays * .5F) * step, y + .18F, .18F, height - .36F, .105F, iron, frame);
        }
        for (int f = 0; f < floors; ++f) {
            const float v = y + f * 3.6F;
            if (tower)
                pane(0, v + .12F, width - .85F, f % 5 == 0 ? .62F : .32F, .135F, iron, frame);
            for (int k = 0; k < bays; ++k) {
                const auto n = hash(seed + f * 251 + k * 17);
                const float x = (k - (bays - 1) * .5F) * step;
                b.window(at(x, v + 1.98F, .19F), normal, step * (tower ? .84F : .55F),
                         tower ? 2.35F : 2.12F, seed + f * 251, k);
                if (tower && n % 5 > 1)
                    continue;
                const bool lit = n % 13 == 0;
                const auto c = lit ? Color{1, .76F, .4F}
                                   : mix(glass, sky, (.18F + .42F * f / floors) + .028F * (n % 11));
                if (tower) {
                    pane(x, v + .76F, step - .26F, 2.61F, .084F, tint(c, .75F), c);
                } else {
                    pane(x, v + .52F, step * .73F, 2.7F, .05F, coal, iron);
                    pane(x, v + .67F, step * .61F, 2.37F, .086F, tint(c, .74F), c);
                    if (n % 3 == 0)
                        pane(x, v + .67F, .13F, 2.37F, .125F, iron, frame);
                }
            }
            if (!tower && (f % 3 == 2 || f == floors - 1))
                solid(0, v + 3.3F, width, .25F, .16F, .48F, frame);
        }
        if (tower && width >= 22.F && !b.downtown) {
            for (int i = 0; i + 2 < floors; i += 4)
                shell(y + i * 3.6F, std::min(4, floors - i) * 3.6F, (i / 4 + seed) % 2 ? 1.F : -1.F,
                      accent);
            return;
        }
        for (int s : {-1, 1}) {
            if (tower)
                solid(s * (width * .5F - 1.F), y, 1.12F, height + .8F, .28F, .72F, frame);
            if (tower && seed % 3 == 0) {
                pane(s * (width * .5F - 1.F), y + .6F, .37F, height - .8F, .69F, accent, foam);
                b.glow(at(s * (width * .5F - 1.F), y + height * .5F, .74F), normal, .37F,
                       height - 1.2F, accent);
            }
        }
    }
};

// A ceramic frame with stepped corners around a deep blue transit gallery.
// The sunrise and the staggered skyline are separate courses of raised blocks.
void transit_gallery(const Facade &f, float base, float height, bool sunrise) {
    if (!f.b.draw)
        return;
    const float unit = height / 16.F;
    const float w = f.width - 1.6F;
    const float direction = sunrise ? -1.F : 1.F;
    const Color light = sunrise ? amber : ice;
    const float cx = direction * w * .18F;
    f.relief(0, base, w, height, .52F, coal);
    f.pane(0, base + unit, w - unit, height - 2 * unit, .54F,
           sunrise ? Color{.61F, .18F, .27F} : Color{.09F, .52F, .62F}, {.08F, .12F, .31F});
    auto lit = [&](float x, float y, float width, float h, float depth, Color c) {
        f.relief(x, y, width, h, depth, c);
        f.b.glow(f.at(x, y + h * .5F, depth + .02F), f.normal, width, h, c);
    };
    constexpr std::array widths{5, 7, 9, 11, 11, 11, 11, 11, 9, 7, 5};
    for (int i = 0; i < int(widths.size()); ++i) {
        const auto c = sunrise ? mix(vermilion, {1.F, .94F, .47F}, i * .1F)
                               : mix({.09F, .47F, .98F}, foam, i * .1F);
        lit(cx, base + (i + 2.5F) * unit, unit * widths[i], unit * (i < 5 ? .72F : 1.F), .60F, c);
    }
    for (int i = 0; i < 13; ++i) {
        const float x = (i - 6) * w / 13.F;
        const float h = unit * (2.F + (i * 7 % 5));
        f.relief(x, base + unit, w / 13.F, h, .67F, i % 2 ? solar : iron);
        f.relief(x, base + unit, w / 17.F, h * .67F, .71F, coal);
    }
    for (int i = 0; i < 3; ++i) {
        const float width = w * (.29F - i * .055F);
        lit(-direction * w * .22F, base + (8.F + 1.6F * i) * unit, width, .52F * unit, .63F,
            i == 2 ? foam : light);
    }
    for (float s : {-1.F, 1.F}) {
        f.relief(s * (w - unit) * .5F, base, unit, height, .76F, porcelain);
        for (int i = 0; i < 3; ++i) {
            const float x = s * (w * .5F - unit * (1.5F + i));
            const float h = (4 - i) * unit;
            f.relief(x, base, unit, h, .76F, porcelain);
            f.relief(x, base + height - h, unit, h, .76F, porcelain);
        }
        f.relief(0, base + (s > 0 ? height - unit : 0), w - 8.F * unit, unit, .76F, porcelain);
    }
}

// Round offices share the arcaded base. Recessed equipment floors create
// solid landing rings for grapples at regular intervals up the building.
void rotunda(Block &b, Vec3 foot, float radius, int floors, Color accent, unsigned seed) {
    constexpr int sides = 20;
    const float h = floors * 3.6F;
    b.drum(foot, radius, h, {.19F, .42F, .52F}, true, sides);
    for (int i = 0; i < floors; ++i) {
        const bool landing = i && i % 6 == 0;
        auto p = foot + up * (i * 3.6F);
        b.drum(p, radius + (landing ? 2.4F : .2F), landing ? 1.18F : .33F, landing ? chalk : iron,
               landing, sides);
        if (landing)
            b.drum(p + up * .33F, radius + 2.45F, .37F, accent, false, sides);
    }
    for (int n = 0; n < sides; ++n) {
        const float a = 2.F * std::numbers::pi_v<float> * n / sides;
        auto rib = foot + Vec3{std::cos(a), 0, std::sin(a)} * radius;
        b.bar(rib, rib + up * h, n % 5 == 0 ? .92F : .31F, n % 5 == 0 ? foam : stone);
        if (b.draw) {
            constexpr float halfArc = std::numbers::pi_v<float> / sides;
            const Vec3 face{std::cos(a + halfArc), 0, std::sin(a + halfArc)};
            const float width = 2.F * radius * std::sin(halfArc);
            const auto center = foot + face * (radius * std::cos(halfArc) + .09F);
            for (int i = 0; i < floors; ++i) {
                b.window(center + up * (i * 3.6F + 2.F), face, width - .56F, 2.14F, seed + i * 251,
                         n);
                if (i && i % 6 == 0)
                    b.glow(center + face * 2.45F + up * (i * 3.6F + .51F), face, width + .72F, .4F,
                           accent);
            }
        }
    }
    auto top = foot + up * h;
    b.bulb(top + up * 20.65F, vermilion, 1.15F, 0, Block::Kind::beacon);
    b.drum(top, radius + 1, .88F, foam, true, sides);
    b.drum(top + up * .88F, radius * .7F, 4, glass, true, sides);
    b.drum(top + up * 4.88F, radius * .81F, .74F, accent, true, sides);
    b.drum(top + up * 5.62F, 2.4F, 2.8F, iron, true);
    for (int i = 0; i < 4; ++i)
        b.box(top.x, top.y + 8.42F + i * 3.F, top.z, .72F, 3, .72F, i % 2 ? vermilion : chalk,
              true);
}

// Three successively smaller floor plates leave planted roof walks on all sides.
void gardens(Block &b, Vec3 origin, float w, float d, int floors, unsigned seed) {
    for (int tier = 0; tier < 3; ++tier) {
        const int count = floors / (3 - tier);
        floors -= count;
        const float top = origin.y + count * 3.6F;
        b.box(origin.x, origin.y, origin.z, w, top - origin.y, d, iron, true);
        for (auto normal : {east, -east, north, -north}) {
            const float span = normal.x ? d : w, depth = normal.x ? w : d;
            Facade face{b, origin + normal * (depth * .5F), normal, span};
            face.grid(seed + tier, count, 0, chalk, mint, true);
            face.solid(0, count * 3.6F - .24F, span, .27F, .33F, .68F, mint);
            b.glow(face.at(0, count * 3.6F - .12F, .72F), normal, span, .27F, mint);
        }
        b.box(origin.x, top, origin.z, w + 1, .72F, d + 1, chalk, true);
        for (int side : {-1, 1}) {
            const float a = origin.x + side * (w * .5F - 1.4F);
            b.box(a, top + .72F, origin.z, 2.22F, .58F, d - 2, iron, true);
            b.plane(a, top + 1.32F, origin.z, 1.9F, d - 2.3F, pine);
            for (int i = -1; i <= 1; ++i)
                tree(b, a, origin.z + i * d * .3F, 4.35F, seed + i + side, top + 1.3F);
        }
        origin.y = top + .72F;
        w -= 8.F;
        d -= 8.F;
    }
    b.box(origin.x, origin.y, origin.z, w, 3, d, glass, true);
    b.box(origin.x, origin.y + 3, origin.z, w + 1, .64F, d + 1, foam, true);
}

enum class Crown { flat, beacon, round, garden };
void building(Block &b, float x, float z, float w, float d, int floors, unsigned seed,
              Crown style) {
    const bool beacon = style == Crown::beacon;
    constexpr std::array accents{vermilion, amber, mint, Color{.13F, .49F, .8F},
                                 Color{.92F, .38F, .19F}};
    constexpr std::array walls{Color{.71F, .56F, .42F}, Color{.59F, .35F, .28F},
                               Color{.7F, .74F, .72F}, Color{.37F, .46F, .53F},
                               Color{.7F, .65F, .56F}};
    const bool tower = floors >= 11;
    const auto frame = beacon ? foam : walls[seed % walls.size()];
    const Color accent = beacon ? amber : accents[(seed / 11) % accents.size()];
    const float street = 5.6F;
    const float inset = tower ? 3.5F : 1.2F;
    const float W = w - 2 * inset, D = d - 2 * inset;
    // Arcaded bases give pilots a covered passage down each frontage.
    const float cut = tower ? 3.F : .2F;
    b.box(x, 0, z, w - 2 * cut, street, d - 2 * cut, iron, true);
    if (tower)
        for (int sx : {-1, 1})
            for (int sz : {-1, 1})
                b.box(x + sx * (w * .5F - .9F), 0, z + sz * (d * .5F - .9F), 1.5F, street, 1.5F,
                      frame, true);
    b.box(x, street, z, w, .8F, d, frame, true);
    const float base = street + .8F;
    const float roof = base + 3.6F * floors;
    unsigned shopSeed = seed;
    for (auto n : {east, -east, north, -north}) {
        const float a = n.x ? d : w, depth = n.x ? w : d;
        Facade store{b, Vec3{x, 0, z} + n * (depth * .5F - cut), n, a - 2 * cut};
        store.shop(shopSeed++, accent, false);
    }
    if (style == Crown::round)
        return rotunda(b, {x, base, z}, std::min(W, D) * .5F, floors, accent, seed);
    if (style == Crown::garden)
        return gardens(b, {x, base, z}, W, D, floors, seed);
    b.box(x, base, z, W, roof - base, D, tower ? iron : frame, true);
    int side = 0;
    for (auto normal : {east, -east, north, -north}) {
        const float a = normal.x ? d : w, depth = normal.x ? w : d;
        const Vec3 origin{x, 0, z};
        Facade face{b, origin + normal * (depth * .5F - inset), normal, a - 2 * inset};
        face.grid(seed + side * 61, floors, base, frame, accent, tower);
        if (!tower && floors >= 3 && seed % 4 == unsigned(side))
            transit_gallery(face, base + .3F, 9.6F, (seed & 8) != 0);
        if (beacon || (tower && seed % 7 == 1)) {
            const int steps = beacon ? 6 : 3;
            const float step = (roof - base - 6.5F) / steps;
            const float offset = face.width * .46F;
            for (int k = 0; k < steps; ++k) {
                for (float s : {-1.F, 1.F}) {
                    auto start = face.at(s * offset, base + k * step, .73F);
                    auto c = face.at(-s * offset, base + (k + 1) * step, .73F);
                    b.bar(start, c, beacon ? 1.22F : .63F, frame);
                }
                face.solid(0, base + k * step, face.width, .54F, .63F, 1.45F, accent);
                b.glow(face.at(0, base + k * step + .27F, 1.56F), normal, face.width, .46F, accent);
            }
        }
        if (tower && ((side % 2 == 1 && seed % 5 == 0) || beacon)) {
            face.solid(0, roof - 6, face.width * .66F, 4.3F, .55F, .6F, coal);
            lettering(b, face.at(0, roof - 5.51F, .92F), normal,
                      beacon ? "CINDER" : (seed % 2 ? "ORBIT" : "HELIO"), .62F, accent);
        }
        ++side;
    }
    b.box(x, roof, z, W + .6F, .54F, D + .6F, frame, true);
    b.box(x, roof + .54F, z, W - .8F, .23F, D - .8F, iron, true);
    const float deck = roof + .77F;
    b.box(x + W * .18F, deck, z + D * .17F, W * .29F, 3.5F, D * .28F, frame, true);
    b.box(x + W * .18F, deck + 3.5F, z + D * .17F, W * .31F, .29F, D * .30F, coal);
    for (int i = -1; i <= 1; ++i) {
        b.box(x - W * .26F, deck, z + i * 3.15F, 4, 1.54F, 2.65F, stone, true);
        b.box(x - W * .26F, deck + 1.54F, z + i * 3.15F, 3.45F, .1F, 2.14F, coal);
        if (b.draw)
            for (int v = -2; v <= 2; ++v)
                b.plane(x - W * .26F + v * .56F, deck + 1.65F, z + i * 3.15F, .16F, 2, stone);
    }
    if (tower) {
        // A stepped lantern crown and twin masts mark the tallest tower.
        if (beacon || seed % 8 == 0) {
            const float h = beacon ? 25.F : 9.F;
            b.box(x, deck, z, W * .59F, h, D * .55F, glass, true);
            for (int j = 1; j <= 5; ++j)
                b.box(x, deck + h * j / 5.F - .55F, z, W * .62F, .56F, D * .59F,
                      j == 5 ? accent : frame);
            for (int sign : {-1, 1}) {
                const float at = x + W * .18F * sign;
                b.box(at, deck + h, z, 1.1F, h, 1.1F, iron, true);
                b.box(at, deck + 2 * h, z, 1.3F, 1.1F, 1.3F, vermilion);
                b.bulb({at, deck + 2 * h + 1.22F, z}, vermilion, 1.65F, 7.F, Block::Kind::beacon);
            }
        } else if (seed % 3 == 0) {
            b.drum({x, deck, z - D * .22F}, 6, .45F, coal, true);
            b.drum({x, deck + .45F, z - D * .22F}, 5.2F, .06F, amber);
            b.drum({x, deck + .51F, z - D * .22F}, 4.86F, .04F, iron);
            b.plane(x, deck + .57F, z - D * .22F, 4, .56F, foam);
            for (float s : {-1.F, 1.F})
                b.plane(x + s * 1.84F, deck + .57F, z - D * .22F, .58F, 5, foam);
        }
    } else if (seed % 3 == 0) {
        b.drum({x, deck, z - D * .26F}, 3.65F, 6.9F, {.55F, .34F, .22F}, true);
        for (int i : {0, 3, 6})
            b.drum({x, deck + i + .65F, z - D * .26F}, 3.8F, .34F, iron);
    } else {
        for (int i = -1; i <= 1; ++i) {
            b.box(x + W * .15F, deck + .26F, z - D * .26F + i * 2.68F, W * .47F, .27F, 2.4F, glass);
            for (int j = -2; j <= 2; ++j)
                b.plane(x + W * .15F + j * W * .09F, deck + .55F, z - D * .26F + i * 2.68F, .11F,
                        2.4F, stone);
        }
    }
}

void plaza(Block &b, float x, float z, unsigned seed) {
    b.plane(x, .041F, z, 53, 53, {.55F, .62F, .60F});
    for (int i : {-1, 1})
        for (int j : {-1, 1}) {
            const float a = x + 15 * i, c = z + 16 * j;
            b.box(a, 0, c, 18, .64F, 14, chalk, true);
            b.plane(a, .66F, c, 17.4F, 13.4F, pine);
            for (int k = -1; k <= 1; ++k)
                tree(b, a + k * 5, c + 2 * k, 6.F + (hash(seed + 13 * k + j) % 6), seed + k + j);
            b.box(a, .03F, c - 8 * j, 8, .63F, .8F, iron, true);
        }
    b.drum({x, .05F, z}, 7, .75F, chalk, true, 20);
    b.drum({x, .8F, z}, 6.2F, .07F, mint, false, 20);
    for (int i : {-1, 1}) {
        b.bar({x - 3.F, .75F, z + 2.F * i}, {x + 2.F, 13.F, z + 2.F * i}, 1.9F, vermilion, true);
        b.bar({x + 2.F, 13.F, z + 2.F * i}, {x + 5.F, 4.F, z + 2.F * i}, 1.9F, amber, true);
    }
}

constexpr float stadiumX = 2.5F * block, stadiumZ = half;
// The four open gates meet at midfield. Each seating tier has a continuous
// walkable tread. A second route follows the suspended roof around the bowl.
void stadium(Block &b) {
    constexpr float x = stadiumX, z = stadiumZ;
    constexpr Color grass{.18F, .53F, .29F}, home{.045F, .42F, .55F};
    b.plane(x, .055F, z, 103, 122, stone);
    for (int i = -5; i < 5; ++i)
        b.plane(x, .069F, z + (i + .5F) * 7.2F, 60, 7.2F, tint(grass, i % 2 ? .92F : 1.04F));
    b.plane(x, .084F, z, 44, .27F, foam);
    for (int k = 0; k < 36; ++k) {
        auto arc = [&](int n) {
            auto a = n * std::numbers::pi_v<float> / 18;
            return Vec3{x + 7 * std::cos(a), .095F, z + 7 * std::sin(a)};
        };
        b.bar(arc(k), arc(k + 1), .15F, foam);
    }
    for (float side : {-1.F, 1.F}) {
        b.plane(x + side * 22.F, .083F, z, .26F, 62, foam);
        b.plane(x, .083F, z + side * 31.F, 44, .26F, foam);
        b.plane(x, .083F, z + side * 20.F, 26, .26F, foam);
        for (float s : {-1.F, 1.F}) {
            b.plane(x + s * 13.F, .083F, z + side * 25.5F, .26F, 11, foam);
            b.box(x + s * 4.6F, 0, z + side * 31.F, .28F, 3.35F, .28F, foam, true);
            auto at = Vec3{x + side * 40, 0, z + s * 44};
            b.box(at.x, 0, at.z, .87F, 32, .87F, iron, true);
            b.box(at.x, 31, at.z, 9.2F, 4.4F, .86F, coal, true);
            b.glow(at + up * 33.2F - north * (s * .61F), -north * s, 8.4F, 3.74F, foam);
            b.bulb(at - east * (side * 14.F) - north * (s * 16.F) + up * 22, foam, 0, 53);
            for (int j = -3; j <= 3; ++j)
                for (int k = 0; k < 3; ++k)
                    b.box(at.x + j * 1.21F, 31.28F + 1.36F * k, at.z, 1, 1.13F, .96F, foam);
        }
        b.box(x, 3.35F, z + side * 31.F, 9.48F, .32F, .28F, foam, true);
        for (float dir : {-1.F, 1.F})
            b.box(x + dir * 10.4F, 0, z + side * 44.F, .88F, 10, .88F, iron, true);
        b.box(x, 10, z + side * 44.F, 26, 7.5F, 1.45F, coal, true);
        b.box(x, 17.5F, z + side * 44.F, 26, .4F, 1.5F, side > 0 ? amber : mint);
        for (float dir : {-1.F, 1.F}) {
            const float px = x + dir * 55.F, pz = z + side * 32.F;
            b.box(px, 0, pz, 4, .65F, 37, stone, true);
            b.plane(px, .67F, pz, 3.6F, 36.6F, pine);
            for (int k = -2; k <= 2; ++k)
                tree(b, px, pz + k * 7.2F, 7.F, hash(41 + k));
            b.box(px + dir * 2.4F, .04F, pz, .9F, .62F, 8, iron, true);
        }
        for (float s : {-1.F, 1.F})
            lettering(b, {x, 12, z + side * 44.F + s * .76F}, north * s, "TITANS", .82F,
                      side > 0 ? amber : mint);
    }
    auto ring = [](int n, float tier, float y) {
        const float a = n * std::numbers::pi_v<float> / 24;
        return Vec3{stadiumX + (34 + 1.92F * tier) * std::cos(a), y,
                    stadiumZ + (43 + 1.78F * tier) * std::sin(a)};
    };
    for (int i = 0; i < 48; ++i) {
        auto panel = [&](float a, float y, float c, float top, Color color, bool solid = true) {
            b.quad(ring(i, a, y), ring(i + 1, a, y), ring(i + 1, c, top), ring(i, c, top), color,
                   color, solid);
        };
        const auto accent = i < 24 ? home : vermilion;
        if (i % 12 != 0 && i % 12 != 11) {
            for (int row = 0; row < 9; ++row) {
                float y = row * 1.14F;
                panel(float(row), y, float(row), y + 1.14F, iron);
                panel(float(row), y + 1.14F, row + 1.F, y + 1.14F,
                      i % 4 == 0 ? stone
                      : row == 4 ? chalk
                                 : accent);
                if (i % 4)
                    b.bar(ring(i, row + .79F, y + 1.38F), ring(i + 1, row + .79F, y + 1.38F), .53F,
                          row == 4 ? foam : accent);
            }
            panel(9, 10.26F, 9, 0, stone);
            for (int edge : {i, i + 1}) {
                if (edge % 12 != 1 && edge % 12 != 11)
                    continue;
                // Close the side of each stair step beside an entrance.
                for (int j = 0; j < 9; ++j) {
                    auto near = ring(edge, float(j), 0), far = ring(edge, j + 1.F, 0);
                    if (edge % 12 == 1)
                        std::swap(near, far);
                    auto height = up * (1.14F * (j + 1));
                    b.quad(near, far, far + height, near + height, stone, chalk, true);
                }
            }
        }
        if (i % 2) {
            auto p = ring(i, 9.5F, 0);
            b.bar(p, p + up * 19, .95F, iron, true);
            b.bar(p + up * 18.7F, ring(i, 2, 14.3F), .48F, chalk);
        }
        panel(2, 14, 10, 16.5F, foam);
        panel(10, 16.F, 2, 13.5F, iron);
        panel(10, 16.5F, 10, 15.32F, accent);
        panel(2, 13.5F, 2, 14, amber);
    }
}

void road(Block &b, float x, float z, int ix, int iz) {
    // One clear intersection per patrol. A wider central north-south
    // boulevard carries the runway and is uninterrupted all the way north.
    const bool runway = ix == 0 && iz == 0;
    const float lane = ix == 0 ? 15.F : 11.5F;
    if (ix != -3)
        b.plane(x, .009F, z, block, 22, asphalt);
    b.plane(x, .012F, z, 2 * lane, block, asphalt);
    for (int sign : {-1, 1}) {
        for (int side : {-1, 1}) {
            if (ix == -3 && sign < 0)
                continue;
            const float left = x + sign * (lane + half) * .5F,
                        forward = z + side * (half + 11) * .5F;
            b.plane(left, .022F, forward, half - lane, half - 11.F, tint(stone, .87F));
            b.plane(left, .033F, z + side * 11.35F, half - lane, .66F, chalk);
            b.plane(x + sign * (lane + .35F), .034F, forward, .66F, half - 11, stone);
            // Slab joints, curb paint, turn pockets and crossing stripes.
            for (int j = 0; j < 13; ++j) {
                b.plane(x + sign * (lane + 2.7F), .047F, z + side * (11.5F + 5 * j), 4.6F, .08F,
                        iron);
                b.plane(x + sign * (lane + 1.F + 4.56F * j), .047F, z + side * 13.7F, .08F, 4.6F,
                        iron);
            }
            if (!runway)
                for (int j = 0; j < 8; ++j) {
                    b.plane(x + sign * (1.1F + j * (lane - .85F) / 8), .036F, z + side * 14, .65F,
                            3.4F, chalk);
                    b.plane(x + sign * (lane + 3.2F), .036F, z + side * (1.1F + j * 1.225F), 3.6F,
                            .64F, chalk);
                }
            const float a = x + sign * (lane + (runway ? 6.75F : 1.7F)), f = z + side * 13.F;
            b.box(a, .025F, f, .31F, 7.25F, .31F, iron, true);
            b.box(a - sign * 2.2F, 6.95F, f, 4.65F, .24F, .24F, iron);
            b.box(a - sign * 4.23F, 5.62F, f, .74F, 1.85F, .55F, coal);
            for (int j = 0; j < 3; ++j)
                b.box(a - sign * 4.23F, 5.8F + j * .53F, f, .38F, .34F, .58F,
                      j == ((sign == side) ? 0 : 2) ? (j == 0 ? mint : vermilion) : iron);
            b.bulb({a - sign * 4.23F, sign == side ? 5.97F : 7.03F, f - side * .34F},
                   sign == side ? mint : vermilion, .49F, 9.F);
            b.box(a, 4.13F, f, 2.7F, .8F, .38F, glass);
            b.plane(a, 4.96F, f, 2.76F, .44F, sign == 1 ? mint : amber);
            for (int k = 0; k < 2; ++k) {
                const float az = z + side * (29.F + 31 * k);
                b.box(a, 0, az, .24F, 8.85F, .24F, iron, true);
                b.bar({a, 8.6F, az}, {a - sign * 2.9F, 9.4F, az}, .16F, iron);
                b.box(a - sign * 3.35F, 9.15F, az, 1.85F, .24F, .44F, foam);
                b.bulb({a - sign * 3.35F, 9.06F, az},
                       ix == -1 ? Color{.49F, .86F, 1.F} : Color{1, .74F, .39F}, .89F, 18.F,
                       Block::Kind::street);
            }
            if ((ix == 0 || ix == -1) && iz >= -2 && iz <= 1) {
                // District banners and pedestrian information at the street corners.
                const float sx = x + sign * 19.6F, sz = z + side * 16.7F;
                const auto color = ix == -1 ? mint : amber;
                b.box(sx, 0, sz, .56F, 13.4F, .62F, iron, true);
                b.box(sx, 12.97F, sz, 3.48F, .42F, .93F, chalk, true);
                b.box(sx, 4.7F, sz, 3.24F, 8.27F, .77F, glass, true);
                for (float dir : {-1.F, 1.F}) {
                    const auto normal = north * dir;
                    const auto p = Vec3{sx, 4.94F, sz + dir * .41F};
                    lettering(b, p, normal, ix == -1 ? "M" : "C", .52F, color);
                    for (int k = 0; k < 3; ++k) {
                        const auto mid = p + up * (4.F + .96F * k);
                        for (float line : {-1.F, 1.F})
                            b.bar(mid, mid + (east * (line * 1.25F) - up * .74F), .31F,
                                  k ? color : foam);
                    }
                }
                b.box(sx, .1F, sz, 1.83F, 2.89F, 1.13F, coal, true);
                b.box(sx, .83F, sz, 1.59F, 1.86F, 1.18F, color);
                for (int k = 0; k < 4; ++k)
                    b.box(sx, .99F + k * .42F, sz, 1.3F, .13F, 1.22F, glass);
            }
            if (ix >= -2 && iz > -4 && !runway) {
                tree(b, a, z + side * 40.F, 6.2F, hash((ix + 11) * 103 + iz + side * sign));
                b.box(a, 0, z + side * 40.F, 2, .44F, 3, iron, true);
            }
        }
        b.plane(x + sign * (lane - .5F), .026F, z, .19F, block, runway ? amber : chalk);
        if (ix != -3)
            b.plane(x, .021F, z + sign * 10.4F, block, .17F, chalk);
        for (int i = 0; i < 2; ++i) {
            b.plane(x + (i - .5F) * .46F, .022F, z + sign * (half + 17.F) * .5F, .16F, half - 17,
                    amber);
            if (ix != -3 || sign == 1)
                b.plane(x + sign * (half + lane + 6.F) * .5F, .024F, z + (i - .5F) * .46F,
                        half - lane - 6, .16F, amber);
        }
        for (int k = -6; k <= 6; ++k) {
            if (std::abs(k) < 2 || (ix == -3 && k < 0))
                continue;
            b.plane(x + sign * (runway ? 9.F : 5.6F), .026F, z + k * 11.F, runway ? .44F : .18F, 5,
                    chalk);
            b.plane(x + k * 11.F, .026F, z + sign * 5.4F, 4, .16F, chalk);
        }
        if (!runway && ix != -1 && ix != -3) {
            vehicle(b, x + sign * (lane - 2.14F), z + sign * 41.F, hash((ix + 5) * 57 + iz + sign));
            if (iz != 1)
                vehicle(b, x + sign * 52.F, z - sign * 9, hash((ix + 3) * 9 + iz + sign), true);
        }
        if (runway) {
            for (int i = 0; i < 8; ++i) {
                b.plane(x + sign * (1.75F + 1.42F * i), .052F, z + 51.F, .84F, 10.F, foam);
                b.plane(x + sign * (1.75F + 1.42F * i), .052F, z - 66.F, .84F, 8.F, foam);
            }
            for (int i = -7; i < 8; ++i) {
                b.box(x + sign * 13.96F, 0, z + i * 9.4F, .55F, .13F, 1.24F, mint);
                b.bulb({x + sign * 13.96F, .22F, z + i * 9.4F}, mint, .65F, 5);
            }
        }
    }
}

void viaduct(Block &b, float x, float z, bool transverse, bool station, bool train) {
    const float deck = transverse ? 21.F : 13.5F;
    auto part = [&](float a, float y, float f, float w, float h, float d, Color c,
                    bool solid = false) {
        if (transverse)
            b.box(x + f, y, z + a, d, h, w, c, solid);
        else
            b.box(x + a, y, z + f, w, h, d, c, solid);
    };
    part(0, deck - 1.55F, 0, 10, 1.55F, block, stone, true);
    for (float side : {-1.F, 1.F}) {
        part(4.72F * side, deck - .68F, 0, .6F, 1.2F, block, iron, true);
        part(5.06F * side, deck - .37F, 0, .12F, .28F, block, transverse ? amber : mint);
        for (float rail : {-1.F, 1.F})
            part(2.2F * side + .86F * rail, deck, 0, .18F, .23F, block, coal);
    }
    for (int i : {-2, -1, 1, 2}) {
        const float at = i * 32.F;
        part(0, 0, at, 2.24F, deck - 1.55F, 2.65F, stone, true);
        part(0, deck - 2.85F, at, 8.84F, 1.32F, 3.38F, iron, true);
        part(0, 1.6F, at, 2.42F, .52F, 2.84F, amber);
    }
    if (station) {
        for (float side : {-1.F, 1.F}) {
            const float a = 7.6F * side;
            part(a, deck - .78F, 0, 5.48F, 1.43F, 68, stone, true);
            part(a - 2.36F * side, deck + .66F, 0, .45F, .06F, 67.5F, amber);
            part(a, deck + 6.F, 0, 7, .4F, 70.F, foam, true);
            part(a + 3.32F * side, deck + 5.45F, 0, .44F, .68F, 70.F, transverse ? amber : mint);
            for (int i = -3; i <= 3; ++i) {
                part(a + 1.62F * side, deck + .65F, i * 10.F, .4F, 5.4F, .56F, iron, true);
                part(a + 1.58F * side, deck + 5.64F, i * 10.F, 5.15F, .35F, .46F, stone);
            }
            part(12.F * side, 0, 26.F, 5.F, deck + 3.4F, 5.F, glass, true);
            part(12.F * side, deck + 3.4F, 26.F, 5.3F, .8F, 5.3F, amber);
            // Opposite ends of the station serve the two platforms. Keep
            // the space below each ramp open to cross traffic.
            const auto along = transverse ? east : north;
            const auto across = transverse ? north : east;
            const auto origin = Vec3{x, 0, z} + across * a;
            for (int light = -3; light <= 3; ++light)
                b.bulb(origin + along * (10.F * light) + up * (deck + 5.75F),
                       transverse ? amber : mint, .76F, 10);
            b.glow(origin + across * (side * 3.65F) + up * (deck + 5.8F), across * side, 69, .52F,
                   transverse ? amber : mint);
            const auto bottom = origin + along * (side * 73.F) + up * .04F;
            const auto top = origin + along * (side * 34.F) + up * (deck + .65F);
            const auto edge = normalized(cross(top - bottom, up)) * 1.93F;
            b.quad(bottom - edge, bottom + edge, top + edge, top - edge, stone, chalk, true);
            const auto drop = up * .36F;
            b.quad(bottom + edge - drop, bottom - edge - drop, top - edge - drop, top + edge - drop,
                   iron, iron, true);
            for (float s : {-1.F, 1.F}) {
                const auto start = bottom + edge * s, stop = top + edge * s;
                b.bar(start, stop, .38F, iron, true);
                b.bar(start + up, stop + up, .18F, transverse ? amber : mint, true);
                for (int i = 0; i <= 8; ++i) {
                    auto p = start + (stop - start) * (i / 8.F);
                    b.bar(p, p + up, .15F, iron);
                }
            }
            part(a, 0, side * 53.5F, 1.55F, (deck + .65F) * .5F, 1.6F, stone, true);
            part(0, deck + 5.97F, side * 33.F, 16, .4F, 1.1F, iron, true);
            part(0, deck + 4.51F, side * 33.F, 9.7F, 1.55F, .66F, coal, true);
            const auto textAt = Vec3{x, deck + 4.65F, z} + along * (side * 33.37F);
            lettering(b, textAt, along * side, transverse ? "UNION 02" : "METRO 01", .248F,
                      transverse ? amber : mint);
            for (float t : {-1.F, 1.F}) {
                part(a, deck + .65F, -side * 16.F + 2.4F * t, .64F, .53F, .28F, iron, true);
            }
            part(a, deck + 1.18F, -side * 16.F, .84F, .17F, 5.7F, chalk, true);
        }
    }
    if (train)
        for (int i = -2; i <= 2; ++i) {
            const float f = i * 17.8F;
            if (std::abs(i) == 2) {
                float end = f + (i < 0 ? -8.69F : 8.69F);
                part(2.22F, deck + 2.84F, end, 2.6F, .53F, .16F, coal);
                for (float dir : {-1.F, 1.F}) {
                    part(2.22F + dir * 1.27F, deck + .94F, end, .5F, .27F, .16F,
                         i < 0 ? amber : foam);
                    part(2.22F + dir * 1.47F, deck + 1.96F, end, .19F, 1.57F, .17F, iron);
                }
            }
            part(2.22F, deck + .47F, f, 3.6F, 3.25F, 17.25F, foam, true);
            part(2.22F, deck + 1.68F, f, 3.66F, 1.6F, 17.3F, glass);
            for (float s : {-1.F, 1.F})
                for (int window = -4; window < 4; ++window) {
                    const auto dir = (transverse ? north : east) * s;
                    const auto p = Vec3{x, deck + 2.43F, z} +
                                   (transverse ? east : north) * (f + (window + .5F) * 1.84F) +
                                   (transverse ? north : east) * 2.22F;
                    b.glow(p + dir * 1.9F, dir, 1.55F, 1.24F, {1, .83F, .48F});
                }
            part(2.22F, deck + 1.15F, f, 3.68F, .49F, 17.32F, transverse ? amber : vermilion);
            part(2.22F, deck + 3.72F, f, 2.56F, .46F, 11, stone);
            for (int k = -4; k <= 4; ++k)
                part(2.22F, deck + 1.67F, f + k * 1.84F, 3.7F, 1.65F, .15F, foam);
            for (float s : {-1.F, 1.F})
                part(2.22F, deck + .5F, f + s * 5.4F, 3.72F, 2.85F, 1.8F, iron);
        }
}

void skybridge(Block &b, float x, float z, float y, float span) {
    b.box(x, y, z, span, 1.2F, 6.5F, iron, true);
    for (float side : {-1.F, 1.F}) {
        b.box(x, y + 1.2F, z + side * 3.F, span, 1.15F, .42F, stone, true);
        b.box(x, y + .6F, z + side * 3.28F, span, .31F, .14F, mint);
        b.glow({x, y + .75F, z + side * 3.43F}, north * side, span, .34F, mint);
        for (int k = -4; k <= 4; ++k)
            b.box(x + k * span * .108F, y + 1.1F, z + side * 3.F, .27F, 4.43F, .4F, iron, true);
    }
    b.box(x, y + 5.5F, z, span, .47F, 7.F, chalk, true);
}

void crane(Block &b, float x, float z, float side) {
    const Color red{.92F, .29F, .12F};
    for (int s : {-1, 1})
        for (int k : {-1, 1}) {
            const Vec3 foot{x + 7.F * s, 0, z + 6 * k * side};
            b.box(foot.x, 0, foot.z, 3.7F, 2.4F, 5.4F, coal, true);
            b.bar(foot, {x + 4.F * s, 25, z + 2 * k * side}, 2.16F, red, true);
            b.bar({x + 4.F * s, 26, z + 2 * k * side}, {x + 4.F * s, 48, z}, .95F, red, true);
            b.bar({x + 4.F * s, 47, z}, {x + 4.F * s, 27, z + side * (k > 0 ? 37.F : -17.F)}, .28F,
                  iron);
        }
    b.box(x, 24, z + side * 10.F, 10, 2.4F, 60, red, true);
    b.box(x, 26.4F, z + side * 10.F, 9.75F, .48F, 60, amber);
    b.box(x, 47, z, 9, .99F, 1.44F, red, true);
    b.bulb({x, 48.38F, z}, vermilion, 1.42F);
    for (int i = 0; i < 4; ++i)
        b.bulb({x, 23.74F, z + side * (i * 14 - 10)}, amber, 1.08F, 33.F);
    b.box(x, 21, z - 15.F * side, 8, 6, 7, iron, true);
    b.box(x, 20, z + 7 * side, 5, 4, 5, glass, true);
    for (float i : {-1.F, 1.F})
        b.box(x + i * 2.2F, 13, z + side * 29.F, .13F, 11, .13F, coal);
    b.box(x, 12, z + side * 29.F, 6, 1.5F, 3, amber, true);
}

constexpr std::array freight{
    vermilion, iron, amber, mint, Color{.33F, .46F, .58F}, Color{.55F, .2F, .16F}};
void container(Block &b, float x, float y, float z, unsigned seed) {
    const auto c = freight[seed % freight.size()];
    b.box(x, y, z, 11.9F, 2.65F, 2.75F, c, true);
    if (!b.draw)
        return;
    for (float s : {-1.F, 1.F}) {
        for (int i = -7; i <= 7; ++i)
            b.panel({x + i * .74F, y + .19F, z + 1.395F * s}, north * s, .18F, 2.3F, tint(c, .54F),
                    tint(c, .86F));
        for (int j : {-1, 1})
            b.panel({x + s * 5.971F, y + .16F, z + .61F * j}, east * s, .12F, 2.28F, stone, chalk);
    }
}

void harbor(Block &b, float z, int iz) {
    // The shallow bed is continuous under the quays. A pilot can jump back
    // onto either edge from the water without a hidden teleport or kill plane.
    b.box(-561.F, -1.6F, z, 184.F, 1.6F, 78, stone, true);
    b.plane(-560, .01F, z, 179, 75, asphalt);
    for (float side : {-1.F, 1.F}) {
        b.plane(-560, .04F, z + side * 37.F, 181, .95F, amber);
        for (int i = 0; i < 17; ++i) {
            b.box(-477 - i * 10.F, .01F, z + side * 38.F, 1.3F, 1.05F, 1.4F, iron, true);
            b.box(-477 - i * 10.F, 1.06F, z + side * 38.F, 1.5F, .24F, 1.54F, amber);
            b.bulb({-477 - i * 10.F, 1.41F, z + side * 38.F}, amber, .71F, 6.F);
        }
        for (int col = 0; col < 7; ++col)
            for (int row = 0; row < 3; ++row) {
                const unsigned v = hash(iz * 701 + col * 61 + row * 7 + static_cast<int>(side));
                for (unsigned level = 0; level < 1 + v % 3; ++level)
                    container(b, -485.F - col * 13.F, level * 2.65F,
                              z + side * (16.5F + row * 3.25F), hash(v + level));
            }
    }
    for (int i = 0; i < 2; ++i)
        crane(b, -523.F - i * 53.F, z + 30.F, 1.F);
    if (iz % 3 != 0) {
        // Moored feeder ship, bridge and deck cargo.
        b.box(-553, -1.4F, z + 56, 128, 5.1F, 22, coal, true);
        b.box(-553, .44F, z + 56, 128.4F, .84F, 22.3F, vermilion);
        b.box(-553, 3.7F, z + 56, 128, .48F, 22, stone, true);
        for (int i = 0; i < 7; ++i)
            for (int j = 0; j < 5; ++j)
                for (int k = 0; k < (i % 3 ? 2 : 1); ++k)
                    container(b, -595.F + 13.F * i, 4.18F + k * 2.65F, z + 49.F + j * 3.17F,
                              hash(i * 17 + j * 9 + iz + k));
        b.box(-501, 4.18F, z + 56, 12, 11, 15, chalk, true);
        b.box(-501, 15.18F, z + 56, 14, 3.12F, 20, glass, true);
        b.box(-501, 18.3F, z + 56, 14.8F, .64F, 21, foam, true);
        b.box(-501, 18.94F, z + 56, .46F, 7.5F, .46F, iron);
    }
    // A raised bridge links the outer piers. Beams leave room for Titans below.
    if (iz >= -3 && iz <= 3) {
        b.box(-638, 10, z, 13, 2, block, iron, true);
        b.plane(-638, 12.03F, z, .3F, block, amber);
        for (float s : {-1.F, 1.F}) {
            b.box(-638 + s * 6.F, 0, z, 2.15F, 54, 3.4F, vermilion, true);
            b.bulb({-638 + s * 6.F, 54.6F, z}, vermilion, 1.61F);
            for (int j = -5; j <= 5; ++j)
                b.bulb({-638 + s * 6.F, 13.45F, z + j * 14.F}, foam, .64F, 7.F);
            b.box(-638 + s * 6.F, 12, z, .5F, 1.22F, block, stone, true);
            for (int k = 1; k <= 5; ++k)
                for (int dir : {-1, 1})
                    b.bar({-638 + s * 6.F, 37.F + k * 3.F, z},
                          {-638 + s * 6.F, 12.4F, z + dir * k * 14.F}, .24F, chalk);
        }
        b.box(-638, 48, z, 12, 2, 2, vermilion, true);
    } else {
        // Land the two ends of the bridge on the outermost loading aprons.
        const float dir = iz > 0 ? -1.F : 1.F;
        const Vec3 low{-638, .03F, z + dir * 10.F}, high{-638, 12, z + dir * half};
        const auto edge = east * (-dir * 6.5F);
        b.quad(low - edge, low + edge, high + edge, high - edge, asphalt, iron, true);
        for (float side : {-1.F, 1.F}) {
            const auto delta = edge * (.94F * side);
            b.bar(low + delta, high + delta, 1.1F, stone, true);
            b.bar(low + delta + up * .56F, high + delta + up * .56F, .16F, amber);
        }
        b.box(-638, -1.6F, z + dir * 38.F, 9, 6.7F, 3.4F, iron, true);
    }
}

void channel(Block &b, float z) {
    const float width = Arena::extent + quay;
    b.plane(quay - width * .5F, -1.6F, z, width, block, glass, true);
    if (!b.draw)
        return;
    for (int i = -1; i <= 1; ++i) {
        const float a = z + i * 50.F;
        b.drum({-679, -.68F, a}, 1.37F, 1.12F, vermilion);
        b.box(-679, .37F, a, .46F, 2.68F, .48F, foam);
        b.box(-679, 3.05F, a, .85F, .8F, .85F, amber);
    }
}

// Birch classifies uploaded sections by alpha. Keep the moving surface in
// its own range, independent of the shallow bed and of the solid quay walls.
void tide(Block &b) {
    constexpr float e = Arena::extent, width = e + quay;
    constexpr Color sea{.105F, .405F, .49F, .78F};
    const auto start = b.draw->vertices.size();
    for (int i = 0; i < 6; ++i) {
        auto c = mix({.095F, .51F, .56F}, sea, i / 5.F);
        c.a = sea.a;
        for (int j = -4; j <= 4; ++j)
            b.plane(quay - (i + .5F) * width / 6, -.58F, j * block, width / 6, block, c);
    }
    const auto current = birch::encode_liquid_face(up, {.19F, .23F, .55F});
    for (auto i = start; i < b.draw->vertices.size(); ++i)
        b.draw->vertices[i].normal = current;
}

// The waterfront promenade occupies two adjoining lots. Put the whole
// structure in one section so the rim and capsules always appear together.
void promenade(Block &b) {
    constexpr float x = -414.F, z = -half;
    constexpr Vec3 hub{x, 42, z};
    b.plane(x, .055F, z, 53, 111, {.69F, .65F, .57F});
    for (int i = -10; i <= 10; ++i)
        b.plane(x, .068F, z + i * 5.F, 53, .25F, stone);
    b.box(x, 0, z, 23, 2.5F, 39, iron, true);
    for (float s : {-1.F, 1.F}) {
        for (int i = 0; i < 10; ++i)
            b.box(x + s * (11.82F + i * .62F), 0, z, .63F, 2.5F - .24F * i, 17, chalk, true);
        for (float dir : {-1.F, 1.F}) {
            auto at = Vec3{x + 10 * s, 0, z + dir * 22};
            b.box(at.x, 0, at.z, 5.6F, 3.3F, 5.6F, coal, true);
            b.bar(at, hub + east * (5 * s), 2.1F, foam, true);
            b.bar(at + east * (1.2F * s), hub + east * (6.2F * s), .5F, vermilion);
        }
        b.box(x + s * 6, 40, z, 4, 4, 4, vermilion, true);
        b.panel({x + s * 8.1F, 41, z}, east * s, 2, 2, amber, amber);
        for (int j = -4; j <= 4; ++j) {
            const float a = x + s * 22.8F, c = z + j * 12;
            b.box(a, 0, c, 4.5F, .7F, 9, stone, true);
            b.plane(a, .72F, c, 4.1F, 8.6F, pine);
            tree(b, a, c, 8.F + std::abs(j) * .6F, hash(j + 74));
            b.box(a - s * 2.75F, 0, c, 1, .55F, 5, {.57F, .32F, .18F}, true);
        }
        b.box(x, 0, z + s * 41, 29, 4, 10, glass, true);
        b.box(x, 4, z + s * 41, 32, .7F, 13, foam, true);
        b.box(x, 4.7F, z + s * 41, 31, .25F, 12, vermilion);
        for (float dir : {-1.F, 1.F}) {
            lettering(b, {x + 14.55F * dir, 1.45F, z + s * 41}, east * dir, "PIER", .35F, foam);
            for (int k = -3; k <= 3; ++k)
                b.box(x + k * 4.F, 0, z + s * 41 + dir * 5.8F, .24F, 4, .26F, iron, true);
        }
    }
    b.box(x, 40.5F, z, 12, 3, 3, iron, true);
    auto rim = [](int i, float radius, float side) {
        const float angle = i * (std::numbers::pi_v<float> / 24);
        return Vec3{-414.F + side, 42 + std::cos(angle) * radius, -half + std::sin(angle) * radius};
    };
    for (int i = 0; i < 48; ++i) {
        for (float side : {-2.6F, 2.6F}) {
            auto p = rim(i, 35, side), q = rim(i + 1, 35, side);
            b.bar(p, q, .94F, vermilion, true);
            b.bulb(p + east * (side * .28F), i % 2 ? amber : vermilion, 1.5F);
            b.bulb(rim(i, 32, side) + east * (side * .19F), mint, 1.F);
            if (!(i % 2))
                b.bulb(p - up * 2.7F, i % 6 ? mint : amber, 1.5F, 8.F);
            b.bar(rim(i, 32, side), rim(i + 1, 32, side), .54F, foam);
            b.bar(p, rim(i + (i % 2 ? 1 : -1), 32, side), .42F, chalk);
            if (i % 2 == 0) {
                b.bar(hub + east * side, rim(i, 32, side), .24F, foam);
                b.bar(hub + east * side, rim(i + 1, 32, -side), .13F, iron);
            }
        }
        if (i % 2)
            continue;
        const auto p = rim(i, 35, 0);
        b.box(p.x, p.y - .27F, p.z, 6.5F, .54F, .54F, iron, true);
        for (float side : {-1.F, 1.F})
            b.bar(p + east * (side * 3.F), p + east * (side * 2.F) - up * 1.58F, .21F, iron);
        b.box(p.x, p.y - 4.3F, p.z, 4.4F, 2.95F, 4.5F, glass, true);
        b.box(p.x, p.y - 4.3F, p.z, 4.6F, .69F, 4.7F, i % 6 ? mint : amber);
        b.box(p.x, p.y - 1.58F, p.z, 4.6F, .38F, 4.7F, foam);
        for (float side : {-1.F, 1.F})
            b.box(p.x, p.y - 3.71F, p.z + side * 1.93F, 4.48F, 2.23F, .19F, chalk);
    }
}

void industry(Block &b, float x, float z, unsigned seed) {
    if (seed % 3 == 0) {
        for (int i : {-1, 1})
            for (int j : {-1, 1}) {
                const Vec3 p{x + i * 11.F, 0, z + j * 11.F};
                b.drum(p, 9, 15, stone, true, 16);
                b.drum(p + up * 12.F, 9.15F, 2.1F, vermilion, false, 16);
                b.drum(p + up * 15.F, 7.5F, 1.2F, chalk, true, 16);
                b.drum(p + up * 16.2F, 2, .62F, coal);
            }
        return;
    }
    const auto c = seed % 2 ? Color{.39F, .55F, .6F} : Color{.67F, .45F, .32F};
    // A through-loading hall fits a Titan. The side galleries serve pilots.
    b.box(x, 12.4F, z, 48, .6F, 43, c, true);
    for (float side : {-1.F, 1.F}) {
        b.box(x + 23.6F * side, 0, z, .8F, 12.4F, 43, c, true);
        b.box(x + 14.85F * side, 0, z + side * 21.1F, 16.7F, 12.4F, .8F, c, true);
        b.box(x - 14.85F * side, 0, z + side * 21.1F, 16.7F, 12.4F, .8F, c, true);
        b.box(x, 8.3F, z + side * 21.1F, 13, 4.1F, .8F, c, true);
        b.box(x, 8.27F, z + side * 21.52F, 13.4F, .5F, .38F, amber, true);
        b.box(x + 17.1F * side, 5.65F, z, 12.4F, .53F, 41.4F, iron, true);
        b.box(x + 10.92F * side, 5.73F, z, .21F, .29F, 41.3F, amber);
        for (int i = -1; i <= 1; ++i) {
            const float at = z + 12.F * i;
            b.box(x + 11.33F * side, 0, at, .78F, 12.4F, .78F, iron, true);
            b.box(x + 11.33F * side, 1.1F, at, .83F, .75F, .83F, amber);
            b.box(x + 11.F * side, 11.84F, at, 23, .56F, .76F, iron, true);
            b.box(x + 6.F * side, 11.68F, at, 6, .16F, .52F, foam);
            b.bulb({x + 6.F * side, 11.48F, at}, foam, 1.14F, 17.F);
            container(b, x + 17.2F * side, 0, at + 3, hash(seed + i));
            if (i != 0)
                container(b, x + 17.2F * side, 6.18F, at - 3, hash(seed + 23 * i));
        }
        b.plane(x + side * 5.91F, .06F, z, .29F, 46, amber);
    }
    for (int i = -2; i <= 2; ++i) {
        b.box(x + i * 9.5F, 13, z, 8.8F, 1.2F, 43, stone, true);
        b.box(x + i * 9.5F, 14.2F, z, 4, .7F, 39, glass);
        for (int s : {-1, 1}) {
            Facade wall{b, {x + i * 9.5F, 0, z + s * 21.5F}, north * float(s), 9};
            if (!i) {
                wall.pane(0, 9.1F, 9, 2.4F, .05F, glass, mint);
                continue;
            }
            wall.pane(0, .1F, 5.55F, 7.5F, .05F, iron, coal);
            wall.pane(0, 9.1F, 8, 2.4F, .05F, glass, mint);
            for (int j = 0; j < 7; ++j)
                wall.pane(0, .5F + j, 5.55F, .13F, .11F, stone, stone);
            wall.solid(0, 7.7F, 8, .52F, .77F, 1.7F, amber, true);
        }
    }
    for (float s : {-1.F, 1.F}) {
        b.panel({x + s * 24.06F, 7, z}, east * s, 46 * .88F, .6F, amber, amber);
        constexpr std::array names{"YARD", "PORT", "DOCK", "CARGO"};
        lettering(b, {x + s * 24.12F, 8, z}, east * s, names[(seed >> 3) % names.size()], .72F,
                  chalk);
    }
}

// The navigable island ends at the seawall. The distant coast and water
// beyond the marker buoys are a single visual section outside the play area.
void horizon(Block &b) {
    constexpr float e = Arena::extent, reach = 1400;
    const Color sea{.085F, .30F, .39F};
    for (float s : {-1.F, 1.F}) {
        b.plane(s * (e + reach * .5F), -.61F, 0, reach, 2 * e, sea);
        b.plane(0, -.61F, s * (e + reach * .5F), 2 * (e + reach), reach, sea);
        b.box((quay + e) * .5F, -3, s * (e - .2F), e - quay, 3, .4F, iron);
    }
    b.box(e - .2F, -3, 0, .4F, 3, e * 2, iron);
    b.box(quay + .1F, -1.63F, 0, .2F, 1.63F, e * 2, iron);
    // Two broken ridgelines beyond the channel. Vary the shoreline,
    // foothills and crest separately so there are open views out to sea.
    constexpr int samples = 240;
    for (int layer = 0; layer < 2; ++layer) {
        auto point = [&](int i, int band) {
            i %= samples;
            const float a = i * (2 * std::numbers::pi_v<float> / samples);
            const unsigned n = hash(i + layer * 947);
            const float h = std::max(
                0.F, 57.F + 46.F * std::cos(a * 3 + .8F * layer) + 31.F * std::sin(a * 7 + layer) +
                         18.F * std::cos(a * 14) + 10.F * std::sin(a * 31) + (float(n % 17) - 8));
            const float radius = 1020.F + layer * 235 + band * 71 + 25.F * std::sin(9 * a) +
                                 16.F * std::cos(17 * a + band) + float(hash(n + band) % 11);
            const float height = band == 0 ? -2.F : band == 1 ? h * (.27F + .025F * (n % 9)) : h;
            return Vec3{std::cos(a) * radius, height * (.68F + .56F * layer) - 2,
                        std::sin(a) * radius};
        };
        for (int i = 0; i < samples; ++i) {
            for (int j = 0; j < 2; ++j) {
                auto color = mix({.135F, .295F, .28F}, iron, layer * .41F + j * .29F);
                b.quad(point(i, j), point(i + 1, j), point(i + 1, j + 1), point(i, j + 1), color,
                       mix(color, {.48F, .6F, .63F}, j ? .55F : .23F));
            }
        }
    }
}

// A minimum enclosing box for frustum clipping, including towers, bridge
// pylons and quay cranes that project beyond a street intersection.
// Transform solid and visible geometry together before computing section
// bounds. Include the inverse-transpose correction for sloped surfaces.
void scale_downtown(Block &b, size_t begin, size_t lampBegin) {
    constexpr float k = city_layout::scale;
    const auto project = [](Vec3 &p) {
        p.x *= city_layout::scale;
        p.z *= city_layout::scale;
    };
    for (auto &p : b.shape.collisionVertices)
        project(p);
    if (!b.draw)
        return;
    for (size_t i = begin; i < b.draw->vertices.size(); ++i) {
        auto &v = b.draw->vertices[i];
        project(v.position);
        if (v.normal.y != 0 && (v.normal.x != 0 || v.normal.z != 0)) {
            v.normal.y *= k;
            v.normal = normalized(v.normal);
        }
    }
    for (size_t i = lampBegin; i < b.lights->size(); ++i) {
        auto &lamp = (*b.lights)[i];
        project(lamp.center);
        if (lengthSquared(lamp.normal) > 0)
            lamp.width *= k;
    }
}

void finish(Block &b, Arena &arena, std::vector<Arena::Section> &sections, size_t begin, int ix,
            int iz) {
    if (!b.shape.collisionVertices.empty()) {
        b.shape.section = {ix, 0, iz};
        b.shape.revision = 1;
        if (!arena.physics().set_section_mesh(b.shape))
            throw std::runtime_error("Harbor collision mesh failed");
    }
    if (!b.draw || b.draw->vertices.size() == begin)
        return;
    auto &v = b.draw->vertices;
    Vec3 lo = v[begin].position, hi = lo;
    for (size_t i = begin; i < v.size(); ++i) {
        auto p = v[i].position;
        lo = {std::min(lo.x, p.x), std::min(lo.y, p.y), std::min(lo.z, p.z)};
        hi = {std::max(hi.x, p.x), std::max(hi.y, p.y), std::max(hi.z, p.z)};
    }
    const auto size = (hi - lo) * .5F;
    sections.push_back(
        {begin, v.size() - begin, (lo + hi) * .5F, std::max({size.x, size.y, size.z}) + .1F});
}

constexpr float row_grade(int iz) noexcept {
    switch (iz) {
    case -2:
        return 16.F;
    case -1:
        return 8.F;
    case 0:
        return 4.F;
    case 1:
        return 0.F;
    default:
        return iz < -2 ? 16.F : -6.F;
    }
}

void ramp_z(Block &b, float x0, float x1, float z0, float z1, float yNorth, float ySouth,
            float floorY, Color c, bool stairs = false) {
    // SW -> SE -> NE -> NW always yields an upward normal when x0 < x1 and z0 < z1.
    const Vec3 sw{x0, ySouth, z1}, se{x1, ySouth, z1}, ne{x1, yNorth, z0}, nw{x0, yNorth, z0};
    b.quad(sw, se, ne, nw, tint(c, .94F), c, true, !stairs);
    const Vec3 swf{x0, floorY, z1}, sef{x1, floorY, z1}, nef{x1, floorY, z0}, nwf{x0, floorY, z0};
    b.quad(nwf, swf, sw, nw, tint(stone, .82F), stone, true);
    b.quad(sef, nef, ne, se, tint(stone, .82F), stone, true);
}

void ramp_x(Block &b, float x0, float x1, float z0, float z1, float yWest, float yEast,
            float floorY, Color c) {
    const Vec3 sw{x0, yWest, z1}, se{x1, yEast, z1}, ne{x1, yEast, z0}, nw{x0, yWest, z0};
    b.quad(sw, se, ne, nw, tint(c, .94F), c, true);
    const Vec3 swf{x0, floorY, z1}, sef{x1, floorY, z1}, nef{x1, floorY, z0}, nwf{x0, floorY, z0};
    b.quad(swf, sef, se, sw, tint(stone, .82F), stone, true);
    b.quad(nef, nwf, nw, ne, tint(stone, .82F), stone, true);
}

void wallrun_strip(Block &b, Vec3 center, Vec3 normal, float span, Color accent) {
    if (!b.draw)
        return;
    b.panel(center + normal * .045F, normal, span, .26F, coal, iron);
    b.panel(center + up * .05F + normal * .065F, normal, span - .4F, .14F, accent, foam);
    b.glow(center + up * .12F + normal * .09F, normal, span - .6F, .16F, accent);
}

#include "downtown_detail.inc"
#include "headquarters.inc"

// Deepest visual board on an exterior facade (beacon lettering, planters, market
// awnings and transit galleries reach 0.80 m). The 0.40 m pilot body and its eye
// stay outside every board when the collision face sits at this depth.
constexpr float facadeSkin = .82F;
// Interior linings and door jambs reach 0.39 m into a CQC room.
constexpr float liningSkin = .40F;
// Octagon ribs, sills and tier caps reach 0.59 m from each flat panel.
constexpr float rotundaSkin = .62F;
// Crown and roof-block trim reaches 0.42 m.
constexpr float crownSkin = .45F;

// Flush exterior collision planes keep wall-runs and upward grapple lines free of
// protruding ledges, while all mullions, shop glazing and signs remain visual-only.
void flush_tower(Block &b, float x, float z, float y, float w, float d, int floors, unsigned seed,
                 bool beacon) {
    constexpr std::array accents{ice, amber, mint, Color{.27F, .58F, 1.F}, vermilion};
    constexpr std::array walls{porcelain, Color{.36F, .48F, .55F}, Color{.67F, .76F, .8F},
                               Color{.79F, .59F, .39F}, chalk};
    const Color frame = beacon ? foam : walls[seed % walls.size()];
    const Color accent = beacon ? amber : accents[(seed / 11) % accents.size()];
    const float street = 5.2F;
    const float height = street + floors * 3.6F;
    const float roof = y + height;
    b.box(x, y, z, w, height, d, floors >= 12 ? iron : frame);
    b.hull(x, y, z, w + 2 * facadeSkin, height, d + 2 * facadeSkin);

    int side = 0;
    for (auto normal : {east, -east, north, -north}) {
        const float span = normal.x ? d : w, depth = normal.x ? w : d;
        Facade face{b, Vec3{x, y, z} + normal * (depth * .5F), normal, span};
        const int bays = std::max(2, int(span / 6.2F));
        const float stride = (span - 1.2F) / bays;
        for (int i = 0; i < bays; ++i) {
            const float bx = (i - (bays - 1) * .5F) * stride;
            face.pane(bx, .28F, stride - .38F, 3.65F, .035F, coal, glass);
            face.pane(bx, .55F, stride - .72F, 3.05F, .062F, tint(glass, .84F),
                      (seed + i) % 2 ? Color{.42F, .66F, .76F} : Color{.86F, .62F, .34F});
            if ((seed + i) % 3 != 0)
                b.glow(face.at(bx, 2.02F, .10F), normal, stride * .72F, 2.0F,
                       (seed + i) % 2 ? Color{.38F, .73F, 1.F} : Color{1.F, .61F, .29F},
                       Block::Kind::window);
        }
        wallrun_strip(b, face.at(0, 4.35F, 0.F), normal, span - 1.4F, accent);
        constexpr std::array names{"PORT", "BOLT", "CAFE", "CITY", "APEX", "GRID", "NOVA", "LINE"};
        lettering(b, face.at(0, 4.68F, .05F), normal,
                  beacon ? "CINDER" : names[(seed + side) % names.size()], .12F, foam);
        face.grid(seed + side * 61, floors, street, frame, accent, floors >= 11);
        if (b.draw)
            tower_front(face, bays, stride, height, accent, frame, seed + side, beacon);
        if (beacon && b.draw) {
            face.pane(0, height - 6.2F, span * .64F, 4.2F, .58F, coal, coal);
            lettering(b, face.at(0, height - 5.6F, .61F), normal, "CINDER", .56F, accent);
        }
        ++side;
    }
    // Stepped-inward crown: convex silhouette never overhangs the lower wall.
    if (floors >= 12) {
        const float crownH = beacon ? 18.F : 7.F;
        b.box(x, roof, z, w * .62F, crownH, d * .62F, glass);
        b.hull(x, roof, z, w * .62F + 2 * crownSkin, crownH, d * .62F + 2 * crownSkin);
        b.bulb({x, roof + crownH + 1.4F, z}, vermilion, 1.45F, 6.F, Block::Kind::beacon);
        if (beacon)
            for (float s : {-1.F, 1.F}) {
                b.box(x + s * w * .18F, roof + crownH, z, 1.1F, 10.F, 1.1F, iron, true);
                b.bulb({x + s * w * .18F, roof + crownH + 10.5F, z}, vermilion, 1.6F, 7.F,
                       Block::Kind::beacon);
            }
    } else {
        b.box(x + w * .16F, roof, z + d * .15F, w * .28F, 2.8F, d * .28F, stone);
        b.hull(x + w * .16F, roof, z + d * .15F, w * .28F + 2 * crownSkin, 2.8F,
               d * .28F + 2 * crownSkin);
    }
    if (b.draw)
        tower_roof(b, x, roof, z, w, d, floors, beacon, accent);
}

// Eight wide flat panels (>=13 m each) satisfy the coplanar wall-run probe while
// inward-stepped tiers provide snag-free grapple landing ledges up the tower.
void octagon_tower(Block &b, float x, float z, float y, float radius, int floors, Color accent,
                   unsigned seed) {
    constexpr int sides = 8;
    float curY = y, curR = radius;
    int remaining = floors;
    for (int tier = 0; tier < 3 && remaining > 0; ++tier) {
        const int count = tier == 2 ? remaining : std::min(6, remaining);
        remaining -= count;
        const float h = count * 3.6F;
        // Collision radius places each flat panel's hull face rotundaSkin beyond its boards.
        const float hullR = curR + rotundaSkin / std::cos(std::numbers::pi_v<float> / sides);
        b.drum({x, curY, z}, curR, h, {.20F, .40F, .50F}, false, sides);
        b.hull_drum({x, curY, z}, hullR, h, sides);
        if (b.draw) {
            constexpr float halfArc = std::numbers::pi_v<float> / sides;
            const float faceW = 2.F * curR * std::sin(halfArc);
            const float apothem = curR * std::cos(halfArc);
            for (int n = 0; n < sides; ++n) {
                const float a = 2.F * std::numbers::pi_v<float> * n / sides;
                const Vec3 face{std::cos(a + halfArc), 0, std::sin(a + halfArc)};
                const Vec3 base = Vec3{x, curY, z} + face * apothem;
                wallrun_strip(b, base + up * 2.8F, face, faceW - 1.2F, accent);
                for (int f = 0; f < count; ++f) {
                    const auto sill = base + up * (f * 3.6F);
                    b.panel(sill + up * .74F + face * .04F, face, faceW - 1.F, 2.5F, coal, glass);
                    const Vec3 edge = cross(face, up) * (faceW * .5F);
                    const auto rib = sill + face * .14F + up * .27F;
                    b.bar(rib - edge, rib + edge, .36F, f ? solar : accent);
                    b.window(base + face * .12F + up * (f * 3.6F + 2.0F), face, faceW - 1.6F, 2.1F,
                             seed + tier * 97 + f * 251, n);
                }
                // Split ceramic ribs follow the stepped setbacks of the rotunda.
                for (float s : {-1.F, 0.F, 1.F}) {
                    const auto post =
                        base + cross(face, up) * (s * (faceW * .5F - .26F)) + face * .16F;
                    b.bar(post, post + up * h, s ? .48F : .22F, s ? porcelain : iron);
                }
                const auto cap = base + up * (h - .73F) + face * .23F;
                const auto wing = cross(face, up) * (faceW * .47F);
                b.bar(cap - wing, cap + wing, .68F, porcelain);
                b.panel(cap + face * .36F - up * .11F, face, faceW * .71F, .22F, accent, accent);
                b.glow(cap + face * .38F, face, faceW * .71F, .22F, accent);
            }
        }
        curY += h;
        if (remaining > 0) {
            b.drum({x, curY, z}, curR, .45F, chalk, false, sides);
            b.hull_drum({x, curY, z}, hullR, .45F, sides);
            curY += .45F;
            curR -= 2.2F;
        }
    }
    b.drum({x, curY, z}, curR * .65F, 4.2F, glass, true, sides);
    b.bulb({x, curY + 5.2F, z}, vermilion, 1.3F, 5.F, Block::Kind::beacon);
}

// Walk-in multi-room CQC hall with flush outer wall-run planes, Pilot-sized portals
// (or optional Titan through-bays), interior cover baffles, interior stair-ramps and
// a walkable roof terrace with flush cover parapets.
void cqc_hall(Block &b, float x, float z, float y, float w, float d, int stories, Color accent,
              unsigned seed, bool titanBay = false) {
    const float storyH = 5.0F;
    const float H = stories * storyH;
    const float wallT = .64F;
    const auto style = hall_style(z, seed, accent);
    const Color body = style.wall;
    const Color inner = tint(stone, .88F);
    b.plane(x, y + .028F, z, w - .4F, d - .4F, tint(iron, 1.18F));

    auto portal_wall = [&](bool alongX, float fixed, float span, bool wideGate, Vec3 outward) {
        const float doorW = wideGate ? std::min(10.6F, span * .44F) : 4.2F;
        const float doorH = wideGate ? std::min(9.4F, H - .8F) : 3.85F;
        const float wing = std::max(1.2F, (span - doorW) * .5F);
        const float off = (doorW + wing) * .5F;
        for (float s : {-1.F, 1.F}) {
            if (alongX)
                b.box(x + s * off, y, fixed, wing, H, wallT, body);
            else
                b.box(fixed, y, z + s * off, wallT, H, wing, body);
        }
        if (H > doorH + .15F) {
            if (alongX)
                b.box(x, y + doorH, fixed, doorW, H - doorH, wallT, body);
            else
                b.box(fixed, y + doorH, z, wallT, H - doorH, doorW, body);
        }
        // One collision slab per wing and lintel, from the inner lining boards to the
        // outer facade boards. North and south walls also cover the corners.
        {
            const float out = alongX ? outward.z : outward.x;
            const float thick = wallT + facadeSkin + liningSkin;
            const float mid = fixed + out * (facadeSkin - liningSkin) * .5F;
            const float extend = alongX ? facadeSkin : 0.F;
            const float length = wing + extend;
            const float centre = doorW * .5F + length * .5F;
            for (float s : {-1.F, 1.F}) {
                if (alongX)
                    b.hull(x + s * centre, y, mid, length, H, thick);
                else
                    b.hull(mid, y, z + s * centre, thick, H, length);
            }
            if (H > doorH + .15F) {
                if (alongX)
                    b.hull(x, y + doorH, mid, doorW, H - doorH, thick);
                else
                    b.hull(mid, y + doorH, z, thick, H - doorH, doorW);
            }
        }
        if (!b.draw)
            return;
        const Vec3 faceCenter = alongX ? Vec3{x, y, fixed + outward.z * (wallT * .5F)}
                                       : Vec3{fixed + outward.x * (wallT * .5F), y, z};
        wallrun_strip(b, faceCenter + up * (doorH + .48F), outward, span - 1.2F, accent);
        Facade face{b, faceCenter, outward, span};
        hall_front(face, doorW, doorH, H, style, seed + (alongX ? 3 : 0));
        const Facade inside{b, faceCenter - outward * wallT, -outward, span};
        hall_lining(inside, doorW, doorH, H, style);
        if (style.quarter == Quarter::exchange && !wideGate && span >= 24.F) {
            if (outward.x * x > 0 && stories == 3 && z < 0) {
                transit_gallery(face, 5.6F, H - 6.1F, true);
                return;
            }
            const float h = H - 6.F;
            face.relief(0, 5.56F, span, h, .37F, coal);
            for (int i = 0; i < stories - 1; ++i) {
                const float y0 = 5.56F + i * h / (stories - 1);
                const float band = h / (stories - 1);
                const int count = int(span / 4.F);
                const float pitch = span / count;
                for (int k = 0; k < count; ++k) {
                    const float cx = (k + .5F) * pitch - span * .5F;
                    face.pane(cx, y0 + .33F, pitch - .14F, band - .66F, .4F, {.055F, .105F, .18F},
                              k % 3 ? glass : solar);
                    b.window(face.at(cx, y0 + band * .5F, .42F), outward, pitch - .3F, band - 1.1F,
                             seed + i, k);
                }
            }
            face.shell(5.56F, h, z < 0 ? -1.F : 1.F, style.stripe);
            return;
        }
        for (int f = 1; f < stories; ++f) {
            const float fy = f * storyH + .9F;
            const int wins = std::max(2, int(span / 7.F));
            const float step = (span - 2.4F) / wins;
            for (int k = 0; k < wins; ++k) {
                const float wx = (k - (wins - 1) * .5F) * step;
                if (fy < doorH && std::abs(wx) < (doorW + step) * .5F)
                    continue;
                hall_window(face, wx, fy, step, style, seed + f * 131, k);
            }
        }
    };

    portal_wall(true, z - d * .5F + wallT * .5F, w, false, -north);
    portal_wall(true, z + d * .5F - wallT * .5F, w, false, north);
    portal_wall(false, x - w * .5F + wallT * .5F, d - 2 * wallT, titanBay, -east);
    portal_wall(false, x + w * .5F - wallT * .5F, d - 2 * wallT, titanBay, east);

    // Interior CQC cover baffles, lighting and stair-ramps up to upper floors & roof.
    if (!titanBay) {
        const float baffleW = std::clamp(w * .24F, 4.5F, 11.F);
        b.box(x - w * .15F, y, z - d * .12F, baffleW, 2.75F, .55F, inner, true);
        b.box(x + w * .15F, y, z + d * .12F, baffleW, 2.75F, .55F, inner, true);
        b.box(x, y, z, 2.4F, 1.25F, 3.6F, coal, true);
        if (b.draw)
            hall_fittings(b, x, y, z, w, d, baffleW, style);
    }
    for (float sx : {-1.F, 1.F})
        b.bulb({x + sx * w * .24F, y + storyH - .45F, z}, {1.F, .86F, .64F}, .75F, 15.F);

    // Second-story CQC gallery and interior ramp (slope ~25 deg, walkable by Pilots).
    if (stories >= 2 && w >= 22.F && d >= 18.F) {
        const float galY = y + storyH;
        const float galD = std::min(5.6F, d * .26F);
        b.box(x, galY - .38F, z - d * .5F + wallT + galD * .5F, w - 2 * wallT - 3.8F, .38F, galD,
              inner, true);
        const float rX = x + w * .5F - wallT - 1.85F;
        const float rZ0 = z - d * .5F + wallT + galD, rZ1 = z + d * .32F;
        b.quad({rX - 1.5F, y, rZ1}, {rX + 1.5F, y, rZ1}, {rX + 1.5F, galY, rZ0},
               {rX - 1.5F, galY, rZ0}, stone, chalk, true, false);
        b.quad({rX + 1.5F, y, rZ1}, {rX - 1.5F, y, rZ1}, {rX - 1.5F, galY - .32F, rZ0},
               {rX + 1.5F, galY - .32F, rZ0}, iron, iron, true);

        // Roof slab with stairwell opening on the west end and ramp from gallery to roof.
        const float openW = 3.8F;
        b.box(x + openW * .5F, y + H - .42F, z, w - 2 * wallT - openW, .42F, d - 2 * wallT, stone,
              true);
        const float uX = x - w * .5F + wallT + 1.85F;
        const float roofTop = y + H;
        b.quad({uX - 1.5F, roofTop, rZ1}, {uX + 1.5F, roofTop, rZ1}, {uX + 1.5F, galY, rZ0},
               {uX - 1.5F, galY, rZ0}, stone, chalk, true, false);
        b.quad({uX + 1.5F, roofTop - .32F, rZ1}, {uX - 1.5F, roofTop - .32F, rZ1},
               {uX - 1.5F, galY, rZ0}, {uX + 1.5F, galY, rZ0}, iron, iron, true);
        if (b.draw) {
            stair_treads(b, rX, rZ0, rZ1, galY, y, 3.F, style.stripe);
            stair_treads(b, uX, rZ0, rZ1, galY, roofTop, 3.F, style.stripe);
            const Facade gallery{b, {x, galY - .38F, rZ0}, north, w - 2 * wallT - 3.8F};
            gallery.relief(0, 0, gallery.width, .28F, .12F, iron);
            gallery.relief(0, .17F, gallery.width, .08F, .14F, style.stripe);
        }
    } else {
        b.box(x, y + H - .42F, z, w - 2 * wallT, .42F, d - 2 * wallT, stone, true);
    }

    // Flush roof cover parapets (zero outward overhang) with centered skybridge gaps.
    const float roofY = y + H;
    const float gap = 4.6F;
    const float wxWing = std::max(1.F, (w - gap) * .5F);
    const float wzWing = std::max(1.F, (d - 2 * wallT - gap) * .5F);
    for (float s : {-1.F, 1.F}) {
        b.box(x + s * (gap + wxWing) * .5F, roofY, z - d * .5F + .28F, wxWing, 1.08F, .56F, body,
              true);
        b.box(x + s * (gap + wxWing) * .5F, roofY, z + d * .5F - .28F, wxWing, 1.08F, .56F, body,
              true);
        b.box(x - w * .5F + .28F, roofY, z + s * (gap + wzWing) * .5F, .56F, 1.08F, wzWing, body,
              true);
        b.box(x + w * .5F - .28F, roofY, z + s * (gap + wzWing) * .5F, .56F, 1.08F, wzWing, body,
              true);
    }
    b.bulb({x, roofY + 1.35F, z}, accent, .85F, 10.F);
    if (b.draw)
        hall_roof(b, x, roofY, z, w, d, style, seed);
}

void skywalk(Block &b, Vec3 a, Vec3 c, float width, Color accent) {
    const Vec3 mid = (a + c) * .5F;
    const bool alongX = std::abs(c.x - a.x) >= std::abs(c.z - a.z);
    const float span = alongX ? std::abs(c.x - a.x) : std::abs(c.z - a.z);
    const float y = mid.y;
    if (b.draw)
        bridge_detail(b, mid, width, span, alongX, accent);
    if (alongX) {
        b.box(mid.x, y - .42F, mid.z, span, .42F, width, iron, true);
        for (float s : {-1.F, 1.F}) {
            b.box(mid.x, y, mid.z + s * (width * .5F - .18F), span, 1.05F, .36F, stone, true);
            b.glow({mid.x, y + .35F, mid.z + s * (width * .5F + .05F)}, north * s, span, .22F,
                   accent);
        }
    } else {
        b.box(mid.x, y - .42F, mid.z, width, .42F, span, iron, true);
        for (float s : {-1.F, 1.F}) {
            b.box(mid.x + s * (width * .5F - .18F), y, mid.z, .36F, 1.05F, span, stone, true);
            b.glow({mid.x + s * (width * .5F + .05F), y + .35F, mid.z}, east * s, span, .22F,
                   accent);
        }
    }
}

void downtown_viaduct(Block &b, float x, float z, float groundY, bool station) {
    constexpr float deck = 22.F;
    if (b.draw)
        rail_detail(b, x, z, groundY, deck, station);
    b.box(x, deck - 1.4F, z, block, 1.4F, 10.F, stone, true);
    for (float side : {-1.F, 1.F}) {
        b.box(x, deck, z + 4.72F * side, block, 1.05F, .56F, iron, true);
        b.glow({x, deck - .35F, z + 5.06F * side}, north * side, block, .28F, ice);
    }
    for (int i : {-2, -1, 1, 2}) {
        const float at = x + i * 32.F;
        b.box(at, groundY, z, 2.6F, deck - 1.4F - groundY, 2.24F, stone, true);
        b.box(at, deck - 2.65F, z, 3.3F, 1.25F, 8.8F, iron, true);
    }
    if (!station)
        return;
    for (float side : {-1.F, 1.F}) {
        const float pz = z + 7.6F * side;
        b.box(x, deck - .75F, pz, 66.F, 1.4F, 5.4F, stone, true);
        b.box(x, deck + 5.6F, pz, 68.F, .42F, 6.8F, foam, true);
        for (int i = -2; i <= 2; ++i)
            b.box(x + i * 13.F, deck + .65F, pz + 1.8F * side, .48F, 4.95F, .48F, iron, true);
        for (int light = -2; light <= 2; ++light)
            b.bulb({x + 13.F * light, deck + 5.3F, pz}, amber, .8F, 12.F);
        // Street ramp down to the +8 m Midtown terrace (wound with upward normal).
        const float rx0 = std::min(x + side * 33.F, x + side * 70.F);
        const float rx1 = std::max(x + side * 33.F, x + side * 70.F);
        const float yW = side > 0 ? deck + .65F : groundY + .04F;
        const float yE = side > 0 ? groundY + .04F : deck + .65F;
        ramp_x(b, rx0, rx1, pz - 1.9F, pz + 1.9F, yW, yE, groundY, stone);
    }
}
} // namespace

// Every exterior board must sit inside the collision hull, or a wall-running
// pilot's body and eye pass through it. Builds each facade kit with visuals and
// compares the deepest vertex below the roof line against the hull face.
void Arena::check_facade_skins() {
    constexpr float eps = .01F;
    const auto escapes = [](const birch::DrawList &list, float cx, float cz, float halfW,
                            float halfD, float top, float skin) {
        for (const auto &v : list.vertices) {
            const auto &p = v.position;
            if (p.y > top - eps)
                continue;
            if (std::abs(p.x - cx) > halfW + skin + eps || std::abs(p.z - cz) > halfD + skin + eps)
                return true;
        }
        return false;
    };
    for (unsigned seed = 0; seed < 30; ++seed)
        for (bool beacon : {false, true}) {
            birch::DrawList list;
            Block b{&list};
            b.downtown = true;
            const int floors = beacon ? 26 : 11 + static_cast<int>(seed % 12);
            flush_tower(b, 0, 0, 0, 42, 40, floors, seed, beacon);
            if (escapes(list, 0, 0, 21, 20, 5.2F + floors * 3.6F, facadeSkin))
                throw std::runtime_error("tower facade board outside its wall-run hull");
        }
    for (float x : {-182.F, 0.F, 182.F})
        for (float z : {-344.F, -261.F, -44.F, 0.F, 43.F, 150.F, 300.F})
            for (int stories : {2, 3})
                for (bool bay : {false, true})
                    for (unsigned seed = 0; seed < 6; ++seed) {
                        birch::DrawList list;
                        Block b{&list};
                        b.downtown = true;
                        cqc_hall(b, x, z, 0, 48, 36, stories, amber, seed * 7 + 3, bay);
                        if (escapes(list, x, z, 24, 18, stories * 5.F, facadeSkin))
                            throw std::runtime_error("CQC hall board outside its wall-run hull");
                    }
    {
        birch::DrawList list;
        Block b{&list};
        b.downtown = true;
        constexpr int sides = 8;
        constexpr float radius = 18.5F, tier = 6 * 3.6F;
        octagon_tower(b, 0, 0, 0, radius, 15, mint, 11);
        const float halfArc = std::numbers::pi_v<float> / sides;
        const float limit = radius * std::cos(halfArc) + rotundaSkin + eps;
        for (const auto &v : list.vertices) {
            if (v.position.y > tier - eps)
                continue;
            for (int n = 0; n < sides; ++n) {
                const float a = 2.F * std::numbers::pi_v<float> * n / sides + halfArc;
                if (v.position.x * std::cos(a) + v.position.z * std::sin(a) > limit)
                    throw std::runtime_error("octagon board outside its wall-run hull");
            }
        }
    }
}

float Arena::downtown_ground(float x, float z) noexcept {
    x /= city_layout::scale;
    z /= city_layout::scale;
    const int iz = std::clamp(int(std::floor((z + half) / block)), -2, 2);
    const int ix = std::clamp(int(std::lround(x / block)), -2, 2);
    const float z0 = iz == -2 ? -artExtent : iz * block - half;
    float y = row_grade(iz);
    if (iz > -2) {
        const float dx = std::abs(x - ix * block);
        if (dx <= 13.F && z < z0 + 24.F)
            return std::lerp(row_grade(iz - 1), y, std::clamp((z - z0) / 24.F, 0.F, 1.F));
        if (std::abs(dx - 48.F) <= 2.8F && z < z0 + 14.F)
            return std::lerp(row_grade(iz - 1), y, std::clamp((z - z0) / 14.F, 0.F, 1.F));
    }
    if (iz == -2) {
        if (std::abs(x) <= 64.F && z >= -362.F && z <= -250.F)
            return 20.F;
        if (std::abs(x) > 64.F && std::abs(x) <= 78.F && std::abs(z + 2.F * block) <= 8.F)
            return std::lerp(20.F, 16.F, (std::abs(x) - 64.F) / 14.F);
        if (std::abs(x) <= 8.F && z > -250.F && z <= -236.F)
            return std::lerp(20.F, 16.F, (z + 250.F) / 14.F);
    } else if (iz == 0 && ix == 0) {
        if (std::abs(x) <= 46.F && std::abs(z) <= 38.F)
            return 6.F;
        if (std::abs(x) <= 13.F && std::abs(z) > 38.F && std::abs(z) <= 52.F)
            return std::lerp(6.F, 4.F, (std::abs(z) - 38.F) / 14.F);
        if (std::abs(x) > 46.F && std::abs(x) <= 64.F && std::abs(z) >= 18.F && std::abs(z) <= 36.F)
            return std::lerp(6.F, 4.F, (std::abs(x) - 46.F) / 18.F);
        if (std::abs(x) > 46.F && std::abs(x) <= half && std::abs(z) < 16.F)
            return std::lerp(-6.F, 4.F, (std::abs(x) - 46.F) / (half - 46.F));
    } else if (iz == 2) {
        const float zc = 2.F * block;
        if (std::abs(z - zc) <= 13.F) {
            const float ax = std::abs(x);
            if (ax <= city_layout::bridgeHalf || std::abs(ax - block) <= 13.F || std::abs(ax - 2.F * block) <= 13.F)
                return -6.F;
            if (ax <= city_layout::bridgeHalf + 16.F)
                return std::lerp(-6.F, -10.F, (ax - city_layout::bridgeHalf) / 16.F);
            if (std::abs(ax - block) <= 29.F)
                return std::lerp(-6.F, -10.F, (std::abs(ax - block) - 13.F) / 16.F);
            return -10.F;
        }
    }
    return y;
}

#include "eden_city.inc"
#include "heavenfall.inc"
#include "first_light_map.inc"
#include "fissure.inc"
#include "uplink.inc"

float Arena::ground(float x, float z) const {
    if (first_light())
        return 0.F; // The road continues beneath the bridge. Raised decks have their own collision.
    if (assault()) return bittitan::assault::surface(x,z);
    if (uplink())
        return uplink::ground(x, z);
    if (olympus())
        return olympus_height(x, z);
    if (fissure())
        return fissure::ground(x, z);
    if (heavenfall())
        return orbital::ground(x,z);
    if (eden()) return colony::ground(x,z);
    if (mountain_)
        return mountain_height(x, z);
    if (downtown_)
        return downtown_ground(x, z);
    if (!basin_ || x >= quay)
        return 0.F;
    const float offset = std::abs(std::remainder(z, block));
    return x >= -653.F && offset <= 39.F ? 0.F : -1.6F;
}
float Arena::wetness(float x, float) {
    return std::clamp((-x - 240.F) / 350.F, 0.F, 1.F);
}
Vec3 Arena::outpost(int x, int z) {
    if (!x && !z)
        return {0, .12F, -36};
    return {x * block, .12F, z * block};
}
std::string_view Arena::district(Vec3 pos) {
    if (std::abs(pos.x - stadiumX) < 64 && std::abs(pos.z - stadiumZ) < 66)
        return "Union Stadium";
    if (pos.x < quay)
        return "Freight piers";
    if (pos.x < -380 && std::abs(pos.z + half) < 65.F)
        return "Pier Park";
    if (pos.x < -285.F)
        return "Port works";
    if (pos.x > 400.F)
        return "Garden terraces";
    if (std::abs(pos.z - block) < 53.F)
        return "Union Line";
    if (pos.z > 210.F)
        return "Southbank";
    if (pos.z < -418.F)
        return "North Gate";
    if (std::abs(pos.x) < 60.F && std::abs(pos.z) < 85.F)
        return "Central strip";
    if (std::abs(pos.x + block) < 60.F)
        return "Metro Market";
    return "Crown District";
}
// Five city blocks across, stepped from +20 m North Citadel down to -10 m South Canal.
// Flush exterior skins keep wall-runs and grapple lines snag-free while CQC interiors
// and 8 m bounce alleys fill each district.
void Arena::build_downtown(bool render) {
    if (render)
        geometry_.vertices.reserve(2800000);
    const auto mark = [&](float fx, float fz, float fw, float fd, Landmark kind) {
        constexpr float k = city_layout::scale;
        if (render)
            footprints_.push_back({fx * k, fz * k, fw * k, fd * k, kind});
    };
    const auto cqc_lot = [&](Block &b, float cx, float cz, float cy, float cw, float cd,
                             int stories, Color accent, unsigned seed, bool titanBay = false) {
        cqc_hall(b, cx, cz, cy, cw, cd, stories, accent, seed, titanBay);
        mark(cx, cz, cw, cd, Landmark::building);
    };
    const auto tower_lot = [&](Block &b, float cx, float cz, float cy, float cw, float cd,
                               int floors, unsigned seed, bool beacon = false) {
        flush_tower(b, cx, cz, cy, cw, cd, floors, seed, beacon);
        mark(cx, cz, cw, cd, Landmark::building);
    };

    for (int ix = -2; ix <= 2; ++ix)
        for (int iz = -2; iz <= 2; ++iz) {
            const auto begin = geometry_.vertices.size();
            Block b{render ? &geometry_ : nullptr, render ? &lamps_ : nullptr};
            b.downtown = true;
            const auto lampBegin = lamps_.size();
            const float x = ix * block, z = iz * block;
            const float x0 = ix == -2 ? -artExtent : x - half;
            const float x1 = ix == 2 ? artExtent : x + half;
            const float z0 = iz == -2 ? -artExtent : z - half;
            const float z1 = iz == 2 ? artExtent : z + half;
            const float bw = x1 - x0, bd = z1 - z0;
            const float cx = (x0 + x1) * .5F, cz = (z0 + z1) * .5F;
            const float y = row_grade(iz);
            b.floorY = iz == 2 ? -10.5F : (!ix && !iz ? -6.5F : y - .5F);
            const Color accent = ix < 0 ? amber : (ix > 0 ? mint : Color{.38F, .82F, .98F});

            // 1. Topographic floor, sunken cuts and inter-tier retaining cliffs/ramps.
            if (!ix && !iz) {
                // Split-level center: +4 m outer terrace (outside the +-46 x +-38 station
                // footprint), -6 m Subway CQC trench, +6 m Station deck, and enclosed bidirectional
                // stairwells.
                b.plane(cx, 4.F, (z0 - 38.F) * .5F, bw, -38.F - z0, asphalt, true);
                b.plane(cx, 4.F, (38.F + z1) * .5F, bw, z1 - 38.F, asphalt, true);
                for (float sz : {-1.F, 1.F}) {
                    b.plane((x0 - 46.F) * .5F, 4.F, sz * 27.F, -46.F - x0, 22.F, asphalt, true);
                    b.plane((46.F + x1) * .5F, 4.F, sz * 27.F, x1 - 46.F, 22.F, asphalt, true);
                }
                b.plane(0, -6.F, 0, 92.F, 32.F, coal, true);
                b.hull(0, -6.5F, 0, 96.F, .5F, 80.F);
                ramp_x(b, x0, -46.F, -16.F, 16.F, 4.F, -6.F, -6.2F, asphalt);
                ramp_x(b, 46.F, x1, -16.F, 16.F, -6.F, 4.F, -6.2F, asphalt);
                for (float sz : {-1.F, 1.F}) {
                    // Subway side walls (-6 m -> +4.9 m) with open stair portals at X = +-39.5 m.
                    const float wz = sz * 16.25F;
                    b.box(0, -6.F, wz, 75.F, 10.9F, .5F, stone, true);
                    for (float sx : {-1.F, 1.F}) {
                        b.box(sx * 58.5F, -6.F, wz, 34.F, 10.F, .5F, stone, true);
                        // Enclosed stairwell shaft from -6 m Subway floor up to +6 m Station deck.
                        for (float side : {-1.F, 1.F})
                            b.box(sx * 39.5F + side * 2.25F, -6.F, sz * 25.F, .5F, 11.F, 18.F,
                                  stone, true);
                        b.box(sx * 39.5F, -6.F, sz * 34.25F, 4.5F, 11.F, .5F, stone, true);
                        if (sz < 0)
                            ramp_z(b, sx * 39.5F - 2.F, sx * 39.5F + 2.F, -34.F, -16.F, 6.F, -6.F,
                                   -6.2F, chalk, true);
                        else
                            ramp_z(b, sx * 39.5F - 2.F, sx * 39.5F + 2.F, 16.F, 34.F, -6.F, 6.F,
                                   -6.2F, chalk, true);
                    }
                    wallrun_strip(b, {0, -2.8F, sz * 16.F}, -north * sz, 70.F, mint);
                }
                // Subway CQC cover pillars and ceiling lighting.
                for (float sx : {-16.F, 0.F, 16.F}) {
                    b.box(sx, -6.F, 0, 2.4F, 10.9F, 4.6F, iron, true);
                    b.bulb({sx, 4.4F, -7.F}, mint, .85F, 16.F);
                    b.bulb({sx, 4.4F, 7.F}, amber, .85F, 16.F);
                }
                // +6 m Station Deck spanning over the -6 m Subway, notched around all 4 stairwells.
                // Tile the deck without overlapping the center slab or stair portals.
                for (float sz : {-1.F, 1.F})
                    b.box(0, 4.9F, sz * 27.F, 75.F, 1.1F, 22.F, stone, true);
                b.box(0, 4.9F, 0, 92.F, 1.1F, 32.F, stone, true);
                for (float sx : {-1.F, 1.F}) {
                    for (float sz : {-1.F, 1.F}) {
                        b.box(sx * 43.75F, 4.9F, sz * 27.F, 4.5F, 1.1F, 22.F, stone, true);
                        b.box(sx * 39.5F, 4.9F, sz * 36.F, 4.F, 1.1F, 4.F, stone, true);
                    }
                }
                ramp_z(b, -13.F, 13.F, -52.F, -38.F, 4.F, 6.F, 4.F, stone);
                ramp_z(b, -13.F, 13.F, 38.F, 52.F, 6.F, 4.F, 4.F, stone);
                for (float sz : {-1.F, 1.F}) {
                    ramp_x(b, -64.F, -46.F, sz > 0 ? 18.F : -36.F, sz > 0 ? 36.F : -18.F, 4.F, 6.F,
                           4.F, stone);
                    ramp_x(b, 46.F, 64.F, sz > 0 ? 18.F : -36.F, sz > 0 ? 36.F : -18.F, 6.F, 4.F,
                           4.F, stone);
                }
                mark(0, 0, 92, 76, Landmark::park);
            } else if (iz == 2) {
                // South Foundry Basin (-6 m) cut by the -10 m Storm-Canal Wall-Run Trench.
                const float c0 = z - 13.F, c1 = z + 13.F;
                b.plane(cx, -6.F, (z0 + c0) * .5F, bw, c0 - z0, asphalt, true);
                b.plane(cx, -6.F, (c1 + z1) * .5F, bw, z1 - c1, asphalt, true);
                b.plane(cx, -10.F, z, bw, 26.F, coal, true);
                b.box(cx, -10.F, c0 - .25F, bw, 4.F, .5F, stone, true);
                b.box(cx, -10.F, c1 + .25F, bw, 4.F, .5F, stone, true);
                wallrun_strip(b, {cx, -7.4F, c0}, north, bw - 4.F, mint);
                wallrun_strip(b, {cx, -7.4F, c1}, -north, bw - 4.F, mint);
                mark(cx, z, bw, 26.F, Landmark::water);

                const float bridgeHalf = !ix ? city_layout::bridgeHalf : 13.F;
                b.box(x, -10.F, z, bridgeHalf * 2.F, 4.F, 26.6F, iron, true);
                b.plane(x, -5.97F, z, bridgeHalf * 2.F - 1.F, 26.F, asphalt);
                if (std::abs(ix) <= 1) {
                    ramp_x(b, x - bridgeHalf - 16.F, x - bridgeHalf, c0 + .4F, c1 - .4F, -10.F,
                           -6.F, -10.1F, stone);
                    ramp_x(b, x + bridgeHalf, x + bridgeHalf + 16.F, c0 + .4F, c1 - .4F, -6.F,
                           -10.F, -10.1F, stone);
                }
            } else {
                b.plane(cx, y, cz, bw, bd, asphalt, true);
            }

            // Inter-tier retaining cliff wall, 26 m Titan avenue ramp and twin Pilot cliff stairs.
            if (iz > -2) {
                const float yNorth = row_grade(iz - 1);
                const float drop = yNorth - y;
                ramp_z(b, x - 13.F, x + 13.F, z0, z0 + 24.F, yNorth, y, y, asphalt);
                const float leftW = (x - 13.F) - x0, rightW = x1 - (x + 13.F);
                if (leftW > .5F) {
                    b.box(x0 + leftW * .5F, y, z0 + .3F, leftW, drop, .6F, stone, true);
                    wallrun_strip(b, {x0 + leftW * .5F, y + drop * .55F, z0 + .6F}, north,
                                  leftW - 3.F, accent);
                }
                if (rightW > .5F) {
                    b.box(x1 - rightW * .5F, y, z0 + .3F, rightW, drop, .6F, stone, true);
                    wallrun_strip(b, {x1 - rightW * .5F, y + drop * .55F, z0 + .6F}, north,
                                  rightW - 3.F, accent);
                }
                for (float s : {-1.F, 1.F}) {
                    const float sx = x + s * 48.F;
                    if (sx - 2.8F > x0 && sx + 2.8F < x1)
                        ramp_z(b, sx - 2.8F, sx + 2.8F, z0, z0 + 14.F, yNorth, y, y, chalk, true);
                }
            }

            if (render)
                streets(b, ix, iz, x, y, z, x0, x1, z0, z1, accent);

            // 2. District-specific CQC interiors, 8 m Pilot bounce alleys and flush skyline towers.
            const unsigned seed = hash((ix + 11) * 7853 + (iz + 9) * 193);
            if (iz == -2) {
                if (!ix) {
                    // B: keep the three ramp axes open to full-size walkers.
                    b.box(0, 16.F, -306.F, 128.F, 4.F, 112.F, stone, true);
                    ramp_x(b, -78.F, -64.F, z - 8.F, z + 8.F, 16.F, 20.F, 16.F, stone);
                    ramp_x(b, 64.F, 78.F, z - 8.F, z + 8.F, 20.F, 16.F, 16.F, stone);
                    ramp_z(b, -8.F, 8.F, -250.F, -236.F, 20.F, 16.F, 16.F, stone);
                    mark(0, -306.F, 128.F, 112.F, Landmark::park);
                    cqc_lot(b, 0, -346.F, 20.F, 84.F, 22.F, 2, amber, seed + 1);
                    citadel_detail(b, z);
                    for (float s : {-1.F, 1.F})
                        for (float t : {-1.F, 1.F})
                            mark(s * 40.F, z + t * 20.F, 30.F, 18.F, Landmark::building);
                } else if (std::abs(ix) == 1) {
                    const float s = float(ix);
                    tower_lot(b, x + s * 44.F, -346.F, y, 42.F, 42.F, 18, seed + 7);
                    // Twin CQC Archive Halls separated by an 8 m E-W Pilot wall-run alley!
                    cqc_lot(b, x - s * 36.F, -352.F, y, 50.F, 26.F, 2, accent, seed + 11);
                    cqc_lot(b, x - s * 36.F, -318.F, y, 50.F, 26.F, 2, accent, seed + 13);
                    skywalk(b, {x - s * 36.F, y + 10.F, -339.F}, {x - s * 36.F, y + 10.F, -331.F},
                            4.2F, accent);
                    // Cliffside halls separated by an 8 m N-S Pilot wall-run alley!
                    cqc_lot(b, x - s * 36.F, -262.F, y, 50.F, 36.F, 3, accent, seed + 17);
                    cqc_lot(b, x + s * 39.F, -262.F, y, 42.F, 36.F, 2, accent, seed + 19);
                } else {
                    const float s = ix < 0 ? -1.F : 1.F;
                    tower_lot(b, x + s * 46.F, -352.F, y, 42.F, 40.F, 14, seed + 23);
                    cqc_lot(b, x - s * 34.F, -260.F, y, 48.F, 36.F, 2, accent, seed + 29);
                }
            } else if (iz == -1) {
                if (!ix) {
                    for (float s : {-1.F, 1.F}) {
                        octagon_tower(b, s * 46.F, z - 44.F, y, 18.5F, 15, s < 0 ? amber : mint,
                                      seed + (s > 0 ? 31 : 37));
                        mark(s * 46.F, z - 44.F, 37.F, 37.F, Landmark::building);
                        cqc_lot(b, s * 39.F, z + 43.F, y, 48.F, 36.F, 3, s < 0 ? amber : mint,
                                seed + (s > 0 ? 41 : 43));
                    }
                } else if (std::abs(ix) == 1) {
                    const float s = float(ix);
                    tower_lot(b, x + s * 43.F, z - 44.F, y, 42.F, 40.F, 22, seed + 47);
                    cqc_lot(b, x - s * 36.F, z - 44.F, y, 50.F, 38.F, 3, accent, seed + 53);
                    // South pair split by an 8 m N-S Pilot alley feeding Flags A & E!
                    cqc_lot(b, x - s * 36.F, z + 43.F, y, 50.F, 36.F, 2, accent, seed + 59);
                    cqc_lot(b, x + s * 39.F, z + 43.F, y, 42.F, 36.F, 3, accent, seed + 61);
                } else {
                    const float s = ix < 0 ? -1.F : 1.F;
                    tower_lot(b, x + s * 45.F, z - 44.F, y, 42.F, 40.F, 13, seed + 67);
                    cqc_lot(b, x - s * 36.F, z + 43.F, y, 48.F, 36.F, 2, accent, seed + 71);
                }
                // Symmetrical Dual-Station +22 m Skyrail Viaduct across Midtown!
                downtown_viaduct(b, x, z, y, std::abs(ix) == 1);
                mark(x, z, block, 10.F, Landmark::rail);
            } else if (iz == 0) {
                if (!ix) {
                    // C remains on the concourse between the original two station wings.
                    for (float sz : {-1.F, 1.F}) {
                        cqc_lot(b, 0, sz * 27.F, 6.F, 68.F, 18.F, 2, mint,
                                seed + (sz > 0 ? 73 : 79));
                    }
                    headquarters(b);
                    mark(0, city_layout::hq::center, 84.F, 35.2F, Landmark::building);
                    for (float sx : {-24.F, 24.F})
                        for (float sz : {-16.F, 16.F})
                            b.box(sx, 6.F, sz, 1.1F, 10.F, 1.1F, iron, true);
                    for (float sx : {-18.F, 18.F})
                        for (float sz : {-11.F, 11.F})
                            b.box(sx, 6.F, sz, 5.2F, 1.85F, 1.2F, stone, true);
                    b.bulb({0, 15.4F, 0}, foam, 1.8F, 24.F);
                } else if (std::abs(ix) == 1) {
                    const float s = float(ix);
                    // Flags A & E (-175 / +175, +4, 0): Enclosed Exchange CQC Halls!
                    const float fx = s * 182.F;
                    cqc_lot(b, fx, -34.F, y, 50.F, 24.F, 2, accent, seed + 83);
                    cqc_lot(b, fx, 34.F, y, 50.F, 24.F, 2, accent, seed + 89);
                    skywalk(b, {fx, y + 10.F, -22.F}, {fx, y + 10.F, 22.F}, 4.2F, accent);
                    for (float sz : {-1.F, 1.F})
                        b.box(s * 196.F, y, sz * 8.F, 2.2F, 2.4F, 6.5F, iron, true);
                    mark(s * 175.F, 0, 40.F, 42.F, Landmark::park);

                    // Inner Rift pair: Landmark 26F Flush Beacon Spire + 3F CQC Lofts + 8 m alley!
                    const float innerX = x + (-s) * 44.F;
                    tower_lot(b, innerX, -42.F, y, 42.F, 42.F, 26, seed + 97, true);
                    cqc_lot(b, innerX, 42.F, y, 42.F, 42.F, 3, accent, seed + 101);
                } else {
                    const float s = ix < 0 ? -1.F : 1.F;
                    cqc_lot(b, x - s * 34.F, -42.F, y, 44.F, 38.F, 3, accent, seed + 103);
                    cqc_lot(b, x - s * 34.F, 42.F, y, 44.F, 38.F, 3, accent, seed + 107);
                    tower_lot(b, x + s * 46.F, -44.F, y, 40.F, 38.F, 11, seed + 109);
                    tower_lot(b, x + s * 46.F, 44.F, y, 40.F, 38.F, 11, seed + 113);
                }
            } else if (iz == 1) {
                // CQC Market Quarter (0 m): Twin Bazaar CQC Halls split by 8 m Wall-Run Alleys!
                if (!ix) {
                    for (float sx : {-1.F, 1.F}) {
                        for (float sz : {-1.F, 1.F}) {
                            const float qx = sx * 42.F, qz = z + sz * 42.F;
                            cqc_lot(b, qx, qz - 15.F, y, 48.F, 22.F, 2, sx < 0 ? amber : mint,
                                    seed + int((sx + 2) * 17 + (sz + 2) * 7));
                            cqc_lot(b, qx, qz + 15.F, y, 48.F, 22.F, 2, sx < 0 ? amber : mint,
                                    seed + int((sx + 2) * 23 + (sz + 2) * 11));
                            skywalk(b, {qx, y + 10.F, qz - 4.F}, {qx, y + 10.F, qz + 4.F}, 4.F,
                                    sx < 0 ? amber : mint);
                        }
                    }
                    skywalk(b, {-18.F, y + 10.F, z - 27.F}, {18.F, y + 10.F, z - 27.F}, 4.4F, foam);
                    skywalk(b, {-18.F, y + 10.F, z + 27.F}, {18.F, y + 10.F, z + 27.F}, 4.4F, foam);
                } else if (std::abs(ix) == 1) {
                    const float s = float(ix);
                    // Inner quadrants: 4 Bazaar CQC halls separated by 8 m E-W bounce alleys!
                    for (float sz : {-1.F, 1.F}) {
                        const float qx = x - s * 36.F, qz = z + sz * 42.F;
                        cqc_lot(b, qx, qz - 15.F, y, 50.F, 22.F, 2, accent,
                                seed + (sz > 0 ? 127 : 131));
                        cqc_lot(b, qx, qz + 15.F, y, 50.F, 22.F, 2, accent,
                                seed + (sz > 0 ? 137 : 139));
                        skywalk(b, {qx, y + 10.F, qz - 4.F}, {qx, y + 10.F, qz + 4.F}, 4.F, accent);
                    }
                    // Outer quadrants: 17F Flush Tower + 3F Canal-Rim CQC Hall + 8 m N-S alley!
                    tower_lot(b, x + s * 41.F, z - 42.F, y, 42.F, 40.F, 17, seed + 149);
                    cqc_lot(b, x + s * 41.F, z + 42.F, y, 42.F, 38.F, 3, accent, seed + 151);
                } else {
                    const float s = ix < 0 ? -1.F : 1.F;
                    tower_lot(b, x + s * 45.F, z - 42.F, y, 42.F, 40.F, 11, seed + 157);
                    cqc_lot(b, x - s * 36.F, z + 42.F, y, 48.F, 36.F, 2, accent, seed + 163);
                }
            } else {
                // South Foundry Basin and the canal tower.
                if (!ix) {
                    // Keep both ends of the atrium open, and leave a service lane
                    // between the two flanking annexes and the canal podium.
                    for (float s : {-1.F, 1.F}) {
                        cqc_lot(b, s * 41.F, z + 59.F, y, 38.F, 25.F, 2, s < 0 ? amber : mint,
                                seed + (s > 0 ? 167 : 173));
                        for (int k = 0; k < 2; ++k)
                            container(b, s * (28.F + 17.F * k), y, z - 44.F, seed + k + int(s + 3));
                    }
                    canal_tower(b, z);
                    mark(0, z, 96.F, 72.F, Landmark::building);
                } else if (std::abs(ix) == 1) {
                    const float s = float(ix);
                    cqc_lot(b, x - s * 36.F, z - 42.F, y, 50.F, 32.F, 2, accent, seed + 181, true);
                    for (int row = 0; row < 2; ++row)
                        container(b, x + s * 40.F, y, z - 46.F + row * 8.F, seed + row * 19);
                    cqc_lot(b, x - s * 36.F, z + 44.F, y, 50.F, 36.F, 2, accent, seed + 191);
                    octagon_tower(b, x + s * 42.F, z + 44.F, y, 17.5F, 10, accent, seed + 193);
                    mark(x + s * 42.F, z + 44.F, 35.F, 35.F, Landmark::building);
                    // Upper Pilot truss overpass (+3 m) spanning the -10 m Storm-Canal!
                    skywalk(b, {x, 3.F, z - 24.F}, {x, 3.F, z + 24.F}, 4.8F, accent);
                    for (float sz : {-1.F, 1.F})
                        ramp_z(b, x - 2.2F, x + 2.2F, sz < 0 ? z - 42.F : z + 24.F,
                               sz < 0 ? z - 24.F : z + 42.F, sz < 0 ? y : 3.F, sz < 0 ? 3.F : y, y,
                               iron);
                } else {
                    const float s = ix < 0 ? -1.F : 1.F;
                    cqc_lot(b, x - s * 34.F, z - 42.F, y, 48.F, 32.F, 2, accent, seed + 197, true);
                    tower_lot(b, x + s * 45.F, z + 44.F, y, 42.F, 40.F, 12, seed + 199);
                }
            }
            if (render) {
                if (iz == 2)
                    lock_detail(b, x, z, x0, x1, ix == 0);
                if (!ix && !iz)
                    station_detail(b);
                if (iz != 2 && (ix || iz == 1 || iz == -1))
                    avenue_trees(b, x, y, z, seed);
            }
            // Fill out the outer blocks beyond the compressed road grid.
            // Keep the avenues, retaining ramps and canal clear at the edges.
            for (float side : {-1.F, 1.F}) {
                if (std::abs(ix) == 2)
                    tower_lot(b, ix * 212.F, z + side * 42.F, y, 48.F, 36.F,
                              7 + int(seed % 8), seed + (side > 0 ? 211 : 223));
                if (std::abs(iz) == 2)
                    tower_lot(b, x + side * 41.F, iz * 212.F, y, 44.F, 46.F,
                              6 + int(seed % 7), seed + (side > 0 ? 227 : 229));
            }
            if (std::abs(ix) == 2 && std::abs(iz) == 2)
                tower_lot(b, ix * 212.F, iz * 212.F, y, 52.F, 52.F, 18, seed + 233);
            scale_downtown(b, begin, lampBegin);
            finish(b, *this, sections_, begin, ix, iz);
        }
    // Transparent glazing has its own upload range. Build the collision
    // panes on the host too, using the same horizontal scale as the tower.
    {
        const auto begin = geometry_.vertices.size();
        Block windows{render ? &geometry_ : nullptr, render ? &lamps_ : nullptr};
        headquarters_glass(windows);
        scale_downtown(windows, begin, lamps_.size());
        finish(windows, *this, sections_, begin, 7, 0);
    }
    if (!render)
        return;
    // Continue the skyline well beyond the flight boundary, matching each row's terrace height.
    for (int ix = -6; ix <= 6; ++ix)
        for (int iz = -6; iz <= 6; ++iz) {
            if (std::abs(ix) <= 2 && std::abs(iz) <= 2)
                continue;
            const auto begin = geometry_.vertices.size();
            Block b{&geometry_, &lamps_};
            constexpr float span = downtownExtent / 2.5F;
            const float x = ix * span, z = iz * span;
            const float base = row_grade(std::clamp(iz, -2, 2)) - .10F;
            b.floorY = base - .5F;
            b.plane(x, base, z, span, span, asphalt);
            b.plane(x, base + .02F, z, span, 16, coal);
            b.plane(x, base + .03F, z, 16, span, coal);
            for (float side : {-1.F, 1.F})
                for (float sign : {-1.F, 1.F}) {
                    const auto seed = hash(277 * (ix + 10) + 19 * (iz + 7) + int(side * 7 + sign));
                    const float a = x + side * 38.F, c = z + sign * 38.F;
                    const float height = 14.F + float(seed % 78);
                    const float width = 29.F + float((seed >> 7) % 15);
                    const Color tintColor =
                        (seed & 1) ? Color{.42F, .70F, .96F} : Color{.97F, .64F, .28F};
                    b.box(a, base - .02F, c, width, height, width, seed % 3 ? glass : iron);
                    const auto dir = std::abs(x) > std::abs(z) ? east * (ix < 0 ? 1.F : -1.F)
                                                               : north * (iz < 0 ? 1.F : -1.F);
                    if (std::max(std::abs(ix), std::abs(iz)) == 3) {
                        skyline_detail(b, {a, base, c}, dir, width, height, tintColor, seed);
                    } else {
                        b.box(a, base + height - .02F, c, 12, 3, 14, coal);
                        b.bulb({a, base + height + 3.4F, c}, vermilion, .87F, 0,
                               Block::Kind::beacon);
                    }
                    for (int j = 1; j * 7.F < height; ++j) {
                        const Vec3 center{a, base + j * 7.F, c};
                        const auto face = center + dir * (width * .5F + .24F);
                        b.panel(face, dir, width - 3, 2, iron, stone);
                        if (hash(seed + j) % 4)
                            b.glow(face + dir * .12F, dir, width - 3, 2, tintColor,
                                   Block::Kind::window);
                    }
                    b.bulb({x + side * 6, base + 5, c}, tintColor, 1.1F);
                }
            finish(b, *this, sections_, begin, ix, iz);
        }
}

void Arena::build_city(bool render) {
    constexpr int edge = grid / 2;
    if (render)
        geometry_.vertices.reserve(2800000);
    const auto mark = [&](float x, float z, float w, float d, Landmark kind) {
        if (render)
            footprints_.push_back({x, z, w, d, kind});
    };
    mark((quay - extent) * .5F, 0, extent + quay, 2 * extent, Landmark::water);
    for (int ix = -edge; ix <= edge; ++ix)
        for (int iz = -edge; iz <= edge; ++iz) {
            const auto begin = geometry_.vertices.size();
            Block tile{render ? &geometry_ : nullptr, render ? &lamps_ : nullptr};
            const float x = ix * block, z = iz * block;
            if (ix == -edge) {
                channel(tile, z);
                harbor(tile, z, iz);
                mark(-561, z, 184, 78, Landmark::pier);
                if (iz % 3)
                    mark(-553, z + 56, 128, 22, Landmark::building);
                if (std::abs(iz) <= 3)
                    mark(-638, z, 13, block, Landmark::rail);
                else {
                    const auto span = half - 10;
                    mark(-638, z + (iz > 0 ? -1.F : 1.F) * (10 + span * .5F), 13, span,
                         Landmark::rail);
                }
            } else {
                const float left = std::max(quay, x - half);
                tile.plane((left + x + half) * .5F, 0, z, x + half - left, block, asphalt, true);
                road(tile, x, z, ix, iz);
                for (int sx : {-1, 1})
                    for (int sz : {-1, 1}) {
                        if (ix * 2 + sx == 5 && iz * 2 + sz == 1) {
                            if (ix == 2 && iz == 0) {
                                stadium(tile);
                                mark(stadiumX, stadiumZ, 103, 122, Landmark::park);
                            }
                            continue;
                        }
                        if (ix == -3 && sx < 0)
                            continue;
                        const unsigned seed = hash((ix + 9) * 2371 + (iz + 6) * 17 + sx * 7 + sz);
                        const float a = x + sx * 44.F, c = z + sz * 44.F;
                        const bool beacon = ix == 0 && iz == -1 && sx == -1 && sz == -1;
                        const bool central = std::abs(a) < 220 && c < 82 && c > -400;
                        if (ix == -3 && ((iz == 0 && sz == -1) || (iz == -1 && sz == 1))) {
                            if (iz == 0) {
                                promenade(tile);
                                mark(-414, -half, 53, 111, Landmark::park);
                            }
                            continue;
                        }
                        if (a < -285.F) {
                            industry(tile, a, c, seed);
                            mark(a, c, seed % 3 ? 48.F : 40.F, seed % 3 ? 43.F : 40.F,
                                 Landmark::building);
                            continue;
                        }
                        const bool link =
                            sz < 0 && ((ix == 1 && (iz == 0 || iz == -2)) || (ix == 0 && iz == -2));
                        const bool gateway = ix == 0 && iz == 0 && sz == -1;
                        if (!beacon && !link && !gateway &&
                            (seed % 11 == 0 || (a > 400 && seed % 4 == 0) ||
                             (ix == 0 && iz == 0 && sx == 1 && sz == 1))) {
                            plaza(tile, a, c, seed);
                            mark(a, c, 53, 53, Landmark::park);
                            continue;
                        }
                        const int floors =
                            beacon    ? 40
                            : gateway ? (sx > 0 ? 21 : 16)
                            : central ? 12 + seed % 20
                                      : (a > 400 || c > 265 ? 2 + seed % 5 : 4 + seed % 11);
                        const float w = 38.F + (seed >> 6) % 10, d = 37.F + (seed >> 10) % 11;
                        auto style = Crown::flat;
                        if (beacon)
                            style = Crown::beacon;
                        else if (gateway)
                            style = sx > 0 ? Crown::round : Crown::garden;
                        else if (!link && floors >= 11) {
                            switch ((seed >> 13) % 7) {
                            case 0:
                            case 1:
                                style = Crown::garden;
                                break;
                            case 2:
                                style = Crown::round;
                                break;
                            }
                        }
                        building(tile, a, c, w, d, floors, seed, style);
                        mark(a, c, w, d, Landmark::building);
                    }
                if (ix == -1) {
                    viaduct(tile, x, z, false, iz % 3 == 0, iz % 3 == 0);
                    mark(x, z, 10, block, Landmark::rail);
                }
                if (iz == 1 && ix >= -2) {
                    viaduct(tile, x, z, true, ix == 1 || ix == -2, ix == 1 || ix == -2);
                    mark(x, z, block, 10, Landmark::rail);
                }
                if (ix == 1 && (iz == 0 || iz == -2))
                    skybridge(tile, x, z - 44, 21.8F, 64);
                if (ix == 0 && iz == -2)
                    skybridge(tile, x, z - 44, 38.F, 64);
            }
            finish(tile, *this, sections_, begin, ix, iz);
        }
    if (render) {
        const auto begin = geometry_.vertices.size();
        Block coast{&geometry_};
        horizon(coast);
        finish(coast, *this, sections_, begin, edge + 1, 0);
        const auto surface = geometry_.vertices.size();
        tide(coast);
        finish(coast, *this, sections_, surface, edge + 2, 0);
    }
}
} // namespace bittitan
