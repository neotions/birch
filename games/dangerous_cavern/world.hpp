#pragma once

#include "birch/physics.hpp"
#include "birch/world_scene.hpp"

#include <array>
#include <span>

namespace birch {
struct DistantStructure;
}

namespace dangerous_cavern {

inline constexpr birch::SoundLoopId wheelLoop = 6;

// Cell dimensions are column/chunk aligned. At 1/3 m per cell, this
// is a 960 m square and 49.4% of Mountain Vista's horizontal area.
inline constexpr birch::WorldBounds world_bounds{{0, 0, 0}, {2880, 576, 2880}};

[[nodiscard]] std::shared_ptr<const birch::WorldSceneProvider> world();
[[nodiscard]] birch::WorldBounds playable_bounds() noexcept;
[[nodiscard]] std::span<const birch::DistantStructure> distant_structures();
[[nodiscard]] std::optional<int> grass_floor(int x, int z) noexcept;
[[nodiscard]] birch::Vec3 cave_entrance() noexcept;
[[nodiscard]] birch::Vec3 shade_spawn() noexcept;
[[nodiscard]] std::array<birch::Vec3, 4> night_shade_homes();
[[nodiscard]] birch::Vec3 highwayman_home();
[[nodiscard]] birch::AtmosphereLighting atmosphere_lighting(float solarHour) noexcept;
inline constexpr birch::SlideConfig groundSlide{};
// Both the drawn lantern and its light use this position. The mounting
// point touches a beam overhead, an existing rail or a post's footing.
struct TownLantern {
    birch::PointLight light;
    birch::Vec3 anchor;
    bool landmark{};
};
[[nodiscard]] std::span<const TownLantern> town_lanterns() noexcept;
inline constexpr std::string_view starterMentorName = "Eamon, keeper of Birch Hearth";
inline constexpr float starterYaw = -1.57079633F, starterPitch = .06F;
inline constexpr std::size_t starterItemCount = 6;
// Wand, healing potion, sword, torch, damage potion, bow, in item catalog order.
[[nodiscard]] std::array<birch::Vec3, starterItemCount> starter_item_positions() noexcept;
[[nodiscard]] std::span<const birch::Vec3> starter_exit_waypoints() noexcept;
// These authored itineraries support route validation; the hidden branch
// and cave are deliberately not map landmarks.
[[nodiscard]] std::span<const birch::Vec3> trail_waypoints() noexcept;
[[nodiscard]] std::span<const birch::Vec3> cave_waypoints() noexcept;
[[nodiscard]] birch::Vec3 ridge_lookout() noexcept;
[[nodiscard]] bool in_birch_brook(birch::Vec3 position, int paddingCells = 0) noexcept;
[[nodiscard]] birch::Vec3 wood_troll_clearing() noexcept;
[[nodiscard]] std::span<const birch::Vec3> wood_troll_approach() noexcept;
[[nodiscard]] std::span<const birch::Vec3> wood_troll_patrol() noexcept;
[[nodiscard]] std::span<const birch::Vec3> ridge_waypoints() noexcept;
[[nodiscard]] std::span<const birch::Vec3> coast_waypoints() noexcept;
[[nodiscard]] std::span<const birch::Vec3> alpine_waypoints() noexcept;
[[nodiscard]] std::span<const birch::Vec3> den_waypoints() noexcept;
[[nodiscard]] std::span<const birch::Vec3> flume_waypoints() noexcept;
[[nodiscard]] std::span<const birch::Vec3> bell_waypoints() noexcept;
inline constexpr birch::Vec3 gullrockLens{237.F,69.F,1043.F/3.F};
[[nodiscard]] std::optional<birch::LightingVolume> cave_lighting(
    birch::Vec3 eye, std::optional<birch::PointLight> cast = {}) noexcept;

} // namespace dangerous_cavern
