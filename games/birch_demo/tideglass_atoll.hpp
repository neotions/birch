#pragma once

#include "birch/lighting.hpp"
#include "birch/world_scene.hpp"

#include <array>
#include <memory>
#include <string_view>

namespace birch_demo {

inline constexpr birch::WorldBounds kTideglassBounds{{0, 0, 0}, {256, 128, 256}};
inline constexpr int kTideglassWaterLevel = 22;
inline constexpr birch::CellCoord kTideglassSpawnCell{76, 25, 192};
inline constexpr birch::Vec3 kTideglassSpawn =
    birch::Vec3{76.5F, 25.1F, 192.5F} * birch::kWorldVoxelSize;

// Harbor pier pedestal for the Sunstone Torch pickup.
inline constexpr birch::CellCoord kTideglassTorchCell{81, 25, 183};
inline constexpr birch::Vec3 kTideglassTorchPickup =
    birch::Vec3{81.5F, 25.45F, 183.5F} * birch::kWorldVoxelSize;

// Glider launch deck on the North-East Lighthouse bluff, aimed southwest over the Sea Arch.
inline constexpr birch::CellCoord kTideglassGliderCell{174, 55, 90};
inline constexpr float kTideglassGliderHeading = -2.3561945F; // -3*pi/4 -> (-0.707, 0, +0.707) SW

// Three Signal Beacons across Tideglass Atoll.
struct TideglassBeaconSpec {
    std::string_view name;
    std::string_view marker;
    birch::CellCoord cell; // Standing/brazier base cell.

    [[nodiscard]] constexpr birch::Vec3 world_position() const noexcept {
        return birch::Vec3{static_cast<float>(cell.x) + .5F,
                           static_cast<float>(cell.y) + .5F,
                           static_cast<float>(cell.z) + .5F} *
               birch::kWorldVoxelSize;
    }
};

inline constexpr std::array<TideglassBeaconSpec, 3> kTideglassBeacons{{
    {"Lagoon Arch Beacon", "Ignite Lagoon Arch Beacon", {132, 43, 126}},
    {"Lighthouse Crown Beacon", "Ignite Lighthouse Crown Beacon", {196, 75, 72}},
    {"Grotto Tide Beacon", "Ignite Grotto Tide Beacon", {70, 26, 74}},
}};

// Easter egg: carved monolithic rune stone inside the North-West Sea Cave Grotto.
inline constexpr birch::CellCoord kTideglassRuneCell{59, 26, 65};
inline constexpr std::string_view kTideglassRuneName = "Ancient Rune Stone";
inline constexpr std::string_view kTideglassRuneInscription = "Carved rune: GEMINI-4-NEON";

[[nodiscard]] std::shared_ptr<const birch::WorldSceneProvider> tideglass_atoll();

// Render-only dynamic point lights for the Sea Cave Grotto rune glow and the
// nearest ignited Signal Beacon, sharing the engine's existing two light slots.
[[nodiscard]] birch::LightingVolume tideglass_lighting(
    birch::Vec3 eye, std::array<bool, 3> beaconsLit) noexcept;

} // namespace birch_demo
