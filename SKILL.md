---
name: tesla-gui-vitro
description: Use, build, verify, and extend vitro (tesla-gui), the Liquid Glass GUI library for the Blood language on Windows and Linux. Use when adding or judging a glass component, running the demo, capturing headless snapshots, or checking performance claims.
---

# vitro (tesla-gui) — Liquid Glass GUI for Blood

Native Liquid Glass UI engine for the Blood programming language, inspired by
Apple's Liquid Glass design language. Targets are **Windows** (Vulkan-first,
D3D12 fallback) and **Linux** (Vulkan). macOS/iOS is the design reference,
not a target platform.

Current state (v0.9.1): `GlassSurface`, `GlassButton`, `GlassToggle`, `GlassSlider`, `SegmentedControl`, `GlassTabBar`, `TextField`, `SearchField`, `GlassStepper`, `Menu`, `Toolbar`, `NavigationSidebar`, freedom modes (Dock/Stack/Grid/Free) with `GlassContainer` smooth-min merging. Components are
added one at a time and each one is judged visually on real hardware before
the next begins. Do not claim a component exists unless it is in `src/`.

## Pinned toolchain

- Blood `0.0.28` (`#de7e0ab5`)
- wgpu-native `v29.0.1.1` (Windows download is 16.3 MB, fetched by the build
  script — state this size before telling anyone to build)

## Build and run

Windows (PowerShell, from the repo root):

```powershell
.\build-windows.ps1
.\vitro-glasssurface-spike.exe                     # auto: Vulkan first, D3D12 fallback
.\vitro-glasssurface-spike.exe --backend d3d12     # force D3D12
.\vitro-glasssurface-spike.exe --backend vulkan    # force Vulkan
.\vitro-glasssurface-spike.exe --headless --out snapshots
```

Linux (headless Vulkan verification):

```bash
./build-linux.sh
LD_LIBRARY_PATH="$PWD/vendor/wgpu/lib" ./vitro-glasssurface-spike --headless --out snapshots --dump-layout snapshots/layout.json
```

Unit tests:

```bash
BLOOD_CC=clang-19 blood test --engine vm
```

Backend can also be chosen with `VITRO_BACKEND=auto|d3d12|vulkan`.

## What is in the demo

- `GlassButton` variants: `Regular`, `Clear`, `Prominent`, `Destructive`;
  sizes `Small` 32px, `Medium` 42px, `Large` 54px; layouts `IconAndLabel`,
  `LabelOnly`, `IconOnly`.
- States: rest, hover (lift + scale + rim glow), press (LiquidLens squish:
  flatten Y, widen X, refraction boost), release (velocity-preserving spring
  back), disabled, focused (Tab ring, Space/Enter), loading (spinner, `L`).
- `GlassContainer` toolbar merges buttons via polynomial smooth-min with no
  internal seam.
- Springs use `response` / `damping_ratio` presets with 1/240s fixed
  sub-stepping — no linear easing anywhere. Animation must be interruptible
  mid-flight without a jump and preserve velocity.
- Keys: `Tab` focus, `Space`/`Enter` activate, `L` loading, `R` Regular/Clear
  glass mode, `0` reset material, `S` save a verified PNG.

## Rules for extending it

1. One component at a time. A component is done only after it is seen running
   on the verdict machine (Ryzen 5 3400G / Vega iGPU, Windows) — headless
   snapshots and Linux runs are evidence, not the verdict.
2. Real glass only: backdrop sampling with SDF geometry, edge-concentrated
   refraction, chromatic dispersion, dual rim highlights, adaptive tint.
   No fake frosted rectangles.
3. Every tunable lives in `ComponentMeta` so the live inspector (and later
   agents) can drive it by stable node ID, never by screen coordinates.
4. Report performance honestly: FPS plus frame-time p50/p95, the backend used,
   and the display cap if one applies. A steady 58 FPS under a 60 Hz cap is
   "at the display ceiling", not a GPU limit.
5. Keep the material inside the app's own window. Foreign windows (Chrome,
   the Windows desktop) cannot be sampled; external surfaces like a dock are
   a later phase with their own approach.
6. No Arabic identifiers or strings in code; Arabic only in comments.
7. Detailed commits: subject plus a body saying what changed, why, and how it
   was verified. State test provenance exactly — never imply a live run that
   did not happen.

## Verifying a change

- `blood check` clean, tests pass, `blood lint` zero findings, release build
  succeeds.
- Headless run produces snapshots and `layout.json`; PNG saves are CRC/IHDR
  verified (`vitro_host_verify_png`).
- Compare snapshots against the previous component's golden shots before
  calling the material unchanged.
