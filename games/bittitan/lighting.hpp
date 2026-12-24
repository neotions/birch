#pragma once

#include "../../app/world_settings.hpp"
#include "game.hpp"

namespace bittitan {

// Layer the preset over each map's authored sun, weather and color grade.
// Tactical cameras and alternate vision keep their original exposure.
inline void apply_lighting(birch::CameraView &camera, const Game &game,
                           const birch::app::WorldSettings &settings) {
    const auto &pilot = game.player();
    if (!settings.enhancedLighting || pilot.targeting ||
        (pilot.chassis == Chassis::goliath && (pilot.thermalTicks || pilot.nightVision)))
        return;

    auto &sky = camera.atmosphere;
    const float daylight = std::clamp(sky.ambient[3], 0.F, 1.F);
    for (int i = 0; i < 3; ++i) {
        sky.ambient[i] *= std::lerp(.93F, .60F, daylight);
        sky.key[i] *= std::lerp(1.F, 1.26F, daylight);
    }
    auto &profile = camera.graphics;
    // Keep storm shadows soft and leave night lighting to local lamps.
    profile.shadows = profile.shadows > 0.F ? std::min(1.F, profile.shadows * 1.18F) : 1.F;
    profile.highResolutionShadows = true;
    profile.contactOcclusion = settings.contactLevel == 0 ? 0.F : settings.contactLevel == 1 ? .45F : .9F;
    profile.bloom = std::clamp(profile.bloom * .72F, .08F, .22F);
}

} // namespace bittitan
