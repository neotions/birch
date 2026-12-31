#include "fissure.hpp"
#include "map_geometry.hpp"
#include "surface_mesh.hpp"

namespace bittitan {
using namespace map_geometry;

// Fissure: Patagonian fjord 16v16 Domination map for Bit Titans.
// Structural geometry and traversal surfaces are authored once for host and client.
// clang-format off
#include "fissure_detail.inc"
#include "fissure_terrain.inc"
#include "fissure_shore.inc"
#include "fissure_ship.inc"
#include "fissure_bridge.inc"
#include "fissure_landmarks.inc"
#include "fissure_yard.inc"
// clang-format on

namespace {
namespace fjord {
void texture_fissure(birch::DrawList &mesh, size_t begin) {
    // Apply subtle tiled surface grain only to large concrete/steel architectural slabs.
    // Evaluate quad pairs as a unit so gradient-shaded box walls never split diagonally
    // into mismatched voxel layers or textured vs untextured triangles.
    auto &v = mesh.vertices;
    for (size_t i = begin; i + 2 < v.size();) {
        const bool isQuad = i + 5 < v.size() &&
                            lengthSquared(v[i].position - v[i + 3].position) < 1e-6F &&
                            lengthSquared(v[i + 2].position - v[i + 4].position) < 1e-6F &&
                            dot(v[i].normal, v[i + 3].normal) > .99F;
        const size_t step = isQuad ? 6 : 3;
        const auto area =
            length(cross(v[i + 1].position - v[i].position, v[i + 2].position - v[i].position));
        const auto &n = v[i].normal;
        const auto c = isQuad ? v[i + 2].color : v[i + 1].color;
        const float chroma = std::max({c.r, c.g, c.b}) - std::min({c.r, c.g, c.b});
        const Vec3 center =
            isQuad
                ? (v[i].position + v[i + 1].position + v[i + 2].position + v[i + 5].position) * .25F
                : (v[i].position + v[i + 1].position + v[i + 2].position) * (1.F / 3.F);
        const float axisAlign = std::max({std::abs(n.x), std::abs(n.y), std::abs(n.z)});
        if (axisAlign > .98F && chroma <= .13F && area >= 4.0F && c.r <= .76F && c.r >= .17F &&
            c.a >= .99F && center.z >= -108.F && std::abs(center.x) <= 258.F) {
            const unsigned material = n.y > .9F ? 4u : (c.r > .30F ? 1u : 3u);
            for (size_t j = i; j < i + step; ++j) {
                const auto color = v[j].color;
                const float gain =
                    (color.r * .21F + color.g * .72F + color.b * .07F) / tileLuma[material];
                v[j].normal =
                    birch::encode_voxel_face(v[j].normal, material, std::clamp(gain, .26F, 1.F));
            }
        }
        i += step;
    }
}
} // namespace fjord
} // namespace

void Arena::build_fissure(bool render) {
    if (render)
        geometry_.vertices.reserve(1200000);
    int index = 0;
    auto section = [&](auto build, bool texture = false) {
        Block b{render ? &geometry_ : nullptr, render ? &lamps_ : nullptr};
        const auto begin = geometry_.vertices.size();
        b.floorY = -6.F;
        build(b);
        if (render && texture)
            fjord::texture_fissure(geometry_, begin);
        finish(b, *this, sections_, begin, index++, 0);
    };

    section(fjord::build_headwall, false);
    section([](Block &b) { fjord::build_fjord_walls(b, -1.F); }, false);
    section([](Block &b) { fjord::build_fjord_walls(b, 1.F); }, false);
    section(fjord::build_fjord_seabed_and_horizon, false);

    section(fjord::build_crosshead_bridge, true);
    section(fjord::build_intake_facility, true);
    section(fjord::build_dispatch_hangar, true);
    section(fjord::build_crown_summit, false);
    section(fjord::build_tide_dock, true);
    section(fjord::build_falls_gallery, true);
    section(fjord::build_petrel_corvette, false);
    section(fjord::build_transports, true);
    section(fjord::build_yard, true);
    section(fjord::build_tide_steps, true);
    section(fjord::build_west_shore_trail, true);
    section(fjord::build_east_shore_pump_trench, true);

    // Keep animated translucent glacial water in its own final section.
    if (render) {
        section(fjord::build_fjord_water, false);
        footprints_.push_back({0.F, 145.F, 260.F, 220.F, Landmark::water});
        footprints_.push_back({0.F, 0.F, 252.F, 36.F, Landmark::rail});
        footprints_.push_back({-188.F, 0.F, 92.F, 82.F, Landmark::building});
        footprints_.push_back({188.F, 0.F, 92.F, 82.F, Landmark::building});
        footprints_.push_back({0.F, -82.F, 168.F, 68.F, Landmark::park});
        footprints_.push_back({0.F, 76.F, 120.F, 72.F, Landmark::pier});
        footprints_.push_back({0.F, fissure::shipZ, 132.F, 22.F, Landmark::building});
    }
}

} // namespace bittitan
