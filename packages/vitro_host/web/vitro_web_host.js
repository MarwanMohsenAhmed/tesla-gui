/**
 * Vitro Browser WebGPU Host Runtime (Phase 4 — WASM + WebGPU + rAF)
 *
 * Drives unmodified Vitro UI apps (`vitro_basic`, `vitro_basic_glass`,
 * `vitro_solid`, `vitro_ui`, `examples/counter`) in modern WebGPU browsers
 * using the exact canonical 5 WGSL shaders from `./shaders.js` and the
 * `vitro_platform_web.c` WASM linear-memory bridge.
 *
 * Preserves Vitro's honest 2-mode render architecture:
 *   - 0 = Solid: direct-to-swapchain single pass, 0 blur passes, 0% idle GPU
 *   - 1 = Glass: 2-pass half-res Kawase blur + instanced Liquid Glass composite
 */

import {
  WGSL_SCENE_GEN,
  WGSL_KAWASE,
  WGSL_SCENE_BLIT,
  WGSL_GLASS_INSTANCED,
  WGSL_UI_RECT_INSTANCED,
} from "./shaders.js";

export const VITRO_BACKEND_WEBGPU = 4;
export const VITRO_RENDER_MODE_SOLID = 0;
export const VITRO_RENDER_MODE_GLASS = 1;
export const VITRO_FPS_CAP_UNLIMITED = 0;
export const VITRO_FPS_CAP_24 = 24;
export const VITRO_FPS_CAP_30 = 30;
export const VITRO_FPS_CAP_60 = 60;

export const SCENE_UNIFORMS_BYTES = 32;
export const BLUR_UNIFORMS_BYTES = 16;
export const GLASS_UNIFORMS_BYTES = 6352;
export const UI_STORAGE_BYTES = 245776;
export const UI_GLYPHS_OFFSET = 49168;
export const FONT_ATLAS_W = 512;
export const FONT_ATLAS_H = 512;
export const VITRO_INPUT_BYTES = 176; /* 44 x 32-bit fields */

/* Default WebGPU usage flags (fallback numeric constants when running in Node tests) */
const BUFFER_USAGE = typeof GPUBufferUsage !== "undefined"
  ? GPUBufferUsage
  : { MAP_READ: 0x0001, COPY_SRC: 0x0004, COPY_DST: 0x0008, UNIFORM: 0x0040, STORAGE: 0x0080 };

const TEXTURE_USAGE = typeof GPUTextureUsage !== "undefined"
  ? GPUTextureUsage
  : { COPY_SRC: 0x01, COPY_DST: 0x02, TEXTURE_BINDING: 0x04, RENDER_ATTACHMENT: 0x10 };

const SHADER_STAGE = typeof GPUShaderStage !== "undefined"
  ? GPUShaderStage
  : { VERTEX: 0x1, FRAGMENT: 0x2, COMPUTE: 0x4 };

const MAP_MODE = typeof GPUMapMode !== "undefined"
  ? GPUMapMode
  : { READ: 0x0001, WRITE: 0x0002 };

const ALPHA_BLEND_STATE = Object.freeze({
  color: { operation: "add", srcFactor: "src-alpha", dstFactor: "one-minus-src-alpha" },
  alpha: { operation: "add", srcFactor: "one", dstFactor: "one-minus-src-alpha" },
});

/* ============================================================================
 * Minimal RFC 1950/1951 Stored-DEFLATE PNG Encoder (matches vitro_core.c)
 * ============================================================================ */
let _crc32Table = null;
function getCrc32Table() {
  if (_crc32Table) return _crc32Table;
  const tbl = new Uint32Array(256);
  for (let n = 0; n < 256; n++) {
    let c = n;
    for (let k = 0; k < 8; k++) {
      c = (c & 1) ? (0xedb88320 ^ (c >>> 1)) : (c >>> 1);
    }
    tbl[n] = c >>> 0;
  }
  _crc32Table = tbl;
  return tbl;
}

function calcCrc32(bytes) {
  const tbl = getCrc32Table();
  let c = 0xffffffff;
  for (let i = 0; i < bytes.length; i++) {
    c = tbl[(c ^ bytes[i]) & 0xff] ^ (c >>> 8);
  }
  return (c ^ 0xffffffff) >>> 0;
}

function writeBe32(buf, off, val) {
  buf[off] = (val >>> 24) & 0xff;
  buf[off + 1] = (val >>> 16) & 0xff;
  buf[off + 2] = (val >>> 8) & 0xff;
  buf[off + 3] = val & 0xff;
}

function makePngChunk(typeStr, data) {
  const out = new Uint8Array(12 + data.length);
  writeBe32(out, 0, data.length);
  for (let i = 0; i < 4; i++) out[4 + i] = typeStr.charCodeAt(i);
  out.set(data, 8);
  const crc = calcCrc32(out.subarray(4, 8 + data.length));
  writeBe32(out, 8 + data.length, crc);
  return out;
}

/**
 * Encodes an RGBA8 pixel buffer into a valid PNG byte array (zero dependencies).
 */
export function encodePngRgba(width, height, rgba) {
  const rowBytes = 1 + width * 4;
  const raw = new Uint8Array(rowBytes * height);
  for (let y = 0; y < height; y++) {
    const dstOff = y * rowBytes;
    raw[dstOff] = 0; /* filter type 0 (None) */
    raw.set(rgba.subarray(y * width * 4, (y + 1) * width * 4), dstOff + 1);
  }

  /* Compute Adler-32 over raw scanlines */
  let s1 = 1;
  let s2 = 0;
  for (let i = 0; i < raw.length; i++) {
    s1 = (s1 + raw[i]) % 65521;
    s2 = (s2 + s1) % 65521;
  }
  const adler = ((s2 << 16) | s1) >>> 0;

  /* Wrap raw scanlines in zlib stored-DEFLATE blocks (max 65535 bytes/block) */
  const maxBlock = 65535;
  const numBlocks = Math.max(1, Math.ceil(raw.length / maxBlock));
  const zlib = new Uint8Array(2 + raw.length + numBlocks * 5 + 4);
  zlib[0] = 0x78;
  zlib[1] = 0x01;
  let zOff = 2;
  let rOff = 0;
  while (rOff < raw.length || zOff === 2) {
    const rem = raw.length - rOff;
    const len = Math.min(rem, maxBlock);
    const isFinal = (rOff + len >= raw.length) ? 1 : 0;
    zlib[zOff++] = isFinal;
    zlib[zOff++] = len & 0xff;
    zlib[zOff++] = (len >>> 8) & 0xff;
    const nlen = (~len) & 0xffff;
    zlib[zOff++] = nlen & 0xff;
    zlib[zOff++] = (nlen >>> 8) & 0xff;
    if (len > 0) {
      zlib.set(raw.subarray(rOff, rOff + len), zOff);
      zOff += len;
      rOff += len;
    }
    if (isFinal) break;
  }
  writeBe32(zlib, zOff, adler);

  const sig = new Uint8Array([137, 80, 78, 71, 13, 10, 26, 10]);
  const ihdr = new Uint8Array(13);
  writeBe32(ihdr, 0, width);
  writeBe32(ihdr, 4, height);
  ihdr[8] = 8; /* bit depth */
  ihdr[9] = 6; /* RGBA */
  ihdr[10] = 0;
  ihdr[11] = 0;
  ihdr[12] = 0;

  const cIhdr = makePngChunk("IHDR", ihdr);
  const cIdat = makePngChunk("IDAT", zlib.subarray(0, zOff + 4));
  const cIend = makePngChunk("IEND", new Uint8Array(0));

  const png = new Uint8Array(sig.length + cIhdr.length + cIdat.length + cIend.length);
  let pOff = 0;
  png.set(sig, pOff); pOff += sig.length;
  png.set(cIhdr, pOff); pOff += cIhdr.length;
  png.set(cIdat, pOff); pOff += cIdat.length;
  png.set(cIend, pOff);
  return png;
}

export function normalizeRenderMode(mode) {
  return mode === VITRO_RENDER_MODE_GLASS ? VITRO_RENDER_MODE_GLASS : VITRO_RENDER_MODE_SOLID;
}

export function normalizeFpsCap(cap) {
  if (cap === VITRO_FPS_CAP_24 || cap === VITRO_FPS_CAP_30 || cap === VITRO_FPS_CAP_60) {
    return cap;
  }
  return VITRO_FPS_CAP_UNLIMITED;
}

function isMacBrowser() {
  if (typeof navigator === "undefined") return false;
  const plat = (navigator.userAgentData && navigator.userAgentData.platform) || navigator.platform || "";
  return /mac|iphone|ipad|ipod/i.test(plat);
}

/* ============================================================================
 * VitroWebHost Class
 * ============================================================================ */
export class VitroWebHost {
  constructor(canvas, options = {}) {
    this.canvas = canvas;
    this.options = options;
    this.backendId = VITRO_BACKEND_WEBGPU;
    this.renderMode = normalizeRenderMode(options.renderMode ?? VITRO_RENDER_MODE_SOLID);
    this.fpsCap = normalizeFpsCap(options.fpsCap ?? VITRO_FPS_CAP_60);
    this.wallpaperManifestUrl = options.wallpaperManifestUrl || "./wallpapers.json";
    this.onPngExported = options.onPngExported || null;
    this.onError = options.onError || ((msg) => console.error(msg));

    /* WebGPU handles */
    this.adapter = null;
    this.device = null;
    this.context = null;
    this.surfaceFormat = "bgra8unorm";
    this.linSampler = null;

    /* Logical vs Physical DPR dimensions */
    this.logicalWidth = Math.max(1, options.width || (canvas && canvas.clientWidth) || 800);
    this.logicalHeight = Math.max(1, options.height || (canvas && canvas.clientHeight) || 520);
    this.dpiScale = (typeof window !== "undefined" && window.devicePixelRatio) ? window.devicePixelRatio : 1.0;
    this.physWidth = Math.max(1, Math.round(this.logicalWidth * this.dpiScale));
    this.physHeight = Math.max(1, Math.round(this.logicalHeight * this.dpiScale));

    /* GPU buffers & textures */
    this.sceneUbo = null;
    this.glassUbo = null;
    this.uiSbo = null;
    this.blurDown1Ubo = null;
    this.blurUp2Ubo = null;

    this.sceneTex = null;
    this.sceneView = null;
    this.offscreenTex = null;
    this.offscreenView = null;
    this.halfTex = null;
    this.halfView = null;
    this.blurTex = null;
    this.blurView = null;
    this.fontTex = null;
    this.fontView = null;
    this.wpTexA = null;
    this.wpViewA = null;
    this.wpTexB = null;
    this.wpViewB = null;
    this.wpAspectA = 16 / 9;
    this.wpAspectB = 16 / 9;
    this.wpHasA = 0;
    this.wpHasB = 0;

    /* Pipelines & BindGroupLayouts */
    this.sceneBgl = null;
    this.kawaseBgl = null;
    this.blitBgl = null;
    this.glassBgl = null;
    this.uiBgl = null;

    this.scenePipe = null;
    this.kawasePipe = null;
    this.blitPipe = null;
    this.glassInstPipe = null;
    this.glassGrpPipe = null;
    this.glassLensPipe = null;
    this.uiRectPipe = null;
    this.uiGlyphPipe = null;

    this.sceneBg = null;
    this.down1Bg = null;
    this.up2Bg = null;
    this.blitBg = null;
    this.offscreenBlitBg = null;
    this.glassBg = null;
    this.uiBg = null;

    /* Frame loop & pacing state */
    this.rafId = 0;
    this.running = false;
    this.lastRafStepMs = 0;
    this.lastFrameTimeSec = this.nowSec();
    this.submitCount = 0;
    this.uncapturedErrors = [];
    this.lastBlurPasses = 0;

    /* DOM input, clipboard & virtual wallpaper manifest */
    this.input = this._createEmptyInput();
    this.clipboardBuf = "";
    this.wallpaperEntries = [];
    this._cleanupFns = [];
    this._wasmMemory = null;
    this._wasmExports = null;
    this._textDecoder = new TextDecoder("utf-8");
    this._textEncoder = new TextEncoder();
    this._isMac = isMacBrowser();
  }

  nowSec() {
    if (typeof performance !== "undefined" && typeof performance.now === "function") {
      return performance.now() * 0.001;
    }
    return Date.now() * 0.001;
  }

  _createEmptyInput() {
    return {
      mouse_x: 0, mouse_y: 0,
      mouse_down: 0, mouse_just_pressed: 0, mouse_just_released: 0,
      key_toggle_variant: 0, key_reset: 0, key_screenshot: 0, key_tab: 0,
      key_activate: 0, key_activate_held: 0, key_toggle_loading: 0,
      key_left: 0, key_right: 0, key_up: 0, key_down: 0,
      key_backspace: 0, key_delete: 0, key_home: 0, key_end: 0,
      key_escape: 0, key_enter: 0, key_shift: 0, key_ctrl: 0,
      key_select_all: 0, key_copy: 0, key_paste: 0, key_cut: 0,
      key_undo: 0, key_redo: 0, key_duplicate: 0, key_save: 0,
      key_cycle_render_mode: 0, key_cycle_fps_cap: 0,
      char_count: 0, char_0: 0, char_1: 0, char_2: 0, char_3: 0,
      window_width: this.logicalWidth, window_height: this.logicalHeight,
      resized: 0, should_close: 0, dt_sec: 0.01667,
    };
  }

  /* ==========================================================================
   * Async WebGPU Initialization & Capability Negotiation
   * ========================================================================== */
  async init(gpuOverride = null) {
    const gpu = gpuOverride || (typeof navigator !== "undefined" ? navigator.gpu : null);
    if (!gpu) {
      return {
        ok: false,
        code: "NO_WEBGPU",
        reason: "WebGPU (navigator.gpu) is not available in this browser.",
      };
    }

    const adapter = await gpu.requestAdapter({ powerPreference: "high-performance" });
    if (!adapter) {
      return {
        ok: false,
        code: "NO_ADAPTER",
        reason: "No compatible WebGPU graphics adapter was found.",
      };
    }

    /* Phase 3 WEBGPU_CONFORMANCE.md §3 capability check */
    const limits = adapter.limits || {};
    const maxVertStorage = limits.maxStorageBuffersInVertexStage ?? 8;
    if (maxVertStorage < 1) {
      const msg = "[vitro][webgpu] ERROR: maxStorageBuffersInVertexStage=0 < 1 (required by WGSL_UI_RECT_INSTANCED)";
      this.onError(msg);
      return { ok: false, code: "UNSUPPORTED_LIMITS", reason: msg };
    }
    if ((limits.maxUniformBufferBindingSize ?? 65536) < GLASS_UNIFORMS_BYTES) {
      const msg = `[vitro][webgpu] ERROR: maxUniformBufferBindingSize < ${GLASS_UNIFORMS_BYTES}`;
      this.onError(msg);
      return { ok: false, code: "UNSUPPORTED_LIMITS", reason: msg };
    }
    if ((limits.maxStorageBufferBindingSize ?? 134217728) < UI_STORAGE_BYTES) {
      const msg = `[vitro][webgpu] ERROR: maxStorageBufferBindingSize < ${UI_STORAGE_BYTES}`;
      this.onError(msg);
      return { ok: false, code: "UNSUPPORTED_LIMITS", reason: msg };
    }

    const device = await adapter.requestDevice();
    if (!device) {
      return { ok: false, code: "NO_DEVICE", reason: "Failed to acquire WebGPU logical device." };
    }

    this.adapter = adapter;
    this.device = device;
    if (typeof device.addEventListener === "function") {
      device.addEventListener("uncapturederror", (ev) => {
        const msg = `[vitro][webgpu] uncaptured error: ${ev && ev.error ? ev.error.message : String(ev)}`;
        this.uncapturedErrors.push(msg);
        this.onError(msg);
      });
    }

    this.surfaceFormat = typeof gpu.getPreferredCanvasFormat === "function"
      ? gpu.getPreferredCanvasFormat()
      : "bgra8unorm";

    if (this.canvas && typeof this.canvas.getContext === "function") {
      this.context = this.canvas.getContext("webgpu");
      if (!this.context) {
        return { ok: false, code: "NO_CONTEXT", reason: "Failed to acquire canvas WebGPU context." };
      }
      this._configureCanvas();
    }

    this._createCoreResources();
    this._attachDomListeners();
    await this.loadWallpaperManifest();

    return {
      ok: true,
      backendId: this.backendId,
      surfaceFormat: this.surfaceFormat,
      logicalWidth: this.logicalWidth,
      logicalHeight: this.logicalHeight,
      physWidth: this.physWidth,
      physHeight: this.physHeight,
      dpiScale: this.dpiScale,
    };
  }

  _configureCanvas() {
    if (!this.canvas || !this.context || !this.device) return;
    this.physWidth = Math.max(1, Math.round(this.logicalWidth * this.dpiScale));
    this.physHeight = Math.max(1, Math.round(this.logicalHeight * this.dpiScale));
    this.canvas.width = this.physWidth;
    this.canvas.height = this.physHeight;
    this.context.configure({
      device: this.device,
      format: this.surfaceFormat,
      usage: TEXTURE_USAGE.RENDER_ATTACHMENT | TEXTURE_USAGE.COPY_SRC,
      alphaMode: "opaque",
    });
  }

  _makePipeline(shaderModule, vsEntry, fsEntry, bgl, format, alphaBlend) {
    const layout = this.device.createPipelineLayout({ bindGroupLayouts: [bgl] });
    const target = { format, writeMask: 0xf };
    if (alphaBlend) target.blend = ALPHA_BLEND_STATE;
    return this.device.createRenderPipeline({
      layout,
      vertex: { module: shaderModule, entryPoint: vsEntry },
      fragment: { module: shaderModule, entryPoint: fsEntry, targets: [target] },
      primitive: { topology: "triangle-list" },
      multisample: { count: 1, mask: 0xffffffff },
    });
  }

  _createFallbackWallpaperTex() {
    const tex = this.device.createTexture({
      size: { width: 1, height: 1, depthOrArrayLayers: 1 },
      format: "rgba8unorm",
      usage: TEXTURE_USAGE.TEXTURE_BINDING | TEXTURE_USAGE.COPY_DST,
    });
    this.device.queue.writeTexture(
      { texture: tex },
      new Uint8Array([20, 24, 36, 255]),
      { bytesPerRow: 4, rowsPerImage: 1 },
      { width: 1, height: 1, depthOrArrayLayers: 1 }
    );
    return tex;
  }

  _createCoreResources() {
    this.linSampler = this.device.createSampler({
      minFilter: "linear",
      magFilter: "linear",
      addressModeU: "clamp-to-edge",
      addressModeV: "clamp-to-edge",
    });

    this.sceneUbo = this.device.createBuffer({
      size: SCENE_UNIFORMS_BYTES,
      usage: BUFFER_USAGE.UNIFORM | BUFFER_USAGE.COPY_DST,
    });
    this.uiSbo = this.device.createBuffer({
      size: UI_STORAGE_BYTES,
      usage: BUFFER_USAGE.STORAGE | BUFFER_USAGE.COPY_DST,
    });

    /* Bind Group Layouts (matching Phase 3 WEBGPU_CONFORMANCE.md §1) */
    this.sceneBgl = this.device.createBindGroupLayout({
      entries: [
        { binding: 0, visibility: SHADER_STAGE.FRAGMENT, buffer: { type: "uniform" } },
        { binding: 1, visibility: SHADER_STAGE.FRAGMENT, texture: { sampleType: "float", viewDimension: "2d" } },
        { binding: 2, visibility: SHADER_STAGE.FRAGMENT, texture: { sampleType: "float", viewDimension: "2d" } },
        { binding: 3, visibility: SHADER_STAGE.FRAGMENT, sampler: { type: "filtering" } },
      ],
    });
    this.blitBgl = this.device.createBindGroupLayout({
      entries: [
        { binding: 0, visibility: SHADER_STAGE.FRAGMENT, texture: { sampleType: "float", viewDimension: "2d" } },
        { binding: 1, visibility: SHADER_STAGE.FRAGMENT, sampler: { type: "filtering" } },
      ],
    });
    this.uiBgl = this.device.createBindGroupLayout({
      entries: [
        { binding: 0, visibility: SHADER_STAGE.VERTEX | SHADER_STAGE.FRAGMENT, buffer: { type: "read-only-storage" } },
        { binding: 1, visibility: SHADER_STAGE.FRAGMENT, texture: { sampleType: "float", viewDimension: "2d" } },
        { binding: 2, visibility: SHADER_STAGE.FRAGMENT, sampler: { type: "filtering" } },
      ],
    });

    /* Core Shader Modules & Pipelines (Solid startup pays zero Glass/Kawase cost) */
    const sceneMod = this.device.createShaderModule({ code: WGSL_SCENE_GEN });
    const blitMod = this.device.createShaderModule({ code: WGSL_SCENE_BLIT });
    const uiMod = this.device.createShaderModule({ code: WGSL_UI_RECT_INSTANCED });

    this.scenePipe = this._makePipeline(sceneMod, "vs_main", "fs_main", this.sceneBgl, this.surfaceFormat, false);
    this.blitPipe = this._makePipeline(blitMod, "vs_main", "fs_main", this.blitBgl, this.surfaceFormat, false);
    this.uiRectPipe = this._makePipeline(uiMod, "vs_rect", "fs_rect", this.uiBgl, this.surfaceFormat, true);
    this.uiGlyphPipe = this._makePipeline(uiMod, "vs_glyph", "fs_glyph", this.uiBgl, this.surfaceFormat, true);

    /* 1x1 fallback wallpaper textures */
    this.wpTexA = this._createFallbackWallpaperTex();
    this.wpViewA = this.wpTexA.createView();
    this.wpTexB = this._createFallbackWallpaperTex();
    this.wpViewB = this.wpTexB.createView();
    this._rebuildSceneBindGroup();

    /* 512x512 R8 Font Atlas texture (uploaded from WASM or fallback blank) */
    this.fontTex = this.device.createTexture({
      size: { width: FONT_ATLAS_W, height: FONT_ATLAS_H, depthOrArrayLayers: 1 },
      format: "r8unorm",
      usage: TEXTURE_USAGE.TEXTURE_BINDING | TEXTURE_USAGE.COPY_DST,
    });
    this.fontView = this.fontTex.createView();
    this.uiBg = this.device.createBindGroup({
      layout: this.uiBgl,
      entries: [
        { binding: 0, resource: { buffer: this.uiSbo } },
        { binding: 1, resource: this.fontView },
        { binding: 2, resource: this.linSampler },
      ],
    });

    this._createSizeDependentTargets();
  }

  uploadFontAtlas(r8Bytes, width = FONT_ATLAS_W, height = FONT_ATLAS_H) {
    if (!this.device || !this.fontTex || !r8Bytes) return;
    this.device.queue.writeTexture(
      { texture: this.fontTex },
      r8Bytes,
      { offset: 0, bytesPerRow: width, rowsPerImage: height },
      { width, height, depthOrArrayLayers: 1 }
    );
  }

  _rebuildSceneBindGroup() {
    if (!this.device || !this.sceneBgl) return;
    this.sceneBg = this.device.createBindGroup({
      layout: this.sceneBgl,
      entries: [
        { binding: 0, resource: { buffer: this.sceneUbo } },
        { binding: 1, resource: this.wpViewA },
        { binding: 2, resource: this.wpViewB },
        { binding: 3, resource: this.linSampler },
      ],
    });
  }

  _releaseSizeDependentTargets() {
    for (const tex of [this.sceneTex, this.offscreenTex, this.halfTex, this.blurTex]) {
      if (tex && typeof tex.destroy === "function") tex.destroy();
    }
    this.sceneTex = this.sceneView = null;
    this.offscreenTex = this.offscreenView = null;
    this.halfTex = this.halfView = null;
    this.blurTex = this.blurView = null;
    this.blitBg = this.offscreenBlitBg = this.down1Bg = this.up2Bg = this.glassBg = null;
  }

  _createSizeDependentTargets() {
    this._releaseSizeDependentTargets();
    const w = this.physWidth;
    const h = this.physHeight;
    this.sceneTex = this.device.createTexture({
      size: { width: w, height: h, depthOrArrayLayers: 1 },
      format: this.surfaceFormat,
      usage: TEXTURE_USAGE.RENDER_ATTACHMENT | TEXTURE_USAGE.TEXTURE_BINDING | TEXTURE_USAGE.COPY_SRC,
    });
    this.sceneView = this.sceneTex.createView();
    this.blitBg = this.device.createBindGroup({
      layout: this.blitBgl,
      entries: [
        { binding: 0, resource: this.sceneView },
        { binding: 1, resource: this.linSampler },
      ],
    });
  }

  _ensureOffscreenTarget() {
    if (this.offscreenTex && this.offscreenView && this.offscreenBlitBg) return true;
    const w = this.physWidth;
    const h = this.physHeight;
    this.offscreenTex = this.device.createTexture({
      size: { width: w, height: h, depthOrArrayLayers: 1 },
      format: this.surfaceFormat,
      usage: TEXTURE_USAGE.RENDER_ATTACHMENT | TEXTURE_USAGE.TEXTURE_BINDING | TEXTURE_USAGE.COPY_SRC | TEXTURE_USAGE.COPY_DST,
    });
    this.offscreenView = this.offscreenTex.createView();
    this.offscreenBlitBg = this.device.createBindGroup({
      layout: this.blitBgl,
      entries: [
        { binding: 0, resource: this.offscreenView },
        { binding: 1, resource: this.linSampler },
      ],
    });
    return true;
  }

  _ensureKawaseResources() {
    if (!this.blurDown1Ubo) {
      this.blurDown1Ubo = this.device.createBuffer({
        size: BLUR_UNIFORMS_BYTES,
        usage: BUFFER_USAGE.UNIFORM | BUFFER_USAGE.COPY_DST,
      });
    }
    if (!this.blurUp2Ubo) {
      this.blurUp2Ubo = this.device.createBuffer({
        size: BLUR_UNIFORMS_BYTES,
        usage: BUFFER_USAGE.UNIFORM | BUFFER_USAGE.COPY_DST,
      });
    }
    if (!this.kawaseBgl) {
      this.kawaseBgl = this.device.createBindGroupLayout({
        entries: [
          { binding: 0, visibility: SHADER_STAGE.FRAGMENT, buffer: { type: "uniform" } },
          { binding: 1, visibility: SHADER_STAGE.FRAGMENT, texture: { sampleType: "float", viewDimension: "2d" } },
          { binding: 2, visibility: SHADER_STAGE.FRAGMENT, sampler: { type: "filtering" } },
        ],
      });
    }
    if (!this.kawasePipe) {
      const mod = this.device.createShaderModule({ code: WGSL_KAWASE });
      this.kawasePipe = this._makePipeline(mod, "vs_main", "fs_main", this.kawaseBgl, "rgba8unorm", false);
    }
    if (!this.halfTex || !this.blurTex || !this.down1Bg || !this.up2Bg) {
      const w = this.physWidth;
      const h = this.physHeight;
      const hw = Math.max(1, w >> 1);
      const hh = Math.max(1, h >> 1);

      this.halfTex = this.device.createTexture({
        size: { width: hw, height: hh, depthOrArrayLayers: 1 },
        format: "rgba8unorm",
        usage: TEXTURE_USAGE.RENDER_ATTACHMENT | TEXTURE_USAGE.TEXTURE_BINDING,
      });
      this.blurTex = this.device.createTexture({
        size: { width: hw, height: hh, depthOrArrayLayers: 1 },
        format: "rgba8unorm",
        usage: TEXTURE_USAGE.RENDER_ATTACHMENT | TEXTURE_USAGE.TEXTURE_BINDING,
      });
      this.halfView = this.halfTex.createView();
      this.blurView = this.blurTex.createView();

      const bd1 = new ArrayBuffer(16);
      const bd1f = new Float32Array(bd1);
      const bd1u = new Uint32Array(bd1);
      bd1f[0] = 1.0 / w; bd1f[1] = 1.0 / h; bd1f[2] = 1.5; bd1u[3] = 0;

      const bu2 = new ArrayBuffer(16);
      const bu2f = new Float32Array(bu2);
      const bu2u = new Uint32Array(bu2);
      bu2f[0] = 1.0 / hw; bu2f[1] = 1.0 / hh; bu2f[2] = 1.6; bu2u[3] = 1;

      this.device.queue.writeBuffer(this.blurDown1Ubo, 0, bd1);
      this.device.queue.writeBuffer(this.blurUp2Ubo, 0, bu2);

      this.down1Bg = this.device.createBindGroup({
        layout: this.kawaseBgl,
        entries: [
          { binding: 0, resource: { buffer: this.blurDown1Ubo } },
          { binding: 1, resource: this.sceneView },
          { binding: 2, resource: this.linSampler },
        ],
      });
      this.up2Bg = this.device.createBindGroup({
        layout: this.kawaseBgl,
        entries: [
          { binding: 0, resource: { buffer: this.blurUp2Ubo } },
          { binding: 1, resource: this.halfView },
          { binding: 2, resource: this.linSampler },
        ],
      });
    }
    return true;
  }

  _ensureGlassResources() {
    if (!this.glassUbo) {
      this.glassUbo = this.device.createBuffer({
        size: GLASS_UNIFORMS_BYTES,
        usage: BUFFER_USAGE.UNIFORM | BUFFER_USAGE.COPY_DST,
      });
    }
    if (!this.glassBgl) {
      this.glassBgl = this.device.createBindGroupLayout({
        entries: [
          { binding: 0, visibility: SHADER_STAGE.VERTEX | SHADER_STAGE.FRAGMENT, buffer: { type: "uniform" } },
          { binding: 1, visibility: SHADER_STAGE.FRAGMENT, texture: { sampleType: "float", viewDimension: "2d" } },
          { binding: 2, visibility: SHADER_STAGE.FRAGMENT, texture: { sampleType: "float", viewDimension: "2d" } },
          { binding: 3, visibility: SHADER_STAGE.FRAGMENT, sampler: { type: "filtering" } },
        ],
      });
    }
    if (!this.glassInstPipe || !this.glassGrpPipe || !this.glassLensPipe) {
      const mod = this.device.createShaderModule({ code: WGSL_GLASS_INSTANCED });
      this.glassInstPipe = this._makePipeline(mod, "vs_instanced", "fs_instanced", this.glassBgl, this.surfaceFormat, true);
      this.glassGrpPipe = this._makePipeline(mod, "vs_group", "fs_group", this.glassBgl, this.surfaceFormat, true);
      this.glassLensPipe = this._makePipeline(mod, "vs_lens", "fs_lens", this.glassBgl, this.surfaceFormat, true);
    }
    this._ensureKawaseResources();
    if (!this.glassBg && this.sceneView && this.blurView) {
      this.glassBg = this.device.createBindGroup({
        layout: this.glassBgl,
        entries: [
          { binding: 0, resource: { buffer: this.glassUbo } },
          { binding: 1, resource: this.sceneView },
          { binding: 2, resource: this.blurView },
          { binding: 3, resource: this.linSampler },
        ],
      });
    }
    return Boolean(this.glassBg);
  }

  /* ==========================================================================
   * Frame Submission (Solid Direct-Pass vs Glass 2-Pass Half-Res Kawase)
   * ========================================================================== */
  _runFullscreenPass(enc, targetView, pipe, bindGroup) {
    const pass = enc.beginRenderPass({
      colorAttachments: [{
        view: targetView,
        loadOp: "clear",
        storeOp: "store",
        clearValue: { r: 0.05, g: 0.05, b: 0.08, a: 1.0 },
      }],
    });
    pass.setPipeline(pipe);
    pass.setBindGroup(0, bindGroup);
    pass.draw(3, 1, 0, 0);
    pass.end();
  }

  submitFrame(frame) {
    if (!this.device) return 0;
    const t0 = this.nowSec();

    /* Resize render targets cleanly if physical dimensions changed */
    if (frame.physWidth > 0 && frame.physHeight > 0 &&
        (frame.physWidth !== this.physWidth || frame.physHeight !== this.physHeight)) {
      this.logicalWidth = frame.logicalWidth || this.logicalWidth;
      this.logicalHeight = frame.logicalHeight || this.logicalHeight;
      this.dpiScale = frame.dpiScale || this.dpiScale;
      this._configureCanvas();
      this._createSizeDependentTargets();
    }

    /* Upload Scene, Glass, and UI buffers */
    if (frame.sceneData) {
      this.device.queue.writeBuffer(this.sceneUbo, 0, frame.sceneData);
    }
    if (!frame.isSolidFrame && frame.pillCount > 0 && frame.glassData) {
      this._ensureGlassResources();
      this.device.queue.writeBuffer(this.glassUbo, 0, frame.glassData);
    }
    if (frame.uiHdrRectsData) {
      this.device.queue.writeBuffer(this.uiSbo, 0, frame.uiHdrRectsData);
    }
    if (frame.glyphCount > 0 && frame.uiGlyphsData) {
      this.device.queue.writeBuffer(this.uiSbo, frame.uiGlyphsOffset ?? UI_GLYPHS_OFFSET, frame.uiGlyphsData);
    }

    const enc = this.device.createCommandEncoder();
    let blurPasses = 0;

    if (frame.sceneDirty) {
      this._runFullscreenPass(enc, this.sceneView, this.scenePipe, this.sceneBg);
    }
    if (!frame.isSolidFrame && (frame.sceneDirty || frame.blurDirty)) {
      this._ensureKawaseResources();
      this._runFullscreenPass(enc, this.halfView, this.kawasePipe, this.down1Bg);
      this._runFullscreenPass(enc, this.blurView, this.kawasePipe, this.up2Bg);
      blurPasses = 2;
    }

    let swapView = null;
    if (!frame.headless && this.context) {
      swapView = this.context.getCurrentTexture().createView();
    }

    if (frame.isSolidFrame && swapView) {
      /* Solid direct-to-swapchain single pass (0 blur passes, 0 offscreen copies) */
      const pass = enc.beginRenderPass({
        colorAttachments: [{
          view: swapView,
          loadOp: "clear",
          storeOp: "store",
          clearValue: { r: 0.05, g: 0.05, b: 0.08, a: 1.0 },
        }],
      });
      pass.setPipeline(this.blitPipe);
      pass.setBindGroup(0, this.blitBg);
      pass.draw(3, 1, 0, 0);

      if (frame.rectCount > 0) {
        pass.setPipeline(this.uiRectPipe);
        pass.setBindGroup(0, this.uiBg);
        pass.draw(6, frame.rectCount, 0, 0);
      }
      if (frame.glyphCount > 0) {
        pass.setPipeline(this.uiGlyphPipe);
        pass.setBindGroup(0, this.uiBg);
        pass.draw(6, frame.glyphCount, 0, 0);
      }
      pass.end();
    } else {
      /* Glass or headless offscreen composite path */
      this._ensureOffscreenTarget();
      if (!frame.isSolidFrame && frame.pillCount > 0) {
        this._ensureGlassResources();
      }
      const pass = enc.beginRenderPass({
        colorAttachments: [{
          view: this.offscreenView,
          loadOp: "clear",
          storeOp: "store",
          clearValue: { r: 0.05, g: 0.05, b: 0.08, a: 1.0 },
        }],
      });
      pass.setPipeline(this.blitPipe);
      pass.setBindGroup(0, this.blitBg);
      pass.draw(3, 1, 0, 0);

      if (!frame.isSolidFrame && frame.pillCount > 0 && this.glassBg) {
        if (frame.hasStandalone) {
          pass.setPipeline(this.glassInstPipe);
          pass.setBindGroup(0, this.glassBg);
          pass.draw(6, frame.pillCount, 0, 0);
        }
        if (frame.groupClusterCount > 0) {
          pass.setPipeline(this.glassGrpPipe);
          pass.setBindGroup(0, this.glassBg);
          pass.draw(6, frame.groupClusterCount, 0, 0);
        }
      }
      if (frame.rectCount > 0) {
        pass.setPipeline(this.uiRectPipe);
        pass.setBindGroup(0, this.uiBg);
        pass.draw(6, frame.rectCount, 0, 0);
      }
      if (frame.glyphCount > 0) {
        pass.setPipeline(this.uiGlyphPipe);
        pass.setBindGroup(0, this.uiBg);
        pass.draw(6, frame.glyphCount, 0, 0);
      }
      if (!frame.isSolidFrame && frame.hasLens && frame.pillCount > 0 && this.glassBg) {
        pass.setPipeline(this.glassLensPipe);
        pass.setBindGroup(0, this.glassBg);
        pass.draw(6, frame.pillCount, 0, 0);
      }
      pass.end();

      if (swapView && this.offscreenBlitBg) {
        this._runFullscreenPass(enc, swapView, this.blitPipe, this.offscreenBlitBg);
      }
    }

    this.device.queue.submit([enc.finish()]);
    this.submitCount++;
    this.lastBlurPasses = blurPasses;
    return (this.nowSec() - t0) * 1000.0;
  }

  /* ==========================================================================
   * Non-Blocking requestAnimationFrame Loop + FPS Cap Accumulator
   * ========================================================================== */
  shouldTickForFpsCap(nowMs) {
    const cap = normalizeFpsCap(this.fpsCap);
    if (cap <= 0) {
      this.lastRafStepMs = nowMs;
      return true;
    }
    const minIntervalMs = 1000.0 / cap;
    if (this.lastRafStepMs === 0 || (nowMs - this.lastRafStepMs) >= (minIntervalMs - 0.5)) {
      this.lastRafStepMs = nowMs;
      return true;
    }
    return false;
  }

  startFrameLoop(stepFn) {
    if (this.running) return;
    this.running = true;
    this.lastRafStepMs = 0;

    const raf = typeof requestAnimationFrame === "function"
      ? requestAnimationFrame
      : (cb) => setTimeout(() => cb(this.nowSec() * 1000.0), 16);

    const loop = (nowMs) => {
      if (!this.running) return;
      if (this.shouldTickForFpsCap(nowMs)) {
        const keepGoing = stepFn(nowMs);
        if (keepGoing === false) {
          this.stopFrameLoop();
          return;
        }
      }
      this.rafId = raf(loop);
    };
    this.rafId = raf(loop);
  }

  stopFrameLoop() {
    this.running = false;
    if (this.rafId && typeof cancelAnimationFrame === "function") {
      cancelAnimationFrame(this.rafId);
    }
    this.rafId = 0;
  }

  /* ==========================================================================
   * DOM Input, Shortcuts, ResizeObserver + DPR, Clipboard & Visibility
   * ========================================================================== */
  _pushCharCode(code) {
    if (code < 32 || code > 126) return;
    const c = this.input.char_count;
    if (c === 0) this.input.char_0 = code;
    else if (c === 1) this.input.char_1 = code;
    else if (c === 2) this.input.char_2 = code;
    else if (c === 3) this.input.char_3 = code;
    else return;
    this.input.char_count = c + 1;
  }

  handlePointerEvent(type, e) {
    const rect = this.canvas && typeof this.canvas.getBoundingClientRect === "function"
      ? this.canvas.getBoundingClientRect()
      : { left: 0, top: 0 };
    this.input.mouse_x = (e.clientX ?? 0) - rect.left;
    this.input.mouse_y = (e.clientY ?? 0) - rect.top;

    if (type === "pointerdown") {
      this.input.mouse_down = 1;
      this.input.mouse_just_pressed = 1;
      if (this.canvas && typeof this.canvas.setPointerCapture === "function" && e.pointerId !== undefined) {
        try { this.canvas.setPointerCapture(e.pointerId); } catch (_) {}
      }
    } else if (type === "pointerup" || type === "pointercancel") {
      this.input.mouse_down = 0;
      this.input.mouse_just_released = 1;
      if (this.canvas && typeof this.canvas.releasePointerCapture === "function" && e.pointerId !== undefined) {
        try { this.canvas.releasePointerCapture(e.pointerId); } catch (_) {}
      }
    }
  }

  handleKeyEvent(type, e) {
    const isDown = (type === "keydown");
    const primaryMod = this._isMac ? Boolean(e.metaKey || e.ctrlKey) : Boolean(e.ctrlKey);
    this.input.key_shift = e.shiftKey ? 1 : 0;
    this.input.key_ctrl = primaryMod ? 1 : 0;

    const key = e.key || "";
    const low = key.toLowerCase();

    if (key === " ") {
      this.input.key_activate_held = isDown ? 1 : 0;
      if (isDown && !e.repeat) this.input.key_activate = 1;
    }

    if (!isDown) return;

    if (primaryMod) {
      if (low === "a") { this.input.key_select_all = 1; return; }
      if (low === "c") { this.input.key_copy = 1; return; }
      if (low === "v") { this.input.key_paste = 1; return; }
      if (low === "x") { this.input.key_cut = 1; return; }
      if (low === "z") {
        if (e.shiftKey) this.input.key_redo = 1;
        else this.input.key_undo = 1;
        return;
      }
      if (low === "y") { this.input.key_redo = 1; return; }
      if (low === "d") { this.input.key_duplicate = 1; return; }
      if (low === "s") { this.input.key_save = 1; return; }
    }

    switch (key) {
      case "Tab": this.input.key_tab = 1; break;
      case "ArrowLeft": this.input.key_left = 1; break;
      case "ArrowRight": this.input.key_right = 1; break;
      case "ArrowUp": this.input.key_up = 1; break;
      case "ArrowDown": this.input.key_down = 1; break;
      case "Backspace": this.input.key_backspace = 1; break;
      case "Delete": this.input.key_delete = 1; break;
      case "Home": this.input.key_home = 1; break;
      case "End": this.input.key_end = 1; break;
      case "Escape": this.input.key_escape = 1; break;
      case "Enter": this.input.key_enter = 1; break;
      case "F6": this.input.key_cycle_render_mode = 1; break;
      case "F7": this.input.key_cycle_fps_cap = 1; break;
      default:
        if (!primaryMod && !e.altKey) {
          if (low === "m") this.input.key_cycle_render_mode = 1;
          else if (low === "f") this.input.key_cycle_fps_cap = 1;
          else if (low === "s") this.input.key_screenshot = 1;
          else if (low === "r") this.input.key_reset = 1;
          else if (low === "v") this.input.key_toggle_variant = 1;
          else if (low === "l") this.input.key_toggle_loading = 1;
          if (key.length === 1) {
            this._pushCharCode(key.charCodeAt(0));
          }
        }
        break;
    }
  }

  handleResize(logicalW, logicalH, dpiScale = null) {
    const nw = Math.max(1, Math.round(logicalW));
    const nh = Math.max(1, Math.round(logicalH));
    const ndpr = (dpiScale && dpiScale > 0) ? dpiScale : ((typeof window !== "undefined" && window.devicePixelRatio) || this.dpiScale || 1.0);
    if (nw === this.logicalWidth && nh === this.logicalHeight && Math.abs(ndpr - this.dpiScale) < 1e-3) {
      return;
    }
    this.logicalWidth = nw;
    this.logicalHeight = nh;
    this.dpiScale = ndpr;
    this.input.window_width = nw;
    this.input.window_height = nh;
    this.input.resized = 1;
    if (this.device) {
      this._configureCanvas();
      this._createSizeDependentTargets();
    }
    if (this._wasmExports && typeof this._wasmExports.vitro_web_set_surface_metrics === "function") {
      this._wasmExports.vitro_web_set_surface_metrics(nw, nh, this.physWidth, this.physHeight, ndpr);
    }
  }

  pollInputSnapshot() {
    const now = this.nowSec();
    let dt = now - this.lastFrameTimeSec;
    this.lastFrameTimeSec = now;
    if (dt < 0.0001) dt = 0.0001;
    if (dt > 0.1) dt = 0.1;

    const snap = {
      ...this.input,
      window_width: this.logicalWidth,
      window_height: this.logicalHeight,
      dt_sec: dt,
    };

    /* Clear one-shot edge-triggered fields */
    this.input.mouse_just_pressed = 0;
    this.input.mouse_just_released = 0;
    this.input.key_toggle_variant = 0;
    this.input.key_reset = 0;
    this.input.key_screenshot = 0;
    this.input.key_tab = 0;
    this.input.key_activate = 0;
    this.input.key_toggle_loading = 0;
    this.input.key_left = 0;
    this.input.key_right = 0;
    this.input.key_up = 0;
    this.input.key_down = 0;
    this.input.key_backspace = 0;
    this.input.key_delete = 0;
    this.input.key_home = 0;
    this.input.key_end = 0;
    this.input.key_escape = 0;
    this.input.key_enter = 0;
    this.input.key_select_all = 0;
    this.input.key_copy = 0;
    this.input.key_paste = 0;
    this.input.key_cut = 0;
    this.input.key_undo = 0;
    this.input.key_redo = 0;
    this.input.key_duplicate = 0;
    this.input.key_save = 0;
    this.input.key_cycle_render_mode = 0;
    this.input.key_cycle_fps_cap = 0;
    this.input.char_count = 0;
    this.input.char_0 = 0;
    this.input.char_1 = 0;
    this.input.char_2 = 0;
    this.input.char_3 = 0;
    this.input.resized = 0;
    return snap;
  }

  clipboardSet(text) {
    this.clipboardBuf = String(text ?? "");
    if (typeof navigator !== "undefined" && navigator.clipboard && typeof navigator.clipboard.writeText === "function") {
      navigator.clipboard.writeText(this.clipboardBuf).catch(() => {});
    }
  }

  clipboardGet() {
    return this.clipboardBuf;
  }

  _attachDomListeners() {
    if (!this.canvas || typeof this.canvas.addEventListener !== "function") return;
    const add = (target, ev, fn, opts) => {
      target.addEventListener(ev, fn, opts);
      this._cleanupFns.push(() => target.removeEventListener(ev, fn, opts));
    };

    add(this.canvas, "pointermove", (e) => this.handlePointerEvent("pointermove", e));
    add(this.canvas, "pointerdown", (e) => this.handlePointerEvent("pointerdown", e));
    add(this.canvas, "pointerup", (e) => this.handlePointerEvent("pointerup", e));
    add(this.canvas, "pointercancel", (e) => this.handlePointerEvent("pointercancel", e));

    if (typeof window !== "undefined") {
      add(window, "keydown", (e) => {
        if (["Tab", "ArrowUp", "ArrowDown", "ArrowLeft", "ArrowRight", "Space", " "].includes(e.key)) {
          e.preventDefault();
        }
        this.handleKeyEvent("keydown", e);
      });
      add(window, "keyup", (e) => this.handleKeyEvent("keyup", e));
      add(window, "paste", (e) => {
        const txt = e.clipboardData ? e.clipboardData.getData("text/plain") : "";
        if (txt) {
          this.clipboardBuf = txt;
          this.input.key_paste = 1;
        }
      });
      add(window, "blur", () => {
        this.input.mouse_down = 0;
        this.input.key_shift = 0;
        this.input.key_ctrl = 0;
      });
      add(window, "resize", () => {
        const rect = this.canvas.getBoundingClientRect ? this.canvas.getBoundingClientRect() : null;
        if (rect && rect.width > 0 && rect.height > 0) {
          this.handleResize(rect.width, rect.height, window.devicePixelRatio || 1.0);
        }
      });
    }

    if (typeof document !== "undefined") {
      add(document, "visibilitychange", () => {
        if (document.hidden) {
          this.input.mouse_down = 0;
          this.input.key_shift = 0;
          this.input.key_ctrl = 0;
        } else if (this._wasmExports && typeof this._wasmExports.vitro_web_force_redraw === "function") {
          this._wasmExports.vitro_web_force_redraw();
        }
      });
    }

    if (typeof ResizeObserver !== "undefined") {
      const ro = new ResizeObserver((entries) => {
        for (const entry of entries) {
          const cr = entry.contentRect;
          if (cr && cr.width > 0 && cr.height > 0) {
            this.handleResize(cr.width, cr.height, (typeof window !== "undefined" && window.devicePixelRatio) || 1.0);
          }
        }
      });
      ro.observe(this.canvas);
      this._cleanupFns.push(() => ro.disconnect());
    }
  }

  /* ==========================================================================
   * Virtual Wallpaper Manifest & Async fetch() + createImageBitmap()
   * ========================================================================== */
  async loadWallpaperManifest() {
    if (typeof fetch !== "function") return;
    try {
      const res = await fetch(this.wallpaperManifestUrl);
      if (!res || !res.ok) return;
      const json = await res.json();
      if (Array.isArray(json.wallpapers)) {
        this.wallpaperEntries = json.wallpapers.map((w) => (typeof w === "string" ? w : w.path)).filter(Boolean);
      }
    } catch (_) {
      /* Manifest is optional when using procedural wallpapers 0..3 */
    }
  }

  async loadWallpaperImage(path) {
    if (!this.device || typeof fetch !== "function" || typeof createImageBitmap !== "function") {
      return -1;
    }
    try {
      const res = await fetch(path);
      if (!res.ok) return -1;
      const blob = await res.blob();
      const bmp = await createImageBitmap(blob);
      const tex = this.device.createTexture({
        size: { width: bmp.width, height: bmp.height, depthOrArrayLayers: 1 },
        format: "rgba8unorm",
        usage: TEXTURE_USAGE.TEXTURE_BINDING | TEXTURE_USAGE.COPY_DST | TEXTURE_USAGE.RENDER_ATTACHMENT,
      });
      this.device.queue.copyExternalImageToTexture(
        { source: bmp },
        { texture: tex },
        { width: bmp.width, height: bmp.height }
      );
      if (this.wpTexA && typeof this.wpTexA.destroy === "function") this.wpTexA.destroy();
      this.wpTexA = this.wpTexB;
      this.wpViewA = this.wpViewB;
      this.wpAspectA = this.wpAspectB;
      this.wpHasA = this.wpHasB;

      this.wpTexB = tex;
      this.wpViewB = tex.createView();
      this.wpAspectB = bmp.width / Math.max(1, bmp.height);
      this.wpHasB = 1;
      this._rebuildSceneBindGroup();
      if (this._wasmExports && typeof this._wasmExports.vitro_web_set_wallpaper_meta === "function") {
        this._wasmExports.vitro_web_set_wallpaper_meta(this.wpAspectA, this.wpAspectB, this.wpHasA, this.wpHasB);
      }
      if (typeof bmp.close === "function") bmp.close();
      return 0;
    } catch (_) {
      return -1;
    }
  }

  /* ==========================================================================
   * Async PNG Export (256-byte row-aligned copyTextureToBuffer -> mapAsync)
   * ========================================================================== */
  async savePng(filename = "vitro_screenshot.png") {
    if (!this.device) return null;
    const srcTex = this.offscreenTex || this.sceneTex;
    if (!srcTex) return null;

    const w = this.physWidth;
    const h = this.physHeight;
    const unpadded = w * 4;
    const padded = (unpadded + 255) & ~255;
    const bufSize = padded * h;

    const staging = this.device.createBuffer({
      size: bufSize,
      usage: BUFFER_USAGE.COPY_DST | BUFFER_USAGE.MAP_READ,
    });
    const enc = this.device.createCommandEncoder();
    enc.copyTextureToBuffer(
      { texture: srcTex },
      { buffer: staging, bytesPerRow: padded, rowsPerImage: h },
      { width: w, height: h, depthOrArrayLayers: 1 }
    );
    this.device.queue.submit([enc.finish()]);
    this.submitCount++;

    await staging.mapAsync(MAP_MODE.READ);
    const mapped = new Uint8Array(staging.getMappedRange());
    const rgba = new Uint8Array(w * h * 4);
    const isBgra = this.surfaceFormat === "bgra8unorm" || this.surfaceFormat === "bgra8unorm-srgb";

    for (let y = 0; y < h; y++) {
      const srcRow = y * padded;
      const dstRow = y * unpadded;
      if (isBgra) {
        for (let x = 0; x < w; x++) {
          const s = srcRow + x * 4;
          const d = dstRow + x * 4;
          rgba[d] = mapped[s + 2];
          rgba[d + 1] = mapped[s + 1];
          rgba[d + 2] = mapped[s];
          rgba[d + 3] = 255;
        }
      } else {
        rgba.set(mapped.subarray(srcRow, srcRow + unpadded), dstRow);
      }
    }
    staging.unmap();
    if (typeof staging.destroy === "function") staging.destroy();

    const pngBytes = encodePngRgba(w, h, rgba);
    if (this._wasmExports && typeof this._wasmExports.vitro_web_set_last_png_info === "function") {
      this._wasmExports.vitro_web_set_last_png_info(w, h, 1);
    }

    if (typeof this.onPngExported === "function") {
      this.onPngExported(filename, pngBytes, w, h);
    } else if (typeof document !== "undefined" && typeof URL !== "undefined" && typeof Blob !== "undefined") {
      const blob = new Blob([pngBytes], { type: "image/png" });
      const url = URL.createObjectURL(blob);
      const a = document.createElement("a");
      a.href = url;
      a.download = filename;
      a.click();
      setTimeout(() => URL.revokeObjectURL(url), 1000);
    }
    return pngBytes;
  }

  /* ==========================================================================
   * WASM Linear-Memory Bridge (`import_module("vitro_web")`)
   * ========================================================================== */
  attachWasmInstance(memory, exports) {
    this._wasmMemory = memory;
    this._wasmExports = exports;
    if (exports && typeof exports.vitro_web_set_surface_metrics === "function") {
      exports.vitro_web_set_surface_metrics(
        this.logicalWidth, this.logicalHeight, this.physWidth, this.physHeight, this.dpiScale
      );
    }
  }

  _readCString(ptr, len) {
    if (!this._wasmMemory || !ptr || len <= 0) return "";
    return this._textDecoder.decode(new Uint8Array(this._wasmMemory.buffer, ptr, len));
  }

  createWasmImports() {
    const host = this;
    return {
      vitro_web: {
        now_sec: () => host.nowSec(),

        init: (w, h, _headless, fontAtlasPtr, atlasW, atlasH) => {
          if (w > 0 && h > 0) {
            host.handleResize(w, h, host.dpiScale);
          }
          if (host._wasmMemory && fontAtlasPtr && atlasW > 0 && atlasH > 0) {
            const bytes = new Uint8Array(host._wasmMemory.buffer, fontAtlasPtr, atlasW * atlasH);
            host.uploadFontAtlas(bytes, atlasW, atlasH);
          }
          return host.device ? 0 : -1;
        },

        shutdown: () => {
          host.shutdown();
        },

        poll_input: (outPtr) => {
          if (!host._wasmMemory || !outPtr) return;
          const snap = host.pollInputSnapshot();
          const dv = new DataView(host._wasmMemory.buffer, outPtr, VITRO_INPUT_BYTES);
          dv.setFloat32(0, snap.mouse_x, true);
          dv.setFloat32(4, snap.mouse_y, true);
          const i32Fields = [
            snap.mouse_down, snap.mouse_just_pressed, snap.mouse_just_released,
            snap.key_toggle_variant, snap.key_reset, snap.key_screenshot, snap.key_tab,
            snap.key_activate, snap.key_activate_held, snap.key_toggle_loading,
            snap.key_left, snap.key_right, snap.key_up, snap.key_down,
            snap.key_backspace, snap.key_delete, snap.key_home, snap.key_end,
            snap.key_escape, snap.key_enter, snap.key_shift, snap.key_ctrl,
            snap.key_select_all, snap.key_copy, snap.key_paste, snap.key_cut,
            snap.key_undo, snap.key_redo, snap.key_duplicate, snap.key_save,
            snap.key_cycle_render_mode, snap.key_cycle_fps_cap,
            snap.char_count, snap.char_0, snap.char_1, snap.char_2, snap.char_3,
            snap.window_width, snap.window_height, snap.resized, snap.should_close,
          ];
          for (let i = 0; i < i32Fields.length; i++) {
            dv.setInt32(8 + i * 4, i32Fields[i] | 0, true);
          }
          dv.setFloat32(172, snap.dt_sec, true);
        },

        submit_frame: (descPtr) => {
          if (!host._wasmMemory || !descPtr) return 0.0;
          const buf = host._wasmMemory.buffer;
          const dv = new DataView(buf, descPtr, 96);
          const scenePtr = dv.getUint32(0, true);
          const sceneBytes = dv.getUint32(4, true);
          const glassPtr = dv.getUint32(8, true);
          const glassBytes = dv.getUint32(12, true);
          const uiPtr = dv.getUint32(16, true);
          const uiHdrRectsBytes = dv.getUint32(20, true);
          const uiGlyphsOffset = dv.getUint32(24, true);
          const uiGlyphsBytes = dv.getUint32(28, true);

          return host.submitFrame({
            sceneData: sceneBytes > 0 ? new Uint8Array(buf, scenePtr, sceneBytes) : null,
            glassData: glassBytes > 0 ? new Uint8Array(buf, glassPtr, glassBytes) : null,
            uiHdrRectsData: uiHdrRectsBytes > 0 ? new Uint8Array(buf, uiPtr, uiHdrRectsBytes) : null,
            uiGlyphsOffset,
            uiGlyphsData: uiGlyphsBytes > 0 ? new Uint8Array(buf, uiPtr + uiGlyphsOffset, uiGlyphsBytes) : null,
            pillCount: dv.getUint32(32, true),
            groupClusterCount: dv.getUint32(36, true),
            rectCount: dv.getUint32(40, true),
            glyphCount: dv.getUint32(44, true),
            logicalWidth: dv.getInt32(48, true),
            logicalHeight: dv.getInt32(52, true),
            physWidth: dv.getInt32(56, true),
            physHeight: dv.getInt32(60, true),
            dpiScale: dv.getFloat32(64, true),
            renderMode: dv.getInt32(68, true),
            isSolidFrame: dv.getInt32(72, true) !== 0,
            sceneDirty: dv.getInt32(76, true) !== 0,
            blurDirty: dv.getInt32(80, true) !== 0,
            hasStandalone: dv.getInt32(84, true) !== 0,
            hasLens: dv.getInt32(88, true) !== 0,
            headless: dv.getInt32(92, true) !== 0,
          });
        },

        clipboard_set: (ptr, len) => {
          host.clipboardSet(host._readCString(ptr, len));
        },

        clipboard_get: (dstPtr, cap) => {
          if (!host._wasmMemory || !dstPtr || cap <= 1) return 0;
          const bytes = host._textEncoder.encode(host.clipboardGet());
          const n = Math.min(bytes.length, cap - 1);
          const dst = new Uint8Array(host._wasmMemory.buffer, dstPtr, n + 1);
          dst.set(bytes.subarray(0, n), 0);
          dst[n] = 0;
          return n;
        },

        load_wallpaper: (pathPtr, pathLen) => {
          const path = host._readCString(pathPtr, pathLen);
          host.loadWallpaperImage(path);
          return 0;
        },

        scan_dir: (_dirPtr, _dirLen) => {
          /* Returns count of virtual wallpaper manifest entries */
          return host.wallpaperEntries.length;
        },

        file_exists: (pathPtr, pathLen) => {
          const path = host._readCString(pathPtr, pathLen);
          return host.wallpaperEntries.includes(path) ? 1 : 0;
        },

        save_png: (pathPtr, pathLen) => {
          const path = host._readCString(pathPtr, pathLen) || "vitro_screenshot.png";
          host.savePng(path);
          return 0;
        },

        set_render_mode: (mode) => {
          host.renderMode = normalizeRenderMode(mode);
        },

        set_fps_cap: (cap) => {
          host.fpsCap = normalizeFpsCap(cap);
        },
      },
    };
  }

  shutdown() {
    this.stopFrameLoop();
    for (const fn of this._cleanupFns) {
      try { fn(); } catch (_) {}
    }
    this._cleanupFns = [];
    this._releaseSizeDependentTargets();
    for (const tex of [this.fontTex, this.wpTexA, this.wpTexB]) {
      if (tex && typeof tex.destroy === "function") tex.destroy();
    }
    for (const buf of [this.sceneUbo, this.glassUbo, this.uiSbo, this.blurDown1Ubo, this.blurUp2Ubo]) {
      if (buf && typeof buf.destroy === "function") buf.destroy();
    }
  }
}
