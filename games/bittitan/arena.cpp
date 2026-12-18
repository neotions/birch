#include "arena.hpp"
#include "gauntlet.hpp"
#include "surface_mesh.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <numbers>

namespace bittitan {
namespace {
using birch::Aabb;
using birch::Color;
using birch::Vec3;

constexpr Color ink{.14F, .16F, .165F}, slate{.34F, .37F, .37F}, cream{.63F, .62F, .54F},
    rust{.48F, .29F, .19F}, saffron{.88F, .56F, .19F}, marine{.22F, .28F, .30F},
    mint{.57F, .80F, .72F}, concrete{.49F, .48F, .44F};
constexpr float navClearance = 2.05F;
constexpr Vec3 feet(float x, float z) {
    return {x, .12F, z};
}
constexpr std::array quay{feet(6, -9),   feet(-11, -20), feet(1, -24),
                          feet(12, -24), feet(-13, -8),  feet(10, -13)};
constexpr std::array cut{feet(-3, -51),  feet(11, -51), feet(-1, -68),
                         feet(-12, -64), feet(4, -43),  feet(-6, -72)};
constexpr std::array relay{feet(13, -103),  feet(-11, -112), feet(0, -117),
                           feet(-10, -101), feet(12, -115),  feet(0, -93)};
struct Yard {
    birch::DrawList &mesh;
    birch::PhysicsWorld &physics;
    std::vector<std::unique_ptr<birch::SolidBox>> &solids;
    std::vector<Aabb> &navigationBlocks;

    std::vector<SurfaceBox> surfaces;
    // X/Z are centre coordinates; Y is the bottom. Paint, bolts and scenery use
    // art(); every piece that changes the shape of playable cover uses solid().
    void art(float x, float y, float z, float w, float h, float d, Color color) {
        surfaces.push_back(
            {{{x - w * .5F, y, z - d * .5F}, {x + w * .5F, y + h, z + d * .5F}}, color});
    }
    void collide(Aabb bounds) {
        solids.push_back(std::make_unique<birch::SolidBox>(physics, bounds));
        if (bounds.max.y > .08F && bounds.min.y < 8.9F)
            navigationBlocks.push_back(bounds);
    }
    void solid(float x, float y, float z, float w, float h, float d, Color color) {
        const Aabb bounds{{x - w * .5F, y, z - d * .5F}, {x + w * .5F, y + h, z + d * .5F}};
        surfaces.push_back({bounds, color});
        collide(bounds);
    }
};

// Flat-coloured facets and stepped profiles are authored in metres. Rendered
// machinery shares its blocking volume with the navigation and physics scenes.
void girder(Yard &y, Vec3 a, Vec3 b, float width, float depth, Color c) {
    auto axis = birch::normalized(b - a);
    auto side =
        birch::normalized(cross(std::abs(axis.y) > .95F ? Vec3{0, 0, 1} : Vec3{0, 1, 0}, axis));
    auto up = cross(axis, side);
    const auto begin = y.mesh.vertices.size();
    y.mesh.box({-width / 2, -depth / 2, -length(b - a) / 2}, {width, depth, length(b - a)}, c);
    const auto basis = [&](Vec3 v) { return side * v.x + up * v.y + axis * v.z; };
    for (auto i = begin; i < y.mesh.vertices.size(); ++i) {
        auto &v = y.mesh.vertices[i];
        v.position = (a + b) * .5F + basis(v.position);
        v.normal = basis(v.normal);
    }
}
void facet(Yard &y, Vec3 a, Vec3 b, Vec3 c, Color color) {
    auto n = birch::normalized(cross(b - a, c - a));
    if (n.y < 0)
        n = -n;
    for (auto p : {a, b, c})
        y.mesh.vertices.push_back({p, n, color});
}
// Stacked octagonal courses give hulls, turbines and ceramic structures a
// different silhouette from the modular quay walls.
void course(Yard &y, Vec3 base, float bottom, float top, float height, Color color,
            float stretch = 1) {
    constexpr int sides = 12;
    for (int i = 0; i < sides; ++i) {
        auto edge = [&](int j, float r, float lift) {
            float a = static_cast<float>(j) * 2.F * std::numbers::pi_v<float> / sides;
            return base + Vec3{r * std::cos(a), lift, r * std::sin(a) * stretch};
        };
        auto a = edge(i, bottom, 0), b = edge(i + 1, bottom, 0), c = edge(i + 1, top, height),
             d = edge(i, top, height);
        facet(y, a, d, c, color);
        facet(y, a, c, b, color);
        facet(y, base + Vec3{0, height, 0}, c, d, color);
    }
}
// A cut-and-cover intake bends through the steel mill to the furnace tapping floor.
void foundry(Yard &y) {
    y.solid(0, -2, -55, 46, 2, 166, concrete);
    for (int j = 0; j < 24; ++j) {
        float z = 25.F - j * 7.F;
        for (float side : {-1.F, 1.F}) {
            y.solid(side * 22.5F, 0, z, .9F, j < 8 ? 4.8F : 2.F, 7, slate);
            y.art(side * 21.9F, .19F, z, .28F, .55F, 6.8F, marine);
            for (int i = 0; i < 3; ++i)
                y.art(side * (19.6F - i * .32F), .011F, z, .13F, .035F, 3.8F, ink);
        }
    }
    // Intake throat. Counterforts and cap courses frame the playable climb walls.
    for (float side : {-1.F, 1.F}) {
        y.solid(side * 10.6F, 0, 11, 1.35F, 4.7F, 23, concrete);
        y.art(side * 10.6F, 4.7F, 11, 1.55F, .24F, 23.2F, ink);
        for (int i = 0; i < 6; ++i) {
            float z = 20.F - i * 4.F;
            girder(y, {side * 13, 0, z}, {side * 11.28F, 4.5F, z}, .53F, .62F, slate);
            y.art(side * 9.89F, 2.35F, z, .105F, .12F, 1.15F, cream);
        }
        for (int i = 0; i < 5; ++i) {
            const float z = -5.F - i * 4.8F;
            y.art(side * 28, -1, z, 8, 10, 4.6F, marine);
            for (int k = 0; k < 5; ++k)
                y.art(side * 23.94F, 2.F + k * 1.12F, z, .17F, .42F, 4.1F, ink);
        }
    }
    // Excavated outer basin, works skyline and overhead service trunk. The aircraft
    // turns above a real yard rather than an exposed edge against the sky.
    y.art(0, -9.2F, -47, 430, 1.4F, 420, slate);
    for (int j = 0; j < 11; ++j) {
        float z = 28.F - j * 16.F;
        for (float side : {-1.F, 1.F}) {
            float x = side * (49.F + (j * 7 % 19)), h = 10.F + (j * 11 % 15);
            y.art(x, -8, z, 13.F + (j % 3) * 3, h, 15.3F, marine);
            y.art(x, h - 8, z, 14.F + (j % 3) * 3, .48F, 15.7F, ink);
            for (int k = -2; k <= 2; ++k)
                y.art(x + side * (-7.F - (j % 3) * 1.5F), h - 10.4F, z + k * 2.1F, 1.2F, .92F,
                      1.32F, k == 1 ? cream : slate);
            if ((j + int(side)) % 3 == 0) {
                course(y, {x + 3, h - 7.5F, z}, 1.16F, .78F, 10.5F, slate);
                course(y, {x + 3, h + 3, z}, .9F, .91F, .49F, rust);
            }
        }
    }
    for (float z : {16.F, 3.F, -10.F}) {
        for (float side : {-1.F, 1.F}) {
            y.art(side * 14.3F, 0, z, .85F, 10.4F, .9F, ink);
            girder(y, {side * 14, 8, z}, {side * 9, 10.5F, z}, .32F, .39F, rust);
        }
        y.art(0, 10.4F, z, 29.7F, .57F, .77F, marine);
        y.art(0, 10.99F, z, 29.7F, .25F, .35F, rust);
    }
    // An offset pump island splits the initial line of approach.
    y.solid(-5.8F, 0, -7, 6.4F, 4.6F, 8.4F, marine);
    for (float x : {-7.2F, -4.4F}) {
        course(y, {x, 4.6F, -7}, 1.10F, 1.10F, 1.65F, rust);
        course(y, {x, 6.25F, -7}, 1.25F, .86F, .48F, cream);
    }
    // Alternating lock openings demand a diagonal traversal across the rolling hall.
    for (int i = 0; i < 2; ++i) {
        float z = Arena::checkpoints[i], centre = Arena::gateX[i];
        for (float side : {-1.F, 1.F}) {
            float start = centre + side * 7.7F, end = side * 23.F;
            y.solid((start + end) * .5F, 0, z, std::abs(end - start), 10.7F, 3.5F, slate);
            y.solid(start + side * .72F, 0, z, 1.44F, 14, 4.2F, concrete);
            y.art(start + side * .72F, 8, z + 2.16F, .52F, 2.4F, .12F, saffron);
        }
        y.solid(centre, 14, z, 18.6F, 1.1F, 3.8F, ink);
    }
    // Open-sided rolling shed. Two long machine beds offset the passage.
    for (int i = 0; i < 2; ++i) {
        float x = i ? 10.F : -12.F, z = i ? -66.F : -48.F;
        y.solid(x, 0, z, 8, 3, 11, ink);
        for (int j = -2; j <= 2; ++j) {
            y.art(x, 3, z + j * 2.F, 6.9F, .75F, 1.3F, slate);
            for (float side : {-1.F, 1.F})
                y.art(x + side * 3.63F, 3, z + j * 2.F, .50F, 1.2F, 1.44F, rust);
        }
    }
    for (int j = 0; j < 5; ++j) {
        float z = -38.F - j * 8;
        for (float side : {-1.F, 1.F}) {
            y.solid(side * 20, 0, z, 1.1F, 14, 1.1F, ink);
            girder(y, {side * 20, 13, z}, {side * 12, 17, z}, .40F, .48F, slate);
            girder(y, {side * 20, 10.4F, z}, {side * 14, 16, z}, .26F, .31F, rust);
        }
        y.art(0, 16.6F, z, 25, .55F, .6F, marine);
    }
    // Furnace hall, stepped exhaust stacks and a tapping ladle span the last chamber.
    for (float side : {-1.F, 1.F}) {
        y.solid(side * 14, 0, -92, 8, 4.8F, 8, marine);
        for (int j = 0; j < 3; ++j) {
            float x = side * (21.F + j * 3.6F), z = -110.F - j * 9;
            course(y, {x, 0, z}, 4.4F, 3.35F, 10.6F, slate);
            course(y, {x, 10.6F, z}, 3.35F, 1.78F, 5.2F, rust);
            course(y, {x, 15.8F, z}, 1.78F, 1.16F, 13.F + j * 4, marine);
            course(y, {x, 28.8F + j * 4, z}, 1.31F, 1.24F, .75F, cream);
        }
    }
    // The tapping mouth, transfer pipes and suspended service bridge read above a cockpit.
    for (float side : {-1.F, 1.F}) {
        y.solid(side * 10.8F, 0, -129.F, 3.2F, 12.6F, 6.1F, marine);
        for (float z : {-129.F, -131.9F}) {
            girder(y, {side * 10.8F, 12.5F, z}, {side * 6.1F, 17.3F, z}, .70F, .78F, slate);
            girder(y, {side * 10.8F, 9.8F, z}, {side * 6.1F, 16.4F, z}, .34F, .43F, rust);
        }
        for (int k = 0; k < 4; ++k)
            y.art(side * 10.8F, 1.2F + 2.2F * k, -125.86F, 2.58F, .51F, .19F,
                  k == 3 ? saffron : ink);
        girder(y, {side * 16.9F, 7.4F, -106.F}, {side * 16.9F, 11.6F, -122.F}, 1.02F, 1.02F,
               marine);
        girder(y, {side * 16.9F, 11.6F, -122.F}, {side * 10.5F, 11.6F, -129.F}, 1.05F, 1.05F, rust);
    }
    y.art(0, 16.86F, -130.3F, 14, .80F, 4.1F, ink);
    for (int k = -5; k <= 5; ++k) {
        y.art(k * 1.25F, 17.66F, -128.23F, .10F, 1.2F, .10F, slate);
        if (k < 5)
            girder(y, {k * 1.25F, 13.1F, -124.75F}, {(k + 1) * 1.25F, 14.33F, -125.6F}, .23F, .22F,
                   marine);
    }
    y.art(0, 18.75F, -128.23F, 13, .13F, .15F, cream);
    y.art(0, 2.0F, -124.5F, 7.9F, 4.1F, .52F, ink);
    for (int i = -3; i <= 3; ++i) {
        y.art(i * .99F, 2.55F, -124.20F, .63F, 2.13F, .18F, rust);
        y.art(i * .99F, 2.75F, -124.085F, .28F, 1.74F, .085F, saffron);
    }
    course(y, {0, 0, -133}, 9, 7.4F, 8, ink);
    course(y, {0, 8, -133}, 7.4F, 4.3F, 5, rust);
    y.solid(0, 0, -133, 11, 9, 9, slate);
    for (int i = -2; i <= 2; ++i)
        y.art(i * 1.46F, 2, -128.44F, .6F, 3.4F, .20F, saffron);
    // Expansion joints and worn guide stripes are raised relief with distinct face planes.
    for (int i = 0; i < 30; ++i) {
        float z = 21.F - i * 5, x = z > -31 ? -6.F : z > -76 ? 7.F : 0.F;
        y.art(x, .008F, z, .19F, .031F, 2.7F, saffron);
        y.art(0, .004F, z - 1.7F, 42, .019F, .075F, marine);
    }
}

void training_floor(Yard &y) {
    using course::origin;
    const auto slab = [&](float x, float top, float nearZ, float farZ, float width) {
        y.solid(origin + x, top - 1.5F, (nearZ + farZ) * .5F, width, 1.5F, nearZ - farZ, concrete);
        for (float side : {-1.F, 1.F})
            y.art(origin + x + side * (width * .5F - .15F), top + .011F, (nearZ + farZ) * .5F, .17F,
                  .035F, nearZ - farZ - .2F, saffron);
    };
    slab(0, 0, 17, -13, 13);
    slab(0, 0, -32, -66, 12);
    slab(2.4F, 2, -76, -86, 10);
    slab(2.8F, 3.4F, -89, -101, 9);
    const auto gate = [&](float x, float z, float top, float span, Color lamp) {
        for (float side : {-1.F, 1.F}) {
            float post = origin + x + side * span * .5F;
            y.solid(post, top, z, .40F, 3.8F, .75F, ink);
            y.art(post, top + .4F, z + .40F, .23F, 2.95F, .14F, lamp);
        }
        y.art(origin + x, top + 3.8F, z, span + .4F, .38F, .75F, marine);
    };
    gate(0, 3, 0, 11, mint);
    gate(2.8F, -95, 3.4F, 9, cream);
    // Staging benches and suspended practice backing board.
    for (float side : {-1.F, 1.F}) {
        y.solid(origin + side * 6.2F, 0, 9, .65F, 3.7F, 15, slate);
        y.art(origin + side * 5.6F, .8F, 12, 1, .22F, 5.4F, marine);
        for (int k = 0; k < 4; ++k)
            y.art(origin + side * 5.85F, 1.05F, 10 + k * .9F, .42F, .66F, .25F, ink);
    }
    // Staggered shear walls, broad enough to kick across the open inspection shaft.
    for (int i = 0; i < 2; ++i) {
        float side = i ? -1.F : 1.F, z = i ? -26.F : -15.5F, x = origin + side * 2.45F;
        y.solid(x, -5, z, .75F, 11, 19, marine);
        for (int j = -3; j <= 3; ++j) {
            y.art(x + side * .43F, -3, z + j * 2.6F, .45F, 8.8F, .23F, rust);
            y.art(x - side * .39F, 2.75F, z + j * 2.6F, .055F, .15F, 1.65F, cream);
        }
    }
    // Full-width compression tunnel. Side walls prevent an outside walk-around.
    y.solid(origin, 1.19F, -53, 12, 3, 3.5F, slate);
    for (float side : {-1.F, 1.F}) {
        y.solid(origin + side * 5.7F, 0, -53, .6F, 4.2F, 5.3F, ink);
        y.art(origin + side * 2.9F, 1.23F, -51.17F, 5.3F, .2F, .15F, saffron);
    }
    // Target stands and distant test-cell ribs give a hard silhouette to the open pits.
    for (auto p : course::plates) {
        float level = p.y;

        y.art(p.x, level - .18F, p.z, .92F, .18F, .75F, ink);
    }
    for (int j = 0; j < 10; ++j) {
        float z = 12.F - j * 12;
        for (float side : {-1.F, 1.F}) {
            const float x = origin + side * 13.2F;
            y.art(x, -9, z, 2.4F, 16, 2.1F, slate);
            girder(y, {x, -2, z}, {x + side * 4, 9, z - 3}, .6F, .8F, marine);
            y.art(x, 5.3F, z + 1.12F, 1.4F, .42F, .15F, j % 3 == 0 ? saffron : cream);
        }
    }
    // Retaining vault, access doors, suspended cable trays and lights enclose the
    // running line. Expansion joints are shallow geometry, including on the deck.
    for (int j = 0; j < 11; ++j) {
        const float z = 13.F - j * 10.8F;
        for (float side : {-1.F, 1.F}) {
            const float x = origin + side * 12.6F, h = 7.4F + (j % 3) * .48F;
            y.art(x, -11, z, 1.2F, h + 11, 10.72F, j % 3 ? slate : marine);
            y.art(x - side * .68F, -.4F, z, .23F, 4.7F, 1.9F, ink);
            y.art(x - side * .73F, 4.44F, z, .34F, .22F, 2.25F, cream);
            y.art(x - side * 1.45F, 5.7F, z, 1.7F, .32F, 10.7F, marine);
            for (int k = 0; k < 4; ++k)
                y.art(x - side * .627F, 1.3F + k * .57F, z + 2.8F, .085F, .27F, 2.1F, rust);
        }
        if (j % 2 == 0) {
            y.art(origin, 8.8F, z, 27, .48F, .63F, ink);
            for (float side : {-1.F, 1.F}) {
                girder(y, {origin + side * 12, 5.8F, z}, {origin + side * 7.2F, 8.85F, z}, .32F,
                       .38F, slate);
                y.art(origin + side * 5.8F, 8.46F, z, 2.2F, .33F, .45F, cream);
            }
        }
    }
    for (auto p : course::plates) {
        float base = p.z < -89 ? 3.4F : p.z <= -76 ? 2.F : 0.F;
        if (p.y > base + .05F || (p.z < -13 && p.z > -32))
            y.art(p.x, -8, p.z, .32F, p.y + 7.83F, .42F, slate);
    }
    for (float z = 14; z > -100; z -= 2.73F) {
        float x = 0, level = 0, w = 10;
        if ((z < -13 && z > -32) || (z < -66 && z > -76) || (z < -86 && z > -89))
            continue;
        if (z <= -76) {
            x = 2.65F;
            level = z > -86 ? 2.F : 3.4F;
            w = 8;
        }
        y.art(origin + x, level + .008F, z, w, .013F, .047F, marine);
        y.art(origin + x, w > 9 ? level + .014F : level + .019F, z, .13F, .023F, 1.08F, cream);
    }
    // A second climb wall and the return-switch tower frame the elevated timing gate.
    y.solid(origin + 7.5F, -5, -85, .8F, 13, 18, marine);
    for (int n = 0; n < 4; ++n)
        y.art(origin + 7.07F, 5.5F, -79.F - 3 * n, .085F, .18F, 1.8F, cream);
    constexpr Color petrol{.18F, .39F, .42F}, oxide{.60F, .34F, .20F};
    const auto stairs = [&](float x, float near, float zEnd, float width, float low, float high,
                            int count) {
        const float tread = (near - zEnd) / count;
        for (int i = 0; i < count; ++i) {
            const float top = std::lerp(low, high, (i + 1.F) / count);
            const float z = near - (i + .5F) * tread;
            y.solid(origin + x, low - 1.F, z, width, top - low + 1.F, tread, slate);
            y.art(origin + x, top + .008F, z + tread * .37F, width - .13F, .022F, .075F, cream);
        }
    };
    // Catch floors feed real stairs before each beam. They are solid, slower
    // alternatives to the high routes, and never advance a split from underneath.
    slab(0, -2.6F, -12.9F, -32.4F, 16);
    stairs(0, -23.6F, -32, 5, -2.6F, 0, 8);
    slab(1.5F, -2.45F, -65.9F, -79, 19);
    stairs(2.1F, -68.7F, -77.7F, 6, -2.45F, 2, 13);
    slab(2.4F, 1.3F, -85.9F, -91, 12);
    stairs(2.4F, -86.3F, -89, 5, 1.3F, 3.4F, 6);
    // Press hall: alternating service openings pass the dies and the overhead rams.
    slab(0, 3.4F, -101, -156, 22);
    for (int i = 0; i < 3; ++i) {
        const float side = i % 2 ? -1.F : 1.F, z = -112.F - i * 17.F;
        y.solid(origin + side * 6.2F, 3.4F, z, 5.8F, 3.8F, 6.2F, marine);
        y.art(origin + side * 6.2F, 7.2F, z, 6.6F, .56F, 6.7F, oxide);
        for (float s : {-1.F, 1.F}) {
            y.art(origin + side * 6.2F + s * 2, 7.76F, z, .55F, 4.7F, .65F, cream);
        }
        y.art(origin + side * 6.2F, 11.9F, z, 7.8F, 1.15F, 7.4F, petrol);
    }
    // Quench flume: paired maintenance shelves, a cross-channel jump and catch stairs.
    slab(1.6F, 3.4F, -156, -181, 15);
    slab(-2.2F, 3.4F, -190, -212, 15);
    slab(0, .3F, -180.9F, -195, 21);
    stairs(-2, -183, -190, 7, .3F, 3.4F, 9);
    for (float side : {-1.F, 1.F}) {
        y.solid(origin + side * 8.8F, -2, -184, 1.3F, 10.4F, 38, petrol);
        for (int j = 0; j < 8; ++j)
            y.art(origin + side * 8.09F, 5.4F, -166 - j * 4.7F, .15F, .28F, 2.4F, cream);
        y.art(origin + side * 10.6F, 8.3F, -185, 2.6F, .6F, 38, slate);
    }
    // Flanged return headers and the settling vessels belong above the service shelves.
    for (float side : {-1.F, 1.F}) {
        const float x = origin + side * 9.25F;
        y.art(x, 8.32F, -181, .91F, .84F, 34.F, petrol);
        for (int i = 0; i < 7; ++i)
            y.art(x, 8.25F, -165.F - i * 5.1F, 1.14F, .99F, .24F, slate);
        for (float z : {-175.F, -191.F}) {
            const Vec3 bottom{x + side * 5.6F, -3.F, z};
            course(y, bottom, 2.75F, 2.75F, 12.5F, marine);
            course(y, bottom + Vec3{0, 12.5F, 0}, 2.75F, 1.45F, 1.57F, petrol);
            course(y, bottom + Vec3{0, 14.07F, 0}, 1.45F, 1.45F, .34F, ink);
            girder(y, {x, 8.78F, z}, {bottom.x, 9.55F, z}, .52F, .45F, slate);
        }
    }
    // Fan gallery: broad landing, louver banks, staggered bulkheads and a high return deck.
    slab(0, 3.4F, -212, -248, 22);
    for (int j = 0; j < 3; ++j) {
        float z = -216.F - j * 12, side = j % 2 ? -1.F : 1.F;
        y.solid(origin + side * 7, 3.4F, z, 5.5F, 4.1F, 3.F, slate);
        for (int k = 0; k < 5; ++k)
            y.art(origin + side * 7, 3.9F + k * .64F, z + 1.57F, 4.3F, .22F, .23F, petrol);
        const Vec3 hub{origin + side * 7, 5.53F, z + 1.78F};
        for (int k = 0; k < 8; ++k) {
            const float a = k * .78539816F;
            const Vec3 radial{std::cos(a), std::sin(a), 0}, crosswise{-radial.y, radial.x, 0};
            const Vec3 inner = hub + radial * .43F, outer = hub + radial * 1.67F;
            facet(y, inner, outer + crosswise * .40F, outer - crosswise * .12F, marine);
            girder(y, outer + crosswise * .69F, outer - crosswise * .69F, .095F, .095F, cream);
        }
        y.art(hub.x, hub.y - .39F, hub.z + .12F, .74F, .78F, .31F, ink);
        girder(y, {origin + side * 10, 4, z}, {origin + side * 7, 10, z}, .36F, .46F, oxide);
    }
    stairs(1.7F, -248, -253, 14, 3.4F, 4.9F, 5);
    // Skyhook. The upper route crosses from one side of the press hall to
    // the other and skips the low fan slalom. Leave headroom under each shelf.
    slab(-4, 8.3F, -113, -124, 7);
    slab(4, 8.3F, -141, -151, 7);
    slab(-4, 8.8F, -229, -240, 7);
    // Last transfer crosses 22 m of open air and climbs four metres.
    // A missed swing leads to the switchback stairs below the landing.
    slab(2.5F, 4.9F, -253, -266, 16);
    slab(0, 1.6F, -265.9F, -288, 22);
    stairs(-3, -268, -288, 8, 1.6F, 9.F, 22);
    slab(-3, 9.F, -288, -304, 15);
    stairs(0, -304, -310, 12, 9.F, 11.F, 6);
    slab(3, 11.F, -310, -334, 16);
    for (float side : {-1.F, 1.F}) {
        const float x = origin + side * 9.1F;
        y.solid(x, .5F, -278, .8F, 13.F, 23, marine);
        for (int i = 0; i < 9; ++i)
            y.art(x - side * .43F, 8.F + i * .39F, -268.F - 2.5F * i, .12F, .23F, 2.F, mint);
    }
    for (auto p : course::anchors) {
        y.solid(p.x, p.y - 1.25F, p.z, 3.F, 2.5F, .75F, ink);
        y.art(p.x, p.y + 1.25F, p.z, 4.F, .35F, 1.F, oxide);
        for (float side : {-1.F, 1.F}) {
            girder(y, p + Vec3{side * 1.6F, 1.4F, 0}, {origin + side * 12.F, p.y + 3.F, p.z}, .29F,
                   .38F, slate);
            y.art(p.x + side * 1.32F, p.y - 1.1F, p.z + .4F, .18F, 2.2F, .09F, mint);
            for (int i = 0; i < 2; ++i) {
                auto tip = p + Vec3{0, .82F - i * .85F, .45F};
                girder(y, tip, tip + Vec3{side * .85F, -.63F, 0}, .21F, .14F, mint);
            }
        }
    }
    for (const auto &s : course::splits)
        if (s.z < -100)
            gate(s.x, s.z, s.minY + .4F, s.halfWidth * 2, petrol);
    gate(course::finish.x, course::finish.z, 11.F, 10, mint);
    for (float side : {-1.F, 1.F}) {
        for (int j = 0; j < 22; ++j) {
            float z = -103.F - j * 10.8F, x = origin + side * 12.8F;
            y.art(x, -5, z, 1.3F, 13.1F, 10.68F, concrete);
            y.art(x - side * .71F, 6.1F, z, .20F, .48F, 5.8F, j % 4 == 0 ? oxide : marine);
            y.art(x - side * .9F, 3.8F, z - 4.8F, .52F, 8, .55F, ink);
        }
    }
    // Keep the overhead truss clear of the entire release arc. The pilot
    // can be above the catwalk and close to either wall during a swing.
    for (int j = 0; j < 5; ++j) {
        const float z = -254.F - j * 12;
        for (float side : {-1.F, 1.F}) {
            girder(y, {origin + side * 11.7F, 5, z}, {origin + side * 10.8F, 20, z}, .65F, .65F,
                   oxide);
            girder(y, {origin + side * 10.8F, 20, z}, {origin + side * 7, 23, z}, .48F, .48F,
                   oxide);
            y.art(origin + side * 6.F, 22.62F, z, 3.F, .36F, .65F, cream);
        }
        y.art(origin, 23.F, z, 15.6F, .67F, .74F, marine);
    }
    for (float x : {-10.8F, 10.8F}) {
        for (int j = 0; j < 4; ++j) {
            const float z = -256.F - j * 10.5F;
            y.art(origin + x, 8.62F, z, .28F, .32F, 9.3F, marine);
            y.art(origin + x, 6.22F, z + 3.7F, .24F, 2.4F, .25F, oxide);
        }
    }
    y.art(origin + 3.F, 9.F, -334, 18, 12, 1.3F, slate);
    y.art(origin, -8.8F, -216, 44, 1, 244, ink);
    y.art(origin, -13, -44, 70, .6F, 145, ink);
}
// Shade the exposed surface vertices in place. Broad faces receive a bounded
// subdivision for dust and oxidation, with no second face at the same depth.
void finish_surfaces(birch::DrawList &mesh, float origin) {
    auto original = std::move(mesh.vertices);
    mesh.vertices.reserve(original.size() * 2);
    auto emit = [&](auto &&self, birch::DrawVertex a, birch::DrawVertex b, birch::DrawVertex c,
                    int depth) -> void {
        auto ab = lengthSquared(a.position - b.position),
             bc = lengthSquared(b.position - c.position),
             ca = lengthSquared(c.position - a.position);
        if (depth < 5 && std::max({ab, bc, ca}) > 36.F) {
            if (bc >= ab && bc >= ca) {
                auto tmp = a;
                a = b;
                b = c;
                c = tmp;
            } else if (ca >= ab && ca >= bc) {
                auto tmp = c;
                c = b;
                b = a;
                a = tmp;
            }
            auto mid = a;
            mid.position = (a.position + b.position) * .5F;
            self(self, a, mid, c, depth + 1);
            self(self, mid, b, c, depth + 1);
            return;
        }
        for (auto v : {a, b, c}) {
            auto p = v.position;
            p.x -= origin;
            const float runoff =
                .5F + .5F * std::sin(p.x * 2.2F + p.z * 1.64F + .28F * std::sin(p.y * .73F));
            const float deposit =
                .5F + .5F * std::sin(p.z * .61F + p.x * .17F) * std::cos(p.x * .72F - p.y * .25F);
            const bool face = std::abs(v.normal.y) < .7F;
            const float wet = face ? std::exp(-std::abs(p.y - .2F) * .47F) : .4F;
            const float gain = 1.07F - .19F * deposit - wet * (.09F + .18F * runoff);
            v.color.r *= gain + .029F * runoff;
            v.color.g *= gain;
            v.color.b *= gain - .019F * deposit;
            const float code = length(v.normal);
            if (code >= 3.F) {
                const auto layer = static_cast<unsigned>(code) - 2;
                const float luma = .21F * v.color.r + .72F * v.color.g + .07F * v.color.b;
                v.normal = birch::encode_voxel_face(v.normal / code, layer,
                                                    std::clamp(luma / tileLuma[layer], .18F, 1.F));
            }
            mesh.vertices.push_back(v);
        }
    };
    for (size_t i = 0; i < original.size(); i += 3)
        emit(emit, original[i], original[i + 1], original[i + 2], 0);
}
bool clips_footprint(Vec3 from, Vec3 to, Aabb box, bool allowDeparture) {
    // Clip the ground leg against the footprint expanded by the widest feet.
    // This intentionally leaves a little more room at corners than a capsule.
    // Defenders can retreat or be crowd-separated nearer a wall than
    // the graph clearance. Allow a leg that moves monotonically away from it.
    if (allowDeparture && from.x >= box.min.x - navClearance &&
        from.x <= box.max.x + navClearance && from.z >= box.min.z - navClearance &&
        from.z <= box.max.z + navClearance &&
        ((from.x < box.min.x && to.x < from.x) || (from.x > box.max.x && to.x > from.x) ||
         (from.z < box.min.z && to.z < from.z) || (from.z > box.max.z && to.z > from.z)))
        return false;
    float enter = 0, leave = 1;
    const auto axis = [&](float a, float b, float lo, float hi) {
        lo -= navClearance;
        hi += navClearance;
        const float delta = b - a;
        if (std::abs(delta) < .00001F)
            return a >= lo && a <= hi;
        float near = (lo - a) / delta, far = (hi - a) / delta;
        if (near > far)
            std::swap(near, far);
        enter = std::max(enter, near);
        leave = std::min(leave, far);
        return enter <= leave;
    };
    return axis(from.x, to.x, box.min.x, box.max.x) && axis(from.z, to.z, box.min.z, box.max.z);
}

float ground_distance(Vec3 a, Vec3 b) {
    return std::hypot(a.x - b.x, a.z - b.z);
}
} // namespace

struct Arena::Navigation {
    std::vector<Aabb> blocks;
    std::vector<Vec3> nodes;
    std::vector<float> distance;
    std::vector<std::size_t> next;

    bool clear(Vec3 from, Vec3 to, bool allowDeparture = false) const {
        return std::none_of(blocks.begin(), blocks.end(),
                            [&](Aabb b) { return clips_footprint(from, to, b, allowDeparture); });
    }

    void build() {
        const auto add = [&](Vec3 point) {
            if (std::find(nodes.begin(), nodes.end(), point) == nodes.end())
                nodes.push_back(point);
        };
        for (int z = 18; z >= -126; z -= 7)
            for (float x : {-16.F, -8.F, 0.F, 8.F, 16.F})
                add(feet(x, static_cast<float>(z)));
        for (int sector = 0; sector < 3; ++sector)
            for (Vec3 pos : Arena::positions(sector))
                add(pos);
        std::erase_if(nodes, [&](Vec3 p) { return !clear(p, p); });

        const std::size_t n = nodes.size();
        distance.assign(n * n, std::numeric_limits<float>::infinity());
        next.assign(n * n, n);
        for (std::size_t i = 0; i < n; ++i)
            for (std::size_t j = 0; j < n; ++j)
                if (clear(nodes[i], nodes[j])) {
                    distance[i * n + j] = ground_distance(nodes[i], nodes[j]);
                    next[i * n + j] = j;
                }
        for (std::size_t k = 0; k < n; ++k)
            for (std::size_t i = 0; i < n; ++i)
                for (std::size_t j = 0; j < n; ++j) {
                    const float via = distance[i * n + k] + distance[k * n + j];
                    if (via + .001F < distance[i * n + j]) {
                        distance[i * n + j] = via;
                        next[i * n + j] = next[i * n + k];
                    }
                }
    }

    Vec3 waypoint(Vec3 from, Vec3 to) const {
        if (clear(from, to, true))
            return to;
        const std::size_t n = nodes.size();
        std::size_t goal = n;
        float best = std::numeric_limits<float>::infinity();
        for (std::size_t i = 0; i < n; ++i) {
            const float d = ground_distance(nodes[i], to);
            if (d < best && clear(nodes[i], to)) {
                goal = i;
                best = d;
            }
        }
        // The player can stand against cover nearer than the defender's
        // navigation clearance or jump on top. Approach the nearest safe leg.
        if (goal == n) {
            for (std::size_t i = 0; i < n; ++i) {
                const float d = ground_distance(nodes[i], to);
                if (d < best) {
                    goal = i;
                    best = d;
                }
            }
        }
        if (goal == n)
            return from;
        best = std::numeric_limits<float>::infinity();
        std::size_t entry = n;
        for (std::size_t i = 0; i < n; ++i) {
            const float d = ground_distance(from, nodes[i]) + distance[i * n + goal];
            if (d < best && clear(from, nodes[i], true)) {
                entry = i;
                best = d;
            }
        }
        if (entry == n)
            return from;
        // Choose the farthest still-visible node on this route. Around a
        // convex corner, "nearest node" alone can repeatedly select our feet.
        while (entry != goal) {
            const auto after = next[entry * n + goal];
            if (after == n || after == entry || !clear(from, nodes[after], true))
                break;
            entry = after;
        }
        return nodes[entry];
    }
};

Arena::Arena(Layout layout)
    : range_(layout == Layout::range),
      basin_(layout != Layout::missions && layout != Layout::range),
      navigation_(std::make_unique<Navigation>()) {
    Yard yard{geometry_, physics_, solids_, navigation_->blocks, {}};
    if (range_) {
        build_range();
        return;
    }
    if (basin_) {
        downtown_ = layout == Layout::downtown || layout == Layout::downtownHost;
        if (downtown_)
            build_downtown(layout == Layout::downtown);
        else
            build_city(layout == Layout::basin);
        return;
    }
    foundry(yard);
    emit_surfaces(geometry_, yard.surfaces);
    finish_surfaces(geometry_, 0);
    reset_gates();
    navigation_->build();
    std::vector<Aabb> unusedRoutes;
    Yard training{training_, physics_, solids_, unusedRoutes, {}};
    training_floor(training);
    emit_surfaces(training_, training.surfaces);
    finish_surfaces(training_, course::origin);
}

void Arena::build_range() {
    Yard yard{geometry_, physics_, solids_, navigation_->blocks, {}};
    // Wide flat deck supports ground walkers, pilot movement, and open-sky aircraft tests.
    yard.solid(0.F, -2.F, -80.F, 480.F, 2.F, 480.F, concrete);
    // Firing line apron and lane dividers.
    yard.art(0.F, .01F, 4.F, 72.F, .04F, 12.F, slate);
    yard.art(0.F, .02F, 0.F, 72.F, .04F, .45F, saffron);
    for (float x : {-36.F, -8.F, 36.F})
        yard.art(x, .015F, -75.F, .35F, .03F, 150.F, cream);
    // Painted distance lines and stepped side posts every 20 m from the firing line (z = 0).
    for (int step = 1; step <= 6; ++step) {
        const float z = -20.F * static_cast<float>(step);
        yard.art(0.F, .015F, z, 72.F, .03F, .35F, step % 2 ? cream : saffron);
        for (float side : {-37.5F, 37.5F}) {
            yard.solid(side, 0.F, z, .7F, 2.4F, .7F, ink);
            for (int bar = 0; bar < step; ++bar)
                yard.art(side, .35F + bar * .32F, z, .78F, .16F, .78F, saffron);
        }
    }
    // Concrete backstop and low flank berms keep the range framed while leaving airspace open.
    yard.solid(0.F, 0.F, -168.F, 164.F, 14.F, 8.F, slate);
    yard.art(0.F, 13.6F, -164.F, 164.F, .6F, .5F, saffron);
    for (float side : {-82.F, 82.F})
        yard.solid(side, 0.F, -64.F, 6.F, 5.F, 212.F, marine);
    emit_surfaces(geometry_, yard.surfaces);
    finish_surfaces(geometry_, 0);
}

Arena::~Arena() = default;

std::span<const Vec3> Arena::positions(int sector) {
    if (sector == 0)
        return quay;
    if (sector == 1)
        return cut;
    return relay;
}
bool Arena::on_deck(Vec3 feet, float radius) noexcept {
    return std::abs(feet.x) < 23.F - radius && feet.z < 28.F - radius && feet.z > -138.F + radius;
}
void Arena::reset_gates() {
    lifts_ = {};
    for (int i = 0; i < 2; ++i) {
        float x = gateX[i], z = checkpoints[i];
        gates_[i] = std::make_unique<birch::SolidBox>(
            physics_, Aabb{{x - 7.7F, 0, z - .45F}, {x + 7.7F, 10.6F, z + .45F}});
    }
}
void Arena::lift_gate(int i) {
    if (i >= 2 || lifts_[i] >= 11.5F)
        return;
    const float height = std::min(11.5F, lifts_[i] + .11F);
    if (gates_[i]->translate_to({(gateX[i]) - 7.7F, height, checkpoints[i] - .45F}))
        lifts_[i] = height;
}
void Arena::draw_gates(birch::DrawList &d) const {
    for (int i = 0; i < 2; ++i) {
        const float x = gateX[i], z = checkpoints[i], h = lifts_[i];
        for (int row = 0; row < 6; ++row)
            d.box({x - 7.7F, h + row * 1.76F, z - .45F}, {15.4F, 1.73F, .9F},
                  row % 2 ? marine : slate);
        for (float side : {-1.F, 1.F})
            for (int j = 0; j < 3; ++j)
                d.box({x + side * (1.F + j * .68F), h + 5.F - j * .5F, z + .46F},
                      {.72F, .53F, .11F}, h > 1 ? mint : saffron);
    }
}
Vec3 Arena::next_waypoint(Vec3 from, Vec3 to) const {
    return basin_ ? to : navigation_->waypoint(from, to);
}

} // namespace bittitan
