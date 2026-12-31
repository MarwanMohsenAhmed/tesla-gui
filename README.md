# vitro — Liquid Glass GUI for Blood (v0.2.1: Instanced Bounding-Box Renderer + Draggable Water-Droplet Merge/Split)

Native Liquid Glass UI engine for the [Blood](https://github.com/blood-lang/blood) programming language, targeting **Windows (Vulkan default / D3D12 optional)** and **Linux (Vulkan)**, inspired by Apple's Liquid Glass design language.

## What's New in v0.2.1 (Urgent Perf + Droplet Merge/Split Fix Round)

- **Fix 1 — Instanced Bounding-Box Renderer (`native/shaders.h`, `native/vitro_host.c`):**
  - Replaced fullscreen per-pixel loops over all pills, rects, and glyphs with a single consolidated composite pass:
    1. `WGSL_SCENE_BLIT` — copies cached `T_scene` in 1 triangle.
    2. `WGSL_GLASS_INSTANCED` (`vs_instanced` / `fs_instanced`) — 1 tight instanced quad per standalone glass surface (zero loop in fragment shader).
    3. `WGSL_GLASS_INSTANCED` (`vs_group` / `fs_group`) — 1 tight union bounding-box quad covering only the joinable water-droplet group.
    4. `WGSL_UI_RECT_INSTANCED` (`vs_rect` / `fs_rect`) — 1 instanced quad per UI rect (zero loop).
    5. `WGSL_UI_RECT_INSTANCED` (`vs_glyph` / `fs_glyph`) — 1 instanced quad per glyph (zero loop, eliminating ~400M per-frame loop iterations on 720p/1080p).
  - **Default Backend on Windows:** Restored to **Vulkan first** (`auto` -> Vulkan, with D3D12 fallback); pass `--backend d3d12` or `VITRO_BACKEND=d3d12` for side-by-side D3D12 benchmarking.
- **Fix 2 — Draggable Water-Droplet Merge & Split (`src/button.blood`, `src/main.blood`):**
  - Top 4 joinable `GlassButton`s (`Capture`, `Tune`, `Magic`, `Pulse`) are individually draggable with Apple `DragFollow` `Spring2D` physics and velocity continuity (zero teleporting).
  - Pull a button away to watch the smooth-min (`smin_poly`) liquid neck stretch organically with zero internal seam, then snap cleanly into a standalone glass pill when pulled past `88 px`.
  - Release near siblings (`<= 78 px`) to magnetically spring-merge back into the container row (auto-reordering by X).

## Build & Run

**Pinned Toolchain:** `blood 0.0.28` (`#de7e0ab5`).
**External Download:** `wgpu-native v29.0.1.1` (`wgpu-windows-x86_64-msvc-release.zip` = **16.3 MB**).

### Windows (PowerShell)
```powershell
.\build-windows.ps1
.\target\vitro_spike.exe                     # Default: auto (Vulkan first on Windows)
.\target\vitro_spike.exe --backend vulkan    # Explicit Vulkan
.\target\vitro_spike.exe --backend d3d12     # Explicit Direct3D 12 (for A/B comparison)
.\target\vitro_spike.exe --headless --out snapshots
```

### Linux (Headless Vulkan Verification)
```bash
./build-linux.sh
LD_LIBRARY_PATH="$PWD/vendor/wgpu/lib" ./target/vitro_spike --headless --out snapshots --dump-layout snapshots/layout.json
```

### Controls
- **Drag top 4 buttons (`Capture`, `Tune`, `Magic`, `Pulse`):** Stretch liquid droplet neck, split apart, or merge back together.
- **Click any button / drag bottom `LIQUID GLASS` pill / adjust Inspector sliders.**
- **`[Tab]`:** Focus ring cycling | **`[Space]`/`[Enter]`:** Press focused button | **`[L]`:** Toggle spinner | **`[R]`:** Regular/Clear | **`[0]`:** Reset & re-dock droplets | **`[S]`:** Save verified PNG.

## Damage Tracking & Zero-GPU Idle Mode (v0.2.1)
- **Scene-Hash Damage Tracking (`native/vitro_host.c`)**: Every interactive frame computes a 64-bit FNV-1a hash over all active glass pills, UI rects, and glyphs. Once both swapchain backbuffers have presented an identical static state (`settled_presents >= 2`), `vitro_host_render_frame` submits **zero** WebGPU buffer writes, **zero** command encoders, and **zero** `wgpuSurfacePresent` calls, sleeping on Windows via `MsgWaitForMultipleObjects(..., 50ms, QS_ALLINPUT)` for <1 ms wake-up on any mouse, keyboard, resize, or `WM_PAINT` event.
- **Static-Scene Ready**: The `Sync [L]` loading spinner starts paused (`loading = false`) in interactive mode so the scene settles to `IDLE (0 GPU)` within ~2 frames of inactivity. Click `Sync [L]` or press `L` to toggle continuous animation on/off.
- **Measured Linux `llvmpipe` 1080p Speedup (29 cached frames, 12 pills)**:
  - Before (v0.2.0 fullscreen per-pixel loops): `p50 = 7467.88 ms`, `p95 = 7703.84 ms` (`0.13 FPS`)
  - After (v0.2.1 instanced bounding-box + union group quad): `p50 = 28.06 ms`, `p95 = 31.28 ms` (`35.64 FPS`) — **266x faster** on the exact same software rasterizer.
