/* ============================================================================
 * Vitro Platform Backend: POSIX Headless Stub (Phase 0 placeholder for Linux)
 *
 * Preserves the exact pre-Phase-0 POSIX headless behavior (clock_gettime,
 * Vulkan headless backend, opendir/readdir, /proc/self/exe, mkdir, curl) so
 * Linux builds continue to compile and run headless cleanly after Phase 0.
 *
 * Replaced in Phase 1 by native/vitro_platform_linux.c (Wayland + X11).
 * ============================================================================ */

#include "vitro_platform.h"

#include <dirent.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

struct VitroPlatformState {
    int _unused;
};

double vitro_plat_now_sec(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + (double)ts.tv_nsec * 1e-9;
}

int32_t vitro_plat_default_backend(void) {
    return VITRO_BACKEND_VULKAN;
}

int32_t vitro_plat_fallback_backend(void) {
    return 0;
}

int vitro_plat_supports_backend(int32_t backend_mode) {
    return (backend_mode == VITRO_BACKEND_VULKAN) ? 1 : 0;
}

int vitro_plat_init_window(
    VitroPlatformState** out_plat,
    int32_t width,
    int32_t height,
    const char* title,
    VitroInput* pending_input,
    int32_t* force_redraw
) {
    (void)width;
    (void)height;
    (void)title;
    (void)pending_input;
    (void)force_redraw;
    if (out_plat) *out_plat = NULL;
    return VITRO_PLAT_HEADLESS_ONLY;
}

void vitro_plat_shutdown_window(VitroPlatformState* plat) {
    (void)plat;
}

WGPUSurface vitro_plat_create_surface(VitroPlatformState* plat, WGPUInstance instance) {
    (void)plat;
    (void)instance;
    return NULL;
}

void vitro_plat_get_surface_size(
    VitroPlatformState* plat,
    int32_t* out_logical_w,
    int32_t* out_logical_h,
    int32_t* out_phys_w,
    int32_t* out_phys_h,
    float* out_dpi_scale
) {
    (void)plat;
    (void)out_logical_w;
    (void)out_logical_h;
    (void)out_phys_w;
    (void)out_phys_h;
    if (out_dpi_scale) *out_dpi_scale = 1.0f;
}

void vitro_plat_poll_events(
    VitroPlatformState* plat,
    VitroInput* pending_input,
    int32_t* force_redraw
) {
    (void)plat;
    (void)pending_input;
    (void)force_redraw;
}

void vitro_plat_wait_idle(
    VitroPlatformState* plat,
    int is_solid_frame,
    int timeout_ms,
    VitroInput* pending_input,
    int has_ui_rects,
    VitroPointInUiFn point_in_ui_fn
) {
    (void)plat;
    (void)is_solid_frame;
    (void)timeout_ms;
    (void)pending_input;
    (void)has_ui_rects;
    (void)point_in_ui_fn;
}

int vitro_plat_check_urgent_quit(VitroPlatformState* plat) {
    (void)plat;
    return 0;
}

void vitro_plat_clipboard_set(VitroPlatformState* plat, const char* utf8) {
    (void)plat;
    (void)utf8;
}

int vitro_plat_clipboard_get(VitroPlatformState* plat, char* buf, size_t cap) {
    (void)plat;
    (void)buf;
    (void)cap;
    return 0;
}

void vitro_plat_get_exe_dir(char* buf, size_t cap) {
    if (!buf || cap < 2) return;
    buf[0] = '.';
    buf[1] = '\0';
    char tmp[512];
    ssize_t n = readlink("/proc/self/exe", tmp, sizeof(tmp) - 1);
    if (n > 0 && n < (ssize_t)sizeof(tmp)) {
        tmp[n] = '\0';
        char* slash = strrchr(tmp, '/');
        if (slash) {
            *slash = '\0';
            snprintf(buf, cap, "%s", tmp);
        }
    }
}

int vitro_plat_file_exists(const char* path) {
    if (!path || !path[0]) return 0;
    struct stat st;
    if (stat(path, &st) != 0) return 0;
    return (st.st_size > 0) ? 1 : 0;
}

int vitro_plat_mkdir(const char* path) {
    if (!path || !path[0]) return 0;
    mkdir(path, 0755);
    struct stat st;
    return (stat(path, &st) == 0) ? 1 : 0;
}

static void posix_scan_dir_rec(const char* base_dir, int depth, int max_depth, VitroScanEntryFn on_file, void* user_data) {
    if (!base_dir || !base_dir[0] || depth > max_depth || !on_file) return;
    DIR* d = opendir(base_dir);
    if (!d) return;
    struct dirent* ent;
    while ((ent = readdir(d)) != NULL) {
        if (ent->d_name[0] == '.') continue;
        char full[512];
        snprintf(full, sizeof(full), "%s/%s", base_dir, ent->d_name);
        struct stat st;
        if (stat(full, &st) != 0) continue;
        if (S_ISDIR(st.st_mode)) {
            posix_scan_dir_rec(full, depth + 1, max_depth, on_file, user_data);
        } else if (S_ISREG(st.st_mode)) {
            on_file(full, user_data);
        }
    }
    closedir(d);
}

void vitro_plat_scan_dir(
    const char* base_dir,
    int max_depth,
    VitroScanEntryFn on_file,
    void* user_data
) {
    posix_scan_dir_rec(base_dir, 0, max_depth, on_file, user_data);
}

int vitro_plat_download_file(const char* url, const char* tmp_path) {
    if (!url || !tmp_path) return -1;
    char cmd[2048];
    snprintf(cmd, sizeof(cmd),
        "curl -fsSL --max-time 18 -A 'Mozilla/5.0 (compatible; Vitro-Wallpaper-Cache/0.9)' -o '%s' '%s' >/dev/null 2>&1",
        tmp_path, url);
    return system(cmd);
}
