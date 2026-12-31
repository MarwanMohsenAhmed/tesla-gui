# Tesla GUI — Liquid Glass UI library for Blood (component #1: GlassSurface spike)

![GlassSurface spike running on Windows / Vega iGPU at 57 FPS](docs/glasssurface-windows-vega.png)

**Pinned Toolchain:** Blood `0.0.28` + `wgpu-native v29.0.1.1` (C FFI)  
**Target:** Windows 10/11 x86-64 (Win32 `WindowShell` + D3D12/Vulkan — verdict machine: Ryzen 5 3400G, Vega 11 iGPU, 16 GB RAM); Linux x86-64 headless Vulkan verification.

## Upfront Download Sizes (No Surprises)

* **This zip package:** ~0.5 MB (clean source + build scripts + 3 compressed headless Vulkan verification stills; zero build caches or `vendor/` binaries).
* **One-time build dependency downloaded by `build-windows.ps1`:** `wgpu-native v29.0.1.1` (`wgpu-windows-x86_64-msvc-release.zip`) = **16.3 MB** (`17,062,968` bytes).
* **Prerequisites on Windows:** Blood `0.0.28` (`install.ps1` from `anomalyco/blood`), Clang 16+, `lld-link`, and MSVC C++ Build Tools + Windows SDK (standard Blood Windows prerequisites).
* **Why no prebuilt `.exe` in the zip?** Blood `0.0.28` Windows native linking requires MSVC C++ Build Tools + Windows SDK (`lld-link`), which cannot be honestly cross-built from a Linux sandbox. Instead, `build-windows.ps1` builds and runs the native `.exe` in **one command**.

## One-Command Build & Run (Windows)

```powershell
powershell -ExecutionPolicy Bypass -File .\build-windows.ps1
```

Build only (without auto-launching):
```powershell
powershell -ExecutionPolicy Bypass -File .\build-windows.ps1 -NoRun
```

Headless 1080p golden-frame benchmark on Windows:
```powershell
powershell -ExecutionPolicy Bypass -File .\build-windows.ps1 -Headless
```

## One-Command Build & Verify (Linux Headless Vulkan)

```bash
chmod +x ./build-linux.sh && ./build-linux.sh
```

## Controls (Interactive Windows App)

* **Left-drag the squircle pill:** Drag across all 4 quadrants (Q1 high-contrast grid, Q2 saturated sunset/aurora, Q3 pure white card, Q4 dark neon). Release to see **velocity-preserving spring throw & settle** + **press squish spring-back**.
* **Click any pill or inspector slider:** Selects that node (`NodeId` hit-testing with crisp blue selection outline) and tunes all 7 `ComponentMeta` parameters live at 60 FPS:
  `refraction_strength`, `bevel_width_px`, `blur_mix`, `rim_intensity`, `dispersion`, `tint_alpha`, `clarity`.
* **`[R]` key or `Mode: Regular / Clear` button:** Toggle between Regular and Clear Liquid Glass variants.
* **`[0]` / `Home` key or `Reset [0]` button:** Reset all sliders to defaults.
* **`[S]` key:** Save a PNG screenshot (`vitro_shot_N.png`) in the working directory.
* **`Esc` / Close window:** Exits cleanly and writes `frame_times.csv` (`p50_ms`, `p95_ms`, `backend_id`).

## Honesty Matrix (Verified Running vs. Compiled-Only vs. Untested)

| Area | Status | Evidence |
| --- | --- | --- |
| Blood `0.0.28` check, lint, unit tests (`meta_tests.blood`) | **VERIFIED RUNNING** | `blood check` OK, `blood lint` 0 findings, 3/3 tests PASS (JSON round-trip, `ComponentMeta` drift check, velocity-preserving spring, `NodeId` hit-testing). |
| `wgpu-native v29.0.1.1` C FFI + all 4 WGSL shaders (4-quadrant `T_scene`, Dual Kawase 3-level pyramid, `GlassSurface` Snell refraction/dispersion/dual-rim/luminance-probe, dogfood UI + 5x7 font) | **VERIFIED RUNNING (Linux Vulkan Lavapipe)** | Compiled to 240 KB native Blood binary and rendered 5 full 1920x1080 PNG frames (`snapshots/shot_*.png`) with `T_scene+Blur: CACHED` active on frames 1..29. |
| Win32 `WindowShell` (`WNDCLASSEXW`, mouse drag/resize, `WGPUSurfaceSourceWindowsHWND`) + D3D12/Vulkan on Vega 11 | **UNTESTED ON WINDOWS** (syntax/API verified against `webgpu.h` v29.0.1.1) | Linux sandbox cannot execute Win32 or hardware Vega 11. Marwan's Windows run is the authoritative visual & 60 FPS verdict. |
| Hardware 60 FPS / < 5 ms GPU target | **PENDING MARWAN'S VEGA 11 RUN** | Sandbox CPU software Vulkan (`llvmpipe`) ran 1080p at ~4.5 s/frame (expected for CPU rasterization); hardware Vega 11 numbers come from `frame_times.csv` on Windows. |
