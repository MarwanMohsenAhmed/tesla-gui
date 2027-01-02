/* ============================================================================
 * Vitro Platform Backend: Windows (Win32)
 *
 * Extracted from the original monolithic vitro_host.c (Phase 0 PAL refactor).
 * Preserves exact Windows Win32 windowing, HWND WebGPU surface creation,
 * keyboard/pointer/text input, MsgWaitForMultipleObjectsEx 0%-idle-GPU sleep,
 * Win32 CF_UNICODETEXT clipboard, executable path resolution, and curl.exe
 * wallpaper caching with zero behavioral regressions.
 * ============================================================================ */

#include "vitro_platform.h"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <windowsx.h>
#include <direct.h>
#include <sys/stat.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct VitroPlatformState {
    HWND hwnd;
    HINSTANCE hinst;
    int32_t logical_w;
    int32_t logical_h;
    int32_t phys_w;
    int32_t phys_h;
    float dpi_scale;
    VitroInput* pending_input;
    int32_t* force_redraw;
};

/* Active Win32 platform instance used by the static WndProc callback. */
static VitroPlatformState* g_win32_plat = NULL;

double vitro_plat_now_sec(void) {
    static LARGE_INTEGER freq = {0};
    if (freq.QuadPart == 0) {
        QueryPerformanceFrequency(&freq);
    }
    LARGE_INTEGER ctr;
    QueryPerformanceCounter(&ctr);
    return (double)ctr.QuadPart / (double)freq.QuadPart;
}

int32_t vitro_plat_default_backend(void) {
    /* D3D12-first on Windows (lower motion GPU overhead: ~9% vs Vulkan ~13%). */
    return VITRO_BACKEND_D3D12;
}

int32_t vitro_plat_fallback_backend(void) {
    return VITRO_BACKEND_VULKAN;
}

int vitro_plat_supports_backend(int32_t backend_mode) {
    return (backend_mode == VITRO_BACKEND_D3D12 ||
            backend_mode == VITRO_BACKEND_VULKAN) ? 1 : 0;
}

static LRESULT CALLBACK vitro_win32_wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    VitroPlatformState* p = g_win32_plat;
    VitroInput* in = p ? p->pending_input : NULL;
    int32_t* force_redraw = p ? p->force_redraw : NULL;

    switch (msg) {
        case WM_CLOSE:
        case WM_DESTROY:
            if (in) in->should_close = 1;
            PostQuitMessage(0);
            return 0;
        case WM_SIZE: {
            int nw = LOWORD(lp);
            int nh = HIWORD(lp);
            if (p && nw > 64 && nh > 64 && (nw != p->logical_w || nh != p->logical_h)) {
                p->logical_w = nw;
                p->logical_h = nh;
                p->phys_w = nw;
                p->phys_h = nh;
                p->dpi_scale = 1.0f;
                if (in) {
                    in->window_width = nw;
                    in->window_height = nh;
                    in->resized = 1;
                }
                if (force_redraw) *force_redraw = 1;
            }
            return 0;
        }
        case WM_PAINT:
            ValidateRect(hwnd, NULL);
            if (force_redraw) *force_redraw = 1;
            return 0;
        case WM_SETFOCUS:
            if (force_redraw) *force_redraw = 1;
            return 0;
        case WM_MOUSEMOVE:
            if (in) {
                in->mouse_x = (float)GET_X_LPARAM(lp);
                in->mouse_y = (float)GET_Y_LPARAM(lp);
            }
            return 0;
        case WM_LBUTTONDOWN:
            SetCapture(hwnd);
            if (in) {
                in->mouse_x = (float)GET_X_LPARAM(lp);
                in->mouse_y = (float)GET_Y_LPARAM(lp);
                in->mouse_down = 1;
                in->mouse_just_pressed = 1;
            }
            return 0;
        case WM_LBUTTONUP:
            ReleaseCapture();
            if (in) {
                in->mouse_x = (float)GET_X_LPARAM(lp);
                in->mouse_y = (float)GET_Y_LPARAM(lp);
                in->mouse_down = 0;
                in->mouse_just_released = 1;
            }
            return 0;
        case WM_CAPTURECHANGED:
            if (in && (HWND)lp != hwnd && in->mouse_down) {
                in->mouse_down = 0;
                in->mouse_just_released = 1;
            }
            return 0;
        case WM_KILLFOCUS:
            if (in) {
                if (in->mouse_down) {
                    in->mouse_down = 0;
                    in->mouse_just_released = 1;
                }
                in->key_activate_held = 0;
                in->key_shift = 0;
                in->key_ctrl = 0;
            }
            return 0;
        case WM_CHAR: {
            if (in) {
                uint32_t cp = (uint32_t)wp;
                if (cp >= 32u && cp != 127u) {
                    int c = in->char_count;
                    if (c == 0) in->char_0 = (int32_t)cp;
                    else if (c == 1) in->char_1 = (int32_t)cp;
                    else if (c == 2) in->char_2 = (int32_t)cp;
                    else if (c == 3) in->char_3 = (int32_t)cp;
                    if (c < 4) in->char_count = c + 1;
                }
            }
            return 0;
        }
        case WM_KEYDOWN: {
            if (in) {
                int is_repeat = ((lp & (1 << 30)) != 0);
                int shift_dn = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
                int ctrl_dn = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
                in->key_shift = shift_dn ? 1 : 0;
                in->key_ctrl = ctrl_dn ? 1 : 0;
                if (!is_repeat) {
                    if (wp == 'R' && !ctrl_dn) in->key_toggle_variant = 1;
                    if (wp == '0' && !ctrl_dn) in->key_reset = 1;
                    if (wp == 'S' && !ctrl_dn) in->key_screenshot = 1;
                    if (wp == 'S' && ctrl_dn)  in->key_save = 1;
                    if (wp == 'D' && ctrl_dn)  in->key_duplicate = 1;
                    if (wp == VK_F6 || (wp == 'M' && ctrl_dn)) in->key_cycle_render_mode = 1;
                    if (wp == VK_F7 || (wp == 'F' && ctrl_dn)) in->key_cycle_fps_cap = 1;
                    if (wp == 'L' && !ctrl_dn) in->key_toggle_loading = 1;
                    if (wp == 'A' && ctrl_dn)  in->key_select_all = 1;
                    if (wp == 'C' && ctrl_dn)  in->key_copy = 1;
                    if (wp == 'V' && ctrl_dn)  in->key_paste = 1;
                    if (wp == 'X' && ctrl_dn)  in->key_cut = 1;
                    if (wp == 'Z' && ctrl_dn && !shift_dn) in->key_undo = 1;
                    if ((wp == 'Y' && ctrl_dn) || (wp == 'Z' && ctrl_dn && shift_dn)) in->key_redo = 1;
                    if (wp == VK_TAB) in->key_tab = 1;
                    if (wp == VK_SPACE || wp == VK_RETURN) {
                        in->key_activate = 1;
                        in->key_activate_held = 1;
                    }
                    if (wp == VK_RETURN) in->key_enter = 1;
                    if (wp == VK_ESCAPE) in->key_escape = 1;
                }
                if (wp == VK_LEFT) in->key_left = 1;
                if (wp == VK_RIGHT) in->key_right = 1;
                if (wp == VK_UP) in->key_up = 1;
                if (wp == VK_DOWN) in->key_down = 1;
                if (wp == VK_BACK) in->key_backspace = 1;
                if (wp == VK_DELETE) in->key_delete = 1;
                if (wp == VK_HOME) in->key_home = 1;
                if (wp == VK_END) in->key_end = 1;
            }
            return 0;
        }
        case WM_KEYUP:
            if (in) {
                if (wp == VK_SPACE || wp == VK_RETURN) {
                    in->key_activate_held = 0;
                }
                if (wp == VK_SHIFT) in->key_shift = 0;
                if (wp == VK_CONTROL) in->key_ctrl = 0;
            }
            return 0;
        default:
            return DefWindowProcA(hwnd, msg, wp, lp);
    }
}

int vitro_plat_init_window(
    VitroPlatformState** out_plat,
    int32_t width,
    int32_t height,
    const char* title,
    VitroInput* pending_input,
    int32_t* force_redraw
) {
    if (!out_plat) return VITRO_PLAT_ERR;
    *out_plat = NULL;

    SetProcessDPIAware();

    VitroPlatformState* p = (VitroPlatformState*)calloc(1, sizeof(VitroPlatformState));
    if (!p) return VITRO_PLAT_ERR;

    p->logical_w = width;
    p->logical_h = height;
    p->phys_w = width;
    p->phys_h = height;
    p->dpi_scale = 1.0f;
    p->pending_input = pending_input;
    p->force_redraw = force_redraw;
    p->hinst = GetModuleHandleA(NULL);
    g_win32_plat = p;

    WNDCLASSA wc = {0};
    wc.lpfnWndProc = vitro_win32_wnd_proc;
    wc.hInstance = p->hinst;
    wc.lpszClassName = "VitroGlassWindowClass";
    wc.hCursor = LoadCursorA(NULL, IDC_ARROW);
    RegisterClassA(&wc);

    RECT rc = {0, 0, width, height};
    AdjustWindowRect(&rc, WS_OVERLAPPEDWINDOW, FALSE);
    p->hwnd = CreateWindowExA(
        0,
        wc.lpszClassName,
        title ? title : "Tesla / Vitro - Liquid Glass Sandbox Studio",
        WS_OVERLAPPEDWINDOW | WS_VISIBLE,
        CW_USEDEFAULT, CW_USEDEFAULT,
        rc.right - rc.left, rc.bottom - rc.top,
        NULL, NULL, p->hinst, NULL
    );
    if (!p->hwnd) {
        g_win32_plat = NULL;
        free(p);
        return VITRO_PLAT_ERR;
    }

    RECT cr = {0};
    if (GetClientRect(p->hwnd, &cr)) {
        int cw = cr.right - cr.left;
        int ch = cr.bottom - cr.top;
        if (cw > 64 && ch > 64) {
            p->logical_w = cw;
            p->logical_h = ch;
            p->phys_w = cw;
            p->phys_h = ch;
            if (pending_input) {
                pending_input->window_width = cw;
                pending_input->window_height = ch;
            }
        }
    }

    *out_plat = p;
    return VITRO_PLAT_OK;
}

void vitro_plat_shutdown_window(VitroPlatformState* plat) {
    if (!plat) return;
    if (plat->hwnd) {
        DestroyWindow(plat->hwnd);
        plat->hwnd = NULL;
    }
    if (g_win32_plat == plat) {
        g_win32_plat = NULL;
    }
    free(plat);
}

WGPUSurface vitro_plat_create_surface(VitroPlatformState* plat, WGPUInstance instance) {
    if (!plat || !plat->hwnd || !instance) return NULL;
    WGPUSurfaceSourceWindowsHWND src = WGPU_SURFACE_SOURCE_WINDOWS_HWND_INIT;
    src.hinstance = plat->hinst;
    src.hwnd = plat->hwnd;
    WGPUSurfaceDescriptor sdesc = WGPU_SURFACE_DESCRIPTOR_INIT;
    sdesc.nextInChain = &src.chain;
    return wgpuInstanceCreateSurface(instance, &sdesc);
}

void vitro_plat_get_surface_size(
    VitroPlatformState* plat,
    int32_t* out_logical_w,
    int32_t* out_logical_h,
    int32_t* out_phys_w,
    int32_t* out_phys_h,
    float* out_dpi_scale
) {
    if (!plat) return;
    if (out_logical_w) *out_logical_w = plat->logical_w;
    if (out_logical_h) *out_logical_h = plat->logical_h;
    if (out_phys_w)    *out_phys_w    = plat->phys_w;
    if (out_phys_h)    *out_phys_h    = plat->phys_h;
    if (out_dpi_scale) *out_dpi_scale = plat->dpi_scale;
}

void vitro_plat_poll_events(
    VitroPlatformState* plat,
    VitroInput* pending_input,
    int32_t* force_redraw
) {
    if (!plat) return;
    plat->pending_input = pending_input;
    plat->force_redraw = force_redraw;
    MSG msg;
    while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) {
        if (msg.message == WM_QUIT && pending_input) {
            pending_input->should_close = 1;
        }
        TranslateMessage(&msg);
        DispatchMessageA(&msg);
    }
}

void vitro_plat_wait_idle(
    VitroPlatformState* plat,
    int is_solid_frame,
    int timeout_ms,
    VitroInput* pending_input,
    int has_ui_rects,
    VitroPointInUiFn point_in_ui_fn
) {
    if (!plat) return;
    if (is_solid_frame) {
        /* Rank 2: true event-driven sleep (INFINITE) with background WM_MOUSEMOVE
         * filtering outside all submitted UI bounds when idle in Solid mode. */
        for (;;) {
            MsgWaitForMultipleObjectsEx(0, NULL, INFINITE, QS_ALLINPUT, MWMO_INPUTAVAILABLE);
            MSG msg;
            if (!PeekMessageA(&msg, NULL, 0, 0, PM_NOREMOVE)) {
                break;
            }
            if (msg.message == WM_MOUSEMOVE &&
                msg.hwnd == plat->hwnd &&
                pending_input &&
                !pending_input->mouse_down &&
                has_ui_rects &&
                point_in_ui_fn) {
                float nx = (float)GET_X_LPARAM(msg.lParam);
                float ny = (float)GET_Y_LPARAM(msg.lParam);
                if (!point_in_ui_fn(pending_input->mouse_x, pending_input->mouse_y, 8.0f) &&
                    !point_in_ui_fn(nx, ny, 8.0f)) {
                    PeekMessageA(&msg, NULL, WM_MOUSEMOVE, WM_MOUSEMOVE, PM_REMOVE);
                    pending_input->mouse_x = nx;
                    pending_input->mouse_y = ny;
                    continue;
                }
            }
            break;
        }
    } else {
        DWORD wait_ms = (timeout_ms > 0) ? (DWORD)timeout_ms : 50u;
        MsgWaitForMultipleObjects(0, NULL, FALSE, wait_ms, QS_ALLINPUT);
    }
}

int vitro_plat_check_urgent_quit(VitroPlatformState* plat) {
    MSG msg;
    if (PeekMessageA(&msg, NULL, WM_QUIT, WM_QUIT, PM_NOREMOVE)) return 1;
    if (plat && plat->hwnd && PeekMessageA(&msg, plat->hwnd, WM_CLOSE, WM_CLOSE, PM_NOREMOVE)) return 1;
    return 0;
}

void vitro_plat_clipboard_set(VitroPlatformState* plat, const char* utf8) {
    if (!utf8) utf8 = "";
    size_t n = strlen(utf8);
    HWND owner = plat ? plat->hwnd : NULL;
    if (OpenClipboard(owner)) {
        EmptyClipboard();
        HGLOBAL hg = GlobalAlloc(GMEM_MOVEABLE, (n + 1) * sizeof(wchar_t));
        if (hg) {
            wchar_t* dst = (wchar_t*)GlobalLock(hg);
            if (dst) {
                for (size_t i = 0; i < n; i++) dst[i] = (wchar_t)(uint8_t)utf8[i];
                dst[n] = 0;
                GlobalUnlock(hg);
                if (!SetClipboardData(CF_UNICODETEXT, hg)) GlobalFree(hg);
            } else {
                GlobalFree(hg);
            }
        }
        CloseClipboard();
    }
}

int vitro_plat_clipboard_get(VitroPlatformState* plat, char* buf, size_t cap) {
    if (!buf || cap == 0) return 0;
    int got = 0;
    HWND owner = plat ? plat->hwnd : NULL;
    if (OpenClipboard(owner)) {
        HANDLE h = GetClipboardData(CF_UNICODETEXT);
        if (h) {
            const wchar_t* src = (const wchar_t*)GlobalLock(h);
            if (src) {
                size_t out_i = 0;
                for (size_t i = 0; src[i] && out_i + 1 < cap; i++) {
                    wchar_t wc = src[i];
                    if (wc >= 32 && wc <= 126) buf[out_i++] = (char)wc;
                }
                buf[out_i] = '\0';
                got = 1;
                GlobalUnlock(h);
            }
        }
        CloseClipboard();
    }
    return got;
}

void vitro_plat_get_exe_dir(char* buf, size_t cap) {
    if (!buf || cap < 2) return;
    buf[0] = '.';
    buf[1] = '\0';
    char tmp[512];
    DWORD n = GetModuleFileNameA(NULL, tmp, (DWORD)sizeof(tmp) - 1);
    if (n > 0 && n < sizeof(tmp)) {
        tmp[n] = '\0';
        for (DWORD i = 0; i < n; i++) {
            if (tmp[i] == '\\') tmp[i] = '/';
        }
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
    _mkdir(path);
    struct stat st;
    return (stat(path, &st) == 0) ? 1 : 0;
}

static void win32_scan_dir_rec(const char* base_dir, int depth, int max_depth, VitroScanEntryFn on_file, void* user_data) {
    if (!base_dir || !base_dir[0] || depth > max_depth || !on_file) return;
    char pattern[512];
    snprintf(pattern, sizeof(pattern), "%s\\*", base_dir);
    WIN32_FIND_DATAA fd;
    HANDLE h = FindFirstFileA(pattern, &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        if (fd.cFileName[0] == '.') continue;
        char full[512];
        snprintf(full, sizeof(full), "%s/%s", base_dir, fd.cFileName);
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            win32_scan_dir_rec(full, depth + 1, max_depth, on_file, user_data);
        } else {
            on_file(full, user_data);
        }
    } while (FindNextFileA(h, &fd));
    FindClose(h);
}

void vitro_plat_scan_dir(
    const char* base_dir,
    int max_depth,
    VitroScanEntryFn on_file,
    void* user_data
) {
    win32_scan_dir_rec(base_dir, 0, max_depth, on_file, user_data);
}

int vitro_plat_download_file(const char* url, const char* tmp_path) {
    if (!url || !tmp_path) return -1;
    char cmd[2048];
    snprintf(cmd, sizeof(cmd),
        "curl.exe -fsSL --max-time 18 -A \"Mozilla/5.0 (compatible; Vitro-Wallpaper-Cache/0.9)\" -o \"%s\" \"%s\" >NUL 2>&1",
        tmp_path, url);
    return system(cmd);
}
