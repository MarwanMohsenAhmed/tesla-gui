#ifndef VITRO_HOST_H
#define VITRO_HOST_H

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

#define VITRO_MAX_PILLS 8
#define VITRO_MAX_UI_RECTS 256
#define VITRO_MAX_GLYPHS 2048

typedef struct VitroInput {
    float mouse_x;
    float mouse_y;
    int32_t mouse_down;
    int32_t mouse_just_pressed;
    int32_t mouse_just_released;
    int32_t key_toggle_variant; /* 'R' key */
    int32_t key_reset;          /* '0' or Home key */
    int32_t key_screenshot;     /* 'S' key */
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
    float press_amount;     /* 0..1 spring-driven squish/bloom */
    int32_t variant;        /* 0 = Regular, 1 = Clear */
    int32_t selected;       /* 1 = draw subtle editor selection outline */
    float _pad;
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

typedef struct VitroGlyph {
    float x;
    float y;
    float scale;
    uint32_t ch;
    float r;
    float g;
    float b;
    float a;
} VitroGlyph;

typedef struct VitroFrameStats {
    float cpu_ms;
    float gpu_submit_ms;
    int32_t scene_rebuilt;
    int32_t backend_id; /* 1 = D3D12, 2 = Vulkan, 3 = Metal, 0 = Other */
} VitroFrameStats;

/* Lifecycle */
int32_t vitro_host_init(int32_t width, int32_t height, int32_t headless);
void vitro_host_shutdown(void);

/* Polling & presentation */
void vitro_host_poll_input(VitroInput *out_input);
void vitro_host_clear_ui(void);
void vitro_host_push_pill(const VitroGlassPill *pill);
void vitro_host_push_rect(const VitroUiRect *rect);
void vitro_host_push_text(float x, float y, float scale, const char *text, float r, float g, float b, float a);
void vitro_host_render_frame(int32_t scene_dirty, VitroFrameStats *out_stats);
int32_t vitro_host_save_png(const char *path);

#ifdef __cplusplus
}
#endif

#endif /* VITRO_HOST_H */
