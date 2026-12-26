// The freight incline shares the same static surfaces and Jolt boxes as the
// training yard. Batch local pieces separately so face cutting stays local.
namespace {
namespace depot {
constexpr Color ivory{.87F, .87F, .78F}, petrol{.10F, .32F, .39F}, orange{1, .4F, .075F},
    glass{.055F, .115F, .16F}, cyan{.29F, .94F, 1}, gold{1, .66F, .16F};

struct Port {
    Yard &y;
    std::vector<Arena::Section> &sections;
    std::vector<Arena::Lamp> &lights;
    size_t start;
    bool render;

    void finish(bool fine = true) {
        // Use the range's panel seams, drain slots and fasteners at pilot
        // scale. Avoid subdividing the full height of the cliff supports.
        if (!render) {
            y.mesh.vertices.clear();
            y.surfaces.clear();
            return;
        }
        emit_surfaces(y.mesh, y.surfaces, fine);
        y.surfaces.clear();
        push_mountain_section(y.mesh, sections, start);
        start = y.mesh.vertices.size();
    }
    void lamp(float x, float h, float z, Color c, float size = .6F, bool pulse = false) {
        lights.push_back({{x, h, z},
                          {},
                          c,
                          size,
                          size,
                          6.F,
                          pulse ? Arena::Lamp::Kind::beacon : Arena::Lamp::Kind::bulb});
    }
    // Thin tongues of windblown fines collect against the sheltering sides
    // of machinery. Use the same tile as the rim, with exposed steel between.
    void drift(float x, float h, float z) {
        const auto first = y.mesh.vertices.size();
        const auto key = static_cast<unsigned>(x * 17 + h + 3 * z);
        for (int row = -7; row <= 7; ++row) {
            const unsigned noise = scramble(key + static_cast<unsigned>(row));
            const float w = .19F * (8 - std::abs(row)) + .13F * float(noise % 10);
            const float depth = .044F + .008F * float(noise % 9);
            const float offset = .23F * row;
            const float at = x - .81F * offset;
            const Color dust = tone({.62F, .335F, .22F}, .86F + .025F * float((noise >> 5) % 10));
            y.mesh.box({at, h, z + offset}, {w, depth, .23F}, dust);
            if (noise % 3 != 0)
                y.mesh.box({at + w + .09F + .11F * float(noise % 5), h, z + offset},
                           {.14F + .12F * float(noise % 4), .038F, .2F}, dust);
        }
        for (size_t i = first; i < y.mesh.vertices.size(); ++i) {
            auto &v = y.mesh.vertices[i];
            v.normal = olympus::terrain_face(v.normal, false, 1.F);
        }
    }
    void deck(float x, float h, float z, float w, float d) {
        y.solid(x, h - 4, z, w, 4, d, slate);
        y.art(x, h - 3, z, w + .12F, .7F, d + .12F, orange);
        y.solid(x, h - 6, z, w - 2, 2, d - 2, marine);
        for (float dx = -w * .5F + 24; dx < w * .5F - 2; dx += 24)
            y.art(x + dx, h, z, .14F, .012F, d, marine);
        for (float side : {-1.F, 1.F}) {
            y.art(x + side * (w / 2 - .8F), h, z, .24F, .024F, d - .5F, cream);
            for (float t = -d / 2 + 3; t < d / 2; t += 9) {
                y.art(x + side * (w / 2 - 1.6F), h, z + t, 1.2F, .025F, .4F, saffron);
                y.art(x + side * w * .5F, h - 3.8F, z + t, .35F, 3.65F, 1.4F, marine);
            }
        }
    }
    void crate(float x, float h, float z, Color c) {
        y.solid(x, h, z, 6, 3, 3, c);
        for (float i = -2.7F; i < 3; i += .9F)
            y.art(x + i, h + .15F, z, .13F, 2.7F, 3.08F, marine);
        y.art(x, h + 2.8F, z, 6.08F, .22F, 3.1F, cream);
        y.art(x - 1.6F, h + 1.8F, z, 1.6F, .58F, 3.12F, ivory);
    }
};

#include "olympus_brake.inc"
#include "olympus_hoists.inc"
#include "olympus_launch.inc"
#include "olympus_rail.inc"
#include "olympus_summit.inc"

// Four flights return pilots to the rim after riding the cages up from C.
void switchback(Port &p) {
    auto &y = p.y;
    constexpr float rise = 60.25F / 180;
    for (int run = 0; run < 4; ++run) {
        const float side = run % 2 ? -1.F : 1.F;
        const float z = -3.F + 6.F * run;
        const float base = 1050 + rise * (run * 45);
        for (int i = 0; i < 45; ++i) {
            const float x = 138 + side * (i - 22) * .8F;
            const float h = 1050 + rise * (run * 45 + i + 1);
            y.solid(x, h - 2, z, .8F, 2, 6, i % 2 ? marine : slate);
            y.art(x - side * .3F, h, z, .14F, .022F, 5.25F, i % 5 ? cream : gold);
            if (i % 5 == 2) {
                for (float s : {-1.F, 1.F})
                    y.solid(x, h, z + s * 2.87F, .19F, 1.28F, .21F, petrol);
                y.art(x, h, z, .67F, .03F, .56F, gold);
                p.lamp(x, h + 1.28F, z + 2.85F, gold, .31F);
            }
        }
        const float h = 1050 + rise * ((run + 1) * 45);
        for (float s : {-1.F, 1.F}) {
            const float edge = z + s * 2.87F;
            girder(y, {138 - side * 18, base - 1.7F, edge}, {138 + side * 18, h - 1.7F, edge}, .48F,
                   .7F, petrol);
            girder(y, {138 - side * 18, base + 1.41F, edge}, {138 + side * 18, h + 1.41F, edge},
                   .2F, .22F, gold);
        }
        if (run != 3) {
            const float x = 138 + side * 21;
            y.solid(x, h - 2, z + 3, 6, 2, 12, slate);
            y.solid(x + side * 2.7F, h, z + 3, .53F, 1.35F, 12, petrol);
            y.art(x + side * 2.7F, h + 1.35F, z + 3, .63F, .15F, 12, gold);
            if (run != 0) {
                y.solid(x, 1033, z * .5F, 6, 3, z + 16, petrol);
                y.solid(x, 1036, -4, 5, 9, 6, marine);
                girder(y, {x, 1022, -7}, {x, 1034, z + 4}, 1.8F, 2, cream);
                y.solid(x, 1020, -7, 4, 25, 4, marine);
            }
            for (float dx : {-1.5F, 1.5F}) {
                const float bottom = run == 0 ? 1050.F : 1036.F;
                y.solid(x + dx, bottom, z + 3, 1.18F, h - 2 - bottom, 6, marine);
                y.art(x + dx, h - 4, z + 3, 1.68F, 1.8F, 6.6F, orange);
            }
            p.lamp(x + side * 2.24F, h + 1.58F, z + 3, gold);
        }
        p.finish();
    }
}

void footings(Port &p) {
    // Step the anchor beams back into the cliff, clear of the outboard drops.
    auto &y = p.y;
    for (float x : {58.F, 96.F, 146.F}) {
        for (auto [h, z] : std::array{std::pair{1050.F, -16.F}, std::pair{804.F, -60.F},
                                      std::pair{560.F, -144.F}}) {
            y.solid(x, h - 13, z + 31, 6, 8, 84, petrol);
            y.solid(x, 85, z, 5, h - 95, 6, marine);
            for (float dy = 28; dy < 140; dy += 28) {
                y.art(x, h - dy, z, 5.5F, 2, 6.4F, orange);
                girder(y, {x, h - dy, z}, {x, h - dy + 24, z + 26}, 2, 2, slate);
                y.solid(x, h - dy + 20, z + 26, 3.6F, 4, 29, petrol);
                y.art(x, h - dy + 2, z, 5.64F, .58F, 6.67F, cream);
            }
            y.solid(x, h - 12, z + 26, 3, 8, 8, orange);
            y.solid(x, h - 118, z + 26, 3, 106, 3, marine);
        }
        p.finish(false);
    }
}

// Two short entry bays at each level keep both teams off the point at spawn.
// Alternating offset blast screens break the direct shot between opposing pads.
void berths(Port &p) {
    auto &y = p.y;
    for (size_t k = 0; k < olympus::objectives.size(); ++k) {
        const auto &a = olympus::approaches[k];
        const float h = olympus::objectives[k].y, z = a.lane;
        for (float s : {-1.F, 1.F}) {
            const float edge = s < 0 ? a.west : a.east;
            const float x = edge + 14 * s;
            const Color paint = s < 0 ? petrol : rust;
            p.deck(edge + 12 * s, h, z, 24, 18);
            y.solid(edge + 23 * s, h, z, 2, 9, 18, marine);
            y.solid(x, h + 8, z, 19, 1, 18, paint);
            for (float t : {-1.F, 1.F}) {
                y.solid(x, h, z + 8 * t, 18, 8, 1.8F, paint);
                y.art(x, h + 1.5F, z + 7 * t, 17, .46F, .24F, ivory);
                y.solid(edge + 5 * s, h, z + 8 * t, 1.55F, 8, 2, slate);
                y.art(edge + 5 * s, h + 1, z + 8 * t, 1.7F, .68F, 2.1F, orange);
                y.art(x, h + 7.87F, z + 4 * t, 12, .16F, .48F, ivory);
                p.lamp(x, h + 7.62F, z + 4 * t, ivory, .66F);
                y.art(x, h, z + 4 * t, 14, .04F, .19F, gold);
            }
            y.solid(edge + 9 * s, h, z + 4.6F * s, 1.78F, 4, 6, petrol);
            y.art(edge + 9 * s, h + 3.87F, z + 4.6F * s, 1.93F, .35F, 6.12F, orange);
            y.solid(edge + 11 * s, h - 12, z, 4, 7, 13, marine);
            girder(y, {edge + 12 * s, h - 12, z}, {edge - 3 * s, h - 6, z}, 3, 2, slate);
            p.finish();
        }
    }
}

} // namespace depot
} // namespace
