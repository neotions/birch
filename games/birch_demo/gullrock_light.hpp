#pragma once

#include "birch/world_scene.hpp"

namespace birch_demo {

namespace gullrock {
inline constexpr birch::Vec3 spawnPoint{201, 20.05F, 171};
inline constexpr float yaw = -1.57079633F, pitch = -.085F;
inline constexpr birch::Vec3 porchPoint{175, 20.05F, 174};
inline constexpr birch::Vec3 beaconPoint{158, 45, 157};
inline constexpr float seaLevel = 10.F;
inline constexpr birch::Color seaTint{.075F, .385F, .49F, .82F};

// Walking surfaces along the causeway. The fork also leads to the keeper's porch.
inline constexpr std::array approach{spawnPoint, birch::Vec3{188, 17, 167},
                                     birch::Vec3{176, 20, 163}, birch::Vec3{165, 20, 157}};

// The exact voxel top in metres, or zero off the plantable turf.
[[nodiscard]] float grass_height(float x, float z) noexcept;
[[nodiscard]] std::optional<birch::LightingVolume> lighting(float night) noexcept;
} // namespace gullrock

std::shared_ptr<const birch::WorldSceneProvider> gullrock_light();

} // namespace birch_demo
