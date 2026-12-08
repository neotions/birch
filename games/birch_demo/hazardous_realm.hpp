#pragma once

#include "birch/world_scene.hpp"

namespace birch_demo {

inline constexpr std::string_view kStingEffectId = "hazard.sting";
inline constexpr std::string_view kMoonberryItemId = "moonberry";
[[nodiscard]] constexpr birch::Vec3 hazardous_flashlight_pickup(birch::Vec3 spawn) noexcept {
    return spawn + birch::Vec3{.22F, .34F, 1.2F};
}

enum class RainforestDensity : int { light = 12, medium = 24, dense = 36 };
// Worst audited packed result across all density tiers is 15,440,424 bytes.
// Keep headroom for content changes in this demo, not in the engine defaults.
inline constexpr std::size_t kHazardousColumnWorkerBytes = 18U * 1024U * 1024U;

// All exposed spans borrow from immutable content; the World owns the mount.
[[nodiscard]] std::shared_ptr<const birch::WorldSceneProvider> hazardous_realm(
    RainforestDensity density = RainforestDensity::dense);
// Feet-space contact zones for the authored Stingleaf roots, not a damage volume in the renderer.
[[nodiscard]] std::span<const birch::Aabb> hazardous_exposures();
[[nodiscard]] std::span<const birch::CellCoord> hazardous_trail() noexcept;

} // namespace birch_demo
