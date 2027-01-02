<div align="center">

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="./docs/assets/vitro-banner-dark.svg">
  <source media="(prefers-color-scheme: light)" srcset="./docs/assets/vitro-banner-light.svg">
  <img alt="Vitro (tesla-gui) — GPU-Accelerated Liquid Glass & Solid UI Library for Blood" src="./docs/assets/vitro-banner-light.svg" width="100%">
</picture>

<br>

**GPU-accelerated Liquid Glass & Solid UI component library for [Blood](https://blood-lang.org) (`v0.0.28`) — zero-fork across Windows, Linux, macOS, and Web (WebGPU).**

<p>
  <img src="https://img.shields.io/badge/version-v0.10.0-0EA5E9?style=flat-square" alt="Version v0.10.0">
  <img src="https://img.shields.io/badge/Blood-0.0.28-6366F1?style=flat-square" alt="Blood 0.0.28">
  <img src="https://img.shields.io/badge/wgpu--native-v29.0.1.1-0F172A?style=flat-square" alt="wgpu-native v29.0.1.1">
  <img src="https://img.shields.io/badge/platforms-Windows%20%7C%20Linux%20%7C%20macOS%20%7C%20Web-10B981?style=flat-square" alt="Platforms">
  <img src="https://img.shields.io/badge/GPU-Vulkan%20%7C%20D3D12%20%7C%20Metal%20%7C%20WebGPU-A855F7?style=flat-square" alt="GPU Backends">
  <img src="https://img.shields.io/badge/components-12%20Dual--Mode-F59E0B?style=flat-square" alt="12 Dual-Mode Components">
</p>

<p>
  <a href="./docs/getting-started.md"><b>Getting Started</b></a> &nbsp;·&nbsp;
  <a href="./docs/components/index.md"><b>Components (12)</b></a> &nbsp;·&nbsp;
  <a href="./docs/styling-and-glass.md"><b>Glass &amp; Styling</b></a> &nbsp;·&nbsp;
  <a href="./docs/architecture.md"><b>Architecture</b></a> &nbsp;·&nbsp;
  <a href="./docs/platforms.md"><b>Platforms</b></a> &nbsp;·&nbsp;
  <a href="./CHANGELOG.md"><b>Changelog</b></a>
</p>

</div>

<p align="center">
  <img src="./docs/glasssurface-windows-vega.png" alt="Vitro Liquid Glass rendering on Windows Vulkan (AMD Radeon RX Vega 11) with live Inspector" width="92%">
  <br>
  <sub><i>Real-time SDF Liquid Glass refraction, chromatic dispersion, and live optical inspector running on Windows Vulkan (AMD Radeon RX Vega 11).</i></sub>
</p>

---

## Why Vitro?

Vitro pairs a clean, fluent Blood builder API (`vitro_ui`) with a high-efficiency WebGPU rendering engine (`vitro_host`) so you can ship crisp opaque **Solid** apps or tactile **Liquid Glass** interfaces from the exact same component code.

| Capability | What You Get |
| :--- | :--- |
| **100% Zero-Fork Multi-Platform** | Identical Blood UI packages (`vitro_basic`, `vitro_basic_glass`, `vitro_solid`, `vitro_ui`) and 5 canonical WGSL shaders run unchanged on **Windows**, **Linux**, **macOS**, and **Web (WASM32 + WebGPU)**. |
| **Dual Solid & Liquid Glass Twins** | Switch any widget or entire app between **Solid** (opaque Sequoia/iOS 18 style, zero glass GPU cost) and **Glass** (2-pass half-res Kawase blur, SDF edge refraction, chromatic dispersion, dual-lobe specular rims) at runtime with zero layout shift. |
| **True 0% Idle GPU & Tile-Hash Damage** | 64×64 spatial tile-hash damage tracking, scissored partial redraws, and native OS idle sleep (`MsgWaitForMultipleObjectsEx`, `poll()`, `NSApp`, 0-submit Web rAF) keep idle GPU usage at **`0.00%`**. |
| **Fluent Builder API + Core Escape Hatch** | Chainable `.id()`, `.at()`, `.in_rect()`, `.glass()`, `.refraction()`, and `.on_click()` ergonomics with direct `.core()` access to underlying `vitro_basic` structs whenever you need low-level control. |
| **Velocity-Preserving Spring Physics** | 1/240 s fixed sub-stepped springs with `response` / `damping_ratio` presets — interruptible mid-flight with zero jumps. |
| **Shared 5-Shader WebGPU Pipeline** | Five spec-conformant WGSL shaders (`scene_gen`, `kawase`, `scene_blit`, `glass_instanced`, `ui_rect_instanced`) with compile-time C11 `_Static_assert` layout verification and zero optional WGSL extensions. |

---

## Quick Start

> [!IMPORTANT]
> **Prerequisites:** Blood toolchain `0.0.28` (`#de7e0ab5`), Python 3.11+, and a C11 compiler (MSVC/Clang/GCC). Native builds fetch pinned `wgpu-native v29.0.1.1` (~13.5–16.3 MB depending on OS) with SHA-256 verification. See [`docs/platforms.md`](./docs/platforms.md) for OS-specific packages.

### 1. Fetch `wgpu-native` & Verify Workspace

```bash
# Fetch pinned wgpu-native v29.0.1.1 for your OS/arch (Windows, Linux, or macOS)
python3 scripts/fetch_wgpu_native.py --target auto

# Type-check & run Blood VM unit tests
blood check
blood test --engine vm
```

### 2. Build & Run the Counter Example

<details open>
<summary><b>Windows (PowerShell)</b></summary>

```powershell
blood build examples/counter --release -o vitro-counter.exe
$env:PATH = "$PWD\packages\vitro_host\vendor\wgpu\lib\windows-x86_64;$env:PATH"

# Interactive (Vulkan default, D3D12 fallback)
.\vitro-counter.exe

# Start directly in Liquid Glass mode
.\vitro-counter.exe --mode glass
```

</details>

<details>
<summary><b>Linux (Bash — Wayland / X11 / Headless Vulkan)</b></summary>

```bash
blood build examples/counter --release -o vitro-counter
export LD_LIBRARY_PATH="$PWD/packages/vitro_host/vendor/wgpu/lib/linux-$(uname -m):${LD_LIBRARY_PATH:-}"

# Interactive (auto-detects Wayland, falls back to X11)
./vitro-counter

# Headless PNG capture + benchmark
./vitro-counter --headless --out snapshots
```

</details>

<details>
<summary><b>macOS (Zsh / Bash — Apple Silicon &amp; Intel Metal)</b></summary>

```bash
blood build examples/counter --release -o vitro-counter
export DYLD_LIBRARY_PATH="$PWD/packages/vitro_host/vendor/wgpu/lib/macos-$(uname -m):${DYLD_LIBRARY_PATH:-}"

VITRO_BACKEND=metal ./vitro-counter
```

</details>

<details>
<summary><b>Web (WASM32 + Browser WebGPU)</b></summary>

```bash
# Serve the Web host locally (requires localhost/HTTPS for WebGPU)
python3 -m http.server 8080 --directory packages/vitro_host/web
# Open http://localhost:8080/?mode=glass&fps=60
```

See [`packages/vitro_host/web/README.md`](./packages/vitro_host/web/README.md) for WASM32 build & Playwright WebGPU tests.

</details>

### 3. Minimal Dual-Mode App in Blood

```blood
let app = vitro_ui.builder.app("Vitro Counter")
    .size(800, 520)
    .solid() // Press M or F6 at runtime to toggle Solid <-> Liquid Glass

let card = vitro_ui.builder.surface("Vitro Counter")
    .id("counter_card")
    .subtitle("Solid & Liquid Glass")
    .size(420.0, 312.0)
    .at(190.0, 104.0)
    .elevated()

let btn_inc = vitro_ui.builder.button("+ Increment")
    .id("btn_inc")
    .prominent()
    .width(140.0)
    .at(400.0, 290.0)
    .glass_props(vitro_ui.builder.glass_crystal())

let count: i64 = 0

app.run { mut frame =>
    if frame.mode_changed {
        card.set_mode(frame.mode())
        btn_inc.set_mode(frame.mode())
    }
    let _ = card.step(mut frame)
    if btn_inc.step(mut frame) { count += 1 }

    frame.begin_draw()
    card.render(mut frame)
    btn_inc.render(mut frame)
    frame.draw_text_centered(190.0, 180.0, 420.0, 64.0, 3.0, "${count}", 1.0)
}
```

> [!TIP]
> Built-in runtime hotkeys in `examples/counter`: **`M` / `F6`** toggles Solid ↔ Liquid Glass, **`F` / `F7`** cycles FPS cap (`24` / `30` / `60` / `unlimited`), **`T`** toggles Dark/Light theme, **`S`** saves a verified PNG screenshot, and **`Esc`** quits.

---

## Architecture at a Glance

```mermaid
flowchart TB
    App["Your App / Examples<br/>(examples/counter, basics_showcase)"] --> UI["vitro_ui<br/>Fluent Builder API · App/Frame · SurfaceMode · GlassProps · UiEvents"]
    UI --> Solid["vitro_solid<br/>Opaque Sequoia/iOS 18 Twins<br/>(push_rect only · 0 glass cost)"]
    UI --> Glass["vitro_basic_glass<br/>Liquid Glass Twins<br/>(push_pill · Kawase · SDF merge)"]
    Solid --> Basic["vitro_basic<br/>Shared Core State · Layout Solver · 1/240s Springs · SceneRegistry"]
    Glass --> Basic
    Basic --> Host["vitro_host (PAL + Shared Core)<br/>vitro_core.c · 64×64 Tile-Hash Damage · 5 Canonical WGSL Shaders"]
    Host --> Win["Windows<br/>Win32 · Vulkan / D3D12"]
    Host --> Lin["Linux<br/>Wayland / X11 · Vulkan"]
    Host --> Mac["macOS<br/>Cocoa / CAMetalLayer · Metal"]
    Host --> Web["Web<br/>WASM32 · Browser WebGPU"]
```

Read the full deep dive in [`docs/architecture.md`](./docs/architecture.md).

---

## 12 Dual-Mode Components

Every component in `vitro_ui` ships with both **Solid** and **Glass** rendering twins, shared `GlassProps` optical overrides, and a `.core()` escape hatch. Browse the full catalog in [`docs/components/index.md`](./docs/components/index.md).

| Component | Struct | Builder Factory | Category | Reference |
| :--- | :--- | :--- | :--- | :--- |
| **Button** | `UiButton` | `vitro_ui.builder.button(label)` | Controls | [`button.md`](./docs/components/button.md) |
| **Toggle** | `UiToggle` | `vitro_ui.builder.toggle(label)` | Controls | [`toggle.md`](./docs/components/toggle.md) |
| **Slider** | `UiSlider` | `vitro_ui.builder.slider(label)` | Controls | [`slider.md`](./docs/components/slider.md) |
| **Stepper** | `UiStepper` | `vitro_ui.builder.stepper(label)` | Controls | [`stepper.md`](./docs/components/stepper.md) |
| **TextField** | `UiTextField` | `vitro_ui.builder.textfield(placeholder)` | Text Input | [`textfield.md`](./docs/components/textfield.md) |
| **SearchField** | `UiSearchField` | `vitro_ui.builder.searchfield(placeholder)` | Text Input | [`searchfield.md`](./docs/components/searchfield.md) |
| **Segmented** | `UiSegmented` | `vitro_ui.builder.segmented(items)` | Navigation | [`segmented.md`](./docs/components/segmented.md) |
| **TabBar** | `UiTabBar` | `vitro_ui.builder.tabbar(tabs)` | Navigation | [`tabbar.md`](./docs/components/tabbar.md) |
| **Surface** | `UiSurface` | `vitro_ui.builder.surface(title)` | Containers | [`surface.md`](./docs/components/surface.md) |
| **Layout** | `UiLayout` | `column()`, `row()`, `stack()`, `align_center()`, `padding_all()`, `spacer()` | Containers | [`layout.md`](./docs/components/layout.md) |
| **TextLabel** | `UiTextLabel` | `vitro_ui.builder.text_label(text)` | Display | [`text_label.md`](./docs/components/text_label.md) |
| **Image** | `UiImage` | `vitro_ui.builder.image(source_path)` | Display | [`image.md`](./docs/components/image.md) |

---

## Verified Performance Highlights

| Scenario | Environment | Result | Notes |
| :--- | :--- | :--- | :--- |
| **Idle Window GPU Usage** | Windows Vulkan (AMD Radeon RX Vega 11) | **`0.00%` GPU** | Native idle sleep (`MsgWaitForMultipleObjectsEx`) + zero-diff short-circuit |
| **Synthetic Hover Sweep** | Windows Vulkan (AMD Radeon RX Vega 11) | **`0.00%` GPU** | 64×64 tile-hash damage (`128×64` scissor, `0/15` pills, `8/264` rects) |
| **Damage-Region Drag (1080p)** | Linux Vulkan (`llvmpipe` software) | **`p50 = 2.91 ms`** (`343.36 FPS`) | **14.3× faster** than v0.7.2 (`29/30` partial scissor hits; `0.84 ms` on static wallpaper) |
| **Full Cached Frame (1080p)** | Linux Vulkan (`llvmpipe` software) | **`p50 = 32.54 ms`** (`30.73 FPS`) | **-21.9%** vs v0.7.2 (`41.65 ms`); `CopyTextureToTexture` blit `1.08 ms` (-88.6%) |

> [!NOTE]
> Software `llvmpipe` numbers are headless regression benchmarks (CPU-emulated Vulkan), not hardware ceilings. On real desktop GPUs with a 60 Hz display cap, steady 58–60 FPS reflects the display refresh ceiling rather than a GPU limit.

---

## Documentation

Vitro's documentation is organized around the [Diátaxis](https://diataxis.fr) framework — start at the [**Documentation Hub (`docs/README.md`)**](./docs/README.md) or jump directly to what you need:

| Quadrant | Document | Best For |
| :--- | :--- | :--- |
| **Tutorial** | [`docs/getting-started.md`](./docs/getting-started.md) | Building and running your first dual-mode Vitro app end to end |
| **How-To Guide** | [`docs/styling-and-glass.md`](./docs/styling-and-glass.md) | Switching Solid/Glass, tuning `GlassProps`, SDF group merging, themes & FPS caps |
| **Reference** | [`docs/components/index.md`](./docs/components/index.md) | Full props, defaults, and examples for all 12 `vitro_ui` components |
| **Reference & Ops** | [`docs/platforms.md`](./docs/platforms.md) | Prerequisites, build commands, env vars, CI matrix, and OS nuances |
| **Explanation** | [`docs/architecture.md`](./docs/architecture.md) | 4-layer zero-fork design, Kawase + SDF shaders, tile-hash damage, spring physics |
| **Specs** | [`packages/vitro_host/shaders/WEBGPU_CONFORMANCE.md`](./packages/vitro_host/shaders/WEBGPU_CONFORMANCE.md) | Canonical WGSL shaders, C-to-WGSL struct alignment, and WebGPU limits |
| **Web Host** | [`packages/vitro_host/web/README.md`](./packages/vitro_host/web/README.md) | WASM32 build paths, Browser WebGPU runtime, and Playwright test suite |

---

## Examples & Workspace Layout

| Path | Description |
| :--- | :--- |
| `examples/counter` | Flagship dual-mode Counter using `vitro_ui.builder`, `UiLayout`, live Solid/Glass switching, and headless perf proof |
| `examples/counter_glass` | Standalone Liquid Glass Counter twin (zero lines of `vitro_solid`) for apples-to-apples GPU profiling |
| `examples/basics_showcase` | Showcases all 6 layout containers (`Padding`, `Column`, `Row`, `Spacer`, `Stack`, `Align`), `TextLabel`, and `Image` |
| `packages/vitro_ui` | High-level fluent builder-chain API, `App`/`Frame`, `SurfaceMode`, `GlassProps`, and `UiEvents` |
| `packages/vitro_basic` | Platform- and renderer-agnostic component cores, flexbox layout solver, springs, icons, and `SceneRegistry` |
| `packages/vitro_solid` | Opaque Sequoia / iOS 18 component twins (`push_rect` only, zero glass GPU cost) |
| `packages/vitro_basic_glass` | Liquid Glass component twins (`push_pill`, Kawase blur, SDF refraction & smooth-min merging) |
| `packages/vitro_host` | Multi-platform C11/ObjC/JS WebGPU host, 5 canonical WGSL shaders, and embedded Inter + Noto Sans font atlas |

---

## Release History

<details>
<summary><b>v0.10.0 Highlights</b> (click to expand — full history in <a href="./CHANGELOG.md">CHANGELOG.md</a>)</summary>

- Zero-fork multi-platform support across Windows, Linux, macOS, and Web (WASM32 + Browser WebGPU).
- Platform Abstraction Layer (`vitro_core.c` + per-OS backends) and non-blocking `App.tick_interactive()` loop.
- Standardized `wgpu-native v29.0.1.1` vendor layout with SHA-256 verification and 5-job GitHub Actions CI matrix.
- Complete Diátaxis documentation suite and redesigned README.

</details>

See [`CHANGELOG.md`](./CHANGELOG.md) for the complete release history (`v0.10.0`, `v0.9.1`, `v0.9.0`, `v0.8.0`, `v0.7.0`).
