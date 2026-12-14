# A shared surface style for Birch games

**Research proposal · 14 December 2026 · source revision `04fd841`**

No runtime changes. The numbers below come from a synthetic color test. GPU cost and the appearance in play remain open.

See [optional shadows, blur and blending](BIRCH_OPTIONAL_EFFECTS_RESEARCH.md) for effects that need additional geometry or image samples, including the all-off path and estimated memory costs.

## Recommendation

Give games four values for the existing lit surface shader. Keep one default that reproduces today's image. A game can make sunlit plaster feel warm and shaded stone feel cool, or mute paint and give steel a colder cast. Each can keep its own sky, weather, lamps and fog. Start with game-authored values. Keep the player's graphics quality, haze and accessibility preferences independent.

| Starting look | Material saturation | Dark warmth | Light warmth | Midtone lift | Intent |
| --- | ---: | ---: | ---: | ---: | --- |
| Current | 1.10 | 0 | 0 | 0 | Compatibility reference, including Fabric |
| Meadow · Birch Demo | 1.18 | −0.10 | +0.18 | +0.10 | Brighter grass and sunlit paths |
| Lantern · Dangerous Cavern | 1.08 | −0.34 | +0.40 | +0.06 | Blue slate and golden plaster |
| Steel · BitTitan | 0.70 | −0.30 | −0.12 | −0.08 | Quieter industrial paint and cool metal |

These are opt-in trial values. No game switches styles automatically. Compare the same scene first and tune for each game only after checking gameplay cues.

## Compatibility is the first acceptance gate

**With no overrides, every game must look as it does now.** Current means each game's own existing result, including the lighting it already authors. There is no common replacement palette. Never reset BitTitan's sky, Cavern's night exposure or a player's haze preference when applying a profile.

- Missing profile, empty profile, explicitly neutral values, cleared overrides and a newly loaded old world must all resolve to the same image. A zero saturation is an intentional greyscale pigment setting. The existing 1.10 is the compatible saturation value. A developer UI can display that as 100% of the existing look.
- Treat neutral as a tested contract for every new group. Preserve existing math order, resources, shader exits and color space. Optional passes and their targets stay absent until requested. Avoid changes to baseline tonemapping, gamma or exposure in the same patch.
- Before changing shaders, save deterministic pre-change color-buffer captures on each tested backend. Repeat each capture to establish a stable fixture. Compare untouched and explicitly neutral output against that backend's own baseline byte for byte, including alpha. Freeze camera, clock, weather, animation, UI, streaming completion and settings. Investigate any difference before accepting. Comparing two settings on the new build alone cannot detect a changed default.
- First try one shared weather shader. If neutral output drifts or incurs a measurable cost, retain the existing shader and block layout for unstyled views and prepare one opt-in styled pipeline family before play. That is one coarse split independent of slider count. Never compile on the first frame inside a zone. Twelve independent binary compile switches would otherwise allow 4,096 combinations per base path.

## What the renderer already provides

- [Birch Demo](../app/world_main.cpp#L70), [Dangerous Cavern](../games/dangerous_cavern/main.cpp#L239) and [BitTitan](../games/bittitan/main.cpp#L1157) enable the weather fragment path. [Fabric](../app/main.cpp#L292) uses the basic path. [The renderer](../engine/src/render.cpp#L1298) already pushes one fragment block for weather draws.
- [AtmosphereLighting](LIGHTING.md) gives games ambient, key and sky gains. [BitTitan](../games/bittitan/visuals.cpp#L933) already desaturates its sky. [Cavern](../games/dangerous_cavern/world.cpp#L1902) adjusts outdoor light by hour, and [Knockwater](../games/dangerous_cavern/knockwater_scene.cpp#L1343) sets local ambient and haze. [Texture strength](VOXEL_TEXTURES.md) controls material detail separately.
- [The fragment shader](../engine/shaders/scene.frag) combines pigments, tile detail, baked shading and vegetation variation, then applies a fixed 1.10 saturation. Enclosed volumes without a roof transition replace the outdoor light calculation. Moving lights and spotlights can add more light. Fog is mixed last.

## Why this approach

**First try the existing light gains.** They cost no new shader work and can change the mood of an outdoor scene. They cannot separate warm and cool surface colors independently of time of day. Changing only the sunlight term also misses a fully enclosed volume. A normal-driven warm/cool ramp, inspired by [Gooch et al.](https://users.cs.northwestern.edu/~ago820/SIG98/gooch98_bigger.pdf), has a similar limitation if tied to the sun. With six axis-aligned voxel normals, a single directional ramp has at most six inputs per sun position before other effects. It becomes more useful if art direction specifically calls for illustrated face bands.

**Use the brightness after all lights.** This adapts the familiar [shadow and highlight grading controls](https://helpx.adobe.com/lightroom-classic/desktop/process-and-develop-photos/image-tone-color.html#apply-color-grading-to-photos) to a single warm/cool axis. It also cools dark paint in sunlight, because it sees color, not physical shadow coverage. If that confuses the material identity in play, prefer separate tints on ambient and key light and author local light colors for interiors.

**Defer a full-scene grade.** A [3D lookup table](https://developer.nvidia.com/gpugems/gpugems2/part-iii-high-quality-rendering/chapter-24-using-lookup-tables-accelerate-color) can combine complex color transforms into a texture lookup. It becomes attractive if artists need arbitrary hue changes or a consistent grade across water, sky and surfaces. A LUT can also run inline. A separate fullscreen pass would need to handle the resolved image and the foreground, which Birch draws before the HUD. Compare both approaches if the inline math proves costly with overdraw.

## Proposed shader contract

Append a typed `SurfaceStyle` value to [CameraView](../engine/include/birch/render.hpp#L19) with defaults matching Current. The game owns preset values. The host copies the selected value at [world frame construction](../app/world_host.cpp#L2849) for both solo and campaign sessions. BitTitan fills its own view in `draw_game`. Resolve the value afresh on zone changes. No global mutable state, new pack schema, per-voxel work or scripting callback is needed.

Validate finite values when loading authored data. Use saturation in [0, 1.3], each warmth in [−0.4, 0.4], and lift in [−0.2, 0.2]. Reject invalid authored profiles with a diagnostic. For an invalid direct view, use the entire Current profile. Pack the four floats in table order into one trailing 16-byte vector at offset 736, growing [SceneFragmentUniforms](../engine/src/render.cpp#L113) to 752 bytes. Assert the offset and size and follow [SDL's std140 alignment rules](https://wiki.libsdl.org/SDL3/SDL_PushGPUFragmentUniformData).

```glsl
// Native weather path. style = (saturation, darkWarmth, lightWarmth, lift).
// Replace only the existing saturation literal at its original location.
base = clamp(mix(vec3(grey), base, style.x), 0.0, 1.0);

// Keep all existing lighting, including haze's pigment adjustment.
// Insert immediately before the final lit/fog mix.
if (any(notEqual(style.yzw, vec3(0.0)))) {
    float y = dot(lit, vec3(0.2126, 0.7152, 0.0722));
    float warmth = mix(style.y, style.z, clamp(2.0 * y - 0.5, 0.0, 1.0));
    vec3 c = clamp(lit, 0.0, 1.0);
    lit += c * (1.0 - c) * (vec3(style.w) + warmth * vec3(1.0, -0.2, -1.0));
}
outColor = vec4(mix(lit, atmosphericFog, fog), vColor.a);
```

Brightness here is a display-space approximation consistent with Birch's current shader. Keep the existing color conversions. The two warmth values blend from 25% to 75% brightness. Positive warmth adds red and removes blue. The small green correction roughly balances those changes on grey. Lift is strongest at mid-grey, where +0.10 adds about six 8-bit steps. The correction vanishes at channel values 0 and 1. Clamping only the correction input preserves overbright values for the fog mix. With the proposed bounds each channel correction is at most 0.60 × c × (1 − c) in magnitude, so it cannot push an in-range channel out of range. Saturation can still clip pigment before lighting, as it does today.

**Scope.** Every fragment that reaches the final lit branch gets the effect, including ordinary translucent surfaces, actors and distant geometry. Existing returns bypass sky, clouds, special water paths, tagged emissives, projected foreground and UI. Water side faces that fall through to ordinary shading will change. Fog color, fog weight and alpha stay untouched. A bright painted marker can still change, even when an emissive marker is protected.

**Cost hypothesis.** One extra vector in the existing push, one extra dot product and bounded arithmetic per lit fragment. No new texture fetch, light loop, draw, pass, render target, vertex bytes or shader permutation. The neutral weather path may still pay for arithmetic. [GLSL](../engine/shaders/scene.frag) must guard the new block access for native weather only. Keep basic and WebGL at Current. Mirror the change in [Metal](../engine/shaders/scene.metal), explicitly supplying 1.10 for the basic entry because zero initialization would desaturate Fabric. Rebuild and validate [CMake's actual shader outputs](../CMakeLists.txt#L165), including `scene_world_lighting.frag.spv`. Do not rely on the similarly named older weather file.

## Growing the controls

Keep the authoring vocabulary broader than any one shader. A developer should be able to describe a game's look once, refine it for one zone and inspect the resolved values on a frozen frame. Adding a fog control should not require touching the material code or recompiling every combination of settings.

| Group | What Birch has today | Next controls to try | Where work belongs |
| --- | --- | --- | --- |
| Surface color | Fixed pigment boost | The four pilot values | Lit fragment only |
| Outdoor light | Ambient, key and sky gains | Ambient RGB, sun RGB, top versus side fill | Multiply sampled linear light colors on the CPU. Face response belongs in surface shading |
| Sky and distance | Sampled horizon, zenith, local haze | Horizon and zenith tints, fog density multiplier, fog ceiling, sunset warmth | Compose sky colors once per view. Reuse the fog calculation |
| Local light | Ambient volume, lamp colors, spotlight and moving light | Interior fill tint, halo strength, falloff profile | Prepare light data on the CPU. Measure any added work inside the light loop |
| Surface detail | Tile assignment, detail strength at load, green variation | Per-material variation amount and scale, contact shade strength, detail blend | Keep material identity in authored data. A pigment change should not turn moss noise on for a painted wall |
| Water | Calm reflection, moving surface, current and curtain | Shallow tint, reflection strength, ripple size and visual speed | Water branches only. Leave fluid velocity and collision alone |
| Readability | Emissive tag, separate HUD and foreground | Protected world marker colors, optional reduced flashes, independent foreground treatment | Explicit presentation roles. Never infer gameplay significance from RGB |
| Larger effects | No dependency in the pilot | Palette LUT, outlines, bloom, ambient occlusion, cast shadows | Evaluate separately with their own resources, fallback and GPU budget |

**Resolve authoring in layers.** Start from engine defaults, then apply explicit game fields, then zone overrides. Sample time of day and weather using the resolved values. Treat a missing field as inherited and zero as an intentional value. For example, a cave can inherit Lantern, override just its lift to +0.12, and restore +0.06 outdoors. Switching to an unstyled world restores Current. An active override must never be the starting point for the next zone. Keep style data local to presentation and out of simulation, saves and network authority.

**Blend only where needed.** For seamless transitions, borrow the [priority, radius and weight pattern from Unreal's volumes](https://dev.epicgames.com/documentation/en-us/unreal-engine/post-process-effects-in-unreal-engine#usingpostprocessvolumes). Resolve continuous view parameters once on the CPU, in priority order with a stable ID tie-break. Blend only overridden fields. Keep spatial light volumes in world space so a player looking into a cave from outside can still see local lighting. Start with explicit zone selection until a continuous transition is needed.

**Keep three decisions separate.** The game chooses the intended appearance. Player comfort and visibility choices constrain that appearance. Device quality controls how it is rendered. Preserve [existing preferences](../app/preferences.cpp#L108) for render distance, haze, MSAA, resolution and terrain quality. For example, multiply a future authored density scale by [the player's haze scale](../app/world_settings.hpp#L20) so Off stays zero. A low-quality setting can skip a costly reflection and retain the authored water tint. Keep essential feedback readable with optional effects disabled.

**Scale in steps.**

1. Ship no editor dependency. Pilot typed C++ values at existing call sites and add a developer-only comparison view once tuning becomes repetitive. Freeze camera, clock, weather and animation, switch Current / preset, and show resolved values with their source. A screenshot alone cannot recover face normals or separate fog from lighting.
2. When a second group is needed, group the typed values in a view profile with named fields, defaults, units, ranges and validation. Keep GPU packing private. For data files, version the schema at the loading boundary, reject misspelled fields and retain the last valid profile on a failed reload. Apply swaps at a frame boundary. No per-pixel dictionary, per-frame file parsing or game names in the renderer.
3. Add independent features only with a concrete art example, an unchanged case and a measured price. Prefer coefficients when the computation already runs. Use a separate optional path when a feature needs buffers, extra samples or passes. Avoid a feature switch for every slider. Test the default, each group alone, a deliberately extreme combination and transitions between worlds.

**Next experiment after color.** Use one neutral stone wall, a painted panel and a lamp. Hold the four color controls fixed. Change only ambient and sun RGB outdoors, then only local fill indoors. If the stone reads differently while the paint and lamp remain identifiable, those lighting levers earn their place. Repeat with clear and dense haze before adding more color controls.

## Synthetic check

**Default result.** The proposed math at Current exactly matched the old arithmetic for 19,652 RGB samples in JavaScript (17³ pigments × four light multipliers, including overbright values). The probe deliberately evaluates even the zero correction. This checks the formula only. Shader compilers, uniform packing and rendered frames still need the compatibility gate above.

The probe uses [sunny sod and limewash](../games/dangerous_cavern/world.cpp#L610), [Knockwater slate](../games/dangerous_cavern/knockwater_scene.cpp#L70) and [BitTitan slate, saffron and mint](../games/bittitan/arena.cpp#L16). Each pigment gets three illustrative RGB multipliers for neutral, dim and warm light. It omits textures, vegetation noise, the cave's extra desaturation, fog, blending and GPU precision differences. Values are rounded to 8-bit RGB. The mean and peak are absolute channel changes over 54 values relative to Current.

| Look | Mean | Peak | Dim cave slate | Neutral limewash |
| --- | ---: | ---: | --- | --- |
| Current | 0.00 | 0 | 21, 25, 29 | 229, 208, 161 |
| Meadow | 4.54 | 14 | 21, 28, 34 | 236, 211, 153 |
| Lantern | 7.61 | 29 | 16, 28, 39 | 239, 208, 142 |
| Steel | 10.63 | 47 | 15, 24, 33 | 216, 206, 181 |

The strongest warning came from Steel. Neutral-lit saffron changed from RGB (232, 142, 38) to (193, 143, 85). Check the Gauntlet plates against the floor before accepting that much desaturation. All eight extreme warmth/lift combinations preserved strictly increasing unrounded RGB channels on a 256-step grey ramp. This says nothing about legibility after quantization or frame time.

<details>
<summary>Reproduce the color probe with Node.js, tested with v26.13.1</summary>

Run the block directly in Node. No packages or game assets are required.

```js
const looks = {
  current: [1.10, 0, 0, 0],
  meadow: [1.18, -0.10, 0.18, 0.10],
  lantern: [1.08, -0.34, 0.40, 0.06],
  steel: [0.70, -0.30, -0.12, -0.08]
};
const clamp = x => Math.min(1, Math.max(0, x));
const grey = ([r,g,b]) => 0.2126*r + 0.7152*g + 0.0722*b;
function shade(rgb, light, [sat, dark, bright, mid]) {
  const g = grey(rgb);
  const lit = rgb.map((v,i) => clamp(g+(v-g)*sat)*light[i]);
  const t = clamp(2*grey(lit)-0.5);
  const w = dark+(bright-dark)*t;
  return lit.map((x,i) => {
    const c = clamp(x);
    return x+c*(1-c)*(mid+[1,-0.2,-1][i]*w);
  });
}
const samples = [[.445,.58,.285],[.30,.35,.40],[.89,.817,.65],
                 [.34,.37,.37],[.88,.56,.19],[.57,.80,.72]];
const lights = [[1,1,1],[.28,.28,.28],[1.12,.82,.54]];
const bytes = rgb => rgb.map(v => Math.round(clamp(v)*255));
for (const [name,p] of Object.entries(looks)) {
  let delta=0, peak=0, count=0;
  for(const rgb of samples) for(const l of lights) {
    const base=bytes(shade(rgb,l,looks.current));
    bytes(shade(rgb,l,p)).forEach((v,i)=>{
      const d=Math.abs(v-base[i]);
      delta+=d; peak=Math.max(peak,d); count++;
    });
  }
  console.log('saffron', bytes(shade(samples[4],lights[0],p)));
  console.log(name,(delta/count).toFixed(2),peak,
              bytes(shade(samples[1],lights[1],p)), bytes(shade(samples[2],lights[0],p)));
}
let checked=0;
for(const d of [-.4,.4]) for(const b of [-.4,.4]) for(const m of [-.2,.2]) {
  let prev=[-1,-1,-1];
  for(let i=0;i<=255;i++) {
    const out=shade(Array(3).fill(i/255),lights[0],[1,d,b,m]);
    if(!out.every((x,k)=>x>=0 && x<=1 && x>prev[k])) throw Error('ramp');
    prev=out;
    checked++;
  }
}
console.log('ramp samples',checked);
let compared = 0;
for (let r=0;r<=16;r++) for(let g=0;g<=16;g++) for(let b=0;b<=16;b++)
  for(const light of [...lights,[1.6,1.6,1.6]]) {
    const rgb = [r/16,g/16,b/16], y = grey(rgb);
    const old = rgb.map((v,i) => clamp(y+(v-y)*1.10)*light[i]);
    const current = shade(rgb,light,looks.current);
    if (!old.every((v,i) => v === current[i])) throw Error('default changed');
    compared++;
  }
console.log('matching RGB samples',compared);
```
</details>

## Pilot acceptance

1. Compare an unchanged build, Current and one active preset with identical cameras, clock, settings and content. Check Current against the old pixels, plus active → Current → active in one session. Test missing, invalid and non-finite inputs. Confirm Fabric's basic path and an unstyled world still match.
2. Extend [pixel tests](../tests/render_tests.cpp) for flat and tiled pigment, an enclosed lamp, spotlight, distant haze, translucent sides, tagged emissives, water, foreground and HUD. Require a visible change on lit probes, unchanged bypass probes and alpha, and no unexpected clipping. Run [GPU checks](DEVELOPMENT.md#5-shader-and-gpu-checks) on Windows Vulkan and on Metal before claiming parity. Smoke-test WebGL compilation.
3. Review Birch Demo in flight and at night, Cavern outdoors → Knockwater → outdoors in solo and co-op, and BitTitan's green gates and amber plates in motion. Reject a preset if it obscures targets, paths, creature silhouettes or feedback. Check daylight, darkness and a bright local light.
4. On the same Windows Release machine, alternate baseline, neutral and active builds/settings for at least five warmed runs per route. Fix resolution, MSAA, render distance, haze, camera and time. Record GPU, driver, commit and route commands. Compare GPU scene time with timestamps or a profiler, plus F6 p95/p99, worst frame, memory and queues where available. F6 CPU submission time alone cannot prove GPU cost. As a proposed pilot budget, revisit the math if median GPU scene time rises by more than 2% beyond run noise. If noise masks that difference, collect more samples before deciding.
