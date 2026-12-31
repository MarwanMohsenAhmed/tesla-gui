# Vitro (`tesla-gui`) — v0.4.2 Liquid Glass UI in Blood

Native Liquid Glass UI components built in **Blood (`0.0.28`)** + thin C/WebGPU (`wgpu-native v29.0.1.1`) host, using an Instanced Bounding-Box renderer and FNV-1a damage tracking for true `<1%` idle GPU load.

## Components & Features (v0.4.2)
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
