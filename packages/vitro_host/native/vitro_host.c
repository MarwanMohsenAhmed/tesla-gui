#include "vitro_host.h"
#include "shaders.h"
#include "font_atlas.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <stddef.h>

#include <webgpu/webgpu.h>
#include <webgpu/wgpu.h>

#include <ctype.h>
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_JPEG
#define STBI_ONLY_PNG
#define STBI_ONLY_BMP
#include "stb_image.h"

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <windowsx.h>
#include <direct.h>
#include <sys/stat.h>
#else
#include <time.h>
#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>
#include <limits.h>
#endif

static double now_sec(void) {
#ifdef _WIN32
    static LARGE_INTEGER freq = {0};
    if (freq.QuadPart == 0) QueryPerformanceFrequency(&freq);
    LARGE_INTEGER ctr;
    QueryPerformanceCounter(&ctr);
    return (double)ctr.QuadPart / (double)freq.QuadPart;
#else
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + (double)ts.tv_nsec * 1e-9;
#endif
}

/* ============================================================================
 * Minimal Self-Contained RGBA PNG Writer + CRC32 Verifier (zero external deps)
 * ============================================================================ */
static uint32_t crc32_table[256];
static int crc32_ready = 0;

static void init_crc32(void) {
    if (crc32_ready) return;
    for (uint32_t n = 0; n < 256; n++) {
        uint32_t c = n;
        for (int k = 0; k < 8; k++) {
            c = (c & 1) ? (0xedb88320u ^ (c >> 1)) : (c >> 1);
        }
        crc32_table[n] = c;
    }
    crc32_ready = 1;
}

static uint32_t calc_crc32(const uint8_t* buf, size_t len) {
    init_crc32();
    uint32_t c = 0xffffffffu;
    for (size_t i = 0; i < len; i++) {
        c = crc32_table[(c ^ buf[i]) & 0xffu] ^ (c >> 8);
    }
    return c ^ 0xffffffffu;
}

static void put_be32(uint8_t* p, uint32_t v) {
    p[0] = (uint8_t)((v >> 24) & 0xff);
    p[1] = (uint8_t)((v >> 16) & 0xff);
    p[2] = (uint8_t)((v >> 8) & 0xff);
    p[3] = (uint8_t)(v & 0xff);
}

static uint32_t get_be32(const uint8_t* p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}

static int write_chunk(FILE* f, const char type[4], const uint8_t* data, uint32_t len) {
    uint8_t hdr[8];
    put_be32(hdr, len);
    memcpy(hdr + 4, type, 4);
    if (fwrite(hdr, 1, 8, f) != 8) return -1;
    if (len > 0 && fwrite(data, 1, len, f) != len) return -1;
    uint8_t* crc_buf = (uint8_t*)malloc(4 + len);
    if (!crc_buf) return -2;
    memcpy(crc_buf, type, 4);
    if (len > 0) memcpy(crc_buf + 4, data, len);
    uint32_t crc = calc_crc32(crc_buf, 4 + len);
    free(crc_buf);
    uint8_t crc_be[4];
    put_be32(crc_be, crc);
    if (fwrite(crc_be, 1, 4, f) != 4) return -1;
    return 0;
}

static int write_png_rgba(const char* path, uint32_t w, uint32_t h, const uint8_t* rgba) {
    if (!path || !rgba || w == 0 || h == 0) return -1;
    FILE* f = fopen(path, "wb");
    if (!f) return -1;
    static const uint8_t sig[8] = {137, 80, 78, 71, 13, 10, 26, 10};
    if (fwrite(sig, 1, 8, f) != 8) { fclose(f); return -1; }

    uint8_t ihdr[13];
    put_be32(ihdr + 0, w);
    put_be32(ihdr + 4, h);
    ihdr[8] = 8; ihdr[9] = 6; ihdr[10] = 0; ihdr[11] = 0; ihdr[12] = 0;
    if (write_chunk(f, "IHDR", ihdr, 13) != 0) { fclose(f); return -2; }

    size_t row_bytes = (size_t)w * 4 + 1;
    size_t raw_size = row_bytes * (size_t)h;
    uint8_t* raw = (uint8_t*)malloc(raw_size);
    if (!raw) { fclose(f); return -3; }
    for (uint32_t y = 0; y < h; y++) {
        raw[y * row_bytes] = 0;
        memcpy(raw + y * row_bytes + 1, rgba + (size_t)y * w * 4, (size_t)w * 4);
    }

    uint32_t s1 = 1, s2 = 0;
    for (size_t i = 0; i < raw_size; i++) {
        s1 = (s1 + raw[i]) % 65521u;
        s2 = (s2 + s1) % 65521u;
    }
    uint32_t adler = (s2 << 16) | s1;

    size_t num_blocks = (raw_size + 65534) / 65535;
    size_t zsize = 2 + raw_size + num_blocks * 5 + 4;
    uint8_t* zbuf = (uint8_t*)malloc(zsize);
    if (!zbuf) { free(raw); fclose(f); return -3; }
    size_t pos = 0;
    zbuf[pos++] = 0x78; zbuf[pos++] = 0x01;
    size_t rem = raw_size, off = 0;
    while (rem > 0) {
        uint16_t blk = (rem > 65535) ? 65535 : (uint16_t)rem;
        uint8_t final = (rem <= 65535) ? 1 : 0;
        zbuf[pos++] = final;
        zbuf[pos++] = (uint8_t)(blk & 0xff);
        zbuf[pos++] = (uint8_t)((blk >> 8) & 0xff);
        uint16_t nblk = (uint16_t)(~blk);
        zbuf[pos++] = (uint8_t)(nblk & 0xff);
        zbuf[pos++] = (uint8_t)((nblk >> 8) & 0xff);
        memcpy(zbuf + pos, raw + off, blk);
        pos += blk; off += blk; rem -= blk;
    }
    put_be32(zbuf + pos, adler);
    pos += 4;
    int rc = write_chunk(f, "IDAT", zbuf, (uint32_t)pos);
    free(zbuf);
    free(raw);
    if (rc != 0) { fclose(f); return -4; }
    if (write_chunk(f, "IEND", NULL, 0) != 0) { fclose(f); return -5; }
    fclose(f);
    return 0;
}

int32_t vitro_host_verify_png(const char* path, int32_t* out_w, int32_t* out_h) {
    if (out_w) *out_w = 0;
    if (out_h) *out_h = 0;
    if (!path || !path[0]) return -1;
    FILE* f = fopen(path, "rb");
    if (!f) return -2;
    uint8_t hdr[33];
    size_t n = fread(hdr, 1, 33, f);
    fclose(f);
    if (n != 33) return -3;
    static const uint8_t sig[8] = {137, 80, 78, 71, 13, 10, 26, 10};
    if (memcmp(hdr, sig, 8) != 0) return -4;
    if (get_be32(hdr + 8) != 13 || memcmp(hdr + 12, "IHDR", 4) != 0) return -5;
    uint32_t crc_calc = calc_crc32(hdr + 12, 17);
    uint32_t crc_file = get_be32(hdr + 29);
    if (crc_calc != crc_file) return -6;
    uint32_t w = get_be32(hdr + 16);
    uint32_t h = get_be32(hdr + 20);
    if (w == 0 || h == 0) return -7;
    if (out_w) *out_w = (int32_t)w;
    if (out_h) *out_h = (int32_t)h;
    return 0;
}

/* ============================================================================
 * GPU Structs matching WGSL layouts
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

#define VITRO_TILE_SIZE 64
#define VITRO_MAX_TILES_X 64
#define VITRO_MAX_TILES_Y 36
#define VITRO_MAX_TILES (VITRO_MAX_TILES_X * VITRO_MAX_TILES_Y)

typedef struct VitroState {
    int32_t width, height, headless, backend_id;
    double last_frame_time;
    double last_present_time;
    WGPUInstance instance;
    WGPUAdapter adapter;
    WGPUDevice device;
    WGPUQueue queue;
    WGPUSurface surface;
    WGPUTextureFormat surface_format;
    WGPUSampler lin_sampler;

    WGPUTexture scene_tex, half_tex, qtr_tex, blur_tex, offscreen_tex, ui_snap_tex, font_tex;
    WGPUTextureView scene_view, half_view, qtr_view, blur_view, offscreen_view, ui_snap_view, font_view;
    WGPUTexture wp_tex_a, wp_tex_b;
    WGPUTextureView wp_view_a, wp_view_b;
    float wp_aspect_a, wp_aspect_b;
    int32_t wp_has_a, wp_has_b;
    float wp_fade_t;
    int32_t wp_scene_dirty;

    WGPUBuffer scene_ubo, blur_down1_ubo, blur_down2_ubo, blur_up1_ubo, blur_up2_ubo;
    WGPUBuffer glass_ubo, ui_sbo;

    WGPUShaderModule glass_shader_mod;
    WGPURenderPipeline scene_pipe, kawase_pipe, blit_pipe;
    WGPURenderPipeline glass_inst_pipe, glass_grp_pipe, glass_lens_pipe;
    WGPURenderPipeline ui_rect_pipe, ui_glyph_pipe;

    WGPUBindGroupLayout scene_bgl, kawase_bgl, blit_bgl, glass_bgl, ui_bgl;
    WGPUBindGroup scene_bg, down1_bg, down2_bg, up1_bg, up2_bg, blit_bg, offscreen_blit_bg, ui_snap_blit_bg, glass_bg, lens_bg, ui_bg;

    GlassUniformsGPU glass_cpu;
    UiStorageGPU ui_cpu;
    GlassUniformsGPU prev_glass_cpu;
    UiStorageGPU prev_ui_cpu;
    GlassUniformsGPU dirty_glass_cpu;
    UiStorageGPU dirty_ui_cpu;

    /* Damage tracking: skip redundant GPU passes, scissor-clip partial updates, and skip idle frames */
    uint64_t last_frame_hash;
    uint32_t settled_presents;
    int32_t force_redraw;
    int32_t last_frame_skipped;
    int32_t comp_cache_valid;
    int32_t blur_dirty;
    int32_t prev_any_lens_active;
    int32_t wallpaper_id;
    uint32_t tile_count;
    uint64_t tile_hash[VITRO_MAX_TILES];
    uint64_t prev_tile_hash[VITRO_MAX_TILES];

#ifdef _WIN32
    HWND hwnd;
    HINSTANCE hinst;
#endif
    VitroInput pending_input;
    int32_t active_font_family;
    int clip_enabled;
    float clip_x0, clip_y0, clip_x1, clip_y1;
    char clipboard_buf[512];
} VitroState;

static VitroState G;
static int32_t g_requested_backend = 0;
static int32_t g_render_mode = VITRO_RENDER_MODE_GLASS_FULL;
static int32_t g_render_mode_explicit = 0;
static int32_t g_fps_cap = VITRO_FPS_CAP_60;
static int32_t g_fps_cap_explicit = 0;

static int32_t normalize_render_mode_c(int32_t mode) {
    if (mode < VITRO_RENDER_MODE_SOLID_FAST || mode > VITRO_RENDER_MODE_SAVER) {
        return VITRO_RENDER_MODE_GLASS_FULL;
    }
    return mode;
}

static int32_t normalize_fps_cap_c(int32_t fps_cap) {
    if (fps_cap == VITRO_FPS_CAP_24 || fps_cap == VITRO_FPS_CAP_30 || fps_cap == VITRO_FPS_CAP_60) {
        return fps_cap;
    }
    return VITRO_FPS_CAP_UNLIMITED;
}

static int32_t compute_effective_fps_cap_c(int32_t mode, int32_t fps_cap) {
    int32_t cap = normalize_fps_cap_c(fps_cap);
    if (mode == VITRO_RENDER_MODE_SAVER) {
        if (cap == VITRO_FPS_CAP_UNLIMITED || cap > VITRO_FPS_CAP_30) {
            return VITRO_FPS_CAP_24;
        }
    }
    return cap;
}

void vitro_host_set_backend(int32_t mode) {
    g_requested_backend = mode;
}

void vitro_host_set_render_mode(int32_t mode) {
    int32_t next_mode = normalize_render_mode_c(mode);
    g_render_mode_explicit = 1;
    if (g_render_mode != next_mode) {
        g_render_mode = next_mode;
        G.force_redraw = 1;
        G.settled_presents = 0;
        G.comp_cache_valid = 0;
        G.blur_dirty = 1;
    }
}

int32_t vitro_host_get_render_mode(void) {
    return g_render_mode;
}

void vitro_host_set_fps_cap(int32_t fps_cap) {
    g_fps_cap_explicit = 1;
    g_fps_cap = normalize_fps_cap_c(fps_cap);
}

int32_t vitro_host_get_fps_cap(void) {
    return g_fps_cap;
}

int32_t vitro_host_get_effective_fps_cap(void) {
    return compute_effective_fps_cap_c(g_render_mode, g_fps_cap);
}

static void upload_scene_uniforms(void) {
    if (!G.queue || !G.scene_ubo) return;
    SceneUniformsGPU su;
    su.res_x = (float)G.width;
    su.res_y = (float)G.height;
    su.wallpaper_id = (float)G.wallpaper_id;
    su.fade_t = G.wp_fade_t;
    su.aspect_a = (G.wp_aspect_a > 0.01f) ? G.wp_aspect_a : 1.7777778f;
    su.aspect_b = (G.wp_aspect_b > 0.01f) ? G.wp_aspect_b : 1.7777778f;
    su.has_a = G.wp_has_a ? 1.0f : 0.0f;
    su.has_b = G.wp_has_b ? 1.0f : 0.0f;
    wgpuQueueWriteBuffer(G.queue, G.scene_ubo, 0, &su, sizeof(su));
}

static WGPUTexture create_rgba8_texture(uint32_t w, uint32_t h, const uint8_t* rgba) {
    WGPUTextureDescriptor td = WGPU_TEXTURE_DESCRIPTOR_INIT;
    td.usage = WGPUTextureUsage_TextureBinding | WGPUTextureUsage_CopyDst;
    td.dimension = WGPUTextureDimension_2D;
    td.size = (WGPUExtent3D){ w, h, 1 };
    td.format = WGPUTextureFormat_RGBA8Unorm;
    td.mipLevelCount = 1;
    td.sampleCount = 1;
    WGPUTexture tex = wgpuDeviceCreateTexture(G.device, &td);
    if (!tex) return NULL;
    WGPUTexelCopyTextureInfo dst = WGPU_TEXEL_COPY_TEXTURE_INFO_INIT;
    dst.texture = tex;
    WGPUTexelCopyBufferLayout lay = WGPU_TEXEL_COPY_BUFFER_LAYOUT_INIT;
    lay.bytesPerRow = w * 4u;
    lay.rowsPerImage = h;
    WGPUExtent3D ext = { w, h, 1 };
    wgpuQueueWriteTexture(G.queue, &dst, rgba, (size_t)w * (size_t)h * 4u, &lay, &ext);
    return tex;
}

static void rebuild_scene_bg(void) {
    if (!G.device || !G.scene_bgl || !G.scene_ubo || !G.wp_view_a || !G.wp_view_b || !G.lin_sampler) return;
    if (G.scene_bg) { wgpuBindGroupRelease(G.scene_bg); G.scene_bg = NULL; }
    WGPUBindGroupEntry be[4] = {
        WGPU_BIND_GROUP_ENTRY_INIT, WGPU_BIND_GROUP_ENTRY_INIT,
        WGPU_BIND_GROUP_ENTRY_INIT, WGPU_BIND_GROUP_ENTRY_INIT
    };
    be[0].binding = 0; be[0].buffer = G.scene_ubo; be[0].size = sizeof(SceneUniformsGPU);
    be[1].binding = 1; be[1].textureView = G.wp_view_a;
    be[2].binding = 2; be[2].textureView = G.wp_view_b;
    be[3].binding = 3; be[3].sampler = G.lin_sampler;
    WGPUBindGroupDescriptor bd = WGPU_BIND_GROUP_DESCRIPTOR_INIT;
    bd.layout = G.scene_bgl; bd.entryCount = 4; bd.entries = be;
    G.scene_bg = wgpuDeviceCreateBindGroup(G.device, &bd);
}

void vitro_host_set_wallpaper(int32_t wallpaper_id) {
    int32_t wp = wallpaper_id;
    if (wp < 0) wp = 0;
    if (wp > 4) wp = 4;
    if (G.wallpaper_id != wp) {
        G.wallpaper_id = wp;
        upload_scene_uniforms();
        G.wp_scene_dirty = 1;
        G.comp_cache_valid = 0;
        G.force_redraw = 1;
    }
}

void vitro_host_set_wallpaper_fade(float fade_t) {
    float clamped = fade_t;
    if (clamped < 0.0f) clamped = 0.0f;
    if (clamped > 1.0f) clamped = 1.0f;
    if (fabsf(clamped - G.wp_fade_t) > 0.0005f) {
        G.wp_fade_t = clamped;
        upload_scene_uniforms();
        if (G.wallpaper_id == 4) {
            G.wp_scene_dirty = 1;
            G.comp_cache_valid = 0;
            G.force_redraw = 1;
        }
    }
}

int32_t vitro_host_load_wallpaper_image(const char* path) {
    if (!path || !path[0] || !G.device || !G.queue) return 0;
    int iw = 0, ih = 0, icomp = 0;
    unsigned char* raw = stbi_load(path, &iw, &ih, &icomp, 4);
    if (!raw || iw <= 0 || ih <= 0) {
        if (raw) stbi_image_free(raw);
        return 0;
    }

    /* Cap uploaded texture to <= 2560x1440 with fast bilinear downscale for 4K efficiency */
    uint32_t tw = (uint32_t)iw;
    uint32_t th = (uint32_t)ih;
    uint8_t* scaled = NULL;
    const uint8_t* upload_ptr = (const uint8_t*)raw;
    if (tw > 2560u || th > 1440u) {
        double sx = 2560.0 / (double)tw;
        double sy = 1440.0 / (double)th;
        double sc = (sx < sy) ? sx : sy;
        tw = (uint32_t)((double)tw * sc + 0.5);
        th = (uint32_t)((double)th * sc + 0.5);
        if (tw < 1u) tw = 1u;
        if (th < 1u) th = 1u;
        scaled = (uint8_t*)malloc((size_t)tw * (size_t)th * 4u);
        if (scaled) {
            for (uint32_t y = 0; y < th; y++) {
                float fy = ((float)y + 0.5f) * (float)ih / (float)th - 0.5f;
                int y0 = (int)floorf(fy); if (y0 < 0) y0 = 0;
                int y1 = y0 + 1; if (y1 >= ih) y1 = ih - 1;
                float wy = fy - (float)y0; if (wy < 0.0f) wy = 0.0f; if (wy > 1.0f) wy = 1.0f;
                for (uint32_t x = 0; x < tw; x++) {
                    float fx = ((float)x + 0.5f) * (float)iw / (float)tw - 0.5f;
                    int x0 = (int)floorf(fx); if (x0 < 0) x0 = 0;
                    int x1 = x0 + 1; if (x1 >= iw) x1 = iw - 1;
                    float wx = fx - (float)x0; if (wx < 0.0f) wx = 0.0f; if (wx > 1.0f) wx = 1.0f;
                    const uint8_t* p00 = raw + ((size_t)y0 * (size_t)iw + (size_t)x0) * 4u;
                    const uint8_t* p10 = raw + ((size_t)y0 * (size_t)iw + (size_t)x1) * 4u;
                    const uint8_t* p01 = raw + ((size_t)y1 * (size_t)iw + (size_t)x0) * 4u;
                    const uint8_t* p11 = raw + ((size_t)y1 * (size_t)iw + (size_t)x1) * 4u;
                    uint8_t* dst = scaled + ((size_t)y * (size_t)tw + (size_t)x) * 4u;
                    for (int ch = 0; ch < 3; ch++) {
                        float top = (float)p00[ch] * (1.0f - wx) + (float)p10[ch] * wx;
                        float bot = (float)p01[ch] * (1.0f - wx) + (float)p11[ch] * wx;
                        float val = top * (1.0f - wy) + bot * wy + 0.5f;
                        dst[ch] = (uint8_t)(val < 0.0f ? 0 : (val > 255.0f ? 255 : (int)val));
                    }
                    dst[3] = 255u;
                }
            }
            upload_ptr = scaled;
        } else {
            tw = (uint32_t)iw;
            th = (uint32_t)ih;
        }
    }

    WGPUTexture new_tex = create_rgba8_texture(tw, th, upload_ptr);
    if (scaled) free(scaled);
    stbi_image_free(raw);
    if (!new_tex) return 0;
    WGPUTextureView new_view = wgpuTextureCreateView(new_tex, NULL);
    if (!new_view) { wgpuTextureRelease(new_tex); return 0; }

    /* Promote previous B -> A for smooth crossfade */
    if (G.wp_view_a) wgpuTextureViewRelease(G.wp_view_a);
    if (G.wp_tex_a) wgpuTextureRelease(G.wp_tex_a);
    G.wp_tex_a = G.wp_tex_b;
    G.wp_view_a = G.wp_view_b;
    G.wp_aspect_a = G.wp_aspect_b;
    G.wp_has_a = G.wp_has_b;

    G.wp_tex_b = new_tex;
    G.wp_view_b = new_view;
    G.wp_aspect_b = (float)tw / (float)(th > 0u ? th : 1u);
    G.wp_has_b = 1;
    G.wp_fade_t = 0.0f;

    rebuild_scene_bg();
    upload_scene_uniforms();
    G.wp_scene_dirty = 1;
    G.comp_cache_valid = 0;
    G.force_redraw = 1;
    return 1;
}

static void on_uncaptured_error(WGPUDevice const* dev, WGPUErrorType type, WGPUStringView msg, void* u1, void* u2) {
    (void)dev; (void)u1; (void)u2;
    fprintf(stderr, "[vitro][wgpu error %d] %.*s\n", (int)type, (int)msg.length, msg.data ? msg.data : "");
}

#ifdef _WIN32
static LRESULT CALLBACK vitro_wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_CLOSE:
        case WM_DESTROY:
            G.pending_input.should_close = 1;
            PostQuitMessage(0);
            return 0;
        case WM_SIZE: {
            int nw = LOWORD(lp), nh = HIWORD(lp);
            if (nw > 64 && nh > 64 && (nw != G.width || nh != G.height)) {
                G.width = nw; G.height = nh;
                G.pending_input.window_width = nw;
                G.pending_input.window_height = nh;
                G.pending_input.resized = 1;
                G.force_redraw = 1;
            }
            return 0;
        }
        case WM_PAINT:
            ValidateRect(hwnd, NULL);
            G.force_redraw = 1;
            return 0;
        case WM_SETFOCUS:
            G.force_redraw = 1;
            return 0;
        case WM_MOUSEMOVE:
            G.pending_input.mouse_x = (float)GET_X_LPARAM(lp);
            G.pending_input.mouse_y = (float)GET_Y_LPARAM(lp);
            return 0;
        case WM_LBUTTONDOWN:
            SetCapture(hwnd);
            G.pending_input.mouse_x = (float)GET_X_LPARAM(lp);
            G.pending_input.mouse_y = (float)GET_Y_LPARAM(lp);
            G.pending_input.mouse_down = 1;
            G.pending_input.mouse_just_pressed = 1;
            return 0;
        case WM_LBUTTONUP:
            ReleaseCapture();
            G.pending_input.mouse_x = (float)GET_X_LPARAM(lp);
            G.pending_input.mouse_y = (float)GET_Y_LPARAM(lp);
            G.pending_input.mouse_down = 0;
            G.pending_input.mouse_just_released = 1;
            return 0;
        case WM_CAPTURECHANGED:
            if ((HWND)lp != hwnd && G.pending_input.mouse_down) {
                G.pending_input.mouse_down = 0;
                G.pending_input.mouse_just_released = 1;
            }
            return 0;
        case WM_KILLFOCUS:
            if (G.pending_input.mouse_down) {
                G.pending_input.mouse_down = 0;
                G.pending_input.mouse_just_released = 1;
            }
            G.pending_input.key_activate_held = 0;
            G.pending_input.key_shift = 0;
            G.pending_input.key_ctrl = 0;
            return 0;
        case WM_CHAR: {
            uint32_t cp = (uint32_t)wp;
            if (cp >= 32u && cp != 127u) {
                int c = G.pending_input.char_count;
                if (c == 0) G.pending_input.char_0 = (int32_t)cp;
                else if (c == 1) G.pending_input.char_1 = (int32_t)cp;
                else if (c == 2) G.pending_input.char_2 = (int32_t)cp;
                else if (c == 3) G.pending_input.char_3 = (int32_t)cp;
                if (c < 4) G.pending_input.char_count = c + 1;
            }
            return 0;
        }
        case WM_KEYDOWN: {
            int is_repeat = ((lp & (1 << 30)) != 0);
            int shift_dn = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
            int ctrl_dn = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
            G.pending_input.key_shift = shift_dn ? 1 : 0;
            G.pending_input.key_ctrl = ctrl_dn ? 1 : 0;
            if (!is_repeat) {
                if (wp == 'R' && !ctrl_dn) G.pending_input.key_toggle_variant = 1;
                if (wp == '0' && !ctrl_dn) G.pending_input.key_reset = 1;
                if (wp == 'S' && !ctrl_dn) G.pending_input.key_screenshot = 1;
                if (wp == 'S' && ctrl_dn)  G.pending_input.key_save = 1;
                if (wp == 'D' && ctrl_dn)  G.pending_input.key_duplicate = 1;
                if (wp == VK_F6 || (wp == 'M' && ctrl_dn)) G.pending_input.key_cycle_render_mode = 1;
                if (wp == VK_F7 || (wp == 'F' && ctrl_dn)) G.pending_input.key_cycle_fps_cap = 1;
                if (wp == 'L' && !ctrl_dn) G.pending_input.key_toggle_loading = 1;
                if (wp == 'A' && ctrl_dn)  G.pending_input.key_select_all = 1;
                if (wp == 'C' && ctrl_dn)  G.pending_input.key_copy = 1;
                if (wp == 'V' && ctrl_dn)  G.pending_input.key_paste = 1;
                if (wp == 'X' && ctrl_dn)  G.pending_input.key_cut = 1;
                if (wp == 'Z' && ctrl_dn && !shift_dn) G.pending_input.key_undo = 1;
                if ((wp == 'Y' && ctrl_dn) || (wp == 'Z' && ctrl_dn && shift_dn)) G.pending_input.key_redo = 1;
                if (wp == VK_TAB) G.pending_input.key_tab = 1;
                if (wp == VK_SPACE || wp == VK_RETURN) {
                    G.pending_input.key_activate = 1;
                    G.pending_input.key_activate_held = 1;
                }
                if (wp == VK_RETURN) G.pending_input.key_enter = 1;
                if (wp == VK_ESCAPE) G.pending_input.key_escape = 1;
            }
            if (wp == VK_LEFT) G.pending_input.key_left = 1;
            if (wp == VK_RIGHT) G.pending_input.key_right = 1;
            if (wp == VK_UP) G.pending_input.key_up = 1;
            if (wp == VK_DOWN) G.pending_input.key_down = 1;
            if (wp == VK_BACK) G.pending_input.key_backspace = 1;
            if (wp == VK_DELETE) G.pending_input.key_delete = 1;
            if (wp == VK_HOME) G.pending_input.key_home = 1;
            if (wp == VK_END) G.pending_input.key_end = 1;
            return 0;
        }
        case WM_KEYUP:
            if (wp == VK_SPACE || wp == VK_RETURN) {
                G.pending_input.key_activate_held = 0;
            }
            if (wp == VK_SHIFT) G.pending_input.key_shift = 0;
            if (wp == VK_CONTROL) G.pending_input.key_ctrl = 0;
            return 0;
        default:
            return DefWindowProcA(hwnd, msg, wp, lp);
    }
}

static int init_win32_window(int32_t w, int32_t h) {
    G.hinst = GetModuleHandleA(NULL);
    WNDCLASSA wc = {0};
    wc.lpfnWndProc = vitro_wnd_proc;
    wc.hInstance = G.hinst;
    wc.lpszClassName = "VitroGlassWindowClass";
    wc.hCursor = LoadCursorA(NULL, IDC_ARROW);
    RegisterClassA(&wc);

    RECT rc = {0, 0, w, h};
    AdjustWindowRect(&rc, WS_OVERLAPPEDWINDOW, FALSE);
    G.hwnd = CreateWindowExA(0, wc.lpszClassName,
        "Tesla / Vitro v0.9.1 - Liquid Glass Sandbox Studio",
        WS_OVERLAPPEDWINDOW | WS_VISIBLE,
        CW_USEDEFAULT, CW_USEDEFAULT, rc.right - rc.left, rc.bottom - rc.top,
        NULL, NULL, G.hinst, NULL);
    if (G.hwnd) {
        RECT cr = {0};
        if (GetClientRect(G.hwnd, &cr)) {
            int cw = cr.right - cr.left;
            int ch = cr.bottom - cr.top;
            if (cw > 64 && ch > 64) {
                G.width = cw;
                G.height = ch;
                G.pending_input.window_width = cw;
                G.pending_input.window_height = ch;
            }
        }
    }
    return G.hwnd ? 0 : -1;
}
#endif

static WGPUStringView sv(const char* s) {
    WGPUStringView v;
    v.data = s;
    v.length = s ? strlen(s) : 0;
    return v;
}

typedef struct AdapterReq { WGPUAdapter adapter; int done; } AdapterReq;
static void on_adapter(WGPURequestAdapterStatus st, WGPUAdapter ad, WGPUStringView msg, void* u1, void* u2) {
    (void)msg; (void)u2;
    AdapterReq* r = (AdapterReq*)u1;
    if (st == WGPURequestAdapterStatus_Success) r->adapter = ad;
    r->done = 1;
}

typedef struct DeviceReq { WGPUDevice device; int done; } DeviceReq;
static void on_device(WGPURequestDeviceStatus st, WGPUDevice dv, WGPUStringView msg, void* u1, void* u2) {
    (void)msg; (void)u2;
    DeviceReq* r = (DeviceReq*)u1;
    if (st == WGPURequestDeviceStatus_Success) r->device = dv;
    r->done = 1;
}

typedef struct MapReq { int done; WGPUMapAsyncStatus status; } MapReq;
static void on_buffer_mapped(WGPUMapAsyncStatus st, WGPUStringView msg, void* u1, void* u2) {
    (void)msg; (void)u2;
    MapReq* r = (MapReq*)u1;
    r->status = st;
    r->done = 1;
}

static WGPUShaderModule make_shader(const char* wgsl) {
    WGPUShaderSourceWGSL src = WGPU_SHADER_SOURCE_WGSL_INIT;
    src.code = sv(wgsl);
    WGPUShaderModuleDescriptor desc = WGPU_SHADER_MODULE_DESCRIPTOR_INIT;
    desc.nextInChain = &src.chain;
    return wgpuDeviceCreateShaderModule(G.device, &desc);
}

static WGPUTexture make_rt_tex(uint32_t w, uint32_t h, WGPUTextureFormat fmt, WGPUTextureUsage extra) {
    WGPUTextureDescriptor td = WGPU_TEXTURE_DESCRIPTOR_INIT;
    td.size.width = w > 0 ? w : 1;
    td.size.height = h > 0 ? h : 1;
    td.size.depthOrArrayLayers = 1;
    td.mipLevelCount = 1;
    td.sampleCount = 1;
    td.dimension = WGPUTextureDimension_2D;
    td.format = fmt;
    td.usage = WGPUTextureUsage_RenderAttachment | WGPUTextureUsage_TextureBinding | extra;
    return wgpuDeviceCreateTexture(G.device, &td);
}

static WGPUBuffer make_buf(size_t size, WGPUBufferUsage usage) {
    WGPUBufferDescriptor bd = WGPU_BUFFER_DESCRIPTOR_INIT;
    bd.size = (uint64_t)((size + 15) & ~((size_t)15));
    bd.usage = usage;
    return wgpuDeviceCreateBuffer(G.device, &bd);
}

static void release_render_targets(void) {
    if (G.scene_view) { wgpuTextureViewRelease(G.scene_view); G.scene_view = NULL; }
    if (G.half_view) { wgpuTextureViewRelease(G.half_view); G.half_view = NULL; }
    if (G.qtr_view) { wgpuTextureViewRelease(G.qtr_view); G.qtr_view = NULL; }
    if (G.blur_view) { wgpuTextureViewRelease(G.blur_view); G.blur_view = NULL; }
    if (G.offscreen_view) { wgpuTextureViewRelease(G.offscreen_view); G.offscreen_view = NULL; }
    if (G.ui_snap_view) { wgpuTextureViewRelease(G.ui_snap_view); G.ui_snap_view = NULL; }
    if (G.scene_tex) { wgpuTextureRelease(G.scene_tex); G.scene_tex = NULL; }
    if (G.half_tex) { wgpuTextureRelease(G.half_tex); G.half_tex = NULL; }
    if (G.qtr_tex) { wgpuTextureRelease(G.qtr_tex); G.qtr_tex = NULL; }
    if (G.blur_tex) { wgpuTextureRelease(G.blur_tex); G.blur_tex = NULL; }
    if (G.offscreen_tex) { wgpuTextureRelease(G.offscreen_tex); G.offscreen_tex = NULL; }
    if (G.ui_snap_tex) { wgpuTextureRelease(G.ui_snap_tex); G.ui_snap_tex = NULL; }
    if (G.down1_bg) { wgpuBindGroupRelease(G.down1_bg); G.down1_bg = NULL; }
    if (G.down2_bg) { wgpuBindGroupRelease(G.down2_bg); G.down2_bg = NULL; }
    if (G.up1_bg) { wgpuBindGroupRelease(G.up1_bg); G.up1_bg = NULL; }
    if (G.up2_bg) { wgpuBindGroupRelease(G.up2_bg); G.up2_bg = NULL; }
    if (G.blit_bg) { wgpuBindGroupRelease(G.blit_bg); G.blit_bg = NULL; }
    if (G.offscreen_blit_bg) { wgpuBindGroupRelease(G.offscreen_blit_bg); G.offscreen_blit_bg = NULL; }
    G.comp_cache_valid = 0;
    G.blur_dirty = 1;
    if (G.ui_snap_blit_bg) { wgpuBindGroupRelease(G.ui_snap_blit_bg); G.ui_snap_blit_bg = NULL; }
    if (G.glass_bg) { wgpuBindGroupRelease(G.glass_bg); G.glass_bg = NULL; }
    if (G.lens_bg) { wgpuBindGroupRelease(G.lens_bg); G.lens_bg = NULL; }
}

static WGPUBindGroup make_kawase_bg(WGPUBuffer ubo, WGPUTextureView tv) {
    WGPUBindGroupEntry e[3] = { WGPU_BIND_GROUP_ENTRY_INIT, WGPU_BIND_GROUP_ENTRY_INIT, WGPU_BIND_GROUP_ENTRY_INIT };
    e[0].binding = 0; e[0].buffer = ubo; e[0].size = sizeof(BlurUniformsGPU);
    e[1].binding = 1; e[1].textureView = tv;
    e[2].binding = 2; e[2].sampler = G.lin_sampler;
    WGPUBindGroupDescriptor d = WGPU_BIND_GROUP_DESCRIPTOR_INIT;
    d.layout = G.kawase_bgl; d.entryCount = 3; d.entries = e;
    return wgpuDeviceCreateBindGroup(G.device, &d);
}

static void configure_surface(void) {
#ifdef _WIN32
    if (!G.headless && G.surface) {
        WGPUSurfaceConfiguration sc = WGPU_SURFACE_CONFIGURATION_INIT;
        sc.device = G.device;
        sc.format = G.surface_format;
        sc.usage = WGPUTextureUsage_RenderAttachment;
        sc.width = (uint32_t)G.width;
        sc.height = (uint32_t)G.height;
        sc.presentMode = WGPUPresentMode_Fifo;
        sc.alphaMode = WGPUCompositeAlphaMode_Auto;
        wgpuSurfaceConfigure(G.surface, &sc);
    }
#endif
}

static void create_render_targets(void) {
    release_render_targets();
    uint32_t w = (uint32_t)G.width, h = (uint32_t)G.height;

    /* Lazy startup: allocate only the core scene render target eagerly.
     * Offscreen compositor, Kawase blur targets, and Glass/Lens bind groups
     * are created on first demand (zero cost in Solid Fast / Saver mode). */
    G.scene_tex  = make_rt_tex(w, h, G.surface_format, WGPUTextureUsage_CopySrc);
    G.scene_view = G.scene_tex ? wgpuTextureCreateView(G.scene_tex, NULL) : NULL;

    upload_scene_uniforms();

    if (G.scene_view && G.blit_bgl) {
        WGPUBindGroupEntry be[2] = { WGPU_BIND_GROUP_ENTRY_INIT, WGPU_BIND_GROUP_ENTRY_INIT };
        be[0].binding = 0; be[0].textureView = G.scene_view;
        be[1].binding = 1; be[1].sampler = G.lin_sampler;
        WGPUBindGroupDescriptor bd = WGPU_BIND_GROUP_DESCRIPTOR_INIT;
        bd.layout = G.blit_bgl; bd.entryCount = 2; bd.entries = be;
        G.blit_bg = wgpuDeviceCreateBindGroup(G.device, &bd);
    }

    configure_surface();
}

static WGPURenderPipeline make_pipeline(
    WGPUShaderModule mod, const char* vs_ep, const char* fs_ep,
    WGPUBindGroupLayout bgl, WGPUTextureFormat fmt, int alpha_blend
) {
    WGPUPipelineLayoutDescriptor pld = WGPU_PIPELINE_LAYOUT_DESCRIPTOR_INIT;
    pld.bindGroupLayoutCount = 1; pld.bindGroupLayouts = &bgl;
    WGPUPipelineLayout pl = wgpuDeviceCreatePipelineLayout(G.device, &pld);

    WGPUBlendState bs = WGPU_BLEND_STATE_INIT;
    bs.color.operation = WGPUBlendOperation_Add;
    bs.color.srcFactor = WGPUBlendFactor_SrcAlpha;
    bs.color.dstFactor = WGPUBlendFactor_OneMinusSrcAlpha;
    bs.alpha.operation = WGPUBlendOperation_Add;
    bs.alpha.srcFactor = WGPUBlendFactor_One;
    bs.alpha.dstFactor = WGPUBlendFactor_OneMinusSrcAlpha;

    WGPUColorTargetState ct = WGPU_COLOR_TARGET_STATE_INIT;
    ct.format = fmt;
    ct.writeMask = WGPUColorWriteMask_All;
    if (alpha_blend) ct.blend = &bs;

    WGPUFragmentState fs = WGPU_FRAGMENT_STATE_INIT;
    fs.module = mod; fs.entryPoint = sv(fs_ep);
    fs.targetCount = 1; fs.targets = &ct;

    WGPURenderPipelineDescriptor rpd = WGPU_RENDER_PIPELINE_DESCRIPTOR_INIT;
    rpd.layout = pl;
    rpd.vertex.module = mod; rpd.vertex.entryPoint = sv(vs_ep);
    rpd.primitive.topology = WGPUPrimitiveTopology_TriangleList;
    rpd.multisample.count = 1; rpd.multisample.mask = 0xFFFFFFFFu;
    rpd.fragment = &fs;

    WGPURenderPipeline pipe = wgpuDeviceCreateRenderPipeline(G.device, &rpd);
    wgpuPipelineLayoutRelease(pl);
    return pipe;
}

/* ============================================================================
 * Lazy GPU Resource Initialization (Neon brief 98)
 * Defers offscreen compositor, Kawase blur, and Glass shader/pipeline/target
 * creation until first actual use so Solid Fast / Saver startup pays zero
 * D3D12/Vulkan shader compilation or VRAM allocation cost for unused features.
 * ============================================================================ */
static int ensure_offscreen_target(void) {
    if (G.offscreen_tex && G.offscreen_view && G.offscreen_blit_bg) return 1;
    if (!G.device || !G.blit_bgl || !G.lin_sampler) return 0;
    if (G.offscreen_blit_bg) { wgpuBindGroupRelease(G.offscreen_blit_bg); G.offscreen_blit_bg = NULL; }
    if (G.offscreen_view)    { wgpuTextureViewRelease(G.offscreen_view);  G.offscreen_view = NULL; }
    if (G.offscreen_tex)     { wgpuTextureRelease(G.offscreen_tex);       G.offscreen_tex = NULL; }

    uint32_t w = (uint32_t)G.width, h = (uint32_t)G.height;
    G.offscreen_tex = make_rt_tex(w, h, G.surface_format, WGPUTextureUsage_CopySrc | WGPUTextureUsage_CopyDst);
    if (!G.offscreen_tex) return 0;
    G.offscreen_view = wgpuTextureCreateView(G.offscreen_tex, NULL);
    if (!G.offscreen_view) return 0;

    WGPUBindGroupEntry be[2] = { WGPU_BIND_GROUP_ENTRY_INIT, WGPU_BIND_GROUP_ENTRY_INIT };
    be[0].binding = 0; be[0].textureView = G.offscreen_view;
    be[1].binding = 1; be[1].sampler = G.lin_sampler;
    WGPUBindGroupDescriptor bd = WGPU_BIND_GROUP_DESCRIPTOR_INIT;
    bd.layout = G.blit_bgl; bd.entryCount = 2; bd.entries = be;
    G.offscreen_blit_bg = wgpuDeviceCreateBindGroup(G.device, &bd);
    return (G.offscreen_blit_bg != NULL) ? 1 : 0;
}

static int ensure_kawase_resources(void) {
    if (!G.device || !G.queue || !G.scene_view || !G.lin_sampler) return 0;

    if (!G.blur_down1_ubo) G.blur_down1_ubo = make_buf(sizeof(BlurUniformsGPU), WGPUBufferUsage_Uniform | WGPUBufferUsage_CopyDst);
    if (!G.blur_down2_ubo) G.blur_down2_ubo = make_buf(sizeof(BlurUniformsGPU), WGPUBufferUsage_Uniform | WGPUBufferUsage_CopyDst);
    if (!G.blur_up1_ubo)   G.blur_up1_ubo   = make_buf(sizeof(BlurUniformsGPU), WGPUBufferUsage_Uniform | WGPUBufferUsage_CopyDst);
    if (!G.blur_up2_ubo)   G.blur_up2_ubo   = make_buf(sizeof(BlurUniformsGPU), WGPUBufferUsage_Uniform | WGPUBufferUsage_CopyDst);
    if (!G.blur_down1_ubo || !G.blur_down2_ubo || !G.blur_up1_ubo || !G.blur_up2_ubo) return 0;

    if (!G.kawase_bgl) {
        WGPUBindGroupLayoutEntry e[3] = {
            WGPU_BIND_GROUP_LAYOUT_ENTRY_INIT, WGPU_BIND_GROUP_LAYOUT_ENTRY_INIT, WGPU_BIND_GROUP_LAYOUT_ENTRY_INIT
        };
        e[0].binding = 0; e[0].visibility = WGPUShaderStage_Fragment; e[0].buffer.type = WGPUBufferBindingType_Uniform;
        e[1].binding = 1; e[1].visibility = WGPUShaderStage_Fragment; e[1].texture.sampleType = WGPUTextureSampleType_Float; e[1].texture.viewDimension = WGPUTextureViewDimension_2D;
        e[2].binding = 2; e[2].visibility = WGPUShaderStage_Fragment; e[2].sampler.type = WGPUSamplerBindingType_Filtering;
        WGPUBindGroupLayoutDescriptor d = WGPU_BIND_GROUP_LAYOUT_DESCRIPTOR_INIT;
        d.entryCount = 3; d.entries = e;
        G.kawase_bgl = wgpuDeviceCreateBindGroupLayout(G.device, &d);
        if (!G.kawase_bgl) return 0;
    }

    if (!G.kawase_pipe) {
        WGPUShaderModule m_kawase = make_shader(WGSL_KAWASE);
        if (!m_kawase) return 0;
        G.kawase_pipe = make_pipeline(m_kawase, "vs_main", "fs_main", G.kawase_bgl, WGPUTextureFormat_RGBA8Unorm, 0);
        wgpuShaderModuleRelease(m_kawase);
        if (!G.kawase_pipe) return 0;
    }

    if (!G.half_tex || !G.qtr_tex || !G.blur_tex ||
        !G.half_view || !G.qtr_view || !G.blur_view ||
        !G.down1_bg || !G.down2_bg || !G.up1_bg || !G.up2_bg) {
        if (G.down1_bg)  { wgpuBindGroupRelease(G.down1_bg);    G.down1_bg = NULL; }
        if (G.down2_bg)  { wgpuBindGroupRelease(G.down2_bg);    G.down2_bg = NULL; }
        if (G.up1_bg)    { wgpuBindGroupRelease(G.up1_bg);      G.up1_bg = NULL; }
        if (G.up2_bg)    { wgpuBindGroupRelease(G.up2_bg);      G.up2_bg = NULL; }
        if (G.half_view) { wgpuTextureViewRelease(G.half_view); G.half_view = NULL; }
        if (G.qtr_view)  { wgpuTextureViewRelease(G.qtr_view);  G.qtr_view = NULL; }
        if (G.blur_view) { wgpuTextureViewRelease(G.blur_view); G.blur_view = NULL; }
        if (G.half_tex)  { wgpuTextureRelease(G.half_tex);      G.half_tex = NULL; }
        if (G.qtr_tex)   { wgpuTextureRelease(G.qtr_tex);       G.qtr_tex = NULL; }
        if (G.blur_tex)  { wgpuTextureRelease(G.blur_tex);      G.blur_tex = NULL; }

        uint32_t w = (uint32_t)G.width, h = (uint32_t)G.height;
        uint32_t hw = (w / 2 > 1) ? w / 2 : 1, hh = (h / 2 > 1) ? h / 2 : 1;
        uint32_t qw = (w / 4 > 1) ? w / 4 : 1, qh = (h / 4 > 1) ? h / 4 : 1;

        G.half_tex = make_rt_tex(hw, hh, WGPUTextureFormat_RGBA8Unorm, 0);
        G.qtr_tex  = make_rt_tex(qw, qh, WGPUTextureFormat_RGBA8Unorm, 0);
        G.blur_tex = make_rt_tex(hw, hh, WGPUTextureFormat_RGBA8Unorm, 0);
        if (!G.half_tex || !G.qtr_tex || !G.blur_tex) return 0;

        G.half_view = wgpuTextureCreateView(G.half_tex, NULL);
        G.qtr_view  = wgpuTextureCreateView(G.qtr_tex, NULL);
        G.blur_view = wgpuTextureCreateView(G.blur_tex, NULL);
        if (!G.half_view || !G.qtr_view || !G.blur_view) return 0;

        BlurUniformsGPU bd1 = { 1.0f / (float)w,  1.0f / (float)h,  1.5f, 0 };
        BlurUniformsGPU bd2 = { 1.0f / (float)hw, 1.0f / (float)hh, 2.0f, 0 };
        BlurUniformsGPU bu1 = { 1.0f / (float)qw, 1.0f / (float)qh, 1.8f, 1 };
        BlurUniformsGPU bu2 = { 1.0f / (float)hw, 1.0f / (float)hh, 1.6f, 1 };
        wgpuQueueWriteBuffer(G.queue, G.blur_down1_ubo, 0, &bd1, sizeof(bd1));
        wgpuQueueWriteBuffer(G.queue, G.blur_down2_ubo, 0, &bd2, sizeof(bd2));
        wgpuQueueWriteBuffer(G.queue, G.blur_up1_ubo,   0, &bu1, sizeof(bu1));
        wgpuQueueWriteBuffer(G.queue, G.blur_up2_ubo,   0, &bu2, sizeof(bu2));

        G.down1_bg = make_kawase_bg(G.blur_down1_ubo, G.scene_view);
        G.down2_bg = make_kawase_bg(G.blur_down2_ubo, G.half_view);
        G.up1_bg   = make_kawase_bg(G.blur_up1_ubo,   G.qtr_view);
        G.up2_bg   = make_kawase_bg(G.blur_up2_ubo,   G.half_view);
        if (!G.down1_bg || !G.down2_bg || !G.up1_bg || !G.up2_bg) return 0;
    }

    return 1;
}

static int ensure_glass_base(void) {
    if (!G.device) return 0;
    if (!G.glass_ubo) {
        G.glass_ubo = make_buf(sizeof(GlassUniformsGPU), WGPUBufferUsage_Uniform | WGPUBufferUsage_CopyDst);
        if (!G.glass_ubo) return 0;
    }
    if (!G.glass_bgl) {
        WGPUBindGroupLayoutEntry e[4] = {
            WGPU_BIND_GROUP_LAYOUT_ENTRY_INIT, WGPU_BIND_GROUP_LAYOUT_ENTRY_INIT,
            WGPU_BIND_GROUP_LAYOUT_ENTRY_INIT, WGPU_BIND_GROUP_LAYOUT_ENTRY_INIT
        };
        e[0].binding = 0; e[0].visibility = WGPUShaderStage_Vertex | WGPUShaderStage_Fragment; e[0].buffer.type = WGPUBufferBindingType_Uniform;
        e[1].binding = 1; e[1].visibility = WGPUShaderStage_Fragment; e[1].texture.sampleType = WGPUTextureSampleType_Float; e[1].texture.viewDimension = WGPUTextureViewDimension_2D;
        e[2].binding = 2; e[2].visibility = WGPUShaderStage_Fragment; e[2].texture.sampleType = WGPUTextureSampleType_Float; e[2].texture.viewDimension = WGPUTextureViewDimension_2D;
        e[3].binding = 3; e[3].visibility = WGPUShaderStage_Fragment; e[3].sampler.type = WGPUSamplerBindingType_Filtering;
        WGPUBindGroupLayoutDescriptor d = WGPU_BIND_GROUP_LAYOUT_DESCRIPTOR_INIT;
        d.entryCount = 4; d.entries = e;
        G.glass_bgl = wgpuDeviceCreateBindGroupLayout(G.device, &d);
        if (!G.glass_bgl) return 0;
    }
    return 1;
}

static int ensure_glass_shader_mod(void) {
    if (G.glass_shader_mod) return 1;
    if (!G.device) return 0;
    G.glass_shader_mod = make_shader(WGSL_GLASS_INSTANCED);
    return (G.glass_shader_mod != NULL) ? 1 : 0;
}

static int ensure_glass_inst_pipe(void) {
    if (G.glass_inst_pipe) return 1;
    if (!ensure_glass_base() || !ensure_glass_shader_mod()) return 0;
    G.glass_inst_pipe = make_pipeline(G.glass_shader_mod, "vs_instanced", "fs_instanced", G.glass_bgl, G.surface_format, 1);
    return (G.glass_inst_pipe != NULL) ? 1 : 0;
}

static int ensure_glass_grp_pipe(void) {
    if (G.glass_grp_pipe) return 1;
    if (!ensure_glass_base() || !ensure_glass_shader_mod()) return 0;
    G.glass_grp_pipe = make_pipeline(G.glass_shader_mod, "vs_group", "fs_group", G.glass_bgl, G.surface_format, 1);
    return (G.glass_grp_pipe != NULL) ? 1 : 0;
}

static int ensure_glass_lens_pipe(void) {
    if (G.glass_lens_pipe) return 1;
    if (!ensure_glass_base() || !ensure_glass_shader_mod()) return 0;
    G.glass_lens_pipe = make_pipeline(G.glass_shader_mod, "vs_lens", "fs_lens", G.glass_bgl, G.surface_format, 1);
    return (G.glass_lens_pipe != NULL) ? 1 : 0;
}

static int ensure_glass_bg(void) {
    if (G.glass_bg) return 1;
    if (!ensure_glass_base() || !ensure_kawase_resources() || !G.scene_view || !G.blur_view || !G.lin_sampler) return 0;
    WGPUBindGroupEntry ge[4] = {
        WGPU_BIND_GROUP_ENTRY_INIT, WGPU_BIND_GROUP_ENTRY_INIT,
        WGPU_BIND_GROUP_ENTRY_INIT, WGPU_BIND_GROUP_ENTRY_INIT
    };
    ge[0].binding = 0; ge[0].buffer = G.glass_ubo; ge[0].size = sizeof(GlassUniformsGPU);
    ge[1].binding = 1; ge[1].textureView = G.scene_view;
    ge[2].binding = 2; ge[2].textureView = G.blur_view;
    ge[3].binding = 3; ge[3].sampler = G.lin_sampler;
    WGPUBindGroupDescriptor gd = WGPU_BIND_GROUP_DESCRIPTOR_INIT;
    gd.layout = G.glass_bgl; gd.entryCount = 4; gd.entries = ge;
    G.glass_bg = wgpuDeviceCreateBindGroup(G.device, &gd);
    return (G.glass_bg != NULL) ? 1 : 0;
}

static int try_init_wgpu_backend(int use_dx12) {
    WGPUInstanceExtras iextras;
    memset(&iextras, 0, sizeof(iextras));
    iextras.chain.sType = (WGPUSType)WGPUSType_InstanceExtras;
    iextras.backends = use_dx12 ? WGPUInstanceBackend_DX12 : WGPUInstanceBackend_Vulkan;
    WGPUInstanceDescriptor idesc = WGPU_INSTANCE_DESCRIPTOR_INIT;
    idesc.nextInChain = &iextras.chain;
    G.instance = wgpuCreateInstance(&idesc);
    if (!G.instance) return -2;

#ifdef _WIN32
    if (!G.headless && G.hwnd) {
        WGPUSurfaceSourceWindowsHWND src = WGPU_SURFACE_SOURCE_WINDOWS_HWND_INIT;
        src.hinstance = G.hinst;
        src.hwnd = G.hwnd;
        WGPUSurfaceDescriptor sdesc = WGPU_SURFACE_DESCRIPTOR_INIT;
        sdesc.nextInChain = &src.chain;
        G.surface = wgpuInstanceCreateSurface(G.instance, &sdesc);
    }
#endif

    WGPURequestAdapterOptions aopt = WGPU_REQUEST_ADAPTER_OPTIONS_INIT;
    aopt.compatibleSurface = G.surface;
    aopt.powerPreference = (g_render_mode == VITRO_RENDER_MODE_SAVER)
        ? WGPUPowerPreference_LowPower
        : WGPUPowerPreference_HighPerformance;
    aopt.backendType = use_dx12 ? WGPUBackendType_D3D12 : WGPUBackendType_Vulkan;

    AdapterReq areq = {0};
    WGPURequestAdapterCallbackInfo acb = WGPU_REQUEST_ADAPTER_CALLBACK_INFO_INIT;
    acb.mode = WGPUCallbackMode_AllowSpontaneous;
    acb.callback = on_adapter;
    acb.userdata1 = &areq;
    wgpuInstanceRequestAdapter(G.instance, &aopt, acb);
    if (!areq.adapter) {
        if (G.surface)  { wgpuSurfaceRelease(G.surface);   G.surface = NULL; }
        if (G.instance) { wgpuInstanceRelease(G.instance); G.instance = NULL; }
        return -3;
    }
    G.adapter = areq.adapter;
    return 0;
}

int32_t vitro_host_init(int32_t width, int32_t height, int32_t headless) {
    double t_init0 = now_sec();
    memset(&G, 0, sizeof(G));
#ifdef _WIN32
    SetProcessDPIAware();
#endif
    G.width = width > 64 ? width : 1280;
    G.height = height > 64 ? height : 720;
    G.headless = headless;
    G.pending_input.window_width = G.width;
    G.pending_input.window_height = G.height;

#ifdef _WIN32
    if (!G.headless) {
        if (init_win32_window(G.width, G.height) != 0) return -1;
    }
#else
    G.headless = 1;
#endif
    double t_win = now_sec();

    if (!g_render_mode_explicit) {
        const char* env_rm = getenv("VITRO_RENDER_MODE");
        if (env_rm && env_rm[0]) {
            if (strcmp(env_rm, "solid-fast") == 0 || strcmp(env_rm, "solid_fast") == 0 || strcmp(env_rm, "solid") == 0 || strcmp(env_rm, "0") == 0) {
                g_render_mode = VITRO_RENDER_MODE_SOLID_FAST;
            } else if (strcmp(env_rm, "glass-full") == 0 || strcmp(env_rm, "glass_full") == 0 || strcmp(env_rm, "glass") == 0 || strcmp(env_rm, "1") == 0) {
                g_render_mode = VITRO_RENDER_MODE_GLASS_FULL;
            } else if (strcmp(env_rm, "glass-light") == 0 || strcmp(env_rm, "glass_light") == 0 || strcmp(env_rm, "light") == 0 || strcmp(env_rm, "2") == 0) {
                g_render_mode = VITRO_RENDER_MODE_GLASS_LIGHT;
            } else if (strcmp(env_rm, "saver") == 0 || strcmp(env_rm, "power-saver") == 0 || strcmp(env_rm, "battery") == 0 || strcmp(env_rm, "3") == 0) {
                g_render_mode = VITRO_RENDER_MODE_SAVER;
            }
        }
    }
    if (!g_fps_cap_explicit) {
        const char* env_fps = getenv("VITRO_FPS_CAP");
        if (env_fps && env_fps[0]) {
            if (strcmp(env_fps, "24") == 0) g_fps_cap = VITRO_FPS_CAP_24;
            else if (strcmp(env_fps, "30") == 0) g_fps_cap = VITRO_FPS_CAP_30;
            else if (strcmp(env_fps, "60") == 0) g_fps_cap = VITRO_FPS_CAP_60;
            else if (strcmp(env_fps, "unlimited") == 0 || strcmp(env_fps, "0") == 0 || strcmp(env_fps, "off") == 0) g_fps_cap = VITRO_FPS_CAP_UNLIMITED;
        }
    }

    int32_t req_mode = g_requested_backend;
    if (req_mode == VITRO_BACKEND_AUTO) {
        const char* env_b = getenv("VITRO_BACKEND");
        if (env_b && env_b[0]) {
            if (strcmp(env_b, "d3d12") == 0 || strcmp(env_b, "dx12") == 0 ||
                strcmp(env_b, "directx") == 0 || strcmp(env_b, "directx12") == 0 ||
                strcmp(env_b, "D3D12") == 0 || strcmp(env_b, "DX12") == 0 ||
                strcmp(env_b, "DIRECTX") == 0 || strcmp(env_b, "DIRECTX12") == 0) {
                req_mode = VITRO_BACKEND_D3D12;
            } else if (strcmp(env_b, "vulkan") == 0 || strcmp(env_b, "vk") == 0 ||
                       strcmp(env_b, "VULKAN") == 0 || strcmp(env_b, "VK") == 0) {
                req_mode = VITRO_BACKEND_VULKAN;
            } else if (strcmp(env_b, "auto") == 0 || strcmp(env_b, "AUTO") == 0 ||
                       strcmp(env_b, "default") == 0 || strcmp(env_b, "DEFAULT") == 0) {
                req_mode = VITRO_BACKEND_AUTO;
            }
        }
    }

    /* Default backend: Vulkan-first (single-backend instance avoids loading DX12/DXGI when Vulkan succeeds),
     * with automatic D3D12 fallback on Windows if no Vulkan adapter is available. */
    int brc = -3;
    if (req_mode == VITRO_BACKEND_D3D12) {
        brc = try_init_wgpu_backend(1);
    } else if (req_mode == VITRO_BACKEND_VULKAN) {
        brc = try_init_wgpu_backend(0);
    } else {
        brc = try_init_wgpu_backend(0);
#ifdef _WIN32
        if (brc != 0) {
            brc = try_init_wgpu_backend(1);
        }
#endif
    }
    if (brc != 0) {
        vitro_host_shutdown();
        return brc;
    }

    WGPUAdapterInfo info = WGPU_ADAPTER_INFO_INIT;
    wgpuAdapterGetInfo(G.adapter, &info);
    if (info.backendType == WGPUBackendType_D3D12) G.backend_id = 1;
    else if (info.backendType == WGPUBackendType_Vulkan) G.backend_id = 2;
    else if (info.backendType == WGPUBackendType_Metal) G.backend_id = 3;
    else G.backend_id = 0;
    const char* bname = (G.backend_id == 1) ? "D3D12" : (G.backend_id == 2) ? "Vulkan" : (G.backend_id == 3) ? "Metal" : "Other";
    fprintf(stderr, "[vitro] GPU adapter: %.*s (backend=%d %s)\n",
            (int)info.device.length, info.device.data ? info.device.data : "unknown", G.backend_id, bname);
    wgpuAdapterInfoFreeMembers(info);

    DeviceReq dreq = {0};
    WGPUDeviceDescriptor ddesc = WGPU_DEVICE_DESCRIPTOR_INIT;
    ddesc.uncapturedErrorCallbackInfo.callback = on_uncaptured_error;
    WGPURequestDeviceCallbackInfo dcb = WGPU_REQUEST_DEVICE_CALLBACK_INFO_INIT;
    dcb.mode = WGPUCallbackMode_AllowSpontaneous;
    dcb.callback = on_device;
    dcb.userdata1 = &dreq;
    wgpuAdapterRequestDevice(G.adapter, &ddesc, dcb);
    if (!dreq.device) {
        vitro_host_shutdown();
        return -4;
    }
    G.device = dreq.device;
    G.queue = wgpuDeviceGetQueue(G.device);

    G.surface_format = WGPUTextureFormat_RGBA8Unorm;
#ifdef _WIN32
    if (!G.headless && G.surface) {
        WGPUSurfaceCapabilities caps = WGPU_SURFACE_CAPABILITIES_INIT;
        wgpuSurfaceGetCapabilities(G.surface, G.adapter, &caps);
        if (caps.formatCount > 0) {
            WGPUTextureFormat chosen = caps.formats[0];
            for (size_t fi = 0; fi < caps.formatCount; fi++) {
                if (caps.formats[fi] == WGPUTextureFormat_BGRA8Unorm ||
                    caps.formats[fi] == WGPUTextureFormat_RGBA8Unorm) {
                    chosen = caps.formats[fi];
                    break;
                }
            }
            G.surface_format = chosen;
        }
        wgpuSurfaceCapabilitiesFreeMembers(caps);
    }
#endif
    double t_gpu = now_sec();

    WGPUSamplerDescriptor samp = WGPU_SAMPLER_DESCRIPTOR_INIT;
    samp.magFilter = WGPUFilterMode_Linear;
    samp.minFilter = WGPUFilterMode_Linear;
    samp.addressModeU = WGPUAddressMode_ClampToEdge;
    samp.addressModeV = WGPUAddressMode_ClampToEdge;
    samp.maxAnisotropy = 1;
    G.lin_sampler = wgpuDeviceCreateSampler(G.device, &samp);

    /* Core buffers only; blur_*_ubo and glass_ubo are allocated lazily on first glass use. */
    G.scene_ubo = make_buf(sizeof(SceneUniformsGPU), WGPUBufferUsage_Uniform | WGPUBufferUsage_CopyDst);
    G.ui_sbo    = make_buf(sizeof(UiStorageGPU),     WGPUBufferUsage_Storage | WGPUBufferUsage_CopyDst);

    {
        const uint8_t dummy_px[4] = { 20, 28, 52, 255 };
        G.wp_tex_a = create_rgba8_texture(1, 1, dummy_px);
        G.wp_tex_b = create_rgba8_texture(1, 1, dummy_px);
        G.wp_view_a = wgpuTextureCreateView(G.wp_tex_a, NULL);
        G.wp_view_b = wgpuTextureCreateView(G.wp_tex_b, NULL);
        G.wp_aspect_a = 1.7777778f;
        G.wp_aspect_b = 1.7777778f;
        G.wp_has_a = 0;
        G.wp_has_b = 0;
        G.wp_fade_t = 1.0f;
        G.wp_scene_dirty = 0;

        WGPUBindGroupLayoutEntry e[4] = {
            WGPU_BIND_GROUP_LAYOUT_ENTRY_INIT, WGPU_BIND_GROUP_LAYOUT_ENTRY_INIT,
            WGPU_BIND_GROUP_LAYOUT_ENTRY_INIT, WGPU_BIND_GROUP_LAYOUT_ENTRY_INIT
        };
        e[0].binding = 0; e[0].visibility = WGPUShaderStage_Fragment; e[0].buffer.type = WGPUBufferBindingType_Uniform;
        e[1].binding = 1; e[1].visibility = WGPUShaderStage_Fragment; e[1].texture.sampleType = WGPUTextureSampleType_Float; e[1].texture.viewDimension = WGPUTextureViewDimension_2D;
        e[2].binding = 2; e[2].visibility = WGPUShaderStage_Fragment; e[2].texture.sampleType = WGPUTextureSampleType_Float; e[2].texture.viewDimension = WGPUTextureViewDimension_2D;
        e[3].binding = 3; e[3].visibility = WGPUShaderStage_Fragment; e[3].sampler.type = WGPUSamplerBindingType_Filtering;
        WGPUBindGroupLayoutDescriptor d = WGPU_BIND_GROUP_LAYOUT_DESCRIPTOR_INIT;
        d.entryCount = 4; d.entries = e;
        G.scene_bgl = wgpuDeviceCreateBindGroupLayout(G.device, &d);

        rebuild_scene_bg();
    }
    {
        WGPUBindGroupLayoutEntry e[2] = {
            WGPU_BIND_GROUP_LAYOUT_ENTRY_INIT, WGPU_BIND_GROUP_LAYOUT_ENTRY_INIT
        };
        e[0].binding = 0; e[0].visibility = WGPUShaderStage_Fragment; e[0].texture.sampleType = WGPUTextureSampleType_Float; e[0].texture.viewDimension = WGPUTextureViewDimension_2D;
        e[1].binding = 1; e[1].visibility = WGPUShaderStage_Fragment; e[1].sampler.type = WGPUSamplerBindingType_Filtering;
        WGPUBindGroupLayoutDescriptor d = WGPU_BIND_GROUP_LAYOUT_DESCRIPTOR_INIT;
        d.entryCount = 2; d.entries = e;
        G.blit_bgl = wgpuDeviceCreateBindGroupLayout(G.device, &d);
    }
    {
        /* Upload embedded Inter Regular R8 font atlas texture (512x256) */
        WGPUTextureDescriptor ftd = WGPU_TEXTURE_DESCRIPTOR_INIT;
        ftd.size.width = VITRO_FONT_ATLAS_W;
        ftd.size.height = VITRO_FONT_ATLAS_H;
        ftd.size.depthOrArrayLayers = 1;
        ftd.mipLevelCount = 1;
        ftd.sampleCount = 1;
        ftd.dimension = WGPUTextureDimension_2D;
        ftd.format = WGPUTextureFormat_R8Unorm;
        ftd.usage = WGPUTextureUsage_TextureBinding | WGPUTextureUsage_CopyDst;
        G.font_tex = wgpuDeviceCreateTexture(G.device, &ftd);
        G.font_view = wgpuTextureCreateView(G.font_tex, NULL);
        WGPUTexelCopyTextureInfo dst = WGPU_TEXEL_COPY_TEXTURE_INFO_INIT;
        dst.texture = G.font_tex;
        WGPUTexelCopyBufferLayout lay = WGPU_TEXEL_COPY_BUFFER_LAYOUT_INIT;
        lay.bytesPerRow = VITRO_FONT_ATLAS_W;
        lay.rowsPerImage = VITRO_FONT_ATLAS_H;
        WGPUExtent3D ext = { VITRO_FONT_ATLAS_W, VITRO_FONT_ATLAS_H, 1 };
        wgpuQueueWriteTexture(G.queue, &dst, VITRO_FONT_ATLAS_R8, sizeof(VITRO_FONT_ATLAS_R8), &lay, &ext);

        WGPUBindGroupLayoutEntry e[3] = {
            WGPU_BIND_GROUP_LAYOUT_ENTRY_INIT, WGPU_BIND_GROUP_LAYOUT_ENTRY_INIT, WGPU_BIND_GROUP_LAYOUT_ENTRY_INIT
        };
        e[0].binding = 0; e[0].visibility = WGPUShaderStage_Vertex | WGPUShaderStage_Fragment; e[0].buffer.type = WGPUBufferBindingType_ReadOnlyStorage;
        e[1].binding = 1; e[1].visibility = WGPUShaderStage_Fragment; e[1].texture.sampleType = WGPUTextureSampleType_Float; e[1].texture.viewDimension = WGPUTextureViewDimension_2D;
        e[2].binding = 2; e[2].visibility = WGPUShaderStage_Fragment; e[2].sampler.type = WGPUSamplerBindingType_Filtering;
        WGPUBindGroupLayoutDescriptor d = WGPU_BIND_GROUP_LAYOUT_DESCRIPTOR_INIT;
        d.entryCount = 3; d.entries = e;
        G.ui_bgl = wgpuDeviceCreateBindGroupLayout(G.device, &d);

        WGPUBindGroupEntry be[3] = {
            WGPU_BIND_GROUP_ENTRY_INIT, WGPU_BIND_GROUP_ENTRY_INIT, WGPU_BIND_GROUP_ENTRY_INIT
        };
        be[0].binding = 0; be[0].buffer = G.ui_sbo; be[0].size = sizeof(UiStorageGPU);
        be[1].binding = 1; be[1].textureView = G.font_view;
        be[2].binding = 2; be[2].sampler = G.lin_sampler;
        WGPUBindGroupDescriptor bd = WGPU_BIND_GROUP_DESCRIPTOR_INIT;
        bd.layout = G.ui_bgl; bd.entryCount = 3; bd.entries = be;
        G.ui_bg = wgpuDeviceCreateBindGroup(G.device, &bd);
    }

    /* Compile ONLY the 3 lightweight core shaders / 4 core pipelines eagerly.
     * WGSL_KAWASE (1 pipe) and WGSL_GLASS_INSTANCED (25 KB, 3 pipes) are deferred lazily. */
    WGPUShaderModule m_scene = make_shader(WGSL_SCENE_GEN);
    WGPUShaderModule m_blit  = make_shader(WGSL_SCENE_BLIT);
    WGPUShaderModule m_ui    = make_shader(WGSL_UI_RECT_INSTANCED);

    G.scene_pipe    = make_pipeline(m_scene, "vs_main",  "fs_main",  G.scene_bgl, G.surface_format, 0);
    G.blit_pipe     = make_pipeline(m_blit,  "vs_main",  "fs_main",  G.blit_bgl,  G.surface_format, 0);
    G.ui_rect_pipe  = make_pipeline(m_ui,    "vs_rect",  "fs_rect",  G.ui_bgl,    G.surface_format, 1);
    G.ui_glyph_pipe = make_pipeline(m_ui,    "vs_glyph", "fs_glyph", G.ui_bgl,    G.surface_format, 1);

    wgpuShaderModuleRelease(m_scene);
    wgpuShaderModuleRelease(m_blit);
    wgpuShaderModuleRelease(m_ui);

    if (!G.scene_pipe || !G.blit_pipe || !G.ui_rect_pipe || !G.ui_glyph_pipe) {
        fprintf(stderr, "[vitro] Failed to create one or more core render pipelines\n");
        vitro_host_shutdown();
        return -5;
    }
    double t_pipes = now_sec();

    create_render_targets();
    double t_rt = now_sec();
    G.last_frame_time = t_rt;
    fprintf(stderr, "[vitro] startup: total=%.1fms (win=%.1fms, gpu=%.1fms, core_pipes=%.1fms, rt=%.1fms, backend=%s, lazy_glass=1)\n",
            (t_rt - t_init0) * 1000.0,
            (t_win - t_init0) * 1000.0,
            (t_gpu - t_win) * 1000.0,
            (t_pipes - t_gpu) * 1000.0,
            (t_rt - t_pipes) * 1000.0,
            bname);
    return 0;
}

void vitro_host_shutdown(void) {
    release_render_targets();
    if (G.glass_shader_mod) { wgpuShaderModuleRelease(G.glass_shader_mod); G.glass_shader_mod = NULL; }
    if (G.scene_pipe) wgpuRenderPipelineRelease(G.scene_pipe);
    if (G.kawase_pipe) wgpuRenderPipelineRelease(G.kawase_pipe);
    if (G.blit_pipe) wgpuRenderPipelineRelease(G.blit_pipe);
    if (G.glass_inst_pipe) wgpuRenderPipelineRelease(G.glass_inst_pipe);
    if (G.glass_grp_pipe) wgpuRenderPipelineRelease(G.glass_grp_pipe);
    if (G.glass_lens_pipe) wgpuRenderPipelineRelease(G.glass_lens_pipe);
    if (G.ui_rect_pipe) wgpuRenderPipelineRelease(G.ui_rect_pipe);
    if (G.ui_glyph_pipe) wgpuRenderPipelineRelease(G.ui_glyph_pipe);
    if (G.scene_bg) wgpuBindGroupRelease(G.scene_bg);
    if (G.ui_bg) wgpuBindGroupRelease(G.ui_bg);
    if (G.font_view) wgpuTextureViewRelease(G.font_view);
    if (G.font_tex) wgpuTextureRelease(G.font_tex);
    if (G.wp_view_a) wgpuTextureViewRelease(G.wp_view_a);
    if (G.wp_tex_a) wgpuTextureRelease(G.wp_tex_a);
    if (G.wp_view_b) wgpuTextureViewRelease(G.wp_view_b);
    if (G.wp_tex_b) wgpuTextureRelease(G.wp_tex_b);
    if (G.scene_bgl) wgpuBindGroupLayoutRelease(G.scene_bgl);
    if (G.kawase_bgl) wgpuBindGroupLayoutRelease(G.kawase_bgl);
    if (G.blit_bgl) wgpuBindGroupLayoutRelease(G.blit_bgl);
    if (G.glass_bgl) wgpuBindGroupLayoutRelease(G.glass_bgl);
    if (G.ui_bgl) wgpuBindGroupLayoutRelease(G.ui_bgl);
    if (G.scene_ubo) wgpuBufferRelease(G.scene_ubo);
    if (G.blur_down1_ubo) wgpuBufferRelease(G.blur_down1_ubo);
    if (G.blur_down2_ubo) wgpuBufferRelease(G.blur_down2_ubo);
    if (G.blur_up1_ubo) wgpuBufferRelease(G.blur_up1_ubo);
    if (G.blur_up2_ubo) wgpuBufferRelease(G.blur_up2_ubo);
    if (G.glass_ubo) wgpuBufferRelease(G.glass_ubo);
    if (G.ui_sbo) wgpuBufferRelease(G.ui_sbo);
    if (G.lin_sampler) wgpuSamplerRelease(G.lin_sampler);
    if (G.queue) wgpuQueueRelease(G.queue);
    if (G.device) wgpuDeviceRelease(G.device);
    if (G.adapter) wgpuAdapterRelease(G.adapter);
    if (G.surface) wgpuSurfaceRelease(G.surface);
    if (G.instance) wgpuInstanceRelease(G.instance);
#ifdef _WIN32
    if (G.hwnd) {
        DestroyWindow(G.hwnd);
        G.hwnd = NULL;
    }
#endif
    memset(&G, 0, sizeof(G));
}

void vitro_host_poll_input(VitroInput* out_input) {
    G.pending_input.mouse_just_pressed = 0;
    G.pending_input.mouse_just_released = 0;
    G.pending_input.key_toggle_variant = 0;
    G.pending_input.key_reset = 0;
    G.pending_input.key_screenshot = 0;
    G.pending_input.key_tab = 0;
    G.pending_input.key_activate = 0;
    G.pending_input.key_toggle_loading = 0;
    G.pending_input.key_left = 0;
    G.pending_input.key_right = 0;
    G.pending_input.key_up = 0;
    G.pending_input.key_down = 0;
    G.pending_input.key_backspace = 0;
    G.pending_input.key_delete = 0;
    G.pending_input.key_home = 0;
    G.pending_input.key_end = 0;
    G.pending_input.key_escape = 0;
    G.pending_input.key_enter = 0;
    G.pending_input.key_select_all = 0;
    G.pending_input.key_copy = 0;
    G.pending_input.key_paste = 0;
    G.pending_input.key_cut = 0;
    G.pending_input.key_undo = 0;
    G.pending_input.key_redo = 0;
    G.pending_input.key_duplicate = 0;
    G.pending_input.key_save = 0;
    G.pending_input.key_cycle_render_mode = 0;
    G.pending_input.key_cycle_fps_cap = 0;
    G.pending_input.char_count = 0;
    G.pending_input.char_0 = 0;
    G.pending_input.char_1 = 0;
    G.pending_input.char_2 = 0;
    G.pending_input.char_3 = 0;
    G.pending_input.resized = 0;

#ifdef _WIN32
    if (!G.headless) {
        MSG msg;
        while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) G.pending_input.should_close = 1;
            TranslateMessage(&msg);
            DispatchMessageA(&msg);
        }
    }
#endif
    double t = now_sec();
    double dt = t - G.last_frame_time;
    G.last_frame_time = t;
    if (G.last_frame_skipped) {
        dt = 1.0 / 60.0;
        G.last_frame_skipped = 0;
    }
    if (dt < 0.0005) dt = 0.0005;
    if (dt > 0.05) dt = 0.05;
    G.pending_input.dt_sec = (float)dt;

    if (G.glass_cpu.pill_count > 0 &&
        (G.pending_input.mouse_just_pressed || G.pending_input.mouse_just_released ||
         G.pending_input.char_count > 0 || G.pending_input.key_delete ||
         G.pending_input.key_duplicate || G.pending_input.key_tab ||
         G.pending_input.key_escape || G.pending_input.key_enter ||
         G.pending_input.key_backspace || G.pending_input.key_left ||
         G.pending_input.key_right || G.pending_input.key_up ||
         G.pending_input.key_down || G.pending_input.key_activate ||
         G.pending_input.key_save || G.pending_input.key_undo ||
         G.pending_input.key_redo || G.pending_input.key_copy ||
         G.pending_input.key_paste || G.pending_input.key_cut ||
         G.pending_input.key_select_all ||
         G.pending_input.key_cycle_render_mode ||
         G.pending_input.key_cycle_fps_cap)) {
        G.settled_presents = 0;
    }
    if (G.pending_input.resized) {
        create_render_targets();
    }
    if (out_input) *out_input = G.pending_input;
}

void vitro_host_clear_ui(void) {
    G.glass_cpu.pill_count = 0;
    G.glass_cpu.group_cluster_count = 0;
    G.ui_cpu.rect_count = 0;
    G.ui_cpu.glyph_count = 0;
    G.clip_enabled = 0;
}

void vitro_host_set_font_family(int32_t family) {
    int32_t f = (family == 1) ? 1 : 0;
    if (G.active_font_family != f) {
        G.active_font_family = f;
        G.force_redraw = 1;
    }
}

void vitro_host_set_ui_clip(float x, float y, float w, float h) {
    G.clip_enabled = 1;
    G.clip_x0 = x;
    G.clip_y0 = y;
    G.clip_x1 = x + (w > 0.0f ? w : 0.0f);
    G.clip_y1 = y + (h > 0.0f ? h : 0.0f);
}

void vitro_host_clear_ui_clip(void) {
    G.clip_enabled = 0;
}

void vitro_host_clipboard_set(const char* text) {
    if (!text) text = "";
    size_t n = strlen(text);
    if (n >= sizeof(G.clipboard_buf)) n = sizeof(G.clipboard_buf) - 1;
    memcpy(G.clipboard_buf, text, n);
    G.clipboard_buf[n] = '\0';
#ifdef _WIN32
    if (OpenClipboard(G.hwnd)) {
        EmptyClipboard();
        HGLOBAL hg = GlobalAlloc(GMEM_MOVEABLE, (n + 1) * sizeof(wchar_t));
        if (hg) {
            wchar_t* dst = (wchar_t*)GlobalLock(hg);
            if (dst) {
                for (size_t i = 0; i < n; i++) dst[i] = (wchar_t)(uint8_t)text[i];
                dst[n] = 0;
                GlobalUnlock(hg);
                if (!SetClipboardData(CF_UNICODETEXT, hg)) GlobalFree(hg);
            } else {
                GlobalFree(hg);
            }
        }
        CloseClipboard();
    }
#endif
}

int32_t vitro_host_clipboard_get_len(void) {
#ifdef _WIN32
    if (OpenClipboard(G.hwnd)) {
        HANDLE h = GetClipboardData(CF_UNICODETEXT);
        if (h) {
            const wchar_t* src = (const wchar_t*)GlobalLock(h);
            if (src) {
                size_t out_i = 0;
                for (size_t i = 0; src[i] && out_i + 1 < sizeof(G.clipboard_buf); i++) {
                    wchar_t wc = src[i];
                    if (wc >= 32 && wc <= 126) G.clipboard_buf[out_i++] = (char)wc;
                }
                G.clipboard_buf[out_i] = '\0';
                GlobalUnlock(h);
            }
        }
        CloseClipboard();
    }
#endif
    return (int32_t)strlen(G.clipboard_buf);
}

int32_t vitro_host_clipboard_get_byte(int32_t idx) {
    int32_t len = (int32_t)strlen(G.clipboard_buf);
    if (idx < 0 || idx >= len) return 0;
    return (int32_t)(uint8_t)G.clipboard_buf[idx];
}

void vitro_host_push_pill(const VitroGlassPill* pill) {
    if (pill && G.glass_cpu.pill_count < VITRO_MAX_PILLS) {
        G.glass_cpu.pills[G.glass_cpu.pill_count++] = *pill;
    }
}

void vitro_host_push_rect(const VitroUiRect* rect) {
    if (!rect || G.ui_cpu.rect_count >= VITRO_MAX_UI_RECTS) return;
    VitroUiRect r = *rect;
    if (G.clip_enabled) {
        float x0 = r.x < G.clip_x0 ? G.clip_x0 : r.x;
        float y0 = r.y < G.clip_y0 ? G.clip_y0 : r.y;
        float x1 = (r.x + r.w) > G.clip_x1 ? G.clip_x1 : (r.x + r.w);
        float y1 = (r.y + r.h) > G.clip_y1 ? G.clip_y1 : (r.y + r.h);
        if (x1 <= x0 || y1 <= y0) return;
        r.x = x0; r.y = y0; r.w = x1 - x0; r.h = y1 - y0;
    }
    G.ui_cpu.rects[G.ui_cpu.rect_count++] = r;
}

float vitro_host_measure_text(float scale, const char* text) {
    if (!text) return 0.0f;
    int32_t fi = (G.active_font_family == 1) ? 1 : 0;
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

void vitro_host_push_text(float x, float y, float scale, const char* text, float r, float g, float b, float a) {
    if (!text) return;
    int32_t fi = (G.active_font_family == 1) ? 1 : 0;
    float k = (scale * VITRO_FONT_SCALE_PX) / VITRO_FONT_BASE_PX;
    float cx = x;
    for (const char* p = text; *p && G.ui_cpu.glyph_count < VITRO_MAX_GLYPHS; p++) {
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
                if (G.clip_enabled) {
                    if (gx1 <= G.clip_x0 || gx0 >= G.clip_x1 || gy1 <= G.clip_y0 || gy0 >= G.clip_y1) {
                        visible = 0;
                    } else {
                        if (gx0 < G.clip_x0 && gw > 1e-4f) {
                            float t = (G.clip_x0 - gx0) / gw;
                            u0 = orig_u0 + du * t;
                            gx0 = G.clip_x0;
                        }
                        if (gx1 > G.clip_x1 && gw > 1e-4f) {
                            float t = (gx1 - G.clip_x1) / gw;
                            u1 = orig_u1 - du * t;
                            gx1 = G.clip_x1;
                        }
                        if (gy0 < G.clip_y0 && gh > 1e-4f) {
                            float t = (G.clip_y0 - gy0) / gh;
                            v0 = orig_v0 + dv * t;
                            gy0 = G.clip_y0;
                        }
                        if (gy1 > G.clip_y1 && gh > 1e-4f) {
                            float t = (gy1 - G.clip_y1) / gh;
                            v1 = orig_v1 - dv * t;
                            gy1 = G.clip_y1;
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
                    G.ui_cpu.glyphs[G.ui_cpu.glyph_count++] = gl;
                }
            }
            cx += m->adv * k;
        } else {
            cx += 18.0f * k;
        }
    }
}

static inline int is_merge_group_id(int gid) {
    return gid == 1 || gid >= 10;
}

static void build_group_clusters_for(GlassUniformsGPU* g) {
    g->res_x = (float)G.width;
    g->res_y = (float)G.height;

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
                /* Strict group ID isolation: group X never merges or interacts with group Y */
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
        float x1 = p_bb[a][2] > (float)G.width  ? (float)G.width  : p_bb[a][2];
        float y1 = p_bb[a][3] > (float)G.height ? (float)G.height : p_bb[a][3];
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

static void upload_batches(GlassUniformsGPU* g, UiStorageGPU* u) {
    u->res_x = (float)G.width;
    u->res_y = (float)G.height;

    if (g->pill_count > 0) {
        if (ensure_glass_base()) {
            build_group_clusters_for(g);
            size_t glass_sz = offsetof(GlassUniformsGPU, pills) + (size_t)g->pill_count * sizeof(VitroGlassPill);
            if (glass_sz < offsetof(GlassUniformsGPU, pills)) glass_sz = offsetof(GlassUniformsGPU, pills);
            wgpuQueueWriteBuffer(G.queue, G.glass_ubo, 0, g, glass_sz);
        } else {
            g->pill_count = 0;
            g->group_cluster_count = 0;
        }
    } else {
        g->group_cluster_count = 0;
    }

    size_t hdr_and_rects = offsetof(UiStorageGPU, rects) + (size_t)u->rect_count * sizeof(VitroUiRect);
    wgpuQueueWriteBuffer(G.queue, G.ui_sbo, 0, u, hdr_and_rects);
    if (u->glyph_count > 0) {
        size_t gl_off = offsetof(UiStorageGPU, glyphs);
        size_t gl_sz  = (size_t)u->glyph_count * sizeof(UiGlyphGPU);
        wgpuQueueWriteBuffer(G.queue, G.ui_sbo, gl_off, u->glyphs, gl_sz);
    }
}

static void prepare_uniforms_and_group_bbox(void) {
    upload_batches(&G.glass_cpu, &G.ui_cpu);
}

static void pill_bounds(const VitroGlassPill* p, float* x0, float* y0, float* x1, float* y1) {
    float pad = is_merge_group_id(p->group_id) ? (p->smooth_min_k * 0.30f + 24.0f) : 20.0f;
    float s = (p->group_id == 2) ? 1.36f : 1.10f;
    float bw = p->half_w * s + pad + (p->group_id == 2 ? fabsf(p->loading_phase) + p->clarity * 0.55f : 0.0f);
    float bh = p->half_h * s + pad + (p->group_id == 2 ? p->clarity * 0.25f : 3.0f);
    *x0 = p->cx - bw; *y0 = p->cy - bh;
    *x1 = p->cx + bw; *y1 = p->cy + bh;
}

static void expand_damage(float* dx0, float* dy0, float* dx1, float* dy1, int* has_dmg, float x0, float y0, float x1, float y1) {
    if (!(*has_dmg)) {
        *dx0 = x0; *dy0 = y0; *dx1 = x1; *dy1 = y1;
        *has_dmg = 1;
    } else {
        if (x0 < *dx0) *dx0 = x0;
        if (y0 < *dy0) *dy0 = y0;
        if (x1 > *dx1) *dx1 = x1;
        if (y1 > *dy1) *dy1 = y1;
    }
}

static int rects_overlap(float ax0, float ay0, float ax1, float ay1, float bx0, float by0, float bx1, float by1) {
    return !(ax1 <= bx0 || bx1 <= ax0 || ay1 <= by0 || by1 <= ay0);
}

typedef struct DamageRect {
    uint32_t x, y, w, h;
} DamageRect;

static int clamp_damage_band(float dx0, float dy0, float dx1, float dy1, DamageRect* out) {
    if (dx0 < 0.0f) dx0 = 0.0f;
    if (dy0 < 0.0f) dy0 = 0.0f;
    if (dx1 > (float)G.width)  dx1 = (float)G.width;
    if (dy1 > (float)G.height) dy1 = (float)G.height;
    if (dx1 <= dx0 || dy1 <= dy0) return 0;
    uint32_t ix0 = (uint32_t)floorf(dx0);
    uint32_t iy0 = (uint32_t)floorf(dy0);
    uint32_t ix1 = (uint32_t)ceilf(dx1);
    uint32_t iy1 = (uint32_t)ceilf(dy1);
    if (ix1 > (uint32_t)G.width)  ix1 = (uint32_t)G.width;
    if (iy1 > (uint32_t)G.height) iy1 = (uint32_t)G.height;
    if (ix1 <= ix0 || iy1 <= iy0) return 0;
    out->x = ix0; out->y = iy0;
    out->w = ix1 - ix0; out->h = iy1 - iy0;
    return 1;
}

static void expand_damage_band(
    float* mx0, float* my0, float* mx1, float* my1, int* has_m,
    float* sx0, float* sy0, float* sx1, float* sy1, int* has_s,
    float split_y, float x0, float y0, float x1, float y1
) {
    if (y0 < split_y) {
        expand_damage(mx0, my0, mx1, my1, has_m, x0, y0, x1, y1);
    }
    if (y1 >= split_y) {
        expand_damage(sx0, sy0, sx1, sy1, has_s, x0, y0, x1, y1);
    }
}

static uint64_t fnv1a_bytes(uint64_t h, const void* data, size_t len);

static void hash_item_into_tiles(
    uint64_t ih, float x0, float y0, float x1, float y1,
    uint32_t tiles_x, uint32_t tiles_y
) {
    if (x1 <= 0.0f || y1 <= 0.0f || x0 >= (float)G.width || y0 >= (float)G.height) return;
    if (x0 < 0.0f) x0 = 0.0f;
    if (y0 < 0.0f) y0 = 0.0f;
    if (x1 > (float)G.width)  x1 = (float)G.width;
    if (y1 > (float)G.height) y1 = (float)G.height;
    int tx0 = (int)floorf(x0) / VITRO_TILE_SIZE;
    int ty0 = (int)floorf(y0) / VITRO_TILE_SIZE;
    int tx1 = (int)floorf(x1 - 0.001f) / VITRO_TILE_SIZE;
    int ty1 = (int)floorf(y1 - 0.001f) / VITRO_TILE_SIZE;
    if (tx0 < 0) tx0 = 0;
    if (ty0 < 0) ty0 = 0;
    if (tx1 >= (int)tiles_x) tx1 = (int)tiles_x - 1;
    if (ty1 >= (int)tiles_y) ty1 = (int)tiles_y - 1;
    for (int ty = ty0; ty <= ty1; ty++) {
        uint32_t row = (uint32_t)ty * tiles_x;
        for (int tx = tx0; tx <= tx1; tx++) {
            uint32_t idx = row + (uint32_t)tx;
            G.tile_hash[idx] ^= ih;
            G.tile_hash[idx] *= 1099511628211ULL;
        }
    }
}

static void build_current_tile_hashes(uint32_t* out_tx, uint32_t* out_ty) {
    uint32_t tx = (uint32_t)((G.width  + VITRO_TILE_SIZE - 1) / VITRO_TILE_SIZE);
    uint32_t ty = (uint32_t)((G.height + VITRO_TILE_SIZE - 1) / VITRO_TILE_SIZE);
    if (tx < 1u) tx = 1u;
    if (ty < 1u) ty = 1u;
    if (tx > VITRO_MAX_TILES_X) tx = VITRO_MAX_TILES_X;
    if (ty > VITRO_MAX_TILES_Y) ty = VITRO_MAX_TILES_Y;
    uint32_t total = tx * ty;
    for (uint32_t i = 0; i < total; i++) {
        G.tile_hash[i] = 14695981039346656037ULL;
    }
    G.tile_count = total;

    for (uint32_t i = 0; i < G.glass_cpu.pill_count; i++) {
        const VitroGlassPill* p = &G.glass_cpu.pills[i];
        float x0, y0, x1, y1;
        pill_bounds(p, &x0, &y0, &x1, &y1);
        uint64_t ih = fnv1a_bytes(14695981039346656037ULL ^ 0x11111111ULL, p, sizeof(VitroGlassPill));
        hash_item_into_tiles(ih, x0, y0, x1, y1, tx, ty);
    }

    for (uint32_t i = 0; i < G.ui_cpu.rect_count; i++) {
        const VitroUiRect* r = &G.ui_cpu.rects[i];
        uint64_t ih = fnv1a_bytes(14695981039346656037ULL ^ 0x22222222ULL, r, sizeof(VitroUiRect));
        hash_item_into_tiles(ih, r->x - 4.0f, r->y - 4.0f, r->x + r->w + 4.0f, r->y + r->h + 4.0f, tx, ty);
    }

    for (uint32_t i = 0; i < G.ui_cpu.glyph_count; i++) {
        const UiGlyphGPU* gl = &G.ui_cpu.glyphs[i];
        uint64_t ih = fnv1a_bytes(14695981039346656037ULL ^ 0x33333333ULL, gl, sizeof(UiGlyphGPU));
        hash_item_into_tiles(ih, gl->x - 2.0f, gl->y - 2.0f, gl->x + gl->w + 2.0f, gl->y + gl->h + 2.0f, tx, ty);
    }

    *out_tx = tx;
    *out_ty = ty;
}

/* Compute up to 2 non-overlapping damage rects from 64x64 spatial tile hashes (main area vs bottom status strip).
 * Completely immune to array index shifts when hover/press/focus rects or glyphs are inserted/removed.
 * Returns 1 if partial damage redraw is beneficial, 0 if full redraw is required, -1 if zero diff. */
static int compute_damage_rects(DamageRect out_rects[2], int* out_count) {
    uint32_t tx_cnt = 0, ty_cnt = 0;
    build_current_tile_hashes(&tx_cnt, &ty_cnt);

    float mx0 = 0.0f, my0 = 0.0f, mx1 = 0.0f, my1 = 0.0f;
    float sx0 = 0.0f, sy0 = 0.0f, sx1 = 0.0f, sy1 = 0.0f;
    int has_m = 0, has_s = 0;
    float split_y = (float)(G.height > 64 ? G.height - 48 : G.height);

    for (uint32_t ty = 0; ty < ty_cnt; ty++) {
        uint32_t row = ty * tx_cnt;
        float y0 = (float)(ty * VITRO_TILE_SIZE);
        float y1 = y0 + (float)VITRO_TILE_SIZE;
        for (uint32_t tx = 0; tx < tx_cnt; tx++) {
            uint32_t idx = row + tx;
            if (G.tile_hash[idx] != G.prev_tile_hash[idx]) {
                float x0 = (float)(tx * VITRO_TILE_SIZE);
                float x1 = x0 + (float)VITRO_TILE_SIZE;
                expand_damage_band(&mx0, &my0, &mx1, &my1, &has_m, &sx0, &sy0, &sx1, &sy1, &has_s, split_y, x0, y0, x1, y1);
            }
        }
    }

    if (!has_m && !has_s) {
        if (out_count) *out_count = 0;
        return -1;
    }

    int cnt = 0;
    DamageRect rm = {0}, rs = {0};
    int valid_m = has_m ? clamp_damage_band(mx0, my0, mx1, my1, &rm) : 0;
    int valid_s = has_s ? clamp_damage_band(sx0, sy0, sx1, sy1, &rs) : 0;
    if (!valid_m && !valid_s) {
        if (out_count) *out_count = 0;
        return -1;
    }

    if (valid_m && valid_s) {
        if (rects_overlap((float)rm.x, (float)rm.y, (float)(rm.x + rm.w), (float)(rm.y + rm.h),
                          (float)rs.x, (float)rs.y, (float)(rs.x + rs.w), (float)(rs.y + rs.h))) {
            float ux0 = (float)(rm.x < rs.x ? rm.x : rs.x);
            float uy0 = (float)(rm.y < rs.y ? rm.y : rs.y);
            float ux1 = (float)((rm.x + rm.w) > (rs.x + rs.w) ? (rm.x + rm.w) : (rs.x + rs.w));
            float uy1 = (float)((rm.y + rm.h) > (rs.y + rs.h) ? (rm.y + rm.h) : (rs.y + rs.h));
            clamp_damage_band(ux0, uy0, ux1, uy1, &out_rects[0]);
            cnt = 1;
        } else {
            out_rects[0] = rm;
            out_rects[1] = rs;
            cnt = 2;
        }
    } else if (valid_m) {
        out_rects[0] = rm;
        cnt = 1;
    } else {
        out_rects[0] = rs;
        cnt = 1;
    }

    double total_area = 0.0;
    for (int k = 0; k < cnt; k++) {
        total_area += (double)out_rects[k].w * (double)out_rects[k].h;
    }
    if (total_area / ((double)G.width * (double)G.height) >= 0.72) {
        if (out_count) *out_count = 0;
        return 0;
    }

    if (out_count) *out_count = cnt;
    return 1;
}

/* Filter only pills/clusters, rects, and glyphs overlapping any rect in `rects[0..rect_count)` into dirty batches */
static void build_dirty_batches_multi(const float (*rects)[4], int rect_count) {
    G.dirty_glass_cpu.pill_count = 0;
    G.dirty_glass_cpu.group_cluster_count = 0;
    G.dirty_ui_cpu.rect_count = 0;
    G.dirty_ui_cpu.glyph_count = 0;

    /* Include only the merge group IDs that overlap a damage rect so isolated groups stay untouched */
    int hit_gids[VITRO_MAX_PILLS];
    int hit_gid_cnt = 0;
    for (uint32_t i = 0; i < G.glass_cpu.pill_count; i++) {
        int gid = G.glass_cpu.pills[i].group_id;
        if (is_merge_group_id(gid)) {
            float x0, y0, x1, y1;
            pill_bounds(&G.glass_cpu.pills[i], &x0, &y0, &x1, &y1);
            for (int k = 0; k < rect_count; k++) {
                if (rects_overlap(x0, y0, x1, y1, rects[k][0], rects[k][1], rects[k][2], rects[k][3])) {
                    int seen = 0;
                    for (int h = 0; h < hit_gid_cnt; h++) {
                        if (hit_gids[h] == gid) { seen = 1; break; }
                    }
                    if (!seen && hit_gid_cnt < VITRO_MAX_PILLS) {
                        hit_gids[hit_gid_cnt++] = gid;
                    }
                    break;
                }
            }
        }
    }

    for (uint32_t i = 0; i < G.glass_cpu.pill_count && G.dirty_glass_cpu.pill_count < VITRO_MAX_PILLS; i++) {
        const VitroGlassPill* p = &G.glass_cpu.pills[i];
        if (is_merge_group_id(p->group_id)) {
            for (int h = 0; h < hit_gid_cnt; h++) {
                if (hit_gids[h] == p->group_id) {
                    G.dirty_glass_cpu.pills[G.dirty_glass_cpu.pill_count++] = *p;
                    break;
                }
            }
        } else {
            float x0, y0, x1, y1;
            pill_bounds(p, &x0, &y0, &x1, &y1);
            for (int k = 0; k < rect_count; k++) {
                if (rects_overlap(x0, y0, x1, y1, rects[k][0], rects[k][1], rects[k][2], rects[k][3])) {
                    G.dirty_glass_cpu.pills[G.dirty_glass_cpu.pill_count++] = *p;
                    break;
                }
            }
        }
    }

    for (uint32_t i = 0; i < G.ui_cpu.rect_count && G.dirty_ui_cpu.rect_count < VITRO_MAX_UI_RECTS; i++) {
        const VitroUiRect* r = &G.ui_cpu.rects[i];
        for (int k = 0; k < rect_count; k++) {
            if (rects_overlap(r->x - 2.0f, r->y - 2.0f, r->x + r->w + 2.0f, r->y + r->h + 2.0f,
                              rects[k][0], rects[k][1], rects[k][2], rects[k][3])) {
                G.dirty_ui_cpu.rects[G.dirty_ui_cpu.rect_count++] = *r;
                break;
            }
        }
    }

    for (uint32_t i = 0; i < G.ui_cpu.glyph_count && G.dirty_ui_cpu.glyph_count < VITRO_MAX_GLYPHS; i++) {
        const UiGlyphGPU* gl = &G.ui_cpu.glyphs[i];
        for (int k = 0; k < rect_count; k++) {
            if (rects_overlap(gl->x, gl->y, gl->x + gl->w, gl->y + gl->h,
                              rects[k][0], rects[k][1], rects[k][2], rects[k][3])) {
                G.dirty_ui_cpu.glyphs[G.dirty_ui_cpu.glyph_count++] = *gl;
                break;
            }
        }
    }
}

static void build_dirty_batches(float rx0, float ry0, float rx1, float ry1) {
    float one[1][4] = { { rx0, ry0, rx1, ry1 } };
    build_dirty_batches_multi(one, 1);
}

static void compute_lens_snap_rect(
    const GlassUniformsGPU* g,
    uint32_t dx, uint32_t dy, uint32_t dw, uint32_t dh,
    uint32_t* out_sx, uint32_t* out_sy, uint32_t* out_sw, uint32_t* out_sh
) {
    float pad = 24.0f;
    float rx0 = (float)dx, ry0 = (float)dy, rx1 = (float)(dx + dw), ry1 = (float)(dy + dh);
    for (uint32_t i = 0; i < g->pill_count; i++) {
        const VitroGlassPill* p = &g->pills[i];
        if (p->group_id == 2 && p->press_amount > 0.01f) {
            float px0, py0, px1, py1;
            pill_bounds(p, &px0, &py0, &px1, &py1);
            if (rects_overlap(px0, py0, px1, py1, rx0, ry0, rx1, ry1)) {
                float max_h = p->half_w > p->half_h ? p->half_w : p->half_h;
                float need = fabsf(p->refraction_strength) + fabsf(p->dispersion) * 1.5f + 0.24f * max_h + 6.0f;
                if (need > pad) pad = need;
            }
        }
    }
    if (pad > 96.0f) pad = 96.0f;
    float x0 = rx0 - pad; if (x0 < 0.0f) x0 = 0.0f;
    float y0 = ry0 - pad; if (y0 < 0.0f) y0 = 0.0f;
    float x1 = rx1 + pad; if (x1 > (float)G.width)  x1 = (float)G.width;
    float y1 = ry1 + pad; if (y1 > (float)G.height) y1 = (float)G.height;
    uint32_t sx = (uint32_t)floorf(x0);
    uint32_t sy = (uint32_t)floorf(y0);
    uint32_t ex = (uint32_t)ceilf(x1); if (ex > (uint32_t)G.width)  ex = (uint32_t)G.width;
    uint32_t ey = (uint32_t)ceilf(y1); if (ey > (uint32_t)G.height) ey = (uint32_t)G.height;
    *out_sx = sx;
    *out_sy = sy;
    *out_sw = ex > sx ? (ex - sx) : 1u;
    *out_sh = ey > sy ? (ey - sy) : 1u;
}

static void run_fs_pass(WGPUCommandEncoder enc, WGPUTextureView target, WGPURenderPipeline pipe, WGPUBindGroup bg, WGPULoadOp load_op) {
    WGPURenderPassColorAttachment ca = WGPU_RENDER_PASS_COLOR_ATTACHMENT_INIT;
    ca.view = target;
    ca.depthSlice = WGPU_DEPTH_SLICE_UNDEFINED;
    ca.loadOp = load_op;
    ca.storeOp = WGPUStoreOp_Store;
    ca.clearValue = (WGPUColor){0.05, 0.05, 0.08, 1.0};
    WGPURenderPassDescriptor rpd = WGPU_RENDER_PASS_DESCRIPTOR_INIT;
    rpd.colorAttachmentCount = 1; rpd.colorAttachments = &ca;
    WGPURenderPassEncoder rp = wgpuCommandEncoderBeginRenderPass(enc, &rpd);
    wgpuRenderPassEncoderSetPipeline(rp, pipe);
    wgpuRenderPassEncoderSetBindGroup(rp, 0, bg, 0, NULL);
    wgpuRenderPassEncoderDraw(rp, 3, 1, 0, 0);
    wgpuRenderPassEncoderEnd(rp);
    wgpuRenderPassEncoderRelease(rp);
}

static void release_ui_snap_target(void) {
    if (G.ui_snap_blit_bg) { wgpuBindGroupRelease(G.ui_snap_blit_bg); G.ui_snap_blit_bg = NULL; }
    if (G.lens_bg)         { wgpuBindGroupRelease(G.lens_bg);         G.lens_bg = NULL; }
    if (G.ui_snap_view)    { wgpuTextureViewRelease(G.ui_snap_view);  G.ui_snap_view = NULL; }
    if (G.ui_snap_tex)     { wgpuTextureRelease(G.ui_snap_tex);       G.ui_snap_tex = NULL; }
}

static void ensure_ui_snap_target(void) {
    if (G.ui_snap_tex && G.ui_snap_view && G.ui_snap_blit_bg && G.lens_bg) return;
    if (!ensure_glass_base() || !ensure_kawase_resources()) return;
    release_ui_snap_target();
    uint32_t w = (uint32_t)G.width, h = (uint32_t)G.height;
    G.ui_snap_tex = make_rt_tex(w, h, G.surface_format, WGPUTextureUsage_CopyDst);
    if (!G.ui_snap_tex) { release_ui_snap_target(); return; }
    G.ui_snap_view = wgpuTextureCreateView(G.ui_snap_tex, NULL);
    if (!G.ui_snap_view) { release_ui_snap_target(); return; }
    {
        WGPUBindGroupEntry be[2] = { WGPU_BIND_GROUP_ENTRY_INIT, WGPU_BIND_GROUP_ENTRY_INIT };
        be[0].binding = 0; be[0].textureView = G.ui_snap_view;
        be[1].binding = 1; be[1].sampler = G.lin_sampler;
        WGPUBindGroupDescriptor bd = WGPU_BIND_GROUP_DESCRIPTOR_INIT;
        bd.layout = G.blit_bgl; bd.entryCount = 2; bd.entries = be;
        G.ui_snap_blit_bg = wgpuDeviceCreateBindGroup(G.device, &bd);
    }
    if (!G.ui_snap_blit_bg) { release_ui_snap_target(); return; }
    {
        WGPUBindGroupEntry ge[4] = {
            WGPU_BIND_GROUP_ENTRY_INIT, WGPU_BIND_GROUP_ENTRY_INIT,
            WGPU_BIND_GROUP_ENTRY_INIT, WGPU_BIND_GROUP_ENTRY_INIT
        };
        ge[0].binding = 0; ge[0].buffer = G.glass_ubo; ge[0].size = sizeof(GlassUniformsGPU);
        ge[1].binding = 1; ge[1].textureView = G.ui_snap_view;
        ge[2].binding = 2; ge[2].textureView = G.blur_view;
        ge[3].binding = 3; ge[3].sampler = G.lin_sampler;
        WGPUBindGroupDescriptor gd = WGPU_BIND_GROUP_DESCRIPTOR_INIT;
        gd.layout = G.glass_bgl; gd.entryCount = 4; gd.entries = ge;
        G.lens_bg = wgpuDeviceCreateBindGroup(G.device, &gd);
    }
    if (!G.lens_bg) { release_ui_snap_target(); return; }
}

#ifdef _WIN32
static int point_in_any_ui_bounds(float px, float py, float margin) {
    for (uint32_t i = 0; i < G.ui_cpu.rect_count; i++) {
        const VitroUiRect* r = &G.ui_cpu.rects[i];
        if (px >= r->x - margin && px <= r->x + r->w + margin &&
            py >= r->y - margin && py <= r->y + r->h + margin) {
            return 1;
        }
    }
    for (uint32_t i = 0; i < G.ui_cpu.glyph_count; i++) {
        const UiGlyphGPU* gl = &G.ui_cpu.glyphs[i];
        if (px >= gl->x - margin && px <= gl->x + gl->w + margin &&
            py >= gl->y - margin && py <= gl->y + gl->h + margin) {
            return 1;
        }
    }
    return 0;
}
#endif

/* Rank 1 fast path: when pill_count == 0, render cached static wallpaper + UI rects + UI glyphs
 * directly to swap_view in a single render pass (LoadOp_Clear), eliminating offscreen_tex,
 * CopyTextureToTexture, LoadOp_Load, and the redundant full-screen offscreen->swapchain blit. */
static void run_solid_direct_pass(
    WGPUCommandEncoder enc,
    WGPUTextureView swap_view,
    const UiStorageGPU* u
) {
    WGPURenderPassColorAttachment ca = WGPU_RENDER_PASS_COLOR_ATTACHMENT_INIT;
    ca.view = swap_view;
    ca.depthSlice = WGPU_DEPTH_SLICE_UNDEFINED;
    ca.loadOp = WGPULoadOp_Clear;
    ca.storeOp = WGPUStoreOp_Store;
    ca.clearValue = (WGPUColor){0.05, 0.05, 0.08, 1.0};
    WGPURenderPassDescriptor rpd = WGPU_RENDER_PASS_DESCRIPTOR_INIT;
    rpd.colorAttachmentCount = 1;
    rpd.colorAttachments = &ca;
    WGPURenderPassEncoder rp = wgpuCommandEncoderBeginRenderPass(enc, &rpd);

    /* 1. Draw cached static wallpaper directly into swapchain in the same pass */
    if (G.blit_pipe && G.blit_bg) {
        wgpuRenderPassEncoderSetPipeline(rp, G.blit_pipe);
        wgpuRenderPassEncoderSetBindGroup(rp, 0, G.blit_bg, 0, NULL);
        wgpuRenderPassEncoderDraw(rp, 3, 1, 0, 0);
    }

    /* 2. Instanced UI rects directly on swapchain */
    if (u->rect_count > 0) {
        wgpuRenderPassEncoderSetPipeline(rp, G.ui_rect_pipe);
        wgpuRenderPassEncoderSetBindGroup(rp, 0, G.ui_bg, 0, NULL);
        wgpuRenderPassEncoderDraw(rp, 6, u->rect_count, 0, 0);
    }

    /* 3. Instanced UI glyphs directly on swapchain */
    if (u->glyph_count > 0) {
        wgpuRenderPassEncoderSetPipeline(rp, G.ui_glyph_pipe);
        wgpuRenderPassEncoderSetBindGroup(rp, 0, G.ui_bg, 0, NULL);
        wgpuRenderPassEncoderDraw(rp, 6, u->glyph_count, 0, 0);
    }

    wgpuRenderPassEncoderEnd(rp);
    wgpuRenderPassEncoderRelease(rp);
}

static void run_composite_pass_ex(
    WGPUCommandEncoder enc,
    WGPUTextureView target,
    const GlassUniformsGPU* g,
    const UiStorageGPU* u,
    int use_scissor,
    uint32_t sx, uint32_t sy, uint32_t sw, uint32_t sh
) {
    int any_lens_active = 0;
    int has_standalone = 0;
    int has_lens = 0;
    for (uint32_t i = 0; i < g->pill_count; i++) {
        int gid = g->pills[i].group_id;
        if (gid == 0) has_standalone = 1;
        if (gid == 2) {
            has_lens = 1;
            if (g->pills[i].press_amount > 0.01f) {
                if (!use_scissor) {
                    any_lens_active = 1;
                } else {
                    float px0, py0, px1, py1;
                    pill_bounds(&g->pills[i], &px0, &py0, &px1, &py1);
                    if (rects_overlap(px0, py0, px1, py1, (float)sx, (float)sy, (float)(sx + sw), (float)(sy + sh))) {
                        any_lens_active = 1;
                    }
                }
            }
        }
    }

    int can_glass_bg = 0;
    int can_glass_inst = 0;
    int can_glass_grp = 0;
    int can_glass_lens = 0;
    if (g->pill_count > 0) {
        if (has_standalone || g->group_cluster_count > 0 || has_lens) {
            can_glass_bg = ensure_glass_bg();
        }
        if (has_standalone) {
            can_glass_inst = ensure_glass_inst_pipe();
        }
        if (g->group_cluster_count > 0) {
            can_glass_grp = ensure_glass_grp_pipe();
        }
        if (has_lens) {
            can_glass_lens = ensure_glass_lens_pipe();
        }
    }

    int use_lens_2pass = 0;
    if (any_lens_active && can_glass_lens && g_render_mode != VITRO_RENDER_MODE_GLASS_LIGHT) {
        ensure_ui_snap_target();
        if (G.ui_snap_tex && G.ui_snap_view && G.ui_snap_blit_bg && G.lens_bg) {
            use_lens_2pass = 1;
        }
    }

    uint32_t snap_x = use_scissor ? sx : 0u;
    uint32_t snap_y = use_scissor ? sy : 0u;
    uint32_t snap_w = use_scissor ? sw : (uint32_t)G.width;
    uint32_t snap_h = use_scissor ? sh : (uint32_t)G.height;
    if (use_lens_2pass && use_scissor) {
        compute_lens_snap_rect(g, sx, sy, sw, sh, &snap_x, &snap_y, &snap_w, &snap_h);
    }

    WGPUTextureView base_target = use_lens_2pass ? G.ui_snap_view : target;
    WGPUTexture base_tex = use_lens_2pass ? G.ui_snap_tex : (base_target == G.offscreen_view ? G.offscreen_tex : NULL);

    int use_copy_blit = (base_tex != NULL && G.scene_tex != NULL);
    if (use_copy_blit) {
        WGPUTexelCopyTextureInfo src_t = WGPU_TEXEL_COPY_TEXTURE_INFO_INIT;
        src_t.texture = G.scene_tex;
        src_t.origin = (WGPUOrigin3D){ snap_x, snap_y, 0u };
        WGPUTexelCopyTextureInfo dst_t = WGPU_TEXEL_COPY_TEXTURE_INFO_INIT;
        dst_t.texture = base_tex;
        dst_t.origin = (WGPUOrigin3D){ snap_x, snap_y, 0u };
        WGPUExtent3D ext = { snap_w, snap_h, 1u };
        wgpuCommandEncoderCopyTextureToTexture(enc, &src_t, &dst_t, &ext);
    }

    WGPURenderPassColorAttachment ca = WGPU_RENDER_PASS_COLOR_ATTACHMENT_INIT;
    ca.view = base_target;
    ca.depthSlice = WGPU_DEPTH_SLICE_UNDEFINED;
    ca.loadOp = (use_scissor || use_copy_blit) ? WGPULoadOp_Load : WGPULoadOp_Clear;
    ca.storeOp = WGPUStoreOp_Store;
    ca.clearValue = (WGPUColor){0.05, 0.05, 0.08, 1.0};
    WGPURenderPassDescriptor rpd = WGPU_RENDER_PASS_DESCRIPTOR_INIT;
    rpd.colorAttachmentCount = 1; rpd.colorAttachments = &ca;
    WGPURenderPassEncoder rp = wgpuCommandEncoderBeginRenderPass(enc, &rpd);

    if (use_scissor) {
        wgpuRenderPassEncoderSetScissorRect(rp, snap_x, snap_y, snap_w, snap_h);
    }

    /* 1. Blit cached T_scene (skipped when CopyTextureToTexture already populated target) */
    if (!use_copy_blit) {
        wgpuRenderPassEncoderSetPipeline(rp, G.blit_pipe);
        wgpuRenderPassEncoderSetBindGroup(rp, 0, G.blit_bg, 0, NULL);
        wgpuRenderPassEncoderDraw(rp, 3, 1, 0, 0);
    }

    /* 2. Instanced standalone glass pills (skip if 0 standalone pills) */
    if (has_standalone && g->pill_count > 0 && can_glass_inst && can_glass_bg) {
        wgpuRenderPassEncoderSetPipeline(rp, G.glass_inst_pipe);
        wgpuRenderPassEncoderSetBindGroup(rp, 0, G.glass_bg, 0, NULL);
        wgpuRenderPassEncoderDraw(rp, 6, g->pill_count, 0, 0);
    }

    /* 3. Joinable smooth-min clusters (skip if 0 active clusters) */
    if (g->group_cluster_count > 0 && can_glass_grp && can_glass_bg) {
        wgpuRenderPassEncoderSetPipeline(rp, G.glass_grp_pipe);
        wgpuRenderPassEncoderSetBindGroup(rp, 0, G.glass_bg, 0, NULL);
        wgpuRenderPassEncoderDraw(rp, 6, g->group_cluster_count, 0, 0);
    }

    /* 4. Instanced UI rects */
    if (u->rect_count > 0) {
        wgpuRenderPassEncoderSetPipeline(rp, G.ui_rect_pipe);
        wgpuRenderPassEncoderSetBindGroup(rp, 0, G.ui_bg, 0, NULL);
        wgpuRenderPassEncoderDraw(rp, 6, u->rect_count, 0, 0);
    }

    /* 5. Instanced UI glyphs */
    if (u->glyph_count > 0) {
        wgpuRenderPassEncoderSetPipeline(rp, G.ui_glyph_pipe);
        wgpuRenderPassEncoderSetBindGroup(rp, 0, G.ui_bg, 0, NULL);
        wgpuRenderPassEncoderDraw(rp, 6, u->glyph_count, 0, 0);
    }

    if (!use_lens_2pass) {
        if (has_lens && g->pill_count > 0 && can_glass_lens && can_glass_bg) {
            wgpuRenderPassEncoderSetPipeline(rp, G.glass_lens_pipe);
            wgpuRenderPassEncoderSetBindGroup(rp, 0, G.glass_bg, 0, NULL);
            wgpuRenderPassEncoderDraw(rp, 6, g->pill_count, 0, 0);
        }
        wgpuRenderPassEncoderEnd(rp);
        wgpuRenderPassEncoderRelease(rp);
        return;
    }

    wgpuRenderPassEncoderEnd(rp);
    wgpuRenderPassEncoderRelease(rp);

    /* Pass 2 (scissored when use_scissor is set): Blit fresh UI snapshot -> draw LiquidLens sampling ui_snap_view */
    WGPURenderPassColorAttachment ca2 = WGPU_RENDER_PASS_COLOR_ATTACHMENT_INIT;
    ca2.view = target;
    ca2.depthSlice = WGPU_DEPTH_SLICE_UNDEFINED;
    ca2.loadOp = use_scissor ? WGPULoadOp_Load : WGPULoadOp_Clear;
    ca2.storeOp = WGPUStoreOp_Store;
    ca2.clearValue = (WGPUColor){0.05, 0.05, 0.08, 1.0};
    WGPURenderPassDescriptor rpd2 = WGPU_RENDER_PASS_DESCRIPTOR_INIT;
    rpd2.colorAttachmentCount = 1; rpd2.colorAttachments = &ca2;
    WGPURenderPassEncoder rp2 = wgpuCommandEncoderBeginRenderPass(enc, &rpd2);

    if (use_scissor) {
        wgpuRenderPassEncoderSetScissorRect(rp2, sx, sy, sw, sh);
    }

    wgpuRenderPassEncoderSetPipeline(rp2, G.blit_pipe);
    wgpuRenderPassEncoderSetBindGroup(rp2, 0, G.ui_snap_blit_bg, 0, NULL);
    wgpuRenderPassEncoderDraw(rp2, 3, 1, 0, 0);

    if (has_lens && g->pill_count > 0 && can_glass_lens && G.lens_bg) {
        wgpuRenderPassEncoderSetPipeline(rp2, G.glass_lens_pipe);
        wgpuRenderPassEncoderSetBindGroup(rp2, 0, G.lens_bg, 0, NULL);
        wgpuRenderPassEncoderDraw(rp2, 6, g->pill_count, 0, 0);
    }

    wgpuRenderPassEncoderEnd(rp2);
    wgpuRenderPassEncoderRelease(rp2);
}

static void run_composite_pass(WGPUCommandEncoder enc, WGPUTextureView target) {
    run_composite_pass_ex(enc, target, &G.glass_cpu, &G.ui_cpu, 0, 0, 0, (uint32_t)G.width, (uint32_t)G.height);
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
    h = fnv1a_bytes(h, &G.width, sizeof(G.width));
    h = fnv1a_bytes(h, &G.height, sizeof(G.height));
    h = fnv1a_bytes(h, &G.wallpaper_id, sizeof(G.wallpaper_id));
    h = fnv1a_bytes(h, &G.wp_fade_t, sizeof(G.wp_fade_t));
    h = fnv1a_bytes(h, &g_render_mode, sizeof(g_render_mode));
    h = fnv1a_bytes(h, &G.glass_cpu.pill_count, sizeof(G.glass_cpu.pill_count));
    if (G.glass_cpu.pill_count > 0) {
        h = fnv1a_bytes(h, G.glass_cpu.pills, (size_t)G.glass_cpu.pill_count * sizeof(VitroGlassPill));
    }
    h = fnv1a_bytes(h, &G.ui_cpu.rect_count, sizeof(G.ui_cpu.rect_count));
    if (G.ui_cpu.rect_count > 0) {
        h = fnv1a_bytes(h, G.ui_cpu.rects, (size_t)G.ui_cpu.rect_count * sizeof(VitroUiRect));
    }
    h = fnv1a_bytes(h, &G.ui_cpu.glyph_count, sizeof(G.ui_cpu.glyph_count));
    if (G.ui_cpu.glyph_count > 0) {
        h = fnv1a_bytes(h, G.ui_cpu.glyphs, (size_t)G.ui_cpu.glyph_count * sizeof(UiGlyphGPU));
    }
    return h;
}

static double pace_frame_for_fps_cap(int32_t eff_fps, double work_end) {
    if (G.headless || eff_fps <= 0 || G.last_present_time <= 0.0) {
        return 0.0;
    }
    double target_sec = 1.0 / (double)eff_fps;
    double deadline = G.last_present_time + target_sec;
    double rem = deadline - work_end;
    if (rem <= 0.0005) {
        return 0.0;
    }
#ifdef _WIN32
    if (rem > 0.002) {
        DWORD wait_ms = (DWORD)((rem - 0.001) * 1000.0);
        if (wait_ms > 0) {
            MsgWaitForMultipleObjects(0, NULL, FALSE, wait_ms, QS_ALLINPUT);
        }
    }
    while (now_sec() < deadline) {
        MSG msg;
        if (PeekMessageA(&msg, NULL, 0, 0, PM_NOREMOVE)) {
            break;
        }
        Sleep(0);
    }
#else
    struct timespec req;
    req.tv_sec = (time_t)rem;
    req.tv_nsec = (long)((rem - (double)req.tv_sec) * 1e9);
    if (req.tv_nsec < 0) req.tv_nsec = 0;
    nanosleep(&req, NULL);
#endif
    double after = now_sec();
    return (after > work_end) ? ((after - work_end) * 1000.0) : 0.0;
}

void vitro_host_render_frame(int32_t scene_dirty, VitroFrameStats* out_stats) {
    double t0 = now_sec();
    if (G.wp_scene_dirty) {
        scene_dirty = 1;
        G.wp_scene_dirty = 0;
    }

    const int32_t active_mode = g_render_mode;
    const int32_t active_fps_cap = g_fps_cap;
    const int32_t eff_fps_cap = compute_effective_fps_cap_c(active_mode, active_fps_cap);
    const int force_no_glass = (active_mode == VITRO_RENDER_MODE_SOLID_FAST || active_mode == VITRO_RENDER_MODE_SAVER);

    if (force_no_glass) {
        G.glass_cpu.pill_count = 0;
        G.glass_cpu.group_cluster_count = 0;
    } else if (active_mode == VITRO_RENDER_MODE_GLASS_LIGHT) {
        for (uint32_t i = 0; i < G.glass_cpu.pill_count; i++) {
            G.glass_cpu.pills[i].dispersion = 0.0f;
        }
    }

    const int is_solid_frame = (G.glass_cpu.pill_count == 0);
    const int32_t active_pill_count = (int32_t)G.glass_cpu.pill_count;
    const uint32_t settled_target = (is_solid_frame || active_mode == VITRO_RENDER_MODE_SAVER) ? 1u : 3u;
    int32_t blur_passes_ran = 0;

    uint64_t fhash = compute_frame_damage_hash();
    if (!G.headless && !scene_dirty && !G.force_redraw &&
        fhash == G.last_frame_hash && G.settled_presents >= settled_target) {
#ifdef _WIN32
        if (is_solid_frame || active_mode == VITRO_RENDER_MODE_SAVER) {
            /* Rank 2: true event-driven sleep (INFINITE) with background WM_MOUSEMOVE filtering
             * outside all submitted UI bounds when idle in Solid / Saver mode. */
            for (;;) {
                MsgWaitForMultipleObjectsEx(0, NULL, INFINITE, QS_ALLINPUT, MWMO_INPUTAVAILABLE);
                MSG msg;
                if (!PeekMessageA(&msg, NULL, 0, 0, PM_NOREMOVE)) {
                    break;
                }
                if (msg.message == WM_MOUSEMOVE &&
                    msg.hwnd == G.hwnd &&
                    !G.pending_input.mouse_down &&
                    G.ui_cpu.rect_count > 0) {
                    float nx = (float)GET_X_LPARAM(msg.lParam);
                    float ny = (float)GET_Y_LPARAM(msg.lParam);
                    if (!point_in_any_ui_bounds(G.pending_input.mouse_x, G.pending_input.mouse_y, 8.0f) &&
                        !point_in_any_ui_bounds(nx, ny, 8.0f)) {
                        PeekMessageA(&msg, NULL, WM_MOUSEMOVE, WM_MOUSEMOVE, PM_REMOVE);
                        G.pending_input.mouse_x = nx;
                        G.pending_input.mouse_y = ny;
                        continue;
                    }
                }
                break;
            }
        } else {
            MsgWaitForMultipleObjects(0, NULL, FALSE, 50, QS_ALLINPUT);
        }
#endif
        G.last_frame_skipped = 1;
        G.last_present_time = now_sec();
        if (out_stats) {
            out_stats->cpu_ms = 0.0f;
            out_stats->gpu_submit_ms = 0.0f;
            out_stats->scene_rebuilt = -1; /* -1 = idle frame skipped (0 GPU passes) */
            out_stats->backend_id = G.backend_id;
            out_stats->render_mode = active_mode;
            out_stats->fps_cap = active_fps_cap;
            out_stats->effective_fps_cap = eff_fps_cap;
            out_stats->blur_passes = 0;
            out_stats->pill_count = active_pill_count;
            out_stats->paced_wait_ms = 0.0f;
        }
        return;
    }

    WGPUTextureView swap_view = NULL;
    WGPUTexture surf_tex = NULL;
    int acquired_surface = 0;
    (void)surf_tex; (void)acquired_surface; (void)swap_view;

#ifdef _WIN32
    if (!G.headless && G.surface) {
        WGPUSurfaceTexture st = {0};
        wgpuSurfaceGetCurrentTexture(G.surface, &st);
        if (st.status == WGPUSurfaceGetCurrentTextureStatus_Outdated ||
            st.status == WGPUSurfaceGetCurrentTextureStatus_Lost) {
            configure_surface();
            wgpuSurfaceGetCurrentTexture(G.surface, &st);
        }
        if ((st.status == WGPUSurfaceGetCurrentTextureStatus_SuccessOptimal ||
             st.status == WGPUSurfaceGetCurrentTextureStatus_SuccessSuboptimal) && st.texture) {
            surf_tex = st.texture;
            swap_view = wgpuTextureCreateView(surf_tex, NULL);
            acquired_surface = 1;
        }
    }
#endif

    const int use_solid_direct = (!G.headless && is_solid_frame && acquired_surface && swap_view != NULL);

    int any_lens_active = 0;
    int skip_composite = 0;
    int use_partial = 0;
    DamageRect dmg_rects[2] = { {0}, {0} };
    int dmg_count = 0;

    if (!use_solid_direct) {
        for (uint32_t i = 0; i < G.glass_cpu.pill_count; i++) {
            if (G.glass_cpu.pills[i].group_id == 2 && G.glass_cpu.pills[i].press_amount > 0.01f) {
                any_lens_active = 1;
                break;
            }
        }

        if (G.comp_cache_valid && !scene_dirty && !G.force_redraw) {
            int dmg = compute_damage_rects(dmg_rects, &dmg_count);
            if (dmg == 1 && dmg_count > 0) {
                use_partial = 1;
            } else if (dmg == -1 && !G.headless) {
                skip_composite = 1;
            }
        } else {
            uint32_t tx_cnt = 0, ty_cnt = 0;
            build_current_tile_hashes(&tx_cnt, &ty_cnt);
        }
    }

    if (fhash != G.last_frame_hash || scene_dirty || G.force_redraw) {
        G.last_frame_hash = fhash;
        G.settled_presents = 0;
        G.force_redraw = 0;
    }

    if (use_solid_direct) {
        upload_batches(&G.glass_cpu, &G.ui_cpu);
    } else if (use_partial) {
        float batch_rects[2][4];
        for (int k = 0; k < dmg_count; k++) {
            uint32_t sx = dmg_rects[k].x, sy = dmg_rects[k].y;
            uint32_t sw = dmg_rects[k].w, sh = dmg_rects[k].h;
            if (any_lens_active) {
                compute_lens_snap_rect(&G.glass_cpu, dmg_rects[k].x, dmg_rects[k].y, dmg_rects[k].w, dmg_rects[k].h,
                                       &sx, &sy, &sw, &sh);
            }
            batch_rects[k][0] = (float)sx;
            batch_rects[k][1] = (float)sy;
            batch_rects[k][2] = (float)(sx + sw);
            batch_rects[k][3] = (float)(sy + sh);
        }
        build_dirty_batches_multi(batch_rects, dmg_count);
        upload_batches(&G.dirty_glass_cpu, &G.dirty_ui_cpu);
    } else if (!skip_composite) {
        upload_batches(&G.glass_cpu, &G.ui_cpu);
    }

    WGPUCommandEncoderDescriptor ced = WGPU_COMMAND_ENCODER_DESCRIPTOR_INIT;
    WGPUCommandEncoder enc = wgpuDeviceCreateCommandEncoder(G.device, &ced);

    if (scene_dirty) {
        run_fs_pass(enc, G.scene_view, G.scene_pipe, G.scene_bg, WGPULoadOp_Clear);
        if (!is_solid_frame && ensure_kawase_resources()) {
            if (active_mode == VITRO_RENDER_MODE_GLASS_LIGHT) {
                run_fs_pass(enc, G.half_view, G.kawase_pipe, G.down1_bg, WGPULoadOp_Clear);
                run_fs_pass(enc, G.blur_view, G.kawase_pipe, G.up2_bg,   WGPULoadOp_Clear);
                blur_passes_ran = 2;
            } else {
                run_fs_pass(enc, G.half_view, G.kawase_pipe, G.down1_bg, WGPULoadOp_Clear);
                run_fs_pass(enc, G.qtr_view,  G.kawase_pipe, G.down2_bg, WGPULoadOp_Clear);
                run_fs_pass(enc, G.half_view, G.kawase_pipe, G.up1_bg,   WGPULoadOp_Clear);
                run_fs_pass(enc, G.blur_view, G.kawase_pipe, G.up2_bg,   WGPULoadOp_Clear);
                blur_passes_ran = 4;
            }
            G.blur_dirty = 0;
        } else {
            G.blur_dirty = 1;
        }
    } else if (G.blur_dirty && !is_solid_frame && ensure_kawase_resources()) {
        if (active_mode == VITRO_RENDER_MODE_GLASS_LIGHT) {
            run_fs_pass(enc, G.half_view, G.kawase_pipe, G.down1_bg, WGPULoadOp_Clear);
            run_fs_pass(enc, G.blur_view, G.kawase_pipe, G.up2_bg,   WGPULoadOp_Clear);
            blur_passes_ran = 2;
        } else {
            run_fs_pass(enc, G.half_view, G.kawase_pipe, G.down1_bg, WGPULoadOp_Clear);
            run_fs_pass(enc, G.qtr_view,  G.kawase_pipe, G.down2_bg, WGPULoadOp_Clear);
            run_fs_pass(enc, G.half_view, G.kawase_pipe, G.up1_bg,   WGPULoadOp_Clear);
            run_fs_pass(enc, G.blur_view, G.kawase_pipe, G.up2_bg,   WGPULoadOp_Clear);
            blur_passes_ran = 4;
        }
        G.blur_dirty = 0;
    }

    if (use_solid_direct) {
        /* Rank 1: direct-to-swapchain solid fast path (single render pass, zero offscreen copy/blit) */
        run_solid_direct_pass(enc, swap_view, &G.ui_cpu);
    } else if (ensure_offscreen_target()) {
        /* Glass / headless path: lazily-allocated persistent offscreen_view compositor */
        if (use_partial) {
            for (int k = 0; k < dmg_count; k++) {
                run_composite_pass_ex(enc, G.offscreen_view, &G.dirty_glass_cpu, &G.dirty_ui_cpu, 1,
                                      dmg_rects[k].x, dmg_rects[k].y, dmg_rects[k].w, dmg_rects[k].h);
            }
        } else if (!skip_composite) {
            run_composite_pass_ex(enc, G.offscreen_view, &G.glass_cpu, &G.ui_cpu, 0, 0, 0, (uint32_t)G.width, (uint32_t)G.height);
        }

#ifdef _WIN32
        if (acquired_surface && swap_view && G.offscreen_blit_bg) {
            run_fs_pass(enc, swap_view, G.blit_pipe, G.offscreen_blit_bg, WGPULoadOp_Clear);
        }
#endif
    }

    WGPUCommandBufferDescriptor cbd = WGPU_COMMAND_BUFFER_DESCRIPTOR_INIT;
    WGPUCommandBuffer cb = wgpuCommandEncoderFinish(enc, &cbd);
    double ts0 = now_sec();
    wgpuQueueSubmit(G.queue, 1, &cb);
    if (G.headless) {
        wgpuDevicePoll(G.device, 1, NULL);
    }
    double ts1 = now_sec();

#ifdef _WIN32
    if (acquired_surface) {
        wgpuSurfacePresent(G.surface);
        wgpuTextureViewRelease(swap_view);
        wgpuTextureRelease(surf_tex);
    }
#endif
    wgpuCommandBufferRelease(cb);
    wgpuCommandEncoderRelease(enc);

    if (use_solid_direct) {
        G.comp_cache_valid = 0;
        G.prev_any_lens_active = 0;
    } else {
        /* Snapshot tile hashes for next frame's order-preserving spatial damage diff */
        if (!skip_composite && G.tile_count > 0) {
            memcpy(G.prev_tile_hash, G.tile_hash, (size_t)G.tile_count * sizeof(uint64_t));
        }
        G.prev_any_lens_active = any_lens_active;
        G.comp_cache_valid = 1;
    }

    if (G.settled_presents < settled_target) {
        G.settled_presents++;
    }

    double t1 = now_sec();
    double paced_ms = pace_frame_for_fps_cap(eff_fps_cap, t1);
    G.last_present_time = now_sec();
    if (out_stats) {
        out_stats->cpu_ms = (float)((t1 - t0) * 1000.0);
        out_stats->gpu_submit_ms = (float)((ts1 - ts0) * 1000.0);
        out_stats->scene_rebuilt = scene_dirty ? 1 : (use_partial ? 2 : 0);
        out_stats->backend_id = G.backend_id;
        out_stats->render_mode = active_mode;
        out_stats->fps_cap = active_fps_cap;
        out_stats->effective_fps_cap = eff_fps_cap;
        out_stats->blur_passes = blur_passes_ran;
        out_stats->pill_count = active_pill_count;
        out_stats->paced_wait_ms = (float)paced_ms;
    }
}

static void profile_passes_internal(
    const GlassUniformsGPU* g,
    const UiStorageGPU* u,
    int use_scissor,
    uint32_t sx, uint32_t sy, uint32_t sw, uint32_t sh,
    float* out_blit_ms, float* out_glass_ms, float* out_ui_ms, float* out_glyph_ms
) {
    if (!G.device || !ensure_offscreen_target()) return;
    int has_standalone = 0, has_lens = 0;
    for (uint32_t i = 0; i < g->pill_count; i++) {
        if (g->pills[i].group_id == 0) has_standalone = 1;
        if (g->pills[i].group_id == 2) has_lens = 1;
    }
    int can_glass_bg = 0, can_glass_inst = 0, can_glass_grp = 0, can_glass_lens = 0;
    if (g->pill_count > 0) {
        if (has_standalone || g->group_cluster_count > 0 || has_lens) can_glass_bg = ensure_glass_bg();
        if (has_standalone) can_glass_inst = ensure_glass_inst_pipe();
        if (g->group_cluster_count > 0) can_glass_grp = ensure_glass_grp_pipe();
        if (has_lens) can_glass_lens = ensure_glass_lens_pipe();
    }
    const int N = 6;
    float acc_blit = 0.0f, acc_glass = 0.0f, acc_ui = 0.0f, acc_glyph = 0.0f;
    for (int stage = 0; stage < 4; stage++) {
        double sum = 0.0;
        for (int it = 0; it < N; it++) {
            double t0 = now_sec();
            WGPUCommandEncoderDescriptor ced = WGPU_COMMAND_ENCODER_DESCRIPTOR_INIT;
            WGPUCommandEncoder enc = wgpuDeviceCreateCommandEncoder(G.device, &ced);
            int use_copy_blit = (stage == 0 && G.scene_tex && G.offscreen_tex);
            if (use_copy_blit) {
                WGPUTexelCopyTextureInfo src_t = WGPU_TEXEL_COPY_TEXTURE_INFO_INIT;
                src_t.texture = G.scene_tex;
                src_t.origin = (WGPUOrigin3D){ use_scissor ? sx : 0u, use_scissor ? sy : 0u, 0u };
                WGPUTexelCopyTextureInfo dst_t = WGPU_TEXEL_COPY_TEXTURE_INFO_INIT;
                dst_t.texture = G.offscreen_tex;
                dst_t.origin = (WGPUOrigin3D){ use_scissor ? sx : 0u, use_scissor ? sy : 0u, 0u };
                WGPUExtent3D ext = { use_scissor ? sw : (uint32_t)G.width, use_scissor ? sh : (uint32_t)G.height, 1u };
                wgpuCommandEncoderCopyTextureToTexture(enc, &src_t, &dst_t, &ext);
            } else {
            WGPURenderPassColorAttachment ca = WGPU_RENDER_PASS_COLOR_ATTACHMENT_INIT;
            ca.view = G.offscreen_view;
            ca.depthSlice = WGPU_DEPTH_SLICE_UNDEFINED;
            ca.loadOp = (stage == 0 && !use_scissor) ? WGPULoadOp_Clear : WGPULoadOp_Load;
            ca.storeOp = WGPUStoreOp_Store;
            ca.clearValue = (WGPUColor){0.05, 0.05, 0.08, 1.0};
            WGPURenderPassDescriptor rpd = WGPU_RENDER_PASS_DESCRIPTOR_INIT;
            rpd.colorAttachmentCount = 1; rpd.colorAttachments = &ca;
            WGPURenderPassEncoder rp = wgpuCommandEncoderBeginRenderPass(enc, &rpd);
            if (use_scissor) {
                wgpuRenderPassEncoderSetScissorRect(rp, sx, sy, sw, sh);
            }
            if (stage == 0) {
                wgpuRenderPassEncoderSetPipeline(rp, G.blit_pipe);
                wgpuRenderPassEncoderSetBindGroup(rp, 0, G.blit_bg, 0, NULL);
                wgpuRenderPassEncoderDraw(rp, 3, 1, 0, 0);
            } else if (stage == 1) {
                if (has_standalone && g->pill_count > 0 && can_glass_inst && can_glass_bg) {
                    wgpuRenderPassEncoderSetPipeline(rp, G.glass_inst_pipe);
                    wgpuRenderPassEncoderSetBindGroup(rp, 0, G.glass_bg, 0, NULL);
                    wgpuRenderPassEncoderDraw(rp, 6, g->pill_count, 0, 0);
                }
                if (g->group_cluster_count > 0 && can_glass_grp && can_glass_bg) {
                    wgpuRenderPassEncoderSetPipeline(rp, G.glass_grp_pipe);
                    wgpuRenderPassEncoderSetBindGroup(rp, 0, G.glass_bg, 0, NULL);
                    wgpuRenderPassEncoderDraw(rp, 6, g->group_cluster_count, 0, 0);
                }
                if (has_lens && g->pill_count > 0 && can_glass_lens && can_glass_bg) {
                    wgpuRenderPassEncoderSetPipeline(rp, G.glass_lens_pipe);
                    wgpuRenderPassEncoderSetBindGroup(rp, 0, G.glass_bg, 0, NULL);
                    wgpuRenderPassEncoderDraw(rp, 6, g->pill_count, 0, 0);
                }
            } else if (stage == 2) {
                if (u->rect_count > 0) {
                    wgpuRenderPassEncoderSetPipeline(rp, G.ui_rect_pipe);
                    wgpuRenderPassEncoderSetBindGroup(rp, 0, G.ui_bg, 0, NULL);
                    wgpuRenderPassEncoderDraw(rp, 6, u->rect_count, 0, 0);
                }
            } else {
                if (u->glyph_count > 0) {
                    wgpuRenderPassEncoderSetPipeline(rp, G.ui_glyph_pipe);
                    wgpuRenderPassEncoderSetBindGroup(rp, 0, G.ui_bg, 0, NULL);
                    wgpuRenderPassEncoderDraw(rp, 6, u->glyph_count, 0, 0);
                }
            }
            wgpuRenderPassEncoderEnd(rp);
            wgpuRenderPassEncoderRelease(rp);
            }
            WGPUCommandBufferDescriptor cbd = WGPU_COMMAND_BUFFER_DESCRIPTOR_INIT;
            WGPUCommandBuffer cb = wgpuCommandEncoderFinish(enc, &cbd);
            wgpuQueueSubmit(G.queue, 1, &cb);
            wgpuDevicePoll(G.device, 1, NULL);
            wgpuCommandBufferRelease(cb);
            wgpuCommandEncoderRelease(enc);
            double t1 = now_sec();
            if (it > 0) sum += (t1 - t0) * 1000.0;
        }
        float avg = (float)(sum / (double)(N - 1));
        if (stage == 0) acc_blit = avg;
        else if (stage == 1) acc_glass = avg;
        else if (stage == 2) acc_ui = avg;
        else acc_glyph = avg;
    }
    if (out_blit_ms)  *out_blit_ms  = acc_blit;
    if (out_glass_ms) *out_glass_ms = acc_glass;
    if (out_ui_ms)    *out_ui_ms    = acc_ui;
    if (out_glyph_ms) *out_glyph_ms = acc_glyph;
}

void vitro_host_profile_passes(float* out_blit_ms, float* out_glass_ms, float* out_ui_ms, float* out_glyph_ms) {
    upload_batches(&G.glass_cpu, &G.ui_cpu);
    profile_passes_internal(&G.glass_cpu, &G.ui_cpu, 0, 0, 0, (uint32_t)G.width, (uint32_t)G.height,
                            out_blit_ms, out_glass_ms, out_ui_ms, out_glyph_ms);
}

void vitro_host_profile_damage_passes(
    float dx, float dy, float dw, float dh,
    float* out_blit_ms, float* out_glass_ms, float* out_ui_ms, float* out_glyph_ms
) {
    float x0 = dx < 0.0f ? 0.0f : dx;
    float y0 = dy < 0.0f ? 0.0f : dy;
    float x1 = (dx + dw) > (float)G.width  ? (float)G.width  : (dx + dw);
    float y1 = (dy + dh) > (float)G.height ? (float)G.height : (dy + dh);
    uint32_t sx = (uint32_t)floorf(x0);
    uint32_t sy = (uint32_t)floorf(y0);
    uint32_t sw = (uint32_t)ceilf(x1) > sx ? (uint32_t)ceilf(x1) - sx : 1u;
    uint32_t sh = (uint32_t)ceilf(y1) > sy ? (uint32_t)ceilf(y1) - sy : 1u;
    build_dirty_batches(x0, y0, x1, y1);
    upload_batches(&G.dirty_glass_cpu, &G.dirty_ui_cpu);
    profile_passes_internal(&G.dirty_glass_cpu, &G.dirty_ui_cpu, 1, sx, sy, sw, sh,
                            out_blit_ms, out_glass_ms, out_ui_ms, out_glyph_ms);
}

int32_t vitro_host_save_png(const char* path) {
    if (!path || !path[0] || !G.device) return -1;
    if (!ensure_offscreen_target()) return -1;

    prepare_uniforms_and_group_bbox();

    if (!G.headless) {
        WGPUCommandEncoderDescriptor ced = WGPU_COMMAND_ENCODER_DESCRIPTOR_INIT;
        WGPUCommandEncoder enc = wgpuDeviceCreateCommandEncoder(G.device, &ced);
        run_composite_pass(enc, G.offscreen_view);
        WGPUCommandBufferDescriptor cbd = WGPU_COMMAND_BUFFER_DESCRIPTOR_INIT;
        WGPUCommandBuffer cb = wgpuCommandEncoderFinish(enc, &cbd);
        wgpuQueueSubmit(G.queue, 1, &cb);
        wgpuCommandBufferRelease(cb);
        wgpuCommandEncoderRelease(enc);
    }

    uint32_t w = (uint32_t)G.width, h = (uint32_t)G.height;
    uint32_t unpadded = w * 4;
    uint32_t padded = (unpadded + 255u) & ~255u;
    uint64_t buf_size = (uint64_t)padded * (uint64_t)h;

    WGPUBuffer readback = make_buf((size_t)buf_size, WGPUBufferUsage_CopyDst | WGPUBufferUsage_MapRead);
    if (!readback) return -8;

    WGPUCommandEncoderDescriptor ced = WGPU_COMMAND_ENCODER_DESCRIPTOR_INIT;
    WGPUCommandEncoder enc = wgpuDeviceCreateCommandEncoder(G.device, &ced);
    WGPUTexelCopyTextureInfo src = WGPU_TEXEL_COPY_TEXTURE_INFO_INIT;
    src.texture = G.offscreen_tex;
    WGPUTexelCopyBufferInfo dst = WGPU_TEXEL_COPY_BUFFER_INFO_INIT;
    dst.buffer = readback;
    dst.layout.bytesPerRow = padded;
    dst.layout.rowsPerImage = h;
    WGPUExtent3D ext = { w, h, 1 };
    wgpuCommandEncoderCopyTextureToBuffer(enc, &src, &dst, &ext);
    WGPUCommandBufferDescriptor cbd = WGPU_COMMAND_BUFFER_DESCRIPTOR_INIT;
    WGPUCommandBuffer cb = wgpuCommandEncoderFinish(enc, &cbd);
    wgpuQueueSubmit(G.queue, 1, &cb);
    wgpuCommandBufferRelease(cb);
    wgpuCommandEncoderRelease(enc);

    MapReq mreq = {0};
    WGPUBufferMapCallbackInfo mcb = WGPU_BUFFER_MAP_CALLBACK_INFO_INIT;
    mcb.mode = WGPUCallbackMode_AllowSpontaneous;
    mcb.callback = on_buffer_mapped;
    mcb.userdata1 = &mreq;
    wgpuBufferMapAsync(readback, WGPUMapMode_Read, 0, buf_size, mcb);

    int iter = 0;
    while (!mreq.done && iter < 4000) {
        wgpuDevicePoll(G.device, 1, NULL);
        wgpuInstanceProcessEvents(G.instance);
        iter++;
    }
    if (!mreq.done || mreq.status != WGPUMapAsyncStatus_Success) {
        wgpuBufferRelease(readback);
        return -2;
    }

    const uint8_t* mapped = (const uint8_t*)wgpuBufferGetConstMappedRange(readback, 0, buf_size);
    if (!mapped) {
        wgpuBufferUnmap(readback);
        wgpuBufferRelease(readback);
        return -3;
    }

    uint8_t* rgba = (uint8_t*)malloc((size_t)w * (size_t)h * 4);
    if (!rgba) {
        wgpuBufferUnmap(readback);
        wgpuBufferRelease(readback);
        return -4;
    }
    int is_bgra = (G.surface_format == WGPUTextureFormat_BGRA8Unorm ||
                   G.surface_format == WGPUTextureFormat_BGRA8UnormSrgb);
    for (uint32_t y = 0; y < h; y++) {
        const uint8_t* srow = mapped + (size_t)y * padded;
        uint8_t* drow = rgba + (size_t)y * w * 4;
        for (uint32_t x = 0; x < w; x++) {
            uint8_t c0 = srow[x * 4 + 0];
            uint8_t c1 = srow[x * 4 + 1];
            uint8_t c2 = srow[x * 4 + 2];
            if (is_bgra) {
                drow[x * 4 + 0] = c2;
                drow[x * 4 + 1] = c1;
                drow[x * 4 + 2] = c0;
            } else {
                drow[x * 4 + 0] = c0;
                drow[x * 4 + 1] = c1;
                drow[x * 4 + 2] = c2;
            }
            drow[x * 4 + 3] = 255;
        }
    }
    wgpuBufferUnmap(readback);
    wgpuBufferRelease(readback);

    int rc = write_png_rgba(path, w, h, rgba);
    free(rgba);
    if (rc != 0) return -5;

    int32_t vw = 0, vh = 0;
    if (vitro_host_verify_png(path, &vw, &vh) != 0) return -6;
    return 0;
}

/* ============================================================================
 * Runtime Wallpaper Directory Discovery, Exe-Dir Resolution & Cache Downloader
 * ============================================================================ */
#define VITRO_MAX_SCAN_ENTRIES 256
#define VITRO_MAX_PATH_LEN 512

static char g_scan_entries[VITRO_MAX_SCAN_ENTRIES][VITRO_MAX_PATH_LEN];
static int32_t g_scan_count = 0;
static char g_exe_dir[VITRO_MAX_PATH_LEN];
static int32_t g_exe_dir_ready = 0;

static int has_image_ext(const char* name) {
    if (!name) return 0;
    const char* dot = strrchr(name, '.');
    if (!dot || dot[1] == '\0') return 0;
    char ext[12];
    size_t i = 0;
    for (; dot[1 + i] && i < sizeof(ext) - 1; i++) {
        ext[i] = (char)tolower((unsigned char)dot[1 + i]);
    }
    ext[i] = '\0';
    return (strcmp(ext, "jpg") == 0 || strcmp(ext, "jpeg") == 0 ||
            strcmp(ext, "png") == 0 || strcmp(ext, "bmp") == 0);
}

static int cmp_scan_entry(const void* a, const void* b) {
    return strcmp((const char*)a, (const char*)b);
}

static void scan_dir_recursive(const char* base_dir, int depth) {
    if (!base_dir || !base_dir[0] || depth > 2 || g_scan_count >= VITRO_MAX_SCAN_ENTRIES) return;
#ifdef _WIN32
    char pattern[VITRO_MAX_PATH_LEN];
    snprintf(pattern, sizeof(pattern), "%s\\*", base_dir);
    WIN32_FIND_DATAA fd;
    HANDLE h = FindFirstFileA(pattern, &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        if (fd.cFileName[0] == '.') continue;
        char full[VITRO_MAX_PATH_LEN];
        snprintf(full, sizeof(full), "%s/%s", base_dir, fd.cFileName);
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            scan_dir_recursive(full, depth + 1);
        } else if (has_image_ext(fd.cFileName)) {
            if (g_scan_count < VITRO_MAX_SCAN_ENTRIES) {
                snprintf(g_scan_entries[g_scan_count], VITRO_MAX_PATH_LEN, "%s", full);
                g_scan_count++;
            }
        }
    } while (FindNextFileA(h, &fd) && g_scan_count < VITRO_MAX_SCAN_ENTRIES);
    FindClose(h);
#else
    DIR* d = opendir(base_dir);
    if (!d) return;
    struct dirent* ent;
    while ((ent = readdir(d)) != NULL && g_scan_count < VITRO_MAX_SCAN_ENTRIES) {
        if (ent->d_name[0] == '.') continue;
        char full[VITRO_MAX_PATH_LEN];
        snprintf(full, sizeof(full), "%s/%s", base_dir, ent->d_name);
        struct stat st;
        if (stat(full, &st) != 0) continue;
        if (S_ISDIR(st.st_mode)) {
            scan_dir_recursive(full, depth + 1);
        } else if (S_ISREG(st.st_mode) && has_image_ext(ent->d_name)) {
            snprintf(g_scan_entries[g_scan_count], VITRO_MAX_PATH_LEN, "%s", full);
            g_scan_count++;
        }
    }
    closedir(d);
#endif
}

int32_t vitro_host_scan_dir(const char* dir_path) {
    g_scan_count = 0;
    if (!dir_path || !dir_path[0]) return 0;
    scan_dir_recursive(dir_path, 0);
    if (g_scan_count > 1) {
        qsort(g_scan_entries, (size_t)g_scan_count, VITRO_MAX_PATH_LEN, cmp_scan_entry);
    }
    return g_scan_count;
}

int32_t vitro_host_scan_entry_len(int32_t idx) {
    if (idx < 0 || idx >= g_scan_count) return 0;
    return (int32_t)strlen(g_scan_entries[idx]);
}

int32_t vitro_host_scan_entry_byte(int32_t idx, int32_t byte_idx) {
    if (idx < 0 || idx >= g_scan_count) return 0;
    int32_t len = (int32_t)strlen(g_scan_entries[idx]);
    if (byte_idx < 0 || byte_idx >= len) return 0;
    return (int32_t)(unsigned char)g_scan_entries[idx][byte_idx];
}

static void ensure_exe_dir(void) {
    if (g_exe_dir_ready) return;
    g_exe_dir[0] = '.'; g_exe_dir[1] = '\0';
#ifdef _WIN32
    char buf[VITRO_MAX_PATH_LEN];
    DWORD n = GetModuleFileNameA(NULL, buf, (DWORD)sizeof(buf) - 1);
    if (n > 0 && n < sizeof(buf)) {
        buf[n] = '\0';
        for (DWORD i = 0; i < n; i++) {
            if (buf[i] == '\\') buf[i] = '/';
        }
        char* slash = strrchr(buf, '/');
        if (slash) {
            *slash = '\0';
            snprintf(g_exe_dir, sizeof(g_exe_dir), "%s", buf);
        }
    }
#else
    char buf[VITRO_MAX_PATH_LEN];
    ssize_t n = readlink("/proc/self/exe", buf, sizeof(buf) - 1);
    if (n > 0 && n < (ssize_t)sizeof(buf)) {
        buf[n] = '\0';
        char* slash = strrchr(buf, '/');
        if (slash) {
            *slash = '\0';
            snprintf(g_exe_dir, sizeof(g_exe_dir), "%s", buf);
        }
    }
#endif
    g_exe_dir_ready = 1;
}

int32_t vitro_host_get_exe_dir_len(void) {
    ensure_exe_dir();
    return (int32_t)strlen(g_exe_dir);
}

int32_t vitro_host_get_exe_dir_byte(int32_t idx) {
    ensure_exe_dir();
    int32_t len = (int32_t)strlen(g_exe_dir);
    if (idx < 0 || idx >= len) return 0;
    return (int32_t)(unsigned char)g_exe_dir[idx];
}

int32_t vitro_host_file_exists(const char* path) {
    if (!path || !path[0]) return 0;
    struct stat st;
    if (stat(path, &st) != 0) return 0;
    return (st.st_size > 0) ? 1 : 0;
}

int32_t vitro_host_mkdir(const char* path) {
    if (!path || !path[0]) return 0;
#ifdef _WIN32
    _mkdir(path);
#else
    mkdir(path, 0755);
#endif
    struct stat st;
    return (stat(path, &st) == 0) ? 1 : 0;
}

static int is_safe_shell_str(const char* s) {
    if (!s || !s[0]) return 0;
    for (const char* p = s; *p; p++) {
        unsigned char ch = (unsigned char)*p;
        if (ch == '\'' || ch == '"' || ch == ';' || ch == '|' || ch == '&' ||
            ch == '$' || ch == '`' || ch == '\n' || ch == '\r' || ch < 32) {
            return 0;
        }
    }
    return 1;
}

int32_t vitro_host_download_file(const char* url, const char* dest_path) {
    if (!url || !dest_path || !is_safe_shell_str(url) || !is_safe_shell_str(dest_path)) return 0;
    /* Never re-download existing non-empty files */
    if (vitro_host_file_exists(dest_path)) return 2;

    char tmp_path[VITRO_MAX_PATH_LEN];
    snprintf(tmp_path, sizeof(tmp_path), "%s.tmp", dest_path);

    char cmd[2048];
#ifdef _WIN32
    snprintf(cmd, sizeof(cmd),
        "curl.exe -fsSL --max-time 18 -A \"Mozilla/5.0 (compatible; Vitro-Wallpaper-Cache/0.9)\" -o \"%s\" \"%s\" >NUL 2>&1",
        tmp_path, url);
#else
    snprintf(cmd, sizeof(cmd),
        "curl -fsSL --max-time 18 -A 'Mozilla/5.0 (compatible; Google-Agent; +https://developers.google.com/crawling/docs/crawlers-fetchers/google-agent)' -o '%s' '%s' >/dev/null 2>&1",
        tmp_path, url);
#endif
    int rc = system(cmd);
    if (rc != 0) {
        remove(tmp_path);
        return 0;
    }

    /* Validate that downloaded file is a real image before promoting into cache */
    int iw = 0, ih = 0, icomp = 0;
    if (!stbi_info(tmp_path, &iw, &ih, &icomp) || iw < 64 || ih < 64) {
        remove(tmp_path);
        return 0;
    }
    if (rename(tmp_path, dest_path) != 0) {
        remove(tmp_path);
        return 0;
    }
    return 1;
}
