# Vitro (`tesla-gui`) — v0.5.1 Liquid Glass UI in Blood

Native Liquid Glass UI components built in **Blood (`0.0.28`)** + thin C/WebGPU (`wgpu-native v29.0.1.1`) host, using an Instanced Bounding-Box renderer, per-cluster smooth-min group bboxes, and FNV-1a damage tracking for true `<1%` idle GPU load.

## Components & Features (v0.5.1)
1. **`GlassSurface` (`src/meta.blood`, `native/shaders.h`)**:
   - Four-quadrant stress backdrop with Dual-Kawase blur, bevel-band gradient guard, 1-tap blurred luminance probe on untinted surfaces, chromatic dispersion, and `Regular` / `Clear` variants.
2. **`GlassButton` (`src/button.blood`)**:
   - 4 variants (`Regular`, `Clear`, `Prominent`, `Destructive`), 3 sizes (`S`/`M`/`L`), 3 layouts (`IconAndLabel`, `LabelOnly`, `IconOnly`), hover/press/focus/disabled/loading states, unified 6px drag/click threshold (zero dead zone), Motion preset spring retuning, press refraction boost, and draggable water-droplet smooth-min union/split with continuous neck material blending.
3. **`GlassToggle` & `GlassSlider` — Real-Refraction `LiquidLens` (`src/toggle.blood`, `src/slider.blood`)**:
   - GPU-internal UI snapshot pass (`ui_snap_tex`) when any `LiquidLens` is expanded: toggle `|`/`○` glyphs, slider tracks, colored fill bars, and white tick marks genuinely magnify and refract inside an opaque optical dome with gradient-aligned chromatic aberration (zero extra pass when lenses are at rest).
   - Interruptible spring-driven mid-flight drag origin (`drag_start_norm`), momentum-assisted flick threshold, sign-aware fractional/negative slider snapping & formatting, and keyboard support (`Tab` / `Space` / `Left` / `Right`).
4. **Freedom Modes for Joinable Groups (`src/group.blood`)**:
   - Live switchable per group (`Dock` | `Stack H` | `Stack V` | `Grid` | `Free`) via the top quick-switcher bar or the `Group` Inspector tab.
   - Per-cluster connected-component union bounding boxes (`group_bboxes[8]`, `group_masks[8]`) so detached Free-mode buttons do not stretch one giant fullscreen group quad.
   - Preserves and clamps detached/Free-mode button coordinates across window resizes.
   - Exposed group parameters: `stickiness_px`, `split_distance_px`, `snap_response_sec`, `drag_resistance`, `grid_cols`.
5. **Exposed Motion & Lens Presets (`src/meta.blood`, `src/inspector.blood`)**:
   - 3-tab right-hand Inspector (`Glass` | `Motion` | `Group`) with `Calm` / `Balanced` (default) / `Expressive` / `Custom` presets and 9 live tuning sliders that retune spring speed/damping across `GlassButton`, `GlassToggle`, `GlassSlider`, `SegmentedControl`, and `GlassTabBar`.
   - Auto-sizing/truncating status toast (`format_toast_box`) and exact spring rest-snap (`src/spring.blood`) so FNV-1a damage hashing achieves `0` GPU submits/uploads/presents once settled.
6. **`SegmentedControl` (`src/segmented.blood`) & `GlassTabBar` (`src/tabbar.blood`)**:
   - Bevel-only gentle capsule refraction (`~5.5–6.0 px`) with a flat non-distorting interior so text, icons, and badges stay razor-crisp mid-slide, plus persistent active glass bevel/rim/sheen at rest after release.
   - Continuous Bhaskara bell necking (`neck_bell`) and continuous midpoint anchor offset (`neck_anchor_dx`) across `fract(slot) == 0.5` with zero midpoint discontinuity.
   - `GlassTabBar` long-press (`>= 0.45 s` hold without drag) previews the tab, boosts the lens, and clears the tab badge on release; `page_spring` drives sliding page indicator transitions.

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

## v0.5.1 Verification Summary (Linux Headless `llvmpipe` Vulkan + Blood VM)
- **Unit Tests**: `23 passed / 0 failed / 23 total` (`blood test --engine vm`).
- **Resting 1080p Benchmark** (29 cached frames, 22 pills, `backend_id=2`): `p50 = 36.55 ms`, `p95 = 38.79 ms`, `27.36 FPS`.
- **Active 2-Pass LiquidLens 1080p Benchmark** (15 frames, 22 pills, `backend_id=2`): `p50 = 47.33 ms`, `p95 = 51.68 ms`, `21.13 FPS`.
- **Golden Shots**: `snapshots/shot_v051_segmented_lens.png`, `snapshots/shot_v051_tabbar_neck.png`, `snapshots/shot_v051_grid_mode.png`.
