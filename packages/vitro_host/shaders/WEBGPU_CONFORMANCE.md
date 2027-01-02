# Vitro Shared Shader & WebGPU Spec Conformance Specification (Phase 3)

This document defines the WebGPU specification conformance contract for Vitro's five shared WGSL shaders, GPU buffer layouts, render target formats, and texture upload/readback paths across Windows (D3D12/Vulkan), Linux (Vulkan), macOS (Metal), and Web (Browser WebGPU / Dawn / wgpu / WebKit).

---

## 1. Single Source of Truth

All five WGSL shaders live canonically in `packages/vitro_host/shaders/`:

| Symbol | Canonical File | Entry Points | Bind Group 0 Layout |
| :--- | :--- | :--- | :--- |
| `WGSL_SCENE_GEN` | `scene_gen.wgsl` | `vs_main`, `fs_main` | `b0`: uniform `SceneUniforms` (32 B); `b1`: `texture_2d<f32>` (`wp_tex_a`); `b2`: `texture_2d<f32>` (`wp_tex_b`); `b3`: filtering `sampler` |
| `WGSL_KAWASE` | `kawase.wgsl` | `vs_main`, `fs_main` | `b0`: uniform `BlurUniforms` (16 B); `b1`: `texture_2d<f32>` (`src_tex`); `b2`: filtering `sampler` |
| `WGSL_SCENE_BLIT` | `scene_blit.wgsl` | `vs_main`, `fs_main` | `b0`: `texture_2d<f32>` (`scene_tex`); `b1`: filtering `sampler` |
| `WGSL_GLASS_INSTANCED` | `glass_instanced.wgsl` | `vs_instanced`, `fs_instanced`, `vs_group`, `fs_group`, `vs_lens`, `fs_lens` | `b0`: uniform `GlassUniforms` (6,352 B); `b1`: `texture_2d<f32>` (`scene_tex`); `b2`: `texture_2d<f32>` (`blur_tex`); `b3`: filtering `sampler` |
| `WGSL_UI_RECT_INSTANCED` | `ui_rect_instanced.wgsl` | `vs_rect`, `fs_rect`, `vs_glyph`, `fs_glyph` | `b0`: read-only storage `UiUniforms` (245,776 B, Vertex + Fragment); `b1`: `texture_2d<f32>` (`font_atlas`); `b2`: filtering `sampler` |

`packages/vitro_host/native/shaders.h` and `packages/vitro_host/web/shaders.js` are deterministically generated from `packages/vitro_host/shaders/*.wgsl` via:

```bash
python3 scripts/sync_shaders.py --generate
python3 scripts/sync_shaders.py --check
```

Zero optional WGSL `enable` extensions are used in any shader. All integer inter-stage outputs (`@location(1) idx: u32`) explicitly specify `@interpolate(flat)`. All non-uniform fragment texture fetches use `textureSampleLevel(..., 0.0)`, and `WGSL_KAWASE`'s `textureSample` calls execute strictly inside uniform control flow (`if (u.mode == 0u)` where `u` is `var<uniform>`).

---

## 2. C-to-WGSL GPU Struct Layout & Alignment Matrix

Every GPU buffer struct is verified at compile time via C11 `_Static_assert` in `packages/vitro_host/native/vitro_core.c` and cross-checked against `naga`'s WGSL layout engine:

| C Struct | WGSL Struct | Byte Size | 16B Aligned | Key Member Offsets | Address Space |
| :--- | :--- | ---: | :--- | :--- | :--- |
| `SceneUniformsGPU` | `SceneUniforms` | 32 B | Yes (2×16) | `res_x/y` @ +0, `wallpaper_id` @ +8, `fade_t` @ +12, `aspect_a` @ +16, `aspect_b` @ +20, `has_a` @ +24, `has_b` @ +28 | `uniform` |
| `BlurUniformsGPU` | `BlurUniforms` | 16 B | Yes (1×16) | `tx/ty` @ +0, `offset` @ +8, `mode` @ +12 | `uniform` |
| `VitroGlassPill` | `GlassPill` | 96 B | Yes (6×16) | 20×`f32` (+0..+76), 4×`i32` (+80..+92) | `uniform` array elem |
| `GlassUniformsGPU` | `GlassUniforms` | 6,352 B | Yes (397×16) | `res_x/y` @ +0, `pill_count` @ +8, `group_cluster_count` @ +12, `group_bboxes[8]` @ +16, `group_masks[4]` @ +144, `pills[64]` @ +208 | `uniform` |
| `VitroUiRect` | `UiRect` | 64 B | Yes (4×16) | 16×`f32` (+0..+60) | `storage, read` elem |
| `UiGlyphGPU` | `UiGlyph` | 48 B | Yes (3×16) | 12×`f32` (+0..+44) | `storage, read` elem |
| `UiStorageGPU` | `UiUniforms` | 245,776 B | Yes (15,361×16) | `res_x/y` @ +0, `rect_count` @ +8, `glyph_count` @ +12, `rects[768]` @ +16, `glyphs[4096]` @ +49,168 | `storage, read` |

---

## 3. Core WebGPU Limits & Fallback Policy

| WebGPU Limit | Core Spec Minimum | Vitro Requirement | Headroom |
| :--- | ---: | ---: | :--- |
| `maxUniformBufferBindingSize` | 65,536 B (64 KiB) | 6,352 B (`GlassUniformsGPU`) | 10.3× headroom |
| `maxStorageBufferBindingSize` | 134,217,728 B (128 MiB) | 245,776 B (`UiStorageGPU`) | 546× headroom |
| `maxStorageBuffersInVertexStage` | 8 (Core); 0 (Compat/legacy mobile) | 1 (`WGSL_UI_RECT_INSTANCED`) | Verified at runtime |
| `maxBindGroups` | 4 | 1 (`@group(0)`) | 4× headroom |
| `maxBindingsPerBindGroup` | 1,000 | 4 (max in `scene_gen` / `glass_instanced`) | 250× headroom |
| `maxTextureDimension2D` | 8,192 | 512 (font atlas) / swapchain size | 16× headroom |

### Fallback Policy for `maxStorageBuffersInVertexStage == 0`

`WGSL_UI_RECT_INSTANCED` binds `var<storage, read> u: UiUniforms` with `WGPUShaderStage_Vertex | WGPUShaderStage_Fragment` so `vs_rect` and `vs_glyph` read instance bounds directly from the storage buffer.

- **Core WebGPU desktop browsers** (Chrome/Edge Dawn, Firefox wgpu, Safari WebKit) and native `wgpu-native` (D3D12, Vulkan, Metal) report `maxStorageBuffersInVertexStage >= 8`.
- **Runtime detection**: Both `vitro_core.c` (`wgpuAdapterGetLimits`) and the Web host (`adapter.limits.maxStorageBuffersInVertexStage`) check this limit explicitly during initialization and emit an actionable diagnostic (`[vitro][webgpu] ERROR: maxStorageBuffersInVertexStage=0 < 1`) rather than failing with an opaque pipeline creation error.
- **Documented fallback policy (if an adapter reports `0`)**:
  1. On Phase 4 Web init, display the explicit compatibility diagnostic and abort WebGPU pipeline creation cleanly without throwing an unhandled rejection.
  2. If future support for WebGPU Compatibility Mode / legacy mobile GLES adapters (`maxStorageBuffersInVertexStage == 0`) is prioritized, the drop-in shader path is to pass per-instance `UiRect` (64 B) / `UiGlyph` (48 B) attributes via an instanced `GPUVertexBufferLayout` (`stepMode: "instance"`) while keeping `UiUniforms` in fragment-only storage (`maxStorageBuffersInFragmentStage >= 4`). This requires zero changes to `vitro_basic`, `vitro_basic_glass`, `vitro_solid`, or `vitro_ui`.

---

## 4. Render Target & Texture Format Conformance

Every texture format used by Vitro is a mandatory Core WebGPU format requiring zero optional features:

| Resource | Format | Usage | Optional Extensions |
| :--- | :--- | :--- | :--- |
| `half_tex`, `qtr_tex`, `blur_tex` | `rgba8unorm` | `RENDER_ATTACHMENT \| TEXTURE_BINDING` | None |
| `wp_tex_a`, `wp_tex_b` | `rgba8unorm` | `TEXTURE_BINDING \| COPY_DST` | None |
| `font_tex` (512×512 Dual Inter + Noto Sans) | `r8unorm` | `TEXTURE_BINDING \| COPY_DST` | None |
| `scene_tex`, `offscreen_tex`, `ui_snap_tex`, Swapchain | `bgra8unorm` or `rgba8unorm` (preferred canvas/surface format) | `RENDER_ATTACHMENT \| TEXTURE_BINDING \| COPY_SRC/DST` | None |

---

## 5. Texture Upload & Readback Alignment Audit

- **Font atlas upload (`vitro_core.c` `wgpuQueueWriteTexture`)**:
  - Dimensions: `512 × 512`, `WGPUTextureFormat_R8Unorm` (1 byte/pixel), total 262,144 bytes.
  - `layout.offset = 0`, `layout.bytesPerRow = 512` (exact `2 × 256` multiple), `layout.rowsPerImage = 512`.
  - Valid under both `queue.writeTexture` and `copyBufferToTexture` (256-byte row alignment satisfied).
- **Wallpaper upload (`create_rgba8_texture` `wgpuQueueWriteTexture`)**:
  - Format: `WGPUTextureFormat_RGBA8Unorm` (4 bytes/pixel), `layout.offset = 0`, `layout.bytesPerRow = w * 4`, `layout.rowsPerImage = h`.
  - Per W3C WebGPU spec §19.2 (`GPUQueue.writeTexture`), `bytesPerRow` does not require 256-byte alignment (only `>= bytesPerBlock * width`); `copyBufferToTexture` is not used here.
- **PNG readback (`vitro_host_save_png` `wgpuCommandEncoderCopyTextureToBuffer`)**:
  - Computes `unpadded = w * 4`, `padded = (unpadded + 255u) & ~255u`, `buf_size = (uint64_t)padded * h`.
  - `dst.layout.bytesPerRow = padded` (always a multiple of 256, satisfying W3C WebGPU spec §16.2 `copyTextureToBuffer`), `dst.layout.rowsPerImage = h`.
  - Staging buffer size `buf_size` is always a multiple of 256 (and therefore a multiple of 4, satisfying `GPUBuffer.mapAsync` size alignment).
  - Channel un-swizzling (`BGRA -> RGBA`) checks `G.surface_format == BGRA8Unorm || BGRA8UnormSrgb` consistently across D3D12, Vulkan, Metal, and WebGPU.
