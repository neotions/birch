#include "../app/dangerous_item_visual.hpp"
#include "../app/mountain_vista_plane_input.hpp"
#include "../app/mountain_vista_plane_visual.hpp"
#include "../app/mountain_vista_zipline_visual.hpp"
#include "../app/projectile_visual.hpp"
#include "../app/world_figures.hpp"
#include "../app/world_route.hpp"
#include "../app/world_settings.hpp"
#include "../app/world_ui.hpp"
#include "../games/birch_demo/demo_world_play.hpp"
#ifdef BIRCH_CAVERN_RENDER
#include "../games/dangerous_cavern/dungeon_items.hpp"
#endif
#include "birch/distant_terrain.hpp"
#include "birch/path.hpp"
#include "birch/render.hpp"
#include "birch/ui_components.hpp"
#include "birch/world_glow.hpp"
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <iostream>
#include <limits>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>
#include <thread>

namespace birch::test {
void terrain_visual_stage_contract(Renderer &renderer, const std::filesystem::path &output);
}

namespace {
using namespace birch;
using namespace birch_demo;
using Surface = std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)>;

void require(bool pass, const std::string &message) {
    if (!pass)
        throw std::runtime_error(message);
}
Surface capture(Renderer &renderer, const std::filesystem::path &path) {
    renderer.capture(path);
    Surface result(SDL_LoadBMP(path_to_utf8(path).c_str()), SDL_DestroySurface);
    require(bool(result), "read render capture: " + std::string(SDL_GetError()));
    return result;
}
std::array<int, 4> pixel(SDL_Surface *surface, int x, int y) {
    Uint8 r = 0, g = 0, b = 0, a = 0;
    require(SDL_ReadSurfacePixel(surface, x, y, &r, &g, &b, &a), "read capture pixel");
    return {r, g, b, a};
}
void expect(SDL_Surface *surface, int x, int y, std::array<int, 4> expected,
            const std::string &label, int tolerance = 2) {
    const auto actual = pixel(surface, x, y);
    for (std::size_t c = 0; c < actual.size(); ++c)
        require(std::abs(actual[c] - expected[c]) <= tolerance,
                label + ": channel " + std::to_string(c) + " = " + std::to_string(actual[c]) +
                    ", expected " + std::to_string(expected[c]));
}
void quad(DrawList &list, Vec3 origin, float depth, float radius, Color color, bool reversed) {
    const std::array<Vec3, 4> corners = {{{-radius, -radius, depth},
                                          {radius, -radius, depth},
                                          {radius, radius, depth},
                                          {-radius, radius, depth}}};
    constexpr std::array<int, 6> front = {0, 1, 2, 0, 2, 3}, back = {0, 2, 1, 0, 3, 2};
    for (int index : reversed ? back : front)
        list.vertices.push_back(
            {origin + corners[static_cast<std::size_t>(index)], {0, 0, -1}, color});
}
void graphics_contract(const std::filesystem::path &shaders, const std::filesystem::path &out) {
    constexpr int w = 287, h = 193;
    Renderer renderer("Birch graphics regression", shaders, w, h, true, Antialiasing::off);
    renderer.set_antialiasing(Antialiasing::off);
    require(renderer.width() == w && renderer.height() == h, "odd dimensions are preserved");
    CameraView camera{{}, {0, 0, 1}, 90.F, 150.F, 0.F};
    DrawList scene, ui, foreground;
    const auto world_rect = [&](int x, int y, int width, int height, float depth, Color color,
                                Vec3 normal = {0, 0, -1}) {
        const auto project = [](int px, int py, float z) {
            return Vec3{float(2 * px - w) * z / h, float(h - 2 * py) * z / h, z};
        };
        const std::array corners{project(x, y, depth), project(x + width, y, depth),
                                 project(x + width, y + height, depth),
                                 project(x, y + height, depth)};
        for (auto index : {0, 1, 2, 0, 2, 3})
            scene.vertices.push_back({corners[std::size_t(index)], normal, color});
    };
    world_rect(0, 40, w, h - 40, 95.F, {.08F, .08F, .08F, 1});
    world_rect(20, 85, 46, 53, 5.F, {.55F, .28F, .17F, 1}, {0, 1, 1});
    // A raised patch sits just in front of a flat receiver and behind
    // part of the foreground. The far backdrop is outside AO range.
    world_rect(76, 80, 61, 53, 5.F, {.7F, .7F, .7F, 1});
    world_rect(100, 88, 16, 33, 4.8F, {.6F, .6F, .6F, 1});
    // Adjacent geometry puts the paint edge on the same plane without z-fighting.
    world_rect(195, 67, 19, 80, 75.F, {.55F, .28F, .17F, 1});
    world_rect(214, 67, 12, 80, 75.F, {.24F, .53F, .30F, 1});
    world_rect(226, 67, 24, 80, 75.F, {.55F, .28F, .17F, 1});
    world_rect(143, 65, 2, 2, 3.F, {1, 1, 1, 1}, {0, 0, -2});
    ui.rect(7, 8, 13, 11, {1, .2F, .6F, 1});
    foreground.rect(111, 85, 20, 18, {.1F, .8F, .22F, 1});
    const auto frame = [&](std::string_view name) {
        renderer.draw(camera, scene, ui, {}, {}, foreground.vertices);
        return capture(renderer, out / (std::string(name) + ".bmp"));
    };
    const auto same = [&](SDL_Surface *reference, SDL_Surface *actual, const char *label) {
        require(reference->w == actual->w && reference->h == actual->h, label);
        for (int y = 0; y < reference->h; ++y)
            for (int x = 0; x < reference->w; ++x)
                if (pixel(reference, x, y) != pixel(actual, x, y))
                    throw std::runtime_error(std::string(label) + " at " + std::to_string(x) +
                                             ", " + std::to_string(y));
    };
    const auto protected_pixels = [&](SDL_Surface *reference, SDL_Surface *actual) {
        expect(actual, 11, 11, pixel(reference, 11, 11), "opaque HUD stays sharp", 0);
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x)
                if (pixel(reference, x, y)[3] != pixel(actual, x, y)[3])
                    throw std::runtime_error("graphics effect changed scene alpha");
    };
    const auto current = frame("graphics-current");
    const auto capabilities = renderer.graphics_status();
    require(capabilities.surfaceSupported && capabilities.cachedTextureBytes == 0 &&
                capabilities.filterPasses == 0 && capabilities.depthDraws == 0 &&
                capabilities.shadowDraws == 0,
            "Current uses the original render targets and passes");
    camera.graphics = {.70F, -.30F, -.12F, -.08F};
    const auto styled = frame("graphics-steel");
    require(pixel(current.get(), 35, 101) != pixel(styled.get(), 35, 101),
            "steel changes lit pigments");
    for (const auto p : {std::array{25, 15}, std::array{143, 65}, std::array{126, 93}})
        expect(styled.get(), p[0], p[1], pixel(current.get(), p[0], p[1]), "style bypass", 0);
    protected_pixels(current.get(), styled.get());
    camera.graphics.saturation = std::numeric_limits<float>::quiet_NaN();
    auto invalid = frame("graphics-invalid");
    require(!renderer.graphics_status().failure.empty(),
            "invalid direct profile exposes a diagnostic");
    same(current.get(), invalid.get(), "non-finite style reverts to Current");
    camera.graphics = {};
    camera.graphics.banding = 1.F;
    auto banded = frame("graphics-banded");
    require(pixel(current.get(), 35, 101) != pixel(banded.get(), 35, 101),
            "banding changes direct light");
    expect(banded.get(), 143, 65, pixel(current.get(), 143, 65), "banding preserves emissive color",
           0);
    if (capabilities.filtersSupported) {
        camera.graphics = {};
        ui.blurRegions = {{0, 0, 28, 28, 5}, {136, 55, 35, 26, 4}};
        const auto glass = frame("graphics-glass");
        require(renderer.graphics_status().filterPasses == 4,
                "multiple cards share one filter chain");
        require(pixel(glass.get(), 143, 65)[0] < pixel(current.get(), 143, 65)[0],
                "card backdrop diffuses the emitter");
        expect(glass.get(), 135, 65, pixel(current.get(), 135, 65), "outside card stays sharp", 0);
        protected_pixels(current.get(), glass.get());
        // Move the same emitter from the left to the right end of a fading mask.
        ui.blurRegions = {{143, 55, 35, 26, 0, true}};
        const auto left = frame("graphics-fade-left");
        expect(left.get(), 143, 65, pixel(glass.get(), 143, 65), "left side is blurred", 1);
        ui.blurRegions = {{109, 55, 35, 26, 0, true}};
        const auto right = frame("graphics-fade-right");
        expect(right.get(), 143, 65, pixel(current.get(), 143, 65), "right side stays sharp", 1);
        ui.blurRegions.clear();
        const auto plain = frame("graphics-plain");
        require(renderer.graphics_status().filterPasses == 0, "no masks skip backdrop work");
        same(current.get(), plain.get(), "no residual blur after closing cards");
        camera.graphics.bloom = 1.F;
        auto bloomed = frame("graphics-bloom");
        require(renderer.graphics_status().filterPasses == 4,
                "bloom uses four shared filter passes");
        require(pixel(bloomed.get(), 146, 66)[0] > pixel(current.get(), 146, 66)[0],
                "two-pixel emitter blooms into its neighbor");
        protected_pixels(current.get(), bloomed.get());
        camera.graphics.bloom = 0.F;
        camera.graphics.softBlend = 1.F;
        auto softened = frame("graphics-soft");
        require(pixel(softened.get(), 143, 65)[0] < pixel(current.get(), 143, 65)[0],
                "soft blend diffuses a bright source");
        protected_pixels(current.get(), softened.get());
    }
    if (capabilities.depthSupported && capabilities.filtersSupported) {
        for (auto mode : {Antialiasing::off, Antialiasing::msaa4}) {
            renderer.set_antialiasing(mode);
            const int samples = renderer.antialias_samples();
            const auto suffix = std::to_string(samples);
            camera.graphics = {};
            auto base = frame("graphics-depth-current-" + suffix);
            camera.graphics.contactOcclusion = 1.F;
            auto contact = frame("graphics-contact-" + suffix);
            require(pixel(contact.get(), 99, 105)[0] + 12 < pixel(base.get(), 99, 105)[0],
                    "nearby raised surface shades the receiver");
            for (const auto p : {std::array{25, 15}, std::array{82, 105}, std::array{114, 92},
                                 std::array{66, 105}, std::array{132, 94}})
                expect(contact.get(), p[0], p[1], pixel(base.get(), p[0], p[1]),
                       "AO excludes sky, flat surfaces, foreground and distant silhouettes", 0);
            protected_pixels(base.get(), contact.get());
            require(renderer.graphics_status().filterPasses == 1 &&
                        renderer.graphics_status().depthDraws > 0 &&
                        renderer.antialias_samples() == samples,
                    "contact pass preserves scene samples");
            camera.graphics = {};
            camera.graphics.distanceBlur = 1.F;
            auto distance = frame("graphics-distance-" + suffix);
            expect(distance.get(), 20, 104, pixel(base.get(), 20, 104),
                   "near edge stays clear with haze off", 0);
            expect(distance.get(), 114, 92, pixel(base.get(), 114, 92),
                   "held foreground is protected", 0);
            require(pixel(distance.get(), 215, 102) != pixel(base.get(), 215, 102),
                    "far paint softens independently of haze");
            camera.graphics.distanceBlur = 0.F;
            camera.graphics.outlines = 1.F;
            auto ink = frame("graphics-ink-" + suffix);
            require(pixel(ink.get(), 20, 104)[0] < pixel(base.get(), 20, 104)[0],
                    "outline sees opaque depth edge");
            expect(ink.get(), 215, 102, pixel(base.get(), 215, 102),
                   "outline ignores paint at equal depth", 0);
            protected_pixels(base.get(), ink.get());
            require(renderer.graphics_status().depthDraws > 0 &&
                        renderer.antialias_samples() == samples,
                    "depth effects preserve the scene MSAA selection");
            camera.graphics.distanceBlur = .66F;
            camera.graphics.bloom = .82F;
            const auto combined = frame("graphics-combined-" + suffix);
            require(renderer.graphics_status().filterPasses == 9,
                    "combined filters share the color chain");
            protected_pixels(base.get(), combined.get());
        }
    }
    renderer.set_antialiasing(Antialiasing::off);
    camera.graphics = {};
    same(current.get(), frame("graphics-reset").get(),
         "reset after optional effects is pixel exact");
    require(renderer.graphics_status().filterPasses == 0 &&
                renderer.graphics_status().depthDraws == 0,
            "reset avoids optional passes with cached attachments");

    // Stage 1 capabilities: bounded dynamic point-light array + soft cap,
    // emissive fog resistance, lit projected foreground, and chroma-aware SDR bloom.
    {
        DrawList s1Scene, s1Ui, s1Fg;
        CameraView s1Cam{{0, 0, 0}, {0, 0, 1}, 90.F, 300.F, 1.F};
        s1Cam.atmosphere = sample_atmosphere(22.F, 1.F);
        // Dark walls on left and right at z = 6 m.
        const auto add_wall = [&](float x0, float x1, float y0, float y1, float z, Color c,
                                  Vec3 n = {0, 0, -1}) {
            const std::array<Vec3, 4> corners{{{x0, y0, z}, {x1, y0, z}, {x1, y1, z}, {x0, y1, z}}};
            for (int idx : {0, 1, 2, 0, 2, 3})
                s1Scene.vertices.push_back({corners[std::size_t(idx)], n, c});
        };
        add_wall(-6.F, -1.F, -3.F, 3.F, 6.F, {.30F, .30F, .32F, 1.F});
        add_wall(1.F, 6.F, -3.F, 3.F, 6.F, {.30F, .30F, .32F, 1.F});
        // Distant saturated red emissive quad at z = 180 m (affected by fog).
        add_wall(-15.F, 15.F, 20.F, 50.F, 180.F, {1.F, .25F, .05F, 1.F}, kEmissiveWorldNormal);
        // Near saturated red emissive patch and bright desaturated concrete patch for bloom test.
        add_wall(-0.8F, -0.3F, -0.4F, 0.4F, 4.F, {1.F, .25F, .05F, 1.F}, kEmissiveWorldNormal);
        add_wall(0.3F, 0.8F, -0.4F, 0.4F, 4.F, {.82F, .82F, .82F, 1.F}, kEmissiveWorldNormal);
        // Foreground: lit face (encoded world normal) + unlit overlay ({0,0,1}).
        const auto add_fg_rect = [&](float x, float y, float rw, float rh, Color c, Vec3 n) {
            const Vec3 p[] = {{x, y, .5F}, {x + rw, y, .5F}, {x + rw, y + rh, .5F}, {x, y + rh, .5F}};
            for (int idx : {0, 1, 2, 0, 2, 3})
                s1Fg.vertices.push_back({p[idx], n, c});
        };
        add_fg_rect(180.F, 120.F, 32.F, 32.F, {.55F, .55F, .58F, 1.F},
                    encode_foreground_normal({0, 0, -1}));
        add_fg_rect(220.F, 120.F, 32.F, 32.F, {.20F, .75F, .35F, 1.F}, {0, 0, 1});

        const auto snap = [&](std::string_view tag) {
            renderer.draw(s1Cam, s1Scene, s1Ui, {}, {}, s1Fg.vertices);
            return capture(renderer, out / (std::string(tag) + ".bmp"));
        };
        const auto darkRef = snap("stage1-dark");
        const std::array<PointLight, 2> twoLights{{
            {{-3.5F, 0.F, 4.5F}, 6.F, {6.F, 3.F, 1.F}},
            {{3.5F, 0.F, 4.5F}, 6.F, {1.F, 4.F, 8.F}},
        }};
        s1Cam.dynamicLights = twoLights;
        const auto litTwo = snap("stage1-two-lights");
        require(pixel(litTwo.get(), 55, 96)[0] > pixel(darkRef.get(), 55, 96)[0] + 20,
                "dynamic light slot 0 illuminates left wall");
        require(pixel(litTwo.get(), 232, 96)[2] > pixel(darkRef.get(), 232, 96)[2] + 20,
                "dynamic light slot 1 illuminates right wall simultaneously");
        // Verify foreground stays bit-for-bit unchanged while foregroundLighting.enabled is false.
        expect(litTwo.get(), 196, 136, pixel(darkRef.get(), 196, 136),
               "disabled foregroundLighting leaves encoded foreground unlit", 0);
        expect(litTwo.get(), 236, 136, pixel(darkRef.get(), 236, 136),
               "disabled foregroundLighting leaves unlit overlay untouched", 0);

        // Soft-cap bounds overlapping intense dynamic lights.
        const std::array<PointLight, 4> stacked{{
            {{-3.5F, 0.F, 4.5F}, 8.F, {10.F, 4.F, 1.F}},
            {{-3.5F, 0.F, 4.5F}, 8.F, {10.F, 4.F, 1.F}},
            {{-3.5F, 0.F, 4.5F}, 8.F, {10.F, 4.F, 1.F}},
            {{-3.5F, 0.F, 4.5F}, 8.F, {10.F, 4.F, 1.F}},
        }};
        s1Cam.dynamicLights = stacked;
        s1Cam.graphics.localLightSoftCap = 0.F;
        const auto uncapped = snap("stage1-uncapped");
        s1Cam.graphics.localLightSoftCap = 4.F;
        const auto capped = snap("stage1-capped");
        require(pixel(capped.get(), 55, 96)[0] < pixel(uncapped.get(), 55, 96)[0],
                "localLightSoftCap bounds overlapping dynamic light irradiance");

        // Emissive fog resistance preserves distant emissive color.
        s1Cam.dynamicLights = {};
        s1Cam.graphics = {};
        const auto fullFog = snap("stage1-fog-full");
        s1Cam.graphics.emissiveFogScale = .25F;
        const auto resistFog = snap("stage1-fog-resist");
        // Project the quad centre at 90 degrees vertical FOV. Row 65 is sky.
        constexpr int fogY = int(h * .5F * (1.F - 35.F / 180.F));
        require(pixel(resistFog.get(), w / 2, fogY)[0] > pixel(fullFog.get(), w / 2, fogY)[0] + 25,
                "emissiveFogScale preserves distant emissive brightness through fog");

        // Opt-in lit projected foreground reacts to local dynamic lights while unlit overlays do not.
        s1Cam.graphics = {};
        s1Cam.foregroundLighting = {true, {0.F, 0.F, .5F}, .18F, 1.F, .65F};
        const auto fgDark = snap("stage1-fg-dark");
        const PointLight muzzle{{0.F, 0.F, 0.F}, 4.F, {8.F, 4.F, 1.5F}};
        s1Cam.dynamicLights = {&muzzle, 1};
        const auto fgLit = snap("stage1-fg-lit");
        require(pixel(fgLit.get(), 196, 136)[0] > pixel(fgDark.get(), 196, 136)[0] + 25,
                "lit projected foreground brightens under nearby dynamic light");
        expect(fgLit.get(), 236, 136, pixel(darkRef.get(), 236, 136),
               "unlit foreground overlay ignores foregroundLighting", 0);

        // Chroma-aware SDR bloom blooms saturated red emissive while suppressing 0.82 grey.
        if (capabilities.filtersSupported) {
            s1Cam.dynamicLights = {};
            s1Cam.foregroundLighting = {};
            s1Cam.graphics = {};
            s1Cam.graphics.bloom = 1.F;
            s1Cam.graphics.bloomMode = BloomMode::legacyLuma;
            const auto legacyBloom = snap("stage1-bloom-legacy");
            s1Cam.graphics.bloomMode = BloomMode::chromaAwareSdr;
            const auto chromaBloom = snap("stage1-bloom-chroma");
            // Neighbor of saturated red patch (left of center) blooms more under chromaAwareSdr.
            constexpr int redEdge = int(w * .5F - h * .5F * .8F / 4.F);
            constexpr int redProbe = redEdge - 2, greyProbe = w - 1 - redProbe;
            require(pixel(chromaBloom.get(), redProbe, 96)[0] >
                        pixel(legacyBloom.get(), redProbe, 96)[0] + 8,
                    "chromaAwareSdr blooms saturated red emissive");
            // Neighbor of 0.82 grey patch (right of center) blooms less under chromaAwareSdr.
            require(pixel(chromaBloom.get(), greyProbe, 96)[0] <
                        pixel(legacyBloom.get(), greyProbe, 96)[0] - 4,
                    "chromaAwareSdr suppresses desaturated 0.82 grey");

            // Stage 2A: Emission MRT + 4-mip progressive pyramid blooms true emissives
            // cleanly with wide multi-scale falloff while rejecting non-emissive bright surfaces.
            DrawList mrtScene;
            const auto add_mrt_quad = [&](float x0, float x1, float y0, float y1, float z, Color c,
                                          Vec3 n) {
                const std::array<Vec3, 4> corners{
                    {{x0, y0, z}, {x1, y0, z}, {x1, y1, z}, {x0, y1, z}}};
                for (int idx : {0, 1, 2, 0, 2, 3})
                    mrtScene.vertices.push_back({corners[std::size_t(idx)], n, c});
            };
            // Dark backdrop, left saturated blue emissive, right bright non-emissive white quad.
            add_mrt_quad(-10.F, 10.F, -10.F, 10.F, 10.F, {.02F, .02F, .03F, 1.F}, {0, 0, -1});
            add_mrt_quad(-1.2F, -0.7F, -0.4F, 0.4F, 4.F, {.15F, .45F, 1.F, 1.F},
                         kEmissiveWorldNormal);
            add_mrt_quad(0.7F, 1.2F, -0.4F, 0.4F, 4.F, {1.F, 1.F, 1.F, 1.F}, {0, 0, -1});
            CameraView mrtCam{{0, 0, 0}, {0, 0, 1}, 90.F, 300.F, 0.F};
            mrtCam.graphics.bloom = 0.F;
            renderer.draw(mrtCam, mrtScene, s1Ui);
            const auto mrtBase = capture(renderer, out / "stage2a-mrt-base.bmp");
            mrtCam.graphics.bloom = 1.F;
            mrtCam.graphics.bloomMode = BloomMode::emissionMrt;
            renderer.draw(mrtCam, mrtScene, s1Ui);
            const auto mrtBloom = capture(renderer, out / "stage2a-mrt-bloom.bmp");
            require(renderer.graphics_status().active.bloomMode == BloomMode::emissionMrt &&
                        renderer.graphics_status().filterPasses == 8,
                    "emissionMrt uses the 4-mip progressive bloom pyramid (8 filter passes)");
            // Wide blue glow reaches 16 pixels outside the blue emissive quad.
            constexpr int blueProbe = int(w * .5F - h * .5F * 1.2F / 4.F + .5F) - 16;
            require(pixel(mrtBloom.get(), blueProbe, 96)[2] >
                        pixel(mrtBase.get(), blueProbe, 96)[2] + 10,
                    "emissionMrt produces a wide multi-mip halo around saturated blue emissives");
            // Bright non-emissive white quad on the right does not bloom into its dark neighbor.
            constexpr int whiteProbe = w - 1 - blueProbe;
            expect(mrtBloom.get(), whiteProbe, 96, pixel(mrtBase.get(), whiteProbe, 96),
                   "emissionMrt rejects bright non-emissive surfaces completely", 1);
        }
    }

    if (capabilities.shadowsSupported) {
        camera = {{0, 2, -6}, {0, 1, 0}, 60.F, 120.F, 0.F};
        camera.atmosphere = sample_atmosphere(8.F, 1.F);
        camera.atmosphere.sun = {-.95394F, .30F, 0, 1};
        camera.atmosphere.ambient = {.32F, .32F, .32F, 1};
        camera.atmosphere.key = {.9F, .9F, .9F, 1};
        scene = {};
        foreground = {};
        scene.box({-8, -.25F, -4}, {16, .25F, 18}, {.68F, .55F, .40F, 1});
        const auto withoutCaster = frame("graphics-no-caster");
        const std::size_t casterFirst = scene.vertices.size();
        scene.box({-12, 3.7F, 1}, {1.8F, .5F, 3.F}, {.18F, .20F, .23F, 1});
        const std::array casters{
            ShadowCasterRange{casterFirst, scene.vertices.size() - casterFirst}};
        camera.shadowCasters = casters;
        const auto shadowOff = frame("graphics-shadow-off");
        same(withoutCaster.get(), shadowOff.get(), "caster remains outside the camera");
        camera.graphics.shadows = 1.F;
        const auto shadowed = frame("graphics-shadow");
        const auto standardBytes = renderer.graphics_status().cachedTextureBytes;
        camera.graphics.highResolutionShadows = true;
        frame("graphics-shadow-high");
        require(renderer.graphics_status().active.highResolutionShadows &&
                    renderer.graphics_status().cachedTextureBytes == standardBytes + 12 * 1024 * 1024,
                "2048 shadow map replaces the standard map");
        camera.graphics.highResolutionShadows = false;
        same(shadowed.get(), frame("graphics-shadow-standard").get(),
             "restoring standard shadow resolution restores pixels");
        int darkened = 0;
        for (int y = 70; y < 151; ++y)
            for (int x = 85; x < 220; ++x)
                darkened += pixel(shadowOff.get(), x, y)[0] - pixel(shadowed.get(), x, y)[0] > 6;
        require(darkened > 50 && renderer.graphics_status().shadowDraws == 1,
                "an off-camera caster blocks the time-varying direct sunlight");
        camera.atmosphere.sun[0] *= -1.F;
        const auto moved = frame("graphics-shadow-moved");
        int restored = 0;
        for (int y = 70; y < 151; ++y)
            for (int x = 85; x < 220; ++x)
                restored += pixel(moved.get(), x, y)[0] - pixel(shadowed.get(), x, y)[0] > 6;
        require(restored > 50, "the shadow moves as the sun direction changes");
        const std::array invalidRanges{ShadowCasterRange{casterFirst + 1, 3},
                                       ShadowCasterRange{0, 9999999}};
        camera.shadowCasters = invalidRanges;
        const auto invalidShadow = frame("graphics-invalid-casters");
        require(renderer.graphics_status().shadowDraws == 0,
                "malformed caster ranges are rejected");
        same(moved.get(), invalidShadow.get(), "invalid caster ranges contribute no shadow");
        camera.atmosphere.sun[0] *= -1.F;
        camera.shadowCasters = casters;
        LightingVolume cave{};
        cave.bounds = {{-20, -1, -6}, {20, 6, 16}};
        cave.ambient = .21F;
        cave.lights[0] = {{0, .5F, 2}, 4.F, {.7F, .2F, .1F}};
        camera.lighting = cave;
        const auto caveWithMap = frame("graphics-cave-shadow-on");
        camera.graphics = {};
        same(caveWithMap.get(), frame("graphics-cave-shadow-off").get(),
             "enclosed lamp ignores the sun map");
    }
#ifndef SDL_PLATFORM_MACOS
    if (capabilities.shadowsSupported && capabilities.filtersSupported) {
        camera = {{}, {0, 0, 1}, 90.F, 150.F, 0.F};
        scene = {};
        foreground = {};
        world_rect(0, 0, w, h, 12.F, {.09F, .09F, .09F, 1});
        foreground.rect(114, 83, 15, 20, {.1F, .8F, .22F, 1});
        camera.spotlight = SpotLight{{{0, 0, .25F}, 9, {4, .1F, .05F}}, {0, 0, 1}, .91F, .96F};
        const auto off = frame("air-off");
        camera.graphics.air = {24, 2, 1, 16.F, .055F};
        const auto cone = frame("air-cone");
        const auto status = renderer.graphics_status();
        require(status.scatteringPasses == 2 && status.localShadowViews == 1,
                "flashlight requires one depth view and two air passes");
        require(pixel(cone.get(), 143, 96)[0] > pixel(off.get(), 143, 96)[0] + 28,
                "flashlight must illuminate empty space before a dark wall");
        expect(cone.get(), 121, 94, pixel(off.get(), 121, 94), "held item masks shafts", 0);
        expect(cone.get(), 40, 94, pixel(off.get(), 40, 94), "outside cone stays dark", 1);
        protected_pixels(off.get(), cone.get());
        // The same transparent quad may be water or an ordinary particle.
        // Only a marked liquid prefix should truncate the camera ray.
        const auto wall = scene.vertices.size();
        world_rect(0, 0, w, h, .9F, {.1F, .12F, .14F, .15F});
        const auto translucent = std::span{scene.vertices}.subspan(wall);
        const auto liquid = [&](std::size_t count, const char *file) {
            camera.waterVertices = count;
            DrawList opaque;
            opaque.vertices.assign(scene.vertices.begin(), scene.vertices.begin() + wall);
            renderer.draw(camera, opaque, ui, translucent, {}, foreground.vertices);
            return capture(renderer, out / file);
        };
        const auto water = liquid(translucent.size(), "air-water.bmp");
        const auto particles = liquid(0, "air-particles.bmp");
        require(pixel(particles.get(), 143, 96)[0] > pixel(water.get(), 143, 96)[0] + 20,
                "water stops the ray while translucent particles let it through");
        scene.vertices.resize(wall);
        camera.graphics.air.tilePixels = 512;
        camera.graphics.air.steps = 64;
        camera.graphics.bloomMode = BloomMode::emissionMrt;
        camera.graphics.bloom = .15F;
        for (unsigned scale : {150U, 200U, 400U}) {
            camera.graphics.scenePercent = scale;
            const auto supersampled = frame("air-scale-" + std::to_string(scale));
            const auto effective = renderer.graphics_status();
            require(effective.active.scenePercent == scale && effective.active.air.steps == 64 &&
                        effective.localShadowViews == 1 && effective.failure.empty(),
                    "supersampling must keep the high detail beam and emission targets");
            protected_pixels(off.get(), supersampled.get());
            require(pixel(supersampled.get(), 143, 96)[0] > pixel(off.get(), 143, 96)[0] + 28,
                    "supersampled scene retains centered cone");
        }
        camera.graphics = {};
        same(off.get(), frame("air-restored").get(),
             "disabling scattering restores original pixels");
        require(renderer.graphics_status().scatteringPasses == 0 &&
                    renderer.graphics_status().localShadowViews == 0,
                "no residual volume work");
        camera.spotlight.reset();
        camera.movingLight = PointLight{{-3, 0, 4}, 7, {.02F, .15F, 4}};
        camera.graphics.air = {24, 2, 6, 16.F, .06F};
        const auto clear = frame("air-sphere");
        require(renderer.graphics_status().localShadowViews == 6, "complete local cube");
        const auto first = scene.vertices.size();
        scene.box({-2.2F, -5.F, -2.F}, {.5F, 10.F, 15.F}, {.05F, .05F, .05F, 1});
        const std::array block{ShadowCasterRange{first, scene.vertices.size() - first}};
        camera.shadowCasters = block;
        const auto blocked = frame("air-blocked");
        require(pixel(clear.get(), 143, 96)[2] > pixel(blocked.get(), 143, 96)[2] + 20,
                "a blocker beside the camera ray intercepts point light in air");
        // Reuse the same atlas while moving the emitter across the wall and
        // back. A stale face or old transform will leak light on the return.
        camera.graphics.air = {64, 1, 6, 16.F, .06F, 1024};
        const auto behindWall = frame("air-moving-behind");
        camera.movingLight->position.x = 1.F;
        const auto inFront = frame("air-moving-front");
        require(renderer.graphics_status().localShadowViews == 6 &&
                    renderer.graphics_status().active.air.tilePixels == 1024 &&
                    pixel(inFront.get(), 143, 96)[2] > pixel(behindWall.get(), 143, 96)[2] + 20,
                "a moving emitter clears the blocker at maximum local shadow detail");
        camera.movingLight->position.x = -3.F;
        same(behindWall.get(), frame("air-moving-return").get(),
             "returning the emitter restores the original occlusion");
        camera.graphics.air = {24, 2, 6, 16.F, .06F};
        camera.movingLight.reset();
        camera.graphics.shadows = 1;
        camera.atmosphere = sample_atmosphere(8.F, 1.F);
        camera.atmosphere.sun = {-.98F, .2F, 0, 1};
        camera.atmosphere.key = {1, 1, 1, 1};
        const auto closed = frame("air-sun-closed");
        camera.shadowCasters = {};
        const auto open = frame("air-sun-open");
        require(pixel(open.get(), 143, 96)[0] > pixel(closed.get(), 143, 96)[0] + 12,
                "sunlight shafts follow blockers outside the camera ray");
        camera.lighting = LightingVolume{{{-20, -20, -20}, {20, 20, 20}}};
        const auto enclosed = frame("air-enclosed");
        camera.graphics.air = {};
        same(enclosed.get(), frame("air-enclosed-off").get(),
             "an enclosed volume must suppress sun shafts");
    }
#endif
    std::cout << "PASS: graphics effects and exact reset at odd resolutions, sample support depth="
              << capabilities.depthSupported << ", shadows=" << capabilities.shadowsSupported
              << '\n';
}

#ifndef SDL_PLATFORM_MACOS
void graphics_resource_failure_contract(const std::filesystem::path &shaders,
                                        const std::filesystem::path &out) {
    const auto basicShaders =
        out / ("baseline-only-shaders-" +
               std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    std::filesystem::create_directories(basicShaders);
    for (const auto *file : {"scene.vert.spv", "scene_world_lighting.frag.spv"})
        std::filesystem::copy_file(shaders / file, basicShaders / file,
                                   std::filesystem::copy_options::overwrite_existing);
    Renderer renderer("Birch missing effect resource fixture", basicShaders, 115, 95, true);
    CameraView camera{{}, {0, 0, 1}, 90.F};
    renderer.draw(camera, {}, {});
    const auto before = capture(renderer, out / "graphics-missing-assets-before.bmp");
    const int samples = renderer.antialias_samples();
    camera.graphics.shadows = camera.graphics.bloom = camera.graphics.distanceBlur = 1.F;
    camera.graphics.contactOcclusion = 1.F;
    camera.graphics.highResolutionShadows = true;
    renderer.draw(camera, {}, {});
    const auto after = capture(renderer, out / "graphics-missing-assets-after.bmp");
    const auto status = renderer.graphics_status();
    require(
        !status.failure.empty() && status.active == GraphicsProfile{} &&
            status.cachedTextureBytes == 0 && renderer.antialias_samples() == samples,
        "missing optional shaders fall back without retaining partial resources or changing MSAA");
    for (int y = 0; y < renderer.height(); ++y)
        for (int x = 0; x < renderer.width(); ++x)
            if (pixel(before.get(), x, y) != pixel(after.get(), x, y))
                throw std::runtime_error("missing optional assets changed Current pixels");

    const auto capabilities = renderer.graphics_status();
    if (capabilities.filtersSupported && capabilities.depthSupported &&
        capabilities.shadowsSupported) {
        for (const auto *file :
             {"graphics.vert.spv", "graphics.frag.spv", "graphics_depth.frag.spv",
              "graphics_filter_depth.frag.spv", "scene_shadow.frag.spv"})
            std::filesystem::copy_file(shaders / file, basicShaders / file,
                                       std::filesystem::copy_options::overwrite_existing);
        renderer.draw(camera, {}, {});
        require(renderer.graphics_status().cachedTextureBytes == 0,
                "a failed request does not retry resource construction every frame");
        const auto requested = camera.graphics;
        camera.graphics = {};
        renderer.draw(camera, {}, {});
        camera.graphics = requested;
        renderer.draw(camera, {}, {});
        const auto restored = renderer.graphics_status();
        require(restored.failure.empty() && restored.active == requested &&
                    restored.filterPasses == 9 && renderer.antialias_samples() == samples,
                "a new opt-in after reset recovers resources without changing MSAA");
    }
}
#endif

void volume_light_boundary_contract(const std::filesystem::path &shaders,
                                    const std::filesystem::path &out) {
    Renderer renderer("Birch light volume boundary regression", shaders, 256, 192, true);
    CameraView camera{{}, {0, 0, 1}, 90.F, 60.F, 0.F};
    LightingVolume volume{};
    volume.bounds = {{-10, -12, -1}, {0, 12, 15}};
    volume.ambient = .46F;
    volume.hazeColor = {.12F, .10F, .09F};
    volume.hazeDensity = .025F;
    volume.lights[0] = {{-1, .75F, 1.8F}, 5.F, {1.3F, 0, 0}};
    volume.lights[1] = {{1, .75F, 1.8F}, 5.F, {0, 0, 1.3F}};
    volume.lights[2] = {{1, .75F, 1.8F}, 5.F, {0, 1.3F, 0}};
    DrawList wall;
    quad(wall, {}, 3.F, 5.F, {.38F, .38F, .38F, 1.F}, false);
    camera.lighting = volume;
    renderer.draw(camera, wall, {});
    auto base = capture(renderer, out / "graphics-lights-local.bmp");
    const int x = renderer.width() / 2, y = renderer.height() / 2;
    camera.lighting->lights[0].worldSpace = camera.lighting->lights[1].worldSpace = true;
    renderer.draw(camera, wall, {});
    auto portable = capture(renderer, out / "graphics-lights-portable.bmp");
    const auto inside = pixel(base.get(), x - 18, y);
    expect(portable.get(), x - 18, y, inside, "opt-in keeps the enclosed light sum", 0);
    const auto outside = pixel(base.get(), x + 18, y);
    const auto lit = pixel(portable.get(), x + 18, y);
    require(lit[0] > outside[0] + 8 && lit[2] > outside[2] + 8 && lit[1] == outside[1],
            "both portable lights cross the boundary, the local green lamp stays enclosed");

    DrawList water;
    const std::array corners{Vec3{-5, 0, 1}, Vec3{5, 0, 1}, Vec3{5, 0, 8}, Vec3{-5, 0, 8}};
    for (int index : {0, 1, 2, 0, 2, 3})
        water.vertices.push_back(
            {corners[std::size_t(index)], {0, 1, 0}, {.12F, .35F, .46F, .63F}});
    camera.eye = {0, 3, 0};
    camera.target = {0, 0, 3};
    camera.fov_deg = 65.F;
    for (bool moving : {false, true}) {
        camera.waterMotion = moving;
        camera.lighting = volume;
        renderer.draw(camera, {}, {}, water.vertices);
        auto local = capture(renderer, out / (moving ? "graphics-moving-water-local.bmp"
                                                     : "graphics-water-local.bmp"));
        camera.lighting->lights[0].worldSpace = camera.lighting->lights[1].worldSpace = true;
        renderer.draw(camera, {}, {}, water.vertices);
        auto world = capture(renderer, out / (moving ? "graphics-moving-water-portable.bmp"
                                                     : "graphics-water-portable.bmp"));
        auto before = pixel(local.get(), x + 18, y);
        auto after = pixel(world.get(), x + 18, y);
        require(after[0] > before[0] + 3 && after[2] > before[2] + 3 && after[1] == before[1] &&
                    after[3] == before[3],
                "portable lights tint calm and moving water beyond lighting volume bounds");
    }
}
void ui_contract(Renderer &renderer, const std::filesystem::path &output) {
    const CameraView camera{{0, 0, 0}, {0, 0, 1}, 90};
    renderer.draw(camera, {}, {}); // Acquire the native window's actual drawable size.
    const int w = renderer.width(), h = renderer.height();
    require(w >= 32 && h >= 32, "render target is large enough for pixel tests");
    const float halfW = static_cast<float>(w) / 2, halfH = static_cast<float>(h) / 2;
    DrawList ui;
    ui.rect(0, 0, halfW, halfH, {1, 0, 0, 1});
    ui.rect(halfW, 0, halfW, halfH, {0, 1, 0, 1});
    ui.rect(0, halfH, halfW, halfH, {0, 0, 1, 1});
    ui.rect(halfW, halfH, halfW, halfH, {1, 1, 0, 1});
    ui.rect(2, 2, 12, 12, {1, 1, 1, 0.5F});
    renderer.draw(camera, {}, ui);
    auto image = capture(renderer, output / "renderer-ui.bmp");
    expect(image.get(), w / 4, h / 4, {255, 0, 0, 255}, "top-left red / +Y screen convention");
    expect(image.get(), 3 * w / 4, h / 4, {0, 255, 0, 255}, "top-right green / vertex attributes");
    expect(image.get(), w / 4, 3 * h / 4, {0, 0, 255, 255}, "bottom-left blue / uniform matrix");
    expect(image.get(), 3 * w / 4, 3 * h / 4, {255, 255, 0, 255}, "bottom-right / UI unlit flag");
    expect(image.get(), 8, 8, {255, 128, 128, 255}, "source-alpha blend");
}
void font_contract(Renderer &renderer, const std::filesystem::path &output) {
    DrawList ui;
    require(ui.text_width("ii", 3) == ui.text_width("WW", 3), "Fabric text remains monospaced");
    ui.text_style = DrawList::TextStyle::modern;
    require(ui.text_width("ii", 3) < ui.text_width("WW", 3), "Atkinson advances are proportional");
    require(ui.text_width("i\nWW", 3) == ui.text_width("WW", 3), "line width is the longest run");
    ui.rect(0, 0, 248, 156, {0, 0, 0, 1});
    const auto rectVertices = ui.vertices.size();
    ui.text(8, 8, "World settings", 3, {1, 1, 1, 1});
    require(ui.vertices.size() == rectVertices + 13 * 6, "one quad per non-space glyph");
    // A 69 px title on a 1280 x 800 drawable used to magnify 32 px glyphs.
    constexpr float titleScale = 69.F / 8.F;
    const auto heading = ui.vertices.size();
    ui.text(8, 70, "Cavern", titleScale, {1, 1, 1, 1});
    require(ui.vertices.size() == heading + 6 * 6, "large type keeps one quad per letter");
    require(ui.text_width("Cavern", titleScale) == ui.text_width("Cavern", 1.F) * titleScale,
            "larger coverage preserves layout metrics");
    DrawList small;
    small.text_style = DrawList::TextStyle::modern;
    small.text(0, 0, "C", 3, {1, 1, 1, 1});
    const auto sampledWidth = ui.vertices[heading + 1].normal.x - ui.vertices[heading].normal.x;
    require(sampledWidth > 2.F * (small.vertices[1].normal.x - small.vertices[0].normal.x),
            "a heading samples denser glyph coverage");

    const CameraView camera{{0, 0, 0}, {0, 0, 1}, 90};
    renderer.draw(camera, {}, ui);
    const auto image = capture(renderer, output / "renderer-atkinson.bmp");
    int solid = 0, edge = 0;
    for (int y = 8; y < 52; ++y)
        for (int x = 8; x < 224; ++x) {
            const auto red = pixel(image.get(), x, y)[0];
            solid += red > 225 ? 1 : 0;
            edge += red > 24 && red < 225 ? 1 : 0;
        }
    require(solid > 30 && edge > 30, "font has filled strokes and antialiased coverage");
    solid = edge = 0;
    for (int y = 70; y < 150; ++y)
        for (int x = 8; x < 240; ++x) {
            const auto red = pixel(image.get(), x, y)[0];
            solid += red > 225 ? 1 : 0;
            edge += red > 24 && red < 225 ? 1 : 0;
        }
    require(solid > 1500 && edge > 100 && edge < solid,
            "heading retains antialiasing without spreading the edges through the strokes");
}

void status_hud_contract(Renderer &renderer, const std::filesystem::path &output) {
    constexpr std::string_view version = BIRCH_HUD_VERSION;
    constexpr std::string_view coords = "X 21845.3  Y 170.7  Z 21845.3 m";
    const auto title = app::status_title("Peaceful Realm", version);
    require(title == std::string("Peaceful Realm | ") + BIRCH_HUD_VERSION, "realm and build share one label");
    require(app::status_title({}, version) == version, "picker has only the build label");
    const CameraView camera{{0, 0, 0}, {0, 0, 1}, 90};
    DrawList ui;
    ui.text_style = DrawList::TextStyle::nunito;
    app::draw_status_hud(ui, static_cast<float>(renderer.width()), title, "120 FPS", coords);
    const auto left = ui.vertices[1].position.x;
    const auto nextCard = std::find_if(ui.vertices.begin() + 6, ui.vertices.end(), [](DrawVertex v) {
        return v.color.a == birch::ui::panelBackground.a;
    });
    require(nextCard != ui.vertices.end() && left < nextCard->position.x, "HUD cards stay separate");
    renderer.draw(camera, {}, ui);
    const auto image = capture(renderer, output / "renderer-status-hud.bmp");
    const auto bright_pixels = [&](int leftEdge, int rightEdge) {
        int count = 0;
        for (int y = 12; y < 28; ++y)
            for (int x = leftEdge; x < rightEdge; ++x)
                count += pixel(image.get(), x, y)[0] > 145 ? 1 : 0;
        return count;
    };
    require(bright_pixels(10, static_cast<int>(left)) > 20 &&
                bright_pixels(static_cast<int>(nextCard->position.x), renderer.width() - 9) > 20,
            "both corners draw readable HUD glyphs");
}

void message_contract(Renderer &renderer, const std::filesystem::path &output) {
    const int w = renderer.width(), h = renderer.height();
    DrawList hud;
    ui::Message message;
    message.show("Checkpoint saved");
    message.advance(.5);
    message.draw(hud, {float(w), float(h)});
    const Vec3 eye{0, 12, 0};
    const CameraView camera{eye, eye + Vec3{-1, .1F, 0},      56.F, 450.F,
                            1.F, sample_atmosphere(18.F, 1.F)};
    renderer.draw(camera, {}, hud);
    const auto image = capture(renderer, output / "renderer-message.bmp");
    int bright = 0, dark = 0;
    for (int y = h / 5; y < h / 4; ++y)
        for (int x = w / 2 - 50; x < w / 2 + 50; ++x) {
            const auto red = pixel(image.get(), x, y)[0];
            bright += red > 180;
            dark += red < 80;
        }
    require(bright > 40 && dark > 500, "message text contrasts with its translucent panel");
}

void cat_eye_contract(Renderer &renderer, const std::filesystem::path &output) {
    const DemoWorldDefinition mini(WorldMode::mini);
    const auto cats = mini.residents();
    require(cats.size() == 2, "Mini's render fixture uses both authored cats");
    for (const auto &cat : cats) {
        WorldFigure figure{};
        figure.bounds = {{-cat.radius, 0, -cat.radius}, {cat.radius, cat.height, cat.radius}};
        figure.facing = {0, 0, 1};
        figure.model = cat.model;
        DrawList scene;
        app::draw_figures(scene, std::span{&figure, 1});
        renderer.draw({{0, .46F, 1.2F}, {0, .33F, 0}, 42}, scene, {});
        const auto name = std::string(cat.name);
        const auto image = capture(renderer, output / ("renderer-cat-" + name + ".bmp"));
        std::array<int, 2> amber{}, green{};
        const int mid = renderer.width() / 2;
        for (int y = 55; y < 120; ++y)
            for (int x = mid - 34; x < mid + 34; ++x) {
                const auto [r, g, b, a] = pixel(image.get(), x, y);
                const int side = x < mid ? 0 : 1;
                amber[side] += r > g + 50 && g > b + 30 ? 1 : 0;
                green[side] += g > r + 50 && g > b + 60 ? 1 : 0;
            }
        const auto &expected = cat.name == "Echo" ? amber : green;
        const auto &unexpected = cat.name == "Echo" ? green : amber;
        require(std::min(expected[0], expected[1]) > 12 && unexpected[0] + unexpected[1] == 0,
                name + "'s two eye colors are distinguishable in the native draw path");
    }
}

void world_contract(Renderer &renderer, const std::filesystem::path &output, bool reversed) {
    // Translation exercises the entire column-major matrix and eye uniform.
    // A distant, fractional world origin makes an incorrect eye-buffer offset
    // visible as fog, without sampling a deliberately darkened voxel edge.
    const Vec3 eye{50.25F, 30.25F, -70.25F};
    const CameraView camera{eye, eye + Vec3{0, 0, 1}, 90};
    DrawList scene, ui;
    quad(scene, eye, 2, 0.8F, {1, 0, 0, 1}, reversed);
    quad(scene, eye, 4, 1.6F, {0, 0, 1, 1}, reversed);     // Drawn later but behind red.
    quad(scene, eye, 0.03F, 0.8F, {0, 1, 0, 1}, reversed); // Before the near plane.
    quad(scene, eye, -2, 0.8F, {0, 1, 0, 1}, reversed);    // Behind the camera.
    ui.rect(0, 0, 16, 16, {1, 1, 1, 1});
    renderer.draw(camera, scene, ui);
    auto image = capture(
        renderer, output / (reversed ? "renderer-world-back.bmp" : "renderer-world-front.bmp"));
    const auto center = pixel(image.get(), renderer.width() / 2, renderer.height() / 2);
    require(center[0] >= 195 && center[0] <= 205 && center[1] < 3 && center[2] < 3,
            "lit red foreground survives depth test, near clipping and either winding; got " +
                std::to_string(center[0]) + "," + std::to_string(center[1]) + "," +
                std::to_string(center[2]));
    expect(image.get(), 8, 8, {255, 255, 255, 255}, "HUD draws unlit after world uniforms");
    const auto skyTop = pixel(image.get(), renderer.width() - 8, 8);
    const auto skyBottom = pixel(image.get(), renderer.width() - 8, renderer.height() - 8);
    require(skyTop[0] < skyBottom[0] && skyTop[1] < skyBottom[1],
            "sky gradient retains top-to-bottom orientation");
}
void facade_depth_contract(Renderer &renderer, const std::filesystem::path &output) {
    // Harbor glass sits 4 cm ahead of its backing. Moving the camera a
    // fraction of a metre must never expose the wall through the glass.
    const Vec3 origin{320.F, 175.F, -440.F};
    for (int frame = 0; frame < 6; ++frame) {
        const Vec3 eye = origin + Vec3{frame * .24F, 0, frame * .37F};
        const CameraView camera{eye, eye + Vec3{0, 0, 1}, 75.F, 1000.F, 0.F};
        DrawList scene, foreground;
        quad(scene, origin, 600.F, 100.F, {1, 0, 0, 1}, false);
        quad(scene, origin, 599.96F, 80.F, {0, 1, 0, 1}, false);
        if (frame % 2)
            foreground.rect(0, 0, 8, 8, {0, 0, 1, 1});
        renderer.draw(camera, scene, {}, {}, {}, foreground.vertices);
        const auto image = capture(renderer, output / "renderer-facade.bmp");
        for (int offset : {-5, 0, 5}) {
            const auto center = pixel(image.get(), renderer.width() / 2 + offset,
                                      renderer.height() / 2);
            require(center[1] > center[0] + 100, "distant glass lost depth to backing wall");
        }
    }
}
void translucent_terrain_contract(Renderer &renderer, const std::filesystem::path &output) {
    const CameraView camera{{0, 0, 0}, {0, 0, 1}, 90};
    const ColumnCoord column{0, 0};
    DrawList bed, water, figure;
    quad(bed, {}, 4.F, 2.F, {1, 0, 0, 1}, false);
    quad(water, {}, 2.F, 1.F, {0, 1, 0, .5F}, false);
    quad(figure, {}, 1.F, .12F, {0, 0, 1, 1}, false);
    renderer.begin_terrain_column(column, bed.vertices.size() + water.vertices.size());
    renderer.upload_terrain_section(column, water.vertices, {0, 0, 2}, 2.F);
    renderer.upload_terrain_section(column, bed.vertices, {0, 0, 4}, 2.F);
    renderer.publish_terrain_column(column);
    renderer.draw(camera, figure, {});
    const auto image = capture(renderer, output / "renderer-translucent-terrain.bmp");
    const auto x = renderer.width() / 2, y = renderer.height() / 2;
    const auto blended = pixel(image.get(), x + renderer.height() / 8, y);
    require(blended[0] > 60 && blended[0] < 140 && blended[1] > 60 && blended[1] < 140 &&
                blended[2] < 8,
            "translucent water blends with the opaque bed behind it");
    const auto foreground = pixel(image.get(), x, y);
    require(foreground[0] < 5 && foreground[1] < 5 && foreground[2] > 180,
            "translucent water respects depth from a nearer figure");
    renderer.remove_terrain_column(column);

    bed.vertices.insert(bed.vertices.end(), figure.vertices.begin(), figure.vertices.end());
    DrawList ui;
    ui.rect(0, 0, 16, 16, {1, 1, 1, 1});
    renderer.draw(camera, bed, ui, water.vertices);
    const auto flowing = capture(renderer, output / "renderer-flowing-terrain.bmp");
    expect(flowing.get(), x, y, foreground, "dynamic water respects foreground depth");
    expect(flowing.get(), x + renderer.height() / 8, y, blended,
           "dynamic water blends like streamed water");
    expect(flowing.get(), 8, 8, {255, 255, 255, 255}, "HUD follows dynamic water in frame data");
}

void reflective_water_contract(Renderer &renderer, const std::filesystem::path &output) {
    const auto horizontal = [](float height, Color color) {
        DrawList list;
        quad(list, {}, 0.F, 8.F, color, false);
        for (auto &vertex : list.vertices) {
            vertex.position = {vertex.position.x, height, vertex.position.y};
            vertex.normal = {0, 1, 0};
        }
        return list;
    };
    const auto bed = horizontal(-.12F, {.55F, .29F, .13F, 1});
    const auto water = horizontal(0.F, {.22F, .36F, .28F, .35F});
    const ColumnCoord column{0, 0};
    renderer.begin_terrain_column(column, bed.vertices.size() + water.vertices.size());
    renderer.upload_terrain_section(column, bed.vertices, {0, 0, 0}, 8.F);
    renderer.upload_terrain_section(column, water.vertices, {0, 0, 0}, 8.F);
    renderer.publish_terrain_column(column);
    renderer.draw({{0, 3.F, -.3F}, {0, 0, 0}, 70}, {}, {});
    const auto down = capture(renderer, output / "renderer-water-bed.bmp");
    renderer.draw({{0, .22F, -4.F}, {0, 0, 0}, 70}, {}, {});
    const auto grazing = capture(renderer, output / "renderer-water-reflection.bmp");
    const auto x = renderer.width() / 2, y = renderer.height() / 2;
    const auto bedColor = pixel(down.get(), x, y);
    const auto reflection = pixel(grazing.get(), x, y);
    require(bedColor[0] > bedColor[2] + 30, "downward view sees the warm bed through water");
    require(reflection[2] > bedColor[2] + 35, "grazing angle increases reflected sky color");
    CameraView camera{{0,1.6F,-4.F}, {0,0,0}, 70};
    camera.waterMotion = true;
    camera.lighting = LightingVolume{{{-10,-10,-10},{10,10,10}}, .018F};
    auto &volume = *camera.lighting;
    volume.hazeColor = {.035F, .055F, .095F};
    volume.hazeDensity = .014F;
    const auto draw = [&](const char *file) {
        renderer.draw(camera, {}, {});
        return capture(renderer, output / file);
    };
    const auto dark = draw("water-dark.bmp");
    // Seven active slots with zero tint keep the last light at index 7.
    volume.lights.fill({{0,2.F,2.F}, 12.F, {}});
    volume.lights[7].color = {.33F,.06F,2.8F};
    const auto lit = draw("water-local-light.bmp");
    const auto tint = pixel(lit.get(),x,y);
    require(tint[2] > pixel(dark.get(),x,y)[2] + 15 && tint[2] > tint[1] + 12,
            "the eighth local light softly tints the liquid surface");
    camera.surfaceSeconds = .63F;
    const auto steady = draw("water-local-light-later.bmp");
    for (int row = y - 8; row <= y + 8; ++row)
        for (int col = x - 16; col <= x + 16; ++col)
            require(pixel(lit.get(),col,row) == pixel(steady.get(),col,row),
                    "fixed lights on still pools never generate moving specular bands");
    camera.surfaceSeconds = 0.F;
    volume.lights.fill({});
    require(pixel(draw("water-lights-off.bmp").get(),x,y) == pixel(dark.get(),x,y),
            "removing all eight fixture lights restores the dark pool");
    camera.movingLight = PointLight{{0,.7F,1.F}, 5.F, {2.F,.07F,.04F}};
    require(pixel(draw("water-moving-light.bmp").get(),x,y)[0] > pixel(dark.get(),x,y)[0] + 10,
            "movement light reaches the liquid surface");
    camera.movingLight.reset();
    camera.spotlight = SpotLight{{camera.eye, 12.F, {1.8F,1.2F,.5F}},
                                 normalized(camera.target - camera.eye), .8F, .9F};
    require(pixel(draw("water-beam.bmp").get(),x,y)[0] > pixel(dark.get(),x,y)[0] + 3,
            "a held light reaches the liquid surface");
    camera.spotlight.reset();
    volume.hazeDensity=0.F;
    volume.skyFalloff=3.F;
    volume.roof.fill({4.F, 2.F});
    const auto exposed=pixel(draw("sky-open.bmp").get(),x,y);
    volume.roof.fill({-4.F, 2.F});
    const auto covered=pixel(draw("sky-covered.bmp").get(),x,y);
    require(exposed[2]>covered[2]+12,"the same surface loses skylight under a roof");
    volume.lights[0]={{0,2,2},12.F,{.08F,.02F,3.F}};
    require(pixel(draw("sky-relit.bmp").get(),x,y)[2]>covered[2]+12,
            "roof cover leaves independent point lighting intact");
    volume.lights.fill({});
    volume.skyFalloff=0.F;
    volume.hazeDensity=.014F;
    renderer.remove_terrain_column(column);

    auto moving = water.vertices;
    for (auto &v : moving)
        v.normal = encode_liquid_face(v.normal, {.5F,.83F,.76F});
    renderer.begin_terrain_column(column, bed.vertices.size() + moving.size());
    renderer.upload_terrain_section(column, bed.vertices, {0,0,0}, 8.F);
    renderer.upload_terrain_section(column, moving, {0,0,0}, 8.F);
    renderer.publish_terrain_column(column);
    const auto current = draw("water-current.bmp");
    camera.surfaceSeconds = .44F;
    const auto later = draw("water-current-later.bmp");
    int changes = 0;
    for (int row = y - 8; row <= y + 8; ++row)
        for (int col = x - 16; col <= x + 16; ++col) {
            const int g = pixel(current.get(),col,row)[1];
            const int delta = std::abs(g - pixel(later.get(),col,row)[1]);
            changes += delta > 1;
            require(delta < 8 && std::abs(g - pixel(current.get(),col+1,row)[1]) < 7,
                    "moving water remains smooth across adjacent pixels and through time");
        }
    require(changes > 180 && pixel(current.get(),x,y)[1] > pixel(dark.get(),x,y)[1] + 12,
            "packed currents have subtle motion and remain brighter than still pools");
    renderer.remove_terrain_column(column);

    DrawList sheet;
    quad(sheet,{},2.F,1.F,{.12F,.55F,.74F,.98F},false);
    for (auto &v : sheet.vertices)
        v.normal = encode_liquid_face(v.normal, {0,1,0});
    CameraView falls{{0,0,0},{0,0,1},90.F};
    falls.waterMotion = true;
    const auto through = [&](Color tint, const char *name) {
        DrawList backing;
        quad(backing,{},4.F,3.F,tint,false);
        renderer.draw(falls,backing,{},sheet.vertices);
        return capture(renderer,output/name);
    };
    const auto warm = through({1,0,0,1},"water-fall-red-bed.bmp");
    const auto cold = through({0,0,1,1},"water-fall-blue-bed.bmp");
    require(pixel(warm.get(),x,y)[0] > pixel(cold.get(),x,y)[0] + 25 &&
            pixel(cold.get(),x,y)[2] > pixel(warm.get(),x,y)[2] + 25,
            "the falling sheet remains translucent over its surroundings");
    falls.surfaceSeconds = .75F;
    const auto wash = through({0,0,1,1},"water-fall-later.bmp");
    require(pixel(cold.get(),x,y) != pixel(wash.get(),x,y), "the vertical sheet moves without textured streaks");
}

class WorldRenderFixture final : public ColumnVisuals, public DistantTerrainSink {
  public:
    explicit WorldRenderFixture(Renderer &renderer) : renderer_(renderer) {}
    DistantTerrain distant{*this, DistantLod::fine};
    std::size_t terrain_allocation_bytes(std::size_t vertices) const noexcept override {
        return Renderer::terrain_allocation_bytes(vertices);
    }
    void begin_terrain_column(ColumnCoord column, std::size_t size) override {
        renderer_.begin_terrain_column(column, size);
    }
    void upload_terrain_section(ColumnCoord column, std::span<const DrawVertex> vertices,
                                Vec3 center, float half) override {
        renderer_.upload_terrain_section(column, vertices, center, half);
    }
    void publish_terrain_column(ColumnCoord column) override {
        renderer_.publish_terrain_column(column);
        distant.detail_published(column);
    }
    void remove_terrain_column(ColumnCoord column) noexcept override {
        renderer_.remove_terrain_column(column);
        distant.detail_removed(column);
    }
    void upload_distant(ColumnCoord first, std::span<const DrawVertex> vertices, Aabb bounds) override {
        renderer_.upload_distant_patch(first, vertices, bounds);
    }
    void draw_distant_ranges(ColumnCoord first, std::span<const DistantDrawRange> ranges) override {
        renderer_.set_distant_ranges(first, ranges);
    }
    void remove_distant(ColumnCoord first) noexcept override {
        renderer_.remove_distant_patch(first);
    }

  private:
    Renderer &renderer_;
};

void wait_for_scene(WorldPlay &play) {
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(12);
    while (!play.ready() && std::chrono::steady_clock::now() < deadline) {
        play.pump();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    require(play.ready(), "capture location became ready");
}

void cove_surface_contract(Renderer &renderer, const std::filesystem::path &output) {
    WorldRenderFixture sink(renderer);
    DemoWorldPlay play(WorldMode::mini, &sink);
    wait_for_scene(play);

    constexpr float offset = static_cast<float>(kWorldSceneCenter - 2048);
    const Vec3 pane = Vec3{2057.5F + offset, 37.5F, 2065.5F + offset} * kWorldVoxelSize;
    const CameraView facingGlass{pane + Vec3{0, 0, 1.6F}, pane, 52};
    renderer.draw(facingGlass, {}, {});
    renderer.capture(output / "renderer-cove-glass.bmp");
    DrawList witness;
    witness.box(pane + Vec3{-.08F, -.08F, -.66F}, {.16F, .16F, .16F},
                {1.F, .02F, .92F, 1.F});
    renderer.draw(facingGlass, witness, {});
    const auto transmitted = capture(renderer, output / "renderer-cove-glass-transmitted.bmp");
    const auto through = pixel(transmitted.get(), renderer.width() / 2, renderer.height() / 2);
    require(through[0] > through[1] + 55 && through[2] > through[1] + 55,
            "an opaque object is visible through both faces of the actual solid Cove pane");

    const auto desired = Vec3{2077.5F + offset, 32.F, 2061.5F + offset} * kWorldVoxelSize;
    std::optional<Vec3> tuft;
    for (const auto &plant : play.wild_plants(kMiniColumn)) {
        if (plant.definition.name != "Grass tuft")
            continue;
        const auto at = play.entities().get(plant.handle)->position;
        if (!tuft || lengthSquared(at - desired) < lengthSquared(*tuft - desired))
            tuft = at;
    }
    require(tuft.has_value(), "Cove capture has a rooted grass tuft");
    renderer.draw({*tuft + Vec3{-.24F, .53F, 1.15F}, *tuft + Vec3{0, .07F, 0}, 52}, {}, {});
    renderer.capture(output / "renderer-cove-grass.bmp");
}

void atmosphere_contract(Renderer &renderer, const std::filesystem::path &output) {
    const Vec3 eye{1370.F, 12.F, 1370.F};
    const auto noon = sample_atmosphere(12.F, 1.F);
    const auto golden = sample_atmosphere(17.1F, 1.F);
    const auto sunset = sample_atmosphere(18.F, 1.F);
    const auto dusk = sample_atmosphere(18.36F, 1.F);
    const auto night = sample_atmosphere(0.F, 1.F);
    require(noon.sun[1] > .7F && std::abs(sunset.sun[1]) < .001F && night.key[0] == 0.F,
            "solar elevation and direct light reach noon, sunset, and night");

    const auto render = [&](Vec3 direction, Atmosphere atmosphere, const char *name) {
        renderer.draw({eye, eye + direction, 56.F, 450.F, 1.F, atmosphere}, {}, {});
        return capture(renderer, output / name);
    };
    const auto toward = render({-1, .10F, 0}, sunset, "weather-sunset-toward-sky.bmp");
    const auto away = render({1, .10F, 0}, sunset, "weather-sunset-away-sky.bmp");
    const auto dark = render({-1, .10F, 0}, night, "weather-night-sky.bmp");
    const auto day = render({-1, .10F, 0}, noon, "weather-noon-sky.bmp");
    const auto x = renderer.width() / 2, y = renderer.height() / 2;
    const auto warmth = pixel(toward.get(), x, y);
    const auto cool = pixel(away.get(), x, y);
    require(warmth[0] > warmth[2] + 25 && cool[2] > cool[0] + 25,
            "the horizon facing the sunset is warm while the antisolar side stays cool");
    require(pixel(dark.get(), x, y)[2] + 65 < pixel(day.get(), x, y)[2],
            "noon and night remain distinct");

    CloudLayer clouds;
    std::vector<DrawVertex> cloudVertices;
    const auto landscape = [&](WorldMode mode, bool pond) {
        WorldRenderFixture sink(renderer);
        DemoWorldPlay play(mode, &sink);
        const TerrainViews terrain{play.definition()};
        const auto feet = play.definition().landmarks()[pond ? 3 : 0].position;
        play.teleport(feet);
        wait_for_scene(play);
        DrawList scene;
        app::draw_figures(scene, play.figures());
        const auto camera = pond ? play.eye() + Vec3{2.F, 1.8F, 15.F} : play.eye() + Vec3{0, 5.F, 0};
        constexpr int distance = 900;
        for (int frame = 0; frame < 200; ++frame)
            sink.distant.update(terrain, camera, distance);
        const auto bridge = sink.distant.detail_bridges(terrain);
        scene.vertices.insert(scene.vertices.end(), bridge.begin(), bridge.end());
        const auto view = [&](const char *name, Vec3 direction, Atmosphere atmosphere) {
            cloudVertices.clear();
            clouds.append(cloudVertices, camera, direction, distance, 64.F,
                          static_cast<float>(renderer.width()) / static_cast<float>(renderer.height()));
            require(!cloudVertices.empty(), "the landscape view has quantized cloud geometry");
            renderer.draw({camera, camera + direction, 64.F, distance, .49F, atmosphere},
                          scene, {}, {}, cloudVertices);
            renderer.capture(output / name);
        };
        if (pond) {
            view("weather-pond-noon.bmp", {-1, -.065F, .04F}, noon);
            view("weather-pond-golden.bmp", {-1, -.065F, .04F}, golden);
            view("weather-pond-sunset.bmp", {-1, -.065F, .04F}, sunset);
            view("weather-pond-antisolar.bmp", {1, -.065F, -.04F}, sunset);
            view("weather-pond-twilight.bmp", {-1, -.065F, .04F}, dusk);
            view("weather-pond-night.bmp", {-1, -.065F, .04F}, night);
            view("weather-pond-overhead.bmp", {.19F, 1.F, .30F}, noon);
        } else {
            view("weather-vista-sunset.bmp", {-1, .11F, 0.F}, sunset);
            view("weather-vista-antisolar.bmp", {1, .11F, 0.F}, sunset);
        }
    };
    landscape(WorldMode::peaceful, true);
    landscape(WorldMode::mountainVista, false);
}

void vista_deck_contract(Renderer &renderer, const std::filesystem::path &output) {
    WorldRenderFixture sink(renderer);
    auto config = birch_demo::demo_streaming_config(WorldMode::mountainVista);
    config.radii.prefetch = app::streamPresets.front().values.radius;
    config.radii.retain = config.radii.prefetch + 2;
    config.spawn_visual_radius = config.radii.prefetch;
    // Match the lowest native graphics preset rather than the provider-only
    // fallback. This fixture renders the same dense detail window as the game.
    constexpr std::size_t MiB = 1024U * 1024U;
    config.gpu_bytes = 512U * MiB;
    config.resident_bytes = 640U * MiB;
    config.upload_bytes = 2U * MiB;
    DemoWorldPlay play(WorldMode::mountainVista, &sink, config);
    VistaZipline zipline(play);
    VistaPlane plane(play);
    app::VistaPlanePresentation planeArt;
    app::VistaPlanePilot planePilot;
    const TerrainViews terrain{play.definition()};
    wait_for_scene(play);
    for (int i = 0; i < 20; ++i)
        play.tick({});
    require(play.grounded(), "Mountain Vista capture uses the grounded game spawn");
    require(length(play.position() - play.definition().spawn()) < .04F,
            "Mountain Vista capture uses the unmodified spawn position");

    CloudLayer clouds;
    std::vector<DrawVertex> cloudVertices;
    const auto view = [&](const char *name, Vec3 direction,std::optional<Vec3> chase = {}) {
        const auto eye = chase.value_or(play.eye());
        constexpr int distance = app::WorldSettings::defaultRenderDistance;
        constexpr float fov = 78.F;
        for (int i = 0; i < 200; ++i)
            sink.distant.update(terrain, eye, distance);
        DrawList scene;
        app::draw_figures(scene, play.figures());
        app::draw_vista_zipline(scene,zipline);
        DrawList prop;
        planeArt.draw(scene,prop,plane.pose());
        const auto bridges = sink.distant.detail_bridges(terrain);
        scene.vertices.insert(scene.vertices.end(), bridges.begin(), bridges.end());
        cloudVertices.clear();
        clouds.append(cloudVertices, eye, direction, distance, fov,
                      static_cast<float>(renderer.width()) / static_cast<float>(renderer.height()));
        renderer.draw({eye, eye + direction, fov, static_cast<float>(distance), app::hazeScale[0]},
                      scene, {}, {}, cloudVertices, {}, prop.vertices);
        renderer.capture(output / name);
    };
    view("vista-deck-north.bmp", {0, 0, -1});
    view("vista-deck-east.bmp", {1, 0, 0});
    view("vista-deck-south.bmp", {0, 0, 1});
    view("vista-deck-west.bmp", {-1, 0, 0});
    const auto cosPitch = std::cos(app::kVistaDeckPitch);
    view("vista-deck-spawn.bmp", {std::sin(app::kVistaDeckYaw) * cosPitch,
                                 -std::sin(app::kVistaDeckPitch),
                                 std::cos(app::kVistaDeckYaw) * cosPitch});

    const auto trail = play.definition().landmarks()[2].waypoints;
    const auto firstBend = lerp(app::road_feet(trail[1]), app::road_feet(trail[2]), .57F);
    play.teleport(firstBend);
    wait_for_scene(play);
    for (int i = 0; i < 28; ++i)
        play.tick({});
    view("vista-deck-from-trail.bmp",
         play.definition().spawn() + Vec3{0, .6F, 0} - play.eye());

    play.teleport(VistaZipline::board_pose()-Vec3{3.F,0.F,0.F});
    wait_for_scene(play);
    view("vista-ravine-crossing.bmp",{1.F,-.08F,0.F});

    const auto parked = plane.pose();
    play.teleport(parked.position + parked.right*3.45F + parked.forward*3.9F - Vec3{0.F,.69F,0.F});
    wait_for_scene(play);
    view("vista-prop-plane-runway.bmp",parked.position+Vec3{0.F,.15F,0.F}-play.eye());

    play.teleport(parked.position+parked.right*1.70F-Vec3{0.F,.72F,0.F});
    wait_for_scene(play);
    const auto boardingAim = normalized(parked.position+Vec3{0.F,.46F,0.F}-play.eye());
    require(plane.interact(play,play.eye(),boardingAim) && plane.riding(play),
            "native preview boards through the game's normal plane interaction");
    for (int i = 0; i < 685; ++i) {
        play.pump();
        const auto input = planePilot.controls(plane.pose().heading, true, 0.F);
        plane.step(play, input);
        play.tick({});
        planeArt.update(true,false,plane.pose().throttle,kWorldFixedStep,input.roll,input.pitch);
        if (i % 8 == 0)
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    const auto flying = plane.pose();
    require(!flying.grounded && flying.position.y > parked.position.y+1.0F,
            "native preview lifts off holding only W, not teleport");
    const auto chase = planeArt.camera(play,flying);
    view("vista-prop-plane-airborne.bmp",chase.aim,chase.eye);
    planePilot.mouse(265.F, 26.F, flying.heading, true, false);
    planeArt.orbit_mouse(265.F, 26.F, false);
    for (int i = 0; i < 45; ++i)
        planeArt.update(true,true,flying.throttle,kWorldFixedStep);
    const auto orbit = planeArt.camera(play,flying);
    require(length(orbit.eye-chase.eye)>1.F && plane.pose().position == flying.position,
            "RMB orbit changes the camera without moving the aircraft");
    view("vista-prop-plane-orbit.bmp",orbit.aim,orbit.eye);

    planePilot.mouse(115.F, -42.F, flying.heading, false, false);
    for (int i = 0; i < 76; ++i) {
        play.pump();
        const auto input = planePilot.controls(plane.pose().heading, true, 0.F);
        plane.step(play, input);
        play.tick({});
        planeArt.update(true,false,plane.pose().throttle,kWorldFixedStep,input.roll,input.pitch);
        if (i % 8 == 0)
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    const auto steered = plane.pose();
    require(!steered.grounded && dot(steered.forward, flying.right) > .12F &&
            steered.forward.y > flying.forward.y + .035F,
            "native preview turns and pitches by mouse with no roll key");
    const auto steeringView = planeArt.camera(play,steered);
    view("vista-prop-plane-mouse-aim.bmp",steeringView.aim,steeringView.eye);

    for (int i = 0; i < 127; ++i) {
        play.pump();
        const auto input = planePilot.controls(plane.pose().heading, true, .72F);
        plane.step(play, input);
        play.tick({});
        planeArt.update(true,false,plane.pose().throttle,kWorldFixedStep,input.roll,input.pitch);
        if (i % 8 == 0)
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    const auto banked = plane.pose();
    require(!banked.grounded && banked.right.y < -.24F && dot(banked.forward, steered.right) > .14F,
            "native preview rolls independently of mouse steering");
    std::cout << "Vista native terrain peak_gpu_bytes=" << play.terrain().stats().peak_gpu_bytes
              << " peak_resident_bytes=" << play.terrain().stats().peak_resident_bytes << '\n';
    const auto turnView = planeArt.camera(play,banked);
    view("vista-prop-plane-banking.bmp",turnView.aim,turnView.eye);
}

void perch_contract(Renderer &renderer, const std::filesystem::path &output) {
    WorldRenderFixture sink(renderer);
    DemoWorldPlay play(WorldMode::peaceful, &sink);
    play.teleport(play.definition().landmarks()[3].position);
    wait_for_scene(play);
    for (int tick = 0; tick < 320; ++tick)
        play.tick({});
    play.pump();
    const auto figures = play.figures();
    const auto perch = std::ranges::find(figures, "Yellow perch", &WorldFigure::name);
    require(perch != figures.end(), "pond capture has a live perch");
    const auto at = (perch->bounds.min + perch->bounds.max) * .5F;
    const auto eye = at + Vec3{.28F, .18F, .72F};
    const auto aimed = play.hover(eye, at - eye);
    require(aimed && aimed->name == "Yellow perch", "the perch capture uses the ordinary hover query");
    const CameraView camera{eye, at, 47};
    renderer.draw(camera, {}, {});
    const auto empty = capture(renderer, output / "renderer-perch-background.bmp");
    DrawList scene, ui;
    app::draw_figures(scene, figures);
    ui.rect(0, 0, static_cast<float>(renderer.width()), static_cast<float>(renderer.height()),
            {.04F, .20F, .16F, .52F});
    ui.text(8, 8, std::string(aimed->name), 1.F, {1, 1, 1, 1});
    renderer.draw(camera, scene, {});
    const auto visible = capture(renderer, output / "renderer-perch-visible.bmp");
    const int midpoint = renderer.width() / 2, middle = renderer.height() / 2;
    int changed = 0;
    for (int y = middle - 14; y <= middle + 14; ++y)
        for (int x = midpoint - 22; x <= midpoint + 22; ++x) {
            const auto before = pixel(empty.get(), x, y), after = pixel(visible.get(), x, y);
            changed += std::abs(before[0] - after[0]) + std::abs(before[2] - after[2]) > 60 ? 1 : 0;
        }
    require(changed > 60, "submerged fish contributes visible pixels in the native renderer");
    renderer.draw(camera, scene, ui);
    renderer.capture(output / "renderer-yellow-perch.bmp");
}

void antialias_contract(const std::filesystem::path &shaders,
                        const std::filesystem::path &output) {
    constexpr auto hint = "BIRCH_MSAA";
    const auto offscreen = [] {
        require(SDL_SetHintWithPriority(SDL_HINT_VIDEO_DRIVER, "offscreen", SDL_HINT_OVERRIDE),
                "could not select offscreen driver for MSAA");
    };
    offscreen();
    require(SDL_Init(SDL_INIT_VIDEO), "could not initialize SDL for MSAA capability probe");
#if defined(SDL_PLATFORM_MACOS)
    constexpr auto format = SDL_GPU_SHADERFORMAT_MSL;
    constexpr auto driver = "metal";
#else
    constexpr auto format = SDL_GPU_SHADERFORMAT_SPIRV;
    constexpr auto driver = "vulkan";
#endif
    // An independent device probe makes this test fail if the renderer silently
    // chooses 2x/default on a device that actually supports both 4x targets.
    std::unique_ptr<SDL_GPUDevice, decltype(&SDL_DestroyGPUDevice)> device(
        SDL_CreateGPUDevice(format, false, driver), SDL_DestroyGPUDevice);
    require(bool(device), "could not create GPU for MSAA capability probe");
    const auto supports = [&](SDL_GPUSampleCount samples) {
        return SDL_GPUTextureSupportsSampleCount(device.get(), SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM,
                                                 samples) &&
               SDL_GPUTextureSupportsSampleCount(device.get(), SDL_GPU_TEXTUREFORMAT_D32_FLOAT,
                                                 samples);
    };
    const int medium = supports(SDL_GPU_SAMPLECOUNT_2) ? 2 : 1;
    const int automatic = supports(SDL_GPU_SAMPLECOUNT_4) ? 4 : medium;
    const int high = supports(SDL_GPU_SAMPLECOUNT_8) ? 8 : automatic;
    device.reset();
    SDL_Quit();

    constexpr int width = 256, height = 192;
    const CameraView camera{{0, 0, 0}, {0, 0, 1}, 90};
    DrawList scene, foreground, hud;
    quad(scene, {}, 4.F, 8.F, {0, 0, 1, 1}, false);
    for (const auto p : std::array<Vec3, 3>{{{26.22F, 30.12F, 0}, {118.52F, 61.57F, 0},
                                             {35.74F, 132.62F, 0}}}) {
        // Invert this fixture camera's 90-degree projection at Z=2 so the
        // diagonal covers many different subpixel phases on both backends.
        scene.vertices.push_back({{(p.x - width / 2) * (4.F / height),
                                   (height / 2 - p.y) * (4.F / height), 2.F},
                                  {0, 0, -1}, {1, 0, 0, 1}});
    }
    for (const auto p : std::array<Vec3, 3>{{{141.48F, 39.54F, 0}, {239.21F, 74.49F, 0},
                                             {165.76F, 151.78F, 0}}})
        foreground.vertices.push_back({p, {0, 0, 1}, {1, 0, 0, 1}});
    // Subpixel-aligned one-pixel bars would gain partially covered neighbors in
    // a multisampled pass. These should stay identical after scene resolve.
    hud.rect(12.18F, 158.16F, 1.F, 16.F, {1, 1, 1, 1});
    hud.rect(21.32F, 161.26F, 1.F, 16.F, {1, 1, 1, 1});

    struct Region {
        int left, right, top, bottom, insideX, insideY;
        const char *name;
    };
    constexpr Region regions[] = {{22, 122, 26, 137, 50, 95, "world"},
                                   {137, 243, 35, 156, 175, 82, "foreground"}};
    offscreen(); // The probe's SDL_Quit clears hints.
    require(SDL_SetHintWithPriority(hint, "auto", SDL_HINT_OVERRIDE), "could not clear external MSAA override");
    Renderer renderer("Birch multisample regression", shaders, width, height);
    require(renderer.supports_antialiasing(Antialiasing::off) &&
                renderer.supports_antialiasing(Antialiasing::msaa2) == (medium == 2) &&
                renderer.supports_antialiasing(Antialiasing::msaa4) == (automatic == 4) &&
                renderer.supports_antialiasing(Antialiasing::msaa8) == (high == 8),
            "advertised MSAA modes must match the device color and depth capabilities");
    require(renderer.antialias_samples() == automatic, "default selects up to 4x without opting in to 8x");
    Surface baseline(nullptr, SDL_DestroySurface);
    const auto check = [&](Antialiasing mode, const char *setting, int expected) {
        renderer.set_antialiasing(mode);
        require(renderer.antialias_samples() == expected,
                std::string("MSAA setting ") + setting + " selected " +
                    std::to_string(renderer.antialias_samples()) + ", expected " +
                    std::to_string(expected));
        renderer.draw(camera, scene, hud, {}, {}, foreground.vertices);
        const auto file = "renderer-msaa-" + std::string(setting) + ".bmp";
        auto image = capture(renderer, output / file);
        expect(image.get(), 12, 167, {255, 255, 255, 255}, "single-pixel HUD stroke", 0);
        if (baseline)
            for (int y = 155; y < 181; ++y)
                for (int x = 10; x < 24; ++x)
                    require(pixel(image.get(), x, y) == pixel(baseline.get(), x, y),
                            "HUD pixels changed with the scene MSAA sample count");

        const int empty = pixel(image.get(), 8, 80)[0];
        for (const auto &region : regions) {
            const int full = pixel(image.get(), region.insideX, region.insideY)[0];
            require(full - empty > 150, std::string("missing solid ") + region.name + " triangle");
            std::array<int, 3> hit{}; // 25%, 50%, 75% coverage.
            for (int y = region.top; y < region.bottom; ++y)
                for (int x = region.left; x < region.right; ++x) {
                    const int red = pixel(image.get(), x, y)[0];
                    for (int index = 0; index < 3; ++index) {
                        const int blend = empty + ((full - empty) * (index + 1) + 2) / 4;
                        hit[static_cast<std::size_t>(index)] += std::abs(red - blend) <= 3 ? 1 : 0;
                    }
                }
            require((expected == 1 ? hit[1] == 0 : hit[1] > 8) &&
                        (expected >= 4 ? std::min(hit[0], hit[2]) > 8 : hit[0] + hit[2] == 0),
                    std::string(region.name) + " diagonal did not resolve at " +
                        std::to_string(expected) + " samples (quarter/half/three-quarter pixels " +
                        std::to_string(hit[0]) + "/" + std::to_string(hit[1]) + "/" +
                        std::to_string(hit[2]) + ")");
            std::cout << "MSAA " << setting << " (" << expected << "x) " << region.name << ": "
                      << hit[0] << "/" << hit[1] << "/" << hit[2] << " edge coverage pixels\n";
        }
        if (!baseline)
            baseline = std::move(image);
        else if (mode == Antialiasing::off)
            for (int y = 0; y < height; ++y)
                for (int x = 0; x < width; ++x)
                    require(pixel(image.get(), x, y) == pixel(baseline.get(), x, y),
                            "returning to 1x changed the original frame");
        // Submit a frame again before changing modes, without a capture to
        // synchronously drain it. Retired SDL targets may still be in use.
        renderer.draw(camera, scene, hud, {}, {}, foreground.vertices);
    };
    check(Antialiasing::off, "0", 1);
    check(Antialiasing::msaa2, "2", medium);
    check(Antialiasing::msaa4, "4", automatic);
    check(Antialiasing::msaa8, "8", high);
    check(Antialiasing::off, "0-return", 1);
    std::cout << "PASS: " << driver << " capability selection, world and foreground MSAA, "
              << "and byte-identical single-sampled HUD\n";
}

class GpuDistantTerrain final : public DistantTerrainSink {
  public:
    explicit GpuDistantTerrain(Renderer &renderer) : renderer_(renderer) {}
    void upload_distant(ColumnCoord key, std::span<const DrawVertex> vertices, Aabb bounds) override {
        renderer_.upload_distant_patch(key, vertices, bounds);
        active_.insert(key);
    }
    void draw_distant_ranges(ColumnCoord key, std::span<const DistantDrawRange> ranges) override {
        renderer_.set_distant_ranges(key, ranges);
    }
    void remove_distant(ColumnCoord key) noexcept override {
        renderer_.remove_distant_patch(key);
        active_.erase(key);
    }
    ~GpuDistantTerrain() override {
        for (auto key : active_)
            renderer_.remove_distant_patch(key);
    }
    bool contains(ColumnCoord key) const { return active_.contains(key); }

  private:
    Renderer &renderer_;
    std::set<ColumnCoord> active_;
};

void distant_seam_contract(Renderer &renderer, const std::filesystem::path &output) {
    const DemoWorldDefinition world(WorldMode::xtreme);
    const TerrainViews terrain{world};
    const auto observer = world.spawn();
    constexpr int patchCells = kDistantPatchSide * kColumnWidth;
    constexpr float patchMetres = patchCells * kWorldVoxelSize;
    // East edge of the original 3x3 refined ring. The camera stays fixed while
    // observer updates change Alpha/stepped neighbors on either side of it.
    const auto observerX = static_cast<int>(std::floor(observer.x / patchMetres));
    const auto observerZ = static_cast<int>(std::floor(observer.z / patchMetres));
    const int edgeX = (observerX + 2) * patchCells;
    const int centerZ = observerZ * patchCells + patchCells / 2;
    const Vec3 focus{static_cast<float>(edgeX) * kWorldVoxelSize,
                     static_cast<float>(terrain.exterior(edgeX, centerZ).height) *
                         kWorldVoxelSize,
                     static_cast<float>(centerZ) * kWorldVoxelSize};
    const CameraView camera{focus + Vec3{0, 48, -5}, focus, 50};
    renderer.draw(camera, {}, {});
    const auto sky = capture(renderer, output / "renderer-distant-empty.bmp");
    GpuDistantTerrain sink(renderer);
    DistantTerrain range(sink, DistantLod::stepped);
    const auto check = [&](Vec3 eye, const char *name) {
        for (int i = 0; i < 100; ++i)
            range.update(terrain, eye, 450);
        require(range.stats().refined_patches == 9u, "distant fixture filled nine fine patches");
        renderer.draw(camera, {}, {});
        const auto covered = capture(renderer, output / (std::string("renderer-distant-") +
                                                         name + ".bmp"));
        const int centerX = renderer.width() / 2, centerY = renderer.height() / 2;
        for (int y = centerY - 10; y <= centerY + 10; ++y)
            for (int x = centerX - 2; x <= centerX + 2; ++x) {
                const auto clear = pixel(sky.get(), x, y), actual = pixel(covered.get(), x, y);
                const int difference = std::abs(clear[0] - actual[0]) + std::abs(clear[1] - actual[1]) +
                                       std::abs(clear[2] - actual[2]);
                require(difference > 12, std::string("sky leaking through distant seam: ") +
                                             name + " at " + std::to_string(x) + "," +
                                             std::to_string(y));
            }
    };
    check(observer, "stepped-to-alpha");
    check(observer + Vec3{3 * patchMetres, 0, 0}, "alpha-to-stepped");
    const ColumnCoord west{edgeX / kColumnWidth - kDistantPatchSide,
                           centerZ / patchCells * kDistantPatchSide};
    const ColumnCoord east{west.x + kDistantPatchSide, west.z};
    require(sink.contains(west) && sink.contains(east), "both mixed patches exist before eviction");
    for (int i = 0; i < 100; ++i)
        range.update(terrain, observer + Vec3{7 * patchMetres, 0, 0}, 24);
    require(!sink.contains(west) && !sink.contains(east), "evicted both seam patches");
    check(observer, "return");
}
void voxel_texture_contract(const std::filesystem::path &shaders, const std::filesystem::path &output) {
    require(SDL_SetHintWithPriority(SDL_HINT_VIDEO_DRIVER, "offscreen", SDL_HINT_OVERRIDE),
            "could not select offscreen for voxel texture fixture");
    Renderer renderer("Birch voxel texture regression", shaders, 256, 192, true);
    DrawList face;
    quad(face, {}, 1.2F, .38F, {.67F, .48F, .29F, 1.F}, false);
    for (auto &v : face.vertices)
        v.normal = encode_voxel_face(v.normal, 1, 1.F);
    const ColumnCoord column{0, 0};
    renderer.begin_terrain_column(column, face.vertices.size());
    renderer.upload_terrain_section(column, face.vertices, {0,0,1.2F}, .5F);
    renderer.publish_terrain_column(column);
    const CameraView camera{{0,0,0}, {0,0,1}, 62.F};
    const auto draw = [&](const char *filename) {
        renderer.draw(camera, {}, {});
        return capture(renderer, output / filename);
    };
    const auto flat = draw("voxel-texture-flat.bmp");
    const auto texture = shaders.parent_path().parent_path() / "games/birch_demo/textures/dirt.png";
    require(std::filesystem::is_regular_file(texture), "authored dirt texture present");
    // Inset images reuse uploaded backdrops and preserve UI outside the destination.
    require(renderer.set_backdrop(1, texture), "load UI image");
    DrawList overlay;
    overlay.rect(0, 0, float(renderer.width()), float(renderer.height()), {1, 0, 1, 1});
    overlay.images = {{1, 20, 14, 62, 40},
                      {1, 95, 14, 62, 40},
                      {0, 0, 0, 12, 12},
                      {1, -4, 0, 12, 12},
                      {1, 0, 0, 99999, 50}};
    renderer.draw(camera, {}, overlay);
    const auto inset = capture(renderer, output / "ui-images.bmp");
    const std::array<int, 4> magenta{255, 0, 255, 255};
    expect(inset.get(), 2, 2, magenta, "bad image destination skipped");
    expect(inset.get(), 82, 14, magenta, "image gap preserved");
    require(pixel(inset.get(), 51, 34) != magenta &&
                pixel(inset.get(), 51, 34) == pixel(inset.get(), 126, 34),
            "both inset images visible");
    overlay.clear_geometry();
    require(overlay.images.empty(), "stale UI image after clearing");
    require(renderer.set_backdrop(2, texture.parent_path() / "stone.png"), "load second backdrop");
    const auto backdrop = [&](unsigned slot, const char *name) {
        overlay.backdrop = slot;
        renderer.draw(camera, {}, overlay);
        return capture(renderer, output / name);
    };
    const auto dirt = backdrop(1, "backdrop-dirt.bmp");
    const auto stone = backdrop(2, "backdrop-stone.bmp");
    overlay.backdropLayers = {{1, .5F}, {0, 1.F}, {3, 1.F}};
    const auto mixed = backdrop(2, "backdrop-blend.bmp");
    // Both aspect-fill crops must match their settled frames, including at the edges.
    int contrast = 0;
    for (int y = 0; y < renderer.height(); y += 7)
        for (int x = 0; x < renderer.width(); x += 5) {
            const auto a = pixel(dirt.get(), x, y), b = pixel(stone.get(), x, y);
            auto expected = b;
            for (int c = 0; c < 3; ++c) {
                contrast = std::max(contrast, std::abs(a[c] - b[c]));
                expected[c] = (a[c] + b[c] + 1) / 2;
            }
            expect(mixed.get(), x, y, expected, "backdrop crossfade");
        }
    require(contrast > 12, "backdrop fixtures are visually distinct");
    overlay.clear_geometry();
    require(overlay.backdropLayers.empty(), "stale backdrop blend after clearing");
    const std::array files{texture};
    renderer.set_voxel_texture_files(files);
    const auto patterned = draw("voxel-texture-dirt.bmp");
    const std::array missing{output / "intentionally-absent-voxel-texture.png"};
    renderer.set_voxel_texture_files(missing);
    const auto fallback = draw("voxel-texture-missing.bmp");
    unsigned changed = 0;
    int maxDelta = 0;

    for (int y = 75; y < 118; ++y)
        for (int x = 102; x < 154; ++x) {
            const auto plain = pixel(flat.get(), x, y);
            const auto textured = pixel(patterned.get(), x, y);
            require(plain == pixel(fallback.get(), x, y), "missing PNG keeps flat fallback pixels");
            const int delta = std::max({std::abs(plain[0] - textured[0]), std::abs(plain[1] - textured[1]), std::abs(plain[2] - textured[2])});
            changed += delta > 3;
            maxDelta = std::max(maxDelta, delta);
        }
    require(changed > 25 && changed < 400, "the dirt overlay leaves most of the face smooth");
    require(maxDelta <= 25, "dirt specks stay close to the material color");
    std::cout << "PASS: voxel PNG detail and pixel-exact fallback, " << changed << " pixels changed by more than 3 levels; max delta " << maxDelta << "\n";
}
#ifdef BIRCH_CAVERN_RENDER
// Keep the in-game perspective and hand pose. Only translate and uniformly scale
// the projected models so joints can be reviewed side by side at useful sizes.
void held_item_contract(const std::filesystem::path &shaders, const std::filesystem::path &output,
                        bool recordSlash = false) {
    using namespace dangerous_cavern;
    using Item = DangerousItem;
    require(SDL_SetHintWithPriority(SDL_HINT_VIDEO_DRIVER, "offscreen", SDL_HINT_OVERRIDE),
            "could not select the offscreen test driver");
    Renderer renderer("Birch held item regression", shaders, 1536, 1152, true);
    const CameraView camera{{}, {0,0,1}, 90.F};
    DrawList scene, ui, batch, scratch;
    quad(scene, {}, .08F, 2.F, {.068F,.082F,.114F,1.F}, false);
    for (auto &v : scene.vertices) v.normal = kEmissiveWorldNormal;
    ui.text_style = DrawList::TextStyle::modern;
    struct Sample {
        Item kind;
        const DangerousWeaponVariant *variant{};
        bool draw{};
    };
    constexpr std::array samples{
        Sample{Item::wand}, Sample{Item::wand, &dungeonWeaponVariants[0]},
        Sample{Item::wand, &dungeonWeaponVariants[3]}, Sample{Item::wand, &magicWand},
        Sample{Item::sword}, Sample{Item::sword, &dungeonWeaponVariants[1]},
        Sample{Item::bow}, Sample{Item::bow, &dungeonWeaponVariants[2]},
        Sample{Item::healingPotion}, Sample{Item::damagePotion}, Sample{Item::torch},
        Sample{Item::bow, &dungeonWeaponVariants[2], true}
    };
    for (std::size_t index = 0; index < samples.size(); ++index) {
        const auto [kind, variant, draw] = samples[index];
        HeldItemClock clock{};
        clock.kind = kind;
        clock.inHand = clock.owned = true;
        clock.lampGain = clock.torchGain = 1.F;
        if (variant) {
            clock.silhouette = variant->silhouette;
            clock.accent = variant->accent;
        }
        if (draw) clock.cast = HeldItemClock::Cast{variant->bowDrawTicks,variant->bowDrawTicks};
        const auto pose = held_item_pose(clock);
        require(pose.has_value(), "missing held pose");
        const auto first = batch.vertices.size();
        birch::app::draw_held_dangerous_item(batch, scratch, 1280.F, 800.F, 78.F, *pose, 0.F, true);
        auto model = std::span{batch.vertices}.subspan(first);
        float l = 1.e6F, r = -l, t = l, b = r;
        for (const auto &v : model) {
            require(finite(v.position), "non-finite projected vertex");
            if (v.color.a < 1.F) continue;
            l = std::min(l,v.position.x); r = std::max(r,v.position.x);
            t = std::min(t,v.position.y); b = std::max(b,v.position.y);
        }
        require(r > l && b > t, "missing solid geometry");
        const float x = 384.F * static_cast<float>(index % 4) + 192.F;
        const float y = 384.F * static_cast<float>(index / 4) + 184.F;
        const float scale = 264.F / std::max(r-l,b-t);
        for (auto &v : model) {
            v.position.x = x + scale * (v.position.x - (l+r)*.5F);
            v.position.y = y + scale * (v.position.y - (t+b)*.5F);
        }
        std::string name{variant ? variant->name : dangerous_item_name(kind, true)};
        if (draw) name += " at full draw";
        ui.text(x - ui.text_width(name, 2.F) * .5F, y + 158.F, name, 2.F, {.78F,.83F,.9F,1.F});
    }
    renderer.draw(camera, scene, ui, {}, {}, batch.vertices);
    const auto original = capture(renderer, output/"held-items.bmp");
    // Geometry near the eye must agree down to the grip, irrespective of
    // part order. Keep blended halos behind the opaque triangles.
    DrawList reversed;
    for (auto v : batch.vertices)
        if (v.position.z == 1.F) reversed.vertices.push_back(v);
    for (std::size_t n = batch.vertices.size(); n > 0; n -= 3) {
        if (batch.vertices[n-1].position.z == 1.F) continue;
        for (std::size_t i = n-3; i < n; ++i) reversed.vertices.push_back(batch.vertices[i]);
    }
    require(reversed.vertices.size() == batch.vertices.size(), "unclassified held triangle");
    renderer.draw(camera, scene, ui, {}, {}, reversed.vertices);
    const auto swapped = capture(renderer, output/"held-items-reversed.bmp");
    int changed = 0;
    for (int y = 0; y < original->h; y += 2) {
        for (int x = 0; x < original->w; x += 2) {
            const auto a = pixel(original.get(),x,y), b = pixel(swapped.get(),x,y);
            if (std::abs(a[0]-b[0])+std::abs(a[1]-b[1])+std::abs(a[2]-b[2]) > 12) ++changed;
        }
    }
    // Isolated ties can occur at a shared edge between two solid voxels.
    require(changed <= 20, "held model depth depends on face order at " + std::to_string(changed) + " samples");
    std::cout << "PASS: held item depth, " << changed << " order-dependent samples\n";

    // Scrub the full attack, including the transition from a pending cast to
    // the committed use, and the loop boundary on a held primary input.
    using namespace dangerous_item_detail;
    ui.vertices.clear();
    ui.rect(760,575,16,2,{.85F,.9F,.95F,.7F});
    ui.rect(767,568,2,16,{.85F,.9F,.95F,.7F});
    Vec3 idle{}, previous{}, beforeImpact{}, cuttingDirection{};
    for (GrowthTick tick=0; tick<=scimitarCycleTicks; ++tick) {
        HeldItemClock clock{};
        clock.kind = Item::sword;
        clock.inHand = clock.owned = true;
        clock.silhouette = HeldSilhouette::scimitar;
        if (tick < scimitarWindupTicks) clock.cast = HeldItemClock::Cast{tick,scimitarWindupTicks};
        else clock.lastUse = HeldItemClock::Use{Item::sword,tick-scimitarWindupTicks,false,true};
        const auto pose = held_item_pose(clock);
        const auto edge = pose->transform(swordContactLocal);
        if (tick == 0) {
            idle = edge;
            require(edge.z > pose->hand.position.z + .28F, "resting scimitar should point forward");
            const auto outward = rotate({-1.F,0.F,0.F}, pose->hand.angles);
            require(outward.z > .7F && std::abs(outward.x) < .2F, "resting edge faces forward, spine toward player");
        } else {
            require(length(edge-previous) < .2F, "slash jumps between ticks");
        }
        if (tick == scimitarWindupTicks) {
            beforeImpact = previous;
            cuttingDirection = rotate({-1.F,0.F,0.F}, pose->hand.angles);
        }
        if (tick == scimitarWindupTicks + 1) {
            const auto travel = normalized(edge-beforeImpact);
            require(dot(travel,cuttingDirection) > .99F,
                    "scimitar must lead with its edge through contact");
            require(travel.y < -.82F && std::abs(travel.z) < .15F,
                    "overhand slash travels mostly downward at contact");
        }
        previous = edge;
        if (tick > scimitarWindupTicks + 2)
            require(edge.x * edge.x + edge.y * edge.y > .12F * .12F, "slash returns through the reticle");
        if (tick == scimitarCycleTicks)
            require(length(edge-idle) < .0001F, "slash cannot loop smoothly");
        if (!recordSlash || tick % 2 || tick == scimitarCycleTicks) continue;
        batch.vertices.clear();
        birch::app::draw_held_dangerous_item(batch, scratch, 1536.F, 1152.F, 78.F, *pose);
        renderer.draw(camera, scene, ui, {}, {}, batch.vertices);
        renderer.capture(output/("slash-"+std::to_string(tick/2)+".bmp"));
    }
}

#endif

void spotlight_contract(const std::filesystem::path &shaders, const std::filesystem::path &output) {
    require(SDL_SetHintWithPriority(SDL_HINT_VIDEO_DRIVER, "offscreen", SDL_HINT_OVERRIDE),
            "could not select the offscreen test driver");
    Renderer renderer("Birch spotlight regression", shaders, 256, 192, true);
    reflective_water_contract(renderer, output);
    DrawList scene;
    quad(scene, {}, 6.F, 8.F, {.60F, .62F, .66F, 1.F}, false);
    CameraView camera{{0,0,0}, {0,0,1}, 90.F};
    camera.lighting = LightingVolume{{{-9.F,-9.F,1.F},{9.F,9.F,9.F}}, .07F, {}};
    const auto sample = [&](const char *name) {
        renderer.draw(camera, scene, {});
        const auto frame = capture(renderer, output / name);
        return std::array{pixel(frame.get(), renderer.width()/2, renderer.height()/2),
                          pixel(frame.get(), renderer.width()/2 + renderer.height()/5, renderer.height()/2)};
    };
    const auto off = sample("spot-off.bmp");
    camera.spotlight = SpotLight{{{0.F,0.F,0.F}, 15.F, {1.50F,1.43F,1.25F}},
                                 {0.F,0.F,1.F}, .947F, .982F};
    const auto centered = sample("spot-centered.bmp");
    require(centered[0][0] > off[0][0] + 35, "spotlight brightens the selected surface");
    require(centered[1] == off[1], "spotlight does not change a surface outside the cone");
    camera.spotlight->direction = { .37139067F,0.F,.92847669F};
    const auto aimed = sample("spot-aimed.bmp");
    require(aimed[1][0] > off[1][0] + 35 && aimed[0] == off[0], "aim moves light to the new surface");
    camera.spotlight.reset();
    require(sample("spot-off-again.bmp") == off, "turning off the spotlight restores ambient exactly");
    camera.lighting.reset(); // The moving point must not require a world-specific volume.
    const auto plain = sample("moving-point-off.bmp");
    camera.movingLight = PointLight{{0.F, 0.F, 5.F}, 2.1F, {1.7F, .11F, .1F}};
    const auto firstPoint = sample("moving-point-center.bmp");
    require(firstPoint[0][0] > plain[0][0] + 30 && firstPoint[1] == plain[1],
            "moving point illuminates nearby terrain without changing the rest of the frame");
    camera.movingLight->position.x = 2.4F;
    const auto secondPoint = sample("moving-point-right.bmp");
    require(secondPoint[0] == plain[0] && secondPoint[1][0] > plain[1][0] + 30,
            "point light can move independently of any spotlight or volume");
    camera.movingLight.reset();
    require(sample("moving-point-expired.bmp") == plain, "expiring the point removes its light");

    // The real game bolt must be bright without its point light, show a halo
    // outside the voxel body, and never shine through a foreground wall.
    camera.lighting = LightingVolume{{{-9.F,-9.F,1.F},{9.F,9.F,9.F}},.025F,{}};
    const auto renderBolt = [&](const DrawList &terrain, bool bolt, const char *name) {
        auto dynamic = terrain;
        DrawList halo;
        if (bolt)
            birch::app::draw_world_projectile(dynamic,halo,{0.F,0.F,3.F},
                                              {.74F,.42F,1.F,1.F},{});
        renderer.draw(camera,dynamic,{}, {}, {}, {}, halo.vertices);
        const auto frame = capture(renderer, output/name);
        return std::array{pixel(frame.get(),renderer.width()/2,renderer.height()/2),
                          pixel(frame.get(),renderer.width()/2+6,renderer.height()/2)};
    };
    const auto renderLaunch = [&](Vec3 position, const char *name) {
        auto dynamic = scene;
        DrawList halo;
        birch::app::ProjectileVisualFrame frame{camera.eye};
        constexpr Vec3 fullColor{1.55F,.48F,2.6F};
        frame.draw(dynamic, halo,
                   {{}, position, {.74F,.42F,1.F,1.F}, {0.F,0.F,27.5F}, 0U,
                    PointLight{position,4.1F,fullColor}}, false);
        if (position.z <= .30F) {
            require(dynamic.vertices.size() == scene.vertices.size() && halo.vertices.empty() && !frame.light,
                    "eye and first-step snapshots send no bolt geometry, halo or light");
        } else {
            require(dynamic.vertices.size() > scene.vertices.size() && !halo.vertices.empty() && frame.light,
                    "the bolt and all luminous layers enter the same frame");
            require(frame.light->position == position, "the point light follows the submitted bolt");
            require(position.z < 1.F ? frame.light->color.z < fullColor.z * .5F
                                    : frame.light->color == fullColor,
                    "the point light ramps safely, then reaches its authored strength");
        }
        auto view = camera;
        view.movingLight = frame.light;
        renderer.draw(view,dynamic,{}, {}, {}, {}, halo.vertices);
        auto image = capture(renderer,output/name);
        return pixel(image.get(),renderer.width()/2,renderer.height()/2);
    };
    const auto dark = renderBolt(scene,false,"bolt-dark-background.bmp");
    require(renderLaunch({}, "bolt-on-cast-tick.bmp") == dark[0] &&
            renderLaunch({0.F,0.F,27.5F/120.F}, "bolt-first-motion-tick.bmp") == dark[0],
            "the two eye-near snapshots render like the scene without a bolt");
    (void)renderLaunch({0.F,0.F,2.F*27.5F/120.F}, "bolt-first-visible-tick.bmp");
    (void)renderLaunch({0.F,0.F,1.1F}, "bolt-full-glow.bmp");
    const auto lit = renderBolt(scene,true,"bolt-emissive-no-light.bmp");
    require(lit[0][2] > 230 && lit[0][2] > dark[0][2]+100,"the bolt emits independently of world lighting");
    require(lit[1][2] > dark[1][2]+12 && lit[1][2] < lit[0][2],"the colored halo feathers beyond the core");
    quad(scene,{},2.F,.8F,{.45F,.49F,.54F,1.F},false);
    require(renderBolt(scene,false,"bolt-wall-base.bmp") == renderBolt(scene,true,"bolt-occluded.bmp"),
            "opaque terrain occludes both the emissive core and the halo");

    // At flight distance the solid voxel covers less than one pixel. Keep a
    // legible source and a coloured rim even without a light or bloom pass.
    {
        CameraView night{{}, {0, 0, 1}, 72.F, 550.F, .18F};
        night.atmosphere = sample_atmosphere(22.F, 1.F);
        constexpr Vec3 target{0, 0, 400};
        const float radius = glow_radius(night, target, 2.F, .021F, .05F);
        DrawList body, halo;
        draw_world_glow(body, halo, target, {1, .28F, .07F}, night.eye, {.44F, radius, 1.8F});
        renderer.draw(night, body, {}, halo.vertices);
        const auto frame = capture(renderer, output / "distant-glow.bmp");
        const int x = renderer.width() / 2, y = renderer.height() / 2;
        const auto tip = pixel(frame.get(), x, y), rim = pixel(frame.get(), x + 2, y);
        // The translucent rim blends with the blue sky. Measure the light it
        // adds relative to the sky just outside the four-pixel radius.
        const auto sky = pixel(frame.get(), x + 6, y);
        require(tip[0] > 170 && rim[0] > sky[0] + 35 && rim[0] > rim[2] && rim[0] < tip[0],
                "distant glow lost its hot centre or coloured halo");
        require(glow_radius(night, -target, 2.F, .021F, .05F) == 0.F &&
                    glow_radius(night, target * 2.F, 2.F, .021F, .05F) == 0.F,
                "out-of-view glow acquired a minimum radius");
    }

    // Exercise the actual game model and foreground renderer during the draw.
    DrawList bowRest,bowDrawn,scratch;
    using birch_demo::DangerousItem;
    using birch_demo::dangerous_item_detail::hand_frame;
    birch::app::draw_held_dangerous_item(bowRest,scratch,256.F,192.F,90.F,
        {DangerousItem::bow,{},hand_frame(DangerousItem::bow,1.F)});
    birch::app::draw_held_dangerous_item(bowDrawn,scratch,256.F,192.F,90.F,
        {DangerousItem::bow,{},hand_frame(DangerousItem::bow,.45F),0.F,1.F,true});
    require(!bowRest.vertices.empty() && bowDrawn.vertices.size() > bowRest.vertices.size(),
            "the drawn bow adds the visible nocked arrow");
    renderer.draw(camera,scene,{}, {}, {}, bowDrawn.vertices);
    (void)capture(renderer,output/"bow-drawn.bmp");
    DrawList charged;
    const Color cyan{.18F,.86F,1.F,1.F};
    birch::app::draw_held_dangerous_item(charged,scratch,256.F,192.F,90.F,
        {DangerousItem::bow,{},hand_frame(DangerousItem::bow,.45F),0.F,1.F,true},0.F,false,cyan);
    require(charged.vertices.size()>bowDrawn.vertices.size(),"charged arrow includes a halo");
    renderer.draw(camera,scene,{}, {}, {}, charged.vertices);
    (void)capture(renderer,output/"bow-charged.bmp");

    const auto renderWeapon = [&](const HeldItemClock &clock, const char *name) {
        const auto pose = held_item_pose(clock);
        require(pose && pose->silhouette == clock.silhouette, "the fixed-clock pose retains the equipped model");
        DrawList model;
        birch::app::draw_held_dangerous_item(model,scratch,256.F,192.F,90.F,*pose);
        require(!model.vertices.empty() && std::ranges::all_of(model.vertices,
            [](const auto &v){return finite(v.position);}), "the entire held model projects cleanly");
        renderer.draw(camera,scene,{}, {}, {}, model.vertices);
        (void)capture(renderer,output/name);
        return model.vertices.size();
    };
    HeldItemClock equipped{};
    equipped.kind = DangerousItem::bow;
    equipped.inHand = equipped.owned = true;
    equipped.silhouette = HeldSilhouette::longbow;
    const auto resting = renderWeapon(equipped,"longbow.bmp");
    constexpr unsigned longDraw = 72; // Exercise an extended draw independently of item balance.
    equipped.cast = HeldItemClock::Cast{longDraw,longDraw};
    const auto drawn = renderWeapon(equipped,"longbow-drawn.bmp");
    require(resting > bowRest.vertices.size() && drawn > resting && drawn > bowDrawn.vertices.size(),
            "articulated limbs render at rest and at full draw with the nocked arrow");
    equipped.kind = DangerousItem::sword;
    equipped.silhouette = HeldSilhouette::scimitar;
    constexpr auto slashTick = dangerous_item_detail::scimitarWindupTicks;
    equipped.cast = HeldItemClock::Cast{slashTick-4,slashTick};
    (void)renderWeapon(equipped,"scimitar-draw.bmp");
    const auto raised = held_item_pose(equipped);
    require(raised->hand.position.y > .10F, "overhand draw lifts the grip above eye level");
    const auto right = raised->transform(dangerous_item_detail::swordContactLocal);
    equipped.cast = HeldItemClock::Cast{slashTick,slashTick};
    (void)renderWeapon(equipped,"scimitar-contact.bmp");
    const auto contact = held_item_pose(equipped)->transform(dangerous_item_detail::swordContactLocal);
    equipped.cast.reset();
    equipped.lastUse = HeldItemClock::Use{DangerousItem::sword,4,false,true};
    (void)renderWeapon(equipped,"scimitar-through.bmp");
    const auto left = held_item_pose(equipped)->transform(dangerous_item_detail::swordContactLocal);
    require(right.x > .25F && left.x < -.25F && std::abs(contact.x)+std::abs(contact.y) < .0001F,
            "the scimitar sweeps through the reticle on its contact tick");
    require(right.y > .25F && left.y < -.35F, "the scimitar cuts diagonally from a high draw to a low finish");
    equipped.lastUse.reset();
    equipped.silhouette = HeldSilhouette::standard;
    const auto baseBlade = renderWeapon(equipped,"sword.bmp");
    equipped.silhouette = HeldSilhouette::scimitar;
    require(renderWeapon(equipped,"scimitar.bmp") > baseBlade, "the scimitar uses its own swept blade and hooked guard");

    DrawList arrow;
    const Vec3 tip{0.F,0.F,3.F};
    const auto flight = normalized(Vec3{.3F,-.4F,1.F});
    birch::app::draw_world_arrow(arrow,tip,flight,{.85F,.73F,.54F,1.F});
    require(!arrow.vertices.empty(),"arrow has visible flight geometry");
    require(std::ranges::all_of(arrow.vertices,[&](const auto &v) {
        const auto behind = dot(v.position-tip,flight);
        return behind <= .0001F && behind > -.50F && v.normal != kEmissiveWorldNormal;
    }),"arrow trails its collision point along flight direction and is not emissive");
    DrawList luminous, corona;
    birch::app::ProjectileVisualFrame frame{{}};
    frame.draw(luminous,corona,{{},tip,cyan,flight*38.F,1U,PointLight{tip,4.F,{.3F,1.F,2.F}}},true);
    require(frame.light && !corona.vertices.empty() && luminous.vertices.size()>arrow.vertices.size() &&
            std::ranges::all_of(luminous.vertices,[](const auto &v){return v.normal==kEmissiveWorldNormal;}),
            "a lit arrow has an emissive shaft, corona and local light");
}
} // namespace

int main(int argc, char **argv) {
    const bool terrainOnly = argc == 4 && std::string_view(argv[3]) == "--terrain-replacement";
    const bool antialiasOnly = argc == 4 && std::string_view(argv[3]) == "--antialiasing";
    const bool lightingOnly = argc == 4 && std::string_view(argv[3]) == "--lighting";
    const bool textureOnly = argc == 4 && std::string_view(argv[3]) == "--voxel-textures";
    const bool vistaOnly = argc == 4 && std::string_view(argv[3]) == "--vista";
    const bool itemsOnly = argc == 4 && std::string_view(argv[3]) == "--held-items";
    const bool graphicsOnly = argc == 4 && std::string_view(argv[3]) == "--graphics";
    if (argc != 3 && !terrainOnly && !antialiasOnly && !lightingOnly && !textureOnly &&
        !vistaOnly && !itemsOnly && !graphicsOnly) {
        std::cerr << "Usage: render_tests SHADER_DIRECTORY CAPTURE_DIRECTORY "
                     "[--terrain-replacement|--antialiasing|--lighting|--voxel-textures|--vista|--"
                     "held-items|--graphics]\n";
        return 2;
    }
    try {
        const auto output = path_from_utf8(argv[2]);
        std::filesystem::create_directories(output);
        const auto shaders = path_from_utf8(argv[1]);
        if (graphicsOnly) {
#ifdef SDL_PLATFORM_WINDOWS
            require(SDL_SetHintWithPriority(SDL_HINT_VIDEO_DRIVER, "offscreen", SDL_HINT_OVERRIDE),
                    "offscreen graphics contract");
#endif
            graphics_contract(shaders, output);
            volume_light_boundary_contract(shaders, output);
#ifndef SDL_PLATFORM_MACOS
            graphics_resource_failure_contract(shaders, output);
#endif
            return 0;
        }
        if (itemsOnly) {
#ifdef BIRCH_CAVERN_RENDER
            held_item_contract(shaders, output, true);
            return 0;
#else
            throw std::runtime_error("Use the dc or active scope for --held-items");
#endif
        }
        if (vistaOnly) {
            require(SDL_SetHintWithPriority(SDL_HINT_VIDEO_DRIVER,"offscreen",SDL_HINT_OVERRIDE),
                    "could not select offscreen Mountain Vista renderer");
            Renderer renderer("Birch Mountain Vista regression",shaders,960,600,true);
            vista_deck_contract(renderer,output);
            std::cout << "PASS: Mountain Vista spawn, trails, and ravine renders\n";
            return 0;
        }
        if (textureOnly) {
            voxel_texture_contract(shaders, output);
            return 0;
        }
        if (lightingOnly) {
            spotlight_contract(shaders, output);
            std::cout << "PASS: spotlight orientation, cone boundary and off-state restoration\n";
            return 0;
        }
        if (antialiasOnly) {
            antialias_contract(shaders, output);
            return 0;
        }
        if (terrainOnly) {
            // Exercise the real graphics backend without opening a native window.
            require(SDL_SetHintWithPriority(SDL_HINT_VIDEO_DRIVER, "offscreen", SDL_HINT_OVERRIDE),
                    "could not select the offscreen test driver");
            Renderer renderer("Birch terrain replacement regression", shaders, 256, 192, true);
            birch::test::terrain_visual_stage_contract(renderer, output);
            std::cout << "PASS: terrain replacement draw and resource adoption ("
                      << renderer.driver() << ")\n";
            return 0;
        }
        {
            Renderer renderer("Birch renderer regression", shaders, 256, 192, true);
#if defined(SDL_PLATFORM_MACOS)
            require(std::string(renderer.driver()) == "metal", "native macOS driver is Metal");
#else
            require(std::string(renderer.driver()) == "vulkan", "Windows/Linux driver is Vulkan");
#endif
            ui_contract(renderer, output);
            font_contract(renderer, output);
            status_hud_contract(renderer, output);
            cat_eye_contract(renderer, output);
            cove_surface_contract(renderer, output);
            perch_contract(renderer, output);
            world_contract(renderer, output, false);
            world_contract(renderer, output, true);
            facade_depth_contract(renderer, output);
            translucent_terrain_contract(renderer, output);
            birch::test::terrain_visual_stage_contract(renderer, output);
            reflective_water_contract(renderer, output);
            distant_seam_contract(renderer, output);
            std::cout << "PASS: renderer " << renderer.driver()
                      << " samples=" << renderer.antialias_samples()
                      << ", shader attributes, uniform layout, orientation, lighting, depth, winding, "
                         "HUD, alpha blending, terrain replacement and distant patch seams\n";
        }
        Renderer atmosphereRenderer("Birch weather regression", shaders, 768, 480, true);
        message_contract(atmosphereRenderer, output);
        atmosphere_contract(atmosphereRenderer, output);
        return 0;
    } catch (const std::exception &error) {
        std::cerr << "FAIL: renderer " << error.what() << '\n';
        return 1;
    }
}
