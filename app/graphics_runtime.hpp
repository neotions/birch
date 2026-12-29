#pragma once
#include "birch/render.hpp"
#include "birch/video_memory.hpp"
#include "preferences.hpp"
#include <SDL3/SDL.h>

namespace birch::app {

struct AdvisorSnapshot {
    GraphicsReading timing;
    float targetHz{60};
    unsigned reduction{};
    std::uint64_t sampleTime{};
};

inline float display_rate(const Renderer &renderer) {
    if (auto *window = renderer.window())
        if (const auto *mode = SDL_GetCurrentDisplayMode(SDL_GetDisplayForWindow(window)))
            return mode->refresh_rate;
    return 0;
}

inline unsigned detect_lighting(const Renderer &renderer, const WorldSettings &settings) {
    const float hz = target_hz(display_rate(renderer), WorldSettings::targets[settings.target]);
    const auto memory = local_video_memory();
    const auto available = memory && memory->budget_bytes > memory->usage_bytes
                               ? (memory->budget_bytes - memory->usage_bytes) >> 20
                               : 0;
    if (!memory)
        return 0;
    return recommended_lighting(renderer.graphics_status().depthSupported, available,
                                float(renderer.width()) * float(renderer.height()) * hz);
}

class GraphicsRuntime {
    GraphicsMonitor monitor_;
    AdaptiveScattering adaptive_;
    AdvisorSnapshot snapshot_;
    std::uint64_t refreshAt_{};
    GraphicValues previous_{};

  public:
    GraphicsRuntime(const Renderer &renderer, PreferencesStore &prefs) {
        if (prefs.needs_lighting_defaults())
            prefs.initialize_lighting(detect_lighting(renderer, prefs.current.settings));
    }
    AdvisorSnapshot update(const Renderer &renderer, const WorldSettings &settings, bool playing) {
        const auto now = SDL_GetTicks();
        if (now >= refreshAt_) {
            const auto hz =
                target_hz(display_rate(renderer), WorldSettings::targets[settings.target]);
            if (hz != snapshot_.targetHz)
                adaptive_ = {};
            snapshot_.targetHz = hz;
            refreshAt_ = now + 1000;
        }
        const auto reading = monitor_.update(playing);
        const auto &v = settings.graphics;
        if (v != previous_ || !v[adaptiveAir] || !v[airStrength])
            adaptive_ = {};
        previous_ = v;
        if (reading.sequence != snapshot_.timing.sequence) {
            snapshot_.timing = reading;
            snapshot_.sampleTime = now;
            if (playing && v[adaptiveAir] && v[airStrength])
                adaptive_.sample(float(reading.gpuMs), 1000.F / snapshot_.targetHz, v[airSteps]);
        }
        if (playing && now - snapshot_.sampleTime > 3000)
            adaptive_ = {};
        snapshot_.reduction = adaptive_.reduction;
        return snapshot_;
    }
};

// Apply player constraints after the game has authored its sky, local lamps
// and exposure. Never replace the map's palette with a whole quality preset.
inline void apply_graphics(CameraView &view, const WorldSettings &settings,
                           const AdvisorSnapshot &advisor, float rain = 0.F) {
    const auto &v = settings.graphics;
    auto &g = view.graphics;
    g.scenePercent = scaleFor[v[sceneScale]];
    if (v[sunQuality]) {
        g.shadows = v[sunQuality] == 1 ? 0.F : g.shadows > 0 ? g.shadows : .75F;
        g.highResolutionShadows = v[sunQuality] >= 3;
        g.sunMapOverride = v[sunQuality] == 5 ? 8192U : v[sunQuality] == 4 ? 4096U : 0U;
    }
    if (v[glowQuality]) {
        g.bloom = v[glowQuality] == 1 ? 0.F : v[glowQuality] == 2 ? .12F : std::max(g.bloom, .24F);
        if (g.bloomMode == BloomMode::legacyLuma)
            g.bloomMode = BloomMode::chromaAwareSdr;
    }
    if (v[heldLighting]) {
        if (!view.foregroundLighting.enabled) {
            view.foregroundLighting.worldAnchor = view.eye + view.axes().forward * .65F;
        }
        view.foregroundLighting.enabled = v[heldLighting] == 2;
    }
    if (settings.enhancedLighting || settings.contactOverride)
        g.contactOcclusion = settings.contactLevel == 2   ? .9F
                             : settings.contactLevel == 1 ? .45F
                                                          : 0.F;
    g.air = {};
    if (v[airStrength]) {
        const unsigned reduced = v[adaptiveAir] ? std::min(advisor.reduction, v[airSteps]) : 0U;
        g.air = {stepsFor[v[airSteps] - reduced],
                 4U >> v[airScale],
                 viewsFor[v[airLights]],
                 rangeFor[v[airReach]],
                 densityFor[v[airStrength]] * (1.F + std::clamp(rain, 0.F, 1.F)),
                 tileFor[v[localDetail]]};
    }
}
} // namespace birch::app
