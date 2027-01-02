# Vitro (`tesla-gui`) — v0.10.0

GPU-accelerated Liquid Glass & Solid UI component library written in **Blood** (`v0.0.28`) with a zero-fork multi-platform WebGPU host across **Windows** (`Vulkan` / `D3D12`), **Linux** (`Wayland` + `X11`, `Vulkan`), **macOS** (`Cocoa` + `CAMetalLayer`, `Metal`), and **Web** (`WASM32` + Browser WebGPU).

## Multi-Platform Support (v0.10.0)

- **100% Zero-Fork UI & Shaders**: `packages/vitro_basic`, `packages/vitro_basic_glass`, `packages/vitro_solid`, the 12 component modules of `packages/vitro_ui`, and all 5 canonical WGSL shaders (`packages/vitro_host/shaders/*.wgsl`) run unchanged on Windows, Linux, macOS, and Web.
- **Platform Abstraction Layer (PAL)**: `packages/vitro_host/native/vitro_core.c` pairs with thin per-OS backends (`vitro_platform_win32.c`, `vitro_platform_linux.c`, `vitro_platform_macos.m`, and `vitro_platform_web.c` + `web/vitro_web_host.js`).
- **Standardized `wgpu-native` Vendor Layout (`v29.0.1.1`)**: Reproducible per-OS/arch binaries with pinned SHA-256 checksums (`windows-x86_64`, `linux-x86_64`, `linux-aarch64`, `macos-arm64`, `macos-x86_64`) managed by `scripts/fetch_wgpu_native.py`.
- **Cross-Platform CI Matrix**: Automated GitHub Actions pipeline in `.github/workflows/ci-multiplatform.yml` covering preflight/shader parity, Windows (D3D12/Vulkan), Linux (Lavapipe headless + Wayland/X11), macOS (`arm64` Metal), and Web (WASM + Playwright headless Chromium WebGPU).
- **Platform Documentation**:
  - Multi-platform prerequisites, build commands, environment variables (`VITRO_BACKEND`, `VITRO_RENDER_MODE`, `VITRO_FPS_CAP`, `VITRO_LINUX_DISPLAY`), and platform nuances: [`docs/platforms.md`](docs/platforms.md)
  - Vendor layout & SHA-256 verification: [`packages/vitro_host/vendor/wgpu/README.md`](packages/vitro_host/vendor/wgpu/README.md)
  - Shared WGSL & WebGPU spec conformance: [`packages/vitro_host/shaders/WEBGPU_CONFORMANCE.md`](packages/vitro_host/shaders/WEBGPU_CONFORMANCE.md)
  - Web host & WASM32 build guide: [`packages/vitro_host/web/README.md`](packages/vitro_host/web/README.md)

## What's New in v0.9.1 (0% Idle GPU + Spatial Tile-Hash Damage + Analytical SDF Shaders)
- **True 0% GPU Idle Fix (`src/main.blood`, `native/vitro_host.c`)**:
  - Fixed a self-invalidating status bar feedback loop where `stats.scene_rebuilt` (`Backdrop Cached` / `Damage Scissor` / `Idle 0 GPU`) and `hud_fps`/`p50`/`p95` telemetry were fed back into the hashed frame, preventing `settled_presents` from ever reaching `3` and blocking `MsgWaitForMultipleObjects` idle sleep.
  - Short-circuited zero-diff interactive frames (`dmg == -1`) so settling backbuffers only blit the cached `offscreen_tex → swap_view` without re-uploading buffers or re-running the composite pass.
  - Gated `hud_tick` updates to active rendered frames (`stats.scene_rebuilt >= 0`) so idle stays asleep.
  - Verified on Windows Vulkan (**AMD Radeon RX Vega 11**): idle GPU dropped from **>30% → `0.00%`**.
- **64×64 Spatial Tile-Hash Damage & Scissored `LiquidLens` (`native/vitro_host.c`)**:
  - Replaced index-based rect/glyph `memcmp` diffing (which shifted and blew up damage rects whenever hover washes, focus rings, or readouts were inserted/removed) with an order-preserving **64×64 spatial tile hash** (`tile_hash` / `prev_tile_hash`).
  - Added 2-region split damage (`y < height - 48` vs bottom status strip) and shared dirty-batch upload (`build_dirty_batches_multi`) so distant changes don't merge into a full-screen redraw.
  - Scissored active `LiquidLens` 2-pass snapshots (`ui_snap_tex` with `CopyDst` + padded `compute_lens_snap_rect()`) so active lens presses no longer force a full-screen 2-pass redraw.
  - Synthetic hover sweep GPU usage dropped from **`7.48%` → `0.00%`** (`128×64` scissor, `0/15` pills, `8/264` rects vs `1430×884` full redraw before).
- **Analytical Glass SDF Gradients & `fs_rect` Fast Path (`native/shaders.h`)**:
  - Aligned `GlassUniforms.pills` from `array<GlassPill, 48>` to `array<GlassPill, 64>` to match `VITRO_MAX_PILLS`.
  - Replaced 4× finite-difference SDF taps in `fs_instanced` and `fs_lens` with exact analytical `sd_rounded_box_grad()` and `smin_poly_g()`.
  - Collapsed `fs_group` smooth-min clusters from 2 loops (5× SDF per pill) to **1 single pass (1× SDF per pill)**.
  - Added sharp/interior fast paths in `fs_rect` to skip `length()`, `smoothstep()`, and border blending where unnecessary.

## What's New in v0.9.0 (Wallpaper Backdrop + Randomizer + Local Cache + Crossfade)
- **Runtime Wallpaper Discovery & Photo Backdrop (`src/wallpaper.blood`, `native/vitro_host.c`, `native/shaders.h`)**:
  - Discovers wallpapers at runtime from `assets/wallpapers/` (both CWD-relative and exe-relative, reading optional `manifest.json` metadata plus recursive directory scan for `.jpg`/`.jpeg`/`.png`/`.bmp`) and `<exe_dir>/wallpaper-cache/` without hard-coding repo files.
  - Decodes 4K wallpapers natively in C via single-header `native/stb_image.h` (zero external dependencies on Windows & Linux) with aspect-preserving cover-fit UVs in `WGSL_SCENE_GEN`.
  - **Photo** is now the primary studio/sandbox backdrop (`Photo | 4Q | Dusk | Light | Dark` in the Top Toolbar), keeping **4Q Quadrants** one click away; all Liquid Glass surfaces refract and frost the live wallpaper through the shared `T_scene` + Dual-Kawase `T_blur` pipeline.
- **Randomizer, Category Filter & Auto-Rotate (`src/wallpaper.blood`, `src/inspector.blood`)**:
  - Top Toolbar **`Shuffle`** button and dedicated Right Inspector **`Wall`** tab (`Node | Glass | Motion | Wall`).
  - Category filter (`All | Nature | Animals | Galaxy | Planets`), `Shuffle` (non-repeating random pick), `Next`, and `Auto-Rotate` toggle with `10s | 30s | 60s` timer intervals.
- **Local Cache & "Fetch More" (`wallpaper-cache/`)**:
  - Loads `assets/wallpapers/` first, then `<exe_dir>/wallpaper-cache/` (deduplicated by filename so repo assets take precedence and existing files are never re-downloaded).
  - **`Fetch More 4K Wallpapers`** downloads new curated 4K SFW wallpapers into `<exe_dir>/wallpaper-cache/`, validates each image with `stbi_info` before atomic promotion, updates `wallpaper-cache/cache_manifest.json`, and adds them immediately to rotation.
- **Smooth Crossfade & GPU Budget**:
  - Dual-texture (`wp_tex_a`, `wp_tex_b`) `smoothstep` crossfade inside the existing `scene_pipe` pass (zero extra GPU passes).
  - Static wallpapers never set `scene_dirty`: idle frames skip 100% of GPU work, and interactive drags hit the damage-region scissor pass (`p50 = 0.84 ms`, `29/30` partial hits at 1080p llvmpipe).

## What's New in v0.8.0 (Sandbox Canvas + Dogfooded Studio Shell + GPU Budget Optimization)
- **Interactive Sandbox Canvas (`src/sandbox.blood`)**:
  - Free-layout canvas hosting all **12 Tesla components** (`GlassSurface`, `GlassButton`, `GlassToggle`, `GlassSlider`, `SegmentedControl`, `GlassTabBar`, `TextField`, `SearchField`, `GlassStepper`, `Menu`, `Toolbar`, `NavigationSidebar`).
  - Click-to-add from Palette, drag-and-drop repositioning, selection chrome with corner handles & type badge, **Design / Preview** mode toggle, **Duplicate (`Ctrl+D`)**, **Delete (`Del`)**, and **Reset**.
  - Stable monotonic IDs (`surface_1`, `btn_1`, ...), semantic `SceneOp` validation & mutation (`apply_sandbox_op`), and pretty-printed Git-diffable `layout.json` persistence (saved via `Save` / `Ctrl+S` and auto-restored on launch).
- **Dogfooded macOS Tahoe Developer Shell (`src/inspector.blood`, `src/main.blood`)**:
  - Rebuilt the entire host chrome using Tesla's own `GlassMaterial` presets and controls: Top Glass Toolbar (`Tesla Studio`, `Design | Preview`, `Dusk | 4Q | Light | Dark` wallpapers, `Duplicate`, `Delete`, `Save`, `Shot`, `Reset`), Left Frosted Glass Sidebar (`Palette` + `Layers`), Right Frosted Glass Inspector (`Node | Glass | Motion`), and Bottom Tahoe Status Bar (live backend, FPS, `p50`/`p95`, damage mode, node count, selection).
  - Replaced legacy charcoal debug panels and ASCII labels with crisp Inter typography, SF-style vector icons, and smooth `smoothstep` adaptive glass tinting.
- **GPU Performance Budget Optimizations (`native/vitro_host.c`, `native/shaders.h`)**:
  - **Damage-Region Scissor Redraw**: Persistent offscreen composite cache (`G.offscreen_tex`), exact per-frame diff across pills/rects/glyphs, dirty-batch filtering, and `wgpuRenderPassEncoderSetScissorRect` partial composite pass.
  - **Zero-Shader Background Blit (`CopyTextureToTexture`)**: Copies cached `T_scene` directly into `G.offscreen_tex` (full frame or damage rect) via `wgpuCommandEncoderCopyTextureToTexture`, cutting full-frame blit from `9.45 ms` to `1.08 ms` (-88.6%).
  - **Shader & Pass Culling**: Tightened dynamic pill quad expansion, gated `exp()` shadow math inside `if (d > -1.0)`, added interior blur fast-path, and skipped `glass_inst_pipe`/`glass_grp_pipe`/`glass_lens_pipe` when counts are 0.
  - **1920×1080 llvmpipe Vulkan Benchmarks (v0.8.0 vs v0.7.2)**:
    - Full cached frame: **`p50 = 32.54 ms`** (`30.73 FPS`, **-21.9% vs v0.7.2 `41.65 ms`**).
    - Damage-region drag: **`p50 = 2.91 ms`** (`343.36 FPS`, **14.3× faster than v0.7.2**, `29/30` partial scissor hits).
    - Per-pass (Full): `blit=1.08 ms`, `glass=22.55 ms`, `ui_rect=10.01 ms`, `glyph=0.82 ms`.
    - Per-pass (Damage): `blit=0.04 ms`, `glass=0.42 ms`, `ui_rect=0.21 ms`, `glyph=0.09 ms`.

## What's New in v0.7.0
- **Review-8 Fixes**:
  - Repositioned `SearchField` / draggable pill so the expanded popover never overlaps the draggable pill at `1280x720` or `1920x1080`.
  - Exact sub-character horizontal scroll (`scroll_x`) in `TextField` with host-side UV glyph & rect clipping so text, caret, and selection stay pixel-aligned inside the viewport.
  - Cleared `key_shift` / `key_ctrl` on `WM_KILLFOCUS` and `WM_CAPTURECHANGED`.
  - Deduplicated `sf_global` registration in `SceneRegistry` (`73` unique nodes, `0` duplicates).
  - Real clipboard (`Ctrl+C`/`V`/`X`, Win32 `CF_UNICODETEXT` + headless fallback) and multi-step undo/redo (`Ctrl+Z`/`Y`).
  - Renamed embedded font atlas header guard to `VITRO_EMBEDDED_FONT_ATLAS_HEADER_H` (fixes `VITRO_FONT_ATLAS_H` macro collision).
  - Preserved `TextField` / `SearchField` editor state (`text`, `caret`, `selection`, `scroll_x`, `focused`, `recent`, `undo`/`redo`) across window resizes.
  - Compressed PNG golden snapshots (`~573–598 KB` each vs. `8.0 MB` raw).
- **Runtime Font Switcher**:
  - Embedded **Inter Regular** (SIL OFL 1.1) and **Noto Sans Regular** (Google Fonts, SIL OFL 1.1) in a unified `512x512` R8 alpha atlas with exact per-family advance metrics and a live `Inter | Noto Sans` toggle in the Inspector.
  - Arabic / non-Latin glyph shaping and BiDi/RTL layout remain explicitly deferred until the library stabilizes (`text_dir` architecture kept open).
- **4 New Liquid Glass Components (12 Total)**:
  - **Component #9 — `GlassStepper`** (`src/stepper.blood`): minus/plus glass capsule, spring value morph, hold-to-repeat with acceleration, min/max/step, disabled ends.
  - **Component #10 — `Menu`** (`src/menu.blood`): droplet-merging (`group_id=1`) glass popover, icon/shortcut/checkmark/submenu/separator/disabled rows, keyboard navigation (`Up`/`Down`/`Enter`/`Space`/`Esc`), outside-click dismiss with reverse droplet.
  - **Component #11 — `Toolbar`** (`src/toolbar.blood`): floating glass toolbar hosting buttons + search trigger, automatic overflow into `Menu` (`"..."`) when narrow, freedom-mode aware (`Dock`/`Stack H`/`Stack V`/`Grid`/`Free`).
  - **Component #12 — `NavigationSidebar`** (`src/sidebar.blood`): glass sidebar list with sections, badges, `LiquidLens` droplet sliding between rows via spring, and spring collapse to `54px` icon rail.

## Build & Verify

```bash
# 1. Fetch pinned wgpu-native v29.0.1.1 for your OS/arch (Windows/Linux/macOS)
python3 scripts/fetch_wgpu_native.py --target auto

# 2. Run Phase 5 release gate (zero-fork, vendor SHA-256, WGSL parity, C11 web bridge, CI YAML)
python3 scripts/verify_release_gate.py

# 3. Type-check & unit tests (Blood VM)
blood check
blood test --engine vm

# 4. Native release build & headless verification (see docs/platforms.md for Windows/macOS/Web)
blood build examples/counter --release -o vitro-counter
LD_LIBRARY_PATH="$PWD/packages/vitro_host/vendor/wgpu/lib/linux-$(uname -m)" \
  ./vitro-counter --headless --out snapshots
```
