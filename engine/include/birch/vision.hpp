#pragma once

#include "birch/render.hpp"

#include <algorithm>

namespace birch {

enum class VisionMode { optical, night, thermal };

// Apply to the frame's view after sampling the sky. No shared terrain edits,
// additional layers, render targets or persistent graphics-profile changes.
inline void apply_vision(CameraView &view, VisionMode mode) {
    if (mode == VisionMode::optical)
        return;
    const bool thermal = mode == VisionMode::thermal;
    auto &sky = view.atmosphere;
    sky.sun[3] = 1.F;
    sky.key = thermal ? std::array{.07F, .07F, .07F, 0.F} : std::array{.01F, .19F, .06F, 0.F};
    sky.ambient = thermal ? std::array{.17F, .17F, .17F, 1.F} : std::array{.055F, 1.38F, .28F, 1.F};
    sky.horizon = thermal ? std::array{.15F, .15F, .15F, 0.F} : std::array{.04F, .47F, .12F, 0.F};
    sky.zenith = thermal ? std::array{.062F, .062F, .062F, 0.F} : std::array{.01F, .16F, .04F, 0.F};
    view.graphics.saturation = view.graphics.darkWarmth = view.graphics.lightWarmth = 0.F;
    view.graphics.lift = thermal ? -.1F : .14F;
    view.graphics.bloom = thermal ? .05F : .57F;
    if (thermal) {
        view.haze_scale *= .5F;
        view.lighting.reset();
        view.spotlight.reset();
        view.movingLight.reset();
        view.selectedCount = 0;
        view.dynamicLights = {};
        view.graphics.air = {};
        view.waterMotion = false;
    }
}

// Tag only the submitted dynamic surfaces that carry heat in this game.
// These are still ordinary depth-tested triangles, never a UI silhouette.
inline void thermal_signature(std::span<DrawVertex> vertices, float intensity) {
    if (!std::isfinite(intensity))
        return;
    const float heat = std::clamp(intensity, 0.F, 1.F);
    for (auto &v : vertices) {
        const float gain = v.normal == kEmissiveWorldNormal ? 1.F : .92F + .08F * v.normal.y;
        const float value = std::clamp(heat * gain, 0.F, 1.F);
        v.color = {value, value, value, v.color.a};
        v.normal = kEmissiveWorldNormal;
    }
}

} // namespace birch
