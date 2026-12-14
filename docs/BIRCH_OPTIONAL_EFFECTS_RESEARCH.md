# Optional shadows, blur and blending for Birch

**Research proposal · 14 December 2026 · source `04fd841`**

The [surface style proposal](BIRCH_SURFACE_STYLE_RESEARCH.md) covers pigment and tone. This note adds effects that depend on other objects or neighboring pixels. No engine changes or GPU measurements. The interactive study uses a separate synthetic voxel scene. Its lighting, shadows and depth are illustrative.

## Decision

Give developers one profile with independent effect strengths. Let the renderer choose a small number of operations based on the data an effect needs. Start with **cast sunlight, bloom and soft blending**. In the same scene, a tree can cast a long shadow, lanterns can glow across their silhouettes and the distance can stay crisp. Setting every new value to zero must reproduce each game's previous image.

| Control | What a developer sees | First implementation | Dependency |
| --- | --- | --- | --- |
| Sun shadows | Eaves, trees and bridge rails cast shadows on other surfaces | One local sun depth map with filtered comparisons | A light view and caster geometry |
| Bloom | Light spills just outside bright windows or signs | Extract bright colors, blur, blend with Screen | Resolved color |
| Soft blend | Fine details soften while some sharp image remains | Mix the scene with its blurred copy | Resolved color |
| Banded lighting | A few broad levels of shade on a painted surface | Blend continuous direct light toward a stepped response | Existing surface lighting |
| Distance blur | Distant trees soften while a nearby character stays in focus | Weight the blurred copy by camera distance | A focus mask or usable depth |
| Ink outlines | Darken silhouettes and selected hard angles | Compare neighboring depth and, optionally, normals | Surface information beyond color |

**All six are optional.** “Off” for the new shadows leaves existing contact shade intact. None of these controls changes simulation, terrain queries, save data, AI visibility or light detection. They do not default on for any game or region. Preserve the Fabric entry point, its basic pipeline and the existing WebGL fallback.

### How a game could use this

| Scene | Trial choices, on a 0–1 scale | What to judge |
| --- | --- | --- |
| Birch Demo meadow | Sun shadows 0.75, bloom 0.12 | Read the ground under trees. Keep distant ridges sharp during flight |
| Dangerous Cavern at the brook | Sun shadows 0.8, bloom 0.30 | See the bridge shadow move, keep the water legible |
| Dangerous Cavern underground | Sun shadows 0, bloom 0.32, soft blend 0.06 | Torchlight stands out without obscuring dark passages |
| BitTitan arena | Sun shadows 0.55, banding 0.25, both blurs 0 | Gates and painted targets stay visible while running |
| Pause overlay | Soft blend 1, bloom 0 | A softened world behind sharp menu text |

These numbers are starting points for review. A full-strength blend means using the blurred result everywhere, so it fits a menu better than ordinary play. Bloom is a screen effect. It does not illuminate a wall, hide a light behind a solid object on its own, or make an object cast shadows.

## What the current frame permits

1. [Streamed terrain](../engine/src/terrain_column_input.hpp#L169) already bakes [corner occlusion](../engine/src/section_mesh.hpp#L145) into vertices. The four multipliers are 1, 0.938, 0.876 and 0.814. The [direct world path](../engine/src/world.cpp#L256) disables it. The effect is local to adjacent cells and cannot project a tree's shadow down a path. A universal strength slider for baked occlusion would need to preserve the unshaded pigment too.
2. [Scene targets](../engine/src/render.cpp#L801) include a sampleable, single-sample RGBA8 UNORM color image. [The scene pass](../engine/src/render.cpp#L1272) resolves MSAA into it when needed. The D32 scene depth target lacks sampler usage and is discarded. [SDL's depth attachment](https://wiki.libsdl.org/SDL3/SDL_GPUDepthStencilTargetInfo) does not support multisample resolves. Simply binding that depth after the pass cannot implement distance blur.
3. [Foreground](../engine/src/render.cpp#L1429) already includes projected items in the resolved image. The menu backdrop can overwrite that image, then [a separate HUD pass](../engine/src/render.cpp#L1453) draws text and crosshairs. [Screenshots](../engine/src/render.cpp#L1509) read the same color texture. An effect inserted after the scene and before the HUD includes held items and excludes HUD geometry. Translucent HUD panels will still show changed scenery through them.
4. [Shader creation](../engine/src/render.cpp#L661) assumes two fragment samplers, and [pipeline creation](../engine/src/render.cpp#L749) assumes scene vertices, alpha blending and fixed targets. Add explicit descriptions for post filters and shadow passes. Do not bind unused atlas textures to every new pass or assume every shader has the scene resource layout.

### Frame order when enabled

1. Resolve game and regional parameters once per view. Decide which work is needed.
2. If direct sunlight contributes and shadow strength is positive, render the sun depth map.
3. Draw the existing scene. Apply visibility to direct sun and optionally band that term. Retain existing surface lighting, fog, transparency and foreground order. Resolve color as usual.
4. If bloom is active, extract and filter highlights, then blend into scene color. If softness is active, filter that result and mix it back. Skip work hidden by a complete replacement backdrop.
5. Draw the backdrop and HUD as today. Present or capture the same final color.

When everything is off, take the original draw path with its original attachments, shaders, bindings, sample count and draw order. No copy, identity transform, scratch target or shadow pass. A game that never opts in needs no extra pipelines. For games that switch regions, prepare the required resources before entry and keep a bounded reusable set during transitions. Prepared resources can consume memory while idle. Report this separately from per-frame pass cost.

## One filter for blur and glow

Use a small downsample and upsample chain inspired by [Arm's dual filtering](https://developer.arm.com/cfs-file/__key/communityserver-blogs-components-weblogfiles/00-00-00-20-66/siggraph2015_2D00_mmg_2D00_marius_2D00_notes.pdf#page=21) and [GPU Gems on reduced-resolution glow](https://developer.nvidia.com/gpugems/gpugems/part-iv-image-processing/chapter-21-real-time-glow). The following is a Birch-specific trial kernel. It operates on the current display-referred color. It is an artistic SDR effect and cannot recover highlights already clipped to white.

| Pass | Read → write | Operation |
| --- | --- | --- |
| 1 | Scene → half-size A | Softness uses a bilinear 2×2 average. Bloom thresholds each of the four samples before averaging |
| 2 | A → quarter-size B | Bilinear 2×2 average |
| 3 | B → A | Four diagonal taps at offsets (±d, ±d) weighted 2, four axial taps at distance 2d weighted 1, divide by 12 |
| 4 | A → loaded scene target | Sample A linearly, enable RGB-only write mask and blend with existing destination color |

Use single-sample RGBA8 A and B, clamp to edge, round dimensions up and handle odd final rows and columns explicitly. Try d = 1 quarter-resolution texel for softness and 1.55 for wider glow. Scale the intended radius with display size and check for separated ghost images before allowing larger offsets. If a wider blur is needed, test another level. Compare with a separable Gaussian for very small radii or visible shimmer.

For bloom, use a soft threshold on display brightness. A starting point is `seed = rgb * smoothstep(0.69, 0.89, dot(rgb, weights))`, using Birch's existing greyscale weights. A single white pixel surrounded by three black ones contributes 0.25 when extracted first. Averaging before extraction gives zero. This is why tiny lanterns can vanish with the cheaper version. A bright sky or pale wall can also glow. If this spoils the scene, add an explicit emission mask. Avoid assigning new meaning to potentially transparent scene alpha.

- **Soft blend** uses `result = scene * (1 - amount) + filtered * amount`. Output filtered RGB with amount as source alpha. Use source-alpha and one-minus-source-alpha factors.
- **Bloom** uses `glow = clamp(1.6 * strength * filtered, 0, 1)` and `result = glow + scene * (1 - glow)` per channel. Use one and one-minus-source-color. The result approaches white gently. An optional additive mode can clip sooner.
- Use [SDL blend factors and write masks](https://wiki.libsdl.org/SDL3/SDL_GPUColorTargetBlendState). In pass 4 load the existing scene without cycling it away. Only sample A. Never sample the scene while writing the same attachment. Preserve destination alpha.
- A and B can be reused for both chains. Two enabled effects take eight passes in this simple design. Their inputs differ, so sharing a single blurred image would make the entire world glow. If the second chain exceeds the budget, compare a packed scalar glow approximation against colored lights or reduce the number of levels. Do not assume two chains are free.

**Foreground policy.** For the first trial, accept a blurred held item only in menu mode or where a game explicitly allows it. A guaranteed sharp item during gameplay requires a separately composited foreground or a protection mask, with MSAA and depth-ordering tests. Keep the HUD after every world filter. If a pause screen truly freezes the world, filter once and reuse until the view, scene, profile or resolution changes. Never freeze a live multiplayer scene by accident.

## Cast shadows that move with the sun

Start with one **1024 × 1024 single-sample depth map spanning 64 m across** in light space. That is 6.25 cm per texel, about 5.33 texels across a one-third-metre cell before projection. The footprint is a trial setting. Test a 512 map on smaller budgets. Use a stable orthographic light view, snap the center to texels and fade visibility back to fully lit near coverage edges. Keep depth limits tight and bound the caster search toward the sun. [Microsoft's shadow map guidance](https://learn.microsoft.com/en-us/windows/win32/dxtecharts/common-techniques-to-improve-shadow-depth-maps) explains the competing risks of self-shadow speckles and visibly detached shadows.

- Create a dedicated depth target with sampler usage and store its contents. Check [format and usage support](https://wiki.libsdl.org/SDL3/SDL_GPUTextureSupportsFormat) and [comparison sampling](https://wiki.libsdl.org/SDL3/SDL_GPUSamplerCreateInfo). Try a single comparison first, then a small [percentage-closer filter](https://developer.nvidia.com/gpugems/gpugems/part-ii-lighting-and-shadows/chapter-11-shadow-map-antialiasing) that averages visibility comparisons for softer edges. Out-of-bounds receivers are lit. Tune slope bias using thin rails and touching cubes.
- Start with opaque published ranges from [the active terrain layer](../engine/src/render.cpp#L1373). Cull against light coverage, including off-camera occluders. Camera-visible ranges alone miss trees behind the player. Skip water, sky, particles, projected models, UI, unpublished replacements and the distant shell. Do not force terrain streaming or query gameplay occupancy to fill missing casters.
- [BitTitan's arena](../games/bittitan/capture.cpp#L84) can be one large range. [During a wall run](../games/bittitan/visuals.cpp#L1032) it can move into the rotated dynamic batch with a transformed sun. Static-only shadows can disappear there. Require explicit opaque caster ranges for this path and actors before enabling this preset in play. Submitting the entire dynamic list could turn emissive and decorative triangles into phantom occluders.
- In [scene.frag](../engine/shaders/scene.frag) and [scene.metal](../engine/shaders/scene.metal), multiply only the daylight key by `mix(1, visibility, strength)` before conversion to display color. Preserve ambient fill, baked contacts, lamps, spotlight, fog and emissions. Skip shadow sampling where the result cannot contribute. Keep special water paths unchanged in the first native pilot.
- Birch mixes fixed and time-varying sun directions while the day cycle fades. Use the matching sun for each steady state. For a one-map pilot, fade shadow strength to zero at the midpoint, switch directions there, then fade back up on the other lighting term. Never let a map from one sun occlude the other. In a fully enclosed scene without sun receivers, skip the map. In a mixed view, preserve outdoor shadows visible from the cave.
- Rebuild the active map every lit frame first. Only cache after measurement. A correct cache must account for sun, snapped bounds, layer, edits, publication, eviction and moving casters. Consider cascades only if the local fade is conspicuous during flight. Defer point-light shadows until one indoor example justifies their cost.

**Banded light** can run independently. Smoothly blend the direct diffuse response toward a few thresholds, then apply visibility. Leave ambient illumination and local lights continuous. A flat voxel face already has a constant normal, so check sloping roofs and actors as well as cubes. If the priority is stylized silhouettes, outlines may do more than bands.

## Distance blur, outlines and other blending

First try a **distance mask** if the only need is soft scenery beyond a focus range. Have geometry write a weight between zero and one to an optional second color output, using view-space metres independent of player haze. [The current vertex distance](../engine/shaders/scene.vert) is multiplied by haze scale and uses negative presentation tags. With haze off it cannot distinguish near from far. Resolve the mask with the scene, then use `amount = soft + (1 - soft) * farStrength * mask` in the final blend. Softness and distance blur can share the same full-color filter.

A mask needs a compatible attachment on every participating scene pipeline. Test R8 support for both [format and sample count](https://wiki.libsdl.org/SDL3/SDL_GPUTextureSupportsSampleCount), use zero for held items, define the sky weight and handle transparent water explicitly. Disable the optional feature on incompatible devices without silently lowering MSAA. Edge pixels can still pull a nearby object's color into the background. Test thin branches in motion. If leakage is visible, use depth-aware filtering or keep it to staged shots. [Practical post-process depth of field](https://developer.nvidia.com/gpugems/gpugems3/part-iv-image-effects/chapter-28-practical-post-process-depth-field) describes the limits of a single blurred background.

For **ink outlines**, a color edge detector can mistake tile details and bright lamps for geometry. If outlines and focus are both important, compare the mask approach with an explicit linear-depth output or single-sample geometry pass. A distance weight cannot recover silhouettes within a constant-focus zone. Treat additional normal data, translucent surfaces and MSAA edges as separate decisions. Do not introduce a full set of geometry buffers just to blur a menu.

Other useful interpretations of blending have different owners. For grass fading into soil, author adjacent material IDs and transition weights in the terrain mesh, then blend pigment before lighting. For soft particles against a wall, use a true scene-depth difference. For a change of region, interpolate the effect strengths once per view. A camera-wide blend cannot keep a sunny field sharp through a doorway while only the cave beyond it glows. That needs a spatial mask.

## Cost model and stop conditions

These are **nominal extra texture sizes**, in MiB. Excludes alignment, in-flight copies, temporary allocation during resize, sampler and pipeline storage, caster draws and bandwidth. The optional mask column is incremental to the other columns.

| Resolution | Blur and/or bloom scratch | Scratch plus one D32 1024² shadow map | Additional R8 mask with 4× MSAA and resolve |
| --- | ---: | ---: | ---: |
| 1440 × 900 | 1.54 | 5.54 | 6.18 |
| 1920 × 1080 | 2.47 | 6.47 | 9.89 |
| 2560 × 1440 | 4.39 | 8.39 | 17.58 |
| 3840 × 2160 | 9.89 | 13.89 | 39.55 |

At 1080p the trial kernel issues about 6.87 million sampling instructions for softness or 8.42 million for glow, before shadow reads. These are arithmetic estimates for even dimensions with bilinear filtering. They exclude destination blending and do not predict GPU milliseconds. The mask alone can outweigh the entire first pilot's extra textures. Prioritize color effects and sun shadows before committing to a mask.

<details>
<summary>Reproduce the estimates and the one-pixel threshold check with Node.js</summary>

```js
const mib = n => (n/1048576).toFixed(2);
for (const [w,h] of [[1440,900],[1920,1080],[2560,1440],[3840,2160]]) {
  const pixels = w*h;
  const half = Math.ceil(w/2)*Math.ceil(h/2);
  const quarter = Math.ceil(w/4)*Math.ceil(h/4);
  const scratch = 4*(half+quarter);
  const blur = half + quarter + 8*half + pixels;
  const glow = blur + 3*half;
  console.log(w,h,mib(scratch),mib(scratch+1024*1024*4),
              mib(5*pixels),blur,glow);
}
const smooth = x => {x=Math.max(0,Math.min(1,x)); return x*x*(3-2*x)};
const seed = x => x*smooth((x-.69)/.20);
console.log('threshold before / after averaging',seed(1)/4,seed(.25));
console.log('texel cm',100*64/1024,'texels per 1/3 m cell',1024/(64*3));
```
</details>

### Before enabling any game preset

1. Reuse the [unchanged-frame gate](BIRCH_SURFACE_STYLE_RESEARCH.md#compatibility-is-the-first-acceptance-gate) for absent, zero and reset settings. Test the original path after an active zone. Verify no new draws or required allocations for a never-enabled game. Exercise failed resource creation, odd resizes, MSAA changes and the original Fabric launch. Prepare replacement resources transactionally as [Birch does today](../engine/src/render.cpp#L846).
2. Extend [render tests](../tests/render_tests.cpp#L702) with an off-camera caster, changing sun angle, contact edges, an unlit cave lamp, an emissive dot, a thin foreground object, water and a sharp HUD. Test each effect alone and in combination. Check uniform fields stay uniform under blur, the light spreads to neighboring pixels, and scene alpha and opaque UI pixels remain unchanged.
3. Run [the Windows GPU checks](DEVELOPMENT.md#5-shader-and-gpu-checks), then compare matched cameras in Mountain Vista flight, Cavern outdoors → cave → outdoors and a BitTitan wall run. Verify Metal separately. Check the actual packaged shader files and both screenshot and display paths.
4. Alternate baseline, off, shadows only, glow only, blur only and combined for at least five warmed runs per route. Record revision, commands, GPU, driver, resolution, MSAA, effective features, GPU pass timings, caster counts, memory and F6 p95/p99 and worst frames. Include first activation and zone transitions separately. Keep player quality caps independent from authored strengths. If a route misses its target, measure which effect dominates before reducing resolution, range or filter levels. F6 measures CPU-side phases and waits, so it cannot certify GPU cost.
