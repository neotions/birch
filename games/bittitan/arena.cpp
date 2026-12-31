#include "arena.hpp"
#include "game.hpp"
#include "assault.hpp"
#include "breakers.hpp"
#include "eden.hpp"
#include "fissure.hpp"
#include "heavenfall.hpp"
#include "uplink.hpp"
#include "gauntlet.hpp"
#include "olympus_materials.hpp"
#include "olympus_depot.hpp"
#include "surface_mesh.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <numbers>
#include <utility>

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

#include "kilnworks.inc"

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

namespace {
constexpr std::array<Vec3, 5> mountainFlags{
    {{-185.F, -2.5F, 0.F}, {0.F, 152.F, -294.F}, {0.F, 0.F, 16.F}, {0.F, 10.5F, 285.F},
     {185.F, -1.F, 0.F}}};
constexpr std::array<Vec3, 6> mountainSpawns{{{-330.F, 0.F, 0.F}, {-330.F, 0.F, -260.F},
                                              {-330.F, 0.F, 260.F}, {330.F, 0.F, 0.F},
                                              {330.F, 0.F, -260.F}, {330.F, 0.F, 260.F}}};

float smooth(float low, float high, float v) {
    const float t = std::clamp((v - low) / (high - low), 0.F, 1.F);
    return t * t * (3 - 2 * t);
}
unsigned scramble(unsigned n) {
    n ^= n >> 16;
    n *= 0x7feb352du;
    n ^= n >> 15;
    n *= 0x846ca68bu;
    return n ^ (n >> 16);
}
Vec3 mountain_outpost(int x, int z) {
    if (!x && !z)
        return feet(0, -36);
    const unsigned hash =
        (static_cast<unsigned>(x + 17) * 73856093u ^ static_cast<unsigned>(z + 17) * 19349663u) *
        2654435761u;
    return feet(x * Arena::spacing + static_cast<float>(hash % 41) - 20,
                z * Arena::spacing + static_cast<float>((hash >> 12) % 49) - 24);
}
float mountain_wetness(float x, float z) {
    return smooth(-80, 80, x + 26 * std::sin(z * .014F));
}
bool near_mountain_clear_zone(float x, float z, float radius) {
    const float r2 = radius * radius;
    for (const auto &f : mountainFlags) {
        const float dx = x - f.x, dz = z - f.z;
        if (dx * dx + dz * dz < r2)
            return true;
    }
    for (const auto &s : mountainSpawns) {
        const float dx = x - s.x, dz = z - s.z;
        if (dx * dx + dz * dz < r2)
            return true;
    }
    return false;
}
float relief(float x, float z) {
    const float dz = z + 294;
    // A shorter southern spur ends just before the runway. Keep the two
    // valley entrances shallow enough for the heaviest walker.
    const float r = std::hypot(x * .91F, dz * (dz > 0 ? 1.375F : 1.F));
    const float a = std::atan2(x, dz);
    const float ridge = std::sin(5 * a + .013F * r) + .56F * std::sin(9 * a - .024F * r);
    const float shoulder = std::max(0.F, 1.F - r / 308.F);
    const float mountain =
        shoulder * (181 + std::min(r, 95.F) * .18F * ridge * smooth(0, 110, std::abs(x)));
    const float hills = 10 * std::sin(.017F * x + .009F * z) + 7 * std::cos(.022F * z - .01F * x) +
                        3.7F * std::sin(.048F * x) * std::cos(.038F * z) +
                        2 * std::sin(.079F * z + .031F * x);
    const float rim = 46 * smooth(540, 697, std::max(std::abs(x), std::abs(z)));
    return mountain + rim + (.93F - .67F * shoulder) * hills * smooth(42, 144, std::hypot(x, z));
}
float mountain_height_sample(float x, float z) {
    float h = relief(x, z);
    // The runway joins the foothills gradually. Keep the slope below the
    // deck gentle even where the mountain's south ridge faces the strip.
    const float r = std::hypot(x * 1.23F, z + 7.F);
    h *= smooth(59, 70, r);
    // Polynomial smooth cap on the summit creates a flat Domination plateau for Flag B
    // without ever increasing the mountain's walkable flank slopes.
    constexpr float summitCap = 152.F, summitBlend = 12.F;
    const float diff = h - summitCap;
    if (diff >= summitBlend)
        h = summitCap;
    else if (diff > -summitBlend) {
        const float t = (diff + summitBlend) / (2.F * summitBlend);
        h -= summitBlend * t * t;
    }
    // Level subtle valley pads under A, D and E so capture rings and Titan drops sit cleanly.
    for (int k : {0, 3, 4}) {
        const auto &flag = mountainFlags[k];
        const float d = std::hypot(x - flag.x, z - flag.z);
        h = std::lerp(flag.y, h, smooth(18.F, 40.F, d));
    }
    return h;
}
Color mix_color(Color a, Color b, float f) {
    return {std::lerp(a.r, b.r, f), std::lerp(a.g, b.g, f), std::lerp(a.b, b.b, f)};
}
Color tone(Color c, float f) {
    return {c.r * f, c.g * f, c.b * f};
}
Color soil(Vec3 p, Vec3 normal, unsigned seed) {
    const float wet = mountain_wetness(p.x, p.z);
    const float band = std::sin(p.x * .033F + p.z * .06F + 3 * std::sin(p.z * .025F)) +
                       std::cos(p.z * .09F - p.x * .017F);
    const Color sand = mix_color({.74F, .43F, .24F}, {.98F, .77F, .47F}, .55F + .21F * band);
    const Color moss = mix_color({.14F, .27F, .16F}, {.50F, .66F, .27F}, .49F + .24F * band);
    const auto stone = mix_color({.59F, .32F, .21F}, {.33F, .40F, .37F}, wet);
    const float slope = 1 - normal.y;
    Color surface = mix_color(mix_color(sand, moss, wet), stone,
                              std::max(smooth(.04F, .24F, slope), smooth(62, 104, p.y)));
    surface = mix_color(surface, {.89F, .92F, .89F}, smooth(111, 142, p.y + band * 8 - 74 * slope));
    return tone(surface, .93F + (seed % 111) * .001F);
}
void landscape_tile(const Arena &arena, Yard &y, int ix, int iz, bool render) {
    constexpr int n = Arena::steps;
    birch::SectionMesh tile{};
    tile.section = {ix, 0, iz};
    tile.revision = 1;
    for (int j = 0; j <= n; ++j)
        for (int i = 0; i <= n; ++i) {
            const float x = ((ix + Arena::grid / 2) * n + i) * Arena::cell - Arena::extent;
            const float z = ((iz + Arena::grid / 2) * n + j) * Arena::cell - Arena::extent;
            tile.collisionVertices.push_back({x, arena.ground(x, z), z});
        }
    auto face = [&](unsigned a, unsigned b, unsigned c) {
        tile.collisionIndices.insert(tile.collisionIndices.end(), {a, b, c});
        if (!render)
            return;
        const auto &v = tile.collisionVertices;
        const auto normal = birch::normalized(cross(v[b] - v[a], v[c] - v[a]));
        const auto seed = scramble(a * 177 + b * 23 + c);
        for (auto i : {a, b, c})
            y.mesh.vertices.push_back({v[i], normal, soil(v[i], normal, seed)});
    };
    for (int j = 0; j < n; ++j)
        for (int i = 0; i < n; ++i) {
            const unsigned a = j * (n + 1) + i;
            face(a, a + n + 1, a + n + 2);
            face(a, a + n + 2, a + 1);
        }
    if (!y.physics.set_section_mesh(tile))
        throw std::runtime_error("Mountain terrain collision failed");
}
// Timber bunkhouses with a stepped rain roof and elevated fire lookouts.
void forest_station(Yard &y, Vec3 p, unsigned kind) {
    constexpr Color timber{.39F, .23F, .14F}, teal{.11F, .29F, .27F}, lamp{.96F, .77F, .35F};
    const auto [x, h, z] = p;
    if (kind % 2) {
        for (float dx : {-3.F, 3.F})
            for (float dz : {-3.F, 3.F}) {
                y.solid(x + dx, h - 7, z + dz, .84F, 19, .84F, timber);
                y.art(x + dx, h + 8, z + dz, 1, 1, 1, cream);
            }
        y.solid(x, h + 10, z, 10, 1, 10, teal);
        y.solid(x, h + 11, z, 6, 3, 6, timber);
        y.art(x, h + 12, z, 6.05F, 1.2F, 6.05F, lamp);
        y.solid(x, h + 14, z, 9, .7F, 9, teal);
        y.solid(x + 1, h + 14.7F, z, .45F, 7, .45F, slate);
        y.art(x + 1, h + 21.7F, z, .74F, .55F, .74F, saffron);
    } else {
        y.solid(x, h - 9, z, 11, 15, 15, timber);
        for (int i = 0; i < 5; ++i)
            y.solid(x, h + 6 + .76F * i, z, 13.F - i * 2, .76F, 17, teal);
        for (int i = -2; i <= 2; ++i) {
            y.art(x, h + 3, z + i * 2.8F, 11.08F, 1.65F, 1.84F, lamp);
            y.art(x, h - 1, z + i * 2.8F - 1.2F, 11.2F, 7, .26F, ink);
        }
        y.art(x, h, z, 3, 4, 15.1F, marine);
    }
}
// Wind-scoured adobe arches and striped extraction stacks.
void desert_station(Yard &y, Vec3 p, unsigned kind) {
    constexpr Color adobe{.79F, .48F, .27F}, ochre{.65F, .31F, .15F}, lime{.92F, .80F, .61F};
    const auto [x, h, z] = p;
    if (kind % 2) {
        for (int i = 0; i < 3; ++i) {
            const float top = 13.F + 5 * i, px = x + (i - 1) * 5;
            y.solid(px, h - 7, z, 4, top + 7, 5, ochre);
            for (int j = 0; j < 3; ++j)
                y.art(px, h + top - 2 - j * 2, z, 4.08F, 1, 5.08F, lime);
            y.solid(px, h + top, z, 4.8F, 1, 5.8F, ink);
            y.art(px, h + top + 1, z, 3, .24F, 4, saffron);
        }
    } else {
        for (float s : {-1.F, 1.F}) {
            y.solid(x, h - 10, z + s * 9, 7, 22, 5, adobe);
            y.solid(x, h + 10, z + s * 6, 7, 2, 2, ochre);
            y.art(x, h + 8, z + s * 9, 7.1F, .7F, 5.1F, lime);
        }
        y.solid(x, h + 12, z, 7, 3, 23, adobe);
        y.solid(x, h + 15, z, 8, .8F, 24, lime);
        for (int i = -3; i <= 3; ++i)
            y.art(x, h + 13, z + i * 3.F, 7.1F, 1, 1.4F, ink);
    }
}
void mountain_post(Yard &yard, const Arena &arena, std::vector<Arena::Footprint> &footprints,
                   int ix, int iz, unsigned seed, bool render) {
    const auto site = mountain_outpost(ix, iz);
    const bool high = std::hypot(site.x, site.z + 294) < 245;
    const float side = seed & 1 ? 1.F : -1.F;
    for (float sign : {-1.F, 1.F}) {
        const float x = site.x + sign * 23, z = site.z + sign * side * 11;
        const auto h = arena.ground(x, z);
        const bool wet = x > 0;
        const unsigned kind = (seed >> 3) ^ (sign > 0 ? 1U : 0U);
        if (!high && !near_mountain_clear_zone(x, z, 34.F)) {
            if (wet)
                forest_station(yard, {x, h, z}, kind);
            else
                desert_station(yard, {x, h, z}, kind);
            if (render)
                footprints.push_back(
                    {x, z, wet ? (kind % 2 ? 10.F : 13.F) : (kind % 2 ? 15.F : 8.F),
                     wet ? (kind % 2 ? 10.F : 17.F) : (kind % 2 ? 6.F : 24.F),
                     Arena::Landmark::building});
        }
        const auto bx = site.x + sign * 14, bz = site.z + 19;
        const auto base = arena.ground(bx, bz);
        if (!high && !near_mountain_clear_zone(bx, bz, 28.F)) {
            if (wet) {
                yard.solid(bx, base - 1.4F, bz, 5, 1.1F, 1.6F, ink);
                for (int i = 0; i < 3; ++i)
                    yard.solid(bx, base - .3F + i * .65F, bz, 5, .65F, 1.6F,
                               i == 1 ? rust : marine);
            } else {
                yard.solid(bx, base - 1.35F, bz, 5, 3.1F, 2, rust);
                yard.art(bx, base + 1.49F, bz, 5.1F, .21F, 2.1F, cream);
            }
        }
    }
}
void wilds(Yard &y, const Arena &arena, int ix, int iz, unsigned seed, bool render) {
    const auto site = mountain_outpost(ix, iz);
    auto random = [&]() {
        seed = scramble(seed + 331);
        return (seed & 65535) / 65536.F;
    };
    // Preserve approach lanes, flag rings and spawn pads. Conifers have solid trunks;
    // their crowns and small surface foliage are non-blocking.
    for (int n = 0; n < 116; ++n) {
        const float x = ix * Arena::spacing + (random() - .5F) * 135;
        const float z = iz * Arena::spacing + (random() - .5F) * 135;
        const float h = arena.ground(x, z), r = random();
        if (std::hypot(site.x - x, site.z - z) < 35 || (std::abs(x) < 23 && std::abs(z) < 78) ||
            h > 118 || near_mountain_clear_zone(x, z, 28.F))
            continue;
        const bool forest = mountain_wetness(x, z) > .49F;
        auto box = [&](float dx, float bottom, float dz, float width, float height, float depth,
                       Color tint) {
            if (render)
                y.mesh.box({x + dx - width * .5F, h + bottom, z + dz - depth * .5F},
                           {width, height, depth}, tint);
        };
        if (forest && n < 51 && h < 85) {
            const float height = 5 + r * 13, w = .32F + r * .48F;
            y.collide(
                {{x - w * .5F, h - 1, z - w * .5F}, {x + w * .5F, h + height * .86F, z + w * .5F}});
            box(0, -1, 0, w, height * .86F + 1, w, {.29F, .18F, .11F});
            for (int layer = 0; layer < 4; ++layer) {
                const float size = height * (.36F - .066F * layer);
                const auto c = tone(Color{.12F, .33F, .21F}, .64F + .21F * layer + .3F * r);
                box(0, height * (.27F + .17F * layer), 0, size, height * .18F, size, c);
            }
        } else if (!forest && n < 12) {
            const float rise = 1.8F + 11 * r * r, width = rise * .63F + 2;
            for (int level = 0; level < 3; ++level) {
                const float w = width * (1 - .21F * level),
                            bottom = level == 0 ? -3.F : rise * level / 3;
                const float top = rise * (level + 1) / 3;
                y.collide({{x - w * .5F, h + bottom, z - w * .39F},
                           {x + w * .5F, h + top, z + w * .39F}});
                box(0, bottom, 0, w, top - bottom, w * .78F,
                    level == 1 ? Color{.90F, .59F, .35F} : Color{.65F, .33F, .19F});
            }
        } else if (!forest && n < 27) {
            const float top = 1.1F + r * 2.2F;
            const Color sage{.28F, .43F, .22F};
            box(0, -.35F, 0, .42F, top + .35F, .44F, sage);
            box(.42F, top * .4F, 0, .53F, .27F, .31F, sage);
            box(.6F, top * .4F, 0, .28F, top * .4F, .31F, sage);
        } else {
            const Color c = forest ? Color{.43F, .63F, .23F} : Color{.68F, .46F, .26F};
            box(0, -.35F, 0, .74F, .55F + .43F * r, .64F, c);
            box(.23F, -.21F, .22F, .39F, .63F + r * .48F, .4F, tone(c, 1.17F));
        }
    }
}
void push_mountain_section(const birch::DrawList &mesh, std::vector<Arena::Section> &sections,
                           size_t begin) {
    const auto &v = mesh.vertices;
    if (v.size() == begin)
        return;
    Vec3 lo = v[begin].position, hi = lo;
    for (size_t i = begin; i < v.size(); ++i) {
        const auto p = v[i].position;
        lo = {std::min(lo.x, p.x), std::min(lo.y, p.y), std::min(lo.z, p.z)};
        hi = {std::max(hi.x, p.x), std::max(hi.y, p.y), std::max(hi.z, p.z)};
    }
    const auto size = (hi - lo) * .5F;
    sections.push_back(
        {begin, v.size() - begin, (lo + hi) * .5F, std::max({size.x, size.y, size.z}) + .1F});
}
} // namespace

#include "olympus_terrain.inc"
#include "olympus_depot.inc"

float Arena::mountain_height(float x, float z) const {
    if (heights_.empty())
        return 0.F;
    const auto index = [](float p) {
        return std::clamp((p + extent) / cell, 0.F, float(intervals));
    };
    const float a = index(x), b = index(z);
    const auto i = std::min(static_cast<int>(a), intervals - 1),
               j = std::min(static_cast<int>(b), intervals - 1);
    const auto at = [&](int dx, int dz) { return heights_[(j + dz) * (intervals + 1) + i + dx]; };
    const float u = a - i, v = b - j;
    return (1 - std::max(u, v)) * at(0, 0) + std::min(u, v) * at(1, 1) +
           std::abs(u - v) * (u > v ? at(1, 0) : at(0, 1));
}

void Arena::build_mountain(bool render) {
    Yard yard{geometry_, physics_, solids_, navigation_->blocks, {}};
    heights_.reserve((intervals + 1) * (intervals + 1));
    for (int j = 0; j <= intervals; ++j)
        for (int i = 0; i <= intervals; ++i)
            heights_.push_back(mountain_height_sample(i * cell - extent, j * cell - extent));
    constexpr int edge = grid / 2;
    for (int x = -edge; x <= edge; ++x)
        for (int z = -edge; z <= edge; ++z) {
            const auto begin = yard.mesh.vertices.size();
            landscape_tile(*this, yard, x, z, render);
            const unsigned seed = scramble(static_cast<unsigned>((x + 11) * 89 + z + 13));
            mountain_post(yard, *this, footprints_, x, z, seed, render);
            if (render)
                emit_surfaces(yard.mesh, yard.surfaces, false);
            yard.surfaces.clear();
            wilds(yard, *this, x, z, seed, render);
            if (render)
                push_mountain_section(yard.mesh, sections_, begin);
        }
    if (!render)
        return;
    footprints_.push_back({0.F, 16.F, 22.F, 54.F, Landmark::rail});
    // Bake contact shade once per shared lattice point after all buildings
    // and trees exist. It stays local to the ground under dense cover.
    constexpr auto row = intervals + 1;
    std::vector<float> shade(row * row, 0);
    for (const auto &section : sections_) {
        const auto last = section.begin + 6 * steps * steps;
        for (size_t i = section.begin; i < last; ++i) {
            auto &v = yard.mesh.vertices[i];
            const auto point = v.position;
            auto index = [](float pos) { return std::lround((pos + extent) / cell); };
            float &gain = shade[index(point.z) * row + index(point.x)];
            if (!gain) {
                const auto origin = point + Vec3{0, .17F, 0};
                gain = 1.F;
                for (float side : {-1.F, 1.F}) {
                    const auto hit = yard.physics.raycast(origin, {side * 6.F, 18.F, 3.F});
                    if (hit)
                        gain -= .27F * (1 - .72F * hit->fraction);
                }
            }
            v.color = tone(v.color, gain);
        }
    }
    const auto start = yard.mesh.vertices.size();
    yard.art(0, 0, 16, 22, .07F, 54, marine);
    for (float side : {-1.F, 1.F}) {
        yard.art(side * 9, .07F, 16, .55F, .018F, 54, saffron);
        for (int i = 0; i < 7; ++i) {
            yard.art(side * 6, .07F, 39.F - i * 8, 1, .02F, 3, cream);
            yard.art(side * 10, .07F, 39.F - i * 8, .5F, .15F, 1, mint);
        }
    }
    emit_surfaces(yard.mesh, yard.surfaces, false);
    push_mountain_section(yard.mesh, sections_, start);
}

namespace { void tank_section(Yard& y,Vec3 p,float b,float t,float h,Color c){course(y,p,b,t,h,c);} }
namespace {
// The plinth stays in the map after the removable pressure vessel bursts.
void pressure_vessel(Yard &y, assault::TankSite &siteTank, float u, float bank, float v, Color finish) {
    constexpr Color petrol{.064F, .135F, .165F}, signalOrange{.9F, .30F, .037F},
        carbon{.095F, .135F, .155F};
    y.collide({{u - 4.1F, bank - 1, v - 4.1F}, {u + 4.1F, bank + 1.8F, v + 4.1F}});
    tank_section(y, {u, bank - 1, v}, 5.3F, 5.3F, 2.8F, petrol);
    siteTank.pos = {u, bank + 8.8F, v};
    Yard vessel{siteTank.shell, y.physics, y.solids, y.navigationBlocks, {}};
    tank_section(vessel, {u, bank + 1.8F, v}, 5, 5, 10.2F, finish);
    for (int i = 0; i < 4; i++)
        tank_section(vessel, {u, bank + 2.45F + i * 2.59F, v}, 5.08F, 5.08F, .29F,
                     i == 3 ? signalOrange : carbon);
    tank_section(vessel, {u, bank + 12, v}, 5, 2.12F, 1.57F, slate);
    tank_section(vessel, {u, bank + 13.57F, v}, 2.12F, 2.12F, 1.45F, signalOrange);
}
} // namespace
#include "assault_map.inc"

Arena::Arena(Layout layout)
    : layout_(layout), range_(layout == Layout::range),
      basin_(layout != Layout::title && layout != Layout::fixture && layout != Layout::training &&
             layout != Layout::range && layout != Layout::olympus && layout != Layout::superflat &&
             layout != Layout::firstLight),
      navigation_(std::make_unique<Navigation>()) {
    if (first_light()) {
        build_first_light();
        return;
    }
    Yard yard{geometry_, physics_, solids_, navigation_->blocks, {}};
    if (assault()) { build_assault(); return; }
    if (superflat()) {
        // One continuous collider avoids seams. Subtle tile variation gives
        // the pilot a sense of speed without adding obstacles to the plane.
        yard.collide({{-extent, -1, -extent}, {extent, 0, extent}});
        constexpr int tiles = 128;
        const auto edge = [](int i) { return extent * (2.F * i / tiles - 1.F); };
        for (int z = 0; z < tiles; ++z) {
            for (int x = 0; x < tiles; ++x) {
                const auto shade = (x + z) % 2 ? Color{.35F, .49F, .31F} : Color{.32F, .46F, .28F};
                const Vec3 a{edge(x), 0, edge(z)}, b{edge(x), 0, edge(z + 1)};
                const Vec3 c{edge(x + 1), 0, edge(z + 1)}, d{edge(x + 1), 0, edge(z)};
                facet(yard, a, b, c, shade);
                facet(yard, a, c, d, shade);
            }
        }
        sections_.push_back({0, geometry_.vertices.size(), {}, extent});
        return;
    }
    if (olympus()) {
        build_olympus();
        depot::Port port{yard, sections_, lamps_, geometry_.vertices.size(),
                         layout != Layout::olympusHost};
        depot::ridge(port);
        depot::launch(port);
        depot::brake(port);
        depot::railhead(port);
        depot::hoists(port);
        depot::switchback(port);
        depot::footings(port);
        depot::berths(port);
        return;
    }
    if (layout == Layout::title) {
        const auto feet = player_spawn();
        yard.solid(feet.x, feet.y - 1.F, feet.z, 26.F, 1.F, 22.F, concrete);
        emit_surfaces(geometry_, yard.surfaces);
        finish_surfaces(geometry_, 0);
        return;
    }
    if (range_) {
        build_range();
        return;
    }
    if (basin_) {
        if (breakers()) {
            build_breakers();
            return;
        }
        if (uplink()) {
            build_uplink(layout == Layout::uplink);
            return;
        }
        if (heavenfall()) {
            build_heavenfall(layout == Layout::heavenfall);
            return;
        }
        if (fissure()) {
            build_fissure(layout == Layout::fissure);
            return;
        }
        if (eden()) {
            build_eden(layout == Layout::eden || layout == Layout::edenRoam);
            return;
        }
        downtown_ = roam() || layout == Layout::downtown || layout == Layout::downtownHost;
        mountain_ = layout == Layout::mountain || layout == Layout::mountainHost;
        if (downtown_)
            build_downtown(layout == Layout::downtown || layout == Layout::roam);
        else if (mountain_)
            build_mountain(layout == Layout::mountain);
        else
            build_city(layout == Layout::basin);
        return;
    }
    // Collision test deck for native motor, pilot co-op and weapon replays.
    // A live Gauntlet loads only its own scenery and collision.
    if (layout == Layout::fixture) {
        foundry(yard);
        emit_surfaces(geometry_, yard.surfaces);
        finish_surfaces(geometry_, 0);
        navigation_->build();
    }
    std::vector<Aabb> unusedRoutes;
    Yard training{training_, physics_, solids_, unusedRoutes, {}};
    training_floor(training);
    emit_surfaces(training_, training.surfaces);
    finish_surfaces(training_, course::origin);
    // The distant skyline doesn't need close-range panel tessellation.
    kilnworks::district(training);
    kilnworks::freight(training);
}

// The range looks north (-Z). Keep the central aisle and the flight approach open.
namespace {
constexpr Color porcelain{.88F, .92F, .91F}, pool{.12F, .67F, .74F}, cedar{.69F, .39F, .21F},
    spruce{.08F, .31F, .26F}, moss{.36F, .64F, .31F}, signal{1, .36F, .09F};

void alpine_valley(Yard &y) {
    // Irregular triangular ridges with a broken snow line.
    unsigned seed = 621;
    auto noise = [&] {
        seed = scramble(seed + 1);
        return (seed & 65535) / 65536.F;
    };
    for (int i = 0; i < 40; ++i) {
        const float angle = i * .15708F, r = 310 + noise() * 45;
        const Vec3 center{r * std::sin(angle), -6, r * std::cos(angle)};
        const float h = 62 + noise() * 116;
        const Vec3 summit = center + Vec3{noise() * 48 - 24, h, noise() * 35};
        Vec3 foot{}, snow{};
        for (int k = 0; k <= 12; ++k) {
            const float a = k * .523599F;
            auto p = center + Vec3{98 * std::sin(a), 0, 86 * std::cos(a)};
            auto q = p + (summit - p) * (.53F + .25F * noise());
            if (k) {
                facet(y, foot, p, snow, marine);
                facet(y, p, q, snow, {.41F, .50F, .56F});
                facet(y, snow, q, summit, porcelain);
            }
            foot = p;
            snow = q;
        }
    }
    for (float side : {-1.F, 1.F}) {
        for (int j = 0; j < 26; ++j) {
            const float z = -222 + j * 15.F, x = side * (135 + noise() * 25);
            const float h = 10 + noise() * 36;
            y.solid(x, -1, z, 27, h, 22, marine);
            y.art(x, h - 1, z, 27, .7F, 22, moss);
            y.art(x - side * 12, 0, z, 11, h * .62F, 14, slate);
        }
        for (int j = 0; j < 120; ++j) {
            const float x = side * (88 + noise() * 42), z = -211 + noise() * 207;
            const float h = 5 + noise() * 14;
            y.collide({{x - .26F, 0, z - .26F}, {x + .26F, h * .7F, z + .26F}});
            y.mesh.box({x - .26F, 0, z - .26F}, {.52F, h * .7F, .52F}, rust);
            for (int tier = 0; tier < 3; ++tier)
                course(y, {x, h * (.15F + tier * .21F), z}, h * (.22F - tier * .034F), .04F,
                       h * .47F, tier == 2 ? Color{.19F, .46F, .34F} : spruce);
        }
    }
    y.solid(-94, 0, -125, 29, 43, 19, slate);
    for (int i = 0; i < 11; ++i) {
        const float x = -97 + i * .85F;
        y.art(x, 0, -114.9F, .86F, 43.1F, 1.4F, i % 3 ? pool : mint);
        y.art(x, 0, -113, 1, noise() * 2 + 1, 4, porcelain);
    }
}

void garden(Yard &y, float x, float z) {
    course(y, {x, 0, z}, 2.35F, 2.35F, .48F, porcelain);
    course(y, {x, .48F, z}, 2.2F, 2.2F, .13F, moss);
    y.collide({{x - 1.7F, 0, z - 1.7F}, {x + 1.7F, .61F, z + 1.7F}});
    y.solid(x, .6F, z, .5F, 5, .5F, cedar);
    for (int i = 0; i < 8; ++i) {
        float a = i * 2.4F;
        Vec3 crown{x + std::cos(a) * 1.6F, 4.3F + i * .43F, z + std::sin(a) * 1.6F};
        girder(y, {x, 2, z}, crown, .22F, .22F, cedar);
        course(y, crown, 2, 1.35F, 1.55F, i % 2 ? moss : spruce);
    }
}

void campus_atrium(Yard &y) {
    y.art(0, 0, 34, 38, .025F, 30, porcelain);
    for (float side : {-1.F, 1.F}) {
        for (int i = 0; i < 9; ++i) {
            const float z = 21 + i * 3.F;
            y.art(side * 3.4F, .03F, z, .38F, .015F, 2.8F, marine);
            y.art(side * 3.4F, .05F, z, .08F, .01F, 1.5F, mint);
        }
    }
    for (float side : {-1.F, 1.F}) {
        y.art(3 * side, .026F, 28, .15F, .016F, 41, pool);
        y.solid(side * 18, 0, 35, 1, 12, 2, porcelain);
        y.solid(side * 18, 0, 20, 1, 12, 1, porcelain);
        y.solid(side * 18, 0, 48, 1, 12, 1, porcelain);
        y.solid(side * 17, 11, 34, 5, 1, 30, porcelain);
        y.art(side * 15, 10.8F, 34, .28F, .21F, 30, pool);
        for (int i = 0; i < 10; ++i) {
            float z = 20 + i * 3.F;
            girder(y, {side * 15, 11, z}, {0, 14, z}, .22F, .32F, porcelain);
        }
        garden(y, side * 11, 41);
        // Gallery steps and an open balustrade.
        for (int i = 0; i < 16; ++i)
            y.solid(side * 15, 0, 44 - i * .55F, 3, .25F * (i + 1), .55F, porcelain);
        y.solid(side * 15, 3.65F, 27, 3, .35F, 17, porcelain);
        y.solid(side * 13.6F, 4, 27, .13F, 1, 17, marine);
        y.art(side * 15, 3.58F, 27, .25F, .08F, 17, mint);
        for (float z : {24.F, 32.F, 40.F}) {
            y.art(side * 18, 0, z, .25F, 11, .25F, marine);
            girder(y, {side * 18, 7, z}, {side * 14.8F, 11, z}, .35F, .4F, cedar);
        }
    }
    y.solid(0, 0, 49, 39, 12, 1, marine);
    for (int i = -18; i <= 18; ++i)
        y.art(float(i), 0, 48.3F, .26F, 11, .45F, cedar);
    garden(y, -11, 28);
    y.art(9, .03F, 33, 8, .08F, 11, pool);
    for (int i = 0; i < 6; ++i)
        y.art(6 + i * .18F, .115F, 29 + i * 1.4F, 1.4F, .01F, .055F, mint);
    const auto base = campus::exhibit;
    course(y, base - Vec3{0, .54F, 0}, 3, 2.7F, .54F, marine);
    y.collide({base - Vec3{2, .65F, 2}, base + Vec3{2, 4.35F, 2}});
    for (int i = 0; i < 12; ++i) {
        const float a = i * .523599F;
        const Vec3 v{std::cos(a), 0, std::sin(a)};
        girder(y, base + v * 2.2F, base + v * 2.65F, .1F, .025F, mint);
    }
    for (float z : {24.F, 33.F, 42.F}) {
        y.solid(-8, 0, z, 3, .46F, 1, cedar);
        y.solid(-8, .46F, z + .44F, 3, .55F, .14F, marine);
        y.art(-8, .46F, z - .08F, 2.9F, .1F, .8F, mint);
    }
    // Tall window frames around the open exit.
    for (float x : {-12.F, -7.5F, 7.5F, 12.F})
        y.solid(x, 0, 20, .16F, 11, .16F, marine);
    for (float side : {-1.F, 1.F})
        y.collide({{side * 12.75F - 5.25F, 0, 19.975F}, {side * 12.75F + 5.25F, 10.7F, 20.025F}});
    y.collide({{-15, 11.08F, 19.5F}, {15, 11.12F, 48.5F}});
    y.art(0, 10.7F, 20, 36, .5F, .55F, porcelain);
}

void campus_labs(Yard &y) {
    y.solid(-35, 7, 25, 32, .65F, 29, porcelain);
    y.solid(-50, 0, 25, 1, 7, 29, slate);
    y.collide({{-50, 0, 11.98F}, {-20, 7, 12.02F}});
    for (float x : {-47.F, -38.F, -29.F, -20.F}) {
        y.solid(x, 0, 12, .4F, 7, .4F, porcelain);
        y.art(x, 6.8F, 25, .35F, .2F, 24, mint);
    }
    for (float x : {-44.F, -33.F, -23.F}) {
        y.solid(x, 0, 23, 5, 1, 2, marine);
        y.art(x, 1, 23, 5.2F, .12F, 2.2F, porcelain);
        // A suspended inspection head scans the armor cross sections.
        y.art(x, 3.1F, 23, .18F, 3.9F, .18F, marine);
        y.art(x, 2.85F, 23, 3, .25F, .65F, porcelain);
        y.art(x, 2.8F, 23, 2.8F, .05F, .52F, pool);
        for (float dx : {-2.3F, 2.3F}) {
            y.art(x + dx, 1.12F, 23, .18F, .85F, .18F, ink);
            y.art(x + dx, 1.95F, 23, .32F, .25F, .35F, signal);
        }
        for (int j = 0; j < 5; ++j) {
            float u = x - 1.6F + j * .8F;
            y.art(u, 1.12F, 23, .58F, .24F + j * .12F, 1, slate);
            y.art(u, 1.15F, 23.51F, .28F, .13F, .05F, signal);
        }
        y.solid(x, 0, 15, 4, .5F, 1, cedar);
        y.art(x, .5F, 15.46F, 4, .7F, .16F, spruce);
    }
    // The stairwell fills the east half of the cut in the deck.
    for (int j = 0; j < 20; ++j)
        y.solid(-26.5F - j * .5F, -5, 34, .5F, 5 - j * .25F, 8, porcelain);
    y.solid(-43, -5.4F, 34, 14, .4F, 8, slate);
    for (float z : {30.2F, 37.8F}) {
        y.solid(-43, -5, z, 14, 5, .4F, marine);
        y.art(-43, -1, z + (z < 34 ? .25F : -.25F), 13, .13F, .2F, pool);
    }
    y.solid(-46, -5, 34, 2, 2, 3, ink);
    for (int j = 0; j < 5; ++j)
        y.art(-44.94F, -4.5F + j * .3F, 34, .17F, .25F, 2.6F, j == 3 ? signal : cream);
    y.solid(-44, -.35F, 34, 12, .35F, 8, porcelain);
}

void campus_bays(Yard &y) {
    // A forward service bay faces the atrium across the deployment apron.
    y.solid(17, 7, 10, 10, .55F, 9, porcelain);
    y.solid(17, 0, 6, 10, 7, .55F, marine);
    y.collide({{15.6F, 0, 8.6F}, {18.4F, 3.5F, 11.4F}});
    for (float x : {13.F, 21.F}) {
        y.solid(x, 0, 13, .5F, 7, .5F, porcelain);
        y.art(x, 3, 13.28F, .5F, 1.8F, .1F, signal);
        y.art(x, 6.65F, 10, .32F, .35F, 9, pool);
    }
    y.art(17, 6.4F, 10, .8F, .6F, 8, saffron);
    y.art(17, 0, 10, 8, .07F, 7, slate);
    y.solid(71, 0, 39, 101, 14, 1, marine);
    y.solid(71, 14, 27, 101, .65F, 25, porcelain);
    y.art(71, 12.9F, 14.6F, 101, 1.1F, .5F, slate);
    for (auto bay : campus::bays) {
        if (bay.chassis == Chassis::light)
            continue;
        float x = bay.x;
        float w = is_aircraft(bay.chassis) ? 14.F : 8.F;
        y.solid(x - w * .5F, 0, 25, .65F, 14, 1, porcelain);
        y.art(x - w * .5F, 1, 24.45F, .68F, 3, .15F, signal);
        y.art(x, 0, 28, w, .05F, 12, slate);
        y.art(x, 13, 26, .6F, 1, 22, saffron);
        y.art(x, 11.9F, 29, 2, 1.1F, 3, ink);
        for (float side : {-1.F, 1.F}) {
            y.art(x + side * w * .45F, .06F, 28, .12F, .02F, 12, saffron);
            y.art(x + side * 2, 2, 38.4F, .5F, 10, .3F, pool);
            girder(y, {x + side * .6F, 12, 29}, {x + side * 2, 8, 29}, .09F, .09F, ink);
            y.art(x + side * 2, 7.5F, 29, .6F, .6F, 2, signal);
        }
        if (!is_aircraft(bay.chassis)) {
            // Counterweighted maintenance arms cradle the shoulder plates.
            for (float side : {-1.F, 1.F}) {
                const Vec3 elbow{x + side * 3.3F, 5, 29};
                girder(y, {x + side * 3.5F, 1, 31}, elbow, .55F, .65F, marine);
                girder(y, elbow, {x + side * 2.F, 3.5F, 27}, .36F, .4F, saffron);
                y.art(elbow.x, 4.65F, 29, .85F, .8F, .9F, signal);
                y.art(x + side * 2.F, 3.2F, 27, .4F, .7F, .45F, ink);
            }
        }
        if (!is_aircraft(bay.chassis))
            y.collide({{x - 1.3F, 0, 26.7F}, {x + 1.3F, frame(bay.chassis).height, 29.3F}});
        else
            y.collide({{x - 3, 0, 24}, {x + 3, 4, 34}});
    }
    auto pedestal = [&](Vec3 v, Color cap) {
        y.solid(v.x, 0, v.z, .7F, 1, .7F, ink);
        y.art(v.x, 1, v.z, .94F, .15F, .92F, porcelain);
        y.art(v.x, 1.15F, v.z, .65F, .11F, .56F, cap);
    };
    for (auto bay : campus::bays)
        pedestal(bay.console(), pool);
    for (auto s : campus::stations) {
        pedestal(s.button(false), signal);
        if (s.lane == campus::Lane::traverse)
            pedestal(s.button(true), pool);
    }
    for (int i = 0; i < 3; ++i) {
        float z = -30 - i * 35.F;
        y.art(-48, 0, z, 23, .065F, .75F, ink);
        y.art(-48, .065F, z, 23, .01F, .16F, mint);
        for (float x : {-59.F, -37.F})
            y.solid(x, 0, z, .6F, .5F, 1, signal);
    }
}
} // namespace

void Arena::build_range() {
    Yard yard{geometry_, physics_, solids_, navigation_->blocks, {}};
    // Wide flat deck supports ground walkers, pilot movement, and open-sky aircraft tests.
    // Split the slab around the below-grade impact lab.
    yard.solid(0, -6, -145, 480, 6, 350, concrete);
    yard.solid(0, -6, 99, 480, 6, 122, concrete);
    yard.solid(-145, -6, 34, 190, 6, 8, concrete);
    yard.solid(107, -6, 34, 266, 6, 8, concrete);
    campus_atrium(yard);
    campus_labs(yard);
    pressure_vessel(yard, crossingTanks_.emplace_back(), -68, 0, -65, cream);
    const auto pad = campus::BombDrill::site;
    yard.solid(pad.x, 0, pad.z, 1.55F, .83F, 1.F, marine);
    yard.art(pad.x, .83F, pad.z, 1.67F, .09F, 1.12F, slate);
    for (float side : {-1.F, 1.F}) {
        yard.art(pad.x + side * .65F, .08F, pad.z, .12F, .75F, 1.03F, saffron);
        for (int j = -2; j <= 2; ++j) {
            yard.art(pad.x + side * 2.4F, .01F, pad.z + j, .12F, .02F, .7F, saffron);
            yard.art(pad.x + j, .01F, pad.z + side * 2.4F, .7F, .02F, .12F, saffron);
        }
    }
    campus_bays(yard);
    // Distant cliff faces need no floor seams or form-tie geometry.
    Yard valley{geometry_, physics_, solids_, navigation_->blocks, {}};
    alpine_valley(valley);
    emit_surfaces(geometry_, valley.surfaces, false);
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
    // The apron markings lead from the ready bay to the walker pad.
    for (float x : {24.F, 34.F}) {
        yard.art(x, .065F, 8, .17F, .02F, 14, porcelain);
        for (int i = 0; i < 7; ++i)
            yard.art(x + .45F, .065F, 2 + i * 2.F, .68F, .02F, .35F, saffron);
    }
    for (float x : {-62.F, -34.F, -27.F, -10.F, 0.F, 65.F}) {
        yard.art(x, .035F, -73, .2F, .012F, 145, porcelain);
        for (int j = 1; j <= 6; ++j) {
            const float z = -20.F * j;
            yard.art(x, .05F, z, 1.6F, .02F, .3F, pool);
            yard.art(x, .05F, z + .6F, .85F, .02F, .15F, porcelain);
        }
    }
    // Repeated backstop modules and raised side ribs give the lanes scale.
    for (int j = -8; j <= 8; ++j) {
        const float x = j * 9.F;
        yard.solid(x, 0, -163, 1.3F, 16, 2, porcelain);
        yard.art(x, 5, -161.95F, .65F, 9, .14F, pool);
        yard.art(x, 1, -161.95F, .66F, 2, .14F, signal);
    }
    for (float side : {-1.F, 1.F}) {
        for (int j = 0; j < 8; ++j) {
            const float z = -j * 20.F;
            yard.solid(side * 78, 0, z, 2, 8, 3, porcelain);
            yard.art(side * 76.95F, 2, z, .15F, 4, 2, pool);
            girder(yard, {side * 78, 7, z}, {side * 74, .1F, z}, .75F, .7F, slate);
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
bool Arena::inside(birch::Vec3 p, float margin) const {
    if (assault())
        return p.z > -1255 + margin && p.z < 1005 - margin && p.x > -85 + margin &&
               p.x < assault_east(p.z) - margin;
    if (olympus())
        return std::max(std::abs(p.x), std::abs(p.z)) < olympusExtent - margin;
    if (fissure())
        return fissure::in_bounds(p, margin, true);
    if (breakers())
        return breakers::inside(p, margin);
    if (uplink())
        return std::abs(p.x) < uplink::halfLength - margin &&
               std::abs(p.z) < uplink::halfWidth - margin;
    if (heavenfall() || first_light())
        return std::abs(p.x) < orbital::halfLength - margin &&
               std::abs(p.z) < orbital::halfWidth - margin;
    return std::max(std::abs(p.x), std::abs(p.z)) < (eden()      ? eden::flightLimit
                                                     : downtown_ ? downtownExtent
                                                     : range_    ? rangeExtent
                                                                 : extent) -
                                                        margin;
}

float Arena::ground(float x, float z) const {
    if (breakers())
        return breakers::ground(x, z);
    if (first_light())
        return 0.F; // The road continues beneath the bridge. Raised decks have their own collision.
    if (assault())
        return bittitan::assault::surface(x, z);
    if (uplink())
        return uplink::ground(x, z);
    if (olympus())
        return olympus_height(x, z);
    if (fissure())
        return fissure::ground(x, z);
    if (heavenfall())
        return orbital::ground(x, z);
    if (eden())
        return eden_ground(x, z);
    if (mountain_)
        return mountain_height(x, z);
    if (downtown_)
        return downtown_ground(x, z);
    if (!basin_ || x >= quayX)
        return 0.F;
    const float offset = std::abs(std::remainder(z, spacing));
    return x >= -653.F && offset <= 39.F ? 0.F : -1.6F;
}

bool Arena::on_deck(Vec3 feet, float radius) noexcept {
    return std::abs(feet.x) < 23.F - radius && feet.z < 28.F - radius && feet.z > -138.F + radius;
}
Vec3 Arena::next_waypoint(Vec3 from, Vec3 to) const {
    return basin_ ? to : navigation_->waypoint(from, to);
}

} // namespace bittitan
