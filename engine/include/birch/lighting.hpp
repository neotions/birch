#pragma once

#include "birch/math.hpp"
#include <array>

namespace birch {

inline constexpr std::size_t kMaxDynamicPointLights = 8;

struct PointLight {
    Vec3 position{};
    float radius{}; // Zero disables the slot.
    Vec3 color{}; // Linear RGB irradiance scale.
    bool worldSpace{}; // LightingVolume entries may reach past the volume's bounds.
    float unshadowedGain{1.F}; // Camera visibility approximation for unmapped fixtures only.
};

// Opt-in analytic lighting for the projected first-person foreground pass.
// Disabled by default so HUD, overlays and existing games stay bit-for-bit unchanged.
struct ForegroundLighting {
    bool enabled{};
    Vec3 worldAnchor{};
    float ambientFloor = .18F;
    float localLightGain = 1.F;
    float sunGain = .65F;
};

struct SpotLight {
    PointLight light;
    Vec3 direction; // Normalized world-space cone axis.
    float outerCos{}, innerCos{};
};

// Linear color gains for the world atmosphere, not local lights or sun direction.
// 1 preserves the default; 0 removes that color contribution.
struct AtmosphereLighting {
    float ambientGain = 1.F;
    float keyGain = 1.F;
    float skyGain = 1.F;

    [[nodiscard]] constexpr bool valid() const noexcept {
        const auto gain_valid = [](float gain) { return gain >= 0.F && gain <= 4.F; };
        return gain_valid(ambientGain) && gain_valid(keyGain) && gain_valid(skyGain);
    }
};

struct LightingVolume {
    Aabb bounds{};
    float ambient = .08F;
    // Radius-zero entries have no cost in the fragment light loop. Surface,
    // spell and held lights are independent of this local fixture budget.
    std::array<PointLight, 8> lights{};
    Vec3 hazeColor{};    // Display-space tint for fragments inside the volume.
    float hazeDensity{}; // Inverse metres. Zero retains the world's normal fog.

    // Optional static overhang. Sixteen evenly spaced cross-sections along Z
    // give the leading edge X and upper surface Y in metres. Direct daylight
    // and skylight fall away beneath the roof. Local light is independent.
    struct RoofSample { float edgeX{}, topY{}; };
    std::array<RoofSample,16> roof{};
    float skyFalloff{}; // Penumbra depth in metres. Zero selects an enclosed volume.
};

} // namespace birch
