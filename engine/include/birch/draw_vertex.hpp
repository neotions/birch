#pragma once

#include "birch/math.hpp"

namespace birch {

// World-space triangle input shared by the CPU builder and renderer.
struct DrawVertex {
    Vec3 position, normal;
    Color color;
};

// Dynamic world geometry can opt out of lighting while retaining world depth
// and fog. This tag is outside the packed terrain SNORM range and separate
// from UI/sky, whose modes branch before world shading.
inline constexpr Vec3 kEmissiveWorldNormal{0.F,0.F,-2.F};

// Transport encoding used only by the column worker and packed terrain uploader.
inline Vec3 encode_voxel_face(Vec3 normal, unsigned layer, float occlusionFactor) noexcept {
    return layer ? normal * (2.F + static_cast<float>(layer) + occlusionFactor * .5F) : normal;
}

} // namespace birch
