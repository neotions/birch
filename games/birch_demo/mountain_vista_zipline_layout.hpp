#pragma once

#include "birch/world_scene.hpp"

namespace birch_demo::vista_zipline {
inline constexpr birch::CellCoord boardingFeet{2341,294,2640};
inline constexpr birch::CellCoord launchAnchor{2350,304,2640};
inline constexpr birch::CellCoord landingAnchor{2598,267,2640};
inline constexpr birch::CellCoord exitFeet{2607,257,2640};

// The integer Y is a grade or cable height; lateral coordinates use cell centres.
[[nodiscard]] constexpr birch::Vec3 world_position(birch::CellCoord cell) noexcept {
    return {(static_cast<float>(cell.x)+.5F)*birch::kWorldVoxelSize,
            static_cast<float>(cell.y)*birch::kWorldVoxelSize,
            (static_cast<float>(cell.z)+.5F)*birch::kWorldVoxelSize};
}
} // namespace birch_demo::vista_zipline
