# Birch 0.4.5.2 Alpha: Anti-aliasing

**Esc > Anti-aliasing** (F2 while paused) is a global video preference. Choose **Off**, **2x MSAA**, or **4x MSAA** (default). It applies without restarting and is stored for all native playtest worlds. F3 shows the active mode; the menu also reports when the device falls back. The shared renderer chooses the highest supported scene color and depth sample count at or below the requested count. Changing the setting swaps to matching render targets and pipelines together.

The scene now includes a screen-space foreground for visible held objects such as the shovel. It is anti-aliased along with terrain, fixtures and entities. The HUD, text, menus and crosshair are drawn after the resolve at normal pixel resolution. This changes edge coverage, not voxel geometry or resolution.

The shovel now requires a solid terrain block behind the targeted placement face. Foliage may still be visible and targetable, but it cannot support a placed block. A rejected placement retains the carried material and durability.

## Reproduce a visual comparison

In the same Windows Release build, run the fixed Lab camera with the actual equipped shovel and compare settings. This is a scripted native capture, not a manual playtest.

```powershell
$env:SDL_VIDEODRIVER = 'offscreen'
$exe = '.\build\windows-release\Release\world_playtest.exe'
foreach ($mode in '0', '2', '4') {
    $env:BIRCH_MSAA = $mode
    & $exe --capture-lab shovel --audio-off --capture "build/windows-release/render-captures/Release/lab-shovel-msaa-$mode.bmp"
}
Remove-Item Env:BIRCH_MSAA, Env:SDL_VIDEODRIVER
```

The override is process-local and does not write preferences. MSAA scales color/depth attachment storage and bandwidth with the sample count. It is not a temporal filter, and it does not eliminate every source of motion shimmer.

## Windows verification

The Windows Release suite passed 143/143 on the Radeon RX 5700 XT. The native GPU test changed modes on one renderer, verified quarter/half/three-quarter edge coverage at 4x, then restored a byte-identical Off frame. Its HUD pixels were unchanged across modes. Matched 1280x800 Laboratory captures confirmed smoother blade, handle and floor edges. The actual Lush Cave clearance and the Mini birch-leaf-versus-stone placement both passed through the real Jolt/terrain pipeline.

In two interleaved stationary 1280x800 offscreen Lab runs per mode (last 200 of 500 frames), median frame-loop time was 0.205-0.206 ms at 2x and 0.224-0.225 ms at 4x. This is the instrumented offscreen Lab loop, not GPU timestamp data or an interactive frame-rate estimate.
