#include "first_light_delivery.hpp"
#include "habitat_geometry.hpp"

namespace bittitan {
using namespace map_geometry;

// Heaven, on the morning of the first volley. The concourse sits a floor above the
// evacuation road. Keeping each district as a section lets the street and bridge
// share collision without submitting the entire ring to every shadow cascade.
namespace haven::arrival {
constexpr Color railBlue{.065F, .165F, .235F}, signal{1.F, .51F, .09F}, laneBlue{.12F, .49F, .71F},
    safety{.89F, .235F, .084F};
constexpr Color oxide{.59F, .156F, .104F}, graphite{.051F, .075F, .102F},
    workLight{.50F, 1.19F, 1.31F}, amberLamp{1.36F, .64F, .21F};
constexpr float turn = std::numbers::pi_v<float> * .5F;

// Trains on the yellow line use a pair of steel reaction rails. The continuous
// walking surface under the car stays even with the top of the rails.
void guideway(Block &b) {
    b.box(0, 8.46F, 52, 300, 1.29F, 4, iron, true);
    for (float s : sides) {
        b.box(0, 8.35F, 52 + s * 1.42F, 300, .74F, .91F, railBlue);
        b.box(0, 9.41F, 52 + s * 2.03F, 300, .17F, .08F, tram);
        b.plane(0, 9.762F, 52 + s * 1.33F, 300, .21F, porcelain);
        for (int i = -75; i < 75; ++i)
            b.box(2 * i + 1.F, 8.61F, 52 + s * 1.97F, .15F, .84F, .17F, bronze);
    }
    for (int i = -7; i <= 7; ++i) {
        const float x = 20.F * i;
        b.box(x, 0, 52, 2, 8.61F, 2.8F, stone, true);
        for (float s : sides)
            b.bar({x, 4, 52}, {x + 4.F * s, 8.4F, 52}, 1.22F, iron, true);
        b.bulb({x, 8.08F, 53.98F}, amber, .25F, 5);
    }
    for (float s : sides) {
        b.box(s * 148, 0, 52, 4, 21, 14, railBlue, true);
        b.panel({s * 145.95F, 9.7F, 52}, east * -s, 7, 6, soot, basalt);
        for (float side : sides)
            b.box(s * 145.63F, 9.7F, 52 + side * 3.5F, .52F, 6, .3F, tram);
    }
}

void shelter(Block &b, Vec3 entry, float s, float width, float h) {
    const float x = entry.x, y = entry.y, z = entry.z;
    const auto n = east * -s;
    b.box(x + s * 4, y - .56F, z, 8, .56F, width, iron, true);
    b.box(x + s * 4, y + h, z, 8, 2.6F, width + 4, railBlue, true);
    b.box(x + s * 8.25F, y, z, .5F, h, width, basalt, true);
    for (float f : sides) {
        const float edge = z + f * width * .5F;
        b.box(x + s * 4, y - .56F, edge + f, 8, h + .56F, 2, ivory, true);
        b.box(x - s * .03F, y, edge + f, .12F, h + 2.6F, .77F, iron);
        for (int j = 0; j < 4; ++j) {
            const float offset = x + s * (.15F + 2.F * j);
            b.box(offset, y + .18F, edge, .16F, h - .28F, .13F, jade);
            b.box(offset, y + h - .15F, z, .17F, .12F, width, mint);
        }
        b.panel({x - s * .18F, y + .35F, edge + f * .29F}, n, .19F, h - .43F, pine, mint);
    }
    // Recess the small shelter placard into the lintel beside the door lamp.
    b.panel({x - s * .06F, y + h + .17F, z}, n, 3.24F, .86F, basalt, deepBlue);
    lettering(b, {x - s * .08F, y + h + .33F, z}, n, "REFUGE", .106F, ivory);
    b.bulb({x + s * 2.F, y + h - .4F, z}, mint, .35F, 8);
}

#include "first_light_central.inc"

// Twin inclined suspension towers frame the bare sky above the impact.
// The laminated sides and seven breakaway lamps share these six-metre bays
// with the moving glass and power failure in first_light_effects.inc.
void bridge(Block &b) {
    constexpr Vec3 from{0, 10, 34}, hinge{0, 10, -14}, end{0, 6, -28};
    span_deck(b, from, hinge, 9, .72F, midnight);
    ramp_z(b, -4.5F, 4.5F, -28, -14, 6, 10, -1, midnight);
    for (const auto &[a, q] : {std::pair{from, hinge}, std::pair{hinge, end}}) {
        paving(b, a, q, 9, floorBlue, 1.12F);
        for (float s : sides) {
            const auto strip = [&](float x, float w, Color c, float y) {
                const Vec3 offset{x * s, y, 0};
                ribbon(b, a + offset, q + offset, w, c);
            };
            strip(3.6F, 1.23F, midnight, .031F);
            strip(3.12F, .059F, brassEdge, .044F);
            strip(3.66F, .46F, patina, .04F);
            strip(4.06F, .082F, ivory, .042F);
        }
    }
    for (float s : sides) {
        const float x = 4.43F * s;
        b.hull(x, 10, 10, .14F, 4.2F, 48);
        b.box(x, 8.99F, 10, .51F, 1.44F, 48, midnight);
        b.box(x, 9.35F, 10, .55F, .39F, 48, patina);
        b.box(x, 10.36F, 10, .55F, .1F, 48, copper);
        b.box(s * 4.12F, 11, 10, .175F, .106F, 48, opalWhite);
        b.box(s * 4.12F, 10.9F, 10, .114F, .069F, 48, ice);
        b.box(x, 14.04F, 10, .48F, .57F, 48, midnight, true);
        b.box(s * 4.16F, 14.05F, 10, .14F, .13F, 48, brassEdge);
        for (int i = 0; i <= 8; ++i) {
            const float z = 34.F - 6 * i;
            // Folded buttresses leave each tall window unobstructed.
            b.box(x, 10.33F, z, .32F, 4.3F, .44F, patina);
            b.box(x - s * .16F, 10.36F, z, .094F, 3.66F, .13F, bronze);
            b.box(x, 10.49F, z, .62F, .6F, .58F, midnight);
            b.box(s * 4.1F, 10.54F, z, .14F, .31F, .36F, ice);
            b.bar({x, 13.45F, z}, {s * 2.45F, 15.69F, z}, .49F, midnight, true);
            b.bar({x - s * .22F, 13.38F, z}, {s * 2.29F, 15.63F, z}, .09F, copper);
            b.bar({x, 13.4F, z}, {x + s * .99F, 15.55F, z}, .26F, bronze);
            b.box(s * 5.42F, 15.47F, z, .44F, .41F, .6F, railBlue);
            b.box(x, 8.83F, z, .88F, .74F, .88F, bronze);
            if (i == 8)
                continue;
            b.box(s * 5.42F, 15.5F, z - 3, .26F, .25F, 6, porcelain);
            b.bar({x, 9.19F, z}, {s * 5.74F, 8.07F, z - 3}, .31F, patina);
            b.bar({s * 5.74F, 8.07F, z - 3}, {x, 9.19F, z - 6}, .31F, patina);
            b.bulb({s * 3.94F, 10.64F, z}, ice, .16F, 4.2F);
            for (int j = 0; j < 18; ++j)
                b.plane(3.66F * s, 10.052F, z - (j + .5F) / 3, .49F, .086F, iron);
        }
        // Suspended span with an intentionally clear underside for the column.
        for (float z : {-10.F, 26.F}) {
            const float f = z < 0 ? 1.F : -1.F;
            const Vec3 foot{6.9F * s, 0, z}, knee{7.83F * s, 14, z},
                cap{10.73F * s, 26, z - 3.1F * f};
            b.box(foot.x, 0, z, 2.8F, 2.62F, 2.91F, midnight, true);
            b.bar(foot, knee, 1.52F, patina, true);
            b.bar(foot + up * 4, {s * 4.27F, 9.11F, z}, .94F, bronze, true);
            b.bar(knee, cap, 1.37F, opalWhite, true);
            b.bar(knee - east * s * .81F, cap - east * s * .81F, .15F, brassEdge);
            b.box(cap.x, cap.y - .34F, cap.z, 1.62F, .85F, 1.6F, midnight);
            b.bulb(cap + up * .74F, vermilion, .32F, 8, Block::Kind::beacon);
            for (int k = 0; k < 4; ++k) {
                const auto p = cap - up * (k * .59F);
                b.bar(p, {s * 4.54F, 9.52F, z + (k * 5 + 2) * f}, .144F, bronze);
            }
        }
        const auto edge = east * (s * 4.37F);
        baluster(b, hinge + edge, end + edge, patina);
        for (int i = 0; i < 7; ++i) {
            const Vec3 base = hinge + (end - hinge) * (i / 7.F);
            b.box(edge.x, 0, base.z, .53F, base.y, .64F, midnight, true);
            b.bulb(base + edge * .92F + up * .79F, tungsten, .15F, 4);
        }
    }
    for (int i = 0; i <= 8; ++i) {
        const float z = 34.F - i * 6;
        b.box(0, 15.41F, z, 5.27F, .51F, .52F, midnight, true);
        b.box(0, 15.3F, z, 4.86F, .13F, .31F, copper);
        b.box(0, 9.04F, z, 9, .26F, .47F, iron);
        b.box(0, 8.87F, z, 4, .16F, .32F, porcelain);
        b.bulb({0, 8.72F, z}, tungsten, .19F, 8);
    }
}

// Parcel lifts stand against the service buildings. The two above the
// concourse are cantilevered from the side walls to keep the exits clear.
void parcel_lifts(Block &b) {
    for (const auto &lane : delivery::lanes) {
        for (float x : {lane.pickup, lane.drop}) {
            const float y = lane.y, z = lane.z;
            if (z == 41.F) {
                const float wall = x < 0 ? -30.F : 36.F;
                b.box((x + wall) * .5F, y - .51F, z, std::abs(wall - x) + .4F, .39F, 1.36F, patina,
                      true);
                b.bar({wall, y - .97F, z - 1.05F}, {x, y - .27F, z - 1.05F}, .22F, bronze);
            } else {
                b.box(x, 0, z, 1.31F, y - .34F, 1.31F, midnight, true);
                for (float s : sides) {
                    b.box(x + s * .67F, .23F, z, .16F, y - .62F, .83F, bronze);
                    b.bar({x, y - 2.6F, z}, {x, y - .44F, z + s * 1.1F}, .33F, iron);
                }
            }
            b.box(x, y - .46F, z, 2.68F, .46F, 2.4F, iron, true);
            b.box(x, y - .15F, z, 2.78F, .11F, 2.49F, brassEdge);
            b.plane(x, y + .008F, z, 1.48F, 1.29F, midnight);
            for (float s : sides) {
                b.plane(x + s * .97F, y + .012F, z, .15F, 1.75F, ice);
                b.bulb({x + s * 1.26F, y + .05F, z}, ice, .16F, 2.6F);
            }
        }
    }
}
#include "first_light_hull.inc"
#include "first_light_transfer.inc"
#include "first_light_yards.inc"
} // namespace haven::arrival

void Arena::build_first_light() {
    int index = 0;
    const auto section = [&](auto build) {
        Block b{&geometry_, &lamps_};
        const auto begin = geometry_.vertices.size();
        b.floorY = 0;
        build(b);
        finish(b, *this, sections_, begin, index++, 0);
    };
    section(haven::arrival::roads);
    section(haven::arrival::guideway);
    section(haven::arrival::terminal);
    section(haven::arrival::platform);
    section(haven::arrival::bridge);
    section(haven::arrival::transfer_floor);
    section(haven::arrival::sortie_hoist);
    section(haven::arrival::parcel_lifts);
    section(haven::arrival::exchange);
    section(haven::arrival::freight);
    section(haven::arrival::hangar);
    section(haven::arrival::avenue);
    section(haven::arrival::extension);
    section(haven::arrival::launch);
    haven::texture_structure(geometry_);
    for (int i = 4; i <= 24; ++i)
        section([&](Block &b) { haven::skyline(b, i, haven::Condition::intact); });
    section(haven::arrival::lower_hull);
    for (float side : haven::sides)
        section([&](Block &b) { haven::arrival::bulkhead(b, side); });
    section(haven::martian_sky);
    // Leave only the spans hit during the attack to the moving geometry.
    const auto fixedRim = [&](int begin, int end) {
        section([&](Block &b) {
            haven::ring_city::rim_modules(b, begin, end, haven::Condition::intact);
        });
    };
    fixedRim(0, outer_ring::first);
    for (int i = outer_ring::past; i < outer_ring::count; i += 16)
        fixedRim(i, std::min(i + 16, outer_ring::count));
}

void outer_ring::draw_hull(birch::DrawList &scene, birch::DrawList &alpha, float open) {
    using namespace haven::ring_city;
    Block lock{&scene};
    lock.floorY = -12;
    const float a = angle(22);
    const Vec3 pivot = deck(a, -128, 0);
    // The double doors roll behind the two shoulders of the launch collar.
    const auto hatchStart = scene.vertices.size();
    for (float s : haven::sides) {
        const float x = s * (6.15F + 12.35F * open);
        lock.box(x, -4, 0, 12.32F, 3.8F, 24.5F, slateBlue);
        lock.box(x - s * 5.65F, -.22F, 0, .84F, .26F, 24.5F, opal);
        for (int j = -3; j <= 3; ++j) {
            lock.box(x, .03F, j * 3.12F, 10.2F, .33F, .53F, iron);
            lock.box(x - s * 4.47F, .34F, j * 3.12F, .86F, .18F, .41F, lightGold);
        }
    }
    for (auto &v : std::span{scene.vertices}.subspan(hatchStart)) {
        v.position = pivot + rotate(a, v.position);
        v.normal = rotate(a, v.normal);
    }
    // Tinted pressure panes between the ribs, viewed from the moving train.
    const float edge = angle(24) + sector * .5F;
    const Vec3 toe{0, 0, 94}, crown = deck(edge, 0, radius - radius / std::cos(sector * .5F));
    const auto low = toe + (crown - toe) * .14F, high = toe + (crown - toe) * .84F;
    for (int i = -4; i <= 4; ++i) {
        const Vec3 l{32.F * i - 16, 0, 0}, r{32.F * i + 16, 0, 0};
        for (auto p : {low + r, low + l, high + l, low + r, high + l, high + r})
            alpha.vertices.push_back(
                {p, birch::kEmissiveWorldNormal, {.28F, .61F, .75F, p.y > 20 ? .095F : .034F}});
    }
}

Vec3 outer_ring::center() {
    using namespace haven::ring_city;
    return rim_point((first + past) * .5F, 7, 0, rimPitch);
}

void outer_ring::draw_spans(birch::DrawList &scene, int strike) {
    using namespace haven::ring_city;
    Block b{&scene};
    for (int i = first; i < past; ++i) {
        const auto begin = scene.vertices.size();
        rim_modules(b, i, i + 1, haven::Condition::intact);
        const float seconds = (strike - impactTick) / 60.F;
        if (seconds <= 0)
            continue;
        // The two sides shear apart at different speeds, rotating around
        // their own centres. Let the fragments drift out of view in orbit.
        const auto pivot = rim_point(i + .5F, 7, 0, rimPitch);
        const float side = i < (first + past) / 2 ? -1.F : 1.F;
        const float t = std::min(seconds, 70.F);
        const auto velocity = Vec3{side * (7 + i % 3), side * (9 + i % 5), 13.F + 6.F * (i % 4)};
        const auto offset = pivot + velocity * t;
        const float spin = t * (i % 2 ? .25F : -.34F);
        const auto roll = [=](Vec3 v) {
            const float c = std::cos(spin), s = std::sin(spin);
            return rotate(side * .14F * t, {c * v.x - s * v.y, s * v.x + c * v.y, v.z});
        };
        for (auto k = begin; k < scene.vertices.size(); ++k) {
            auto &vertex = scene.vertices[k];
            vertex.position = offset + roll(vertex.position - pivot);
            vertex.normal = roll(vertex.normal);
        }
    }
}

} // namespace bittitan
