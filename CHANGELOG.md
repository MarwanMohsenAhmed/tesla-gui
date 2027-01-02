# Changelog

All notable changes to **Vitro (`tesla-gui`)** are documented in this file.

---

## v0.10.0 — Zero-Fork Multi-Platform WebGPU Host

### Added
- **Zero-Fork Multi-Platform Support**: `packages/vitro_basic`, `packages/vitro_basic_glass`, `packages/vitro_solid`, the 12 component modules of `packages/vitro_ui`, and all 5 canonical WGSL shaders (`packages/vitro_host/shaders/*.wgsl`) run unchanged across **Windows** (`Vulkan` / `D3D12`), **Linux** (`Wayland` + `X11`, `Vulkan`), **macOS** (`Cocoa` + `CAMetalLayer`, `Metal`), and **Web** (`WASM32` + Browser WebGPU).
- **Platform Abstraction Layer (PAL)**: Split host runtime into `packages/vitro_host/native/vitro_core.c` paired with thin per-OS backends (`vitro_platform_win32.c`, `vitro_platform_linux.c`, `vitro_platform_macos.m`, and `vitro_platform_web.c` + `web/vitro_web_host.js`).
- **Non-Blocking Interactive Loop**: Factored `App.run` in `packages/vitro_ui/src/app.blood` into `App.init_interactive()`, `App.tick_interactive()`, and `App.shutdown_interactive()` so native OSes run a synchronous loop while Web drives frames via `requestAnimationFrame`.
- **Standardized `wgpu-native` Vendor Layout (`v29.0.1.1`)**: Reproducible per-OS/arch binaries with pinned SHA-256 checksums (`windows-x86_64`, `linux-x86_64`, `linux-aarch64`, `macos-arm64`, `macos-x86_64`) managed by `scripts/fetch_wgpu_native.py`.
- **Cross-Platform CI Matrix**: Automated GitHub Actions workflow in `.github/workflows/ci-multiplatform.yml` covering preflight/shader parity, Windows (D3D12/Vulkan), Linux (Lavapipe headless + Wayland/X11), macOS (`arm64` Metal), and Web (WASM + Playwright headless Chromium WebGPU).
- **Documentation Suite**: Added `docs/platforms.md`, `packages/vitro_host/shaders/WEBGPU_CONFORMANCE.md`, `packages/vitro_host/web/README.md`, `docs/README.md`, `docs/getting-started.md`, `docs/styling-and-glass.md`, and `docs/architecture.md`.

---

## v0.9.1 — 0% Idle GPU, Spatial Tile-Hash Damage & Analytical SDF Shaders

### Fixed & Optimized
- **True 0% GPU Idle Fix (`src/main.blood`, `native/vitro_host.c`)**:
  - Fixed a self-invalidating status bar feedback loop where `stats.scene_rebuilt` (`Backdrop Cached` / `Damage Scissor` / `Idle 0 GPU`) and `hud_fps`/`p50`/`p95` telemetry were fed back into the hashed frame, preventing `settled_presents` from ever reaching `3` and blocking `MsgWaitForMultipleObjects` idle sleep.
  - Short-circuited zero-diff interactive frames (`dmg == -1`) so settling backbuffers only blit the cached `offscreen_tex → swap_view` without re-uploading buffers or re-running the composite pass.
  - Gated `hud_tick` updates to active rendered frames (`stats.scene_rebuilt >= 0`) so idle stays asleep.
  - Verified on Windows Vulkan (**AMD Radeon RX Vega 11**): idle GPU dropped from **>30% → `0.00%`**.
- **64×64 Spatial Tile-Hash Damage & Scissored `LiquidLens` (`native/vitro_host.c`)**:
  - Replaced index-based rect/glyph `memcmp` diffing with an order-preserving **64×64 spatial tile hash** (`tile_hash` / `prev_tile_hash`).
  - Added 2-region split damage (`y < height - 48` vs bottom status strip) and shared dirty-batch upload (`build_dirty_batches_multi`) so distant changes do not merge into a full-screen redraw.
  - Scissored active `LiquidLens` 2-pass snapshots (`ui_snap_tex` with `CopyDst` + padded `compute_lens_snap_rect()`) so active lens presses no longer force a full-screen 2-pass redraw.
  - Synthetic hover sweep GPU usage dropped from **`7.48%` → `0.00%`** (`128×64` scissor, `0/15` pills, `8/264` rects vs `1430×884` full redraw before).
- **Analytical Glass SDF Gradients & `fs_rect` Fast Path (`native/shaders.h`)**:
  - Aligned `GlassUniforms.pills` from `array<GlassPill, 48>` to `array<GlassPill, 64>` to match `VITRO_MAX_PILLS`.
  - Replaced 4× finite-difference SDF taps in `fs_instanced` and `fs_lens` with exact analytical `sd_rounded_box_grad()` and `smin_poly_g()`.
  - Collapsed `fs_group` smooth-min clusters from 2 loops (5× SDF per pill) to **1 single pass (1× SDF per pill)**.
  - Added sharp/interior fast paths in `fs_rect` to skip `length()`, `smoothstep()`, and border blending where unnecessary.

---

## v0.9.0 — Wallpaper Backdrop, Randomizer, Local Cache & Crossfade

### Added
- **Runtime Wallpaper Discovery & Photo Backdrop (`src/wallpaper.blood`, `native/vitro_host.c`, `native/shaders.h`)**:
  - Discovers wallpapers at runtime from `assets/wallpapers/` (CWD-relative and exe-relative, optional `manifest.json` + recursive scan for `.jpg`/`.jpeg`/`.png`/`.bmp`) and `<exe_dir>/wallpaper-cache/`.
  - Decodes 4K wallpapers natively in C via single-header `native/stb_image.h` with aspect-preserving cover-fit UVs in `WGSL_SCENE_GEN`.
  - Promoted **Photo** as the primary Studio/Sandbox backdrop (`Photo | 4Q | Dusk | Light | Dark`), keeping **4Q Quadrants** one click away.
- **Randomizer, Category Filter & Auto-Rotate (`src/wallpaper.blood`, `src/inspector.blood`)**:
  - Added Top Toolbar **`Shuffle`** button and Right Inspector **`Wall`** tab (`Node | Glass | Motion | Wall`).
  - Added category filter (`All | Nature | Animals | Galaxy | Planets`), non-repeating `Shuffle`, `Next`, and `Auto-Rotate` toggle (`10s | 30s | 60s`).
- **Local Cache & "Fetch More" (`wallpaper-cache/`)**:
  - Deduplicated loading (`assets/wallpapers/` takes precedence over `<exe_dir>/wallpaper-cache/`).
  - **`Fetch More 4K Wallpapers`** downloads curated 4K SFW wallpapers, validates with `stbi_info` before atomic promotion, updates `wallpaper-cache/cache_manifest.json`, and adds them immediately to rotation.
- **Smooth Crossfade & GPU Budget**:
  - Dual-texture (`wp_tex_a`, `wp_tex_b`) `smoothstep` crossfade inside the existing `scene_pipe` pass (zero extra GPU passes).
  - Static wallpapers never set `scene_dirty`: idle frames skip 100% of GPU work, and interactive drags hit the damage-region scissor pass (`p50 = 0.84 ms`, `29/30` partial hits at 1080p llvmpipe).

---

## v0.8.0 — Sandbox Canvas, Dogfooded Studio Shell & GPU Budget Optimization

### Added
- **Interactive Sandbox Canvas (`src/sandbox.blood`)**:
  - Free-layout canvas hosting all **12 Tesla components** (`GlassSurface`, `GlassButton`, `GlassToggle`, `GlassSlider`, `SegmentedControl`, `GlassTabBar`, `TextField`, `SearchField`, `GlassStepper`, `Menu`, `Toolbar`, `NavigationSidebar`).
  - Click-to-add from Palette, drag-and-drop repositioning, selection chrome with corner handles & type badge, **Design / Preview** mode toggle, **Duplicate (`Ctrl+D`)**, **Delete (`Del`)**, and **Reset**.
  - Stable monotonic IDs (`surface_1`, `btn_1`, ...), semantic `SceneOp` validation & mutation (`apply_sandbox_op`), and pretty-printed Git-diffable `layout.json` persistence (`Save` / `Ctrl+S`).
- **Dogfooded macOS Tahoe Developer Shell (`src/inspector.blood`, `src/main.blood`)**:
  - Rebuilt host chrome using Tesla's own `GlassMaterial` presets and controls: Top Glass Toolbar, Left Frosted Glass Sidebar (`Palette` + `Layers`), Right Frosted Glass Inspector (`Node | Glass | Motion`), and Bottom Status Bar (live backend, FPS, `p50`/`p95`, damage mode, node count, selection).
- **GPU Performance Budget Optimizations (`native/vitro_host.c`, `native/shaders.h`)**:
  - Damage-region scissor redraw with persistent offscreen composite cache (`G.offscreen_tex`) and `wgpuRenderPassEncoderSetScissorRect`.
  - Zero-shader background blit (`wgpuCommandEncoderCopyTextureToTexture`), cutting full-frame blit from `9.45 ms` to `1.08 ms` (-88.6%).
  - Tightened dynamic pill quad expansion, gated `exp()` shadow math inside `if (d > -1.0)`, added interior blur fast-path, and skipped zero-count glass passes.
  - **1920×1080 llvmpipe Vulkan Benchmarks (v0.8.0 vs v0.7.2)**:
    - Full cached frame: **`p50 = 32.54 ms`** (`30.73 FPS`, **-21.9%** vs v0.7.2 `41.65 ms`).
    - Damage-region drag: **`p50 = 2.91 ms`** (`343.36 FPS`, **14.3× faster** than v0.7.2, `29/30` partial scissor hits).
    - Per-pass (Full): `blit=1.08 ms`, `glass=22.55 ms`, `ui_rect=10.01 ms`, `glyph=0.82 ms`.
    - Per-pass (Damage): `blit=0.04 ms`, `glass=0.42 ms`, `ui_rect=0.21 ms`, `glyph=0.09 ms`.

---

## v0.7.0 — Runtime Font Switcher, 4 New Components & Review-8 Fixes

### Added
- **Runtime Font Switcher**: Embedded **Inter Regular** (SIL OFL 1.1) and **Noto Sans Regular** (Google Fonts, SIL OFL 1.1) in a unified `512×512` R8 alpha atlas with exact per-family advance metrics and a live `Inter | Noto Sans` Inspector toggle.
- **4 New Liquid Glass Components (12 Studio Total)**:
  - `GlassStepper` (`src/stepper.blood`) — minus/plus glass capsule, spring value morph, hold-to-repeat with acceleration.
  - `Menu` (`src/menu.blood`) — droplet-merging (`group_id=1`) glass popover with keyboard navigation (`Up`/`Down`/`Enter`/`Space`/`Esc`).
  - `Toolbar` (`src/toolbar.blood`) — floating glass toolbar with automatic overflow into `Menu` (`"..."`) and freedom-mode awareness (`Dock`/`Stack H`/`Stack V`/`Grid`/`Free`).
  - `NavigationSidebar` (`src/sidebar.blood`) — glass sidebar list with sections, badges, `LiquidLens` droplet sliding, and spring collapse to `54px` icon rail.

### Fixed
- Repositioned `SearchField` / draggable pill to prevent popover overlap at `1280×720` and `1920×1080`.
- Added exact sub-character horizontal scroll (`scroll_x`) in `TextField` with host-side UV glyph & rect clipping.
- Cleared `key_shift` / `key_ctrl` on `WM_KILLFOCUS` and `WM_CAPTURECHANGED`.
- Deduplicated `sf_global` registration in `SceneRegistry` (`73` unique nodes, `0` duplicates).
- Added real clipboard (`Ctrl+C`/`V`/`X`, Win32 `CF_UNICODETEXT` + headless fallback) and multi-step undo/redo (`Ctrl+Z`/`Y`).
- Renamed embedded font atlas header guard to `VITRO_EMBEDDED_FONT_ATLAS_HEADER_H`.
- Preserved `TextField` / `SearchField` editor state across window resizes.
- Compressed PNG golden snapshots (`~573–598 KB` vs `8.0 MB` raw).
