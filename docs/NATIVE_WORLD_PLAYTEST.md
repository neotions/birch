# Native World playtest

The first native fixture starts at a crossroads and walks out and back along one
road. It validates streamed collision residency and coefficient-driven garden
growth without starting a renderer or changing the Fabric course.

## Code boundaries

- `birch/chunk_streamer.hpp`: selects nearby 32-voxel horizontal columns, assigns
  tickets, and tells the runtime which admitted columns to retire. It owns no
  worker, mesh, physics or SDL resource. A ticket is valid only with the
  streamer instance that issued it; cancel or drain that instance's jobs before
  replacing it.
- `birch/garden.hpp`: one species, a shared fixed-point growth coefficient row
  and two watering zones. Watering settles previous conditions first. Advancing
  by one large interval produces the same result as advancing by small ones,
  provided the same events arrive in order.
- `tests/crossroads_tests.cpp`: short native Jolt walk over prebuilt Birch
  geometry, with colliders removed and installed at column boundaries. This
  fixture does not demonstrate asynchronous generation or rendering.

After configuring and building the native preset, run the two suites with
`ctest --preset <preset> -R "streaming|crossroads" --output-on-failure`. For an
existing custom build, use `ctest --test-dir <build-directory> -C Release -R
"streaming|crossroads" --output-on-failure`.

## Next integration

Keep the 1,024 × 1,024 × 128 world bounds, but prove a small rendered World scene
first. Keep materials and meshing in the builder, bound the number of dispatched
jobs and result bytes, and prepare the adjoining column before the player can
enter it. Do not call Fabric's `Renderer::set_world` every time a column arrives:
it uploads the entire terrain and waits for the GPU to idle. Add incremental GPU
mesh ownership and bounded commits before profiling a graphics walk. Measure
streaming time separately from renderer frame time on Windows. Keep the browser
prototype and Fabric course unchanged.
