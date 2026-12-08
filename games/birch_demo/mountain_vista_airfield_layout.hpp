#pragma once

#include "birch/world_scene.hpp"

#include <numbers>

namespace birch_demo::vista_airfield {
// Cell bounds use exclusive maxima. The plane leaves the meadow toward +Z.
inline constexpr birch::CellCoord runwayMin{2238, 293, 2440};
inline constexpr birch::CellCoord runwayMax{2271, 294, 2808};
inline constexpr birch::CellCoord parkingFeet{2254, 294, 2543};
inline constexpr float parkingHeading = std::numbers::pi_v<float>;
} // namespace birch_demo::vista_airfield
