#include "breakers.hpp"
#include "map_geometry.hpp"

namespace bittitan {
using namespace map_geometry;

// Breakers. Retired survey works and salvage yards in a Martian basalt cut.
namespace {
namespace breakers_map {
constexpr Color rust{.59F, .215F, .115F}, sand{.80F, .49F, .31F}, oxide{.36F, .15F, .105F},
    pump{1.F, .54F, .085F}, scrap{.09F, .73F, .75F}, enamel{.78F, .79F, .70F},
    graphite{.105F, .126F, .145F}, steel{.285F, .32F, .345F};
constexpr std::array sides{-1.F, 1.F};

// Corrugated freight modules double as jump steps and wall-running surfaces.
void freight(Block &b, float x, float z, Color paint, float y = 0.F, float h = 3.F) {
    b.box(x, y, z, 8.F, h, 3.F, paint, true);
    for (float side : sides) {
        const float face = z + side * 1.51F;
        for (int i = -6; i <= 6; ++i)
            b.box(x + float(i) * .56F, y + .15F, face, .13F, h - .3F, .055F, tint(paint, .73F));
        for (float end : sides) {
            b.box(x + end * 3.88F, y, face, .21F, h + .02F, .13F, graphite);
            b.box(x + side * 4.025F, y + .1F, z + end * .86F, .08F, h - .2F, .09F, stone);
        }
        for (float edge : {.04F, h - .13F})
            b.box(x, y + edge, face, 7.9F, .11F, .1F, steel);
        b.box(x + 2.84F, y + h * .41F, face + side * .04F, 1.1F, h * .33F, .08F, enamel);
        b.box(x + 2.84F, y + h * .52F, face + side * .09F, .8F, .08F, .025F, graphite);
    }
}

void vessel(Block &b, float x, float z, float r, float h, Color paint) {
    b.drum({x, 0, z}, r, h, paint, true, 20);
    for (float y : {.12F, h * .32F, h * .78F, h - .22F})
        b.drum({x, y, z}, r + .06F, .16F, steel, false, 20);
    b.drum({x, h * .65F, z}, r + .04F, .38F, enamel, false, 20);
    b.drum({x, h, z}, r * .64F, .2F, graphite);
    b.drum({x, h + .2F, z}, r * .41F, .08F, stone);
    for (float side : sides)
        b.bulb({x, h * .72F, z + side * (r + .1F)}, paint, .15F, 4.F);
}

using breakers::at;

// Rotate a building as a single unit, including its motor collision, gun
// sightlines and light fixtures. Local +X runs left on the survey, +Z down.
class LocalFrame {
    Block &block;
    const size_t firstVertex, firstSolid, firstLight;
    const Vec3 origin;
    const float c, s;

    Vec3 rotate(Vec3 p) const {
        return {c * p.x + s * p.z, p.y, c * p.z - s * p.x};
    }

  public:
    LocalFrame(Block &b, Vec3 center, float radians)
        : block(b), firstVertex(b.draw->vertices.size()),
          firstSolid(b.shape.collisionVertices.size()), firstLight(b.lights->size()),
          origin(center), c(std::cos(radians)), s(std::sin(radians)) {}
    LocalFrame(Block &b, float u, float v, float degrees)
        : LocalFrame(b, breakers::on_ground(u, v),
                     degrees * std::numbers::pi_v<float> / 180.F) {}
    LocalFrame(const LocalFrame &) = delete;
    ~LocalFrame() {
        for (auto &v : std::span(block.draw->vertices).subspan(firstVertex)) {
            v.position = origin + rotate(v.position);
            v.normal = rotate(v.normal);
        }
        for (auto &p : std::span(block.shape.collisionVertices).subspan(firstSolid))
            p = origin + rotate(p);
        for (auto &light : std::span(*block.lights).subspan(firstLight)) {
            light.center = origin + rotate(light.center);
            light.normal = rotate(light.normal);
        }
    }
};

#include "breakers_facilities.inc"
#include "breakers_range.inc"
#include "breakers_cover.inc"

void retaining_wall(Block &b) {
    Vec3 a = breakers::perimeter.back();
    int index = 0;
    for (const auto end : breakers::perimeter) {
        const auto delta = end - a;
        const float run = length(delta);
        const int panels = 1 + int(run / 4.5F);
        const float spacing = run / float(panels);
        for (int panel = 0; panel < panels; ++panel) {
            auto center = lerp(a, end, (float(panel) + .5F) / float(panels));
            center.y = breakers::ground(center.x, center.z);
            LocalFrame frame{b, center, std::atan2(delta.z, -delta.x)};
            // The inside edge is on the survey line. Extend adjoining panels
            // slightly to close seams around the sawtooth edge of the range.
            const float h = 4.25F + float((index++ / 4) % 3) * .58F;
            b.box(0, -1.4F, -.32F, spacing + .32F, h + 1.4F, .64F, oxide, true);
            b.box(0, .25F, .015F, spacing, .64F, .09F, rust);
            b.box(0, h - .29F, -.25F, spacing + .4F, .29F, .77F, sand);
            b.box(0, h - .68F, 0, spacing, .11F, .08F, pump);
            const float x = 0;
            b.box(x, 1.1F, 0, spacing * .94F, h - 2.05F, .055F, tint(rust, .83F));
            b.box(x, 1.16F, .03F, spacing * .9F, h - 2.18F, .04F, oxide);
            b.box(x - spacing * .5F, 0, .01F, .22F, h + .18F, .26F, iron);
            if (index % 3 == 0) {
                b.box(x, h - 1.45F, .06F, spacing * .76F, .27F, .1F, graphite);
                b.box(x, h - 1.38F, .11F, spacing * .61F, .1F, .05F, amber);
                b.bulb({x, h - 1.35F, .16F}, amber, .1F, 3.F);
            }
        }
        a = end;
    }
}

// Use the same one-metre triangles for the ground, its shading and motor
// collision. Narrow paint stripes sample the surface at regular intervals.
struct Road {
    Vec3 a, b;
    float width;
    Color paint;
};
constexpr std::array roads{
    Road{at(139, 42), at(138, 85), 8.F, enamel},
    Road{at(138, 85), at(113, 149), 9.F, enamel},
    Road{at(113, 149), at(134, 213), 8.F, enamel},
    Road{at(134, 213), at(129, 245), 6.F, enamel},
    Road{at(129, 245), at(162, 280), 6.F, enamel},
    Road{at(74, 163), at(73, 204), 4.9F, pump},
    Road{at(73, 204), at(88, 247), 6.F, pump},
    Road{at(245, 178), at(247, 196), 7.F, scrap},
    Road{at(247, 196), at(282, 210), 6.F, scrap},
    Road{at(285, 210), at(287, 271), 8.F, scrap}};

void road_marks(Block &b, const Road &r) {
    const auto along = normalized(r.b - r.a), across = cross(up, along);
    const auto run = length(r.b - r.a);
    for (float side : sides) {
        const auto point = [&](float t, float offset) {
            auto p = r.a + along * t + across * (side * (r.width * .5F - .4F) + offset);
            p.y = breakers::ground(p.x, p.z) + .025F;
            return p;
        };
        for (int i = 0; float(i) * .33F < run; ++i) {
            const float t = float(i) * .33F, end = std::min(t + .33F, run);
            const float w = i % 9 == 0 ? .104F : .062F;
            const auto paint = i % 9 < 2 ? tint(r.paint, .57F) : r.paint;
            b.quad(point(t, -w), point(end, -w), point(end, w), point(t, w), paint, paint);
        }
    }
}

void yard(Block &b) {
    constexpr int reach = 78, edge = reach * 2 + 1;
    auto &mesh = b.shape;
    mesh.collisionVertices.reserve(edge * edge);
    std::vector<Color> colors;
    colors.reserve(edge * edge);
    for (int row = -reach; row <= reach; ++row)
        for (int col = -reach; col <= reach; ++col) {
            const float x = float(col), z = float(row);
            const auto y = breakers::vertex_height(x, z);
            mesh.collisionVertices.push_back({x, y, z});
            const auto seed = hash(unsigned((row + reach) * edge + col + reach));
            float shoulder = 100.F;
            for (const auto &r : roads) {
                const auto axis = r.b - r.a, p = Vec3{x, 0, z} - r.a;
                const auto delta = p - axis * std::clamp(dot(p, axis) / lengthSquared(axis), 0.F, 1.F);
                shoulder = std::min(shoulder, std::sqrt(lengthSquared(delta)) - r.width * .5F);
            }
            const float grit = float(seed % 1000) / 1000.F;
            const auto soil = mix(sand, rust, .23F + .11F * std::sin(x * .48F + z * .3F));
            const auto track = mix(stone, steel, .52F + grit * .23F);
            const auto surface = mix(track, soil, std::clamp(.47F + shoulder * .92F, 0.F, 1.F));
            colors.push_back(tint(surface, .89F + .19F * grit));
        }
    const auto triangle = [&](unsigned a, unsigned c, unsigned d) {
        const auto &p = mesh.collisionVertices;
        const auto n = normalized(cross(p[c] - p[a], p[d] - p[a]));
        mesh.collisionIndices.insert(mesh.collisionIndices.end(), {a, c, d});
        for (const auto k : {a, c, d})
            b.draw->vertices.push_back({p[k], n, colors[k]});
    };
    for (int row = 0; row < edge - 1; ++row)
        for (int col = 0; col < edge - 1; ++col) {
            const unsigned i = unsigned(row * edge + col);
            triangle(i, i + edge, i + edge + 1);
            triangle(i, i + edge + 1, i + 1);
        }
    for (const auto &r : roads)
        road_marks(b, r);
}

// Chipped basalt escarpments, with broad ledges for wall runs and a flat
// summit. The polygon winds clockwise in survey space. Top faces share
// the identical rim with the collision mesh.
template <size_t N>
void outcrop(Block &b, Vec3 center, const std::array<Vec3, N> &rim, float h) {
    const auto layer = [&](size_t i, float scale, float y) {
        return center + (rim[i] - center) * scale + up * y;
    };
    for (size_t i = 0; i < N; ++i) {
        const size_t j = (i + 1) % N;
        const float gain = .72F + .041F * float(hash(unsigned(i)) % 9);
        const auto low = tint(oxide, gain), high = tint(rust, gain);
        const float lip = h * .76F;
        const auto a = layer(i, .84F, h), c = layer(j, .84F, h);
        b.quad(rim[i] - up * 4.F, rim[j] - up * 4.F, layer(j, 1.F, lip), layer(i, 1.F, lip),
               low, high, true);
        b.quad(layer(i, 1.F, lip), layer(j, 1.F, lip), layer(j, .95F, lip + .2F),
               layer(i, .95F, lip + .2F), high, sand, true);
        b.quad(layer(i, .95F, lip + .2F), layer(j, .95F, lip + .2F), c, a, high, low, true);
        const auto hub = center + up * h;
        const auto k = unsigned(b.shape.collisionVertices.size());
        b.shape.collisionVertices.insert(b.shape.collisionVertices.end(), {hub, a, c});
        b.shape.collisionIndices.insert(b.shape.collisionIndices.end(), {k, k + 1, k + 2});
        for (auto p : {hub, a, c})
            b.draw->vertices.push_back({p, up, mix(rust, sand, .34F)});
    }
}

void ridge(Block &b) {
    outcrop(b, at(207, 185),
            std::array{at(175, 170), at(182, 155), at(194, 161), at(200, 152), at(209, 147),
                       at(215, 149), at(229, 167), at(233, 177), at(233, 203), at(223, 216),
                       at(209, 216), at(203, 211), at(195, 212), at(194, 203), at(181, 197)},
            8.8F);
    outcrop(b, at(202, 253),
            std::array{at(177, 235), at(191, 237), at(204, 236), at(214, 239), at(222, 245),
                       at(231, 246), at(230, 266), at(202, 268), at(193, 261), at(177, 261)},
            4.4F);
}

// A pair of opposing stair flights rises inside the survey tower. The open
// cab has a waist-high sill and sightlines down both sides of the road.
void tower(Block &b) {
    LocalFrame placement{b, 174.F, 194.F, 25.F};
    constexpr float landing = 3.6F, deck = 7.2F;
    for (float side : sides) {
        for (float end : sides) {
            const float x = side * 5.15F, z = end * 3.18F;
            b.box(x, 0, z, .48F, 11.2F, .48F, iron, true);
            b.box(x, 0, z, .69F, 1.24F, .69F, rust);
            b.box(x, 1.24F, z, .65F, .24F, .65F, pump);
        }
        b.box(0, 0, side * 3.25F, 10.4F, 1.3F, .26F, steel, true);
        b.bar({-5, 1, side * 3.25F}, {5, deck, side * 3.25F}, .26F, steel, true);
        b.bar({5, 1, side * 3.25F}, {-5, deck, side * 3.25F}, .26F, steel, true);
    }
    ramp_x(b, -2.5F, 4.6F, -2.94F, -.06F, landing, 0, 0, iron);
    b.box(-3.9F, 0, 0, 2.8F, landing, 6.F, iron, true);
    // Keep the space below the return flight open.
    b.quad({-2.5F, landing, 2.98F}, {3.F, deck, 2.98F}, {3.F, deck, 0},
           {-2.5F, landing, 0}, steel, steel, true);
    for (int i = 0; i < 18; ++i) {
        const float t = (float(i) + .5F) / 18.F;
        b.box(4.6F - 7.1F * t, landing * t, -1.5F, .39F, .09F, 2.85F, pump);
        b.box(-2.5F + 5.5F * t, landing * (1.F + t), 1.49F, .3F, .09F, 2.98F, pump);
    }
    b.box(0, deck - .28F, -1.65F, 11.4F, .28F, 3.36F, iron, true);
    b.box(4.35F, deck - .28F, 1.7F, 2.7F, .28F, 3.4F, iron, true);
    b.box(0, deck, -3.31F, 11.4F, 1.02F, .27F, rust, true);
    b.box(0, deck, 3.31F, 11.4F, 1.02F, .27F, rust, true);
    for (float side : sides) {
        b.box(side * 5.55F, deck, 0, .27F, 1.02F, 6.65F, pump, true);
        b.box(0, deck + .85F, side * 3.31F, 11.4F, .17F, .35F, pump);
        b.box(0, deck - .36F, side * 3.3F, 11.5F, .42F, .31F, steel);
        b.bulb({side * 4.9F, 10.52F, -3.F}, amber, .17F, 6.F);
    }
    b.box(0, 10.84F, 0, 11.9F, .43F, 7.6F, graphite, true);
    b.box(0, 11.27F, 0, 12.F, .16F, 7.69F, pump);
    b.box(0, 11.43F, 0, 10.4F, .29F, 6.1F, steel, true);
    b.drum({-3.F, 11.72F, 0}, .71F, 1.F, iron);
    b.drum({-3.F, 12.72F, 0}, .49F, .42F, vermilion);
    b.bulb({-3.F, 13.15F, 0}, vermilion, .42F, 7.F);
}

void salvage(Block &b) {
    // The irregular east building has two through routes. A short covered
    // passage behind the southern outcrop brings pilots out right beside B.
    {
        LocalFrame placement{b, 251.F, 235.F, 0.F};
        const buildings::Cladding wall{b, 0, 5.65F, steel, scrap};
        wall.wall(true, -9.8F, -7.9F, 8.F, {{-5.8F, -1.5F}, {3.F, 6.5F, 1.F}});
        wall.wall(true, 9.8F, -7.9F, 8.F, {{-3.9F, .7F}, {4.F, 7.2F}});
        wall.wall(false, -8.F, -10, -5, {});
        wall.wall(false, 8.F, -10, 10, {{-3.F, 2.5F, 0, 4.F}});
        buildings::roof(b, 0, 5.65F, 0, 20.F, 16.F, scrap);
        wall.wall(false, -15.8F, -5, 10, {{-.6F, 4.7F, 0, 4.F}});
        wall.wall(true, -5.F, -15.8F, -7.9F, {{-14.F, -10.F, .96F}});
        wall.wall(true, 9.8F, -15.8F, -7.9F, {});
        buildings::roof(b, 2.5F, 5.65F, -12.F, 15.4F, 8.F, scrap);
        buildings::air_unit(b, 5.F, 5.98F, -10.F);
        buildings::workbench(b, -5.5F, 0, 5.83F, scrap);
        vessel(b, 6.8F, 3.1F, 1.38F, 4.2F, rust);
        for (float x : {-4.F, 4.F}) {
            b.box(x, 5.23F, 0, .27F, .31F, 15.9F, iron);
            b.box(x, 5.1F, 0, .22F, .13F, 6.7F, ice);
            b.bulb({x, 4.9F, 0}, ice, .2F, 7.F);
        }
        // Canopy across the east exit. Keep a full-width gap at ground level.
        b.box(-2.2F, 4.F, 12.2F, 8.65F, .45F, 8.5F, scrap, true);
        for (float x : {-6.2F, 1.84F})
            b.box(x, 0, 16.F, .44F, 4.F, .44F, graphite, true);
        for (int i = 0; i < 6; ++i)
            b.box(-2.2F, 4.45F, 8.5F + float(i) * 1.45F, 8.65F, .1F, .21F, iron);
        b.box(12.F, 0, -6.6F, 4.8F, 2.95F, 5.8F, steel, true);
        b.box(12.F, 2.95F, -6.6F, 4.95F, .26F, 5.88F, scrap);
    }
    {
        LocalFrame placement{b, 249.5F, 158.5F, 0.F};
        b.box(0, 0, 0, 7.6F, 5.8F, 10.6F, rust, true);
        buildings::roof(b, 0, 5.8F, 0, 8.F, 11.F, enamel);
        for (float z : {-3.F, 0.F, 3.F})
            b.box(3.86F, .3F, z, .17F, 5.4F, .47F, graphite);
    }
    {
        LocalFrame placement{b, 159.5F, 229.5F, 15.F};
        for (float side : sides) {
            freight(b, side * 5.F, -2.3F, side < 0 ? scrap : rust);
            freight(b, side * 5.F, 1.35F, side < 0 ? rust : enamel);
        }
        freight(b, -5.F, 1.35F, graphite, 3.F);
        // The grate between the two rows can be entered from either end.
        b.box(0, 3.2F, -.4F, 3.F, .19F, 7.15F, steel, true);
    }
    {
        LocalFrame placement{b, 142.F, 259.5F, 19.F};
        b.box(0, -1.1F, 0, 7.91F, 1.12F, 2.94F, iron, true);
        freight(b, 0, 0, rust, 0, 1.15F);
    }
    {
        LocalFrame placement{b, 149.F, 118.5F, 29.F};
        b.box(0, -2.F, 0, 6.78F, 5.3F, 5.6F, steel, true);
        buildings::roof(b, 0, 3.3F, 0, 6.99F, 5.78F, pump);
        for (int i = -2; i <= 2; ++i)
            b.box(float(i), .27F, 2.82F, .74F, 2.62F, .18F, iron);
    }
    const auto crate = [&](float u, float v, float width, float depth, float angle) {
        LocalFrame placement{b, u, v, angle};
        b.box(0, -1.3F, 0, width, 2.62F, depth, steel, true);
        b.box(0, 1.32F, 0, width + .06F, .12F, depth + .06F, enamel);
        for (float side : sides)
            b.box(side * width * .37F, 0, 0, .24F, 1.48F, depth + .08F, pump);
    };
    crate(89, 123, 4.8F, 2.F, -9);
    crate(132, 186, 3.35F, 5.7F, -14);
    crate(189, 283, 2.4F, 5.8F, 19);
    crate(293, 222, 5.45F, 3.3F, 0);
    crate(283, 237, 2.1F, 4.6F, -13);
}

void horizon(Block &b) {
    // Layered cliffs and distant stacks are beyond the retaining walls.
    for (int i = 0; i < 54; ++i) {
        const float a = float(i) * 2.F * std::numbers::pi_v<float> / 54.F;
        const Vec3 out{std::cos(a), 0, std::sin(a)};
        const unsigned seed = hash(unsigned(i + 4));
        const float h = 19.F + float(seed % 64);
        const Vec3 base = out * (155.F + float(seed % 43)) - up * 20.F;
        const auto face = mix(oxide, sand, .12F + float(seed % 17) * .029F);
        b.drum(base, 48.F, h, face, false, 7);
        b.drum(base + up * h, 36.F, 4, sand, false, 7);
        b.drum(base + up * (h + 4.F), 34.F, 6, face, false, 7);
        if (i % 3 == 0)
            b.drum(base + up * (h + 10.F), 20.F, 12.F, rust, false, 6);
    }
    for (float s : sides) {
        for (int i = -3; i <= 3; ++i) {
            const float x = float(i) * 20.F;
            const float h = 7.F + float(hash(unsigned(i + 4)) % 16);
            b.box(x, -5, s * 95.F, 16, h, 19, steel);
            b.box(x, h - 6.5F, s * 95.F, 16.4F, 1.F, 19.4F, rust);
            for (int j = -3; j <= 3; ++j)
                b.box(x + float(j) * 2.F, h - 9, s * 85.4F, 1.56F, 1.34F, .3F, glass);
            const Vec3 stack{s * 79.F, -4, x};
            b.drum(stack, 5.F, h + 12.F, steel);
            for (float dy : {2.F, 4.F, 6.F})
                b.drum(stack + up * (h + dy), 5.16F, .95F, rust);
            b.bulb(stack + up * (h + 12.4F), vermilion, .48F);
        }
        b.box(0, -5, s * 124.F, 265.F, 6, 95, rust);
        b.box(s * 110.F, -5, 0, 82.F, 6, 95, rust);
    }
}
} // namespace breakers_map
} // namespace

void Arena::build_breakers() {
    int index = 0;
    for (auto build : {breakers_map::yard, breakers_map::retaining_wall, breakers_map::facilities,
                       breakers_map::ridge, breakers_map::tower, breakers_map::salvage,
                       breakers_map::cover, breakers_map::firing_line,
                       breakers_map::horizon}) {
        Block b{&geometry_, &lamps_};
        const auto begin = geometry_.vertices.size();
        build(b);
        finish(b, *this, sections_, begin, index++, 0);
    }
    const auto mark = [&](float u, float v, float width, float depth, float degrees = 0) {
        const auto center = breakers::at(u, v);
        footprints_.push_back({center.x, center.z, width, depth, Landmark::building,
                               degrees * std::numbers::pi_v<float> / 180.F});
    };
    mark(90.5F, 90.5F, 21.5F, 14.5F);
    mark(89.5F, 168.5F, 9.5F, 16.5F);
    mark(101.75F, 216.5F, 9.5F, 31.2F, -21.5F);
    mark(156, 150, 26.6F, 8.5F, 29.5F);
    mark(130.5F, 159, 8.8F, 11.5F, 29.5F);
    mark(132, 290, 31, 13.5F, 20);
    mark(174, 194, 12, 7.69F, 25);
    mark(209, 186, 21, 25);
    mark(202, 252, 25, 12);
    mark(251, 235, 20, 16);
    mark(246, 211, 15, 8);
    mark(249.5F, 158.5F, 8, 11);
    mark(159.5F, 229.5F, 18, 7, 15);
    mark(149, 118.5F, 6.7F, 5.6F, 29);
}

} // namespace bittitan
