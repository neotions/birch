#pragma once

#include "../shared/dangerous/dangerous_encounters.hpp"
#include "birch/world_play.hpp"

#include <memory>
#include <optional>

namespace birch_demo {

inline constexpr birch::WorldBounds kDangerousRealmBounds{{0, 0, 0}, {256, 96, 256}};

[[nodiscard]] std::shared_ptr<const birch::WorldSceneProvider> dangerous_realm();

// Render only. Fixed realm fixtures and an optional local cast light share the
// engine's existing two point-light slots; no fixture occupies the spot slot.
[[nodiscard]] birch::LightingVolume dangerous_lighting(
    birch::Vec3 eye, std::optional<birch::PointLight> held = {}) noexcept;

} // namespace birch_demo
