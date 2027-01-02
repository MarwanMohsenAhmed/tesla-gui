/* ============================================================================
 * Vitro Web/WASM Host Bridge (Phase 4 — WASM32 + Browser WebGPU)
 *
 * Implements all 36 public `vitro_host_*` C FFI symbols for WebAssembly builds
 * while reusing the exact same GPU struct layouts, dual font atlas glyph
 * layout (`font_atlas.h`), clip-rect UV trimming, GlassContainer smooth-min
 * cluster builder, and 64-bit FNV-1a damage hash / idle-skip logic as
 * `native/vitro_core.c`.
 *
 * Browser WebGPU (`navigator.gpu`), DOM events, clipboard, virtual wallpaper
 * fetching, and async PNG export live in `packages/vitro_host/web/vitro_web_host.js`
 * and are imported via the `"vitro_web"` WASM import module.
 *
 * On Web, blocking main-thread loops (`nanosleep`, `wgpuDevicePoll`) are never
 * called; `vitro_web_host.js` drives `App.tick_interactive` from
 * `requestAnimationFrame` with a timestamp accumulator for 24/30/60 FPS caps.
 * ============================================================================ */

#if defined(__wasm__) || defined(VITRO_WEB_HOST_TEST)

#include "vitro_host.h"
#include "vitro_pacer.h"
#include "font_atlas.h"

#include <stddef.h>
#include <stdint.h>

#if defined(__wasm__) && !defined(__wasi__) && !defined(__EMSCRIPTEN__)
/* Freestanding wasm32-unknown-unknown: no libc headers available */
static inline float fabsf(float x) {
    return __builtin_fabsf(x);
}
static inline size_t strlen(const char* s) {
    size_t n = 0;
    while (s[n] != '\0') n++;
    return n;
}
static inline void* memcpy(void* dst, const void* src, size_t n) {
    unsigned char* d = (unsigned char*)dst;
    const unsigned char* s = (const unsigned char*)src;
    for (size_t i = 0; i < n; i++) d[i] = s[i];
    return dst;
}
static inline void* memset(void* dst, int c, size_t n) {
    unsigned char* d = (unsigned char*)dst;
    unsigned char v = (unsigned char)c;
    for (size_t i = 0; i < n; i++) d[i] = v;
    return dst;
}
#else
#include <math.h>
#include <stdlib.h>
#include <string.h>
#endif

/* ============================================================================
 * WASM Import / Export Macros
 * On wasm32 (clang / emcc), annotate JS imports under module "vitro_web" and
 * export helper symbols cleanly. On native host unit-test builds (gcc/clang),
 * resolve as regular extern C symbols so the full bridge can be tested natively.
 * ============================================================================ */
#if defined(__wasm__)
#define VITRO_WEB_IMPORT(name) __attribute__((import_module("vitro_web"), import_name(name)))
#define VITRO_WEB_EXPORT(name) __attribute__((export_name(name)))
#else
#define VITRO_WEB_IMPORT(name)
#define VITRO_WEB_EXPORT(name)
#endif

/* ============================================================================
 * GPU Structs — Exact Bit-for-Bit Match with `vitro_core.c` & WGSL Shaders
 * ============================================================================ */
typedef struct SceneUniformsGPU {
    float res_x, res_y, wallpaper_id, fade_t;
    float aspect_a, aspect_b, has_a, has_b;
} SceneUniformsGPU;

typedef struct BlurUniformsGPU {
    float tx, ty, offset;
    uint32_t mode;
} BlurUniformsGPU;

#define VITRO_MAX_GROUP_CLUSTERS 8
typedef struct GlassUniformsGPU {
    float res_x, res_y;
    uint32_t pill_count;
    uint32_t group_cluster_count;
    float group_bboxes[VITRO_MAX_GROUP_CLUSTERS][4];
    uint32_t group_masks[VITRO_MAX_GROUP_CLUSTERS][2];
    VitroGlassPill pills[VITRO_MAX_PILLS];
} GlassUniformsGPU;

typedef struct UiGlyphGPU {
    float x, y, w, h;
    float u0, v0, u1, v1;
    float r, g, b, a;
} UiGlyphGPU;

typedef struct UiStorageGPU {
    float res_x, res_y;
    uint32_t rect_count;
    uint32_t glyph_count;
    VitroUiRect rects[VITRO_MAX_UI_RECTS];
    UiGlyphGPU glyphs[VITRO_MAX_GLYPHS];
} UiStorageGPU;

/* Frame submission descriptor read by `vitro_web_host.js` directly from WASM
 * linear memory (all fixed-width 32-bit fields for zero-ambiguity DataView reads). */
typedef struct VitroWebFrameDesc {
    uint32_t scene_ptr;          /* +0:  pointer to SceneUniformsGPU (32 B) */
    uint32_t scene_bytes;        /* +4:  32 */
    uint32_t glass_ptr;          /* +8:  pointer to GlassUniformsGPU */
    uint32_t glass_bytes;        /* +12: active byte size to upload */
    uint32_t ui_ptr;             /* +16: pointer to UiStorageGPU */
    uint32_t ui_hdr_rects_bytes; /* +20: header + active rects byte size */
    uint32_t ui_glyphs_offset;   /* +24: offsetof(UiStorageGPU, glyphs) = 49168 */
    uint32_t ui_glyphs_bytes;    /* +28: active glyphs byte size */
    uint32_t pill_count;         /* +32 */
    uint32_t group_cluster_count;/* +36 */
    uint32_t rect_count;         /* +40 */
    uint32_t glyph_count;        /* +44 */
    int32_t  logical_width;      /* +48 */
    int32_t  logical_height;     /* +52 */
    int32_t  phys_width;         /* +56 */
    int32_t  phys_height;        /* +60 */
    float    dpi_scale;          /* +64 */
    int32_t  render_mode;        /* +68: 0 = solid, 1 = glass */
    int32_t  is_solid_frame;     /* +72: 1 if pill_count == 0 */
    int32_t  scene_dirty;        /* +76: 1 if scene_tex needs rebuild */
    int32_t  blur_dirty;         /* +80: 1 if 2-pass Kawase blur needs rebuild */
    int32_t  has_standalone;     /* +84: 1 if any pill has group_id == 0 */
    int32_t  has_lens;           /* +88: 1 if any pill has group_id == 2 */
    int32_t  headless;           /* +92 */
} VitroWebFrameDesc;

#if defined(__STDC_VERSION__) && __STDC_VERSION__ >= 201112L
_Static_assert(sizeof(SceneUniformsGPU) == 32, "SceneUniformsGPU must match WGSL SceneUniforms (32B)");
_Static_assert((sizeof(SceneUniformsGPU) % 16) == 0, "SceneUniformsGPU must be 16-byte aligned");
_Static_assert(sizeof(BlurUniformsGPU) == 16, "BlurUniformsGPU must match WGSL BlurUniforms (16B)");
_Static_assert((sizeof(BlurUniformsGPU) % 16) == 0, "BlurUniformsGPU must be 16-byte aligned");
_Static_assert(sizeof(VitroGlassPill) == 96, "VitroGlassPill must match WGSL GlassPill (96B)");
_Static_assert((sizeof(VitroGlassPill) % 16) == 0, "VitroGlassPill must be 16-byte aligned");
_Static_assert(sizeof(GlassUniformsGPU) == 6352, "GlassUniformsGPU must match WGSL GlassUniforms (6352B)");
_Static_assert((sizeof(GlassUniformsGPU) % 16) == 0, "GlassUniformsGPU must be 16-byte aligned");
_Static_assert(sizeof(GlassUniformsGPU) <= 65536, "GlassUniformsGPU must fit within 64 KiB uniform limit");
_Static_assert(offsetof(GlassUniformsGPU, group_bboxes) == 16, "GlassUniformsGPU.group_bboxes offset must be 16");
_Static_assert(offsetof(GlassUniformsGPU, group_masks) == 144, "GlassUniformsGPU.group_masks offset must be 144");
_Static_assert(offsetof(GlassUniformsGPU, pills) == 208, "GlassUniformsGPU.pills offset must be 208");
_Static_assert(sizeof(VitroUiRect) == 64, "VitroUiRect must match WGSL UiRect (64B)");
_Static_assert((sizeof(VitroUiRect) % 16) == 0, "VitroUiRect must be 16-byte aligned");
_Static_assert(sizeof(UiGlyphGPU) == 48, "UiGlyphGPU must match WGSL UiGlyph (48B)");
_Static_assert((sizeof(UiGlyphGPU) % 16) == 0, "UiGlyphGPU must be 16-byte aligned");
_Static_assert(sizeof(UiStorageGPU) == 245776, "UiStorageGPU must match WGSL UiUniforms (245776B)");
_Static_assert((sizeof(UiStorageGPU) % 16) == 0, "UiStorageGPU must be 16-byte aligned");
_Static_assert(sizeof(UiStorageGPU) <= 134217728, "UiStorageGPU must fit within 128 MiB storage limit");
_Static_assert(offsetof(UiStorageGPU, rects) == 16, "UiStorageGPU.rects offset must be 16");
_Static_assert(offsetof(UiStorageGPU, glyphs) == 49168, "UiStorageGPU.glyphs offset must be 49168");
_Static_assert((VITRO_FONT_ATLAS_W % 256) == 0, "Font atlas width must be a 256-byte multiple");
_Static_assert(sizeof(VITRO_FONT_ATLAS_R8) == (size_t)VITRO_FONT_ATLAS_W * (size_t)VITRO_FONT_ATLAS_H, "Font atlas R8 size must equal W*H");
_Static_assert(sizeof(VitroWebFrameDesc) == 96, "VitroWebFrameDesc must be 96 bytes");
#endif

/* ============================================================================
 * JS Host Imports (implemented in `packages/vitro_host/web/vitro_web_host.js`)
 * ============================================================================ */
VITRO_WEB_IMPORT("now_sec")
extern double vitro_web_now_sec(void);

VITRO_WEB_IMPORT("init")
extern int32_t vitro_web_init(
    int32_t width,
    int32_t height,
    int32_t headless,
    const uint8_t* font_atlas_ptr,
    uint32_t atlas_w,
    uint32_t atlas_h
);

VITRO_WEB_IMPORT("shutdown")
extern void vitro_web_shutdown(void);

VITRO_WEB_IMPORT("poll_input")
extern void vitro_web_poll_input(VitroInput* out_input);

/* Returns GPU submission duration in milliseconds (negative on error). */
VITRO_WEB_IMPORT("submit_frame")
extern float vitro_web_submit_frame(const VitroWebFrameDesc* desc);

VITRO_WEB_IMPORT("clipboard_set")
extern void vitro_web_clipboard_set(const char* ptr, int32_t len);

VITRO_WEB_IMPORT("clipboard_get")
extern int32_t vitro_web_clipboard_get(char* dst, int32_t cap);

VITRO_WEB_IMPORT("load_wallpaper")
extern int32_t vitro_web_load_wallpaper(const char* path_ptr, int32_t path_len);

VITRO_WEB_IMPORT("scan_dir")
extern int32_t vitro_web_scan_dir(const char* dir_ptr, int32_t dir_len);

VITRO_WEB_IMPORT("file_exists")
extern int32_t vitro_web_file_exists(const char* path_ptr, int32_t path_len);

VITRO_WEB_IMPORT("save_png")
extern int32_t vitro_web_save_png(const char* path_ptr, int32_t path_len);

VITRO_WEB_IMPORT("set_render_mode")
extern void vitro_web_set_render_mode(int32_t mode);

VITRO_WEB_IMPORT("set_fps_cap")
extern void vitro_web_set_fps_cap(int32_t fps_cap);

/* ============================================================================
 * Shared Web Host State
 * ============================================================================ */
#define VITRO_MAX_SCAN_ENTRIES 256
#define VITRO_MAX_PATH_LEN     512

typedef struct VitroWebState {
    int32_t width, height;
    int32_t phys_width, phys_height;
    float dpi_scale;
    int32_t headless;
    int32_t backend_id;
    int32_t initialized;

    double last_frame_time;
    int32_t wallpaper_id;
    float wp_fade_t;
    float wp_aspect_a, wp_aspect_b;
    int32_t wp_has_a, wp_has_b;
    int32_t wp_scene_dirty;

    SceneUniformsGPU scene_cpu;
    GlassUniformsGPU glass_cpu;
    UiStorageGPU ui_cpu;

    uint64_t last_frame_hash;
    uint32_t settled_presents;
    int32_t force_redraw;
    int32_t last_frame_skipped;
    int32_t blur_dirty;

    int32_t active_font_family;
    int clip_enabled;
    float clip_x0, clip_y0, clip_x1, clip_y1;
    char clipboard_buf[512];

    char scan_entries[VITRO_MAX_SCAN_ENTRIES][VITRO_MAX_PATH_LEN];
    int32_t scan_count;

    int32_t last_png_w;
    int32_t last_png_h;
    int32_t last_png_valid;
} VitroWebState;

static VitroWebState W;
static int32_t g_web_requested_backend = VITRO_BACKEND_WEBGPU;
static int32_t g_web_render_mode = VITRO_RENDER_MODE_SOLID;
static int32_t g_web_fps_cap = VITRO_FPS_CAP_60;

static int32_t normalize_render_mode_w(int32_t mode) {
    return (mode == VITRO_RENDER_MODE_GLASS) ? VITRO_RENDER_MODE_GLASS : VITRO_RENDER_MODE_SOLID;
}

static int32_t normalize_fps_cap_w(int32_t fps_cap) {
    if (fps_cap == VITRO_FPS_CAP_24) return VITRO_FPS_CAP_24;
    if (fps_cap == VITRO_FPS_CAP_30) return VITRO_FPS_CAP_30;
    if (fps_cap == VITRO_FPS_CAP_60) return VITRO_FPS_CAP_60;
    return VITRO_FPS_CAP_UNLIMITED;
}

static int32_t compute_effective_fps_cap_w(int32_t mode, int32_t fps_cap) {
    (void)mode;
    return normalize_fps_cap_w(fps_cap);
}

/* ============================================================================
 * WASM-Exported Helpers for `vitro_web_host.js`
 * ============================================================================ */
VITRO_WEB_EXPORT("vitro_web_set_surface_metrics")
void vitro_web_set_surface_metrics(
    int32_t logical_w,
    int32_t logical_h,
    int32_t phys_w,
    int32_t phys_h,
    float dpi_scale
) {
    if (logical_w > 0) W.width = logical_w;
    if (logical_h > 0) W.height = logical_h;
    if (phys_w > 0) W.phys_width = phys_w;
    if (phys_h > 0) W.phys_height = phys_h;
    if (dpi_scale > 0.0f) W.dpi_scale = dpi_scale;
    W.force_redraw = 1;
    W.blur_dirty = 1;
}

VITRO_WEB_EXPORT("vitro_web_set_wallpaper_meta")
void vitro_web_set_wallpaper_meta(float aspect_a, float aspect_b, int32_t has_a, int32_t has_b) {
    W.wp_aspect_a = aspect_a;
    W.wp_aspect_b = aspect_b;
    W.wp_has_a = has_a ? 1 : 0;
    W.wp_has_b = has_b ? 1 : 0;
    W.wp_scene_dirty = 1;
    W.force_redraw = 1;
}

VITRO_WEB_EXPORT("vitro_web_clear_scan_entries")
void vitro_web_clear_scan_entries(void) {
    W.scan_count = 0;
}

VITRO_WEB_EXPORT("vitro_web_push_scan_entry")
void vitro_web_push_scan_entry(const char* entry) {
    if (!entry || W.scan_count >= VITRO_MAX_SCAN_ENTRIES) return;
    size_t n = strlen(entry);
    if (n >= VITRO_MAX_PATH_LEN) n = VITRO_MAX_PATH_LEN - 1;
    memcpy(W.scan_entries[W.scan_count], entry, n);
    W.scan_entries[W.scan_count][n] = '\0';
    W.scan_count++;
}

VITRO_WEB_EXPORT("vitro_web_set_last_png_info")
void vitro_web_set_last_png_info(int32_t w, int32_t h, int32_t valid) {
    W.last_png_w = w;
    W.last_png_h = h;
    W.last_png_valid = valid ? 1 : 0;
}

VITRO_WEB_EXPORT("vitro_web_get_font_atlas_ptr")
const uint8_t* vitro_web_get_font_atlas_ptr(void) {
    return VITRO_FONT_ATLAS_R8;
}

VITRO_WEB_EXPORT("vitro_web_get_backend_id")
int32_t vitro_web_get_backend_id(void) {
    return W.backend_id ? W.backend_id : VITRO_BACKEND_WEBGPU;
}

VITRO_WEB_EXPORT("vitro_web_force_redraw")
void vitro_web_force_redraw(void) {
    W.force_redraw = 1;
}

VITRO_WEB_EXPORT("vitro_web_point_in_ui")
int32_t vitro_web_point_in_ui(float px, float py, float margin) {
    for (uint32_t i = 0; i < W.ui_cpu.rect_count; i++) {
        const VitroUiRect* r = &W.ui_cpu.rects[i];
        if (px >= r->x - margin && px <= r->x + r->w + margin &&
            py >= r->y - margin && py <= r->y + r->h + margin) {
            return 1;
        }
    }
    for (uint32_t i = 0; i < W.glass_cpu.pill_count; i++) {
        const VitroGlassPill* p = &W.glass_cpu.pills[i];
        if (px >= p->cx - p->half_w - margin && px <= p->cx + p->half_w + margin &&
            py >= p->cy - p->half_h - margin && py <= p->cy + p->half_h + margin) {
            return 1;
        }
    }
    return 0;
}

/* ============================================================================
 * Shared Batching, Group Clusters & Damage Hash (identical to `vitro_core.c`)
 * ============================================================================ */
static inline int is_merge_group_id(int gid) {
    return gid == 1 || gid >= 10;
}

static void build_group_clusters_for(GlassUniformsGPU* g) {
    g->res_x = (float)W.width;
    g->res_y = (float)W.height;

    float p_bb[VITRO_MAX_PILLS][4];
    uint64_t p_mask[VITRO_MAX_PILLS];
    int p_gid[VITRO_MAX_PILLS];
    int p_alive[VITRO_MAX_PILLS];
    uint32_t c_cnt = 0;

    for (uint32_t i = 0; i < g->pill_count && i < VITRO_MAX_PILLS; i++) {
        const VitroGlassPill* p = &g->pills[i];
        if (is_merge_group_id(p->group_id)) {
            float pad = p->smooth_min_k * 0.30f + 22.0f;
            p_bb[c_cnt][0] = p->cx - p->half_w * 1.10f - pad;
            p_bb[c_cnt][1] = p->cy - p->half_h * 1.10f - pad;
            p_bb[c_cnt][2] = p->cx + p->half_w * 1.10f + pad;
            p_bb[c_cnt][3] = p->cy + p->half_h * 1.10f + pad;
            p_mask[c_cnt] = (UINT64_C(1) << i);
            p_gid[c_cnt] = p->group_id;
            p_alive[c_cnt] = 1;
            c_cnt++;
        }
    }

    int merged = 1;
    while (merged) {
        merged = 0;
        for (uint32_t a = 0; a < c_cnt; a++) {
            if (!p_alive[a]) continue;
            for (uint32_t b = a + 1; b < c_cnt; b++) {
                if (!p_alive[b]) continue;
                if (p_gid[a] != p_gid[b]) continue;
                int overlap = !(p_bb[a][2] < p_bb[b][0] || p_bb[b][2] < p_bb[a][0] ||
                                p_bb[a][3] < p_bb[b][1] || p_bb[b][3] < p_bb[a][1]);
                if (overlap) {
                    if (p_bb[b][0] < p_bb[a][0]) p_bb[a][0] = p_bb[b][0];
                    if (p_bb[b][1] < p_bb[a][1]) p_bb[a][1] = p_bb[b][1];
                    if (p_bb[b][2] > p_bb[a][2]) p_bb[a][2] = p_bb[b][2];
                    if (p_bb[b][3] > p_bb[a][3]) p_bb[a][3] = p_bb[b][3];
                    p_mask[a] |= p_mask[b];
                    p_alive[b] = 0;
                    merged = 1;
                }
            }
        }
    }

    uint32_t out_cnt = 0;
    for (uint32_t i = 0; i < VITRO_MAX_GROUP_CLUSTERS; i++) {
        g->group_bboxes[i][0] = 0.0f; g->group_bboxes[i][1] = 0.0f;
        g->group_bboxes[i][2] = 0.0f; g->group_bboxes[i][3] = 0.0f;
        g->group_masks[i][0] = 0u;    g->group_masks[i][1] = 0u;
    }
    for (uint32_t a = 0; a < c_cnt; a++) {
        if (!p_alive[a]) continue;
        float x0 = p_bb[a][0] < 0.0f ? 0.0f : p_bb[a][0];
        float y0 = p_bb[a][1] < 0.0f ? 0.0f : p_bb[a][1];
        float x1 = p_bb[a][2] > (float)W.width  ? (float)W.width  : p_bb[a][2];
        float y1 = p_bb[a][3] > (float)W.height ? (float)W.height : p_bb[a][3];
        if (out_cnt < VITRO_MAX_GROUP_CLUSTERS) {
            g->group_bboxes[out_cnt][0] = x0; g->group_bboxes[out_cnt][1] = y0;
            g->group_bboxes[out_cnt][2] = x1; g->group_bboxes[out_cnt][3] = y1;
            g->group_masks[out_cnt][0] = (uint32_t)(p_mask[a] & 0xFFFFFFFFu);
            g->group_masks[out_cnt][1] = (uint32_t)(p_mask[a] >> 32);
            out_cnt++;
        } else {
            uint32_t last = VITRO_MAX_GROUP_CLUSTERS - 1;
            if (x0 < g->group_bboxes[last][0]) g->group_bboxes[last][0] = x0;
            if (y0 < g->group_bboxes[last][1]) g->group_bboxes[last][1] = y0;
            if (x1 > g->group_bboxes[last][2]) g->group_bboxes[last][2] = x1;
            if (y1 > g->group_bboxes[last][3]) g->group_bboxes[last][3] = y1;
            g->group_masks[last][0] |= (uint32_t)(p_mask[a] & 0xFFFFFFFFu);
            g->group_masks[last][1] |= (uint32_t)(p_mask[a] >> 32);
        }
    }
    g->group_cluster_count = out_cnt;
}

static uint64_t fnv1a_bytes(uint64_t h, const void* data, size_t len) {
    const uint8_t* p = (const uint8_t*)data;
    for (size_t i = 0; i < len; i++) {
        h ^= (uint64_t)p[i];
        h *= 1099511628211ULL;
    }
    return h;
}

static uint64_t compute_frame_damage_hash(void) {
    uint64_t h = 14695981039346656037ULL;
    h = fnv1a_bytes(h, &W.width, sizeof(W.width));
    h = fnv1a_bytes(h, &W.height, sizeof(W.height));
    h = fnv1a_bytes(h, &W.phys_width, sizeof(W.phys_width));
    h = fnv1a_bytes(h, &W.phys_height, sizeof(W.phys_height));
    h = fnv1a_bytes(h, &W.dpi_scale, sizeof(W.dpi_scale));
    h = fnv1a_bytes(h, &W.wallpaper_id, sizeof(W.wallpaper_id));
    h = fnv1a_bytes(h, &W.wp_fade_t, sizeof(W.wp_fade_t));
    h = fnv1a_bytes(h, &g_web_render_mode, sizeof(g_web_render_mode));
    h = fnv1a_bytes(h, &W.glass_cpu.pill_count, sizeof(W.glass_cpu.pill_count));
    if (W.glass_cpu.pill_count > 0) {
        h = fnv1a_bytes(h, W.glass_cpu.pills, (size_t)W.glass_cpu.pill_count * sizeof(VitroGlassPill));
    }
    h = fnv1a_bytes(h, &W.ui_cpu.rect_count, sizeof(W.ui_cpu.rect_count));
    if (W.ui_cpu.rect_count > 0) {
        h = fnv1a_bytes(h, W.ui_cpu.rects, (size_t)W.ui_cpu.rect_count * sizeof(VitroUiRect));
    }
    h = fnv1a_bytes(h, &W.ui_cpu.glyph_count, sizeof(W.ui_cpu.glyph_count));
    if (W.ui_cpu.glyph_count > 0) {
        h = fnv1a_bytes(h, W.ui_cpu.glyphs, (size_t)W.ui_cpu.glyph_count * sizeof(UiGlyphGPU));
    }
    return h;
}

/* ============================================================================
 * Public 36-Symbol C FFI Implementation (`vitro_host.h`)
 * ============================================================================ */

void vitro_host_set_backend(int32_t mode) {
    g_web_requested_backend = mode;
}

void vitro_host_set_render_mode(int32_t mode) {
    int32_t norm = normalize_render_mode_w(mode);
    if (g_web_render_mode != norm) {
        g_web_render_mode = norm;
        W.force_redraw = 1;
        W.blur_dirty = 1;
    }
    vitro_web_set_render_mode(norm);
}

int32_t vitro_host_get_render_mode(void) {
    return g_web_render_mode;
}

void vitro_host_set_fps_cap(int32_t fps_cap) {
    int32_t norm = normalize_fps_cap_w(fps_cap);
    g_web_fps_cap = norm;
    vitro_web_set_fps_cap(norm);
}

int32_t vitro_host_get_fps_cap(void) {
    return g_web_fps_cap;
}

int32_t vitro_host_get_effective_fps_cap(void) {
    return compute_effective_fps_cap_w(g_web_render_mode, g_web_fps_cap);
}

void vitro_host_set_wallpaper(int32_t wallpaper_id) {
    if (wallpaper_id < 0) wallpaper_id = 0;
    if (wallpaper_id > 4) wallpaper_id = 4;
    if (W.wallpaper_id != wallpaper_id) {
        W.wallpaper_id = wallpaper_id;
        W.wp_scene_dirty = 1;
        W.force_redraw = 1;
    }
}

int32_t vitro_host_load_wallpaper_image(const char* path) {
    if (!path || !path[0]) return -1;
    int32_t rc = vitro_web_load_wallpaper(path, (int32_t)strlen(path));
    if (rc == 0) {
        W.wallpaper_id = 4;
        W.wp_scene_dirty = 1;
        W.force_redraw = 1;
    }
    return rc;
}

void vitro_host_set_wallpaper_fade(float fade_t) {
    if (fade_t < 0.0f) fade_t = 0.0f;
    if (fade_t > 1.0f) fade_t = 1.0f;
    if (fabsf(W.wp_fade_t - fade_t) > 1e-4f) {
        W.wp_fade_t = fade_t;
        W.wp_scene_dirty = 1;
        W.force_redraw = 1;
    }
}

int32_t vitro_host_scan_dir(const char* dir_path) {
    W.scan_count = 0;
    const char* d = (dir_path && dir_path[0]) ? dir_path : "";
    (void)vitro_web_scan_dir(d, (int32_t)strlen(d));
    return W.scan_count;
}

int32_t vitro_host_scan_entry_len(int32_t idx) {
    if (idx < 0 || idx >= W.scan_count) return 0;
    return (int32_t)strlen(W.scan_entries[idx]);
}

int32_t vitro_host_scan_entry_byte(int32_t idx, int32_t byte_idx) {
    if (idx < 0 || idx >= W.scan_count) return 0;
    int32_t len = (int32_t)strlen(W.scan_entries[idx]);
    if (byte_idx < 0 || byte_idx >= len) return 0;
    return (int32_t)(uint8_t)W.scan_entries[idx][byte_idx];
}

int32_t vitro_host_get_exe_dir_len(void) {
    return 1; /* Virtual web root "." */
}

int32_t vitro_host_get_exe_dir_byte(int32_t idx) {
    return (idx == 0) ? (int32_t)'.' : 0;
}

int32_t vitro_host_file_exists(const char* path) {
    if (!path || !path[0]) return 0;
    return vitro_web_file_exists(path, (int32_t)strlen(path));
}

int32_t vitro_host_mkdir(const char* path) {
    (void)path;
    return 1; /* Virtual filesystem on Web */
}

int32_t vitro_host_download_file(const char* url, const char* dest_path) {
    (void)dest_path;
    if (!url || !url[0]) return -1;
    /* On Web, wallpapers/assets are fetched asynchronously via browser fetch() */
    return vitro_web_load_wallpaper(url, (int32_t)strlen(url));
}

int32_t vitro_host_init(int32_t width, int32_t height, int32_t headless) {
    memset(&W, 0, sizeof(W));
    W.width = (width > 0) ? width : 800;
    W.height = (height > 0) ? height : 520;
    W.phys_width = W.width;
    W.phys_height = W.height;
    W.dpi_scale = 1.0f;
    W.headless = headless ? 1 : 0;
    W.backend_id = VITRO_BACKEND_WEBGPU;
    W.wp_fade_t = 1.0f;
    W.wp_aspect_a = 16.0f / 9.0f;
    W.wp_aspect_b = 16.0f / 9.0f;
    W.force_redraw = 1;
    W.blur_dirty = 1;
    W.last_frame_time = vitro_web_now_sec();

    int32_t rc = vitro_web_init(
        W.width,
        W.height,
        W.headless,
        VITRO_FONT_ATLAS_R8,
        VITRO_FONT_ATLAS_W,
        VITRO_FONT_ATLAS_H
    );
    if (rc != 0) {
        return rc;
    }
    W.initialized = 1;
    vitro_web_set_render_mode(g_web_render_mode);
    vitro_web_set_fps_cap(g_web_fps_cap);
    return 0;
}

void vitro_host_shutdown(void) {
    if (W.initialized) {
        vitro_web_shutdown();
        W.initialized = 0;
    }
}

void vitro_host_poll_input(VitroInput* out_input) {
    if (!out_input) return;
    memset(out_input, 0, sizeof(*out_input));
    vitro_web_poll_input(out_input);

    double now = vitro_web_now_sec();
    double dt = now - W.last_frame_time;
    W.last_frame_time = now;
    if (dt < 0.0001) dt = 0.0001;
    if (dt > 0.1) dt = 0.1;

    if (out_input->window_width <= 0) out_input->window_width = W.width;
    if (out_input->window_height <= 0) out_input->window_height = W.height;
    if (out_input->dt_sec <= 0.0f) out_input->dt_sec = (float)dt;
    if (out_input->resized) {
        W.width = out_input->window_width;
        W.height = out_input->window_height;
        W.force_redraw = 1;
        W.blur_dirty = 1;
    }
}

void vitro_host_clear_ui(void) {
    W.glass_cpu.pill_count = 0;
    W.glass_cpu.group_cluster_count = 0;
    W.ui_cpu.rect_count = 0;
    W.ui_cpu.glyph_count = 0;
    W.clip_enabled = 0;
}

void vitro_host_set_font_family(int32_t family) {
    int32_t f = (family == 1) ? 1 : 0;
    if (W.active_font_family != f) {
        W.active_font_family = f;
        W.force_redraw = 1;
    }
}

void vitro_host_set_ui_clip(float x, float y, float w, float h) {
    W.clip_enabled = 1;
    W.clip_x0 = x;
    W.clip_y0 = y;
    W.clip_x1 = x + (w > 0.0f ? w : 0.0f);
    W.clip_y1 = y + (h > 0.0f ? h : 0.0f);
}

void vitro_host_clear_ui_clip(void) {
    W.clip_enabled = 0;
}

void vitro_host_clipboard_set(const char* text) {
    if (!text) text = "";
    size_t n = strlen(text);
    if (n >= sizeof(W.clipboard_buf)) n = sizeof(W.clipboard_buf) - 1;
    memcpy(W.clipboard_buf, text, n);
    W.clipboard_buf[n] = '\0';
    vitro_web_clipboard_set(W.clipboard_buf, (int32_t)n);
}

int32_t vitro_host_clipboard_get_len(void) {
    int32_t got = vitro_web_clipboard_get(W.clipboard_buf, (int32_t)sizeof(W.clipboard_buf));
    if (got >= 0 && got < (int32_t)sizeof(W.clipboard_buf)) {
        W.clipboard_buf[got] = '\0';
    }
    return (int32_t)strlen(W.clipboard_buf);
}

int32_t vitro_host_clipboard_get_byte(int32_t idx) {
    int32_t len = (int32_t)strlen(W.clipboard_buf);
    if (idx < 0 || idx >= len) return 0;
    return (int32_t)(uint8_t)W.clipboard_buf[idx];
}

void vitro_host_push_pill(const VitroGlassPill* pill) {
    if (pill && W.glass_cpu.pill_count < VITRO_MAX_PILLS) {
        W.glass_cpu.pills[W.glass_cpu.pill_count++] = *pill;
    }
}

void vitro_host_push_rect(const VitroUiRect* rect) {
    if (!rect || W.ui_cpu.rect_count >= VITRO_MAX_UI_RECTS) return;
    VitroUiRect r = *rect;
    if (W.clip_enabled) {
        float x0 = r.x < W.clip_x0 ? W.clip_x0 : r.x;
        float y0 = r.y < W.clip_y0 ? W.clip_y0 : r.y;
        float x1 = (r.x + r.w) > W.clip_x1 ? W.clip_x1 : (r.x + r.w);
        float y1 = (r.y + r.h) > W.clip_y1 ? W.clip_y1 : (r.y + r.h);
        if (x1 <= x0 || y1 <= y0) return;
        r.x = x0; r.y = y0; r.w = x1 - x0; r.h = y1 - y0;
    }
    W.ui_cpu.rects[W.ui_cpu.rect_count++] = r;
}

float vitro_host_measure_text(float scale, const char* text) {
    if (!text) return 0.0f;
    int32_t fi = (W.active_font_family == 1) ? 1 : 0;
    float k = (scale * VITRO_FONT_SCALE_PX) / VITRO_FONT_BASE_PX;
    float w = 0.0f;
    for (const char* p = text; *p; p++) {
        uint8_t ch = (uint8_t)(*p);
        if (ch >= 32 && ch <= 126) {
            w += VITRO_FONT_METRICS[fi][ch - 32].adv * k;
        } else {
            w += 18.0f * k;
        }
    }
    return w;
}

void vitro_host_push_text(
    float x, float y, float scale, const char* text,
    float r, float g, float b, float a
) {
    if (!text) return;
    int32_t fi = (W.active_font_family == 1) ? 1 : 0;
    float k = (scale * VITRO_FONT_SCALE_PX) / VITRO_FONT_BASE_PX;
    float cx = x;
    for (const char* p = text; *p && W.ui_cpu.glyph_count < VITRO_MAX_GLYPHS; p++) {
        uint8_t ch = (uint8_t)(*p);
        if (ch >= 32 && ch <= 126) {
            const VitroGlyphMetric* m = &VITRO_FONT_METRICS[fi][ch - 32];
            if (m->w > 0.0f && m->h > 0.0f) {
                float gx0 = cx + m->bx * k;
                float gy0 = y + m->by * k;
                float gw = m->w * k;
                float gh = m->h * k;
                float gx1 = gx0 + gw;
                float gy1 = gy0 + gh;
                const float orig_u0 = m->u0, orig_v0 = m->v0, orig_u1 = m->u1, orig_v1 = m->v1;
                const float du = orig_u1 - orig_u0;
                const float dv = orig_v1 - orig_v0;
                float u0 = orig_u0, v0 = orig_v0, u1 = orig_u1, v1 = orig_v1;
                int visible = 1;
                if (W.clip_enabled) {
                    if (gx1 <= W.clip_x0 || gx0 >= W.clip_x1 || gy1 <= W.clip_y0 || gy0 >= W.clip_y1) {
                        visible = 0;
                    } else {
                        if (gx0 < W.clip_x0 && gw > 1e-4f) {
                            float t = (W.clip_x0 - gx0) / gw;
                            u0 = orig_u0 + du * t;
                            gx0 = W.clip_x0;
                        }
                        if (gx1 > W.clip_x1 && gw > 1e-4f) {
                            float t = (gx1 - W.clip_x1) / gw;
                            u1 = orig_u1 - du * t;
                            gx1 = W.clip_x1;
                        }
                        if (gy0 < W.clip_y0 && gh > 1e-4f) {
                            float t = (W.clip_y0 - gy0) / gh;
                            v0 = orig_v0 + dv * t;
                            gy0 = W.clip_y0;
                        }
                        if (gy1 > W.clip_y1 && gh > 1e-4f) {
                            float t = (gy1 - W.clip_y1) / gh;
                            v1 = orig_v1 - dv * t;
                            gy1 = W.clip_y1;
                        }
                        if (gx1 <= gx0 || gy1 <= gy0) visible = 0;
                    }
                }
                if (visible) {
                    UiGlyphGPU gl;
                    gl.x = gx0; gl.y = gy0;
                    gl.w = gx1 - gx0; gl.h = gy1 - gy0;
                    gl.u0 = u0; gl.v0 = v0;
                    gl.u1 = u1; gl.v1 = v1;
                    gl.r = r; gl.g = g; gl.b = b; gl.a = a;
                    W.ui_cpu.glyphs[W.ui_cpu.glyph_count++] = gl;
                }
            }
            cx += m->adv * k;
        } else {
            cx += 18.0f * k;
        }
    }
}

void vitro_host_render_frame(int32_t scene_dirty, VitroFrameStats* out_stats) {
    double t0 = vitro_web_now_sec();
    if (W.wp_scene_dirty) {
        scene_dirty = 1;
        W.wp_scene_dirty = 0;
    }

    const int32_t active_mode = g_web_render_mode;
    const int32_t active_fps_cap = g_web_fps_cap;
    const int32_t eff_fps_cap = compute_effective_fps_cap_w(active_mode, active_fps_cap);
    const int force_no_glass = (active_mode == VITRO_RENDER_MODE_SOLID);

    if (force_no_glass) {
        W.glass_cpu.pill_count = 0;
        W.glass_cpu.group_cluster_count = 0;
    } else {
        for (uint32_t i = 0; i < W.glass_cpu.pill_count; i++) {
            W.glass_cpu.pills[i].dispersion = 0.0f;
        }
    }

    const int is_solid_frame = (W.glass_cpu.pill_count == 0);
    const int32_t active_pill_count = (int32_t)W.glass_cpu.pill_count;
    const uint32_t settled_target = is_solid_frame ? 1u : 3u;

    uint64_t fhash = compute_frame_damage_hash();
    if (!W.headless && !scene_dirty && !W.force_redraw &&
        fhash == W.last_frame_hash && W.settled_presents >= settled_target) {
        /* 0% idle GPU: skip WebGPU encoding and issue 0 queue.submit calls */
        W.last_frame_skipped = 1;
        if (out_stats) {
            out_stats->cpu_ms = 0.0f;
            out_stats->gpu_submit_ms = 0.0f;
            out_stats->scene_rebuilt = -1;
            out_stats->backend_id = VITRO_BACKEND_WEBGPU;
            out_stats->render_mode = active_mode;
            out_stats->fps_cap = active_fps_cap;
            out_stats->effective_fps_cap = eff_fps_cap;
            out_stats->blur_passes = 0;
            out_stats->pill_count = active_pill_count;
            out_stats->paced_wait_ms = 0.0f;
        }
        return;
    }

    if (fhash != W.last_frame_hash || scene_dirty || W.force_redraw) {
        W.last_frame_hash = fhash;
        W.settled_presents = 0;
        W.force_redraw = 0;
    }

    /* Populate SceneUniformsGPU */
    W.scene_cpu.res_x = (float)W.width;
    W.scene_cpu.res_y = (float)W.height;
    W.scene_cpu.wallpaper_id = (float)W.wallpaper_id;
    W.scene_cpu.fade_t = W.wp_fade_t;
    W.scene_cpu.aspect_a = W.wp_aspect_a;
    W.scene_cpu.aspect_b = W.wp_aspect_b;
    W.scene_cpu.has_a = (float)W.wp_has_a;
    W.scene_cpu.has_b = (float)W.wp_has_b;

    /* Populate UiStorageGPU header and GlassUniformsGPU group clusters */
    W.ui_cpu.res_x = (float)W.width;
    W.ui_cpu.res_y = (float)W.height;

    int32_t has_standalone = 0;
    int32_t has_lens = 0;
    if (W.glass_cpu.pill_count > 0) {
        build_group_clusters_for(&W.glass_cpu);
        for (uint32_t i = 0; i < W.glass_cpu.pill_count; i++) {
            int gid = W.glass_cpu.pills[i].group_id;
            if (gid == 0) has_standalone = 1;
            if (gid == 2) has_lens = 1;
        }
    } else {
        W.glass_cpu.group_cluster_count = 0;
    }

    int32_t need_blur = 0;
    int32_t blur_passes_ran = 0;
    if (!is_solid_frame && (scene_dirty || W.blur_dirty)) {
        need_blur = 1;
        blur_passes_ran = 2;
        W.blur_dirty = 0;
    } else if (scene_dirty && is_solid_frame) {
        W.blur_dirty = 1;
    }

    VitroWebFrameDesc desc;
    memset(&desc, 0, sizeof(desc));
    desc.scene_ptr = (uint32_t)(uintptr_t)&W.scene_cpu;
    desc.scene_bytes = (uint32_t)sizeof(SceneUniformsGPU);
    desc.glass_ptr = (uint32_t)(uintptr_t)&W.glass_cpu;
    desc.glass_bytes = (W.glass_cpu.pill_count > 0)
        ? (uint32_t)(offsetof(GlassUniformsGPU, pills) + (size_t)W.glass_cpu.pill_count * sizeof(VitroGlassPill))
        : 0u;
    desc.ui_ptr = (uint32_t)(uintptr_t)&W.ui_cpu;
    desc.ui_hdr_rects_bytes = (uint32_t)(offsetof(UiStorageGPU, rects) + (size_t)W.ui_cpu.rect_count * sizeof(VitroUiRect));
    desc.ui_glyphs_offset = (uint32_t)offsetof(UiStorageGPU, glyphs);
    desc.ui_glyphs_bytes = (uint32_t)((size_t)W.ui_cpu.glyph_count * sizeof(UiGlyphGPU));
    desc.pill_count = W.glass_cpu.pill_count;
    desc.group_cluster_count = W.glass_cpu.group_cluster_count;
    desc.rect_count = W.ui_cpu.rect_count;
    desc.glyph_count = W.ui_cpu.glyph_count;
    desc.logical_width = W.width;
    desc.logical_height = W.height;
    desc.phys_width = W.phys_width;
    desc.phys_height = W.phys_height;
    desc.dpi_scale = W.dpi_scale;
    desc.render_mode = active_mode;
    desc.is_solid_frame = is_solid_frame;
    desc.scene_dirty = scene_dirty ? 1 : 0;
    desc.blur_dirty = need_blur;
    desc.has_standalone = has_standalone;
    desc.has_lens = has_lens;
    desc.headless = W.headless;

    float gpu_ms = vitro_web_submit_frame(&desc);
    if (gpu_ms < 0.0f) gpu_ms = 0.0f;

    if (W.settled_presents < settled_target) {
        W.settled_presents++;
    }
    W.last_frame_skipped = 0;

    double t1 = vitro_web_now_sec();
    if (out_stats) {
        out_stats->cpu_ms = (float)((t1 - t0) * 1000.0);
        out_stats->gpu_submit_ms = gpu_ms;
        out_stats->scene_rebuilt = scene_dirty ? 1 : 0;
        out_stats->backend_id = VITRO_BACKEND_WEBGPU;
        out_stats->render_mode = active_mode;
        out_stats->fps_cap = active_fps_cap;
        out_stats->effective_fps_cap = eff_fps_cap;
        out_stats->blur_passes = blur_passes_ran;
        out_stats->pill_count = active_pill_count;
        out_stats->paced_wait_ms = 0.0f;
    }
}

void vitro_host_profile_passes(
    float* out_blit_ms, float* out_glass_ms, float* out_ui_ms, float* out_glyph_ms
) {
    if (out_blit_ms) *out_blit_ms = 0.0f;
    if (out_glass_ms) *out_glass_ms = 0.0f;
    if (out_ui_ms) *out_ui_ms = 0.0f;
    if (out_glyph_ms) *out_glyph_ms = 0.0f;
}

void vitro_host_profile_damage_passes(
    float dx, float dy, float dw, float dh,
    float* out_blit_ms, float* out_glass_ms, float* out_ui_ms, float* out_glyph_ms
) {
    (void)dx; (void)dy; (void)dw; (void)dh;
    vitro_host_profile_passes(out_blit_ms, out_glass_ms, out_ui_ms, out_glyph_ms);
}

int32_t vitro_host_save_png(const char* path) {
    const char* p = (path && path[0]) ? path : "vitro_screenshot.png";
    return vitro_web_save_png(p, (int32_t)strlen(p));
}

int32_t vitro_host_verify_png(const char* path, int32_t* out_w, int32_t* out_h) {
    (void)path;
    if (!W.last_png_valid || W.last_png_w <= 0 || W.last_png_h <= 0) {
        if (out_w) *out_w = 0;
        if (out_h) *out_h = 0;
        return -1;
    }
    if (out_w) *out_w = W.last_png_w;
    if (out_h) *out_h = W.last_png_h;
    return 0;
}


static uint64_t g_vitro_web_app_handle = 0;

void vitro_host_web_set_app_handle(uint64_t handle) {
    g_vitro_web_app_handle = handle;
}

uint64_t vitro_host_web_get_app_handle(void) {
    return g_vitro_web_app_handle;
}

#endif /* defined(__wasm__) || defined(VITRO_WEB_HOST_TEST) */
