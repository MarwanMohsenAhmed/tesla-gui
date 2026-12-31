# Vitro (`tesla-gui`) — v0.5.0 Liquid Glass UI in Blood

Native Liquid Glass UI components built in **Blood (`0.0.28`)** + thin C/WebGPU (`wgpu-native v29.0.1.1`) host, using an Instanced Bounding-Box renderer and FNV-1a damage tracking for true `<1%` idle GPU load.

## Components & Features (v0.5.0)
1. **`GlassSurface` (`src/meta.blood`, `native/shaders.h`)**:
   - Four-quadrant stress backdrop with Dual-Kawase blur, 5-tap luminance probe, chromatic dispersion, and `Regular` / `Clear` variants.
2. **`GlassButton` (`src/button.blood`)**:
   - 4 variants (`Regular`, `Clear`, `Prominent`, `Destructive`), 3 sizes (`S`/`M`/`L`), 3 layouts (`IconAndLabel`, `LabelOnly`, `IconOnly`), hover/press/focus/disabled/loading states, unified 6px drag/click threshold (zero dead zone), and draggable water-droplet smooth-min union/split.
3. **`GlassToggle` & `GlassSlider` — Real-Refraction `LiquidLens` (`src/toggle.blood`, `src/slider.blood`)**:
   - GPU-internal UI snapshot pass (`ui_snap_tex`) when any `LiquidLens` is expanded: toggle `|`/`○` glyphs, slider tracks, colored fill bars, and white tick marks genuinely magnify and refract inside an opaque optical dome with gradient-aligned chromatic aberration (zero extra pass when lenses are at rest).
   - Interruptible spring-driven mid-flight drag origin (`drag_start_norm`), momentum-assisted flick threshold, sign-aware fractional/negative slider snapping & formatting, and keyboard support (`Tab` / `Space` / `Left` / `Right`).
4. **Freedom Modes for Joinable Groups (`src/group.blood`)**:
   - Live switchable per group (`Dock` | `Stack H` | `Stack V` | `Grid` | `Free`) via the top quick-switcher bar or the `Group` Inspector tab.
   - Adaptive `smooth_min_k` (`<= 26px` sleek docked rest state; boosts up to `96px` only while stretching) with tight `vs_group` bbox padding (`smooth_min_k * 0.30 + 28`).
   - Exposed group parameters: `stickiness_px`, `split_distance_px`, `snap_response_sec`, `drag_resistance`, `grid_cols`.
5. **Exposed Motion & Lens Presets (`src/meta.blood`, `src/inspector.blood`)**:
   - 3-tab right-hand Inspector (`Glass` | `Motion` | `Group`) with `Calm` / `Balanced` (default) / `Expressive` / `Custom` presets and 9 live tuning sliders.
   - Exact spring rest-snap (`src/spring.blood`) so FNV-1a damage hashing achieves `0` GPU submits/uploads/presents once settled.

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

## v0.5.0 — SegmentedControl + GlassTabBar

- **Component #5: `SegmentedControl` (`src/segmented.blood`)**: iOS-style 2–5 segment glass picker with icon+label, disabled segment support, tint switching (`Ocean`, `Sunset`, `Forest`, `Locked`), spring-driven sliding glass capsule (`response = 0.24 s`, `damping_ratio = 0.72`), velocity stretch, and real-refraction `LiquidLens` magnification (`ui_snap_view`) during drag/slide. Supports direct drag, click-to-jump, and `Tab` + `Left`/`Right` keyboard navigation.
- **Component #6: `GlassTabBar` (`src/tabbar.blood`)**: Floating bottom glass capsule bar with 4–5 tabs (`Home`, `Explore`, `Inbox` badge 3, `Media` badge 12, `Profile`), icon+label+badge rendering, vibrant active highlight, and a `LiquidLens` active droplet (`response = 0.28 s`, `damping_ratio = 0.74`) with organic smooth-min necking (`smin_poly` in `fs_lens`, `response = 0.20 s`, `damping_ratio = 0.76`) while dragging across tabs. Dragging previews selection live (`Preview: <Tab>`) and release commits `selected_index`.
- **Editor Readiness**: `ComponentMeta` schemas (`vitro.segmented_control`, `vitro.glass_tabbar`), startup invariant validation across all 7 schemas, 55 registered `SceneRegistry` nodes in `snapshots/layout.json`, and 19/19 unit tests passing.
- **Performance**: 22 instanced glass/lens pills at 1080p headless `llvmpipe` (`p50 = 36.44 ms`, `p95 = 37.89 ms`, `27.45 FPS`); zero fullscreen SDF loops and `< 1%` idle GPU skip preserved.
