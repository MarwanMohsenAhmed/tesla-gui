#ifndef VITRO_PLATFORM_H
#define VITRO_PLATFORM_H

/* ============================================================================
 * Vitro Internal Platform Abstraction Layer (PAL)
 *
 * Isolates all OS-specific windowing, WebGPU surface creation, DPI queries,
 * input event polling, event-driven idle sleep, clipboard, clock, and OS
 * filesystem utilities behind a small, private C interface implemented once
 * per target platform:
 *   - native/vitro_platform_win32.c  (Windows / Win32, Phase 0)
 *   - native/vitro_platform_stub.c   (POSIX headless fallback until Phase 1)
 *   - native/vitro_platform_linux.c  (Linux Wayland/X11, Phase 1)
 *   - native/vitro_platform_macos.m  (macOS Cocoa/Metal, Phase 2)
 *   - native/vitro_platform_web.c    (Web/WASM bridge, Phase 4)
 *
 * Shared renderer code in native/vitro_core.c never includes OS headers or
 * platform #ifdef blocks.
 * ============================================================================ */

#include "vitro_host.h"
#include <stddef.h>
#include <stdint.h>
#include <webgpu/webgpu.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Opaque per-platform window and OS integration handle. */
typedef struct VitroPlatformState VitroPlatformState;

/* Return codes for vitro_plat_init_window(). */
#define VITRO_PLAT_OK             0  /* Interactive window initialized successfully */
#define VITRO_PLAT_HEADLESS_ONLY  1  /* Platform backend only supports headless mode */
#define VITRO_PLAT_ERR           -1  /* Fatal window initialization error */

/* Callback supplied by vitro_core.c so idle sleep can filter background mouse
 * motion outside all submitted UI bounds (0% idle GPU in Solid mode). */
typedef int (*VitroPointInUiFn)(float px, float py, float margin);

/* Callback supplied by vitro_core.c to collect discovered files during
 * recursive directory scans. */
typedef void (*VitroScanEntryFn)(const char* full_path, void* user_data);

/* ----------------------------------------------------------------------------
 * Clock & Backend Policy
 * ---------------------------------------------------------------------------- */

/* High-resolution monotonic timestamp in seconds. */
double vitro_plat_now_sec(void);

/* Preferred GPU backend for VITRO_BACKEND_AUTO on this platform
 * (e.g., VITRO_BACKEND_D3D12 on Windows, VITRO_BACKEND_VULKAN on Linux,
 * VITRO_BACKEND_METAL on macOS). */
int32_t vitro_plat_default_backend(void);

/* Secondary fallback GPU backend for VITRO_BACKEND_AUTO (0 if none). */
int32_t vitro_plat_fallback_backend(void);

/* Returns 1 if the given VITRO_BACKEND_* mode is supported on this platform. */
int vitro_plat_supports_backend(int32_t backend_mode);

/* ----------------------------------------------------------------------------
 * Window Lifecycle, WebGPU Surface & HiDPI
 * ---------------------------------------------------------------------------- */

/* Initializes an interactive native window of the requested logical size.
 * Stores pointers to pending_input and force_redraw for asynchronous OS event
 * callbacks (such as Win32 WndProc).
 * Returns VITRO_PLAT_OK, VITRO_PLAT_HEADLESS_ONLY, or VITRO_PLAT_ERR. */
int vitro_plat_init_window(
    VitroPlatformState** out_plat,
    int32_t width,
    int32_t height,
    const char* title,
    VitroInput* pending_input,
    int32_t* force_redraw
);

/* Destroys the native window and frees platform state (safe if plat == NULL). */
void vitro_plat_shutdown_window(VitroPlatformState* plat);

/* Creates a platform-specific WGPUSurface attached to the native window.
 * Returns NULL if headless or if surface creation fails. */
WGPUSurface vitro_plat_create_surface(VitroPlatformState* plat, WGPUInstance instance);

/* Queries the current logical window size, physical drawable size, and DPI
 * scale factor. Logical coordinates are exposed to Blood; physical dimensions
 * drive swapchain and render-target allocation. */
void vitro_plat_get_surface_size(
    VitroPlatformState* plat,
    int32_t* out_logical_w,
    int32_t* out_logical_h,
    int32_t* out_phys_w,
    int32_t* out_phys_h,
    float* out_dpi_scale
);

/* ----------------------------------------------------------------------------
 * Event Polling, Idle Wait & Frame Pacer Wakeup
 * ---------------------------------------------------------------------------- */

/* Drains pending OS input/window events into pending_input and sets
 * *force_redraw = 1 when repaint/focus/resize events require redraw. */
void vitro_plat_poll_events(
    VitroPlatformState* plat,
    VitroInput* pending_input,
    int32_t* force_redraw
);

/* Event-driven idle wait called when the frame hash is settled:
 *  - is_solid_frame != 0: sleeps indefinitely until meaningful input arrives,
 *    filtering background pointer motion outside submitted UI bounds.
 *  - is_solid_frame == 0: sleeps up to timeout_ms (e.g. 50 ms) for Glass mode. */
void vitro_plat_wait_idle(
    VitroPlatformState* plat,
    int is_solid_frame,
    int timeout_ms,
    VitroInput* pending_input,
    int has_ui_rects,
    VitroPointInUiFn point_in_ui_fn
);

/* Non-blocking check for urgent quit/close events used by vitro_pacer_pace()
 * so frame pacing never delays window shutdown. */
int vitro_plat_check_urgent_quit(VitroPlatformState* plat);

/* ----------------------------------------------------------------------------
 * Clipboard
 * ---------------------------------------------------------------------------- */

/* Writes UTF-8 / ASCII text to the OS clipboard (no-op if unsupported). */
void vitro_plat_clipboard_set(VitroPlatformState* plat, const char* utf8);

/* Reads printable ASCII text from the OS clipboard into buf (null-terminated).
 * Returns 1 if the OS clipboard was read into buf, or 0 to keep the in-process
 * fallback buffer unchanged. */
int vitro_plat_clipboard_get(VitroPlatformState* plat, char* buf, size_t cap);

/* ----------------------------------------------------------------------------
 * OS Filesystem & Network Utilities
 * ---------------------------------------------------------------------------- */

/* Writes the directory containing the running executable into buf (forward
 * slashes, no trailing slash), defaulting to "." if unavailable. */
void vitro_plat_get_exe_dir(char* buf, size_t cap);

/* Returns 1 if path exists and has non-zero size, else 0. */
int vitro_plat_file_exists(const char* path);

/* Creates directory at path if it does not exist; returns 1 if path exists
 * after the call, else 0. */
int vitro_plat_mkdir(const char* path);

/* Recursively scans base_dir up to max_depth (e.g. 2) and invokes on_file for
 * each regular file discovered. */
void vitro_plat_scan_dir(
    const char* base_dir,
    int max_depth,
    VitroScanEntryFn on_file,
    void* user_data
);

/* Downloads url to tmp_path using the platform's native HTTP/curl mechanism.
 * Caller validates URL/path safety before calling. Returns 0 on success. */
int vitro_plat_download_file(const char* url, const char* tmp_path);

#ifdef __cplusplus
}
#endif

#endif /* VITRO_PLATFORM_H */
