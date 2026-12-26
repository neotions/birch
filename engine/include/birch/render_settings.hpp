#pragma once

#include <cstdint>

namespace birch {

// Requested sampling quality. A device may step down when it cannot support
// both the color and depth targets at the requested count.
enum class Antialiasing { off, msaa2, msaa4, msaa8 };

enum class BloomMode : std::uint8_t { legacyLuma, chromaAwareSdr, emissionMrt };

struct GraphicsProfile {
    float saturation = 1.10F;
    float darkWarmth{}, lightWarmth{}, lift{};
    float shadows{}, bloom{}, softBlend{}, distanceBlur{}, outlines{}, banding{};
    float contactOcclusion{};
    bool highResolutionShadows{};
    float emissiveFogScale = 1.F;
    float localLightSoftCap{};
    BloomMode bloomMode = BloomMode::legacyLuma;

    bool operator==(const GraphicsProfile &) const = default;
};

// Saturation [0, 1.3], warmth [-0.4, 0.4], lift [-0.2, 0.2], effects [0, 1].
// A direct view with any invalid field falls back to Current as a unit.
[[nodiscard]] inline bool is_valid_graphics_profile(const GraphicsProfile &p) noexcept {
    const auto within = [](float v, float low, float high) { return v >= low && v <= high; };
    return within(p.saturation, 0.F, 1.3F) && within(p.darkWarmth, -.4F, .4F) &&
           within(p.lightWarmth, -.4F, .4F) && within(p.lift, -.2F, .2F) &&
           within(p.shadows, 0.F, 1.F) && within(p.bloom, 0.F, 1.F) &&
           within(p.softBlend, 0.F, 1.F) && within(p.distanceBlur, 0.F, 1.F) &&
           within(p.outlines, 0.F, 1.F) && within(p.banding, 0.F, 1.F) &&
           within(p.contactOcclusion, 0.F, 1.F) && within(p.emissiveFogScale, 0.F, 1.F) &&
           within(p.localLightSoftCap, 0.F, 64.F) &&
           (p.bloomMode == BloomMode::legacyLuma || p.bloomMode == BloomMode::chromaAwareSdr ||
            p.bloomMode == BloomMode::emissionMrt);
}

} // namespace birch
