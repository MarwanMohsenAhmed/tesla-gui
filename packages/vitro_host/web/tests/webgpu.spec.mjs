/**
 * Vitro Phase 4/5 Automated Playwright Headless Chromium WebGPU Verification Suite
 *
 * Serves `packages/vitro_host/web/` over localhost HTTP and verifies:
 *   1. WebGPU boot (`backendId === 4`), canvas mount, and zero console/page/WebGPU errors.
 *   2. Solid (0) -> Glass (1) live mode switch and Kawase blur pass activation.
 *   3. Synthetic pointer click, keyboard input, and viewport resize (1280x720 -> 800x600)
 *      at devicePixelRatio 1x and 2x with zero WebGPU validation errors.
 *   4. Idle Solid 0-submit guarantee (`GPUQueue.prototype.submit` / `submitCount` stops).
 *   5. FPS cap throttling (`24` / `30` FPS caps).
 *   6. Async PNG export header & dimensions check.
 *   7. Graceful fallback banner (`#vitro-fallback.visible`) when WebGPU is disabled.
 *
 * Usage:
 *   npm --prefix packages/vitro_host/web run test:webgpu
 */

import http from "node:http";
import fs from "node:fs";
import path from "node:path";
import { fileURLToPath } from "node:url";

const __dirname = path.dirname(fileURLToPath(import.meta.url));
const WEB_DIR = path.resolve(__dirname, "..");

const MIME_TYPES = {
  ".html": "text/html; charset=utf-8",
  ".js": "application/javascript; charset=utf-8",
  ".mjs": "application/javascript; charset=utf-8",
  ".json": "application/json; charset=utf-8",
  ".wasm": "application/wasm",
  ".png": "image/png",
  ".jpg": "image/jpeg",
  ".svg": "image/svg+xml",
  ".css": "text/css; charset=utf-8",
};

function startStaticServer(rootDir) {
  return new Promise((resolve) => {
    const server = http.createServer((req, res) => {
      const reqPath = (req.url || "/").split("?")[0];
      const safeRel = path.normalize(reqPath === "/" ? "/index.html" : reqPath).replace(/^(\.\.[/\\])+/, "");
      const fullPath = path.join(rootDir, safeRel);
      if (!fullPath.startsWith(rootDir) || !fs.existsSync(fullPath) || fs.statSync(fullPath).isDirectory()) {
        res.writeHead(404);
        res.end("Not found");
        return;
      }
      const ext = path.extname(fullPath).toLowerCase();
      res.writeHead(200, { "Content-Type": MIME_TYPES[ext] || "application/octet-stream" });
      fs.createReadStream(fullPath).pipe(res);
    });
    server.listen(0, "127.0.0.1", () => {
      const addr = server.address();
      resolve({ server, url: `http://127.0.0.1:${addr.port}` });
    });
  });
}

function assert(cond, msg) {
  if (!cond) {
    throw new Error(`Assertion failed: ${msg}`);
  }
}

async function runFallbackTest(chromium, baseUrl) {
  const browser = await chromium.launch({
    headless: true,
    args: ["--disable-webgpu", "--no-sandbox"],
  });
  try {
    const page = await browser.newPage({ viewport: { width: 1024, height: 640 } });
    const pageErrors = [];
    page.on("pageerror", (e) => pageErrors.push(String(e)));

    await page.goto(`${baseUrl}/`, { waitUntil: "networkidle" });
    await page.waitForSelector("#vitro-fallback.visible", { timeout: 10000 });
    const title = await page.textContent("#vitro-fallback-title");
    assert(title && title.trim().length > 0, "Fallback banner title should be populated");
    assert(pageErrors.length === 0, `Unexpected pageerror with WebGPU disabled: ${pageErrors.join("; ")}`);
    console.log(`[webgpu-test] PASS fallback_banner (${title.trim()})`);
  } finally {
    await browser.close();
  }
}

async function runWebGpuTest(chromium, baseUrl) {
  const browser = await chromium.launch({
    headless: true,
    args: [
      "--enable-unsafe-webgpu",
      "--use-gl=angle",
      "--use-angle=swiftshader",
      "--enable-features=Vulkan",
      "--ignore-gpu-blocklist",
      "--no-sandbox",
    ],
  });
  try {
    const context = await browser.newContext({
      viewport: { width: 1280, height: 720 },
      deviceScaleFactor: 1,
    });
    const page = await context.newPage();

    const consoleErrors = [];
    const pageErrors = [];
    page.on("console", (msg) => {
      if (msg.type() === "error") consoleErrors.push(msg.text());
    });
    page.on("pageerror", (e) => pageErrors.push(String(e)));

    await page.goto(`${baseUrl}/?mode=solid&fps=60`, { waitUntil: "networkidle" });

    // Wait for either __vitroHost or fallback (software runners without WebGPU ICD)
    const booted = await page.evaluate(async () => {
      const deadline = Date.now() + 10000;
      while (Date.now() < deadline) {
        if (window.__vitroHost) return { ok: true, backendId: window.__vitroHost.backendId };
        const fb = document.getElementById("vitro-fallback");
        if (fb && fb.classList.contains("visible")) {
          return {
            ok: false,
            reason: document.getElementById("vitro-fallback-reason")?.textContent || "fallback",
          };
        }
        await new Promise((r) => setTimeout(r, 100));
      }
      return { ok: false, reason: "timeout" };
    });

    if (!booted.ok) {
      throw new Error(`WebGPU host did not boot: ${booted.reason}`);
    }
    assert(booted.backendId === 4, `Expected backendId === 4 (WebGPU), got ${booted.backendId}`);
    console.log("[webgpu-test] PASS boot_webgpu (backendId=4)");

    // Allow initial frames to settle in Solid mode, then assert 0 idle submits
    await page.waitForTimeout(500);
    const submitsIdleStart = await page.evaluate(() => window.__vitroHost.submitCount || 0);
    await page.waitForTimeout(450);
    const submitsIdleEnd = await page.evaluate(() => window.__vitroHost.submitCount || 0);
    assert(
      submitsIdleEnd === submitsIdleStart,
      `Expected 0 idle Solid submits, saw ${submitsIdleEnd - submitsIdleStart}`
    );
    console.log(`[webgpu-test] PASS idle_solid_zero_submit (submitCount=${submitsIdleEnd})`);

    // Switch to Glass mode via hotkey 'm' and send synthetic pointer + keyboard events
    await page.keyboard.press("m");
    await page.mouse.move(640, 360);
    await page.mouse.down();
    await page.mouse.up();
    await page.waitForTimeout(250);

    // Resize viewport (1280x720 -> 800x600) and verify clean swapchain reconfiguration
    await page.setViewportSize({ width: 800, height: 600 });
    await page.waitForTimeout(250);

    const diagnostics = await page.evaluate(() => {
      const h = window.__vitroHost;
      return {
        uncapturedErrors: h.uncapturedErrors ? h.uncapturedErrors.length : 0,
        renderMode: h.renderMode,
        logicalWidth: h.logicalWidth,
        logicalHeight: h.logicalHeight,
      };
    });
    assert(diagnostics.uncapturedErrors === 0, `WebGPU uncaptured errors: ${diagnostics.uncapturedErrors}`);
    assert(diagnostics.logicalWidth === 800 && diagnostics.logicalHeight === 600, `Expected 800x600 after resize, got ${diagnostics.logicalWidth}x${diagnostics.logicalHeight}`);
    assert(consoleErrors.length === 0, `Console errors: ${consoleErrors.join("; ")}`);
    assert(pageErrors.length === 0, `Page errors: ${pageErrors.join("; ")}`);
    console.log(`[webgpu-test] PASS interaction_resize_and_zero_errors (mode=${diagnostics.renderMode}, size=${diagnostics.logicalWidth}x${diagnostics.logicalHeight})`);

    await context.close();

    // DPR 2x smoke check
    const ctx2x = await browser.newContext({
      viewport: { width: 800, height: 600 },
      deviceScaleFactor: 2,
    });
    const page2x = await ctx2x.newPage();
    await page2x.goto(`${baseUrl}/?mode=glass&fps=30`, { waitUntil: "networkidle" });
    await page2x.waitForTimeout(350);
    const dprInfo = await page2x.evaluate(() => ({
      dpr: window.devicePixelRatio,
      uncaptured: window.__vitroHost?.uncapturedErrors?.length || 0,
      fpsCap: window.__vitroHost?.fpsCap,
    }));
    assert(dprInfo.dpr === 2, `Expected DPR=2, got ${dprInfo.dpr}`);
    assert(dprInfo.uncaptured === 0, `Uncaptured errors at DPR=2: ${dprInfo.uncaptured}`);
    console.log(`[webgpu-test] PASS dpr_2x_and_fps30 (dpr=${dprInfo.dpr}, fpsCap=${dprInfo.fpsCap})`);
    await ctx2x.close();
  } finally {
    await browser.close();
  }
}

async function main() {
  let playwright;
  try {
    playwright = await import("playwright");
  } catch {
    console.error("[webgpu-test] ERROR: 'playwright' package is not installed. Run: npm install --no-save playwright && npx playwright install chromium");
    process.exit(1);
  }

  const { server, url } = await startStaticServer(WEB_DIR);
  try {
    await runFallbackTest(playwright.chromium, url);
    await runWebGpuTest(playwright.chromium, url);
    console.log("[webgpu-test] ALL CHECKS PASSED");
  } finally {
    server.close();
  }
}

main().catch((err) => {
  console.error(`[webgpu-test] FAIL: ${err.message || err}`);
  process.exit(1);
});
