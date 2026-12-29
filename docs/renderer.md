# How Birch renders a frame

A harbor lamp in BitTitan can glow across the bay without lighting the pavement
under it. The two effects take different paths through Birch. Following both
is a way to learn where CPU work ends, what runs on the GPU, and which pixels
a shader can change.

Open [`Renderer::draw`](../engine/src/render.cpp#L1692) alongside this guide.
It records one frame. [`Renderer::Impl`](../engine/src/render.cpp#L601) keeps the
device, buffers, textures and pipelines alive between frames. The public
[renderer interface](../engine/include/birch/render.hpp) exposes camera and
geometry inputs. The game and world retain ownership of simulation state.

## Follow the lamp

1. **Choose the lights on the CPU.** In BitTitan's
   [`harbor_lights`](../games/bittitan/visuals.cpp#L3612), nearby fixtures
   compete for eight slots. The score is `radius² / (distance² + 3)`. A better
   candidate replaces the weakest slot. This gives the camera a short list
   without sorting the whole city.
2. **Draw the visible glow.** The same function separately builds translucent
   triangles for visible panes and bulbs. A lamp can lose the ranking and
   still have a visible glow. [`present`](../games/bittitan/visuals.cpp#L4306)
   selects a terrain layer and passes that geometry and the camera to Birch.
   The [Birch world host](../app/world_host.cpp#L2875) uses the same renderer.
3. **Shade a surface on the GPU.** [`Renderer::draw`](../engine/src/render.cpp#L1933)
   packs valid lamps into two parallel arrays. In
   [`pointDiffuse`](../engine/shaders/scene.frag#L46), a fragment outside a
   lamp's radius gets zero contribution. Inside, the contribution depends on
   distance and the angle between the surface normal and the lamp direction.
   Outdoor surfaces only consider lamps marked `worldSpace`.
4. **Spread brightness in screen space.** With [bloom](#how-bloom-works)
   enabled, bright pixels can lighten neighboring pixels. The filter reads
   the finished image. It has no knowledge of which lamp produced a pixel.

## One frame in order

A **command buffer** holds instructions that the CPU records for later GPU
execution. A **render pass** groups draws that use the same output textures
(attachments). Within a pass, a **pipeline** specifies the shaders, vertex
layout, depth test and blending rules. Changing from packed terrain to a
dynamic character switches pipelines inside the same scene pass.

```mermaid
flowchart TD
    A["Acquire a command buffer and window image if present"] --> B["Upload this frame's vertices"]
    B --> C["Optional camera depth map"]
    C --> D["Optional sun shadow map"]
    D --> E["Draw sky, clouds and opaque geometry"]
    E --> F["Behind-water geometry, water, translucency, foreground"]
    F --> G["End scene pass and resolve MSAA if enabled"]
    G --> H["Optional bloom, blur and outlines"]
    H --> I["Optional menu backdrop and panel blur"]
    I --> J["Draw UI into color"]
    J --> K{"Window?"}
    K -->|Yes| L["Blit color to swapchain and submit"]
    K -->|No| M["Submit with a fence and keep color offscreen"]
```

Read the arrows as recording order. The CPU can submit work while the GPU
is still processing earlier commands. The **swapchain** supplies images to
present in the window. A minimized window can yield no image, in which case
`draw` submits the empty command buffer and returns early.

The scene uses a single-sample RGBA texture called `i.color`. With multisample
anti-aliasing (MSAA), the scene first draws into `i.sceneSamples`. At pass end,
the GPU combines the samples into one color per pixel in `i.color`. Filters,
the UI, the window copy and [`capture`](../engine/src/render.cpp#L2142) all
use this same texture. The UI comes last so the crosshair and text stay sharp.

## From three vertices to a pixel

Pick the scene draw after [the packed terrain draws](../engine/src/render.cpp#L1995).
The first six vertices in the dynamic buffer form the sky quad. If the caller
supplies one triangle, the scene draw reads vertices 6, 7 and 8.

```mermaid
flowchart LR
    A["Vertex buffer"] --> B["scene.vert"]
    U["Frame uniforms"] --> B
    B --> C["Rasterize triangle"]
    C --> D["scene.frag"]
    T["Textures and lighting"] --> D
    D --> E["Depth and blending"]
    E --> F["Scene color"]
```

- **Vertex work.** [`scene.vert`](../engine/shaders/scene.vert) multiplies
  each position by the view-projection matrix. It also passes world position,
  normal, color and the vector to the eye to the rasterizer.
- **Rasterization.** The GPU determines which samples the triangle covers.
  It interpolates attributes across the triangle. The texture layer is marked
  `flat` because a layer ID must stay an integer shared by the face.
- **Fragment work.** [`scene.frag::main`](../engine/shaders/scene.frag#L268)
  chooses a shading path. World geometry carries a haze-scaled distance.
  Negative values select projected geometry, sky, font coverage or clouds.
  The world path handles emissive surfaces and water before ordinary lighting.
- **Visibility and blending.** The diagram shows the logical result. Hardware
  can reject hidden fragments early. Opaque surfaces write depth. Translucent
  geometry tests against that depth and leaves it unchanged. Submission order
  matters when translucent layers overlap. Birch draws submerged details before
  water and the remaining translucent geometry afterward.

### What the shaders expect in memory

[`pipeline`](../engine/src/render.cpp#L1106) tells the GPU how to interpret
each vertex. Both layouts feed the same three shader input locations.
The stride is the number of bytes from one vertex to the next.

| Location | Dynamic and `set_world` geometry | Streamed terrain and distant patches |
| --- | --- | --- |
| 0 · position | Three floats | Three floats |
| 1 · normal | Three floats plus a fourth read overlapping red | Four signed normalized bytes |
| 2 · color | Four floats | Four unsigned normalized bytes |
| Stride | 40 bytes | 20 bytes |

For a textured face, [`encode_voxel_face`](../engine/include/birch/draw_vertex.hpp)
temporarily encodes the layer and occlusion in the normal's length.
[`pack_terrain_vertex`](../engine/src/render.cpp#L90) separates them. Layer 5
becomes a signed byte of −5. Vertex fetch converts it to −5/127, and the
vertex shader recovers 5 by multiplying by −127 and rounding. The XYZ length
still carries occlusion. For an unpacked vertex, the fourth component reads
a nonnegative red value, which decodes to layer zero.

**Uniforms** supply values shared by a draw. The vertex and fragment stages
each have their own slot 0. The [C++ layout assertions](../engine/src/render.cpp#L115)
check the sizes and offsets copied into those slots. For scene draws, vertex
slot 0 holds `FrameUniforms`. The lighting variant also uses fragment slot 0
for `SceneFragmentUniforms`. [`bind_atlas`](../engine/src/render.cpp#L1092)
binds font coverage, voxel tiles and, for the shadow variant, a comparison
sampler for the sun map. Vulkan also binds the local shadow atlas at slot 3. When changing an input, check the C++ layout, the
shader resource counts and both the GLSL and Metal declarations together.

## Depth textures and shadow views

A depth texture records which surface is closest from a particular viewpoint.
Check the projection, clear value and comparison together when investigating
missing surfaces. [`drawDepth`](../engine/src/render.cpp#L1818) creates the
optional views before the scene pass.

| View | Clear and comparison | Who reads it |
| --- | --- | --- |
| Main camera | 0, greater wins | Scene depth test. Reversed Z gives distant surfaces more precision in floating point. |
| Camera for effects | 1, less wins | Contact occlusion, scattering, distance blur and outlines share one depth per pixel. |
| Orthographic sun | 1, less wins | [`directVisibility`](../engine/shaders/scene.frag#L73) compares the receiver with nine nearby shadow samples. |
| Local light atlas on Vulkan | 1, less wins | Up to 13 perspective views share one depth atlas. Surface and air visibility use the same projection and comparison. |

The main attachment can be multisampled and is discarded after the scene.
The optional maps use [a depth-only fragment shader](../engine/shaders/graphics_depth.frag)
that discards translucent and emissive world fragments. A caster behind the
camera can still shadow a visible wall, so the sun pass uses its own frustum
and the game's explicit caster ranges for dynamic geometry.

When a game supplies a projected foreground model, such as a held weapon,
Birch maps the world into depth 0–0.5 and the model into 0.51–1. The model
can occlude itself and stays in front of the world. The camera map for
effects puts opaque foreground at depth zero to suppress contact occlusion,
distance blur and outlines there. The HUD has its own pass with no depth attachment.

`GraphicsProfile::contactOcclusion` enables a depth composite after MSAA
resolve and before bloom. Operation 5 reconstructs the visible surface from
forward depth and focal length. Sixteen samples estimate how much nearby
geometry lies above that surface within 85 cm. The effect fades from 30 to
55 metres. It darkens resolved RGB, including any translucent color over
the receiver. Off-screen and hidden surfaces cannot contribute. A missing
depth target or shader disables the depth effects for that frame.

`highResolutionShadows` requests 2048² instead of 1024² for the same 64 m
sun projection. Snapping and receiver bias follow the allocated texel size.
If the larger allocation fails, the renderer attempts the standard map and
reports the actual selection through `graphics_status()`. The optional
`sunMapOverride` requests 4096² over 96 m or 8192² over 128 m. On these
maps, 25 surface comparisons replace the original nine. A supersampled
scene resolves to the drawable before post-processing and UI. At 400% the
two linear reductions cover all sixteen source pixels per display pixel.

On Vulkan, [scattering](../engine/shaders/scattering.frag) integrates light
along the camera ray after contact shading. It stops at scene depth or the
requested range. A depth-only water variant includes packed surfaces and
the host's marked prefix of the translucent stream, leaving spray and rain
out of the depth map. The resolve rejects samples across depth discontinuities
and preserves scene alpha. [Graphics audit and measurements](GRAPHICS_0_8_1.md)
covers selection, presets and fallbacks.

## How terrain reaches the GPU

A **transfer buffer** is memory the CPU can map to write data for a GPU copy.
A **fence** lets the CPU learn when submitted GPU work has finished. The
distinction between publishing a column and reusing its transfer memory is
important when uploads span several frames.

```mermaid
sequenceDiagram
    participant Owner as Renderer thread
    participant Pool as Transfer slots
    participant GPU as GPU queue
    Owner->>Owner: Allocate a replacement column
    loop Each mesh section
        Owner->>Pool: Choose next small or large slot
        opt Slot has a previous upload
            Owner->>GPU: Wait for that slot's fence
            GPU-->>Owner: Previous copy complete
        end
        Owner->>Pool: Pack vertices into mapped memory and unmap
        Owner->>GPU: Submit copy at the section byte offset
        Owner->>Pool: Save the submission fence
    end
    Owner->>Owner: Publish complete replacement and retire old buffer
    Owner->>GPU: Submit draws using the new ranges
```

- **Streaming.** [`upload_terrain`](../engine/src/render.cpp#L1358) uses
  separate rings for small and large copies. Queue order puts submitted copies
  ahead of later draws. A CPU wait is needed when reusing a busy slot because
  the GPU may still be reading its bytes. The destination stays the same
  across sections so a later copy preserves earlier sections.
- **Visibility.** [Terrain staging](../engine/src/terrain_visual_stage.inl)
  keeps the old column drawable during an edit. Both allocations count
  against the budget until publication or cancellation. At draw time,
  [`draw_ranges`](../engine/src/render.cpp#L726) skips sections entirely
  outside the view. Visibility has no effect on collision or world queries.
- **Per-frame geometry.** The sky, scene, effects, foreground and UI share a
  different buffer. Each frame replaces its entire used range, so SDL can
  cycle to fresh backing memory while older frames finish. The older
  [`set_world`](../engine/src/render.cpp#L1596) path instead uploads a
  complete mesh and explicitly waits for the device before adopting it.

## How bloom works

Start at [the bloom branch](../engine/src/render.cpp#L2044), then follow
[`run_filter`](../engine/src/render.cpp#L1014) into
[`filter_pass`](../engine/src/render.cpp#L964). Each call draws one oversized
triangle generated by [`graphics.vert`](../engine/shaders/graphics.vert).
The rasterizer supplies texture coordinates across the output. The GPU runs
[`graphics.frag`](../engine/shaders/graphics.frag#L42) with the same
`settings.x` operation for every fragment of that draw.

If you have written compute kernels, picture a grid of output pixels.
Here, drawing the triangle creates the fragment invocations. Birch uses
graphics pipelines for these filters. There is no compute dispatch or
explicit workgroup size in this path.

```mermaid
flowchart TD
    A["Scene color · 1920 × 1080"] -->|"0 · threshold then average"| B["Half · 960 × 540"]
    B -->|"0 · average"| C["Quarter · 480 × 270"]
    C -->|"1 · nine samples per output"| D["Reuse half · 960 × 540"]
    D -->|"3 · bloom strength"| E["Screen blend into scene color"]
    A -->|"Preserve original destination"| E
```

For this example, the [blur operation](../engine/shaders/graphics.frag#L50)
produces 960 × 540 outputs. Each uses nine linearly filtered samples of the
**quarter-size source**. The sample offsets therefore divide by 480 and 270.
The center has weight 4, each axial neighbor 2 and each diagonal 1. Dividing
by 16 keeps a uniform patch unchanged. That is 4,665,600 logical texture
samples for this pass. Cache reuse and texture filtering determine the
actual memory traffic.

The final draw samples the blurred image. The blend hardware combines it
with the existing scene using `src + dst * (1 - src)` per color channel.
This lets the shader avoid sampling the texture it is writing. Soft blend
and distance blur run their own shared chain without the brightness threshold
and use operation 2. Outlines use operation 4 and the camera depth map.

## Try it in the checkout

On Windows, [CMake](../CMakeLists.txt#L173) uses `BIRCH_GLSLANG` to compile
GLSL into SPIR-V for SDL's Vulkan backend. Without a compiler it can use
shipped binaries, so check the cache if an edit seems to have no effect.
macOS uses the matching entry points in [`scene.metal`](../engine/shaders/scene.metal).
Keep both implementations in sync.

From the repository root in a configured Windows checkout with tests enabled,
build and run the focused [pixel tests](../tests/render_tests.cpp#L73).

```powershell
Select-String -Path build/windows-release/CMakeCache.txt -Pattern '^BIRCH_GLSLANG:'
& .tools/python/cmake/data/bin/cmake.exe --build --preset windows-release --parallel 1 --target render_tests
& build/windows-release/Release/render_tests.exe engine/shaders build/windows-release/renderer-guide --graphics
```

BitTitan loads its [own copies of the shared shaders](../games/bittitan/CMakeLists.txt#L34).
If you already have the game built, refresh those copies after a shader edit
and start a new session from PowerShell.

```powershell
& .tools/python/cmake/data/bin/cmake.exe --build --preset windows-release --parallel 1 --target bittitan_assets
$env:BIRCH_GRAPHICS_LAB = '1'
& build/windows-release/Release/bittitan.exe
```

Press **F12** and change **Bloom** on a scene with a bright light.
Compare the requested and active settings. Some maps set their own values.
See [Graphics lab](DEVELOPMENT.md#graphics-lab) for controls and
[Shader and GPU checks](DEVELOPMENT.md#5-shader-and-gpu-checks) for the wider regression.

**First exercise.** Predict how removing the four diagonal samples would
change a small bright spot. Pick new weights that preserve a constant input,
then compare the same camera before and after. Check the glow around the
emitter, the sharp HUD and the scene alpha. A smaller sample count is a
hypothesis about performance. F6 measures CPU phases and waits. To claim a GPU
speedup, compare GPU timings for the same pass at the same resolution and
settings, keeping synchronous screenshot readback outside the measurement.
