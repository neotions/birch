#include "map_facade.hpp"
#include "map_geometry.hpp"
#include "surface_mesh.hpp"
#include "uplink.hpp"

namespace bittitan {
using namespace map_geometry;

// Cordillera Azul. The intake, switchyard and hoist are real approaches to the
// same machine hall. The headless host builds the same solids and skips all trim.
namespace {
namespace uplink_map {
using namespace uplink;
constexpr std::array sides{-1.F, 1.F};

#include "uplink_cluster.inc"
#include "uplink_flora.inc"

constexpr Color oxideRed{.67F, .22F, .105F}, safety{1.F, .49F, .105F}, powder{.68F, .78F, .76F},
    sulfur{.89F, .75F, .26F}, petroleum{.085F, .235F, .23F}, graphite{.105F, .145F, .16F};

// Straight structural faces stay continuous across the decorative panel joints.
void running_plate(Block &b, Vec3 center, Vec3 normal, float span, float h, Color face,
                   Color accent) {
    const bool alongX = std::abs(normal.z) > .5F;
    const Vec3 p = center - normal * .28F;
    b.box(p.x, p.y, p.z, alongX ? span : .56F, h, alongX ? .56F : span, face, true);
    if (!b.draw)
        return;
    const int bays = int(span / 2.4F);
    const float step = span / float(bays);
    const Vec3 along = cross(normal, up);
    for (int i = 0; i < bays; ++i) {
        const float u = (float(i) + .5F) * step - span * .5F;
        const Color plate = tint(face, .92F + float(hash(unsigned(i)) % 7) * .026F);
        const Vec3 base = center + along * u + normal * .014F;
        b.panel(base + up * .22F, normal, step - .085F, h - .5F, tint(plate, .62F), plate);
        for (float s : sides) {
            const Vec3 foot = base + along * (s * (step * .5F - .16F)) + normal * .028F;
            for (float y : {.4F, h - .52F})
                b.panel(foot + up * y, normal, .095F, .095F, graphite, stone);
        }
        b.panel(base + up * (h - .18F), normal, step - .14F, .12F, graphite, iron);
        if (i % 3 == 0)
            b.glow(base + up * (h - .11F) + normal * .04F, normal, .68F, .07F, warmWork);
    }
    wallrun_strip(b, center + up * (h * .46F) + normal * .024F, normal, span - .5F, accent);
    for (float s : sides)
        b.bulb(center + along * (s * (span * .5F - .5F)) + up * (h * .46F + .18F) + normal * .10F,
               accent, .14F, 5.5F);
}

// Ribbed, corner-armoured transit cases. Grouped by landing so their colours
// and locks identify the equipment coming in along that route.
void flight_case(Block &b, Vec3 p, float w, float h, float d, Color paint) {
    b.box(p.x, p.y, p.z, w, h, d, paint, true);
    if (!b.draw)
        return;
    for (float s : sides) {
        b.box(p.x + s * (w * .5F - .13F), p.y, p.z, .18F, h + .04F, d + .06F, graphite);
        b.box(p.x, p.y + h - .18F, p.z + s * d * .5F, w, .11F, .085F, coal);
        const Vec3 f = north * s;
        const Vec3 face = p + f * (d * .5F + .025F);
        b.panel(face + up * .15F, f, w - .53F, h - .4F, tint(paint, .64F), paint);
        b.panel(face + up * (h * .44F) + f * .018F, f, .48F, .18F, stone, powder);
        b.panel(face + up * (h * .58F) + f * .018F, f, .48F, .05F, obsidian, iron);
        for (float a : sides) {
            b.box(p.x + w * .29F * a, p.y, p.z, .09F, h + .025F, d + .07F, iron);
            b.box(p.x + a * w * .5F, p.y + h * .53F, p.z + s * d * .23F, .09F, .12F, d * .26F,
                  coal);
        }
    }
}

// Narrow service flights use a single inclined collision face. A matching
// sloped soffit keeps the opening beneath the skywalk visible from below.
void service_flight(Block &b, float sx, float inner, float outer, float z, float width, float footY,
                    Color paint) {
    const auto point = [&](float t, float v) {
        return Vec3{sx * std::lerp(inner, outer, t), std::lerp(bridgeY, footY, t), z + v};
    };
    const float w = width * .5F;
    const Vec3 drop = up * .26F;
    const auto a = point(0, sx * w), c = point(1, -sx * w), d = point(0, -sx * w),
               e = point(1, sx * w);
    b.quad(a, e, c, d, iron, asphalt, true);
    b.quad(d - drop, c - drop, e - drop, a - drop, coal, coal, true);
    b.quad(a - drop, e - drop, e, a, coal, iron, true);
    b.quad(c - drop, d - drop, d, c, coal, iron, true);
    for (float s : sides) {
        const Vec3 lift = up * .89F;
        b.bar(point(0, s * (w - .09F)) + lift, point(1, s * (w - .09F)) + lift, .075F, paint, true);
        b.bar(point(0, s * (w - .09F)) + up * .47F, point(1, s * (w - .09F)) + up * .47F, .048F,
              iron, true);
    }
    if (!b.draw)
        return;
    for (float s : sides) {
        const auto edge = [&](float t) { return point(t, s * (w - .09F)); };
        b.bar(edge(0) - up * .08F, edge(1) - up * .08F, .22F, paint);

        for (int i = 0; i <= 7; ++i) {
            const auto f = edge(i / 7.F);
            b.bar(f, f + up * .92F, .082F, graphite);
            if (i % 3 == 0)
                b.bulb(f + up * .96F, warmWork, .1F, 3.5F);
        }
    }
    for (int i = 0; i < 32; ++i) {
        const float t = (float(i) + .5F) / 32.F;
        b.bar(point(t, -w + .24F), point(t, w - .24F), .055F, i % 8 ? graphite : powder);
    }
}

void skywalk(Block &b, Vec3 center, float length, float width, bool alongX, Color paint) {
    const Vec3 along = alongX ? east : north, side = alongX ? north : east;
    b.box(center.x, bridgeY - .3F, center.z, alongX ? length : width, .3F, alongX ? width : length,
          iron, true);
    const float run = length * .5F;
    for (float s : sides) {
        // Leave the north side of each cargo span open onto the roof stair.
        if (alongX && s < 0.F)
            continue;
        Vec3 edge = center + side * (s * (width * .5F - .085F));
        for (float y : {-.22F, .45F, .93F})
            b.bar(edge - along * run + up * y, edge + along * run + up * y, y < 0 ? .23F : .085F,
                  y == .45F ? iron : paint, y > 0.F);
        if (!b.draw)
            continue;
        for (int i = -2; i <= 2; ++i) {
            const Vec3 p = edge + along * (float(i) * run * .47F);
            b.bar(p, p + up * .96F, .095F, coal);
            if (i % 2 == 0)
                b.bulb(p + up * .99F, warmWork, .09F, 3.8F);
            if (i == 0)
                b.panel(p - side * (s * .02F) + up * .1F, side * s, run * .72F, .72F, coal, iron);
        }
        b.bar(edge - along * run - up * .45F, edge + along * run - up * .45F, .16F, copperBus);
    }
    for (int k = -9; k <= 9; ++k) {
        const Vec3 p = center + along * (float(k) * run / 10.F) + up * .012F;
        b.bar(p - side * (width * .5F - .24F), p + side * (width * .5F - .24F), .042F, graphite);
    }
    b.bulb(center - up * .45F, paint, .16F, 8.F);
}

void build_foundations_and_lanes(Block &b) {
    // 1. West (EEF) & East (MRA) Arrival Compounds: |x| in [32, 52.5], z in [-26, 26], top y = 1.2
    // m.
    for (float sx : sides) {
        b.box(sx * 42.25F, -2.8F, 0.F, 20.5F, 4.0F, 52.F, shadeLitter, true);
        // Compound-to-lane ramps across |x| in [24, 32]:
        const float xIn = sx * 24.F, xOut = sx * 32.F;
        const float x0 = std::min(xIn, xOut), x1 = std::max(xIn, xOut);
        const float yInN = 2.0F, yOut = 1.2F;
        // North ramp: z in [-25.5, -15.5], y = 2.0 at |x|=24 <-> y = 1.2 at |x|=32
        ramp_x(b, x0, x1, -25.5F, -15.5F, sx < 0.F ? yOut : yInN, sx < 0.F ? yInN : yOut, -2.5F,
               bankClay);
        // Center ramp: z in [-15.5, 15.5], y = 0.0 at |x|=24 <-> y = 1.2 at |x|=32
        ramp_x(b, x0, x1, -15.5F, 15.5F, sx < 0.F ? yOut : 0.F, sx < 0.F ? 0.F : yOut, -2.5F,
               wetConcrete);
        // South ramp: z in [15.5, 25.0], y = -1.2 at |x|=24 <-> y = 1.2 at |x|=32
        ramp_x(b, x0, x1, 15.5F, 25.F, sx < 0.F ? yOut : -1.2F, sx < 0.F ? -1.2F : yOut, -3.2F,
               iron);
        // Low divider curbs along z = +/-15.5 across |x| in [24, 32] so ramp edges stay crisp.
        b.box(sx * 28.F, -1.5F, -15.5F, 8.F, 3.75F, .38F, bunkerConcrete, true);
        b.box(sx * 28.F, -1.6F, 15.5F, 8.F, 3.05F, .38F, bunkerConcrete, true);
        // Outer perimeter walls sealing the ramp flanks and North terrace wings cleanly.
        b.box(sx * 25.F, -1.5F, -25.5F, 2.1F, 5.1F, .8F, karstStone, true);
        b.box(sx * 31.5F, -1.5F, -25.5F, 1.1F, 5.1F, .8F, karstStone, true);
        b.box(sx * 24.4F, 1.2F, -30.25F, .8F, 5.2F, 9.8F, karstStone, true);
        b.box(sx * 28.F, -2.4F, 24.85F, 8.2F, 4.85F, .36F, coal, true);
    }

    // 2. Cross-Plazas (|x| in [16.0, 24.0]):
    for (float sx : sides) {
        // Flat y = 0.0 plaza apron outside Compute Hall twin doors: |x| in [16, 24], z in
        // [-13.5, 12.5]
        b.box(sx * 20.F, -2.4F, -.5F, 8.0F, 2.4F, 26.F, wetConcrete, true);
        // Flat Pipe-Cut entry throat: |x| in [16, 19.2], z in [-19.5, -13.5] at y = 0.0
        b.box(sx * 17.6F, -2.4F, -16.5F, 3.2F, 2.4F, 6.0F, wetConcrete, true);
        // Flat South ramp corner shoulder: |x| in [16, 19.2], z in [12.5, 15.5]
        ramp_z(b, sx < 0.F ? -19.2F : 16.0F, sx < 0.F ? -16.0F : 19.2F, 12.5F, 15.5F, 0.F, -1.2F,
               -2.8F, iron);
        // Cross-plaza North ramp (|x| in [19.2, 24.0], z in [-19.5, -13.5]): y = 2.0 (north) -> 0.0
        // (south)
        const float rx0 = sx < 0.F ? -24.0F : 19.2F, rx1 = sx < 0.F ? -19.2F : 24.0F;
        ramp_z(b, rx0, rx1, -19.5F, -13.5F, 2.0F, 0.F, -2.4F, bankClay);
        // Cross-plaza South ramp (|x| in [19.2, 24.0], z in [12.5, 15.5]): y = 0.0 (north) -> -1.2
        // (south)
        ramp_z(b, rx0, rx1, 12.5F, 15.5F, 0.F, -1.2F, -2.8F, iron);

        // The cargo approach crosses the plaza, leaving the north/south
        // shortcut open underneath. Two recessed bays break up the apron.
        const Color marker = sx < 0 ? cryoCyan : telemetryAmber;
        skywalk(b, {sx * 20.16F, bridgeY, 0.F}, 7.68F, 3.6F, true, marker);
        service_flight(b, sx, 24.F, 34.5F, 0.F, 3.6F, 1.2F, marker);
        for (float sz : sides) {
            b.box(sx * 23.65F, 0, sz * 1.52F, .64F, 3.55F, .56F, graphite, true);
            b.box(sx * 23.65F, 0, sz * 1.52F, .72F, .4F, .64F, powder);
            b.box(sx * 23.65F, 2.1F, sz * 1.52F, .68F, .2F, .59F, marker);
            const float z = sz * 10.4F;
            // Keep the two lines into the loading doors clear, with cover
            // forcing a change of direction under each end of the walk.
            b.box(sx * 18.4F, 0, z, 2.6F, 1.16F, 3.3F, karstStone, true);
            b.box(sx * 18.4F, 1.16F, z, 2.52F, .09F, 3.22F, karstMoss);
            rainforest_rosette(b, sx * 18.4F, 1.25F, z + .6F, sz < 0 ? 34U : 38U, 1);
            rainforest_rosette(b, sx * 18.2F, 1.25F, z - .6F, 35U, 0);
            if (sz > 0)
                aguaje_palm(b, sx * 18.5F, 1.2F, z, 73U, true, .83F);
            if (b.draw) {
                for (int j = 0; j < 5; ++j) {
                    const float t = float(j) * 1.44F;
                    b.plane(sx * (16.95F + t), .017F, sz * 6.5F, 1.405F, 3.61F,
                            j % 2 ? iron : asphalt);
                    for (float edge : sides)
                        b.plane(sx * (16.95F + t), .024F, sz * 6.5F + edge * 1.64F, 1.34F, .084F,
                                j == 0 ? powder : marker);
                }
                for (float v : {3.88F, 9.1F, 13.35F, 17.1F, 22.86F}) {
                    const auto p = Vec3{sx * 24.06F, ground(24.06F, v * sz) + .023F, v * sz};
                    const auto q = Vec3{sx * 31.98F, ground(31.98F, v * sz) + .023F, v * sz};
                    b.bar(p, q, .098F, sz < 0 ? powder : safety);
                }
            }
        }
        flight_case(b, {sx * 18.7F, 0.F, sx * 3.1F}, 2.2F, 1.28F, 1.7F, petroleum);
        flight_case(b, {sx * 23.F, 0.F, -sx * 3.6F}, 1.8F, 1.86F, 1.56F, oxideRed);
    }
    b.box(0.F, -2.4F, -27.35F, 48.F, 4.4F, 15.7F, karstMoss, true);
    b.box(0.F, -2.4F, -15.75F, 32.F, 2.4F, 7.5F, asphalt, true);
    ramp_z(b, -3.2F, 3.2F, 12.F, 15.5F, 0.F, -1.2F, -2.8F, iron);
    for (float s : sides)
        b.box(s * 9.6F, -2.8F, 13.75F, 12.8F, 1.6F, 3.5F, karstDark, true);
    b.box(0.F, -2.F, 20.F, 48.F, .8F, 9.F, iron, true);
}

// The catchment is old enough for the trees to have grown through the
// original paving. Cold water enters behind the long wall-run at the back.
void build_intake(Block &b) {
    running_plate(b, {0.F, 0.F, -19.22F}, north, 29.F, 4.1F, iron, cryoCyan);
    running_plate(b, {0.F, 2.F, -34.75F}, north, 44.F, 4.8F, karstDark, cryoCyan);
    b.box(0.F, 4.1F, -19.5F, 29.2F, .12F, .64F, graphite, true);
    for (float s : sides) {
        const float x = s * 12.1F;
        for (int j = 0; j < 8; ++j) {
            const float u = s * (6.13F + float(j) * 1.76F);
            const unsigned k = hash(unsigned(j + 16) + unsigned(s > 0) * 387U);
            if (j == 3 || j == 4)
                continue;
            rainforest_rosette(b, u, 2.09F, -28.43F, k, j % 4);
            if (j % 2)
                rainforest_rosette(b, u + .51F, 2.1F, -28.75F, k + 13U, 0);
        }
        // The top of the water has to clear both the 2 m walkable foundation
        // and the trail surface. A submerged cosmetic slab would occlude it.
        b.plane(x, poolY, -31.5F, 13.F, 5.4F, {.095F, .395F, .39F});
        b.panel({12.F * s, poolY, -34.69F}, north, 3.F, 6.8F - poolY, {.31F, .64F, .65F},
                {.72F, .88F, .85F});
        b.box(x, 2.01F, -28.67F, 13.4F, .11F, .28F, karstDark);
        for (float t : sides) {
            b.box(x + 6.65F * t, 2.01F, -31.5F, .28F, .1F, 5.5F, karstDark);
            b.box(x + 4.7F * t, 2.F, -28.72F, 1.7F, .34F, .56F, graphite, true);
            b.glow({x + 4.7F * t, 2.24F, -29.02F}, -north, 1.3F, .095F, cryoCyan);
            b.bulb({x + 4.7F * t, 2.32F, -29.26F}, cryoCyan, .105F, 5.9F);
        }
        if (b.draw) {
            for (int i = 0; i < 8; ++i) {
                const float cx = s * (5.25F + float(i) * 1.86F);
                const float cz = -25.25F + std::sin(cx * .57F) * .61F;
                b.plane(cx, 2.012F, cz, 1.87F, 3.3F, tint(bankClay, i % 3 ? .88F : .99F));
                b.plane(cx, 2.018F, cz - .28F, 1.3F, 1.9F, i % 3 ? karstStone : karstDark);
                for (float t : sides)
                    b.plane(cx + t * .7F, 2.025F, cz + .24F, .065F, 1.52F, karstMoss);
            }
            for (int i = 0; i < 36; ++i) {
                const unsigned key = hash(unsigned(i) + (s > 0 ? 81U : 159U));
                const float u = s * (5.3F + float(key % 174) * .1F);
                const float v = -20.F - float((key >> 12) % 30) * .1F;
                b.plane(u, 2.016F, v, .8F + float(key % 10) * .13F, .88F,
                        i % 2 ? karstMoss : marshMoss);
                if (i % 3 == 0)
                    rainforest_rosette(b, u, 2.02F, v, key, i % 4);
            }
            for (int i = 0; i < 9; ++i) {
                const Vec3 p{s * (.6F + float(i) * 1.67F), 3.98F, -19.88F};
                b.box(p.x, 2.3F, p.z, 1.53F, 1.55F, .17F, petroleum);
                vine(b, p - north * .12F, .46F + float(i % 4) * .37F, hash(i + 47U));
            }
        }
        // Flanking the spillway, the living roots and rock form actual cover.
        emergent_tree(b, s * 17.12F, 2.F, -28.55F, s < 0 ? 303U : 809U, true, s < 0 ? .85F : .73F);
        bamboo_clump(b, s * 19.1F, 2.F, -22.1F, s < 0 ? 44U : 29U, true);
        aguaje_palm(b, s * 8.8F, 2.F, -21.6F, s < 0 ? 98U : 197U, true, .83F);
        understory_tree(b, s * 21.9F, 2.F, -30.4F, 591U, true);
        karst_outcrop(b, s * 10.4F, 2.F, -27.78F, 3.7F, 1.65F, 1.92F, 73U, true);
        karst_outcrop(b, s * 7.9F, 2.F, -22.7F, 2.7F, 1.68F, 1.32F, 81U, true);
        karst_outcrop(b, s * 20.4F, 2.F, -28.32F, 2.72F, 2.69F, 2.28F, 83U, true);
        // Offset pump housings make the muddy middle section bend towards
        // the wall-run or the water, so there is no straight spawn-to-spawn shot.
        const float u = s * 13.25F;
        b.box(u, 2.F, -23.55F, 2.32F, 2.1F, 2.92F, petroleum, true);
        b.box(u, 4.1F, -23.55F, 2.42F, .1F, 3.F, karstMoss);
        b.drum({u, 4.18F, -23.55F}, .83F, .14F, graphite);
        for (float t : sides) {
            const Vec3 face{u + t * 1.172F, 2.26F, -23.55F};
            b.panel(face, east * t, 2.38F, 1.52F, coal, iron);
            for (int i = 0; i < 7; ++i)
                b.panel(face + east * (t * .025F) + up * (.07F + .19F * i), east * t, 2.2F, .08F,
                        iron, stone);
            b.box(u + t * .9F, 2.F, -25.03F, .2F, 2.08F, .22F, copperBus);
        }
        b.bulb({u, 3.77F, -25.21F}, warmWork, .13F, 6.F);
        if (b.draw)
            rainforest_rosette(b, u, 4.2F, -22.52F, 855U, 1);
    }
    // Valve house and the independent floor of the trench below.
    b.box(0, 2.005F, -26.5F, 9.62F, .048F, 8.65F, iron);
    b.box(0, 5.5F, -26.5F, 9.6F, .38F, 8.6F, petroleum, true);
    b.box(0, 2.F, -27.12F, 3.6F, 1.4F, 1.7F, coal, true);
    b.box(0, 3.4F, -27.12F, 3.67F, .14F, 1.76F, stone);
    b.box(0, 5.79F, -26.5F, 9.65F, .096F, 8.69F, copperBus);
    for (float s : sides) {
        b.drum({s * 1.28F, 3.53F, -27.28F}, .57F, 1.97F, iron, true);
        for (float y : {3.64F, 4.88F})
            b.drum({s * 1.28F, y, -27.28F}, .61F, .13F, copperBus);
        b.glow({s * 1.28F, 4.36F, -26.69F}, north, .22F, .71F, cryoCyan);
        for (float z : {-30.2F, -22.8F}) {
            b.box(s * 4.2F, 2.F, z, .56F, 3.5F, .56F, graphite, true);
            b.box(s * 4.2F, 2.F, z, .67F, .7F, .67F, stone);
            b.box(s * 4.2F, 4.83F, z, .63F, .34F, .63F, safety);
            b.bar({s * 4.2F, 4.39F, z}, {s * 3.06F, 5.5F, z}, .17F, iron);
            b.bulb({s * 2.7F, 5.33F, z}, warmWork, .15F, 7.5F);
        }
        b.box(s * 4.66F, 5.26F, -26.5F, .18F, .34F, 8.53F, iron);
        if (b.draw)
            for (int k = 0; k < 8; ++k) {
                const float z = -30.F + float(k);
                b.plane(s * 2.22F, 5.9F, z, 4.32F, .94F, karstMoss);
                vine(b, {s * 4.85F, 5.89F, z}, .56F + .34F * float(k % 4), unsigned(k) * 67U);
            }
        b.bulb({s * 10.6F, 2.35F, -18.98F}, cryoCyan, .12F, 7.F);
    }
    b.glow({0, 3.03F, -26.24F}, north, 2.88F, .13F, cryoCyan);
    lettering(b, {0, 5.54F, -22.18F}, north, "02", .049F, powder);
    if (!b.draw)
        return;
    // Cable trays cross at lintel height, clear of the pilot's wall-run.
    for (float s : sides) {
        for (int j = -1; j <= 1; ++j) {
            const float x = 8.8F * s + j * .42F;
            b.bar({x, 5.56F, -12.3F}, {x, 5.56F, -18.72F}, .29F, j == 0 ? copperBus : iron);
            b.bar({x, 5.56F, -18.72F}, {x, 4.24F, -19.51F}, .29F, j == 0 ? copperBus : iron);
        }
        for (float z : {-13.3F, -15.8F, -18.24F})
            b.box(8.8F * s, 5.31F, z, 1.4F, .14F, .18F, graphite);
        b.glow({s * 8.8F, 5.39F, -15.69F}, north, 1.24F, .09F, warmWork);
        b.bulb({s * 8.8F, 5.26F, -15.8F}, warmWork, .11F, 7.F);
    }
    for (int i = -8; i <= 8; ++i) {
        float x = float(i) * 1.8F;
        b.plane(x, .014F, -15.67F, 1.74F, 5.8F, i % 3 ? iron : asphalt);
        b.plane(x, .019F, -17.99F, 1.7F, .65F, graphite);
        for (float q : {-.6F, -.3F, 0.F, .3F, .6F})
            b.plane(x + q, .024F, -17.99F, .062F, .65F, iron);
    }
    for (float z : {-18.81F, -18.41F}) {
        b.bar({-15.5F, .2F, z}, {15.5F, .2F, z}, .31F, z < -18.6F ? copperBus : iron);
        for (int i = -7; i <= 7; ++i)
            b.box(float(i) * 2.F, .02F, z, .16F, .38F, .38F, graphite);
    }
}

// The dish faces back across the ridge. One parabolic section generates the
// tiled skin, the box-truss ribs behind it and the four feed supports.
void reflector(Block &b) {
    b.box(0, -13.F, 33.65F, 4.6F, 17.6F, 3.24F, bunkerConcrete, true);
    b.drum({0, 4.6F, 33.65F}, 2.15F, 1.84F, graphite, true, 16);
    for (float s : sides) {
        b.bar({s * 1.64F, 5.5F, 33.65F}, {s * 1.64F, 10.9F, 40.4F}, 1.F, oxideRed, true);
        b.bar({s * 1.64F, 3.56F, 33.65F}, {s * 1.64F, 10.9F, 40.4F}, .52F, iron);
        b.bar({s * 1.64F, -9.F, 18.F}, {s * 1.64F, -2.F, 34.1F}, .81F, iron);
        b.bar({s * 2.2F, -10.F, 33.F}, {s * 2.2F, 4.65F, 33.F}, .3F, copperBus);
    }
    b.bar({-2.5F, 10.9F, 40.4F}, {2.5F, 10.9F, 40.4F}, 1.85F, coal);
    b.bar({0, 10.9F, 40.4F}, dishCenter, 2.45F, iron);
    b.drum({0, 5.86F, 33.65F}, 2.18F, .34F, safety, false, 16);
    const auto u = normalized(cross(up, dishAim)), v = cross(dishAim, u);
    constexpr int sectors = 32;
    constexpr float r = 8.65F;
    const auto skin = [&](float a, float d) {
        return dishCenter + (u * std::cos(a) + v * std::sin(a)) * d + dishAim * (d * d / 28.F);
    };
    for (int i = 0; i < sectors; ++i) {
        const float a = i * 2.F * std::numbers::pi_v<float> / sectors;
        const float t = (i + 1) * 2.F * std::numbers::pi_v<float> / sectors;
        const Vec3 rim = skin(a, r), edge = skin(t, r);
        for (int j = 0; j < 5; ++j) {
            const float ri = std::max(.24F, r * j / 5.F), ro = r * (j + 1) / 5.F;
            const Vec3 p = skin(a, ri), q = skin(t, ri), l = skin(a, ro), m = skin(t, ro);
            const Color ceramic = (j == 4 && i % 8 < 2)
                                      ? oxideRed
                                      : tint(porcelain, .82F + .035F * float((i + 2 * j) % 5));
            b.quad(p, l, m, q, ceramic, tint(ceramic, .97F), true);
            if (!b.draw)
                continue;
            const Vec3 skinDepth = dishAim * .086F;
            b.quad(q - skinDepth, m - skinDepth, l - skinDepth, p - skinDepth, iron, stone);
            b.bar(l, m, j == 4 ? .18F : .048F, j == 4 ? graphite : iron);
            b.bar(p, l, .066F, iron);
            if (i % 2 == 0)
                b.bar(p - dishAim * .16F, l - dishAim * .16F, .24F, iron);
        }
        if (!b.draw)
            continue;
        if (i % 4 == 0) {
            b.bar(dishCenter - dishAim * 1.3F, rim - dishAim * .2F, .19F, graphite);
            b.bulb((rim + edge) * .5F + dishAim * .12F, vermilion, .18F, 0, Block::Kind::beacon);
        }
        if (i % 8 == 3) {
            b.bar(skin(a, r * .86F), dishFocus - dishAim * .48F, .135F, graphite);
            b.bar(skin(t, r * .86F), dishFocus - dishAim * .48F, .075F, copperBus);
        }
    }
    if (!b.draw)
        return;
    b.bar(dishFocus - dishAim * 1.44F, dishFocus, .68F, graphite);
    b.bar(dishFocus - dishAim * .5F, dishFocus - dishAim * .2F, 1.F, safety);
    b.bulb(dishFocus, cryoCyan, .41F, 0.F, Block::Kind::beacon);
    for (int i = -3; i <= 3; ++i)
        b.box(float(i) * .52F, -.95F, 31.96F, .29F, 4.56F, .22F, iron);
}

// A stranded cable car is reachable from the east rail. The carriage has
// open doors, a floor, a roof and an opening through to the cliff.
void tram(Block &b) {
    constexpr float x = 10.F, z = 28.7F;
    b.box(x, -1.62F, z, 4.45F, .42F, 3.12F, coal, true);
    b.box(x, 1.48F, z, 4.46F, .22F, 3.12F, safety, true);
    for (float s : sides) {
        b.box(x + s * 2.07F, -1.2F, z, .23F, 1.17F, 3.F, oxideRed, true);
        b.box(x + s * 2.07F, 1.17F, z, .24F, .32F, 3.F, oxideRed, true);
        for (float t : sides) {
            b.box(x + s * 2.07F, -1.2F, z + t * 1.43F, .23F, 2.7F, .23F, graphite, true);
            b.box(x + s * 1.62F, -1.2F, z + t * 1.43F, .81F, 1.2F, .16F, safety, true);
            b.box(x + s * 1.62F, -.16F, z + t * 1.45F, .81F, .09F, .2F, powder);
            b.box(x + s * 1.62F, 1.17F, z + t * 1.43F, .81F, .31F, .18F, oxideRed);
        }
        b.box(x + s * 2.08F, 0, z, .18F, 1.27F, .12F, iron);
        b.bar({x + s * 1.2F, 1.7F, z}, {x + s * .65F, 5.86F, 29.F}, .23F, graphite);
        b.box(x + s * .65F, 5.76F, 29.F, .52F, .48F, 1.65F, iron);
        b.bar({x + s * .65F, 6.F, 29.F}, {88.F + s * .65F, -42.F, 142.F}, .095F, coal);
        b.bulb({x + s * 1.52F, 1.3F, z - 1.55F}, warmWork, .145F, 5.F);
    }
    b.box(8.35F, 5.26F, 29.F, 6.34F, .55F, 1.45F, oxideRed, true);
    b.bar({6.1F, 3.82F, 29.F}, {10.28F, 5.39F, 29.F}, .31F, graphite);
    b.box(5.94F, bridgeY, 29.F, .76F, 1.74F, 1.73F, iron, true);
    b.bulb({11.41F, 5.99F, 29.F}, vermilion, .2F, 0, Block::Kind::beacon);
}

void build_gondola_and_dish(Block &b) {
    // Only the central threshold is sheltered. Both steel stair flights and
    // the upper link can be traversed without spending a jump.
    b.box(0, -2.F, 28.25F, 13.6F, .8F, 7.5F, graphite, true);
    b.box(0, bridgeY - .32F, 26.4F, 13.4F, .32F, 9.8F, graphite, true);
    b.box(0, -1.2F, 31.85F, 5.2F, 1.09F, .24F, iron, true);
    for (float s : sides)
        b.box(s * 6.2F, -1.2F, 31.85F, 1.2F, 1.09F, .24F, iron, true);
    skywalk(b, {0, bridgeY, 16.91F}, 9.18F, 3.4F, false, safety);
    for (float s : sides) {
        service_flight(b, s, 6.7F, 20.3F, 22.8F, 2.6F, -1.2F, safety);
        b.box(s * 13.35F, -1.2F, 24.35F, 13.7F, .96F, .23F, iron, true);
        b.box(s * 6.66F, -1.2F, 28.2F, .24F, .92F, 7.36F, coal, true);
        b.box(s * 13.35F, -.24F, 24.35F, 13.68F, .09F, .25F, safety);
        b.box(s * 6.66F, -.28F, 28.2F, .25F, .1F, 7.5F, safety);
        for (float z : {22.1F, 30.56F}) {
            b.box(s * 6.05F, -1.2F, z, .62F, 4.73F, .65F, graphite, true);
            b.box(s * 6.05F, -1.2F, z, .72F, .8F, .76F, stone);
            b.bar({s * 6.F, 2.0F, z}, {s * 4.38F, 3.55F, z}, .24F, oxideRed);
            b.bulb({s * 4.5F, 3.21F, z}, warmWork, .2F, 8.F);
        }
        b.box(s * 3.78F, bridgeY, 27.72F, 2.48F, 1.25F, 2.28F, iron, true);
        b.drum({s * 3.78F, 5.1F, 27.72F}, .96F, .1F, graphite);
        for (int j = -3; j <= 3; ++j)
            b.plane(s * 3.78F + .2F * j, 5.21F, 27.72F, .094F, 1.46F, iron);
        flight_case(b, {s * 11.95F, -1.2F, 17.25F}, 3.2F, s > 0 ? 1.31F : 1.82F, 1.68F, oxideRed);
        flight_case(b, {s * 15.04F, -1.2F, 17.88F}, 2.66F, 1.12F, 1.55F, iron);
        b.box(s * 6.54F, 3.25F, 26.4F, .28F, .64F, 9.9F, oxideRed);
        b.box(s * 3.65F, 3.21F, 21.52F, 5.6F, .64F, .22F, oxideRed);
        b.glow({s * 3.72F, 3.45F, 21.39F}, -north, 4.88F, .125F, warmWork);
        for (int i = 1; i <= 5; ++i) {
            const float x = s * float(i) * 4.27F;
            b.bar({x, -1.96F, 24.1F}, {x, -10.F, 14.76F}, .5F, oxideRed);
            b.box(x, -1.97F, 20.F, .52F, .21F, 9.1F, graphite);
            if (i == 5)
                continue;
            b.box(x, -1.2F, 24.33F, .25F, 1.15F, .38F, graphite);
            b.bulb({x, -.03F, 24.33F}, warmWork, .14F, 5.1F);
            if (i <= 3) {
                b.box(x, -1.2F, 14.21F, .38F, .89F, .43F, graphite, true);
                b.box(x, -.49F, 14.21F, .42F, .11F, .48F, safety);
                b.bulb({x, -.42F, 14.48F}, safety, .14F, 6.F);
            }
        }
    }
    // Industrial hoist. Redundant outer drums shield the operator's aisle.
    b.box(0, -1.2F, 28.F, 4.5F, 1.48F, 2.35F, petroleum, true);
    for (float s : sides) {
        b.box(s * 1.7F, .28F, 28.F, .36F, 1.62F, 1.92F, iron, true);
        b.bar({s * .16F, 1.15F, 28.F}, {s * 1.6F, 1.15F, 28.F}, 1.36F, coal, true);
        for (int i = 0; i < 6; ++i)
            b.bar({s * (.23F + i * .22F), 1.15F, 28.F}, {s * (.33F + i * .22F), 1.15F, 28.F}, 1.43F,
                  i == 0 ? oxideRed : iron);
    }
    if (b.draw) {
        for (int i = -14; i <= 14; ++i) {
            const float x = i * 1.64F;
            b.plane(x, -1.186F, 19.82F, 1.59F, 8.47F, i % 3 == 0 ? graphite : asphalt);
            for (float z : {16.6F, 21.F}) {
                b.plane(x, -1.179F, z, 1.58F, .098F, safety);
                for (int j = -3; j <= 3; ++j)
                    b.plane(x + j * .19F, -1.176F, z + .53F, .097F, .7F, coal);
            }
        }
        for (int i = -6; i <= 6; ++i)
            b.plane(float(i), bridgeY + .012F, 26.37F, .972F, 9.31F, i % 2 ? iron : asphalt);
        for (int i = -2; i <= 2; ++i)
            b.plane(0, bridgeY + .024F, 24.8F + i * 1.3F, 2.76F, .17F, powder);
        b.panel({0, -.95F, 26.81F}, -north, 2.35F, 1.F, graphite, iron);
        b.glow({0, -.28F, 26.79F}, -north, 2.F, .135F, telemetryAmber);
    }
    reflector(b);
    tram(b);
}

// Old access cuts switch from patched decking to forest floor at the edges.
// Fine-grained basalt retains its vertex tint, including the shaded foot of
// each embankment, where the opaque paving tiles would erase the moss colour.
void service_yard(Block &b, float s, float end) {
    if (!b.draw)
        return;
    for (int i = 0; i < 20; ++i)
        for (int j = 0; j < 14; ++j) {
            const unsigned k = hash(unsigned(i * 127 + j + 51) + (end * s > 0 ? 73U : 0U));
            const float x = 32.5F + float(i), z = 11.6F + float(j);
            const float traffic = std::clamp(
                (z - 16.F) * .25F + .22F * std::sin(.77F * x) + forest_noise(k) * .47F, 0.F, 1.F);
            const bool path = std::abs(z - 20.43F) < .94F && x < 46.F;
            const Color patch =
                mix(karstDark, mix(karstMoss, shadeLitter, forest_noise(k + 2)), traffic);
            const float wet = .76F + .24F * forest_noise(k + 1);
            const float shade = std::clamp(std::min(51.5F - x, 25.3F - z) * .52F, .56F, 1.F);
            const auto first = b.draw->vertices.size();
            b.plane(s * x, 1.211F, end * z, 1.F, 1.F, tint(path ? bankClay : patch, wet * shade));
            for (auto v = first; v < b.draw->vertices.size(); ++v)
                b.draw->vertices[v].normal =
                    birch::encode_voxel_face(up, basaltTile, .74F * wet * shade);
            if (path || traffic < .48F || (k % 3 != 0 && z < 22.F))
                continue;
            const float r = .05F + .16F * forest_noise(k + 3);
            b.box(s * x, 1.214F, end * z, r, .04F, r * .73F, karstStone);
            const auto d = radial(6.28F * forest_noise(k + 4));
            const Vec3 p{s * x - .28F, 1.232F, end * z - .27F};
            leaflet(b, p, p + d * .32F, cross(d, up), .09F, .018F, leafLitter, marshMoss);
        }
    for (int j = 0; j < 5; ++j) {
        const float x = s * (32.94F + float(j) * 1.75F);
        b.plane(x, 1.223F, end * 11.85F, 1.72F, 1.46F, iron);
        b.plane(x, 1.234F, end * 11.42F, 1.48F, .11F, safety);
        for (int i = -3; i <= 3; ++i)
            b.plane(x + .209F * i, 1.24F, end * 12.18F, .072F, .57F, graphite);
    }

    // A steel riser feeds a cable bundle with strain relief at each end.
    // Keep the lines above the lanes and leave open sky over the gallery.
    const float x = s * 35.64F, z = end * 10.23F;
    b.box(x, 5.28F, z, .31F, 4.05F, .31F, graphite);
    b.box(x, 8.74F, z, .35F, .24F, 2.16F, iron);
    b.bar({x, 5.28F, z}, {s * 36.9F, 5.28F, z}, .46F, graphite);
    b.bar({s * 36.9F, 5.28F, z}, {x, 7.54F, z}, .18F, iron);
    b.bulb({x, 9.34F, z}, vermilion, .15F, 0.F, Block::Kind::beacon);
    for (int line = -1; line <= 1; ++line) {
        const float shift = float(line) * .68F;
        b.drum({x, 8.94F, z + shift}, .135F, .25F, copperBus, false, 8);
        const auto pt = [&](float t) {
            return Vec3{s * std::lerp(35.64F, 16.24F, t),
                        std::lerp(9.18F, 8.42F, t) - (5.3F + float(line) * .84F) * t * (1.F - t),
                        end * std::lerp(10.23F, 10.82F, t) + shift};
        };
        for (int k = 0; k < 10; ++k)
            b.bar(pt(k * .1F), pt((k + 1) * .1F), line == 0 ? .094F : .058F, graphite);
        b.box(s * 16.24F, 8.37F, end * 10.82F + shift, .36F, .24F, .28F, iron);
    }
    // Inset retaining courses behind the switchyard.
    for (int k = 0; k < 5; ++k) {
        const float u = s * (34.1F + 3.8F * k);
        b.box(u, 1.2F, end * 25.03F, 3.72F, 1.08F, .21F, karstDark);
        b.box(u, 2.31F, end * 25.02F, 3.72F, .15F, .23F, karstMoss);
        b.box(u + s * 1.68F, 1.2F, end * 24.97F, .2F, 3.37F, .27F, karstDark);
        for (int j = 0; j < 3; ++j) {
            const float v = u + .27F * float(j);
            vine(b, {v, 4.57F, end * 24.93F}, 1.48F + .78F * float((j + k) % 3),
                 unsigned(k * 7 + j));
        }
    }
}

// Floodlights and insulated water returns terminate at service panels. They
// live on the corner columns, away from the uninterrupted wall-run face.
void roof_edges(Block &b) {
    if (!b.draw)
        return;
    for (float s : sides)
        for (float t : sides) {
            const float x = 15.44F * s, z = 12.54F * t;
            for (float a : sides) {
                const float u = x + a * .27F;
                b.bar({u, .08F, z}, {u, 8.43F, z}, .18F, a > 0 ? copperBus : petroleum);
                b.bar({u, 8.43F, z}, {u, 8.67F, z - t * .52F}, .18F, a > 0 ? copperBus : petroleum);
                b.bar({u, 8.67F, z - t * .52F}, {u, 8.67F, z - t * (t < 0 ? .78F : 2.28F)}, .18F,
                      a > 0 ? copperBus : petroleum);
                for (int i = 0; i < 6; ++i)
                    b.box(u, .32F + float(i) * 1.46F, z, .24F, .105F, .24F, iron);
            }
            b.box(x, 7.81F, z, .87F, .33F, .64F, iron);
            b.box(x, 7.84F, z + t * .34F, .72F, .22F, .08F, warmWork);
            b.glow({x, 7.95F, z + t * .39F}, north * t, .67F, .19F, warmWork);
            b.bulb({x, 7.76F, z + t * .45F}, tint(warmWork, .77F), .19F, 9.F);
            for (int i = 0; i < 4; ++i) {
                const unsigned k = hash(83U * unsigned(i + 1) + unsigned(s + t + 2.F));
                const float v = s * (11.5F + .78F * i);
                b.box(v, 8.37F, t * 12.17F, .82F, .09F, .55F, karstMoss);
                vine(b, {v, 8.4F, t * 12.56F}, .6F + 1.54F * forest_noise(k), k);
                if ((k & 3U) == 1U)
                    rainforest_rosette(b, v, 8.45F, t * 12.11F, k, 0);
            }
        }
}

// The west dock receives cryogen dewars. The opposite cut is the open
// switchyard, identifiable by its oil coolers and copper insulators.
void utilities(Block &b, float side, float z) {
    const float x = side * 38.3F;
    const bool cold = side < 0;
    b.box(x, 1.2F, z, 3.2F, .3F, 3.4F, graphite, true);
    if (cold) {
        b.drum({x, 1.5F, z}, 1.36F, 3.9F, powder, true, 16);
        b.drum({x, 5.4F, z}, 1.17F, .29F, stone, true);
        if (!b.draw)
            return;
        for (float y : {1.68F, 2.72F, 4.58F, 5.13F})
            b.drum({x, y, z}, 1.4F, y == 4.58F ? .44F : .11F, y == 4.58F ? petroleum : iron);
        b.drum({x, 5.69F, z}, .47F, .3F, graphite);
        b.bar({x, 5.94F, z}, {x, 5.94F, z * .63F}, .21F, iron);
        b.bar({x, 5.94F, z * .63F}, {x, 5.19F, z * .63F}, .21F, iron);
        for (float t : sides)
            b.box(x - 1.31F, 1.5F, z + t * .43F, .19F, 3.83F, .17F, copperBus);
        b.glow({x - 1.39F, 3.68F, z}, -east, .25F, 1.28F, cryoCyan);
    } else {
        b.box(x, 1.5F, z, 2.76F, 2.85F, 2.96F, petroleum, true);
        b.box(x, 4.35F, z, 2.99F, .23F, 3.13F, graphite);
        for (int i = -1; i <= 1; ++i) {
            Vec3 insulator{x, 4.58F, z + i * .92F};
            b.drum(insulator, .18F, 1.25F, copperBus, true, 8);
            if (!b.draw)
                continue;
            for (int j = 0; j < 6; ++j)
                b.drum(insulator + up * (j * .182F), .32F, .098F, powder, false, 8);
            const auto joint = insulator + up * 1.21F;
            b.bar(joint, joint - east * 3.64F, .14F, copperBus);
            b.bar(joint - east * 3.64F, joint - east * 3.64F - up * 3.9F, .14F, iron);
        }
        if (!b.draw)
            return;
        for (float t : sides)
            for (int j = -5; j <= 5; ++j)
                b.box(x + 1.43F * t, 1.81F, z + j * .25F, .34F, 2.2F, .099F, iron);
    }
    b.bulb({x, 5.94F, z}, cold ? cryoCyan : safety, .19F, 6.F, Block::Kind::beacon);
}

void arrival(Block &b, float s) {
    const bool cold = s < 0;
    const Color accent = cold ? cryoCyan : telemetryAmber;
    const Color stripe = cold ? petroleum : oxideRed;
    b.box(s * 37.8F, 1.2F, 0, 3.2F, 3.7F, 16.4F, bunkerConcrete, true);
    b.box(s * 41.8F, 4.9F, 0, 13.6F, .38F, 21.6F, graphite, true);
    running_plate(b, {s * 51.15F, 1.2F, 0.F}, -east * s, 38.F, 5.F, cold ? iron : karstDark,
                  accent);
    b.box(s * 52.2F, 1.2F, 0.F, 1.2F, 6.5F, 52.F, karstDark, true);
    for (float t : sides) {
        b.box(s * 42.F, 1.2F, t * 25.5F, 20.5F, 3.4F, .8F, karstStone, true);
        b.box(s * 47.6F, 1.2F, t * 10.F, .64F, 3.7F, .64F, coal, true);
        b.box(s * 47.6F, 1.2F, t * 10.F, .72F, 1.F, .72F, stripe);
        b.bar({s * 47.6F, 3.47F, t * 10.F}, {s * 45.65F, 4.9F, t * 10.F}, .23F, iron);
        utilities(b, s, t * 14.77F);
        flight_case(b, {s * 34.25F, 1.2F, t * 17.1F}, 2.48F, 2.52F, 1.9F, stripe);
        flight_case(b, {s * 40.36F, 1.2F, t * 18.22F}, 1.82F, 1.18F, 1.64F, iron);
        b.box(41.8F * s, 4.6F, t * 10.64F, 13.75F, .66F, .34F, stripe);
        b.glow({s * 42.F, 4.68F, t * 10.84F}, north * t, 6.5F, .077F, warmWork);
        b.bulb({s * 42.5F, 4.44F, t * 6.F}, warmWork, .18F, 8.5F);
        b.bulb({s * 34.69F, 4.86F, t * 6.F}, accent, .16F, 8.8F);
        b.box(s * 39.97F, 1.2F, t * 15.F, .14F, 2.64F, .14F, graphite);
        b.box(s * 39.97F, 3.7F, t * 15.F, .46F, .24F, .35F, iron);
        b.bulb({s * 40.21F, 3.72F, t * 15.F}, tint(warmWork, .58F), .13F, 6.F);
        service_yard(b, s, t);
        // Forest grows through the abandoned outer service yards.
        bamboo_clump(b, s * 33.92F, 1.2F, t * 22.F, t < 0 ? 53U : 71U, true);
        aguaje_palm(b, s * 49.F, 1.2F, t * 20.7F, t < 0 ? 83U : 29U, true, .9F);
        karst_outcrop(b, s * 48.4F, 1.2F, t * 22.45F, 3.9F, 2.29F, 2.36F, 157U, true);
        understory_tree(b, s * 36.9F, 1.2F, t * 21.65F, 43U, true);
        if (!b.draw)
            continue;
        for (int i = 0; i < 9; ++i) {
            const float x = s * (33.7F + 1.91F * float(i));
            rainforest_rosette(b, x, 1.22F, t * (23.47F - .51F * float(i % 3)), unsigned(i + 34),
                               i % 4);
            vine(b, {x, 4.61F, t * 25.05F}, 1.F + .43F * float(i % 5), hash(i + 21U));
        }
        const Vec3 normal = east * t;
        const Vec3 wall{s * 37.8F + t * 1.614F, 1.2F, 0};
        b.panel(wall, normal, 15.9F, 3.6F, graphite, iron);
        b.panel(wall + normal * .021F, normal, 3.83F, 3.6F, stripe, tint(stripe, 1.24F));
        lettering(b, wall + normal * .04F + up * .97F, normal, cold ? "01" : "02", .30F, powder);
        for (float a : sides) {
            Vec3 p = wall + north * (a * 5.F) + normal * .04F;
            b.panel(p + up * .27F, normal, 4.98F, 2.89F, obsidian, graphite);
            for (int k = 0; k < 10; ++k)
                b.panel(p + up * (.42F + .25F * k) + normal * .031F, normal, 4.6F, .094F, graphite,
                        iron);
            b.glow(p + up * 3.27F + normal * .04F, normal, 4.85F, .105F, accent);
            b.box(s * 37.8F + t * 1.65F, 1.2F, a * 7.84F, .24F, 3.69F, .27F, copperBus);
        }
    }
    if (!b.draw)
        return;
    b.plane(s * 41.78F, 1.213F, 0, 19.46F, 22.2F, asphalt);
    for (int j = -5; j <= 5; ++j) {
        const float z = j * 1.98F;
        b.box(42.F * s, 4.65F, z, 12.96F, .26F, .18F, iron);
        b.plane(44.87F * s, 1.224F, z, 10.58F, .088F, graphite);
        b.plane(44.87F * s, 1.232F, z, .19F, 1.46F, powder);
        for (float t : sides)
            b.plane(s * 44.87F + t * 3.63F, 1.23F, z, .135F, 1.94F, safety);
    }
    b.box(35.13F * s, 4.71F, 0, .32F, .57F, 21.6F, stripe);
    for (int i = -5; i <= 5; ++i) {
        b.plane(41.8F * s, 5.298F, i * 1.88F, 12.88F, 1.83F, iron);
        b.plane(41.8F * s, 5.314F, i * 1.88F, 12.8F, .084F, graphite);
        b.panel({s * 51.58F, 6.24F, i * 4.F}, -east * s, 3.72F, 1.2F, karstStone, karstMoss);
    }
}

#include "uplink_ridge.inc"
#include "uplink_underpass.inc"

// Encode subtle voxel surface micro-texture on broad concrete, steel and stone slabs
// while preserving crisp vertex colors on rainforest foliage, glowing trims and sky vistas.
void texture_uplink(birch::DrawList &mesh) {
    auto &v = mesh.vertices;
    for (size_t i = 0; i + 2 < v.size(); i += 3) {
        if (std::max(std::abs(v[i].position.x), std::abs(v[i].position.z)) > 56.F)
            continue;
        const auto area =
            length(cross(v[i + 1].position - v[i].position, v[i + 2].position - v[i].position));
        const auto &n = v[i].normal;
        const auto c = v[i + 1].color;
        // Skip vibrant foliage greens, copper/amber accents, water and emissive trims.
        if (area < 1.8F || std::max({c.r, c.g, c.b}) - std::min({c.r, c.g, c.b}) > .16F ||
            c.g > c.r * 1.18F || c.r > .72F)
            continue;
        const unsigned material = n.y > .9F ? (c.r < .16F ? 4u : 1u) : (c.r < .24F ? 3u : 1u);
        for (auto j = i; j < i + 3; ++j) {
            const auto col = v[j].color;
            const float gain = (col.r * .21F + col.g * .72F + col.b * .07F) / tileLuma[material];
            v[j].normal =
                birch::encode_voxel_face(v[j].normal, material, std::clamp(gain, .24F, 1.F));
        }
    }
}

} // namespace uplink_map
} // namespace

void Arena::build_uplink(bool render) {
    int index = 0;
    auto section = [&](auto build) {
        Block b{render ? &geometry_ : nullptr, render ? &lamps_ : nullptr};
        const auto begin = geometry_.vertices.size();
        b.floorY = -24.F;
        build(b);
        finish(b, *this, sections_, begin, index++, 0);
    };
    section(uplink_map::build_foundations_and_lanes);
    section(uplink_map::build_compute_cluster);
    section(uplink_map::build_gondola_and_dish);
    section(uplink_map::build_intake);
    section(uplink_map::build_ridge);
    section(uplink_map::build_underpass);
    for (float s : uplink_map::sides)
        section([s](Block &b) { uplink_map::arrival(b, s); });
    if (!render)
        return;
    uplink_map::texture_uplink(geometry_);
    section(uplink_map::roof_edges);
    footprints_.push_back({0.F, 0.F, 32.F, 24.F, Landmark::building});
    footprints_.push_back({-12.1F, -31.5F, 13.F, 5.4F, Landmark::water});
    footprints_.push_back({12.1F, -31.5F, 13.F, 5.4F, Landmark::water});
    footprints_.push_back({0.F, -25.5F, 44.F, 9.F, Landmark::park});
    footprints_.push_back({0.F, 26.5F, 13.4F, 9.6F, Landmark::pier});
    footprints_.push_back({0.F, -50.F, 66.F, 7.F, Landmark::pier});
    footprints_.push_back({0.F, -29.42F, 4.4F, 34.15F, Landmark::pier});
    footprints_.push_back({0.F, 47.F, 20.F, 6.F, Landmark::pier});
    section(uplink_map::intake_forest);
    for (float s : uplink_map::sides)
        section([s](Block &b) { uplink_map::flank_forest(b, s); });
    section(uplink_map::gorge);
    section(uplink_map::cordillera);
}

} // namespace bittitan
