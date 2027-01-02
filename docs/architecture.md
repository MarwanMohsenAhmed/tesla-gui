[Vitro README](../README.md) / [Docs](./README.md) / **Architecture & Rendering Pipeline**

# Architecture & Rendering Pipeline

> **Diátaxis Type:** Explanation (understanding-oriented)
> **Covers:** Why Vitro is structured into four zero-fork layers, how Solid and Liquid Glass twins share state, how the 5-shader WebGPU pipeline works, and how Vitro reaches `0.00%` idle GPU usage.

---

## 1. The Four-Layer Zero-Fork Architecture

Vitro separates UI state, visual rendering style, developer ergonomics, and OS/GPU plumbing into five workspace packages:

```mermaid
flowchart TB
    subgraph Blood["100% Portable Blood Code (Zero OS / GPU #ifdefs)"]
        UI["packages/vitro_ui<br/>Fluent Builder API · App/Frame · SurfaceMode · GlassProps · UiEvents"]
        Solid["packages/vitro_solid<br/>Opaque Sequoia/iOS 18 Twins<br/>(push_rect only)"]
        Glass["packages/vitro_basic_glass<br/>Liquid Glass Twins<br/>(push_pill · Kawase · SDF)"]
        Basic["packages/vitro_basic<br/>Pure Cores · Layout Solver · 1/240s Springs · Icons · SceneRegistry"]
        UI --> Solid
        UI --> Glass
        Solid --> Basic
        Glass --> Basic
    end

    subgraph Host["packages/vitro_host (PAL + 5 Canonical WGSL Shaders)"]
        Core["native/vitro_core.c<br/>Tile-Hash Damage · Batching · Atlas · Frame Pacer"]
        Shaders["shaders/*.wgsl<br/>scene_gen · kawase · scene_blit · glass_instanced · ui_rect_instanced"]
        Core --> Shaders
    end

    Basic --> Core
    Core --> Win["vitro_platform_win32.c<br/>Win32 · Vulkan / D3D12"]
    Core --> Lin["vitro_platform_linux.c<br/>Wayland / X11 · Vulkan"]
    Core --> Mac["vitro_platform_macos.m<br/>Cocoa · Metal"]
    Core --> Web["vitro_platform_web.c + web/vitro_web_host.js<br/>WASM32 · Browser WebGPU"]
```

### Why Separate `vitro_basic` from `vitro_solid` and `vitro_basic_glass`?
- **Zero-cost tree shaking**: An app that imports only `vitro_solid` (or `examples/counter_glass` importing only `vitro_basic_glass`) compiles zero lines of the other rendering twin.
- **Identical layout math**: `vitro_basic.layout_core` solves `Column`, `Row`, `Stack`, `Spacer`, `Padding`, and `Align` geometry identically in both modes, so toggling Solid ↔ Glass at runtime never causes layout shift.
- **Core escape hatch**: `vitro_ui` wraps both twins for convenience while exposing `.core()`, `.solid.core`, and `.glass.core` whenever an application needs direct access to spring velocity, caret state, or hit-test geometry.

---

## 2. Two-Mode Rendering Pipeline (`Solid` vs. `Glass`)

Vitro intentionally avoids running glass blur passes for opaque UI. The host switches cleanly between two pipelines based on `RENDER_MODE_SOLID` (`0`) and `RENDER_MODE_GLASS` (`1`):

```mermaid
flowchart LR
    subgraph SolidMode["Solid Mode (render_mode = 0)"]
        S1["Direct to Swapchain<br/>ui_rect_instanced.wgsl<br/>(rects + Inter/Noto glyphs)"] --> S2["Present<br/>0 blur passes · 0 glass pills"]
    end

    subgraph GlassMode["Liquid Glass Mode (render_mode = 1)"]
        G1["Cached T_scene<br/>(scene_gen.wgsl)"] --> G2["Half-Res Dual-Kawase Blur<br/>(kawase.wgsl)"]
        G1 --> G3["CopyTextureToTexture<br/>(damage rect blit)"]
        G2 --> G4["Analytical SDF Glass Pass<br/>(glass_instanced.wgsl)"]
        G3 --> G4
        G4 --> G5["UI Rects & Glyphs<br/>(ui_rect_instanced.wgsl)"]
        G5 --> G6["Scissored Offscreen -> Swapchain"]
    end
```

### The 5 Canonical WGSL Shaders

All five shaders live in `packages/vitro_host/shaders/` and are deterministically projected into `native/shaders.h` (native C hosts) and `web/shaders.js` (Browser WebGPU) with zero optional WGSL extensions:

| Shader | Purpose | Key Optimization |
| :--- | :--- | :--- |
| `scene_gen.wgsl` | Procedural backdrops & 4K photo wallpapers with dual-texture crossfade | Cached in `T_scene`; static wallpapers never trigger redraws |
| `kawase.wgsl` | 2-pass half-resolution Dual-Kawase backdrop blur | Executes strictly inside uniform control flow (`u.mode == 0u`) |
| `scene_blit.wgsl` | Fullscreen textured quad blit (fallback / web) | Native host uses zero-shader `CopyTextureToTexture` (-88.6% blit time) |
| `glass_instanced.wgsl` | Instanced pills, smooth-min SDF clusters, and `LiquidLens` 2-pass refraction | Exact analytical `sd_rounded_box_grad()` & `smin_poly_g()` (1× SDF per pill vs. 5× finite-difference taps) |
| `ui_rect_instanced.wgsl` | Instanced rounded rects, borders, shadows, and R8 font-atlas glyphs | Sharp/interior fast paths skip `length()` and `smoothstep()` where unnecessary |

For byte-exact C-to-WGSL struct layouts and WebGPU limits, see [`packages/vitro_host/shaders/WEBGPU_CONFORMANCE.md`](../packages/vitro_host/shaders/WEBGPU_CONFORMANCE.md).

---

## 3. How Vitro Achieves `0.00%` Idle GPU Usage

A naive immediate-mode GPU UI submits command buffers every 16.6 ms even when nothing changes on screen. Vitro eliminates idle GPU work through three cooperating mechanisms:

1. **64×64 Spatial Tile-Hash Damage (`tile_hash` / `prev_tile_hash`)**:
   - Instead of fragile index-based `memcmp` diffing (which invalidates the whole screen when a hover rect is inserted), the host hashes every submitted pill, rect, and glyph into a 64×64 spatial tile grid.
   - Only tiles whose hash changed are coalesced into scissor rects (with 2-region split damage so top-area hover and bottom status updates never merge into a full-screen redraw).
   - Active `LiquidLens` 2-pass snapshots are also scissored (`compute_lens_snap_rect()`), avoiding full-screen copies on press.
2. **Zero-Diff Short-Circuit (`dmg == -1`)**:
   - When the frame hash matches the previous frame, the host skips buffer uploads and composite passes completely, only blitting `offscreen_tex → swap_view` while backbuffers settle.
3. **OS-Native Event-Driven Idle Sleep**:
   - Once swapchain backbuffers settle, the platform backend blocks on the OS event queue instead of spinning:
     - **Windows**: `MsgWaitForMultipleObjectsEx` (filtering out `WM_MOUSEMOVE` outside interactive UI bounds)
     - **Linux**: `poll()` on the Wayland display fd or X11 connection fd
     - **macOS**: `[NSApp nextEventMatchingMask:untilDate:]`
     - **Web**: `requestAnimationFrame` damage-hash skip emitting `0` `GPUQueue.submit()` calls

---

## 4. Inverted Frame Loop for Native & Web Parity

Native desktop apps expect a blocking `while` loop, whereas browsers forbid blocking the main thread. `packages/vitro_ui/src/app.blood` solves this cleanly by factoring the interactive lifecycle into three non-blocking steps:

- `App.init_interactive()` — Initializes host surface, theme, and initial render config.
- `App.tick_interactive()` — Polls one frame of input, runs user update/render closure, and submits GPU work only if damaged.
- `App.shutdown_interactive()` — Releases host resources cleanly.

Native OSes simply call `tick_interactive()` in a `while` loop inside `App.run()`, while the Web host invokes `tick_interactive()` from `requestAnimationFrame` with zero changes to application code.

---

## 5. Typography & Spring Physics

- **Embedded Dual Font Atlas (`native/font_atlas.h`)**: Embeds **Inter Regular** (SIL OFL 1.1) and **Noto Sans Regular** (SIL OFL 1.1) in a single `512×512` R8 alpha atlas with exact per-family advance metrics and sub-character horizontal UV clipping for `TextField`.
- **1/240 s Fixed Sub-Stepped Springs**: All hover lifts, press squishes, gliding tab/segmented capsules, and drag-reposition animations run on `response` / `damping_ratio` spring presets — never linear easing — preserving velocity when interrupted mid-flight.
