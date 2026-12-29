#pragma once

#include "birch/render_settings.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <string_view>

namespace birch::app {

enum GraphicControl : unsigned {
    sunQuality,
    glowQuality,
    airStrength,
    heldLighting,
    airScale,
    airSteps,
    airLights,
    airReach,
    adaptiveAir,
    sceneScale,
    localDetail,
    controlCount
};

struct GraphicChoice {
    std::string_view label, help;
    std::array<std::string_view, 7> values;
    unsigned count;
};

// The same indices drive the menu, preference validation and profile composer.
inline constexpr std::array<GraphicChoice, controlCount> graphicChoices{
    {{"Sun shadows",
      "GPU high   Sharper edges, more shadow memory.",
      {"Game", "Off", "Standard", "High", "4K", "8K"},
      6},
     {"Bloom", "GPU medium   Glow around bright objects.", {"Game", "Off", "Low", "High"}, 4},
     {"Light scattering",
      "GPU high   Beams in haze. Sun shafts need shadows.",
      {"Off", "Subtle", "Normal", "Dense"},
      4},
     {"Held lighting",
      "GPU low   Light first-person items in the scene.",
      {"Game", "Off", "On"},
      3},
     {"Scattering size",
      "GPU high   Lower for faster rendering in fog.",
      {"25%", "50%", "100%"},
      3},
     {"Ray samples",
      "GPU high   More steps smooth shafts of light.",
      {"8", "12", "16", "24", "32", "48", "64"},
      7},
     {"Local shadow views",
      "CPU + GPU high   Cone costs 1 view, sphere costs 6.",
      {"Off", "1", "6", "7", "13"},
      5},
     {"Scattering range",
      "GPU medium   Shorter rays preserve nearby detail.",
      {"16 m", "24 m", "32 m", "48 m", "64 m"},
      5},
     {"Adaptive quality", "Reduces samples under lasting GPU load.", {"Off", "On"}, 2},
     {"Render scale",
      "GPU + VRAM high   Supersample the scene. UI stays native.",
      {"100%", "150%", "200%", "400%"},
      4},
     {"Local shadow detail",
      "GPU high   Sharper lamp and beam shadows per view.",
      {"192 px", "384 px", "512 px", "1024 px"},
      4}}};

using GraphicValues = std::array<unsigned, controlCount>;
struct LightingPreset {
    std::string_view name;
    GraphicValues values;
    bool enhanced;
    std::size_t contact;
};
// Preserve the original Standard -> Ultra shortcut and legacy saves.
inline constexpr std::array<LightingPreset, 6> lightingPresets{
    {{"Standard", {0, 0, 0, 0, 1, 1, 0, 2, 0}, false, 2},
     {"Ultra", {3, 3, 2, 2, 2, 4, 4, 4, 0}, true, 2},
     {"Low", {1, 1, 0, 1, 0, 0, 0, 0, 0}, false, 0},
     {"Medium", {2, 2, 1, 2, 0, 1, 2, 1, 0}, false, 1},
     {"High", {3, 3, 2, 2, 1, 3, 3, 3, 0}, true, 1},
     {"Enthusiast", {5, 3, 2, 2, 2, 6, 4, 4, 0, 3, 3}, true, 2}}};

inline constexpr std::array stepsFor{8U, 12U, 16U, 24U, 32U, 48U, 64U};
inline constexpr std::array scaleFor{100U, 150U, 200U, 400U};
inline constexpr std::array tileFor{192U, 384U, 512U, 1024U};
inline constexpr std::array viewsFor{0U, 1U, 6U, 7U, 13U};
inline constexpr std::array rangeFor{16.F, 24.F, 32.F, 48.F, 64.F};
inline constexpr std::array densityFor{0.F, .008F, .015F, .026F};

struct ScatteringCost {
    std::uint64_t samples{}, bytes{};
    unsigned views{};
};

inline ScatteringCost scattering_cost(const GraphicValues &v, unsigned width, unsigned height) {
    if (!v[airStrength])
        return {};
    const auto d = 4U >> v[airScale];
    const auto pixels = std::uint64_t(width) * height;
    const auto low = ((width + d - 1) / d) * std::uint64_t((height + d - 1) / d);
    const auto views = viewsFor[v[airLights]];
    const auto edge = tileFor[v[localDetail]] * 4U;
    return {low * stepsFor[v[airSteps]], 4 * (pixels + low + (views ? edge * edge : 0)), views};
}

inline float target_hz(float display, int cap) {
    const float hz = std::isfinite(display) && display >= 1.F ? display : 60.F;
    return cap > 0 ? std::min(hz, float(cap)) : hz;
}

// Conservative initial quality. Memory is a guardrail, not a speed rating.
inline unsigned recommended_lighting(bool supportsDepth, std::uint64_t freeMiB,
                                     float pixelsPerSecond) {
    if (!supportsDepth || freeMiB < 512)
        return 2;
    if (freeMiB < 2048 || pixelsPerSecond > 300e6F)
        return 0;
    if (freeMiB >= 6144 && pixelsPerSecond <= 130e6F)
        return 4;
    return 3;
}

struct AdaptiveScattering {
    unsigned reduction{}, busy{}, quiet{};
    void sample(float gpuMs, float budgetMs, unsigned ceiling) {
        if (!std::isfinite(gpuMs) || gpuMs <= 0 || !(budgetMs > 0)) {
            *this = {};
            return;
        }
        reduction = std::min(reduction, ceiling);
        busy = gpuMs > budgetMs * 1.03F ? busy + 1 : 0;
        quiet = gpuMs < budgetMs * .75F ? quiet + 1 : 0;
        if (busy >= 2 && reduction < ceiling) {
            ++reduction;
            busy = 0;
        } else if (quiet >= 5 && reduction) {
            --reduction;
            quiet = 0;
        }
    }
};
} // namespace birch::app
