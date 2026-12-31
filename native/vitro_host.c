#define _CRT_SECURE_NO_WARNINGS
#include "vitro_host.h"
#include "shaders.h"
#include "font5x7.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <time.h>

#ifdef _WIN32
  #define WIN32_LEAN_AND_MEAN
  #include <windows.h>
  #include <windowsx.h>
#else
  #include <sys/time.h>
#endif

#include <webgpu/webgpu.h>
#include <webgpu/wgpu.h>

/* -------------------------------------------------------------------------
 * Timing Helpers
 * ------------------------------------------------------------------------- */
static double now_ms(void) {
#ifdef _WIN32
    static LARGE_INTEGER freq = {0};
    LARGE_INTEGER cnt;
    if (freq.QuadPart == 0) QueryPerformanceFrequency(&freq);
    QueryPerformanceCounter(&cnt);
    return (double)cnt.QuadPart * 1000.0 / (double)freq.QuadPart;
#else
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec * 1000.0 + (double)ts.tv_nsec * 1e-6;
#endif
}

/* -------------------------------------------------------------------------
 * Minimal Zero-Dependency PNG Writer (Uncompressed Deflate Stored Blocks)
 * ------------------------------------------------------------------------- */
static uint32_t crc32_table[256];
static int crc32_ready = 0;

static void init_crc32(void) {
    if (crc32_ready) return;
    for (uint32_t i = 0; i < 256; i++) {
        uint32_t c = i;
        for (int k = 0; k < 8; k++) c = (c & 1) ? (0xEDB88320u ^ (c >> 1)) : (c >> 1);
        crc32_table[i] = c;
    }
    crc32_ready = 1;
}

static uint32_t calc_crc32(const uint8_t *buf, size_t len) {
    init_crc32();
    uint32_t c = 0xFFFFFFFFu;
    for (size_t i = 0; i < len; i++) c = crc32_table[(c ^ buf[i]) & 0xFFu] ^ (c >> 8);
    return c ^ 0xFFFFFFFFu;
}

static void put_be32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)(v >> 24);
    p[1] = (uint8_t)(v >> 16);
    p[2] = (uint8_t)(v >> 8);
    p[3] = (uint8_t)(v & 0xFFu);
}

static void write_png_chunk(FILE *f, const char type[4], const uint8_t *data, uint32_t len) {
    uint8_t hdr[4];
    put_be32(hdr, len);
    fwrite(hdr, 1, 4, f);
    fwrite(type, 1, 4, f);
    if (len > 0) fwrite(data, 1, len, f);
    uint8_t *crcbuf = (uint8_t *)malloc(4 + len);
    memcpy(crcbuf, type, 4);
    if (len > 0) memcpy(crcbuf + 4, data, len);
    uint32_t crc = calc_crc32(crcbuf, 4 + len);
    free(crcbuf);
    put_be32(hdr, crc);
    fwrite(hdr, 1, 4, f);
}

static int write_rgba_png(const char *path, uint32_t w, uint32_t h, const uint8_t *rgba, uint32_t stride) {
    FILE *f = fopen(path, "wb");
    if (!f) return -1;
    static const uint8_t sig[8] = {137, 80, 78, 71, 13, 10, 26, 10};
    fwrite(sig, 1, 8, f);

    uint8_t ihdr[13];
    put_be32(ihdr + 0, w);
    put_be32(ihdr + 4, h);
    ihdr[8] = 8;  /* bit depth */
    ihdr[9] = 6;  /* RGBA */
    ihdr[10] = 0; /* deflate */
    ihdr[11] = 0; /* filter */
    ihdr[12] = 0; /* interlace */
    write_png_chunk(f, "IHDR", ihdr, 13);

    size_t row_bytes = (size_t)w * 4 + 1;
    size_t raw_size = row_bytes * (size_t)h;
    uint8_t *raw = (uint8_t *)malloc(raw_size);
    if (!raw) { fclose(f); return -2; }

    uint32_t s1 = 1, s2 = 0;
    for (uint32_t y = 0; y < h; y++) {
        uint8_t *dst = raw + (size_t)y * row_bytes;
        dst[0] = 0; /* filter None */
        memcpy(dst + 1, rgba + (size_t)y * stride, (size_t)w * 4);
        for (size_t i = 0; i < row_bytes; i++) {
            s1 = (s1 + dst[i]) % 65521u;
            s2 = (s2 + s1) % 65521u;
        }
    }
    uint32_t adler = (s2 << 16) | s1;

    size_t max_block = 65535;
    size_t num_blocks = (raw_size + max_block - 1) / max_block;
    size_t zlib_size = 2 + num_blocks * 5 + raw_size + 4;
    uint8_t *zbuf = (uint8_t *)malloc(zlib_size);
    if (!zbuf) { free(raw); fclose(f); return -3; }

    size_t pos = 0;
    zbuf[pos++] = 0x78; /* zlib header */
    zbuf[pos++] = 0x01;
    size_t off = 0;
    while (off < raw_size) {
        size_t chunk = raw_size - off;
        if (chunk > max_block) chunk = max_block;
        int is_last = (off + chunk == raw_size) ? 1 : 0;
        zbuf[pos++] = (uint8_t)is_last;
        uint16_t len16 = (uint16_t)chunk;
        uint16_t nlen16 = (uint16_t)(~len16);
        zbuf[pos++] = (uint8_t)(len16 & 0xFFu);
        zbuf[pos++] = (uint8_t)(len16 >> 8);
        zbuf[pos++] = (uint8_t)(nlen16 & 0xFFu);
        zbuf[pos++] = (uint8_t)(nlen16 >> 8);
        memcpy(zbuf + pos, raw + off, chunk);
        pos += chunk;
        off += chunk;
    }
    put_be32(zbuf + pos, adler);
    pos += 4;

    write_png_chunk(f, "IDAT", zbuf, (uint32_t)pos);
    write_png_chunk(f, "IEND", NULL, 0);

    free(zbuf);
    free(raw);
    fclose(f);
    return 0;
}

/* -------------------------------------------------------------------------
 * GPU Uniform Layouts (matching WGSL structs 1:1)
 * ------------------------------------------------------------------------- */
typedef struct SceneParams {
    float res_x, res_y, time, pad;
} SceneParams;

typedef struct KawaseParams {
    float texel_x, texel_y, offset, pad;
} KawaseParams;

typedef struct GlassFrameUniform {
    float res_x, res_y;
    uint32_t pill_count;
    uint32_t pad;
    VitroGlassPill pills[VITRO_MAX_PILLS];
} GlassFrameUniform;

typedef struct UiParams {
    float res_x, res_y;
    uint32_t rect_count;
    uint32_t glyph_count;
} UiParams;

/* -------------------------------------------------------------------------
 * Global Host State
 * ------------------------------------------------------------------------- */
typedef struct HostState {
    int32_t width;
    int32_t height;
    int32_t headless;
    int32_t backend_id;
    double last_frame_ms;

#ifdef _WIN32
    HWND hwnd;
    HINSTANCE hinst;
#endif
    VitroInput input;

    /* WebGPU core */
    WGPUInstance instance;
    WGPUSurface surface;
    WGPUAdapter adapter;
    WGPUDevice device;
    WGPUQueue queue;
    WGPUTextureFormat surface_format;
    WGPUSampler linear_sampler;

    /* Pipelines */
    WGPURenderPipeline pipe_scene;
    WGPURenderPipeline pipe_kw_down;
    WGPURenderPipeline pipe_kw_up;
    WGPURenderPipeline pipe_glass;
    WGPURenderPipeline pipe_ui;

    /* Render targets (recreated on resize) */
    WGPUTexture tex_scene, tex_k1, tex_k2, tex_k3, tex_blur, tex_offscreen;
    WGPUTextureView view_scene, view_k1, view_k2, view_k3, view_blur, view_offscreen;
    uint32_t k1_w, k1_h, k2_w, k2_h, k3_w, k3_h;

    /* Buffers */
    WGPUBuffer buf_scene_params;
    WGPUBuffer buf_kw_d1, buf_kw_d2, buf_kw_d3, buf_kw_u1, buf_kw_u2;
    WGPUBuffer buf_glass_frame;
    WGPUBuffer buf_ui_params;
    WGPUBuffer buf_ui_rects;
    WGPUBuffer buf_ui_glyphs;
    WGPUBuffer buf_font_bits;
    WGPUBuffer buf_readback;
    uint32_t readback_stride;

    /* Bind groups */
    WGPUBindGroup bg_scene;
    WGPUBindGroup bg_kw_d1, bg_kw_d2, bg_kw_d3, bg_kw_u1, bg_kw_u2;
    WGPUBindGroup bg_glass;
    WGPUBindGroup bg_ui;

    /* Per-frame staging */
    GlassFrameUniform glass_frame;
    VitroUiRect ui_rects[VITRO_MAX_UI_RECTS];
    uint32_t ui_rect_count;
    VitroGlyph ui_glyphs[VITRO_MAX_GLYPHS];
    uint32_t ui_glyph_count;
} HostState;

static HostState G = {0};

static WGPUStringView sv(const char *s) {
    WGPUStringView v;
    v.data = s;
    v.length = s ? strlen(s) : 0;
    return v;
}

/* -------------------------------------------------------------------------
 * Win32 WindowShell (#ifdef _WIN32)
 * ------------------------------------------------------------------------- */
#ifdef _WIN32
static LRESULT CALLBACK vitro_wndproc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_CLOSE:
            G.input.should_close = 1;
            return 0;
        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
        case WM_SIZE: {
            int nw = LOWORD(lp);
            int nh = HIWORD(lp);
            if (nw > 64 && nh > 64 && (nw != G.width || nh != G.height)) {
                G.width = nw;
                G.height = nh;
                G.input.window_width = nw;
                G.input.window_height = nh;
                G.input.resized = 1;
            }
            return 0;
        }
        case WM_MOUSEMOVE:
            G.input.mouse_x = (float)GET_X_LPARAM(lp);
            G.input.mouse_y = (float)GET_Y_LPARAM(lp);
            return 0;
        case WM_LBUTTONDOWN:
            SetCapture(hwnd);
            G.input.mouse_x = (float)GET_X_LPARAM(lp);
            G.input.mouse_y = (float)GET_Y_LPARAM(lp);
            G.input.mouse_down = 1;
            G.input.mouse_just_pressed = 1;
            return 0;
        case WM_LBUTTONUP:
            ReleaseCapture();
            G.input.mouse_x = (float)GET_X_LPARAM(lp);
            G.input.mouse_y = (float)GET_Y_LPARAM(lp);
            G.input.mouse_down = 0;
            G.input.mouse_just_released = 1;
            return 0;
        case WM_KEYDOWN:
            if (wp == 'R') G.input.key_toggle_variant = 1;
            if (wp == '0' || wp == VK_HOME) G.input.key_reset = 1;
            if (wp == 'S') G.input.key_screenshot = 1;
            if (wp == VK_ESCAPE) G.input.should_close = 1;
            return 0;
        default:
            return DefWindowProcW(hwnd, msg, wp, lp);
    }
}

static int init_win32_window(int32_t w, int32_t h) {
    SetProcessDPIAware();
    G.hinst = GetModuleHandleW(NULL);
    WNDCLASSEXW wc = {0};
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = vitro_wndproc;
    wc.hInstance = G.hinst;
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.lpszClassName = L"VitroGlassSurfaceSpike";
    RegisterClassExW(&wc);

    RECT rc = {0, 0, w, h};
    AdjustWindowRect(&rc, WS_OVERLAPPEDWINDOW, FALSE);
    G.hwnd = CreateWindowExW(
        0, wc.lpszClassName,
        L"vitro - GlassSurface Spike #1 (Liquid Glass on Blood + wgpu-native v29)",
        WS_OVERLAPPEDWINDOW | WS_VISIBLE,
        CW_USEDEFAULT, CW_USEDEFAULT,
        rc.right - rc.left, rc.bottom - rc.top,
        NULL, NULL, G.hinst, NULL
    );
    return G.hwnd ? 0 : -1;
}
#endif

/* -------------------------------------------------------------------------
 * WebGPU Callbacks & Initialization
 * ------------------------------------------------------------------------- */
typedef struct AdapterReq { WGPUAdapter adapter; int done; } AdapterReq;
static void on_adapter(WGPURequestAdapterStatus status, WGPUAdapter adapter, WGPUStringView msg, void *u1, void *u2) {
    (void)u2;
    AdapterReq *req = (AdapterReq *)u1;
    if (status == WGPURequestAdapterStatus_Success) {
        req->adapter = adapter;
    } else {
        fprintf(stderr, "[vitro] RequestAdapter failed: %.*s\n", (int)msg.length, msg.data ? msg.data : "");
    }
    req->done = 1;
}

typedef struct DeviceReq { WGPUDevice device; int done; } DeviceReq;
static void on_device(WGPURequestDeviceStatus status, WGPUDevice device, WGPUStringView msg, void *u1, void *u2) {
    (void)u2;
    DeviceReq *req = (DeviceReq *)u1;
    if (status == WGPURequestDeviceStatus_Success) {
        req->device = device;
    } else {
        fprintf(stderr, "[vitro] RequestDevice failed: %.*s\n", (int)msg.length, msg.data ? msg.data : "");
    }
    req->done = 1;
}

typedef struct MapReq { int ok; int done; } MapReq;
static void on_buffer_map(WGPUMapAsyncStatus status, WGPUStringView msg, void *u1, void *u2) {
    (void)msg; (void)u2;
    MapReq *req = (MapReq *)u1;
    req->ok = (status == WGPUMapAsyncStatus_Success);
    req->done = 1;
}

static WGPUShaderModule create_wgsl(const char *label, const char *code) {
    WGPUShaderSourceWGSL wgsl = WGPU_SHADER_SOURCE_WGSL_INIT;
    wgsl.code = sv(code);
    WGPUShaderModuleDescriptor desc = WGPU_SHADER_MODULE_DESCRIPTOR_INIT;
    desc.label = sv(label);
    desc.nextInChain = &wgsl.chain;
    return wgpuDeviceCreateShaderModule(G.device, &desc);
}

static WGPUTexture create_rt(uint32_t w, uint32_t h, WGPUTextureFormat fmt, WGPUTextureUsage extra) {
    WGPUTextureDescriptor td = WGPU_TEXTURE_DESCRIPTOR_INIT;
    td.usage = WGPUTextureUsage_RenderAttachment | WGPUTextureUsage_TextureBinding | extra;
    td.dimension = WGPUTextureDimension_2D;
    td.size.width = w > 0 ? w : 1;
    td.size.height = h > 0 ? h : 1;
    td.size.depthOrArrayLayers = 1;
    td.format = fmt;
    td.mipLevelCount = 1;
    td.sampleCount = 1;
    return wgpuDeviceCreateTexture(G.device, &td);
}

static WGPUBuffer create_buf(size_t size, WGPUBufferUsage usage) {
    WGPUBufferDescriptor bd = WGPU_BUFFER_DESCRIPTOR_INIT;
    bd.size = size;
    bd.usage = usage;
    return wgpuDeviceCreateBuffer(G.device, &bd);
}

static WGPURenderPipeline create_fs_pipeline(const char *label, WGPUShaderModule mod, const char *fs_entry, WGPUTextureFormat fmt, int blend) {
    WGPUBlendState bs = WGPU_BLEND_STATE_INIT;
    bs.color.operation = WGPUBlendOperation_Add;
    bs.color.srcFactor = WGPUBlendFactor_SrcAlpha;
    bs.color.dstFactor = WGPUBlendFactor_OneMinusSrcAlpha;
    bs.alpha.operation = WGPUBlendOperation_Add;
    bs.alpha.srcFactor = WGPUBlendFactor_One;
    bs.alpha.dstFactor = WGPUBlendFactor_OneMinusSrcAlpha;

    WGPUColorTargetState target = WGPU_COLOR_TARGET_STATE_INIT;
    target.format = fmt;
    target.writeMask = WGPUColorWriteMask_All;
    if (blend) target.blend = &bs;

    WGPUFragmentState frag = WGPU_FRAGMENT_STATE_INIT;
    frag.module = mod;
    frag.entryPoint = sv(fs_entry);
    frag.targetCount = 1;
    frag.targets = &target;

    WGPURenderPipelineDescriptor rp = WGPU_RENDER_PIPELINE_DESCRIPTOR_INIT;
    rp.label = sv(label);
    rp.vertex.module = mod;
    rp.vertex.entryPoint = sv("vs_main");
    rp.primitive.topology = WGPUPrimitiveTopology_TriangleList;
    rp.multisample.count = 1;
    rp.multisample.mask = 0xFFFFFFFFu;
    rp.fragment = &frag;
    return wgpuDeviceCreateRenderPipeline(G.device, &rp);
}

static void destroy_targets(void) {
    if (G.bg_scene) { wgpuBindGroupRelease(G.bg_scene); G.bg_scene = NULL; }
    if (G.bg_kw_d1) { wgpuBindGroupRelease(G.bg_kw_d1); G.bg_kw_d1 = NULL; }
    if (G.bg_kw_d2) { wgpuBindGroupRelease(G.bg_kw_d2); G.bg_kw_d2 = NULL; }
    if (G.bg_kw_d3) { wgpuBindGroupRelease(G.bg_kw_d3); G.bg_kw_d3 = NULL; }
    if (G.bg_kw_u1) { wgpuBindGroupRelease(G.bg_kw_u1); G.bg_kw_u1 = NULL; }
    if (G.bg_kw_u2) { wgpuBindGroupRelease(G.bg_kw_u2); G.bg_kw_u2 = NULL; }
    if (G.bg_glass) { wgpuBindGroupRelease(G.bg_glass); G.bg_glass = NULL; }
    if (G.bg_ui)    { wgpuBindGroupRelease(G.bg_ui);    G.bg_ui = NULL; }

    if (G.view_scene)     { wgpuTextureViewRelease(G.view_scene);     G.view_scene = NULL; }
    if (G.view_k1)        { wgpuTextureViewRelease(G.view_k1);        G.view_k1 = NULL; }
    if (G.view_k2)        { wgpuTextureViewRelease(G.view_k2);        G.view_k2 = NULL; }
    if (G.view_k3)        { wgpuTextureViewRelease(G.view_k3);        G.view_k3 = NULL; }
    if (G.view_blur)      { wgpuTextureViewRelease(G.view_blur);      G.view_blur = NULL; }
    if (G.view_offscreen) { wgpuTextureViewRelease(G.view_offscreen); G.view_offscreen = NULL; }

    if (G.tex_scene)     { wgpuTextureRelease(G.tex_scene);     G.tex_scene = NULL; }
    if (G.tex_k1)        { wgpuTextureRelease(G.tex_k1);        G.tex_k1 = NULL; }
    if (G.tex_k2)        { wgpuTextureRelease(G.tex_k2);        G.tex_k2 = NULL; }
    if (G.tex_k3)        { wgpuTextureRelease(G.tex_k3);        G.tex_k3 = NULL; }
    if (G.tex_blur)      { wgpuTextureRelease(G.tex_blur);      G.tex_blur = NULL; }
    if (G.tex_offscreen) { wgpuTextureRelease(G.tex_offscreen); G.tex_offscreen = NULL; }
    if (G.buf_readback)  { wgpuBufferRelease(G.buf_readback);   G.buf_readback = NULL; }
}

static WGPUBindGroup make_kw_bg(WGPURenderPipeline pipe, WGPUTextureView src, WGPUBuffer ubuf) {
    WGPUBindGroupLayout bgl = wgpuRenderPipelineGetBindGroupLayout(pipe, 0);
    WGPUBindGroupEntry entries[3];
    memset(entries, 0, sizeof(entries));
    entries[0].binding = 0; entries[0].textureView = src;
    entries[1].binding = 1; entries[1].sampler = G.linear_sampler;
    entries[2].binding = 2; entries[2].buffer = ubuf; entries[2].size = sizeof(KawaseParams);
    WGPUBindGroupDescriptor bgd = WGPU_BIND_GROUP_DESCRIPTOR_INIT;
    bgd.layout = bgl;
    bgd.entryCount = 3;
    bgd.entries = entries;
    WGPUBindGroup bg = wgpuDeviceCreateBindGroup(G.device, &bgd);
    wgpuBindGroupLayoutRelease(bgl);
    return bg;
}

static void create_targets_and_bind_groups(void) {
    destroy_targets();
    uint32_t w = (uint32_t)G.width;
    uint32_t h = (uint32_t)G.height;
    G.k1_w = (w + 1) / 2; G.k1_h = (h + 1) / 2;
    G.k2_w = (G.k1_w + 1) / 2; G.k2_h = (G.k1_h + 1) / 2;
    G.k3_w = (G.k2_w + 1) / 2; G.k3_h = (G.k2_h + 1) / 2;

    WGPUTextureFormat rt_fmt = WGPUTextureFormat_RGBA8Unorm;
    G.tex_scene = create_rt(w, h, rt_fmt, WGPUTextureUsage_None);
    G.tex_k1    = create_rt(G.k1_w, G.k1_h, rt_fmt, WGPUTextureUsage_None);
    G.tex_k2    = create_rt(G.k2_w, G.k2_h, rt_fmt, WGPUTextureUsage_None);
    G.tex_k3    = create_rt(G.k3_w, G.k3_h, rt_fmt, WGPUTextureUsage_None);
    G.tex_blur  = create_rt(G.k1_w, G.k1_h, rt_fmt, WGPUTextureUsage_None);
    G.tex_offscreen = create_rt(w, h, G.surface_format, WGPUTextureUsage_CopySrc);

    G.view_scene     = wgpuTextureCreateView(G.tex_scene, NULL);
    G.view_k1        = wgpuTextureCreateView(G.tex_k1, NULL);
    G.view_k2        = wgpuTextureCreateView(G.tex_k2, NULL);
    G.view_k3        = wgpuTextureCreateView(G.tex_k3, NULL);
    G.view_blur      = wgpuTextureCreateView(G.tex_blur, NULL);
    G.view_offscreen = wgpuTextureCreateView(G.tex_offscreen, NULL);

    /* Aligned 256-byte row stride for PNG readback */
    G.readback_stride = ((w * 4 + 255u) / 256u) * 256u;
    G.buf_readback = create_buf((size_t)G.readback_stride * h, WGPUBufferUsage_CopyDst | WGPUBufferUsage_MapRead);

    /* Upload Kawase texel sizes */
    KawaseParams kd1 = { 1.0f / (float)w,      1.0f / (float)h,      1.25f, 0.0f };
    KawaseParams kd2 = { 1.0f / (float)G.k1_w, 1.0f / (float)G.k1_h, 1.50f, 0.0f };
    KawaseParams kd3 = { 1.0f / (float)G.k2_w, 1.0f / (float)G.k2_h, 1.75f, 0.0f };
    KawaseParams ku1 = { 1.0f / (float)G.k3_w, 1.0f / (float)G.k3_h, 1.50f, 0.0f };
    KawaseParams ku2 = { 1.0f / (float)G.k2_w, 1.0f / (float)G.k2_h, 1.25f, 0.0f };
    wgpuQueueWriteBuffer(G.queue, G.buf_kw_d1, 0, &kd1, sizeof(kd1));
    wgpuQueueWriteBuffer(G.queue, G.buf_kw_d2, 0, &kd2, sizeof(kd2));
    wgpuQueueWriteBuffer(G.queue, G.buf_kw_d3, 0, &kd3, sizeof(kd3));
    wgpuQueueWriteBuffer(G.queue, G.buf_kw_u1, 0, &ku1, sizeof(ku1));
    wgpuQueueWriteBuffer(G.queue, G.buf_kw_u2, 0, &ku2, sizeof(ku2));

    /* Scene bind group */
    {
        WGPUBindGroupLayout bgl = wgpuRenderPipelineGetBindGroupLayout(G.pipe_scene, 0);
        WGPUBindGroupEntry e = WGPU_BIND_GROUP_ENTRY_INIT;
        e.binding = 0; e.buffer = G.buf_scene_params; e.size = sizeof(SceneParams);
        WGPUBindGroupDescriptor bgd = WGPU_BIND_GROUP_DESCRIPTOR_INIT;
        bgd.layout = bgl; bgd.entryCount = 1; bgd.entries = &e;
        G.bg_scene = wgpuDeviceCreateBindGroup(G.device, &bgd);
        wgpuBindGroupLayoutRelease(bgl);
    }

    /* Kawase pyramid bind groups */
    G.bg_kw_d1 = make_kw_bg(G.pipe_kw_down, G.view_scene, G.buf_kw_d1);
    G.bg_kw_d2 = make_kw_bg(G.pipe_kw_down, G.view_k1,    G.buf_kw_d2);
    G.bg_kw_d3 = make_kw_bg(G.pipe_kw_down, G.view_k2,    G.buf_kw_d3);
    G.bg_kw_u1 = make_kw_bg(G.pipe_kw_up,   G.view_k3,    G.buf_kw_u1);
    G.bg_kw_u2 = make_kw_bg(G.pipe_kw_up,   G.view_k2,    G.buf_kw_u2);

    /* Glass composite bind group */
    {
        WGPUBindGroupLayout bgl = wgpuRenderPipelineGetBindGroupLayout(G.pipe_glass, 0);
        WGPUBindGroupEntry entries[5];
        memset(entries, 0, sizeof(entries));
        entries[0].binding = 0; entries[0].textureView = G.view_scene;
        entries[1].binding = 1; entries[1].textureView = G.view_blur;
        entries[2].binding = 2; entries[2].textureView = G.view_k3; /* luminance probe mip */
        entries[3].binding = 3; entries[3].sampler = G.linear_sampler;
        entries[4].binding = 4; entries[4].buffer = G.buf_glass_frame; entries[4].size = sizeof(GlassFrameUniform);
        WGPUBindGroupDescriptor bgd = WGPU_BIND_GROUP_DESCRIPTOR_INIT;
        bgd.layout = bgl; bgd.entryCount = 5; bgd.entries = entries;
        G.bg_glass = wgpuDeviceCreateBindGroup(G.device, &bgd);
        wgpuBindGroupLayoutRelease(bgl);
    }

    /* UI overlay bind group */
    {
        WGPUBindGroupLayout bgl = wgpuRenderPipelineGetBindGroupLayout(G.pipe_ui, 0);
        WGPUBindGroupEntry entries[4];
        memset(entries, 0, sizeof(entries));
        entries[0].binding = 0; entries[0].buffer = G.buf_ui_params; entries[0].size = sizeof(UiParams);
        entries[1].binding = 1; entries[1].buffer = G.buf_ui_rects;  entries[1].size = sizeof(VitroUiRect) * VITRO_MAX_UI_RECTS;
        entries[2].binding = 2; entries[2].buffer = G.buf_ui_glyphs; entries[2].size = sizeof(VitroGlyph) * VITRO_MAX_GLYPHS;
        entries[3].binding = 3; entries[3].buffer = G.buf_font_bits; entries[3].size = sizeof(VITRO_FONT_5X7);
        WGPUBindGroupDescriptor bgd = WGPU_BIND_GROUP_DESCRIPTOR_INIT;
        bgd.layout = bgl; bgd.entryCount = 4; bgd.entries = entries;
        G.bg_ui = wgpuDeviceCreateBindGroup(G.device, &bgd);
        wgpuBindGroupLayoutRelease(bgl);
    }

#ifdef _WIN32
    if (!G.headless && G.surface) {
        WGPUSurfaceConfiguration cfg = WGPU_SURFACE_CONFIGURATION_INIT;
        cfg.device = G.device;
        cfg.format = G.surface_format;
        cfg.usage = WGPUTextureUsage_RenderAttachment | WGPUTextureUsage_CopySrc;
        cfg.width = w;
        cfg.height = h;
        cfg.presentMode = WGPUPresentMode_Fifo;
        cfg.alphaMode = WGPUCompositeAlphaMode_Opaque;
        wgpuSurfaceConfigure(G.surface, &cfg);
    }
#endif
}

int32_t vitro_host_init(int32_t width, int32_t height, int32_t headless) {
    memset(&G, 0, sizeof(G));
    G.width = width > 0 ? width : 1280;
    G.height = height > 0 ? height : 720;
    G.headless = headless;
    G.input.window_width = G.width;
    G.input.window_height = G.height;
    G.last_frame_ms = now_ms();

#ifdef _WIN32
    if (!G.headless) {
        if (init_win32_window(G.width, G.height) != 0) return -1;
    }
#else
    /* Linux sandbox/CLI runs headless Vulkan offscreen by default */
    G.headless = 1;
#endif

    WGPUInstanceDescriptor idesc = WGPU_INSTANCE_DESCRIPTOR_INIT;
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
    aopt.powerPreference = WGPUPowerPreference_HighPerformance;
    AdapterReq areq = {0};
    WGPURequestAdapterCallbackInfo acb = WGPU_REQUEST_ADAPTER_CALLBACK_INFO_INIT;
    acb.mode = WGPUCallbackMode_AllowSpontaneous;
    acb.callback = on_adapter;
    acb.userdata1 = &areq;
    wgpuInstanceRequestAdapter(G.instance, &aopt, acb);
    if (!areq.adapter) return -3;
    G.adapter = areq.adapter;

    WGPUAdapterInfo info = WGPU_ADAPTER_INFO_INIT;
    wgpuAdapterGetInfo(G.adapter, &info);
    if (info.backendType == WGPUBackendType_D3D12) G.backend_id = 1;
    else if (info.backendType == WGPUBackendType_Vulkan) G.backend_id = 2;
    else if (info.backendType == WGPUBackendType_Metal) G.backend_id = 3;
    else G.backend_id = 0;
    fprintf(stderr, "[vitro] GPU adapter: %.*s (backend=%d)\n",
            (int)info.device.length, info.device.data ? info.device.data : "unknown", G.backend_id);
    wgpuAdapterInfoFreeMembers(info);

    DeviceReq dreq = {0};
    WGPUDeviceDescriptor ddesc = WGPU_DEVICE_DESCRIPTOR_INIT;
    WGPURequestDeviceCallbackInfo dcb = WGPU_REQUEST_DEVICE_CALLBACK_INFO_INIT;
    dcb.mode = WGPUCallbackMode_AllowSpontaneous;
    dcb.callback = on_device;
    dcb.userdata1 = &dreq;
    wgpuAdapterRequestDevice(G.adapter, &ddesc, dcb);
    if (!dreq.device) return -4;
    G.device = dreq.device;
    G.queue = wgpuDeviceGetQueue(G.device);

    G.surface_format = WGPUTextureFormat_RGBA8Unorm;
#ifdef _WIN32
    if (!G.headless && G.surface) {
        WGPUSurfaceCapabilities caps = WGPU_SURFACE_CAPABILITIES_INIT;
        wgpuSurfaceGetCapabilities(G.surface, G.adapter, &caps);
        if (caps.formatCount > 0) {
            G.surface_format = caps.formats[0];
            for (size_t i = 0; i < caps.formatCount; i++) {
                if (caps.formats[i] == WGPUTextureFormat_BGRA8Unorm || caps.formats[i] == WGPUTextureFormat_RGBA8Unorm) {
                    G.surface_format = caps.formats[i];
                    break;
                }
            }
        }
        wgpuSurfaceCapabilitiesFreeMembers(caps);
    }
#endif

    WGPUSamplerDescriptor sdesc = WGPU_SAMPLER_DESCRIPTOR_INIT;
    sdesc.magFilter = WGPUFilterMode_Linear;
    sdesc.minFilter = WGPUFilterMode_Linear;
    sdesc.addressModeU = WGPUAddressMode_ClampToEdge;
    sdesc.addressModeV = WGPUAddressMode_ClampToEdge;
    G.linear_sampler = wgpuDeviceCreateSampler(G.device, &sdesc);

    /* Create uniform & storage buffers */
    G.buf_scene_params = create_buf(sizeof(SceneParams), WGPUBufferUsage_Uniform | WGPUBufferUsage_CopyDst);
    G.buf_kw_d1 = create_buf(sizeof(KawaseParams), WGPUBufferUsage_Uniform | WGPUBufferUsage_CopyDst);
    G.buf_kw_d2 = create_buf(sizeof(KawaseParams), WGPUBufferUsage_Uniform | WGPUBufferUsage_CopyDst);
    G.buf_kw_d3 = create_buf(sizeof(KawaseParams), WGPUBufferUsage_Uniform | WGPUBufferUsage_CopyDst);
    G.buf_kw_u1 = create_buf(sizeof(KawaseParams), WGPUBufferUsage_Uniform | WGPUBufferUsage_CopyDst);
    G.buf_kw_u2 = create_buf(sizeof(KawaseParams), WGPUBufferUsage_Uniform | WGPUBufferUsage_CopyDst);
    G.buf_glass_frame = create_buf(sizeof(GlassFrameUniform), WGPUBufferUsage_Uniform | WGPUBufferUsage_CopyDst);
    G.buf_ui_params = create_buf(sizeof(UiParams), WGPUBufferUsage_Uniform | WGPUBufferUsage_CopyDst);
    G.buf_ui_rects = create_buf(sizeof(VitroUiRect) * VITRO_MAX_UI_RECTS, WGPUBufferUsage_Storage | WGPUBufferUsage_CopyDst);
    G.buf_ui_glyphs = create_buf(sizeof(VitroGlyph) * VITRO_MAX_GLYPHS, WGPUBufferUsage_Storage | WGPUBufferUsage_CopyDst);
    G.buf_font_bits = create_buf(sizeof(VITRO_FONT_5X7), WGPUBufferUsage_Storage | WGPUBufferUsage_CopyDst);
    wgpuQueueWriteBuffer(G.queue, G.buf_font_bits, 0, VITRO_FONT_5X7, sizeof(VITRO_FONT_5X7));

    /* Compile WGSL shaders & pipelines */
    WGPUShaderModule m_scene = create_wgsl("content_scene", WGSL_CONTENT_SCENE);
    WGPUShaderModule m_kw    = create_wgsl("kawase",        WGSL_KAWASE);
    WGPUShaderModule m_glass = create_wgsl("glass_surface", WGSL_GLASS_SURFACE);
    WGPUShaderModule m_ui    = create_wgsl("ui_overlay",    WGSL_UI_OVERLAY);

    G.pipe_scene   = create_fs_pipeline("pipe_scene",   m_scene, "fs_main", WGPUTextureFormat_RGBA8Unorm, 0);
    G.pipe_kw_down = create_fs_pipeline("pipe_kw_down", m_kw,    "fs_down", WGPUTextureFormat_RGBA8Unorm, 0);
    G.pipe_kw_up   = create_fs_pipeline("pipe_kw_up",   m_kw,    "fs_up",   WGPUTextureFormat_RGBA8Unorm, 0);
    G.pipe_glass   = create_fs_pipeline("pipe_glass",   m_glass, "fs_main", G.surface_format, 0);
    G.pipe_ui      = create_fs_pipeline("pipe_ui",      m_ui,    "fs_main", G.surface_format, 1);

    wgpuShaderModuleRelease(m_scene);
    wgpuShaderModuleRelease(m_kw);
    wgpuShaderModuleRelease(m_glass);
    wgpuShaderModuleRelease(m_ui);

    create_targets_and_bind_groups();
    return 0;
}

void vitro_host_poll_input(VitroInput *out_input) {
    double t = now_ms();
    float dt = (float)((t - G.last_frame_ms) * 0.001);
    if (dt < 0.001f) dt = 0.001f;
    if (dt > 0.05f)  dt = 0.05f;
    G.last_frame_ms = t;

    G.input.mouse_just_pressed = 0;
    G.input.mouse_just_released = 0;
    G.input.key_toggle_variant = 0;
    G.input.key_reset = 0;
    G.input.key_screenshot = 0;
    G.input.resized = 0;
    G.input.dt_sec = dt;

#ifdef _WIN32
    if (!G.headless) {
        MSG msg;
        while (PeekMessageW(&msg, NULL, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) G.input.should_close = 1;
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        if (G.input.resized) {
            create_targets_and_bind_groups();
        }
    }
#endif
    *out_input = G.input;
}

void vitro_host_clear_ui(void) {
    G.glass_frame.pill_count = 0;
    G.ui_rect_count = 0;
    G.ui_glyph_count = 0;
}

void vitro_host_push_pill(const VitroGlassPill *pill) {
    if (G.glass_frame.pill_count < VITRO_MAX_PILLS) {
        G.glass_frame.pills[G.glass_frame.pill_count++] = *pill;
    }
}

void vitro_host_push_rect(const VitroUiRect *rect) {
    if (G.ui_rect_count < VITRO_MAX_UI_RECTS) {
        G.ui_rects[G.ui_rect_count++] = *rect;
    }
}

void vitro_host_push_text(float x, float y, float scale, const char *text, float r, float g, float b, float a) {
    if (!text) return;
    float cx = x;
    for (const char *p = text; *p; p++) {
        if (G.ui_glyph_count >= VITRO_MAX_GLYPHS) break;
        unsigned char c = (unsigned char)*p;
        if (c >= 32 && c < 128) {
            VitroGlyph *gl = &G.ui_glyphs[G.ui_glyph_count++];
            gl->x = cx; gl->y = y; gl->scale = scale; gl->ch = (uint32_t)c;
            gl->r = r; gl->g = g; gl->b = b; gl->a = a;
        }
        cx += 6.0f * scale;
    }
}

static void run_fullscreen_pass(WGPUCommandEncoder enc, WGPUTextureView target, WGPURenderPipeline pipe, WGPUBindGroup bg, WGPULoadOp load_op) {
    WGPURenderPassColorAttachment ca = WGPU_RENDER_PASS_COLOR_ATTACHMENT_INIT;
    ca.view = target;
    ca.loadOp = load_op;
    ca.storeOp = WGPUStoreOp_Store;
    ca.clearValue.a = 1.0;

    WGPURenderPassDescriptor rp = WGPU_RENDER_PASS_DESCRIPTOR_INIT;
    rp.colorAttachmentCount = 1;
    rp.colorAttachments = &ca;

    WGPURenderPassEncoder pass = wgpuCommandEncoderBeginRenderPass(enc, &rp);
    wgpuRenderPassEncoderSetPipeline(pass, pipe);
    wgpuRenderPassEncoderSetBindGroup(pass, 0, bg, 0, NULL);
    wgpuRenderPassEncoderDraw(pass, 3, 1, 0, 0);
    wgpuRenderPassEncoderEnd(pass);
    wgpuRenderPassEncoderRelease(pass);
}

void vitro_host_render_frame(int32_t scene_dirty, VitroFrameStats *out_stats) {
    double t0 = now_ms();
    int32_t rebuilt = 0;

    G.glass_frame.res_x = (float)G.width;
    G.glass_frame.res_y = (float)G.height;
    wgpuQueueWriteBuffer(G.queue, G.buf_glass_frame, 0, &G.glass_frame, sizeof(GlassFrameUniform));

    UiParams uip = { (float)G.width, (float)G.height, G.ui_rect_count, G.ui_glyph_count };
    wgpuQueueWriteBuffer(G.queue, G.buf_ui_params, 0, &uip, sizeof(uip));
    if (G.ui_rect_count > 0) {
        wgpuQueueWriteBuffer(G.queue, G.buf_ui_rects, 0, G.ui_rects, sizeof(VitroUiRect) * G.ui_rect_count);
    }
    if (G.ui_glyph_count > 0) {
        wgpuQueueWriteBuffer(G.queue, G.buf_ui_glyphs, 0, G.ui_glyphs, sizeof(VitroGlyph) * G.ui_glyph_count);
    }

    WGPUTextureView out_view = G.view_offscreen;
    WGPUSurfaceTexture surf_tex = {0};
    WGPUTextureView surf_view = NULL;

#ifdef _WIN32
    if (!G.headless && G.surface) {
        wgpuSurfaceGetCurrentTexture(G.surface, &surf_tex);
        if (surf_tex.status == WGPUSurfaceGetCurrentTextureStatus_SuccessOptimal ||
            surf_tex.status == WGPUSurfaceGetCurrentTextureStatus_SuccessSuboptimal) {
            surf_view = wgpuTextureCreateView(surf_tex.texture, NULL);
            out_view = surf_view;
        }
    }
#endif

    WGPUCommandEncoderDescriptor ced = WGPU_COMMAND_ENCODER_DESCRIPTOR_INIT;
    WGPUCommandEncoder enc = wgpuDeviceCreateCommandEncoder(G.device, &ced);

    /* Damage-tracked T_scene + Dual Kawase pyramid: skipped when static! */
    if (scene_dirty) {
        SceneParams sp = { (float)G.width, (float)G.height, 0.0f, 0.0f };
        wgpuQueueWriteBuffer(G.queue, G.buf_scene_params, 0, &sp, sizeof(sp));
        run_fullscreen_pass(enc, G.view_scene, G.pipe_scene,   G.bg_scene, WGPULoadOp_Clear);
        run_fullscreen_pass(enc, G.view_k1,    G.pipe_kw_down, G.bg_kw_d1, WGPULoadOp_Clear);
        run_fullscreen_pass(enc, G.view_k2,    G.pipe_kw_down, G.bg_kw_d2, WGPULoadOp_Clear);
        run_fullscreen_pass(enc, G.view_k3,    G.pipe_kw_down, G.bg_kw_d3, WGPULoadOp_Clear);
        run_fullscreen_pass(enc, G.view_k2,    G.pipe_kw_up,   G.bg_kw_u1, WGPULoadOp_Clear);
        run_fullscreen_pass(enc, G.view_blur,  G.pipe_kw_up,   G.bg_kw_u2, WGPULoadOp_Clear);
        rebuilt = 1;
    }

    /* Liquid Glass composite pass */
    run_fullscreen_pass(enc, out_view, G.pipe_glass, G.bg_glass, WGPULoadOp_Clear);

    /* Dogfood UI Overlay pass (Tuning Panel + HUD) */
    if (G.ui_rect_count > 0 || G.ui_glyph_count > 0) {
        run_fullscreen_pass(enc, out_view, G.pipe_ui, G.bg_ui, WGPULoadOp_Load);
    }

    WGPUCommandBufferDescriptor cbd = WGPU_COMMAND_BUFFER_DESCRIPTOR_INIT;
    WGPUCommandBuffer cmd = wgpuCommandEncoderFinish(enc, &cbd);
    double t_sub0 = now_ms();
    wgpuQueueSubmit(G.queue, 1, &cmd);
    if (G.headless) {
        wgpuDevicePoll(G.device, 1, NULL);
    }
    double t_sub1 = now_ms();

    wgpuCommandBufferRelease(cmd);
    wgpuCommandEncoderRelease(enc);

#ifdef _WIN32
    if (!G.headless && G.surface && surf_view) {
        wgpuSurfacePresent(G.surface);
        wgpuTextureViewRelease(surf_view);
        wgpuTextureRelease(surf_tex.texture);
    }
#endif

    if (out_stats) {
        out_stats->cpu_ms = (float)(t_sub1 - t0);
        out_stats->gpu_submit_ms = (float)(t_sub1 - t_sub0);
        out_stats->scene_rebuilt = rebuilt;
        out_stats->backend_id = G.backend_id;
    }
}

int32_t vitro_host_save_png(const char *path) {
    if (!G.tex_offscreen || !G.buf_readback) return -1;

    /* If windowed, render one copy into tex_offscreen so screenshot works everywhere */
    if (!G.headless) {
        WGPUCommandEncoderDescriptor ced = WGPU_COMMAND_ENCODER_DESCRIPTOR_INIT;
        WGPUCommandEncoder enc = wgpuDeviceCreateCommandEncoder(G.device, &ced);
        run_fullscreen_pass(enc, G.view_offscreen, G.pipe_glass, G.bg_glass, WGPULoadOp_Clear);
        if (G.ui_rect_count > 0 || G.ui_glyph_count > 0) {
            run_fullscreen_pass(enc, G.view_offscreen, G.pipe_ui, G.bg_ui, WGPULoadOp_Load);
        }
        WGPUCommandBufferDescriptor cbd = WGPU_COMMAND_BUFFER_DESCRIPTOR_INIT;
        WGPUCommandBuffer cmd = wgpuCommandEncoderFinish(enc, &cbd);
        wgpuQueueSubmit(G.queue, 1, &cmd);
        wgpuCommandBufferRelease(cmd);
        wgpuCommandEncoderRelease(enc);
    }

    WGPUCommandEncoderDescriptor ced = WGPU_COMMAND_ENCODER_DESCRIPTOR_INIT;
    WGPUCommandEncoder enc = wgpuDeviceCreateCommandEncoder(G.device, &ced);

    WGPUTexelCopyTextureInfo src = WGPU_TEXEL_COPY_TEXTURE_INFO_INIT;
    src.texture = G.tex_offscreen;
    WGPUTexelCopyBufferInfo dst = WGPU_TEXEL_COPY_BUFFER_INFO_INIT;
    dst.buffer = G.buf_readback;
    dst.layout.bytesPerRow = G.readback_stride;
    dst.layout.rowsPerImage = (uint32_t)G.height;

    WGPUExtent3D ext = { (uint32_t)G.width, (uint32_t)G.height, 1 };
    wgpuCommandEncoderCopyTextureToBuffer(enc, &src, &dst, &ext);

    WGPUCommandBufferDescriptor cbd = WGPU_COMMAND_BUFFER_DESCRIPTOR_INIT;
    WGPUCommandBuffer cmd = wgpuCommandEncoderFinish(enc, &cbd);
    wgpuQueueSubmit(G.queue, 1, &cmd);
    wgpuCommandBufferRelease(cmd);
    wgpuCommandEncoderRelease(enc);

    MapReq mreq = {0};
    WGPUBufferMapCallbackInfo mcb = WGPU_BUFFER_MAP_CALLBACK_INFO_INIT;
    mcb.mode = WGPUCallbackMode_AllowSpontaneous;
    mcb.callback = on_buffer_map;
    mcb.userdata1 = &mreq;
    size_t map_size = (size_t)G.readback_stride * (size_t)G.height;
    wgpuBufferMapAsync(G.buf_readback, WGPUMapMode_Read, 0, map_size, mcb);
    wgpuDevicePoll(G.device, 1, NULL);

    if (!mreq.ok) return -2;
    const uint8_t *ptr = (const uint8_t *)wgpuBufferGetConstMappedRange(G.buf_readback, 0, map_size);
    if (!ptr) {
        wgpuBufferUnmap(G.buf_readback);
        return -3;
    }

    int rc = 0;
    if (G.surface_format == WGPUTextureFormat_BGRA8Unorm) {
        uint8_t *swapped = (uint8_t *)malloc(map_size);
        for (int32_t y = 0; y < G.height; y++) {
            const uint8_t *srow = ptr + (size_t)y * G.readback_stride;
            uint8_t *drow = swapped + (size_t)y * G.readback_stride;
            for (int32_t x = 0; x < G.width; x++) {
                drow[x * 4 + 0] = srow[x * 4 + 2];
                drow[x * 4 + 1] = srow[x * 4 + 1];
                drow[x * 4 + 2] = srow[x * 4 + 0];
                drow[x * 4 + 3] = 255;
            }
        }
        rc = write_rgba_png(path, (uint32_t)G.width, (uint32_t)G.height, swapped, G.readback_stride);
        free(swapped);
    } else {
        rc = write_rgba_png(path, (uint32_t)G.width, (uint32_t)G.height, ptr, G.readback_stride);
    }
    wgpuBufferUnmap(G.buf_readback);
    return rc;
}

void vitro_host_shutdown(void) {
    destroy_targets();
    if (G.buf_scene_params) wgpuBufferRelease(G.buf_scene_params);
    if (G.buf_kw_d1) wgpuBufferRelease(G.buf_kw_d1);
    if (G.buf_kw_d2) wgpuBufferRelease(G.buf_kw_d2);
    if (G.buf_kw_d3) wgpuBufferRelease(G.buf_kw_d3);
    if (G.buf_kw_u1) wgpuBufferRelease(G.buf_kw_u1);
    if (G.buf_kw_u2) wgpuBufferRelease(G.buf_kw_u2);
    if (G.buf_glass_frame) wgpuBufferRelease(G.buf_glass_frame);
    if (G.buf_ui_params) wgpuBufferRelease(G.buf_ui_params);
    if (G.buf_ui_rects) wgpuBufferRelease(G.buf_ui_rects);
    if (G.buf_ui_glyphs) wgpuBufferRelease(G.buf_ui_glyphs);
    if (G.buf_font_bits) wgpuBufferRelease(G.buf_font_bits);
    if (G.linear_sampler) wgpuSamplerRelease(G.linear_sampler);
    if (G.pipe_scene) wgpuRenderPipelineRelease(G.pipe_scene);
    if (G.pipe_kw_down) wgpuRenderPipelineRelease(G.pipe_kw_down);
    if (G.pipe_kw_up) wgpuRenderPipelineRelease(G.pipe_kw_up);
    if (G.pipe_glass) wgpuRenderPipelineRelease(G.pipe_glass);
    if (G.pipe_ui) wgpuRenderPipelineRelease(G.pipe_ui);
    if (G.queue) wgpuQueueRelease(G.queue);
    if (G.device) wgpuDeviceRelease(G.device);
    if (G.adapter) wgpuAdapterRelease(G.adapter);
    if (G.surface) wgpuSurfaceRelease(G.surface);
    if (G.instance) wgpuInstanceRelease(G.instance);
#ifdef _WIN32
    if (G.hwnd) DestroyWindow(G.hwnd);
#endif
}
