# Birch World in a browser

**Experimental adapter; no 0.5.6 native parity claim.** The WebAssembly target
links portable native world, physics and simulation code and draws through
WebGL 2 in its own host. It is not the same SDL GPU executable, native picker,
packed-world catalog, HUD, or complete trace schema. A separate attempt to
bring the exact native demo to the browser was paused rather than rewriting
the engine. The instructions below preserve the earlier adapter and hosting
workflow, not fresh deployment or compatibility evidence.

## Build and serve

Activate Emscripten SDK 4.0.23 in a shell with CMake 3.25 or newer and Ninja on PATH. From the repository root run:

```sh
emcmake cmake -S . -B build/web -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build/web --target birch_world_web
emrun --no-browser --hostname 127.0.0.1 --port 8080 build/web/index.html
```

Open `http://127.0.0.1:8080/` for the realm picker, `?world` for Peaceful Realm, `?xtreme` for XTREME Mode, or `http://127.0.0.1:8080/?mini` for the four crossroads columns. Click **Play** to capture the mouse. Use WASD to move, Space to jump, and F to water a plant under the crosshair. Escape pauses and releases the mouse. F6 starts or downloads a CSV trace, and F7 marks a frame. The pause menu also has trace controls. Download a recording before closing the tab.

## Hosting

Serve the page and its assets from the same HTTPS origin. The document and worker scripts carry `Cross-Origin-Opener-Policy: same-origin` and `Cross-Origin-Embedder-Policy: require-corp` for the two native terrain threads. Open the demo in its own tab when an embedding page cannot provide isolation. Serve `birch.wasm` as `application/wasm`.

The Sites deployment uses a Worker to set those headers. In the Site checkout, use `node package_web_site.mjs game dist` after copying the browser release files from `build/web` into `game/` and the repository's `scripts/package_web_site.mjs` into the checkout. The Worker includes the compiled module, its browser assets, and license notices.

Hold either Shift key to sprint. The Escape overlay controls FPS visibility,
custom canvas pixel width and height, vertical field of view, frame-rate cap
and camera far distance in meters. The browser schedules animation frames and
may cap the effective rate. Collision readiness and the simulation clock use
their existing rules. V-sync configuration is deferred.
