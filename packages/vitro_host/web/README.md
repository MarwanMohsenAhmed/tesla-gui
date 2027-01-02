# Vitro Web Host (Phase 4 — WASM32 + Browser WebGPU)

This directory contains the Browser WebGPU runtime and minimal web shell for running unmodified Vitro UI applications (`examples/counter` and any `vitro_ui` app) in modern WebGPU-capable browsers.

## Architecture

- **Zero-fork UI & Shaders**: `vitro_basic`, `vitro_basic_glass`, `vitro_solid`, the 12 component modules of `vitro_ui`, and all 5 canonical WGSL shaders (`packages/vitro_host/shaders/*.wgsl` -> `web/shaders.js`) are reused verbatim.
- **Non-blocking `requestAnimationFrame` Loop**: `packages/vitro_ui/src/app.blood` factors `App.run` into `App.init_interactive()`, `App.tick_interactive()`, and `App.shutdown_interactive()` so native OSes run the synchronous `while` loop while Web invokes `tick_interactive()` from `requestAnimationFrame`.
- **Shared C Bridge (`native/vitro_platform_web.c`)**: Implements all 36 `vitro_host_*` FFI symbols for WASM32, reusing exact GPU struct layouts (verified by 19 C11 `_Static_assert`s), dual Inter + Noto Sans font atlas glyph layout (`font_atlas.h`), clip-rect UV trimming, GlassContainer smooth-min cluster merging, and 64-bit FNV-1a damage hashing with 0-submit idle skipping.
- **Browser WebGPU Runtime (`web/vitro_web_host.js`)**: Manages async `navigator.gpu` adapter/device negotiation (including `maxStorageBuffersInVertexStage >= 1` validation), 2-mode Solid direct-pass vs. Glass 2-pass half-res Kawase blur rendering, rAF FPS-cap throttling (`24`/`30`/`60`; `unlimited` is bounded by browser rAF VSync), DOM Pointer/Keyboard/DPR/`ResizeObserver` events, `Meta`->`Ctrl` macOS shortcut normalization, Clipboard, virtual `wallpapers.json` + `fetch()`/`createImageBitmap()`, and async 256-byte-aligned PNG export.

## Blood `0.0.28` WASM32 Build Pipeline (Task 4.1)

Verify whether your local Blood `0.0.28` toolchain supports direct `wasm32` codegen first:

```bash
blood --version
blood build --help | grep -i target
```

### Path 1 — Direct Blood WASM32 (Primary)

If Blood `0.0.28` supports `--target wasm32-unknown-unknown`:

```bash
blood build vitro_counter.main --target wasm32-unknown-unknown --emit cdylib -o packages/vitro_host/web/vitro_counter.wasm
```

Link `packages/vitro_host/native/vitro_platform_web.c` into `packages/vitro_host/web/vitro_counter.wasm` with undefined `"vitro_web"` imports resolved at instantiation time by `VitroWebHost.createWasmImports()`.

### Path 2 — Emscripten (`emcc`) Fallback (LLVM IR / C Emission)

If Blood `0.0.28` emits native LLVM IR or C without a built-in `wasm32` linker:

```bash
emcc -O2 \
  -Ipackages/vitro_host/native \
  packages/vitro_host/native/vitro_platform_web.c \
  <emitted_counter_ir_or_c> \
  -sSTANDALONE_WASM=1 \
  -sALLOW_MEMORY_GROWTH=1 \
  -sERROR_ON_UNDEFINED_SYMBOLS=0 \
  --no-entry \
  -o packages/vitro_host/web/vitro_counter.wasm
```

## Serving Locally

Serve `packages/vitro_host/web/` over localhost HTTP (required for ES modules, `fetch()`, and WebGPU secure context):

```bash
python3 -m http.server 8080 --directory packages/vitro_host/web
```

Open `http://localhost:8080/` (optional query params: `?mode=glass&fps=30`).

## Browser Verification Checklist

- **Chromium / Edge 121+**, **Safari WebGPU**, **Firefox WebGPU**:
  - Verify `window.__vitroHost.backendId === 4` (`WebGPU`) and zero `uncapturedErrors`.
  - Switch Solid (`0`) <-> Glass (`1`) via `M` or `F6`; confirm 0 blur passes in Solid and 2 half-res Kawase blur passes in Glass.
  - Confirm `window.__vitroHost.submitCount` stops incrementing during idle Solid frames (0 `queue.submit` calls).
  - Resize viewport and test `devicePixelRatio` 1x/2x without WebGPU validation errors.
  - Disable WebGPU (`--disable-webgpu`) and confirm `#vitro-fallback` displays cleanly with zero unhandled rejections.
