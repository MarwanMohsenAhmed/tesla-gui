# Vitro (`tesla-gui`) — v0.3.0 Liquid Glass UI Spike in Blood

Native Liquid Glass UI components built in **Blood (`0.0.28`)** + thin C/WebGPU (`wgpu-native v29.0.1.1`) host.

## Implemented Components (v0.3.0)
1. **GlassSurface (`P0`)**: Dual-Kawase cached backdrop blur (`T_scene` + `T_blur`), SDF refraction, chromatic dispersion, Fresnel rim specular, draggable 2D spring physics.
2. **GlassButton (`P1`)**: 4 variants (Regular, Clear, Prominent, Destructive), 3 sizes (S/M/L), 3 layouts, disabled/loading states, plus **4 individually draggable water-droplet buttons** (`Capture`, `Tune`, `Magic`, `Pulse`) with live smooth-min liquid bridge (`k` up to `96.0`), horizontal/vertical split, and X-sorted magnetic spring reflow.
3. **GlassToggle (`P1`, LiquidLens)**: iOS-style switch; crisp solid/subtle thumb at rest, morphs into a translucent **LiquidLens** during press/drag (refraction up, velocity-driven squash/stretch), drag-to-toggle with 50% threshold + velocity flick snap, click to toggle, keyboard `[Tab]` focus + `[Space]`/`[Enter]`, disabled state, tinted ON track, `ComponentMeta` + semantic op + `layout.json` node.
4. **GlassSlider (`P1`, LiquidLens)**: Tinted track with fill + tick marks; solid thumb at rest, translucent **LiquidLens** overlay (`group_id == 2`) while dragging over track & ticks, optional floating value bubble, continuous & stepped (`min/max/step`), keyboard `[Left]`/`[Right]` arrow stepping, disabled state, `ComponentMeta` + semantic op + `layout.json` node.

## Architecture & Performance
- **Instanced Bounding-Box Renderer (Zero Fullscreen Loops)**: 1 consolidated `run_composite_pass` (Blit `T_scene` -> Instanced Glass Quads -> Tight Union BBox Smooth-Min Group -> Instanced UI Rects -> Instanced Glyphs -> Instanced LiquidLens Overlay Thumbs).
- **Partial UI Storage Buffer Upload**: Uploads only active rects + active glyphs per frame.
- **Damage Tracking & True Zero-GPU Idle**: 64-bit FNV-1a scene hash across all pills/rects/glyphs; after 3 identical settled presents (`settled_presents >= 3`, triple-buffer safe), submits **0 GPU passes / 0 uploads / 0 presents** and sleeps via `MsgWaitForMultipleObjects(..., 50ms, QS_ALLINPUT)` on Windows (<1 ms wake-up, `dt` clamped to `1/60s` on wake).
- **Backend Default**: Vulkan first on Windows & Linux (`--backend vulkan` / `--backend d3d12` / `VITRO_BACKEND=d3d12`), linear `BGRA8Unorm`/`RGBA8Unorm` surface format preference (no double-gamma), `SetProcessDPIAware()` on Windows.

## Build & Run (Windows / Linux)
Place `wgpu-native` v29.0.1.1 headers & library in `vendor/wgpu/` (not tracked in repo zip).

### Windows (PowerShell)
```powershell
blood build --release -o vitro_spike.exe
.\vitro_spike.exe                  # Vulkan default (auto)
.\vitro_spike.exe --backend d3d12  # D3D12 A/B comparison
```

### Linux (Headless Verification & Unit Tests)
```bash
blood check
blood test --engine vm
blood build --release -o vitro_spike
LD_LIBRARY_PATH="$PWD/vendor/wgpu/lib" ./vitro_spike --headless --out snapshots
```

## Controls
- **Drag top 4 buttons (`Capture`, `Tune`, `Magic`, `Pulse`)**: Stretch water-droplet liquid neck, split standalone, or release near siblings to spring-merge back.
- **Click/Drag Settings Toggles & Sliders**: Live LiquidLens morph + velocity squash/stretch + value bubble.
- **`[Tab]`**: Cycle keyboard focus across buttons, toggles, and sliders (`[Space]`/`[Enter]` activates buttons & toggles; `[Left]`/`[Right]` steps focused slider).
- **`[L]` or click `Sync [L]`**: Toggle continuous spinner ON/OFF (starts OFF so static idle hits `<1%` GPU).
- **`[S]` or Save PNG**: Capture & CRC32-verify PNG screenshot.
- **`[0]`**: Reset glass parameters, re-dock droplets, and reset toggles/sliders.
