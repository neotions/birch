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

// Encodes a unit world-space normal for opt-in lit projected foreground geometry.
// Length 0.5 stays distinct from unlit overlays ({0,0,1}, length 1.0) and
// foreground text atlas glyphs (normal.z < -1.5).
inline Vec3 encode_foreground_normal(Vec3 worldNormal) noexcept {
    const auto n = normalized(worldNormal);
    return lengthSquared(n) > 0.F ? n * .5F : Vec3{0.F, .5F, 0.F};
}

// Transport encoding used only by the column worker and packed terrain uploader.
inline Vec3 encode_voxel_face(Vec3 normal, unsigned layer, float occlusionFactor) noexcept {
    return layer ? normal * (2.F + static_cast<float>(layer) + occlusionFactor * .5F) : normal;
}

// Liquid faces are untextured. Their normal channel carries movement without
// increasing vertex or pack sizes. The Y band stays above .9 for pools and
// currents even after SNORM8 quantization. Side faces retain the plane axis.
inline Vec3 encode_liquid_face(Vec3 normal, Vec3 current) noexcept {
    if (!finite(current))
        return normal;
    const auto turbulence = std::clamp(current.y, 0.F, 1.F);
    if (normal.y > .9F)
        return {std::clamp(current.x, -1.F, 1.F), 1.F - turbulence * .085F,
                std::clamp(current.z, -1.F, 1.F)};
    if (normal.y == 0.F && (turbulence > .15F || current.x * current.x + current.z * current.z > .01F))
        return {normal.x, -.75F, normal.z};
    return normal;
}

} // namespace birch
