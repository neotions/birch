#pragma once
#include "first_light_orbit.hpp"
#include "heavenfall.hpp"
#include "map_geometry.hpp"

// The First Light and Heavenfall builders share the intact and damaged habitat.
namespace bittitan::haven {
using namespace map_geometry;
using namespace orbital;

inline constexpr Color brass{.92F, .48F, .11F}, enamel{.97F, .92F, .77F}, basalt{.09F, .12F, .17F},
    jade{.095F, .50F, .37F}, plum{.65F, .18F, .30F}, azure{.13F, .38F, .68F},
    honey{1.F, .79F, .31F}, oak{.48F, .26F, .14F}, sea{.075F, .56F, .67F};
inline constexpr std::array sides{-1.F, 1.F};
enum class Condition { intact, breached };
inline constexpr Color travertine{.83F, .77F, .66F}, ivory{.96F, .93F, .86F}, copper{.63F, .36F, .19F},
    lacquer{.38F, .115F, .09F}, soot{.078F, .083F, .106F}, deepBlue{.075F, .16F, .23F},
    tungsten{1.F, .69F, .31F}, apricot{1.F, .52F, .23F}, tram{1.F, .64F, .055F};
inline constexpr Color mulberry{.57F, .075F, .16F}, granite{.27F, .25F, .28F},
    alabaster{.89F, .815F, .68F}, bronze{.68F, .38F, .17F}, bark{.27F, .16F, .125F},
    fern{.32F, .51F, .095F}, lime{.66F, .79F, .19F}, petal{1.F, .68F, .70F};

void cargo(Block &b, float x, float y, float z, Color paint, float w = 9, float h = 4,
           float depth = 4);
void planter(Block &b, float x, float y, float z, float width, float depth, unsigned n = 1);
void ribbon(Block &b, Vec3 a, Vec3 end, float width, Color paint);
void span_deck(Block &b, Vec3 a, Vec3 end, float width, float thick, Color c, bool steps = false);
void baluster(Block &b, Vec3 a, Vec3 end, Color metal = copper);
void paving(Block &b, Vec3 a, Vec3 end, float width, Color c, float pitch);
void garden_tree(Block &b, Vec3 base, float h, unsigned seed, bool blossom);
void platform_seats(Block &b, Vec3 p, int count, Color paint, float yaw);
void texture_structure(birch::DrawList &mesh);
void axial_docks(Block &b, float side, Condition condition);
void skyline(Block &b, int row, Condition condition);
void martian_sky(Block &b);

namespace ring_city {
inline constexpr float radius = 134, axisHeight = 109;
inline constexpr float sector = 11.4F * std::numbers::pi_v<float> / 180;
inline constexpr Color slateBlue{.17F, .265F, .36F}, opal{.98F, .912F, .78F}, lightGold{1, .735F, .35F},
    juniper{.215F, .43F, .21F};
inline constexpr float rimPitch = 2 * std::numbers::pi_v<float> / outer_ring::count;

float angle(int row);
Vec3 rotate(float a, Vec3 p);
Vec3 deck(float a, float x, float height);
Vec3 rim_point(float index, float h, float z, float pitch);
void rim_modules(Block &b, int begin, int end, Condition condition);
} // namespace ring_city
} // namespace bittitan::haven
