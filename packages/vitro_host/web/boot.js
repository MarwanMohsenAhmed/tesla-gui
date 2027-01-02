/**
 * Vitro Web Host Bootloader (Phase 4)
 *
 * Boots `VitroWebHost` on `#vitro-canvas`, verifies WebGPU availability and
 * core limits, instantiates the compiled Vitro WASM module (e.g.
 * `vitro_counter.wasm`), and drives `requestAnimationFrame` non-blockingly.
 */

import {
  VitroWebHost,
  VITRO_RENDER_MODE_SOLID,
  VITRO_RENDER_MODE_GLASS,
  VITRO_FPS_CAP_60,
} from "./vitro_web_host.js";

function showFallback(title, reason) {
  const canvas = document.getElementById("vitro-canvas");
  const banner = document.getElementById("vitro-fallback");
  const titleEl = document.getElementById("vitro-fallback-title");
  const reasonEl = document.getElementById("vitro-fallback-reason");
  if (canvas) canvas.style.display = "none";
  if (titleEl && title) titleEl.textContent = title;
  if (reasonEl && reason) reasonEl.textContent = reason;
  if (banner) banner.classList.add("visible");
}

function parseQueryConfig() {
  const params = new URLSearchParams(typeof window !== "undefined" ? window.location.search : "");
  const modeParam = (params.get("mode") || "solid").toLowerCase();
  const fpsParam = parseInt(params.get("fps") || "60", 10);
  const wasmUrl = params.get("wasm") || "./vitro_counter.wasm";
  return {
    renderMode: modeParam === "glass" ? VITRO_RENDER_MODE_GLASS : VITRO_RENDER_MODE_SOLID,
    fpsCap: Number.isFinite(fpsParam) ? fpsParam : VITRO_FPS_CAP_60,
    wasmUrl,
  };
}

export async function bootVitroWeb(options = {}) {
  const canvas = options.canvas || document.getElementById("vitro-canvas");
  if (!canvas) {
    showFallback("Canvas Missing", "Could not locate #vitro-canvas in the document.");
    return null;
  }

  const cfg = { ...parseQueryConfig(), ...options };
  const rect = canvas.getBoundingClientRect();
  const host = new VitroWebHost(canvas, {
    width: Math.max(1, Math.round(rect.width || window.innerWidth || 800)),
    height: Math.max(1, Math.round(rect.height || window.innerHeight || 520)),
    renderMode: cfg.renderMode,
    fpsCap: cfg.fpsCap,
    wallpaperManifestUrl: cfg.wallpaperManifestUrl || "./wallpapers.json",
    onPngExported: cfg.onPngExported || null,
  });

  const initRes = await host.init();
  if (!initRes.ok) {
    showFallback("WebGPU Unavailable", initRes.reason);
    return { ok: false, host, initRes };
  }

  /* Expose inspection handle for Playwright / DevTools verification */
  if (typeof window !== "undefined") {
    window.__vitroHost = host;
  }

  /* Attempt to load compiled Vitro WASM app module */
  try {
    const resp = await fetch(cfg.wasmUrl);
    if (!resp.ok) {
      showFallback(
        "WASM Module Not Built Yet",
        `WebGPU initialized (${initRes.surfaceFormat}, backend_id=${initRes.backendId}), but "${cfg.wasmUrl}" returned HTTP ${resp.status}. Build the WASM bundle per packages/vitro_host/web/README.md.`
      );
      return { ok: false, host, initRes, code: "WASM_NOT_FOUND" };
    }

    const bytes = await resp.arrayBuffer();
    const imports = host.createWasmImports();
    const { instance } = await WebAssembly.instantiate(bytes, imports);
    const exports = instance.exports;
    if (typeof exports.__wasm_call_ctors === "function") {
      exports.__wasm_call_ctors();
    }
    const memory = exports.memory;
    host.attachWasmInstance(memory, exports);

    if (typeof exports.vitro_web_app_init === "function") {
      const rc = exports.vitro_web_app_init(host.logicalWidth, host.logicalHeight, cfg.renderMode, cfg.fpsCap);
      if (rc !== 0) {
        showFallback("Application Init Failed", `vitro_web_app_init returned error code ${rc}.`);
        return { ok: false, host, initRes, code: "APP_INIT_FAILED" };
      }
    }

    if (typeof exports.vitro_web_app_tick === "function") {
      host.startFrameLoop(() => {
        const keepRunning = exports.vitro_web_app_tick();
        if (!keepRunning && typeof exports.vitro_web_app_shutdown === "function") {
          exports.vitro_web_app_shutdown();
        }
        return Boolean(keepRunning);
      });
    }

    return { ok: true, host, initRes, instance };
  } catch (err) {
    const msg = err && err.message ? err.message : String(err);
    showFallback("WebAssembly Boot Error", msg);
    return { ok: false, host, initRes, error: msg };
  }
}

if (typeof document !== "undefined") {
  if (document.readyState === "loading") {
    document.addEventListener("DOMContentLoaded", () => { bootVitroWeb(); });
  } else {
    bootVitroWeb();
  }
}
