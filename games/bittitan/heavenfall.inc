// A segment of the rotating habitat. The broken rim faces +Z and the axis runs east-west.
// Structural parts and traversal surfaces are authored once for the server and the client.
namespace {
namespace haven {
using namespace orbital;
constexpr Color brass{.92F, .48F, .11F}, enamel{.97F, .92F, .77F}, basalt{.09F, .12F, .17F},
    jade{.095F, .50F, .37F}, plum{.65F, .18F, .30F}, azure{.13F, .38F, .68F},
    honey{1.F, .79F, .31F}, oak{.48F, .26F, .14F}, sea{.075F, .56F, .67F};
constexpr std::array sides{-1.F, 1.F};

// Transform both meshes together so a tilted train still stops a round on its painted skin.
template <class Make> void place(Block &b, Vec3 pivot, float yaw, float roll, Make make) {
    const auto first = b.draw ? b.draw->vertices.size() : 0;
    const auto start = b.shape.collisionVertices.size();
    const auto lampStart = b.lights ? b.lights->size() : 0;
    make();
    const float c = std::cos(yaw), s = std::sin(yaw), a = std::cos(roll), d = std::sin(roll);
    auto rotate = [=](Vec3 p) {
        const float x = a * p.x - d * p.y;
        return Vec3{c * x - s * p.z, d * p.x + a * p.y, s * x + c * p.z};
    };
    if (b.lights)
        for (auto i = lampStart; i < b.lights->size(); ++i) {
            auto &light = b.lights->at(i);
            light.center = pivot + rotate(light.center);
            light.normal = rotate(light.normal);
        }
    for (auto i = start; i < b.shape.collisionVertices.size(); ++i)
        b.shape.collisionVertices[i] = pivot + rotate(b.shape.collisionVertices[i]);
    if (b.draw)
        for (auto i = first; i < b.draw->vertices.size(); ++i) {
            auto &v = b.draw->vertices[i];
            v.position = pivot + rotate(v.position);
            v.normal = rotate(v.normal);
        }
}

enum class Condition { intact, breached };

#include "heavenfall_detail.inc"

void cargo(Block &b, float x, float y, float z, Color paint, float w = 9, float h = 4,
           float depth = 4) {
    b.box(x, y, z, w, h, depth, paint, true);
    for (float side : sides) {
        for (float dy : {.12F, h - .16F})
            b.box(x, y + dy, z + side * depth * .5F, w, .12F, .09F, iron);
        for (float t = .5F; t < w; t += .66F)
            b.box(x - w * .5F + t, y + .25F, z + side * depth * .5F, .16F, h - .5F, .06F,
                  tint(paint, 1.2F));
        const float end = x + side * w * .5F;
        for (float f : {-.41F, -.08F, .08F, .41F})
            b.box(end, y + .05F, z + depth * f, .13F, h - .1F, .12F, stone);
        b.box(end, y + h * .46F, z, .18F, .12F, depth * .68F, iron);
        b.box(end, y + h * .74F, z + .27F * depth, .14F, .46F, .63F, enamel);
        b.box(end, y + h * .56F, z + .27F * depth, .15F, .17F, .63F, amber);
    }
}
void planter(Block &b, float x, float y, float z, float width, float depth, unsigned n = 1) {
    b.box(x, y, z, width, 1.16F, depth, porcelain, true);
    b.box(x, y + .22F, z, width + .08F, .2F, depth + .08F, brass);
    b.box(x, y + 1.16F, z, width - .28F, .1F, depth - .28F, oak);
    for (int k = 0; k < int(width); ++k) {
        const unsigned seed = hash(n * 119 + k);
        const float dx = x - width * .5F + .55F + k;
        b.box(dx, y + 1.23F, z, .94F, .36F + .07F * (seed % 6), depth - .5F,
              mix(pine, jade, (seed % 12) * .08F));
        for (float s : sides)
            b.box(dx, y + 1.62F, z + s * (depth * .5F - .35F), .42F, .22F, .36F,
                  seed % 3 ? plum : honey);
    }
}

#include "heavenfall_breach.inc"
#include "heavenfall_gardens.inc"
#include "heavenfall_orbit.inc"
#include "heavenfall_station.inc"

// The concessions use station stairs, finishes and lighting.
#include "heavenfall_quarter.inc"

// Wall-run skins use the terminal and dry dock finishes.
#include "heavenfall_runs.inc"

void district(Block &b) {
    for (float side : sides) {
        for (float z : laneZ) {
            const float y = grade(z);
            // Six recessed deployment bays, each with two offset exits.
            const float x = side * 125;
            b.box(x, y, z, 7, 9, 17, iron, true);
            b.box(x, y + 9, z, 8, .65F, 18, porcelain, true);
            b.box(side * 149, y, z, 2, 14, 45, glass, true);
            b.box(side * 148, y + 12, z, 4, 2, 46, porcelain, true);
            const auto team = side < 0 ? ice : vermilion;
            for (float f : sides) {
                refuge(b, x + f * 3.5F, y, z, f, team);
                b.box(x + f * 3.54F, y + 1, z, .18F, 6.9F, 16, glass);
                b.box(x + f * 3.6F, y + 6, z, .21F, .6F, 16, team);
                for (int j = -3; j <= 3; ++j)
                    b.box(x + f * 3.67F, y + 1, z + j * 2, .12F, 6.9F, .14F, stone);
                b.box(side * 147, y, z + f * 10, 2, 13, 1, iron, true);
                for (int j = 0; j < 5; ++j)
                    b.box(side * 147.9F, y + 1.7F * j, z + f * 16, .3F, .26F, 8, team);
                b.box(side * 139, y + .027F, z + f * 9, 14, .03F, .22F, team);
            }
            b.box(side * 138, y + 11, z, 20, .72F, 22, basalt, true);
            for (int j = -2; j <= 2; ++j)
                b.box(side * 139, y + 10.86F, z + j * 4, 14, .15F, .42F, honey);
            if (z == 0)
                concourse_entry(b, side);
        }
        for (float s : sides) {
            b.box(side * 147, -11, s * 34.5F, 6, 28, 24, iron, true);
            b.box(side * 136, -11, s * 34.5F, 17, 26, 11, glass, true);
            for (int i = 0; i < 8; ++i)
                b.box(side * 136, i * 3.F - 8, s * 34.5F, 17.3F, .24F, 11.25F, porcelain);
        }
        axial_docks(b, side, Condition::breached);
        // A torn skin and exposed ribs at the axial ends.
        for (int i = 0; i < 9; ++i) {
            const float z = i * 23.F - 92;
            b.box(side * 155, -14, z, 8, 44, 4, stone);
            b.bar({side * 155, 22, z}, {side * 149, 37, z + 17}, 2, iron);
            b.box(side * 155, 28, z, 12, 2, 9, brass);
            b.box(side * 150, 18, z, 2, 5, 2, vermilion);
        }
    }
}

} // namespace haven
} // namespace

void Arena::build_heavenfall(bool render) {
    int index = 0;
    auto section = [&](auto build) {
        Block b{render ? &geometry_ : nullptr, render ? &lamps_ : nullptr};
        const auto begin = geometry_.vertices.size();
        b.floorY = -28;
        build(b);
        finish(b, *this, sections_, begin, index++, 0);
    };
    section(haven::foundations);
    section(haven::district);
    section(haven::gardens);
    section(haven::station);
    section(haven::freight);
    section(haven::wall_routes);
    for (const auto &plot : haven::quarter) {
        section([&](Block &b) { haven::premises(b, plot); });
        if (render)
            footprints_.push_back({plot.x, plot.s * 34.5F, plot.width, 25, Landmark::building});
    }
    if (!render)
        return;
    haven::texture_structure(geometry_);
    footprints_.push_back({0, -68, 52, 14, Landmark::park});
    footprints_.push_back({0, 0, 57, 12, Landmark::rail});
    footprints_.push_back({0, 68, 32, 25, Landmark::pier});
    for (int i = 4; i <= 24; ++i)
        section([&](Block &b) { haven::skyline(b, i, haven::Condition::breached); });
    section(haven::orbit);
}
