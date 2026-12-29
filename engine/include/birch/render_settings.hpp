#pragma once

#include <cstdint>

namespace birch {

// Requested sampling quality. A device may step down when it cannot support
// both the color and depth targets at the requested count.
enum class Antialiasing { off, msaa2, msaa4, msaa8 };

enum class BloomMode : std::uint8_t { legacyLuma, chromaAwareSdr, emissionMrt };

// Distances in metres. Zero steps skips all scattering work. Local shadows
// use one depth view per cone and six per omnidirectional source.
struct Volumetrics {
    unsigned steps{}, divisor{2}, localViews{};
    float reach{32.F}, density{.014F};
    unsigned tilePixels{192};
    bool operator==(const Volumetrics &) const = default;
};

struct GraphicsProfile {
    float saturation = 1.10F;
    float darkWarmth{}, lightWarmth{}, lift{};
    float shadows{}, bloom{}, softBlend{}, distanceBlur{}, outlines{}, banding{};
    float contactOcclusion{};
    bool highResolutionShadows{};
    float emissiveFogScale = 1.F;
    float localLightSoftCap{};
    BloomMode bloomMode = BloomMode::legacyLuma;

    Volumetrics air{};
    unsigned scenePercent{100};
    unsigned sunMapOverride{}; // Zero uses the legacy 1024/2048 selection.

    bool operator==(const GraphicsProfile &) const = default;
};

// Saturation [0, 1.3], warmth [-0.4, 0.4], lift [-0.2, 0.2], effects [0, 1].
// A direct view with any invalid field falls back to Current as a unit.
[[nodiscard]] inline bool is_valid_graphics_profile(const GraphicsProfile &p) noexcept {
    const auto within = [](float v, float low, float high) { return v >= low && v <= high; };
    return p.air.steps <= 64 && p.air.localViews <= 13 &&
           (p.air.tilePixels == 192 || p.air.tilePixels == 384 || p.air.tilePixels == 512 ||
            p.air.tilePixels == 1024) &&
           (p.scenePercent == 100 || p.scenePercent == 150 || p.scenePercent == 200 ||
            p.scenePercent == 400) &&
           (p.sunMapOverride == 0 || p.sunMapOverride == 4096 || p.sunMapOverride == 8192) &&
           (p.air.divisor == 1 || p.air.divisor == 2 || p.air.divisor == 4) &&
           within(p.air.reach, 1.F, 64.F) && within(p.air.density, 0.F, .12F) &&
           within(p.saturation, 0.F, 1.3F) && within(p.darkWarmth, -.4F, .4F) &&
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
