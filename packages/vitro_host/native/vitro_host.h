#ifndef VITRO_HOST_H
#define VITRO_HOST_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define VITRO_MAX_PILLS 64
#define VITRO_MAX_UI_RECTS 768
#define VITRO_MAX_GLYPHS 4096

/* Honest 2-mode render architecture (Brief 100):
 * Only two visually distinct modes exist:
 *   0 = solid (direct-to-swapchain opaque UI, zero glass/blur cost, 0% idle GPU)
 *   1 = glass (Liquid Glass UI using the fastest 2-pass half-res Kawase blur)
 * Legacy aliases (SOLID_FAST, GLASS_FULL, GLASS_LIGHT, SAVER) map cleanly to 0/1. */
#define VITRO_RENDER_MODE_SOLID       0  /* Direct-to-swapchain solid UI, 0 blur passes */
#define VITRO_RENDER_MODE_GLASS       1  /* Liquid Glass UI, 2-pass half-res Kawase blur */
#define VITRO_RENDER_MODE_SOLID_FAST  0  /* Legacy alias -> SOLID */
#define VITRO_RENDER_MODE_GLASS_FULL  1  /* Legacy alias -> GLASS */
#define VITRO_RENDER_MODE_GLASS_LIGHT 1  /* Legacy alias -> GLASS */
#define VITRO_RENDER_MODE_SAVER       0  /* Legacy alias -> SOLID */

#define VITRO_FPS_CAP_UNLIMITED 0
#define VITRO_FPS_CAP_24        24
#define VITRO_FPS_CAP_30        30
#define VITRO_FPS_CAP_60        60

typedef struct VitroInput {
    float mouse_x;
    float mouse_y;
    int32_t mouse_down;
    int32_t mouse_just_pressed;
    int32_t mouse_just_released;
    int32_t key_toggle_variant;
    int32_t key_reset;
    int32_t key_screenshot;
    int32_t key_tab;
    int32_t key_activate;
    int32_t key_activate_held;
    int32_t key_toggle_loading;
    int32_t key_left;
    int32_t key_right;
    int32_t key_up;
    int32_t key_down;
    int32_t key_backspace;
    int32_t key_delete;
    int32_t key_home;
    int32_t key_end;
    int32_t key_escape;
    int32_t key_enter;
    int32_t key_shift;
    int32_t key_ctrl;
    int32_t key_select_all;
    int32_t key_copy;
    int32_t key_paste;
    int32_t key_cut;
    int32_t key_undo;
    int32_t key_redo;
    int32_t key_duplicate;
    int32_t key_save;
    int32_t key_cycle_render_mode;
    int32_t key_cycle_fps_cap;
    int32_t char_count;
    int32_t char_0;
    int32_t char_1;
    int32_t char_2;
    int32_t char_3;
    int32_t window_width;
    int32_t window_height;
    int32_t resized;
    int32_t should_close;
    float dt_sec;
} VitroInput;

typedef struct VitroGlassPill {
    float cx;
    float cy;
    float half_w;
    float half_h;
    float radius;
    float refraction_strength;
    float bevel_width_px;
    float blur_mix;
    float rim_intensity;
    float dispersion;
    float tint_alpha;
    float clarity;
    float press_amount;
    float hover_amount;
    float focus_amount;
    float loading_phase;
    float tint_r;
    float tint_g;
    float tint_b;
    float smooth_min_k;
    int32_t variant;     /* 0=Regular, 1=Clear, 2=Prominent, 3=Destructive */
    int32_t selected;
    int32_t disabled;
    int32_t group_id;    /* 0=standalone, 1=GlassContainer smooth-min cluster, 2=LiquidLens overlay thumb */
} VitroGlassPill;

typedef struct VitroUiRect {
    float x;
    float y;
    float w;
    float h;
    float radius;
    float r;
    float g;
    float b;
    float a;
    float border_px;
    float br;
    float bg;
    float bb;
    float ba;
    float _pad0;
    float _pad1;
} VitroUiRect;

typedef struct VitroFrameStats {
    float cpu_ms;
    float gpu_submit_ms;
    int32_t scene_rebuilt;      /* -1=idle skipped (0 GPU), 0=full cached, 1=scene+blur rebuilt, 2=partial damage-region redraw */
    int32_t backend_id;         /* 1=D3D12, 2=Vulkan, 3=Metal, 4=WebGPU, 0=Other */
    int32_t render_mode;        /* 0=solid, 1=glass */
    int32_t fps_cap;            /* 0=unlimited, 24, 30, 60 */
    int32_t effective_fps_cap;  /* active enforced FPS cap (0=unlimited, 24, 30, 60) */
    int32_t blur_passes;        /* 0 (solid), 2 (glass 2-pass half-res Kawase) */
    int32_t pill_count;         /* active glass pills rendered (0 in solid) */
    float paced_wait_ms;        /* frame-pacing sleep duration in ms */
} VitroFrameStats;

#define VITRO_BACKEND_AUTO   0  /* Default: D3D12-first on Windows (Vulkan fallback), Vulkan on Linux, Metal on macOS */
#define VITRO_BACKEND_D3D12  1  /* Explicit DirectX 12 (Windows) */
#define VITRO_BACKEND_VULKAN 2  /* Explicit Vulkan (Windows / Linux) */
#define VITRO_BACKEND_METAL  3  /* Explicit Metal (macOS) */
#define VITRO_BACKEND_WEBGPU 4  /* Browser WebGPU (Web/WASM) */

/* mode: 0 = auto, 1 = d3d12, 2 = vulkan, 3 = metal, 4 = webgpu */
void vitro_host_set_backend(int32_t mode);
void vitro_host_set_render_mode(int32_t mode);
int32_t vitro_host_get_render_mode(void);
void vitro_host_set_fps_cap(int32_t fps_cap);
int32_t vitro_host_get_fps_cap(void);
int32_t vitro_host_get_effective_fps_cap(void);
void vitro_host_set_wallpaper(int32_t wallpaper_id);
int32_t vitro_host_load_wallpaper_image(const char* path);
void vitro_host_set_wallpaper_fade(float fade_t);
int32_t vitro_host_scan_dir(const char* dir_path);
int32_t vitro_host_scan_entry_len(int32_t idx);
int32_t vitro_host_scan_entry_byte(int32_t idx, int32_t byte_idx);
int32_t vitro_host_get_exe_dir_len(void);
int32_t vitro_host_get_exe_dir_byte(int32_t idx);
int32_t vitro_host_file_exists(const char* path);
int32_t vitro_host_mkdir(const char* path);
int32_t vitro_host_download_file(const char* url, const char* dest_path);
int32_t vitro_host_init(int32_t width, int32_t height, int32_t headless);
void vitro_host_shutdown(void);
void vitro_host_poll_input(VitroInput* out_input);
void vitro_host_clear_ui(void);
void vitro_host_set_font_family(int32_t family);
void vitro_host_set_ui_clip(float x, float y, float w, float h);
void vitro_host_clear_ui_clip(void);
void vitro_host_clipboard_set(const char* text);
int32_t vitro_host_clipboard_get_len(void);
int32_t vitro_host_clipboard_get_byte(int32_t idx);
void vitro_host_push_pill(const VitroGlassPill* pill);
void vitro_host_push_rect(const VitroUiRect* rect);
void vitro_host_push_text(float x, float y, float scale, const char* text, float r, float g, float b, float a);
float vitro_host_measure_text(float scale, const char* text);
void vitro_host_render_frame(int32_t scene_dirty, VitroFrameStats* out_stats);
void vitro_host_profile_passes(float* out_blit_ms, float* out_glass_ms, float* out_ui_ms, float* out_glyph_ms);
void vitro_host_profile_damage_passes(float dx, float dy, float dw, float dh, float* out_blit_ms, float* out_glass_ms, float* out_ui_ms, float* out_glyph_ms);
int32_t vitro_host_save_png(const char* path);
int32_t vitro_host_verify_png(const char* path, int32_t* out_w, int32_t* out_h);
void vitro_host_web_set_app_handle(uint64_t handle);
uint64_t vitro_host_web_get_app_handle(void);

#ifdef __cplusplus
}
#endif

#endif /* VITRO_HOST_H */
