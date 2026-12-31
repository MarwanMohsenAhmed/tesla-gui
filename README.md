# Vitro (`tesla-gui`) — v0.6.0 Liquid Glass UI in Blood

Native Liquid Glass UI components built in **Blood (`0.0.28`)** + thin C/WebGPU (`wgpu-native v29.0.1.1`) host, using an Instanced Bounding-Box renderer, per-cluster smooth-min group bboxes, embedded **Inter Regular** (SIL OFL 1.1) R8 font atlas, and FNV-1a damage tracking for true `<1%` idle GPU load.

## Components & Features (v0.6.0)
1. **`GlassSurface` (`src/meta.blood`, `native/shaders.h`)**:
   - Four-quadrant stress backdrop with Dual-Kawase blur (half-res `blur_tex`), tighter `16 px` instanced quad padding, flat-interior fast path in `shade_glass_rgba` (1-tap `t_blur` for flat interiors, full bevel optics only in the rim band), continuous `fs_group` material blending across all discrete pill properties, and `Regular` / `Clear` variants.
2. **`GlassButton` (`src/button.blood`)**:
   - 4 variants (`Regular`, `Clear`, `Prominent`, `Destructive`), 3 sizes (`S`/`M`/`L`), 3 layouts (`IconAndLabel`, `LabelOnly`, `IconOnly`), hover/press/focus/disabled/loading states, unified 6px drag/click threshold, Motion preset spring retuning, press refraction boost, and draggable water-droplet smooth-min union/split.
3. **`GlassToggle` & `GlassSlider` — Real-Refraction `LiquidLens` (`src/toggle.blood`, `src/slider.blood`)**:
   - GPU-internal UI snapshot pass (`ui_snap_tex`) when any `LiquidLens` is expanded, interruptible spring-driven drag origin, momentum flick threshold, sign-aware fractional/negative snapping, and keyboard support (`Tab` / `Space` / `Left` / `Right`).
4. **Freedom Modes for Joinable Groups (`src/group.blood`)**:
   - Live switchable per group (`Dock` | `Stack H` | `Stack V` | `Grid` | `Free`) with per-cluster connected-component union bounding boxes (`group_bboxes[8]`, `group_masks[8]`).
5. **`SegmentedControl` (`src/segmented.blood`) & `GlassTabBar` (`src/tabbar.blood`)**:
   - Smoothstep separator alpha fade across spring overshoot (zero `"|"` flicker).
   - Continuous bell-tapered `neck_anchor_dx` across integer slot crossings + full-height smooth liquid bridge in `lens_sdf_at` (zero dash-shaped `"-"` neck).
   - `GlassTabBar` long-press vertical-drift cancellation (`|dy| > 8 px`) and badge-cleared toast gated strictly on `badge_count > 0`.
6. **Embedded Font Atlas (`native/font_atlas.h`, `src/font_metrics.blood`)**:
   - Replaces the `5x7` bitmap font with an embedded `512x256` R8 alpha atlas of **Inter Regular** (SIL Open Font License 1.1), supporting crisp proportional glyphs, proper descenders (`g`, `j`, `p`, `q`, `y`), and `measure_text_width` across all components.
7. **`TextField` (`src/textfield.blood`) — Component #7**:
   - Glass single-line text input with placeholder, spring-blinking caret, text selection (`Shift`+arrows, `Ctrl+A`, drag/click), typing/Backspace/Delete/Home/End, `LiquidLens` focus rim, clear button, disabled state, crimson error tint, `text_dir` (`Ltr`/`Rtl`-ready), and Win32 `WM_CHAR` + editing-key plumbing.
8. **`SearchField` (`src/searchfield.blood`) — Component #8**:
   - `TextField` variant with magnifier icon, spring-expanding width on focus, clear button, `Esc` to collapse/cancel, and a recent-searches glass popover that droplet-merges (`group_id = 1`) smoothly from the search pill.
9. **Editor Readiness (`src/meta.blood`, `src/ops.blood`, `src/inspector.blood`)**:
   - `ComponentMeta` schemas for `vitro.text_field` and `vitro.search_field`, stable node IDs in `SceneRegistry`, semantic ops (`set_text`, `set_placeholder`, `set_prop`), `snapshots/layout.json`, and isolated per-pass GPU profiler (`vitro_host_profile_passes`).

## Build & Run (Vulkan-First Default)
`wgpu-native v29.0.1.1` is downloaded automatically by the build scripts into `vendor/wgpu/` (not tracked in git or release zips).

Backend selection defaults to **Vulkan-first** on both Windows (`Vulkan` with `D3D12` fallback) and Linux (`Vulkan`), overridable via `--backend vulkan|d3d12|auto` or `VITRO_BACKEND=vulkan|d3d12|auto`.

### Windows (PowerShell)
```powershell
.\build-windows.ps1                                       # Builds & runs vitro-glasssurface-spike.exe (Vulkan default)
.\vitro-glasssurface-spike.exe                            # Vulkan-first default (auto)
.\vitro-glasssurface-spike.exe --backend d3d12            # D3D12 A/B comparison
.\vitro-glasssurface-spike.exe --headless --out snapshots # 1080p headless verification + PNGs
```

### Linux (Headless Verification & Unit Tests)
```bash
./build-linux.sh
# Or manually:
blood check
blood lint
blood test --engine vm
blood build --release -o ./vitro-glasssurface-spike
LD_LIBRARY_PATH="$PWD/vendor/wgpu/lib" ./vitro-glasssurface-spike --headless --out snapshots
```

## v0.6.0 Verification Summary (Linux Headless `llvmpipe` Vulkan + Blood VM)
- **Unit Tests**: `28 passed / 0 failed / 28 total` (`blood test --engine vm`).
- **Resting 1080p Benchmark** (29 cached frames, 24 pills, `backend_id=2`): `p50 = 40.16 ms`, `p95 = 41.57 ms`, `24.90 FPS`.
- **Active 2-Pass LiquidLens 1080p Benchmark** (15 frames, 24 pills, `backend_id=2`): `p50 = 44.89 ms`, `p95 = 52.32 ms`, `22.28 FPS`.
- **Isolated Per-Pass Breakdown (`1080p llvmpipe`)**: `glass = 20.89 ms` (~48.5%), `blit = 12.65 ms` (~29.3%), `ui_rect = 8.03 ms` (~18.6%), `glyph = 1.53 ms` (~3.5%).
- **Golden Shots**: `snapshots/shot_v060_textfield_search.png`, `snapshots/shot_v060_tabbar_neck.png`, `snapshots/shot_v060_grid_mode.png`.
