#pragma once

#include "birch/math.hpp"
#include <array>

namespace birch {

struct PointLight {
    Vec3 position{};
    float radius{}; // Zero disables the slot.
    Vec3 color{}; // Linear RGB irradiance scale.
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
    std::array<PointLight, 2> lights{};
};

} // namespace birch
