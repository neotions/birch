# BitTitan visual identity — standalone deep-research brief

**Recipient:** A graphics/rendering research agent without access to Birch's repository, build, captures, or previous conversations. Everything required to begin the analysis is in this document. The code excerpts in the appendix are from the actual C++/GLSL code at commit `4f6dae58ddc27bd24abad61db61952c8e28ddea6` (December 25, 2026, PR #48). File names are provenance and pointers for the eventual implementing agent, not required reading. This is a research task, not authority to implement or change the game.

## 1. Goal and artistic direction

Birch is a native C++20 voxel game engine. BitTitan is a separate game built on it, a stylized voxel sci-fi FPS with infantry, mechs, aircraft, urban maps and simulated multiplayer combat. Dangerous Cavern is a separate first-person fantasy RPG built with the same engine. Its glowing magic wand, luminous projectile cores, and light spilling into dark caves are a visual reference for what the owner loves about Birch.

John wants BitTitan to feel more dramatic and engaging **without changing its voxel style**. In particular:

- Streaks of luminous colored tracer geometry across a night sky, like the visual atmosphere of a night-time Arma match. This is an aesthetic reference only.
- Explosions should be bright, multilayered and luminous; hot centers, colored edges, voxel debris and a brief pool of light reflected by nearby surfaces.
- First-person glow should feel physically connected to the held model. The visible hands, barrel and armor ought to respond to nearby illumination, not just a projected glow disc or overlay.
- Emissive vents, cells and thrusters should feel like actual parts of the voxel machines, not isolated effects. Lighting should help reveal shapes and depth.
- Preserve crisp block silhouettes, map identities, team accents, HUD legibility, tactical visibility and daytime readability. Drama does not mean a dark filter over everything, perpetual glare or bloom across the whole sky. No rounded geometry, new art style, wholesale material rewrite or real-world weapon simulation.

The requested work is **a rigorous visual and rendering architecture research report** that an implementing agent can use later. Make the minimum justified recommendation after researching alternatives. You must not claim to have inspected the whole source, rendered the game, measured a GPU, reproduced problems or verified playability from this brief.

## 2. Architecture and constraints (self-contained)

- **Technology:** native C++20, SDL3 GPU, Vulkan/SPIR-V on Windows (primary target), separate Metal/MSL shader path on macOS. No need to introduce a new engine or rendering API. The renderer has built-in voxel terrain streaming, packed terrain vertices, dynamic draw lists, reverse-Z camera depth, a depth-only pass for screen-space effects, directional sun shadows, atmosphere/weather, point lights, a spot light, particles, water, optional color grading and glow.
- The game creates authored maps, presentation geometry, camera and light candidates. Birch consumes them via a public renderer API. Geometry is mostly flat-faced voxels, with separate opaque, alpha/translucent and projected foreground batches. GPU world shading is forward, not deferred. World/player simulation stays authoritative on the fixed tick; client visual effects can interpolate independently. This research is strictly presentation.
- **Engine owns capabilities and invariants; game owns meaning.** Birch may implement generic reusable light selection/representation, shading, emission, HDR/color mapping, particle and compositing features. BitTitan owns its colors, profiles, effect recipes, maps and presentation times. No game-specific rules in the engine. Keep Dangerous Cavern and other demos working unchanged with new features disabled. Preserve the existing Fabric entry point.
- Prefer bounded resources and simple native implementations; use data-driven effect parameters rather than separate code paths for every cosmetic variation. Avoid per-entity or particle GPU lights, excessive overdraw, surprise dependencies, broad refactors, expensive changes without measured justification.
- Windows x64, roughly 8 GB of VRAM is relevant; previous measurements were on an RX 5700 XT. Do not assume this is all target hardware. Keep fallback paths and shader ABI/format/AA coherent across both shader backends. Opt-in experiments are preferred; existing visual defaults shouldn't silently change.
- Production changes, source checkout, compilation, playtests, commits, publishing and deployment are outside this research request. The implementer will have access to the repo. You may use public primary graphics research sources or synthetic arithmetic/examples that you clearly label as such.

### Frame path

```mermaid
flowchart TD
    A[Game state and camera] --> B[Candidate local lights and draw lists]
    B --> C[Renderer packs frame uniforms and uploads vertices]
    C --> D[Optional camera effect depth and directional sun shadow passes]
    D --> E[Sky clouds opaque terrain and actors]
    E --> F[World emissive geometry water and alpha effects]
    F --> G[Projected first-person foreground with separate depth range]
    G --> H[Scene color resolved from MSAA to RGBA8]
    H --> I[Optional contact AO then bloom and other post effects]
    I --> J[Sharp HUD and presentation]
    B --> K[One selected moving point light plus up to eight fixture lights]
    K --> E
    K --> F
```

The scene's reverse-Z render depth and forward-Z effects depth are distinct. The projected foreground has its own depth range so objects can self-occlude and don't disappear behind world geometry; the effect depth pass protects opaque foreground from AO/blur/outlines. Final HUD is not part of the lit world. Directional sun shadow maps were 1024 square, and Ultra can request 2048 square over the same 64 m projection. Contact AO estimates short-range geometry around receivers from 16 samples, fades at 30–55 m, then composites darkening before bloom. None of this handles local light visibility by itself.

## 3. Current visual stack — what it is and why it matters

### 3.1 One coherent glow is actually four different components

Birch's `draw_world_glow` helper (appendix) creates a bright emissive opaque voxel core plus an eight-sided feathered translucent halo in world depth. Its radius can be bounded in apparent view-height units at distance; the underlying geometry is not inflated by perspective. Its world glow works even when bloom is disabled. It uses a special emissive-normal marker; the scene shader renders these triangles using their color and fog, bypassing ordinary surface illumination but still depth-testing.

Separately, a `PointLight` is defined by world position, support radius, and linear RGB irradiance. Its local diffuse contribution lights receiving surfaces, not the empty sky. Bloom is a third independent screen-space highlight filter after resolve. Finally, authored color/contrast controls determine whether any of these read well. So a good effect may require an emissive core, a halo/trail, light on surrounding geometry, and restrained bloom together, not a global bloom slider.

Dangerous Cavern uses the common glow helper on wand visuals, and its projectile frame chooses a nearby light. A lit arrow also adds fading glow segments along its visible shaft. The near-camera effect ramps over distance to avoid an ugly near-plane intersection without moving the underlying simulated object. Its impact visual can make the burst emissive while separately selecting a light. The world has a dark cave ambience and area lights. What is known: the owner prefers its appearance; the exact perceptual cause has not been measured.

### 3.2 Local light bottleneck

Renderer `CameraView` exposes **one optional moving light**, **one optional spotlight**, and **one optional LightingVolume containing eight PointLight slots**. The slot distinction matters. The moving light is not the only point light in Birch.

BitTitan's `illumination` function resets the moving slot every frame and chooses the strongest candidate among local flash/charge, aircraft exhaust, fields, death flashes and impacts. Candidate scores are approximately an artist-authored intensity scaled by radius squared over distance squared plus a stabilizing constant. The highest scoring one writes the position and color. For simultaneous effects, every effect may still draw its own emissive geometry and halo, but only one receives this dynamic irradiance slot. Rapid changes in the selected candidate may cause sudden changes in light spill. There is no evidence yet that this alone is the dominant visual issue.

Separately, `harbor_lights` ranks nearby fixtures by radius squared divided by distance squared plus 3. A better candidate replaces the weakest in an eight-slot array. Large districts may contain thousands of lit windows but only selected nearby fixtures actually light world surfaces. Visible emissive panes still draw outside the light budget. The engine packs only valid lights into contiguous uniform arrays. A `worldSpace` bit means a fixture light can contribute outside the volume; this is separate from its RGB intensity.

The world shader evaluates direct/ambient sun, lamps, the one moving light and the spotlight. Local diffuse falloff uses finite radius with a squared distance falloff and surface-normal response. Under some haze conditions it also includes a small approximate halo/scatter term. The surface-light formula has no local shadow visibility query. Audit real wall leakage rather than assuming all lights cast shadows. The water shading path also evaluates local and moving lights, so a lighting representation change must not accidentally leave water on the old path.

### 3.3 SDR bloom and actual color pipeline

The main scene and bloom scratch texture use `SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM`. This is an SDR/display-space attachment path. Scene shader lighting uses `displayColor(linearColor) = sqrt(max(0,linearColor))` for relevant terms, and combines some light contributions in an approximately squared display-color space. Some grading paths explicitly clamp RGB. Do not assume it is a clean scene-linear HDR/PBR pipeline.

Bloom extraction gates each sampled scene texel by a luminance-like weighted RGB value (0.2126, 0.7152, 0.0722) through `smoothstep(0.69, 0.89, brightness)`, then downsamples/filters. Extraction occurs before averaging four texels so an isolated bright pixel can seed the filter. Bloom is blended into the original color rather than lighting any geometry. The existing filter clamps its result to the display range. Above-range emission cannot retain distinct HDR intensity in RGBA8. Saturated emissive red/orange or blue may not seed the bloom even when visibly vivid. Sky or pale surfaces may also pass the threshold.

Example arithmetic, **not measured game output**: stored RGB (1.00, .35, .05) gives .4665, below the cutoff; (1.00, .90, .70) gives .9068, above the upper cutoff. A visually strong colored core can thus appear bright locally but barely bloom. Fog, subpixel coverage and MSAA resolve can change actual sampled values.

### 3.4 Held model and foreground

The first-person model path uses projected geometry with its own depth range and pre-authored vertex colors. In the scene fragment shader a negative distance selects an unlit presentation mode: after testing cloud, font and sky special cases, it returns vertex color directly. `draw_projected_glow` shares the world halo profile but converts normals to the foreground convention. BitTitan's `barrel_flare` adds projected glow and asymmetrical colored triangles. The world light separately comes from the moving-light selection.

This is why increasing the world light count alone may not change the hands or held model. Research how to apply a coherent light response to the projected foreground while retaining its depth, overlays and optical behavior, without replacing the entire held model system.

### 3.5 Existing Ultra (Experimental)

Already shipped in PR #48, available via Settings → Graphics → Lighting. Existing capabilities include sun shadows, bloom, saturation/warmth, view-dependent atmosphere, contact AO and higher shadow resolution.

Harbor's base weather/day profile has bloom .10 at full daylight and .52 at full night. Ultra's ambient multiplier interpolates from .93 at night to .60 at full day; the key gain from 1.0 to 1.26. It requests high-res shadows, raises/tunes shadow strength, selects contact AO 0/.45/.90, and changes bloom to clamp(base * .72, .08, .22). Ultra is intentionally restrained, especially in the night bloom case. The setting is genuine, not a placeholder. Tactical camera/alternate vision and graphics-lab overrides preserve their prior profile. Existing offscreen measurements didn't establish that the owner likes the look.

## 4. Research questions to answer

### A. Distinguish the real bottleneck before selecting a technique

Compare the existing approach with changed presentation/profile knobs. Is the look limited by source geometry, insufficient contrast, bloom extraction, the single moving slot, the foreground path, particle motion, or several of these? Identify a visual symptom that would distinguish each. Don't infer a problem purely because a more modern technique exists.

Use the existing Colossus game effect as a positive control: its draw code already includes light-colored geometry, colored emissive streak and world glow. Rather than proposing the same thing anew, ask the eventual implementer to capture the actual pre-bloom resolved core texel and nearby wall patch at one locked dusk camera, then compare final composite. Repeat for overlapping effects. If the core fails the bloom gate, investigate its color/fill/fog/resolve first. If the core blooms but the wall is unchanged, diagnose light selection/receiver shading. If two independently successful effects lose light when combined, investigate slot contention. For effects not using the full glow recipe, compare their actual in-motion appearance.

### B. Compare light architectures

- Current forward shader using the eight existing fixture slots plus one dynamic slot, but better selection/authoring and temporal stability; can a shared budget be used without displacing important fixtures?
- Bounded small additional dynamic array (for example 4 or 8 as experimental values, not mandates), deterministic ranked/capped list with stable identities or fading. Characterize light radius, overlap, scene density, fragment evaluations, CPU selection and shader uniform cost.
- Tiled/clustered forward or other scalable light culling, only if a measured or modeled workload makes the simpler path insufficient. Include implementation complexity, compute and bandwidth, resize, AA, transparent geometry, hardware support, and shader parity. Compare estimated memory and per-frame costs, not just theoretical asymptotics.
- Determine how/where to cap illumination and prevent popping/leakage. Consider local-light shadows only after testing whether wall leakage materially undermines a scene. No per-particle individual lights.

### C. Compare bloom/exposure approaches

1. Tune existing SDR map/grade and emission/halo authorship. Consider gentle color-preserving extraction or a more selective threshold; avoid letting sunny sky and pale walls become indiscriminately luminous.
2. Dedicated emission mask or other source-selective bloom mechanism. Preserve depth/foreground compositing, MSAA resolve behavior and overlapping translucent layers. Quantify extra attachments and bandwidth; don't silently reinterpret scene alpha.
3. Scene-linear floating-point HDR render target, HDR bloom and well-defined tone/display mapping as a bigger optional architecture change; investigate actual SDL3 GPU support, format usage, resolve, render pipelines, blending, color conversions, capture and UI compositing. Separate a float target from HDR monitor output (the latter is not required). Compare perceptual and numerical benefits to the simplest approach. State why HDR might *not* be warranted.

### D. Consistent voxel VFX art language

Propose an original set of visually distinct effect recipes (core geometry, emissive material, world glow, brief trails, sparse particles, local spill, timed fade). Avoid copy-pasting other game's art or using physics/damage changes to manufacture a better look. Investigate how night sky tracers stay visible at distance without growing into enormous screen-space dots; consider projected footprint, subpixel temporal sampling, fog and MSAA. Motion should feel coherent across frame rates and multiplayer presentation.

Analyze day, blue hour, night and interior variations for each map palette. Preserve silhouettes, team readability, UI and fog depth cues. Consider warm/cool contrast, carefully selected emissive machinery, pools of fixture illumination, contact shadow, subtle weather/haze. No obligatory global darkness or universally exaggerated bloom. Compare the first-person model shader options with existing vertex authoring separately. Require a final composited flash-safety review of dense and repeated effects (see Xbox Accessibility Guideline 118); scope effects locally, avoid repeated broad flashes, and do not claim compliance based on still images.

## 5. Evidence, measurements and implementation experiment plan

You do not have the game or hardware: give a **proposed** experiment protocol and clear expected results. Do not claim it ran. If you use synthetic experiments, label all assumptions and don't report them as Birch benchmark results.

Historical PR #48 data (fixed scene, offscreen Windows RX 5700 XT, 1080p 4x MSAA):
| Map | Standard | Ultra | Delta |
|--|--:|--:|--:|
| Downtown | 1.905 ms | 2.955 ms | 1.050 ms |
| Heavenfall | 1.673 ms | 2.542 ms | .869 ms |

Source: existing agent's GPU 3D engine counter sampling, 240 frames plus one readback per batch. These are not live multiplayer FPS or worst frame data, and no new benchmark has been conducted for this handoff. The existing `--lighting-views` capture fixture sets full daylight with fixed view, and it omits foreground/HUD. It renders Standard/Ultra pairs, records active shadows/depth/filters/cached bytes and checks requested effects. It is not a test of dense lights, darkness, tracers, or held models. Extending the existing fixture rather than creating a separate fake demo is the appropriate next step.

Future experiments for the implementer:
- Repeatable fixed camera/state/clock at day, dusk and night, on two maps. Use existing effect geometry, unchanged settings, no new gameplay rules. Capture single and overlapping emitters, saturated and near-white cores, dark and bright receivers, open sky, outdoor/indoor seam, water, and close projected model. Record pre- and post-bloom colors/visibility and compare fixed sequences as well as stills.
- Record current light selection/candidate counts and frame-to-frame changes. Compare receiver luminance for each light alone and together, visible cores, halo footprint, occlusion, and motion continuity. Add a night sequence with repeated close and distant effects for flash-safety assessment.
- Measure CPU draw-list construction, submission, actual GPU duration, p50/p95/p99 and worst frame, draw/vertex counts, selection counts, target allocation and VRAM, at 1080p and a higher setting, with multiple AA modes and fallbacks. Proposed extra GPU budget 2–3 ms at 1080p is a starting target, not measured or guaranteed. Separate fixed scene timing from live gameplay and multiplayer. Test other demos with experimental features disabled.
- Test resource/format selection, shader parity (GLSL/SPIR-V and Metal), unsupported-format fallback, resize, shadow/AA/alpha interactions, and no altered gameplay authority. Do focused checks at every increment, then representative complete playtest only for final approval. The existing target pipeline and antialiasing tests should remain intact.

## 6. Deliverable from the research agent

Perform three distinct passes: establish baseline/alternatives from supplied evidence and primary research; challenge leading choice with costs and counterexamples; revise recommendation and define falsification criteria. Search primary graphics resources as appropriate: SDL3 GPU format support and resource docs, Vulkan/Metal specifications, original Forward+/clustered shading papers, original vendor/publications on real-time glow, HDR display mapping and related filtering. Relevant starting links:
- https://wiki.libsdl.org/SDL3/SDL_GPUTextureSupportsFormat
- https://wiki.libsdl.org/SDL3/SDL_GPUTextureSupportsSampleCount
- https://developer.nvidia.com/gpugems/gpugems/part-iv-image-processing/chapter-21-real-time-glow
- https://learn.microsoft.com/en-us/gaming/accessibility/xbox-accessibility-guidelines/118

Report the actual sources used and what each supports. Independent review should challenge both architecture and perceptual conclusions, not merely confirm the chosen hypothesis.

Return a stand-alone Markdown technical report with:
1. Executive recommendation and why (or why insufficient data).
2. Current-pipeline explanation showing all four effects and foreground branch.
3. Ranked suspected issues: supplied evidence, likely player-visible symptom, confidence, unknowns, discriminating test, engine versus game ownership.
4. Options matrix for existing-only tuning, small light budget, scalable lighting, source-selective SDR bloom, HDR, and foreground/recipe options. Compare complexity, compatibility, expected benefits and quantitative estimates with assumptions explicitly documented.
5. A staged visual experiment plan with captures and performance gates; minimum first change, alternatives and rollback. Specify additional code/context the implementing agent will need. Include flash-safety review.
6. Proposed ownership/API contracts for approved future changes and guardrails. No code patch necessary; no assumptions of repo access or claims of production changes.
7. A decisive recommendation for John, with criteria that would overturn it. If something should be deferred, say so.

**Initial hypothesis, not a foregone conclusion:** existing contrast and light selection plus consistent world-anchored glow may offer the most dramatic improvement without changing the voxel aesthetic. Investigate HDR/foreground lighting because the current architecture gives credible reasons to do so; prove the benefit before proposing a rewrite.

## Appendix — selected actual source excerpts

The passages below are embedded specifically for a researcher who cannot read the repository. They are excerpts from the pinned commit, not a compilable standalone program, and omit unrelated game and implementation details. Treat any facts outside the excerpts as the source-audit observations above. Do not infer missing implementation from the omissions.


### Light definitions and fixture volume
Source: `engine/include/birch/lighting.hpp` (lines 1-45).

```cpp
#pragma once

#include "birch/math.hpp"
#include <array>

namespace birch {

struct PointLight {
    Vec3 position{};
    float radius{}; // Zero disables the slot.
    Vec3 color{}; // Linear RGB irradiance scale.
    bool worldSpace{}; // LightingVolume entries may reach past the volume's bounds.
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
    // Radius-zero entries have no cost in the fragment light loop. Surface,
    // spell and held lights are independent of this local fixture budget.
    std::array<PointLight, 8> lights{};
    Vec3 hazeColor{};    // Display-space tint for fragments inside the volume.
    float hazeDensity{}; // Inverse metres. Zero retains the world's normal fog.

    // Optional static overhang. Sixteen evenly spaced cross-sections along Z
    // give the leading edge X and upper surface Y in metres. Direct daylight
    // and skylight fall away beneath the roof. Local light is independent.
```

### Camera capability — moving/fixture/spot slots
Source: `engine/include/birch/render.hpp` (lines 24-40).

```cpp
    Vec3 forward, right, up;
};
struct CameraView {
    Vec3 eye, target;
    float fov_deg = 78;
    float far_distance = 450;
    float haze_scale = 1;
    Atmosphere atmosphere{};
    std::optional<LightingVolume> lighting{};
    std::optional<SpotLight> spotlight{};
    std::optional<PointLight> movingLight{};
    bool waterMotion{};
    float surfaceSeconds{}; // World presentation time, independent of sun angle.
    GraphicsProfile graphics{};
    // Optional triangle ranges in this draw's scene.vertices. Published opaque
    // terrain already casts; games supply dynamic casters with this view.
    std::span<const ShadowCasterRange> shadowCasters{};
```

### World and projected halo primitive
Source: `engine/include/birch/world_glow.hpp` (lines 9-97).

```cpp

// Core side and halo radius in metres. A zero core keeps the caller's own solid model.
// Intensity scales emission before atmospheric fog and the opacity of the halo.
struct WorldGlow {
    float coreSize{.15F}, radius{.30F}, intensity{1.F};
};

// Bound the apparent radius as a fraction of view height. Only the translucent
// footprint changes with the lens. Never inflate the depth-writing geometry.
inline float glow_radius(const CameraView &view, Vec3 center, float metres, float minHeight,
                         float maxHeight) noexcept {
    const float depth = dot(center - view.eye, normalized(view.target - view.eye));
    if (!(depth > .07F && depth < view.far_distance && view.fov_deg > 0.F && view.fov_deg < 180.F &&
          minHeight >= 0.F && maxHeight >= minHeight))
        return 0.F;
    const float span = 2.F * depth * std::tan(view.fov_deg * std::numbers::pi_v<float> / 360.F);
    return std::clamp(metres, minHeight * span, maxHeight * span);
}

inline void draw_world_glow(DrawList &opaque, DrawList &translucent, Vec3 center, Color tint,
                            Vec3 eye, WorldGlow glow = {}, float gain = 1.F) {
    if (!finite(center) || !finite(eye) || !finite({tint.r, tint.g, tint.b}) ||
        !finite({glow.coreSize, glow.radius, glow.intensity}) || !(glow.coreSize >= 0.F) ||
        glow.radius <= 0.F || glow.intensity <= 0.F || !(gain > 0.F && gain <= 1.F))
        return;
    const auto facing = normalized(eye - center);
    if (facing == Vec3{})
        return;
    auto right = normalized(cross(Vec3{0, 1, 0}, facing));
    if (right == Vec3{})
        right = {1, 0, 0};
    const auto up = cross(facing, right);
    const auto emit = [&](float white, float alpha) {
        return Color{std::lerp(tint.r, 1.F, white) * glow.intensity,
                     std::lerp(tint.g, 1.F, white) * glow.intensity,
                     std::lerp(tint.b, 1.F, white) * glow.intensity, alpha};
    };
    const auto core = emit(.86F * gain, 1.F);
    if (glow.coreSize > 0.F) {
        const auto size = Vec3{1, 1, 1} * (glow.coreSize * gain);
        const auto first = opaque.vertices.size();
        opaque.box(center - size * .5F, size, core);
        for (auto &v : std::span{opaque.vertices}.subspan(first))
            v.normal = kEmissiveWorldNormal;
    }

    // The inner rim tucks under a voxel. For a distant or modelled source,
    // fill the gap with a hot centre at the same depth as the rest of the halo.
    const float rim = glow.coreSize * (.068F / .15F);
    const float inner = std::clamp(rim, glow.radius * .115F, glow.radius * .25F);
    const float mid = std::lerp(inner, glow.radius, .375F);
    const float opacity = gain * glow.intensity;
    const auto hot = emit(.86F * gain, gain);
    const auto bright = emit(.35F, std::min(1.F, .53F * opacity));
    const auto color = emit(0.F, std::min(1.F, .19F * opacity));
    const auto clear = emit(0.F, 0.F);
    constexpr float d = .70710678F;
    constexpr std::array<Vec3, 8> ring{
        {{1, 0}, {d, d}, {0, 1}, {-d, d}, {-1, 0}, {-d, -d}, {0, -1}, {d, -d}}};
    auto &out = translucent.vertices;
    const auto vertex = [&](Vec3 axis, float radius, Color c) {
        return DrawVertex{center + axis * (radius * gain), kEmissiveWorldNormal, c};
    };
    auto a = right;
    for (std::size_t i = 1; i <= ring.size(); ++i) {
        const auto p = ring[i % ring.size()];
        const auto b = right * p.x + up * p.y;
        const auto x = vertex(a, inner, bright), y = vertex(b, inner, bright);
        const auto u = vertex(a, mid, color), v = vertex(b, mid, color);
        const auto s = vertex(a, glow.radius, clear), t = vertex(b, glow.radius, clear);
        if (inner > rim)
            out.insert(out.end(), {vertex({}, 0, hot), x, y});
        out.insert(out.end(), {x, y, v, x, v, u, u, v, t, u, t, s});
        a = b;
    }
}

// Projected foreground models already have a screen-space depth and supply
// their own solid geometry. Use the same halo profile in drawable pixels.
inline void draw_projected_glow(DrawList &layer, Vec3 center, Color tint, float radiusPixels,
                                float intensity = 1.F, float gain = 1.F) {
    const auto first = layer.vertices.size();
    draw_world_glow(layer, layer, center, tint, center + Vec3{0, 0, 1},
                    {0, radiusPixels, intensity}, gain);
    // The world emission marker selects the text atlas in the foreground pass.
    for (auto &vertex : std::span{layer.vertices}.subspan(first))
        vertex.normal = {0, 0, 1};
}

```

### Ultra's real lighting values
Source: `games/bittitan/lighting.hpp` (lines 8-31).

```cpp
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
```

### Shared shot glow helper
Source: `games/bittitan/visuals.cpp` (lines 683-689).

```cpp
void shot_glow(DrawList &scene, DrawList &alpha, const birch::CameraView &camera, Vec3 at,
               Color tint, float size, float minHeight) {
    const float radius = birch::glow_radius(camera, at, size * 4.F, minHeight, .05F);
    if (radius > 0.F)
        birch::draw_world_glow(scene, alpha, at, tint, camera.eye,
                               {std::min(size, radius * .36F), radius, 1.8F});
}
```

### Existing positive control: Colossus visual geometry
Source: `games/bittitan/visuals.cpp` (lines 720-728).

```cpp
    const bool small = shot.kind == ProjectileKind::pulse;
    if (shot.effect == ShotKind::colossus) {
        // A narrow hot streak, even when the camera is looking straight down
        // its path. Keep the tail shorter than the first frame of travel.
        strut(d, shot.position - axis * 7.F, shot.position, .14F, .14F, shot.color, true);
        strut(d, shot.position - axis * 2.6F, shot.position, .24F, .24F, paper, true);
        shot_glow(d, alpha, camera, shot.position, shot.color, .72F, .026F);
        return;
    }
```

### Ordinary luminous segments
Source: `games/bittitan/visuals.cpp` (lines 752-757).

```cpp
    }
    strut(d, shot.position - axis * (small ? 1.19F : 1.52F), shot.position, shot.size * .63F,
          shot.size * .63F, shot.color, true);
    brick(d, shot.position, {shot.size, shot.size, shot.size}, small ? paper : iron, small);
    brick(d, shot.position - axis * shot.size,
          {shot.size * .84F, shot.size * .84F, shot.size * .84F}, shot.color, true);
```

### One dynamic selection slot; first candidate
Source: `games/bittitan/visuals.cpp` (lines 1271-1289).

```cpp
void illumination(birch::CameraView &camera, const Game &game) {
    // The same moving-light slot as the Birch wand. Rank visible energy against distance;
    // several simultaneous impacts still cost one fragment-shader point-light evaluation.
    float strongest = 0;
    camera.movingLight.reset();
    const auto engineLight = [&](const Player &jet) {
        if (jet.chassis != Chassis::aircraft || jet.armor <= 0 || jet.cloakTicks)
            return;
        const auto axes = birch::flight_frame(jet.flight);
        const auto center = jet.flight.position - axes.forward * 3.65F;
        const float power =
            .6F + .4F * jet.thrust.phase() + float(jet.lurch.active) / Lurch::boomTicks;
        const float strength = power * 9.F / (25.F + lengthSquared(camera.eye - center));
        if (strength > strongest) {
            strongest = strength;
            camera.movingLight = birch::PointLight{center, 4.8F, Vec3{.14F, 3.1F, 8.F} * power};
        }
    };
    const auto &p = game.player();
```

### Representative effect candidate ranking and selection
Source: `games/bittitan/visuals.cpp` (lines 1341-1353).

```cpp
        const float rad = std::clamp(3.F + b.radius * 1.8F, 4.F, 16.F);
        const auto toEye = camera.eye - b.position;
        const float strength = decay * rad * rad / (25.F + birch::lengthSquared(toEye));
        if (strength <= strongest)
            continue;
        strongest = strength;
        const auto c = blend(b.color, {1.F, .85F, .58F, 1}, .24F);
        // Impacts lie on the struck face. Put the light on the exposed side of that face.
        camera.movingLight =
            birch::PointLight{b.position + Vec3{0, .55F, 0} + birch::normalized(toEye) * .44F, rad,
                              Vec3{c.r * c.r, c.g * c.g, c.b * c.b} * (8.F * decay)};
    }
}
```

### Fixture selection separate from emissive panes
Source: `games/bittitan/visuals.cpp` (lines 3801-3835).

```cpp
void harbor_lights(birch::CameraView &camera, const Arena &arena, DrawList &alpha, float storm) {
    const float dusk = arena.heavenfall() ? .79F
                       : arena.fissure()  ? std::lerp(.62F, .98F, storm)
                                          : std::clamp((.86F - camera.atmosphere.ambient[3]) * 1.45F,
                                                       0.F, 1.F);
    if (dusk == 0)
        return;
    const auto [facing, right, vertical] = camera.axes();
    birch::LightingVolume lights{};
    std::array<float, lights.lights.size()> ranks{};
    // Large districts have thousands of lit windows, but only nearby
    // fixtures use an irradiance slot. Emissive glass is a single batch.
    using Kind = Arena::Lamp::Kind;
    const float range = std::min(camera.far_distance, 920.F);
    const float halfView = std::tan(camera.fov_deg * std::numbers::pi_v<float> / 360.F);
    for (const auto &lamp : arena.lamps()) {
        const auto delta = lamp.center - camera.eye;
        const float d2 = lengthSquared(delta);
        if (d2 > range * range)
            continue;
        const bool beacon = lamp.kind == Kind::beacon;
        const float pulse =
            beacon ? .68F + .32F * std::cos(camera.surfaceSeconds * 3.F + lamp.center.z) : 1.F;
        if (lamp.radius > 0 && d2 < 6.25F * lamp.radius * lamp.radius) {
            const float rank = lamp.radius * lamp.radius / (d2 + 3);
            auto weakest = std::min_element(ranks.begin(), ranks.end());
            if (rank > *weakest) {
                const auto c = lamp.color;
                const float fade =
                    std::clamp(1.25F - d2 / (5.F * lamp.radius * lamp.radius), 0.F, 1.F);
                lights.lights[weakest - ranks.begin()] = {
                    lamp.center, lamp.radius,
                    Vec3{c.r * c.r, c.g * c.g, c.b * c.b} * (dusk * fade * pulse * 5.4F), true};
                *weakest = rank;
            }
```

### Current projected foreground flare
Source: `games/bittitan/visuals.cpp` (lines 1750-1776).

```cpp
    const bool pilot = p.chassis == Chassis::pilot;
    const float gain = pilot ? pilot_stroke(p) * std::max(0.F, 1.F - p.pilot_ads() / .70F)
                             : muzzle_gain(p.muzzleFlash);
    if (!gain)
        return;
    const float size = pilot ? .078F + .42F * pilot_gun(p.selected).recoil.setback
                             : p.chassis == Chassis::heavy ? .158F : .13F;
    const float radius = height * size;
    const auto tint = pilot && (p.selected == chargeRifleSlot || p.selected == railDmrSlot)
                          ? pilot_gun(p.selected).shot.color
                          : muzzle_tint(p.chassis);
    birch::draw_projected_glow(layer, port, tint, radius, 2.35F, gain);
    // Asymmetrical tongues open around the bore. Only the accepted shot
    // changes the pattern, so a held trigger doesn't shimmer between frames.
    const Color hot = blend(tint, {1.F, .99F, .85F, 1}, .76F);
    const float reach = radius * gain;
    for (int i = 0; i < 9; ++i) {
        const float angle = .69813F * i + .53F * p.ammo;
        const Vec3 axis{std::cos(angle), std::sin(angle), 0};
        const auto edge = Vec3{-axis.y, axis.x, 0} * (.074F * reach);
        const auto tip = port + axis * (reach * (.31F + .12F * ((i * 7 + p.ammo) % 4)));
        layer.vertices.push_back({port - edge, {0, 0, 1}, hot});
        layer.vertices.push_back({port + edge, {0, 0, 1}, hot});
        layer.vertices.push_back({tip, {0, 0, 1}, {tint.r, tint.g, tint.b, .06F}});
    }
    birch::draw_projected_glow(layer, port, hot, radius * .46F, 2.F, gain);
}
```

### Shared Cavern-style projectile presentation
Source: `app/projectile_visual.hpp` (lines 39-69).

```cpp
struct ProjectileVisualFrame {
    Vec3 eye;
    std::optional<PointLight> light{};
    float nearestSquared = std::numeric_limits<float>::infinity();

    void draw(DrawList &opaque, DrawList &translucent, const GameProjectileView &shot, bool arrow) {
        if (arrow)
            draw_world_arrow(opaque, shot.position, shot.velocity, shot.color, shot.light.has_value());
        const auto distanceSquared = lengthSquared(eye - shot.position);
        // A bolt may be spawned at the eye after physics has stepped. At
        // that distance its normal-sized core would straddle the near plane.
        // Reveal core, corona and light together from one position snapshot;
        // do not delay the projectile simulation or move its collision origin.
        const float t = std::clamp((std::sqrt(distanceSquared) - .30F) / .75F, 0.F, 1.F);
        const float gain = t*t*(3.F - 2.F*t);
        if (!arrow || shot.light)
            draw_world_projectile(opaque, translucent, shot.position, shot.color, eye,
                                  arrow ? .82F*gain : gain);
        if (arrow && shot.light && gain > 0.F) {
            // A short taper of light along the shaft helps track a fast shot side-on.
            const auto back = normalized(shot.velocity) * -.19F;
            draw_world_projectile(opaque,translucent,shot.position+back,shot.color,eye,.48F*gain);
            draw_world_projectile(opaque,translucent,shot.position+back*2.F,shot.color,eye,.30F*gain);
        }
        if (gain > 0.F && shot.light && distanceSquared < nearestSquared) {
            nearestSquared = distanceSquared;
            light = shot.light;
            light->color = light->color * gain;
        }
    }
};
```

### Cavern emissive particles and light selection
Source: `games/dangerous_cavern/wand_impact_visual.hpp` (lines 55-70).

```cpp
                                   b.tint.b == magicWand.accent.b;
                const auto tint = prism ? birch_demo::prismColors[i % birch_demo::prismColors.size()] : b.tint;
                const float white = prism ? .12F : hot;
                opaque.box(b.center + offset - size * .5F, size,
                    {std::lerp(tint.r,1.F,white)*brightness,std::lerp(tint.g,1.F,white)*brightness,
                     std::lerp(tint.b,1.F,white)*brightness,1.F});
                for (auto n = first; n < opaque.vertices.size(); ++n)
                    opaque.vertices[n].normal = kEmissiveWorldNormal;
            }
            const auto strength = fade * fade * near;
            const auto score = strength / (3.F + distance * distance);
            if (score > best) {
                best = score;
                light = PointLight{b.center, 2.55F, Vec3{b.tint.r,b.tint.g,b.tint.b} * (2.7F * strength)};
            }
        }
```

### RGBA8 scene format
Source: `engine/src/render.cpp` (lines 190-190).

```cpp
constexpr auto sceneFormat = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
```

### Packing valid world-space fixture uniforms
Source: `engine/src/render.cpp` (lines 1948-1975).

```cpp
        if (camera.lighting) {
            const auto &v = *camera.lighting;
            const auto pos = [](const PointLight &light) {
                return std::array{light.position.x, light.position.y, light.position.z, light.radius};
            };
            const auto tint = [](const PointLight &light) {
                return std::array{light.color.x, light.color.y, light.color.z,
                                  light.worldSpace ? 1.F : 0.F};
            };
            fragment.volumeMin = {v.bounds.min.x, v.bounds.min.y, v.bounds.min.z, 1.F};
            fragment.volumeMax = {v.bounds.max.x, v.bounds.max.y, v.bounds.max.z, v.ambient};
            if (v.hazeDensity > 0.F && std::isfinite(v.hazeDensity) && finite(v.hazeColor))
                fragment.haze = {v.hazeColor.x, v.hazeColor.y, v.hazeColor.z, v.hazeDensity};
            std::size_t activeLights = 0;
            // Pack valid lamps contiguously. scene.frag loops to surfaceParams.z
            // per fragment and skips the outdoor loop entirely unless at least
            // one lamp can light surfaces outside the volume.
            for (const auto &light : v.lights) {
                if (!(light.radius > 0.F) || !std::isfinite(light.radius) ||
                    !finite(light.position) || !finite(light.color))
                    continue;
                fragment.lightPosition[activeLights] = pos(light);
                fragment.lightColor[activeLights++] = tint(light);
                if (light.worldSpace)
                    fragment.graphicsEffects[3] = 1.F;
            }
            fragment.surface[2] = static_cast<float>(activeLights);
            if (v.skyFalloff > 0 && std::isfinite(v.skyFalloff) && v.bounds.max.z > v.bounds.min.z) {
```

### Packing the single moving-light uniform
Source: `engine/src/render.cpp` (lines 1988-1995).

```cpp
        if (camera.movingLight) {
            const auto &light = *camera.movingLight;
            fragment.movingPosition = {light.position.x, light.position.y, light.position.z, light.radius};
            fragment.movingColor = {light.color.x, light.color.y, light.color.z, 0.F};
        }
        SDL_PushGPUFragmentUniformData(cmd, 0, &fragment, sizeof(fragment));
    }
    SDL_BindGPUGraphicsPipeline(pass, i.skyPipeline);
```

### Fragment uniforms and point-diffuse evaluation
Source: `engine/shaders/scene.frag` (lines 25-65).

```glsl
// switch, seconds, active lamp count and sky falloff. graphicsEffects packs
// banding, shadow strength, sun selection and the world-space lamp flag.
layout(set=3,binding=0) uniform Atmosphere {
    vec4 atSun, atHorizon, atZenith, atKey, atAmbient;
    vec4 volumeMin, volumeMax, lightPosition[8], lightColor[8];
    vec4 spotPosition, spotAxis, spotColor;
    vec4 movingPosition, movingColor;
    vec4 haze, surfaceParams, roof[16];
    vec4 surfaceStyle, graphicsEffects;
#ifdef BIRCH_SUN_SHADOWS
    mat4 shadowVP;
#endif
};
#endif
#endif

#if defined(BIRCH_ATMOSPHERE) && !defined(BIRCH_WEBGL)
float bandDirect(float light) {
    return mix(light, floor(light * 4.0 + 0.5) * 0.25, graphicsEffects.x);
}

vec3 pointDiffuse(vec3 normal, vec4 light, vec3 tint, bool allowHaze) {
    if (light.w <= 0.0) return vec3(0.0);
    vec3 delta = light.xyz - vWorld;
    float d2 = dot(delta, delta);
    float support = light.w * light.w;
    if (d2 >= support) return vec3(0.0);
    float falloff = 1.0 - d2 / support;
    float facing = dot(normal, delta * inversesqrt(max(d2, 0.0001)));
    if (!allowHaze || haze.w <= 0.0)
        return tint * falloff * falloff * max(0.0, facing);
    // Low-angle scattering and a short halo in the air around a visible
    // fixture. A light behind a closer fragment contributes no halo.
    float along = dot(delta, vToEye) / max(0.0001, dot(vToEye, vToEye));
    vec3 radial = delta - vToEye * along;
    float radius = min(0.58, 0.062 * light.w);
    float halo = clamp(1.0 - dot(radial, radial) / max(0.0001, radius * radius), 0.0, 1.0);
    halo *= smoothstep(0.0, 0.18, along) * (1.0 - smoothstep(0.73, 0.98, along));
    float diffuse = max(0.0, 0.85 * facing + 0.15);
    return tint * falloff * falloff * (diffuse + 0.24 * halo * halo);
}
```

### Projected unlit path, world fog and emissive bypass
Source: `engine/shaders/scene.frag` (lines 278-310).

```glsl
#endif
    // Negative distances are the unlit presentation layers, not world geometry.
    if (vDistance < -1.5) { outColor = vec4(sceneSky(vNormal), 1.0); return; }
    if (vDistance < 0.0) { outColor = vColor; return; }

    float fog = clamp(1.0 - exp(-pow(vDistance * 0.0075, 1.55)), 0.0, 0.88);
    vec3 atmosphericFog = horizon;
#ifdef BIRCH_ATMOSPHERE
    atmosphericFog = fogColor(normalize(-vToEye), atSun.a);
#ifndef BIRCH_WEBGL
    bool interior = volumeMin.w > 0.0 && all(greaterThanEqual(vWorld, volumeMin.xyz)) &&
                    all(lessThanEqual(vWorld, volumeMax.xyz));
    float shelter = 1.0;
    if (interior && surfaceParams.w > 0.0) {
        float u = clamp(15.0 * (vWorld.z - volumeMin.z) / (volumeMax.z - volumeMin.z), 0.0, 15.0);
        int i = min(14, int(u));
        vec2 lip = mix(roof[i].xy, roof[i+1].xy, u - float(i));
        float reach = surfaceParams.w;
        // The same field shades the stream, walls, actors and roof soffit.
        shelter = smoothstep(-0.23 * reach, reach, vWorld.x - lip.x)
                * smoothstep(0.0, 0.65, lip.y - vWorld.y);
        fog *= 1.0 - 0.72 * shelter;
    }
    if (interior && haze.w > 0.0) {
        atmosphericFog = haze.rgb;
        fog = min(0.96, 1.0 - exp(-vDistance * haze.w));
    }
#endif
#endif
    if (vNormal.z < -1.5) {
        // Dynamic emissive triangles are still occluded by world depth.
        outColor = vec4(mix(vColor.rgb, atmosphericFog, fog), vColor.a);
        return;
```

### Normal-surface lamps, moving light and spotlight
Source: `engine/shaders/scene.frag` (lines 393-433).

```glsl
    if (interior) {
        vec3 light = vec3(volumeMax.w);
        for (int i = 0; i < int(surfaceParams.z); ++i)
            light += pointDiffuse(n, lightPosition[i], lightColor[i].rgb, true);
        if (haze.w > 0.0) {
            // Diffuse wrap toward open faces, preserving baked creases.
            light *= 0.82 + 0.18 * openness;
            base = mix(base, vec3(grey), 0.10);
        }
        if (surfaceParams.w > 0.0) {
            vec3 lamps = max(light - vec3(volumeMax.w), vec3(0.0));
            lit *= mix(1.0, sqrt(max(0.0, volumeMax.w)), shelter);
            lit = displayColor(lit * lit + base * base * lamps);
        } else {
            lit = displayColor(base * base * light);
        }
    }
    if (!interior && graphicsEffects.w > 0.0) {
        // Outside the volume, only lamps marked worldSpace contribute.
        // The .w flag is independent of the RGB intensity.
        vec3 extra = vec3(0.0);
        for (int i = 0; i < int(surfaceParams.z); ++i)
            if (lightColor[i].w > 0.0)
                extra += pointDiffuse(n, lightPosition[i], lightColor[i].rgb, false);
        if (any(notEqual(extra, vec3(0.0))))
            lit = displayColor(lit * lit + base * base * extra);
    }
#endif
#if defined(BIRCH_ATMOSPHERE) && !defined(BIRCH_WEBGL)
    if (movingPosition.w > 0.0) {
        vec3 extra = pointDiffuse(n, movingPosition, movingColor.rgb, true);
        lit = displayColor(lit * lit + base * base * extra);
    }
    if (spotPosition.w > 0.0) {
        vec3 beam = vWorld - spotPosition.xyz;
        float facing = dot(beam * inversesqrt(max(dot(beam, beam), 0.0001)), spotAxis.xyz);
        vec3 extra = pointDiffuse(n, spotPosition, spotColor.rgb, true) *
                     smoothstep(spotAxis.w, spotColor.w, facing);
        lit = displayColor(lit * lit + base * base * extra);
    }
#endif
```

### Luminance threshold extraction
Source: `engine/shaders/graphics.frag` (lines 14-21).

```glsl

vec3 seed(ivec2 pixel) {
    vec3 c = texelFetch(image, min(pixel, textureSize(image, 0) - 1), 0).rgb;
    if (settings.y > 0.0)
        c *= smoothstep(0.69, 0.89, dot(c, vec3(0.2126, 0.7152, 0.0722)));
    return c;
}

```

### Downsample and blur
Source: `engine/shaders/graphics.frag` (lines 85-101).

```glsl
    if (op == 0) {
        // Threshold the first bloom pass before averaging so an isolated
        // bright texel can seed a glow even if the block average is dark.
        ivec2 p = ivec2(gl_FragCoord.xy) * 2;
        outColor = vec4(0.25 * (seed(p) + seed(p + ivec2(1,0)) +
                               seed(p + ivec2(0,1)) + seed(p + ivec2(1,1))), 1.0);
    } else if (op == 1) {
        // Express radius in source texels even though the output is larger.
        // The weights sum to 16 (4 + 4*2 + 4*1), preserving uniform color.
        vec2 d = settings.y / vec2(textureSize(image, 0));
        vec3 axial = tap(vec2(d.x, 0)) + tap(vec2(-d.x, 0)) +
                     tap(vec2(0, d.y)) + tap(vec2(0, -d.y));
        vec3 diagonal = tap(d) + tap(-d) + tap(vec2(d.x, -d.y)) + tap(vec2(-d.x, d.y));
        // The center tap keeps an isolated bright pixel from forming a dark ring.
        outColor = vec4((4.0 * tap(vec2(0)) + 2.0 * axial + diagonal) / 16.0, 1.0);
    } else if (op == 2) {
        float soft = settings.y;
```

### Bloom composite output
Source: `engine/shaders/graphics.frag` (lines 119-120).

```glsl
    } else if (op == 3) {
        outColor = vec4(clamp(1.6 * settings.y * tap(vec2(0)), 0.0, 1.0), 1.0);
```
