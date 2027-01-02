[Vitro README](../README.md) / [Docs](./README.md) / **Multi-Platform Guide**

# Vitro Multi-Platform Developer & Operations Guide (`v0.10.0`)

Vitro (`tesla-gui` v0.10.0) runs the exact same Blood UI packages (`vitro_basic`, `vitro_basic_glass`, `vitro_solid`, `vitro_ui`) and the exact same 5 WGSL shaders (`packages/vitro_host/shaders/*.wgsl`) across four interactive host targets: **Windows**, **Linux**, **macOS**, and **Web (WASM32 + Browser WebGPU)**.

---

## 1. Platform Support Matrix

| Platform | Architectures | GPU Backend | `backend_id` | Window / Surface | Idle 0% GPU Mechanism |
| :--- | :--- | :--- | ---: | :--- | :--- |
| **Windows** | `x86_64` | Vulkan (default) / D3D12 | `2` / `1` | Win32 `HWND` (`WGPUSurfaceSourceWindowsHWND`) | `MsgWaitForMultipleObjectsEx` + pointer-outside-UI filter |
| **Linux** | `x86_64`, `aarch64` | Vulkan (`libwgpu_native.so`) | `2` | Wayland (`xdg_wm_base`, primary) + X11/Xlib (fallback) via `dlopen` | `poll()` on Wayland/X11 fd + pointer-outside-UI filter |
| **macOS** | `arm64` (Apple Silicon), `x86_64` | Metal (`libwgpu_native.dylib`) | `3` | Cocoa `NSWindow` + `CAMetalLayer` (`WGPUSurfaceSourceMetalLayer`) | `[NSApp nextEventMatchingMask:untilDate:]` + pointer-outside-UI filter |
| **Web** | `wasm32` | Browser WebGPU (`navigator.gpu`) | `4` | HTML5 `<canvas>` (`canvas.getContext('webgpu')`) | Damage-hash skip -> 0 `GPUQueue.submit()` calls |

All four targets preserve the two-mode render architecture:
- **`solid` (`0`)**: Direct-to-swapchain opaque UI, 0 blur passes, 0 glass pills, 0% idle GPU.
- **`glass` (`1`)**: Liquid Glass UI with 2-pass half-resolution Kawase blur and 64×64 spatial tile-hash damage tracking.

---

## 2. Prerequisites & Pinned Toolchain

### Shared

- **Blood toolchain**: `0.0.28` (`#de7e0ab5`)
- **`wgpu-native` (native hosts only)**: `v29.0.1.1` (pinned in `packages/vitro_host/vendor/wgpu/manifest.json` with verified SHA-256 checksums in `packages/vitro_host/vendor/wgpu/SHA256SUMS`)
- **Python 3.11+**: Used by `scripts/fetch_wgpu_native.py`, `scripts/validate_shaders.py`, and `scripts/verify_release_gate.py`
- **Optional WGSL validators**: `naga` or `tint` CLI on `PATH` for static WGSL validation

Fetch and verify the pinned `wgpu-native` headers and shared library for your host OS/arch from `tesla-gui/`:

```bash
python3 scripts/fetch_wgpu_native.py --target auto
python3 scripts/fetch_wgpu_native.py --check
```

### Windows (`windows-x86_64`)

- Visual Studio Build Tools (MSVC C/C++ workload) or Clang/MinGW-w64 (`-O2`)
- System libraries: `user32`, `gdi32`, `kernel32` (included in Windows SDK)
- Vulkan or D3D12 capable GPU driver
- `wgpu-native` archive: `wgpu-windows-x86_64-msvc-release.zip` (~16.3 MB) extracted into `packages/vitro_host/vendor/wgpu/lib/windows-x86_64/`

### Linux (`linux-x86_64`, `linux-aarch64`)

- GCC or Clang (`-std=c11 -O2`)
- Link libraries: `libm`, `libdl`, `libpthread`
- Runtime display libraries (loaded dynamically via `dlopen` so headless CI works without them):
  - Wayland: `libwayland-client.so.0`, `libxkbcommon.so.0`
  - X11 fallback: `libX11.so.6`
- Vulkan ICD: hardware GPU Vulkan driver or Mesa Lavapipe (`mesa-vulkan-drivers`) for headless CI
- `curl` (optional, for runtime wallpaper downloads)
- Ubuntu/Debian setup:
  ```bash
  sudo apt-get install -y clang mesa-vulkan-drivers vulkan-tools libwayland-dev libxkbcommon-dev libx11-dev xvfb
  ```

### macOS (`macos-arm64`, `macos-x86_64`)

- macOS 13+ with Metal GPU
- Apple Clang via Xcode Command Line Tools (`xcode-select --install`), compiling `vitro_platform_macos.m` with `-fobjc-arc`
- Apple system frameworks (configured in `packages/vitro_host/package.blood`): `Cocoa`, `QuartzCore`, `Metal`, `Foundation`
- `wgpu-native` archive: `wgpu-macos-aarch64-release.zip` (~13.5 MB) or `wgpu-macos-x86_64-release.zip` (~14.0 MB)

### Web (`wasm32` + Browser WebGPU)

- Blood `0.0.28` WASM32 target (`--target wasm32-unknown-unknown`) or Emscripten (`emcc`) fallback (see `packages/vitro_host/web/README.md`)
- Node.js 18+ (for syntax checks and Playwright test runner)
- Modern WebGPU-capable browser: Chromium/Chrome 121+, Edge 121+, Safari WebGPU, or Firefox WebGPU
- Local static HTTP server (WebGPU and ES modules require a secure context such as `http://localhost` or `https://`)

---

## 3. Build, Run & Verify Commands

Run all commands from the `tesla-gui/` workspace root.

### Workspace Pre-Flight & Release Gate (Any OS)

```bash
# Run zero-fork, vendor SHA-256, WGSL parity, C11 web bridge, JS syntax, and CI YAML checks
python3 scripts/verify_release_gate.py

# Blood type-check & VM unit tests
blood check
blood test --engine vm
```

### Windows (PowerShell)

```powershell
python scripts/fetch_wgpu_native.py --target windows-x86_64
blood build examples/counter --release -o vitro-counter.exe
$env:PATH = "$PWD\packages\vitro_host\vendor\wgpu\lib\windows-x86_64;$env:PATH"

# Interactive (auto: Vulkan first, D3D12 fallback)
.\vitro-counter.exe

# Force D3D12 or Vulkan headless PNG capture
$env:VITRO_BACKEND = "d3d12"; $env:VITRO_RENDER_MODE = "solid"
.\vitro-counter.exe --headless --out snapshots-win-d3d12-solid

$env:VITRO_BACKEND = "vulkan"; $env:VITRO_RENDER_MODE = "glass"
.\vitro-counter.exe --headless --out snapshots-win-vulkan-glass
```

### Linux (Bash)

```bash
python3 scripts/fetch_wgpu_native.py --target auto
blood build examples/counter --release -o vitro-counter
export LD_LIBRARY_PATH="$PWD/packages/vitro_host/vendor/wgpu/lib/linux-$(uname -m):${LD_LIBRARY_PATH:-}"

# Interactive (Wayland auto-detected first, X11 fallback)
./vitro-counter

# Force Wayland or X11 explicitly
VITRO_LINUX_DISPLAY=wayland ./vitro-counter
VITRO_LINUX_DISPLAY=x11 ./vitro-counter

# Headless CI (no DISPLAY / WAYLAND_DISPLAY) with Mesa Lavapipe
env -u DISPLAY -u WAYLAND_DISPLAY \
  VK_ICD_FILENAMES="/usr/share/vulkan/icd.d/lvp_icd.x86_64.json" \
  VITRO_BACKEND=vulkan VITRO_RENDER_MODE=glass \
  ./vitro-counter --headless --out snapshots-linux-glass
```

### macOS (Zsh / Bash)

```bash
python3 scripts/fetch_wgpu_native.py --target auto
blood build examples/counter --release -o vitro-counter
export DYLD_LIBRARY_PATH="$PWD/packages/vitro_host/vendor/wgpu/lib/macos-$(uname -m):${DYLD_LIBRARY_PATH:-}"

# Interactive Retina Metal window
VITRO_BACKEND=metal ./vitro-counter

# Headless Metal capture (Solid & Glass)
VITRO_BACKEND=metal VITRO_RENDER_MODE=solid ./vitro-counter --headless --out snapshots-macos-solid
VITRO_BACKEND=metal VITRO_RENDER_MODE=glass ./vitro-counter --headless --out snapshots-macos-glass
```

### Web (WASM32 + Browser WebGPU)

```bash
# Serve Web host over localhost HTTP
python3 -m http.server 8080 --directory packages/vitro_host/web
# Open http://localhost:8080/ (optional query params: ?mode=glass&fps=30)

# Syntax check & automated Playwright Headless Chromium WebGPU suite
npm --prefix packages/vitro_host/web run check:syntax
npm --prefix packages/vitro_host/web install --no-save playwright
npx --prefix packages/vitro_host/web playwright install chromium
npm --prefix packages/vitro_host/web run test:webgpu
```

---

## 4. Environment Variable Reference

| Variable | Valid Values | Default | Applies To | Behavior |
| :--- | :--- | :--- | :--- | :--- |
| `VITRO_BACKEND` | `auto`, `d3d12` (`dx12`, `directx`, `directx12`), `vulkan` (`vk`), `metal` (`mtl`), `webgpu` (`web`, `browser`) | `auto` | Native hosts (`vitro_core.c`) | Selects GPU backend (`auto`: Vulkan-first with D3D12 fallback on Windows, Vulkan on Linux, Metal on macOS). |
| `VITRO_RENDER_MODE` | `solid` (`0`), `glass` (`1`) | `solid` (`0`) | Native hosts (`vitro_core.c`) | Selects initial render mode (`solid` direct-to-swapchain vs. `glass` 2-pass Kawase blur). Web uses `?mode=solid\|glass`. |
| `VITRO_FPS_CAP` | `24`, `30`, `60`, `unlimited` (`0`, `off`) | `60` | Native hosts (`vitro_core.c`) | Controls frame pacer cadence (`vitro_pacer.h`). Web uses `?fps=24\|30\|60\|0`. |
| `VITRO_LINUX_DISPLAY` | `wayland`, `x11` | Auto (`WAYLAND_DISPLAY` -> `DISPLAY`) | Linux (`vitro_platform_linux.c`) | Forces Wayland or X11 display backend when both are available (e.g., XWayland testing). |
| `VK_ICD_FILENAMES` | Path to Vulkan ICD JSON | System default | Linux CI | Selects Mesa Lavapipe (`lvp_icd.x86_64.json`) for software headless Vulkan CI runs. |
| `LD_LIBRARY_PATH` / `DYLD_LIBRARY_PATH` | Path to `vendor/wgpu/lib/<os>-<arch>` | Unset | Linux / macOS | Locates `libwgpu_native.so` (Linux) or `libwgpu_native.dylib` (macOS) at runtime. |
| `BLOOD_CC` | C compiler binary (e.g. `clang-19`) | System default | All native hosts | Overrides the C compiler invoked by the Blood `0.0.28` toolchain. |

---

## 5. Known Platform Nuances & Invariants

### Web (`WASM32 + Browser WebGPU`)

- **rAF VSync Ceiling (`unlimited` FPS cap)**: Browsers drive presentation through `requestAnimationFrame`, which is synchronized to the display compositor's VSync rate. Setting `fps=0` (`unlimited`) runs at the browser's native display refresh ceiling (typically 60/120 Hz); `24`, `30`, and `60` caps throttle via timestamp accumulation.
- **No Main-Thread Blocking**: `nanosleep`, spin-wait loops (`vitro_pacer.h`), and synchronous `wgpuDevicePoll` are disabled on Web. The frame loop is inverted via `App.init_interactive` / `App.tick_interactive` / `App.shutdown_interactive` in `packages/vitro_ui/src/app.blood`.
- **Async PNG Export**: `vitro_host_save_png` uses async `GPUBuffer.mapAsync(GPUMapMode.READ)` with 256-byte row alignment and triggers a browser download or `onPngExported` callback.
- **Vertex-Stage Storage Buffer Requirement**: `WGSL_UI_RECT_INSTANCED` requires `adapter.limits.maxStorageBuffersInVertexStage >= 1` (standard on desktop Chrome/Edge/Firefox/Safari WebGPU). Adapters reporting `0` display an actionable diagnostic rather than throwing an unhandled error (see `packages/vitro_host/shaders/WEBGPU_CONFORMANCE.md`).
- **Clipboard & Wallpapers**: `navigator.clipboard.writeText` requires a user gesture; `paste` events and an in-memory `clipboard_buf` provide fallback when clipboard read permissions are denied. Wallpapers load from same-origin `packages/vitro_host/web/wallpapers.json` via `fetch()` + `createImageBitmap()` instead of `curl` or POSIX `opendir`.
- **Unsupported Browsers**: When `navigator.gpu` is absent or disabled, `web/boot.js` displays `#vitro-fallback` cleanly with zero unhandled promise rejections.

### macOS (`Cocoa + CAMetalLayer + Metal`)

- **Retina Logical vs. Physical Coordinates**: Blood UI layout and `VitroInput` mouse coordinates stay in logical points (`NSView` bounds with Cocoa Y flipped to top-left), while `CAMetalLayer.contentsScale = window.backingScaleFactor` allocates crisp 2× physical swapchain and offscreen textures. Moving a window between 1× and 2× displays updates `dpi_scale` live via `windowDidChangeBackingProperties:`.
- **Native Command Shortcuts**: `NSEventModifierFlagCommand` maps to Vitro's `key_ctrl` and edit shortcuts (`Cmd+C/V/X/A/Z/Y/S/D`) so macOS ergonomics work without altering `vitro_basic` text editing.
- **Metal Present Modes**: `CAMetalLayer` typically exposes `Immediate` (`displaySyncEnabled = NO`) and `Fifo` rather than `Mailbox`; `vitro_pacer_select_present_mode` degrades cleanly from `Mailbox` -> `Immediate` -> `Fifo`.
- **Executable Directory**: Resolved via `_NSGetExecutablePath()` + `realpath()` (Linux `/proc/self/exe` is not used on macOS).

### Linux (`Wayland + X11 + Vulkan`)

- **Runtime Display Loading (`dlopen`)**: `libwayland-client.so.0`, `libxkbcommon.so.0`, and `libX11.so.6` are opened dynamically at runtime. Headless CI runs (`headless = 1`, `DISPLAY` and `WAYLAND_DISPLAY` unset) succeed even when no display server is running.
- **Fractional & HiDPI Scaling**: Wayland supports `wp_fractional_scale_manager_v1` and integer `wl_output` scale factors while keeping Blood UI coordinates in logical units.
- **Idle Sleep**: `poll()` waits on the Wayland display fd or X11 connection fd (infinite in Solid mode while draining background pointer moves outside UI bounds; 50 ms timeout in Glass mode).

### Windows (`Win32 + Vulkan/D3D12`)

- **Backend Order**: `VITRO_BACKEND=auto` prefers Vulkan (`backend_id = 2`) and falls back cleanly to D3D12 (`backend_id = 1`).
- **Idle Sleep & Clipboard**: Uses `MsgWaitForMultipleObjectsEx` with `WM_MOUSEMOVE` outside-UI filtering and Win32 `CF_UNICODETEXT` clipboard.

---

## 6. CI Matrix & Release Sign-Off

The automated multi-platform CI workflow lives in `.github/workflows/ci-multiplatform.yml` and runs five coordinated jobs:

1. **`preflight-and-shaders` (`ubuntu-latest`)**: Runs `python3 scripts/verify_release_gate.py` (zero-fork check, vendor manifest & SHA-256 parity, `package.blood` checks, WGSL shader parity, Web bundle & WASM magic check, C11 `vitro_platform_web.c` `_Static_assert` compile, CI YAML validation) and `npm --prefix packages/vitro_host/web run check:syntax`.
2. **`windows` (`windows-latest`)**: Fetches pinned `windows-x86_64` `wgpu-native`, compiles `vitro_core.c` + `vitro_platform_win32.c`, and runs Blood checks/tests + headless D3D12 & Vulkan Solid/Glass verification.
3. **`linux` (`ubuntu-latest`)**: Fetches pinned `linux-x86_64` `wgpu-native`, compiles `vitro_core.c` + `vitro_platform_linux.c` (Wayland + X11), and runs Blood checks/tests + headless Lavapipe & Xvfb smoke verification.
4. **`macos` (`macos-14`, Apple Silicon `arm64`)**: Fetches pinned `macos-arm64` `wgpu-native`, compiles `vitro_core.c` + `vitro_platform_macos.m` (`-fobjc-arc`), and runs Blood checks/tests + headless Metal Solid/Glass verification.
5. **`web` (`ubuntu-latest`)**: Compiles `vitro_platform_web.c`, verifies `vitro_counter.wasm` and JS syntax, installs Playwright Chromium, and executes `packages/vitro_host/web/tests/webgpu.spec.mjs`.
