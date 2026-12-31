# vitro — Liquid Glass GUI for Blood (v0.2.0: GlassSurface + GlassButton)

Native Liquid Glass UI engine for the [Blood](https://github.com/blood-lang/blood) programming language, targeting **Windows (D3D12-first / Vulkan)** and **Linux (Vulkan)**, inspired by Apple's Liquid Glass design language.

## What's New in v0.2.0

- **Component #2: `GlassButton`** (`src/button.blood`)
  - **4 Variants:** `Regular`, `Clear`, `Prominent` (accent blue), `Destructive` (crimson red).
  - **3 Sizes:** `Small` (`32px`), `Medium` (`42px`), `Large` (`54px`) + configurable `corner_radius`.
  - **3 Layouts:** `IconAndLabel`, `LabelOnly`, `IconOnly` with geometric icons and adaptive light/dark ink contrast.
  - **States:** `rest`, `hover` (`-2.5px` lift + `1.025x` scale + rim glow), `press` (physical LiquidLens squish: flatten Y `-5.2%` / widen X `+4.8%` + `+45%` refraction boost), `release` (velocity-preserving spring-back), `disabled`, `focused` (`Tab` focus ring + `Space`/`Enter`), `loading` (GPU spinner arc, `[L]` toggle).
  - **`GlassContainer` Smooth-Min Cluster:** Top-center 3-button toolbar (`Capture`, `Tune`, `Magic`) merged via polynomial smooth-min (`smin_poly`, `k=24px`) with zero internal seam.
- **Fixed Windows D3D12/Vulkan PNG Save & Verification (`native/vitro_host.c`):**
  - Bounded `wgpuDevicePoll` + `wgpuInstanceProcessEvents` loop until `wgpuBufferMapAsync` completes.
  - Swizzles both `BGRA8Unorm` and `BGRA8UnormSrgb` with opaque alpha (`255`) and `malloc` NULL guards.
  - CRC32/IHDR verification via `vitro_host_verify_png()` + live Inspector status toast (`Save Verified PNG [S]`).
- **Apple-Calibrated Springs (`src/spring.blood`):**
  - Zero linear easing; `response` / `damping_ratio` presets with `1/240s` fixed sub-stepping (identical feel at 60Hz, 120Hz, 144Hz).
- **Explicit GPU Backend Selection:**
  - `--backend auto|d3d12|vulkan` or `VITRO_BACKEND=auto|d3d12|vulkan`.
  - Default `auto` prefers **D3D12** on Windows (for future DWM/DirectComposition/Acrylic interop) with automatic Vulkan fallback; **Vulkan** on Linux.
- **Second-Agent Review Fixes Included Now:**
  - Press squish sign corrected (flattens vertically, widens horizontally), 5-tap luminance probe (prevents single-texel tint flips), `pow()` base safety clamps, uncaptured GPU error callback, swapchain `Outdated`/`Lost` auto-reconfigure, rolling 180-frame ring buffer, drag velocity EMA reset on press, Inspector-aware throw clamp, `WM_KEYDOWN` repeat filter, and `WM_KILLFOCUS`/`WM_CAPTURECHANGED` release guard.

## Build & Run

**Pinned Toolchain:** `blood 0.0.28` (`#de7e0ab5`).
**External Download:** `wgpu-native v29.0.1.1` (`wgpu-windows-x86_64-msvc-release.zip` = **16.3 MB**).

### Windows (PowerShell)
```powershell
.\build-windows.ps1
.\target\vitro_spike.exe                     # auto (D3D12 first, Vulkan fallback)
.\target\vitro_spike.exe --backend d3d12     # force D3D12
.\target\vitro_spike.exe --backend vulkan    # force Vulkan
.\target\vitro_spike.exe --headless --out snapshots
```

### Linux (Headless Vulkan Verification)
```bash
./build-linux.sh
LD_LIBRARY_PATH="$PWD/vendor/wgpu/lib" ./target/vitro_spike --headless --out snapshots --dump-layout snapshots/layout.json
```

### Automated Unit Tests
```bash
BLOOD_CC=clang-19 blood test --engine vm
```

## Controls
- **Click / Hover / Drag:** Interact with all `GlassButton`s, `GlassContainer` toolbar, draggable `GlassSurface` pill, and Inspector sliders.
- **`[Tab]`:** Cycle keyboard focus ring across buttons.
- **`[Space]` / `[Enter]`:** Activate focused button.
- **`[L]`:** Toggle loading spinner on `Syncing`.
- **`[R]`:** Toggle `Regular` / `Clear` glass mode.
- **`[0]`:** Reset material defaults.
- **`[S]` or `Save Verified PNG [S]`:** Capture and verify `vitro_shot_N.png`.
