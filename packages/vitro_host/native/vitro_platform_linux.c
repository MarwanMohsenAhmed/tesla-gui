/* ============================================================================
 * Vitro Platform Backend: Linux (Wayland primary + X11 fallback, Vulkan)
 *
 * Implements the internal Platform Abstraction Layer (vitro_platform.h) for
 * Linux desktop and headless CI environments:
 *   - Runtime display protocol selection: WAYLAND_DISPLAY (primary) ->
 *     DISPLAY (X11 fallback), overridable via VITRO_LINUX_DISPLAY=wayland|x11|headless.
 *   - Zero link-time GUI library dependencies: libwayland-client.so.0,
 *     libxkbcommon.so.0, and libX11.so.6 are loaded dynamically via dlopen()
 *     so headless servers without desktop libraries link and run cleanly.
 *   - Wayland interactive host: wl_compositor, xdg_wm_base/xdg_surface/
 *     xdg_toplevel, wl_seat (wl_pointer + wl_keyboard + xkbcommon),
 *     wp_fractional_scale_v1 + wl_output/wl_surface HiDPI scaling,
 *     wl_data_device clipboard, and WGPUSurfaceSourceWaylandSurface.
 *   - X11 fallback host: Xlib window, WM_DELETE_WINDOW, KeyPress/KeyRelease,
 *     ButtonPress/ButtonRelease, MotionNotify, ConfigureNotify, FocusIn/Out,
 *     CLIPBOARD selection ownership/requests, and WGPUSurfaceSourceXlibWindow.
 *   - Event-driven idle sleep via poll() on the Wayland/X11 socket fd,
 *     filtering background pointer motion outside submitted UI bounds in
 *     Solid mode (0% idle GPU) and sleeping up to timeout_ms (50 ms) in Glass.
 *   - POSIX utilities: clock_gettime(CLOCK_MONOTONIC), /proc/self/exe,
 *     stat/mkdir/opendir, and curl wallpaper caching.
 * ============================================================================ */

#define _POSIX_C_SOURCE 200809L

#include "vitro_platform.h"

#include <ctype.h>
#include <dirent.h>
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <math.h>
#include <poll.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

/* ============================================================================
 * Minimal Self-Contained ABI Declarations for dlopen() Libraries
 * (Matches upstream libwayland-client, libxkbcommon, and libX11 C ABIs)
 * ============================================================================ */

/* --- Wayland Core Types --- */
struct wl_proxy;
struct wl_display;
struct wl_registry;
struct wl_compositor;
struct wl_surface;
struct wl_seat;
struct wl_pointer;
struct wl_keyboard;
struct wl_output;
struct wl_data_device_manager;
struct wl_data_device;
struct wl_data_source;
struct wl_data_offer;
struct xdg_wm_base;
struct xdg_surface;
struct xdg_toplevel;
struct wp_fractional_scale_manager_v1;
struct wp_fractional_scale_v1;

typedef int32_t wl_fixed_t;

struct wl_array {
    size_t size;
    size_t alloc;
    void* data;
};

struct wl_interface;
struct wl_message {
    const char* name;
    const char* signature;
    const struct wl_interface** types;
};

struct wl_interface {
    const char* name;
    int version;
    int method_count;
    const struct wl_message* methods;
    int event_count;
    const struct wl_message* events;
};

#define WL_MARSHAL_FLAG_DESTROY (1u << 0)
#define WL_SEAT_CAPABILITY_POINTER  1u
#define WL_SEAT_CAPABILITY_KEYBOARD 2u
#define WL_POINTER_BUTTON_STATE_RELEASED 0u
#define WL_POINTER_BUTTON_STATE_PRESSED  1u
#define WL_KEYBOARD_KEYMAP_FORMAT_XKB_V1 1u
#define WL_KEYBOARD_KEY_STATE_RELEASED   0u
#define WL_KEYBOARD_KEY_STATE_PRESSED    1u
#define LINUX_BTN_LEFT 0x110u

static double wl_fixed_to_dbl(wl_fixed_t f) {
    return (double)f / 256.0;
}

/* --- xkbcommon Types --- */
struct xkb_context;
struct xkb_keymap;
struct xkb_state;
typedef uint32_t xkb_keycode_t;
typedef uint32_t xkb_keysym_t;
typedef uint32_t xkb_mod_mask_t;
typedef uint32_t xkb_layout_index_t;

#define XKB_CONTEXT_NO_FLAGS 0
#define XKB_KEYMAP_FORMAT_TEXT_V1 1
#define XKB_KEYMAP_COMPILE_NO_FLAGS 0
#define XKB_STATE_MODS_EFFECTIVE (1 << 3)

/* --- X11 / Xlib Types (LP64 / ILP32 compatible with <X11/Xlib.h>) --- */
typedef struct _XDisplay Display;
typedef unsigned long XID;
typedef XID Window;
typedef unsigned long Atom;
typedef unsigned long Time;
typedef XID KeySym;
typedef int Bool;
typedef int Status;

#define X11_None              0L
#define X11_CurrentTime       0L
#define X11_AnyPropertyType   0L
#define X11_PropModeReplace   0
#define X11_Button1           1u
#define X11_ShiftMask         (1u << 0)
#define X11_ControlMask       (1u << 2)

#define X11_KeyPressMask          (1L << 0)
#define X11_KeyReleaseMask        (1L << 1)
#define X11_ButtonPressMask       (1L << 2)
#define X11_ButtonReleaseMask     (1L << 3)
#define X11_PointerMotionMask     (1L << 6)
#define X11_ExposureMask          (1L << 15)
#define X11_StructureNotifyMask   (1L << 17)
#define X11_FocusChangeMask       (1L << 21)
#define X11_PropertyChangeMask    (1L << 22)

#define X11_KeyPress          2
#define X11_KeyRelease        3
#define X11_ButtonPress       4
#define X11_ButtonRelease     5
#define X11_MotionNotify      6
#define X11_FocusIn           9
#define X11_FocusOut          10
#define X11_Expose            12
#define X11_ConfigureNotify   22
#define X11_SelectionClear    29
#define X11_SelectionRequest  30
#define X11_SelectionNotify   31
#define X11_ClientMessage     33

typedef struct {
    int type;
    unsigned long serial;
    Bool send_event;
    Display* display;
    Window window;
} XAnyEvent;

typedef struct {
    int type;
    unsigned long serial;
    Bool send_event;
    Display* display;
    Window window;
    Window root;
    Window subwindow;
    Time time;
    int x, y;
    int x_root, y_root;
    unsigned int state;
    unsigned int keycode;
    Bool same_screen;
} XKeyEvent;

typedef struct {
    int type;
    unsigned long serial;
    Bool send_event;
    Display* display;
    Window window;
    Window root;
    Window subwindow;
    Time time;
    int x, y;
    int x_root, y_root;
    unsigned int state;
    unsigned int button;
    Bool same_screen;
} XButtonEvent;

typedef struct {
    int type;
    unsigned long serial;
    Bool send_event;
    Display* display;
    Window window;
    Window root;
    Window subwindow;
    Time time;
    int x, y;
    int x_root, y_root;
    unsigned int state;
    char is_hint;
    Bool same_screen;
} XMotionEvent;

typedef struct {
    int type;
    unsigned long serial;
    Bool send_event;
    Display* display;
    Window event;
    Window window;
    int x, y;
    int width, height;
    int border_width;
    Window above;
    Bool override_redirect;
} XConfigureEvent;

typedef struct {
    int type;
    unsigned long serial;
    Bool send_event;
    Display* display;
    Window window;
    Atom message_type;
    int format;
    union {
        char b[20];
        short s[10];
        long l[5];
    } data;
} XClientMessageEvent;

typedef struct {
    int type;
    unsigned long serial;
    Bool send_event;
    Display* display;
    Window owner;
    Window requestor;
    Atom selection;
    Atom target;
    Atom property;
    Time time;
} XSelectionRequestEvent;

typedef struct {
    int type;
    unsigned long serial;
    Bool send_event;
    Display* display;
    Window requestor;
    Atom selection;
    Atom target;
    Atom property;
    Time time;
} XSelectionEvent;

typedef struct {
    int type;
    unsigned long serial;
    Bool send_event;
    Display* display;
    Window window;
    Atom selection;
    Time time;
} XSelectionClearEvent;

typedef union _XEvent {
    int type;
    XAnyEvent xany;
    XKeyEvent xkey;
    XButtonEvent xbutton;
    XMotionEvent xmotion;
    XConfigureEvent xconfigure;
    XClientMessageEvent xclient;
    XSelectionRequestEvent xselectionrequest;
    XSelectionEvent xselection;
    XSelectionClearEvent xselectionclear;
    long pad[24];
} XEvent;

/* Common X11 / XKB keysym values (identical in <X11/keysymdef.h> & <xkbcommon/xkbcommon-keysyms.h>) */
#define VITRO_XK_BackSpace  0xff08u
#define VITRO_XK_Tab        0xff09u
#define VITRO_XK_Return     0xff0du
#define VITRO_XK_Escape     0xff1bu
#define VITRO_XK_Home       0xff50u
#define VITRO_XK_Left       0xff51u
#define VITRO_XK_Up         0xff52u
#define VITRO_XK_Right      0xff53u
#define VITRO_XK_Down       0xff54u
#define VITRO_XK_End        0xff57u
#define VITRO_XK_KP_Enter   0xff8du
#define VITRO_XK_F6         0xffc3u
#define VITRO_XK_F7         0xffc4u
#define VITRO_XK_Shift_L    0xffe1u
#define VITRO_XK_Shift_R    0xffe2u
#define VITRO_XK_Control_L  0xffe3u
#define VITRO_XK_Control_R  0xffe4u
#define VITRO_XK_Delete     0xffffu
#define VITRO_XK_ISO_Left_Tab 0xfe20u
#define VITRO_XK_space      0x0020u

/* ============================================================================
 * Dynamic Function Pointer Tables
 * ============================================================================ */

typedef struct WaylandApi {
    void* lib;
    struct wl_display* (*display_connect)(const char* name);
    void (*display_disconnect)(struct wl_display* display);
    int (*display_get_fd)(struct wl_display* display);
    int (*display_dispatch)(struct wl_display* display);
    int (*display_dispatch_pending)(struct wl_display* display);
    int (*display_roundtrip)(struct wl_display* display);
    int (*display_flush)(struct wl_display* display);
    int (*display_prepare_read)(struct wl_display* display);
    int (*display_read_events)(struct wl_display* display);
    void (*display_cancel_read)(struct wl_display* display);
    struct wl_proxy* (*proxy_marshal_flags)(
        struct wl_proxy* proxy,
        uint32_t opcode,
        const struct wl_interface* interface,
        uint32_t version,
        uint32_t flags,
        ...
    );
    int (*proxy_add_listener)(struct wl_proxy* proxy, void (**implementation)(void), void* data);
    void (*proxy_destroy)(struct wl_proxy* proxy);
    uint32_t (*proxy_get_version)(struct wl_proxy* proxy);

    const struct wl_interface* registry_iface;
    const struct wl_interface* compositor_iface;
    const struct wl_interface* surface_iface;
    const struct wl_interface* seat_iface;
    const struct wl_interface* pointer_iface;
    const struct wl_interface* keyboard_iface;
    const struct wl_interface* output_iface;
    const struct wl_interface* data_device_manager_iface;
    const struct wl_interface* data_device_iface;
    const struct wl_interface* data_source_iface;
    const struct wl_interface* data_offer_iface;
} WaylandApi;

typedef struct XkbApi {
    void* lib;
    struct xkb_context* (*context_new)(int flags);
    void (*context_unref)(struct xkb_context* ctx);
    struct xkb_keymap* (*keymap_new_from_string)(
        struct xkb_context* ctx, const char* string, int format, int flags);
    void (*keymap_unref)(struct xkb_keymap* keymap);
    struct xkb_state* (*state_new)(struct xkb_keymap* keymap);
    void (*state_unref)(struct xkb_state* state);
    uint32_t (*state_update_mask)(
        struct xkb_state* state,
        xkb_mod_mask_t depressed_mods,
        xkb_mod_mask_t latched_mods,
        xkb_mod_mask_t locked_mods,
        xkb_layout_index_t depressed_layout,
        xkb_layout_index_t latched_layout,
        xkb_layout_index_t locked_layout
    );
    xkb_keysym_t (*state_key_get_one_sym)(struct xkb_state* state, xkb_keycode_t key);
    int (*state_key_get_utf8)(struct xkb_state* state, xkb_keycode_t key, char* buf, size_t size);
    int (*state_mod_name_is_active)(struct xkb_state* state, const char* name, int type);
} XkbApi;

typedef struct X11Api {
    void* lib;
    Display* (*OpenDisplay)(const char* display_name);
    int (*CloseDisplay)(Display* display);
    int (*DefaultScreen)(Display* display);
    Window (*RootWindow)(Display* display, int screen_number);
    Window (*CreateSimpleWindow)(
        Display* display, Window parent, int x, int y,
        unsigned int width, unsigned int height, unsigned int border_width,
        unsigned long border, unsigned long background
    );
    int (*DestroyWindow)(Display* display, Window w);
    int (*MapWindow)(Display* display, Window w);
    int (*StoreName)(Display* display, Window w, const char* window_name);
    int (*SelectInput)(Display* display, Window w, long event_mask);
    Atom (*InternAtom)(Display* display, const char* atom_name, Bool only_if_exists);
    Status (*SetWMProtocols)(Display* display, Window w, Atom* protocols, int count);
    int (*Flush)(Display* display);
    int (*ConnectionNumber)(Display* display);
    int (*Pending)(Display* display);
    int (*NextEvent)(Display* display, XEvent* event_return);
    int (*PeekEvent)(Display* display, XEvent* event_return);
    int (*LookupString)(XKeyEvent* event_struct, char* buffer_return, int bytes_buffer, KeySym* keysym_return, void* status_in_out);
    KeySym (*LookupKeysym)(XKeyEvent* key_event, int index);
    int (*SetSelectionOwner)(Display* display, Atom selection, Window owner, Time time);
    Window (*GetSelectionOwner)(Display* display, Atom selection);
    int (*ConvertSelection)(Display* display, Atom selection, Atom target, Atom property, Window requestor, Time time);
    int (*ChangeProperty)(
        Display* display, Window w, Atom property, Atom type, int format,
        int mode, const unsigned char* data, int nelements
    );
    int (*GetWindowProperty)(
        Display* display, Window w, Atom property, long long_offset, long long_length,
        Bool del, Atom req_type, Atom* actual_type_return, int* actual_format_return,
        unsigned long* nitems_return, unsigned long* bytes_after_return, unsigned char** prop_return
    );
    int (*DeleteProperty)(Display* display, Window w, Atom property);
    Status (*SendEvent)(Display* display, Window w, Bool propagate, long event_mask, XEvent* event_send);
    int (*Free)(void* data);
} X11Api;

/* ============================================================================
 * Wayland Extension Protocol Descriptors (xdg-shell & fractional-scale-v1)
 * ============================================================================ */

static const struct wl_interface* g_types_null_4[4] = { NULL, NULL, NULL, NULL };
static const struct wl_interface* g_types_xdg_get_surface[2] = { NULL, NULL };
static const struct wl_interface* g_types_xdg_get_toplevel[1] = { NULL };
static const struct wl_interface* g_types_frac_get_scale[2] = { NULL, NULL };

static const struct wl_message g_xdg_wm_base_requests[] = {
    { "destroy", "", g_types_null_4 },
    { "create_positioner", "n", g_types_null_4 },
    { "get_xdg_surface", "no", g_types_xdg_get_surface },
    { "pong", "u", g_types_null_4 },
};
static const struct wl_message g_xdg_wm_base_events[] = {
    { "ping", "u", g_types_null_4 },
};
static struct wl_interface g_xdg_wm_base_iface = {
    "xdg_wm_base", 6,
    4, g_xdg_wm_base_requests,
    1, g_xdg_wm_base_events,
};

static const struct wl_message g_xdg_surface_requests[] = {
    { "destroy", "", g_types_null_4 },
    { "get_toplevel", "n", g_types_xdg_get_toplevel },
    { "get_popup", "n?oo", g_types_null_4 },
    { "set_window_geometry", "iiii", g_types_null_4 },
    { "ack_configure", "u", g_types_null_4 },
};
static const struct wl_message g_xdg_surface_events[] = {
    { "configure", "u", g_types_null_4 },
};
static struct wl_interface g_xdg_surface_iface = {
    "xdg_surface", 6,
    5, g_xdg_surface_requests,
    1, g_xdg_surface_events,
};

static const struct wl_message g_xdg_toplevel_requests[] = {
    { "destroy", "", g_types_null_4 },
    { "set_parent", "?o", g_types_null_4 },
    { "set_title", "s", g_types_null_4 },
    { "set_app_id", "s", g_types_null_4 },
    { "show_window_menu", "ouii", g_types_null_4 },
    { "move", "ou", g_types_null_4 },
    { "resize", "ouu", g_types_null_4 },
    { "set_max_size", "ii", g_types_null_4 },
    { "set_min_size", "ii", g_types_null_4 },
    { "set_maximized", "", g_types_null_4 },
    { "unset_maximized", "", g_types_null_4 },
    { "set_fullscreen", "?o", g_types_null_4 },
    { "unset_fullscreen", "", g_types_null_4 },
    { "set_minimized", "", g_types_null_4 },
};
static const struct wl_message g_xdg_toplevel_events[] = {
    { "configure", "iia", g_types_null_4 },
    { "close", "", g_types_null_4 },
    { "configure_bounds", "4ii", g_types_null_4 },
    { "wm_capabilities", "5a", g_types_null_4 },
};
static struct wl_interface g_xdg_toplevel_iface = {
    "xdg_toplevel", 6,
    14, g_xdg_toplevel_requests,
    4, g_xdg_toplevel_events,
};

static const struct wl_message g_wp_frac_scale_requests[] = {
    { "destroy", "", g_types_null_4 },
};
static const struct wl_message g_wp_frac_scale_events[] = {
    { "preferred_scale", "u", g_types_null_4 },
};
static struct wl_interface g_wp_frac_scale_iface = {
    "wp_fractional_scale_v1", 1,
    1, g_wp_frac_scale_requests,
    1, g_wp_frac_scale_events,
};

static const struct wl_message g_wp_frac_mgr_requests[] = {
    { "destroy", "", g_types_null_4 },
    { "get_fractional_scale", "no", g_types_frac_get_scale },
};
static struct wl_interface g_wp_frac_mgr_iface = {
    "wp_fractional_scale_manager_v1", 1,
    2, g_wp_frac_mgr_requests,
    0, NULL,
};

static void init_wayland_ext_interfaces(const struct wl_interface* wl_surface_iface) {
    g_types_xdg_get_surface[0] = &g_xdg_surface_iface;
    g_types_xdg_get_surface[1] = wl_surface_iface;
    g_types_xdg_get_toplevel[0] = &g_xdg_toplevel_iface;
    g_types_frac_get_scale[0] = &g_wp_frac_scale_iface;
    g_types_frac_get_scale[1] = wl_surface_iface;
}

/* ============================================================================
 * Platform State Structure
 * ============================================================================ */

typedef enum LinuxDisplayKind {
    LINUX_DISP_NONE = 0,
    LINUX_DISP_WAYLAND = 1,
    LINUX_DISP_X11 = 2
} LinuxDisplayKind;

#define VITRO_LINUX_CLIP_CAP 8192

struct VitroPlatformState {
    LinuxDisplayKind kind;

    int32_t logical_w;
    int32_t logical_h;
    int32_t phys_w;
    int32_t phys_h;
    float dpi_scale;

    VitroInput* pending_input;
    int32_t* force_redraw;
    int urgent_quit;

    /* Shared idle-wake tracking for Wayland event dispatch */
    int wl_non_motion_event;
    int wl_motion_event;

    /* Wayland backend state */
    WaylandApi wl;
    XkbApi xkb;
    struct wl_display* wl_display;
    struct wl_registry* wl_registry;
    struct wl_compositor* wl_compositor;
    struct wl_surface* wl_surface;
    struct xdg_wm_base* xdg_wm_base;
    struct xdg_surface* xdg_surface;
    struct xdg_toplevel* xdg_toplevel;
    struct wl_seat* wl_seat;
    struct wl_pointer* wl_pointer;
    struct wl_keyboard* wl_keyboard;
    struct wl_output* wl_output;
    struct wp_fractional_scale_manager_v1* frac_scale_mgr;
    struct wp_fractional_scale_v1* frac_scale;
    struct wl_data_device_manager* data_dev_mgr;
    struct wl_data_device* data_device;
    struct wl_data_source* data_source;
    struct wl_data_offer* pending_offer;
    struct wl_data_offer* selection_offer;
    char pending_offer_mime[64];
    char selection_offer_mime[64];
    int wl_configured;
    int32_t wl_pending_w;
    int32_t wl_pending_h;
    int wl_has_fractional_scale;
    int32_t wl_output_scale;
    uint32_t wl_last_serial;
    struct xkb_context* xkb_ctx;
    struct xkb_keymap* xkb_keymap;
    struct xkb_state* xkb_state;
    char wl_clip_owned[VITRO_LINUX_CLIP_CAP];
    int wl_clip_is_owner;

    /* X11 backend state */
    X11Api x11;
    Display* x11_display;
    Window x11_window;
    Atom atom_wm_delete;
    Atom atom_clipboard;
    Atom atom_targets;
    Atom atom_utf8_string;
    Atom atom_string;
    Atom atom_text;
    Atom atom_vitro_clip;
    char x11_clip_owned[VITRO_LINUX_CLIP_CAP];
    int x11_clip_is_owner;
};

/* ============================================================================
 * Shared Helpers (DPI Sync, Keysym Translation, ASCII Char Queue)
 * ============================================================================ */

static void linux_update_physical_size(VitroPlatformState* p, int32_t lw, int32_t lh, float scale) {
    if (!p) return;
    if (lw < 65) lw = p->logical_w > 64 ? p->logical_w : 1280;
    if (lh < 65) lh = p->logical_h > 64 ? p->logical_h : 720;
    if (scale < 0.5f || scale > 8.0f) scale = 1.0f;

    int32_t pw = (int32_t)floorf((float)lw * scale + 0.5f);
    int32_t ph = (int32_t)floorf((float)lh * scale + 0.5f);
    if (pw < 1) pw = 1;
    if (ph < 1) ph = 1;

    int changed = (lw != p->logical_w || lh != p->logical_h ||
                   pw != p->phys_w || ph != p->phys_h ||
                   fabsf(scale - p->dpi_scale) > 0.001f);

    p->logical_w = lw;
    p->logical_h = lh;
    p->phys_w = pw;
    p->phys_h = ph;
    p->dpi_scale = scale;

    if (changed) {
        if (p->pending_input) {
            p->pending_input->window_width = lw;
            p->pending_input->window_height = lh;
            p->pending_input->resized = 1;
        }
        if (p->force_redraw) {
            *p->force_redraw = 1;
        }
        p->wl_non_motion_event = 1;
    }
}

static void linux_push_input_char(VitroInput* in, uint32_t cp) {
    if (!in) return;
    if (cp < 32u || cp == 127u) return;
    int c = in->char_count;
    if (c == 0) in->char_0 = (int32_t)cp;
    else if (c == 1) in->char_1 = (int32_t)cp;
    else if (c == 2) in->char_2 = (int32_t)cp;
    else if (c == 3) in->char_3 = (int32_t)cp;
    if (c < 4) in->char_count = c + 1;
}

/* Maps an X11/XKB keysym + modifier state + optional UTF-8 text into VitroInput,
 * matching the exact shortcut and navigation semantics of vitro_platform_win32.c. */
static void linux_handle_key_event(
    VitroInput* in,
    uint32_t keysym,
    int pressed,
    int shift_dn,
    int ctrl_dn,
    const char* utf8,
    size_t utf8_len
) {
    if (!in) return;

    if (keysym == VITRO_XK_Shift_L || keysym == VITRO_XK_Shift_R) {
        in->key_shift = pressed ? 1 : 0;
        return;
    }
    if (keysym == VITRO_XK_Control_L || keysym == VITRO_XK_Control_R) {
        in->key_ctrl = pressed ? 1 : 0;
        return;
    }

    in->key_shift = shift_dn ? 1 : 0;
    in->key_ctrl = ctrl_dn ? 1 : 0;

    if (!pressed) {
        if (keysym == VITRO_XK_space || keysym == VITRO_XK_Return || keysym == VITRO_XK_KP_Enter) {
            in->key_activate_held = 0;
        }
        return;
    }

    uint32_t upper = keysym;
    if (upper >= 'a' && upper <= 'z') {
        upper = upper - 'a' + 'A';
    }

    if (upper == 'R' && !ctrl_dn) in->key_toggle_variant = 1;
    if (upper == '0' && !ctrl_dn) in->key_reset = 1;
    if (upper == 'S' && !ctrl_dn) in->key_screenshot = 1;
    if (upper == 'S' && ctrl_dn)  in->key_save = 1;
    if (upper == 'D' && ctrl_dn)  in->key_duplicate = 1;
    if (keysym == VITRO_XK_F6 || (upper == 'M' && ctrl_dn)) in->key_cycle_render_mode = 1;
    if (keysym == VITRO_XK_F7 || (upper == 'F' && ctrl_dn)) in->key_cycle_fps_cap = 1;
    if (upper == 'L' && !ctrl_dn) in->key_toggle_loading = 1;
    if (upper == 'A' && ctrl_dn)  in->key_select_all = 1;
    if (upper == 'C' && ctrl_dn)  in->key_copy = 1;
    if (upper == 'V' && ctrl_dn)  in->key_paste = 1;
    if (upper == 'X' && ctrl_dn)  in->key_cut = 1;
    if (upper == 'Z' && ctrl_dn && !shift_dn) in->key_undo = 1;
    if ((upper == 'Y' && ctrl_dn) || (upper == 'Z' && ctrl_dn && shift_dn)) in->key_redo = 1;

    if (keysym == VITRO_XK_Tab || keysym == VITRO_XK_ISO_Left_Tab) in->key_tab = 1;
    if (keysym == VITRO_XK_space || keysym == VITRO_XK_Return || keysym == VITRO_XK_KP_Enter) {
        in->key_activate = 1;
        in->key_activate_held = 1;
    }
    if (keysym == VITRO_XK_Return || keysym == VITRO_XK_KP_Enter) in->key_enter = 1;
    if (keysym == VITRO_XK_Escape) in->key_escape = 1;
    if (keysym == VITRO_XK_Left) in->key_left = 1;
    if (keysym == VITRO_XK_Right) in->key_right = 1;
    if (keysym == VITRO_XK_Up) in->key_up = 1;
    if (keysym == VITRO_XK_Down) in->key_down = 1;
    if (keysym == VITRO_XK_BackSpace) in->key_backspace = 1;
    if (keysym == VITRO_XK_Delete) in->key_delete = 1;
    if (keysym == VITRO_XK_Home) in->key_home = 1;
    if (keysym == VITRO_XK_End) in->key_end = 1;

    /* Printable text characters (skip when Ctrl shortcut is held) */
    if (!ctrl_dn && utf8 && utf8_len > 0) {
        for (size_t i = 0; i < utf8_len; i++) {
            unsigned char ch = (unsigned char)utf8[i];
            if (ch >= 32u && ch <= 126u) {
                linux_push_input_char(in, (uint32_t)ch);
            }
        }
    }
}

/* ============================================================================
 * Dynamic Library Loaders
 * ============================================================================ */

#define LOAD_SYM(lib_handle, field, sym_name) do { \
    void* _sym = dlsym((lib_handle), (sym_name)); \
    if (!_sym) return 0; \
    memcpy(&(field), &_sym, sizeof(void*)); \
} while (0)

static int load_wayland_api(WaylandApi* api) {
    memset(api, 0, sizeof(*api));
    api->lib = dlopen("libwayland-client.so.0", RTLD_LAZY | RTLD_LOCAL);
    if (!api->lib) return 0;

    LOAD_SYM(api->lib, api->display_connect, "wl_display_connect");
    LOAD_SYM(api->lib, api->display_disconnect, "wl_display_disconnect");
    LOAD_SYM(api->lib, api->display_get_fd, "wl_display_get_fd");
    LOAD_SYM(api->lib, api->display_dispatch, "wl_display_dispatch");
    LOAD_SYM(api->lib, api->display_dispatch_pending, "wl_display_dispatch_pending");
    LOAD_SYM(api->lib, api->display_roundtrip, "wl_display_roundtrip");
    LOAD_SYM(api->lib, api->display_flush, "wl_display_flush");
    LOAD_SYM(api->lib, api->display_prepare_read, "wl_display_prepare_read");
    LOAD_SYM(api->lib, api->display_read_events, "wl_display_read_events");
    LOAD_SYM(api->lib, api->display_cancel_read, "wl_display_cancel_read");
    LOAD_SYM(api->lib, api->proxy_marshal_flags, "wl_proxy_marshal_flags");
    LOAD_SYM(api->lib, api->proxy_add_listener, "wl_proxy_add_listener");
    LOAD_SYM(api->lib, api->proxy_destroy, "wl_proxy_destroy");
    LOAD_SYM(api->lib, api->proxy_get_version, "wl_proxy_get_version");

    LOAD_SYM(api->lib, api->registry_iface, "wl_registry_interface");
    LOAD_SYM(api->lib, api->compositor_iface, "wl_compositor_interface");
    LOAD_SYM(api->lib, api->surface_iface, "wl_surface_interface");
    LOAD_SYM(api->lib, api->seat_iface, "wl_seat_interface");
    LOAD_SYM(api->lib, api->pointer_iface, "wl_pointer_interface");
    LOAD_SYM(api->lib, api->keyboard_iface, "wl_keyboard_interface");
    LOAD_SYM(api->lib, api->output_iface, "wl_output_interface");
    LOAD_SYM(api->lib, api->data_device_manager_iface, "wl_data_device_manager_interface");
    LOAD_SYM(api->lib, api->data_device_iface, "wl_data_device_interface");
    LOAD_SYM(api->lib, api->data_source_iface, "wl_data_source_interface");
    LOAD_SYM(api->lib, api->data_offer_iface, "wl_data_offer_interface");

    return 1;
}

static int load_xkb_api(XkbApi* api) {
    memset(api, 0, sizeof(*api));
    api->lib = dlopen("libxkbcommon.so.0", RTLD_LAZY | RTLD_LOCAL);
    if (!api->lib) return 0;

    LOAD_SYM(api->lib, api->context_new, "xkb_context_new");
    LOAD_SYM(api->lib, api->context_unref, "xkb_context_unref");
    LOAD_SYM(api->lib, api->keymap_new_from_string, "xkb_keymap_new_from_string");
    LOAD_SYM(api->lib, api->keymap_unref, "xkb_keymap_unref");
    LOAD_SYM(api->lib, api->state_new, "xkb_state_new");
    LOAD_SYM(api->lib, api->state_unref, "xkb_state_unref");
    LOAD_SYM(api->lib, api->state_update_mask, "xkb_state_update_mask");
    LOAD_SYM(api->lib, api->state_key_get_one_sym, "xkb_state_key_get_one_sym");
    LOAD_SYM(api->lib, api->state_key_get_utf8, "xkb_state_key_get_utf8");
    LOAD_SYM(api->lib, api->state_mod_name_is_active, "xkb_state_mod_name_is_active");

    return 1;
}

static int load_x11_api(X11Api* api) {
    memset(api, 0, sizeof(*api));
    api->lib = dlopen("libX11.so.6", RTLD_LAZY | RTLD_LOCAL);
    if (!api->lib) return 0;

    LOAD_SYM(api->lib, api->OpenDisplay, "XOpenDisplay");
    LOAD_SYM(api->lib, api->CloseDisplay, "XCloseDisplay");
    LOAD_SYM(api->lib, api->DefaultScreen, "XDefaultScreen");
    LOAD_SYM(api->lib, api->RootWindow, "XRootWindow");
    LOAD_SYM(api->lib, api->CreateSimpleWindow, "XCreateSimpleWindow");
    LOAD_SYM(api->lib, api->DestroyWindow, "XDestroyWindow");
    LOAD_SYM(api->lib, api->MapWindow, "XMapWindow");
    LOAD_SYM(api->lib, api->StoreName, "XStoreName");
    LOAD_SYM(api->lib, api->SelectInput, "XSelectInput");
    LOAD_SYM(api->lib, api->InternAtom, "XInternAtom");
    LOAD_SYM(api->lib, api->SetWMProtocols, "XSetWMProtocols");
    LOAD_SYM(api->lib, api->Flush, "XFlush");
    LOAD_SYM(api->lib, api->ConnectionNumber, "XConnectionNumber");
    LOAD_SYM(api->lib, api->Pending, "XPending");
    LOAD_SYM(api->lib, api->NextEvent, "XNextEvent");
    LOAD_SYM(api->lib, api->PeekEvent, "XPeekEvent");
    LOAD_SYM(api->lib, api->LookupString, "XLookupString");
    LOAD_SYM(api->lib, api->LookupKeysym, "XLookupKeysym");
    LOAD_SYM(api->lib, api->SetSelectionOwner, "XSetSelectionOwner");
    LOAD_SYM(api->lib, api->GetSelectionOwner, "XGetSelectionOwner");
    LOAD_SYM(api->lib, api->ConvertSelection, "XConvertSelection");
    LOAD_SYM(api->lib, api->ChangeProperty, "XChangeProperty");
    LOAD_SYM(api->lib, api->GetWindowProperty, "XGetWindowProperty");
    LOAD_SYM(api->lib, api->DeleteProperty, "XDeleteProperty");
    LOAD_SYM(api->lib, api->SendEvent, "XSendEvent");
    LOAD_SYM(api->lib, api->Free, "XFree");

    return 1;
}

#undef LOAD_SYM

/* ============================================================================
 * Wayland Protocol Listeners & Lifecycle
 * ============================================================================ */

static void wl_surface_commit_proxy(VitroPlatformState* p) {
    if (!p || !p->wl_surface) return;
    /* wl_surface::commit is opcode 6 */
    p->wl.proxy_marshal_flags(
        (struct wl_proxy*)p->wl_surface, 6, NULL,
        p->wl.proxy_get_version((struct wl_proxy*)p->wl_surface), 0);
}

static void wl_surface_set_buffer_scale_proxy(VitroPlatformState* p, int32_t scale) {
    if (!p || !p->wl_surface || scale < 1) return;
    uint32_t ver = p->wl.proxy_get_version((struct wl_proxy*)p->wl_surface);
    if (ver >= 3) {
        /* wl_surface::set_buffer_scale is opcode 8 */
        p->wl.proxy_marshal_flags(
            (struct wl_proxy*)p->wl_surface, 8, NULL, ver, 0, scale);
    }
}

/* --- wp_fractional_scale_v1 listener --- */
static void on_frac_preferred_scale(void* data, struct wp_fractional_scale_v1* fs, uint32_t scale_120) {
    (void)fs;
    VitroPlatformState* p = (VitroPlatformState*)data;
    if (!p || scale_120 == 0) return;
    p->wl_has_fractional_scale = 1;
    float s = (float)scale_120 / 120.0f;
    linux_update_physical_size(p, p->logical_w, p->logical_h, s);
}

static const struct {
    void (*preferred_scale)(void*, struct wp_fractional_scale_v1*, uint32_t);
} g_frac_scale_listener = {
    on_frac_preferred_scale,
};

/* --- wl_surface listener (enter, leave, preferred_buffer_scale, preferred_buffer_transform) --- */
static void on_wl_surface_enter(void* data, struct wl_surface* surf, struct wl_output* out) {
    (void)data; (void)surf; (void)out;
}
static void on_wl_surface_leave(void* data, struct wl_surface* surf, struct wl_output* out) {
    (void)data; (void)surf; (void)out;
}
static void on_wl_surface_pref_scale(void* data, struct wl_surface* surf, int32_t factor) {
    (void)surf;
    VitroPlatformState* p = (VitroPlatformState*)data;
    if (!p || p->wl_has_fractional_scale || factor < 1) return;
    wl_surface_set_buffer_scale_proxy(p, factor);
    linux_update_physical_size(p, p->logical_w, p->logical_h, (float)factor);
}
static void on_wl_surface_pref_transform(void* data, struct wl_surface* surf, uint32_t transform) {
    (void)data; (void)surf; (void)transform;
}
static const struct {
    void (*enter)(void*, struct wl_surface*, struct wl_output*);
    void (*leave)(void*, struct wl_surface*, struct wl_output*);
    void (*preferred_buffer_scale)(void*, struct wl_surface*, int32_t);
    void (*preferred_buffer_transform)(void*, struct wl_surface*, uint32_t);
} g_wl_surface_listener = {
    on_wl_surface_enter,
    on_wl_surface_leave,
    on_wl_surface_pref_scale,
    on_wl_surface_pref_transform,
};

/* --- wl_output listener (fallback integer scale on older compositors) --- */
static void on_wl_output_geometry(void* d, struct wl_output* o, int32_t x, int32_t y, int32_t pw, int32_t ph, int32_t sub, const char* mk, const char* md, int32_t tr) {
    (void)d; (void)o; (void)x; (void)y; (void)pw; (void)ph; (void)sub; (void)mk; (void)md; (void)tr;
}
static void on_wl_output_mode(void* d, struct wl_output* o, uint32_t fl, int32_t w, int32_t h, int32_t r) {
    (void)d; (void)o; (void)fl; (void)w; (void)h; (void)r;
}
static void on_wl_output_done(void* d, struct wl_output* o) {
    (void)d; (void)o;
}
static void on_wl_output_scale(void* data, struct wl_output* o, int32_t factor) {
    (void)o;
    VitroPlatformState* p = (VitroPlatformState*)data;
    if (!p || factor < 1) return;
    p->wl_output_scale = factor;
    if (!p->wl_has_fractional_scale) {
        wl_surface_set_buffer_scale_proxy(p, factor);
        linux_update_physical_size(p, p->logical_w, p->logical_h, (float)factor);
    }
}
static void on_wl_output_name(void* d, struct wl_output* o, const char* n) { (void)d; (void)o; (void)n; }
static void on_wl_output_desc(void* d, struct wl_output* o, const char* n) { (void)d; (void)o; (void)n; }
static const struct {
    void (*geometry)(void*, struct wl_output*, int32_t, int32_t, int32_t, int32_t, int32_t, const char*, const char*, int32_t);
    void (*mode)(void*, struct wl_output*, uint32_t, int32_t, int32_t, int32_t);
    void (*done)(void*, struct wl_output*);
    void (*scale)(void*, struct wl_output*, int32_t);
    void (*name)(void*, struct wl_output*, const char*);
    void (*description)(void*, struct wl_output*, const char*);
} g_wl_output_listener = {
    on_wl_output_geometry,
    on_wl_output_mode,
    on_wl_output_done,
    on_wl_output_scale,
    on_wl_output_name,
    on_wl_output_desc,
};

/* --- xdg_wm_base listener --- */
static void on_xdg_wm_base_ping(void* data, struct xdg_wm_base* base, uint32_t serial) {
    VitroPlatformState* p = (VitroPlatformState*)data;
    if (!p || !base) return;
    /* xdg_wm_base::pong is opcode 3 */
    p->wl.proxy_marshal_flags(
        (struct wl_proxy*)base, 3, NULL,
        p->wl.proxy_get_version((struct wl_proxy*)base), 0, serial);
}
static const struct {
    void (*ping)(void*, struct xdg_wm_base*, uint32_t);
} g_xdg_wm_base_listener = {
    on_xdg_wm_base_ping,
};

/* --- xdg_surface listener --- */
static void on_xdg_surface_configure(void* data, struct xdg_surface* surf, uint32_t serial) {
    VitroPlatformState* p = (VitroPlatformState*)data;
    if (!p || !surf) return;
    /* xdg_surface::ack_configure is opcode 4 */
    p->wl.proxy_marshal_flags(
        (struct wl_proxy*)surf, 4, NULL,
        p->wl.proxy_get_version((struct wl_proxy*)surf), 0, serial);
    p->wl_configured = 1;
    if (p->wl_pending_w > 64 && p->wl_pending_h > 64) {
        linux_update_physical_size(p, p->wl_pending_w, p->wl_pending_h, p->dpi_scale);
        p->wl_pending_w = 0;
        p->wl_pending_h = 0;
    }
    if (p->force_redraw) *p->force_redraw = 1;
    p->wl_non_motion_event = 1;
}
static const struct {
    void (*configure)(void*, struct xdg_surface*, uint32_t);
} g_xdg_surface_listener = {
    on_xdg_surface_configure,
};

/* --- xdg_toplevel listener --- */
static void on_xdg_toplevel_configure(void* data, struct xdg_toplevel* tl, int32_t width, int32_t height, struct wl_array* states) {
    (void)tl; (void)states;
    VitroPlatformState* p = (VitroPlatformState*)data;
    if (!p) return;
    if (width > 64 && height > 64) {
        p->wl_pending_w = width;
        p->wl_pending_h = height;
    }
}
static void on_xdg_toplevel_close(void* data, struct xdg_toplevel* tl) {
    (void)tl;
    VitroPlatformState* p = (VitroPlatformState*)data;
    if (!p) return;
    p->urgent_quit = 1;
    if (p->pending_input) p->pending_input->should_close = 1;
    p->wl_non_motion_event = 1;
}
static void on_xdg_toplevel_configure_bounds(void* d, struct xdg_toplevel* tl, int32_t w, int32_t h) {
    (void)d; (void)tl; (void)w; (void)h;
}
static void on_xdg_toplevel_wm_caps(void* d, struct xdg_toplevel* tl, struct wl_array* caps) {
    (void)d; (void)tl; (void)caps;
}
static const struct {
    void (*configure)(void*, struct xdg_toplevel*, int32_t, int32_t, struct wl_array*);
    void (*close)(void*, struct xdg_toplevel*);
    void (*configure_bounds)(void*, struct xdg_toplevel*, int32_t, int32_t);
    void (*wm_capabilities)(void*, struct xdg_toplevel*, struct wl_array*);
} g_xdg_toplevel_listener = {
    on_xdg_toplevel_configure,
    on_xdg_toplevel_close,
    on_xdg_toplevel_configure_bounds,
    on_xdg_toplevel_wm_caps,
};

/* --- wl_pointer listener --- */
static void on_wl_pointer_enter(void* data, struct wl_pointer* ptr, uint32_t serial, struct wl_surface* surf, wl_fixed_t sx, wl_fixed_t sy) {
    (void)ptr; (void)surf;
    VitroPlatformState* p = (VitroPlatformState*)data;
    if (!p) return;
    p->wl_last_serial = serial;
    if (p->pending_input) {
        p->pending_input->mouse_x = (float)wl_fixed_to_dbl(sx);
        p->pending_input->mouse_y = (float)wl_fixed_to_dbl(sy);
    }
    p->wl_motion_event = 1;
}
static void on_wl_pointer_leave(void* data, struct wl_pointer* ptr, uint32_t serial, struct wl_surface* surf) {
    (void)ptr; (void)surf;
    VitroPlatformState* p = (VitroPlatformState*)data;
    if (!p) return;
    p->wl_last_serial = serial;
    if (p->pending_input && p->pending_input->mouse_down) {
        p->pending_input->mouse_down = 0;
        p->pending_input->mouse_just_released = 1;
        p->wl_non_motion_event = 1;
    }
}
static void on_wl_pointer_motion(void* data, struct wl_pointer* ptr, uint32_t time_ms, wl_fixed_t sx, wl_fixed_t sy) {
    (void)ptr; (void)time_ms;
    VitroPlatformState* p = (VitroPlatformState*)data;
    if (!p) return;
    if (p->pending_input) {
        p->pending_input->mouse_x = (float)wl_fixed_to_dbl(sx);
        p->pending_input->mouse_y = (float)wl_fixed_to_dbl(sy);
    }
    p->wl_motion_event = 1;
}
static void on_wl_pointer_button(void* data, struct wl_pointer* ptr, uint32_t serial, uint32_t time_ms, uint32_t button, uint32_t state) {
    (void)ptr; (void)time_ms;
    VitroPlatformState* p = (VitroPlatformState*)data;
    if (!p) return;
    p->wl_last_serial = serial;
    if (button == LINUX_BTN_LEFT && p->pending_input) {
        if (state == WL_POINTER_BUTTON_STATE_PRESSED) {
            p->pending_input->mouse_down = 1;
            p->pending_input->mouse_just_pressed = 1;
        } else {
            p->pending_input->mouse_down = 0;
            p->pending_input->mouse_just_released = 1;
        }
    }
    p->wl_non_motion_event = 1;
}
static void on_wl_pointer_axis(void* d, struct wl_pointer* ptr, uint32_t t, uint32_t a, wl_fixed_t v) { (void)d; (void)ptr; (void)t; (void)a; (void)v; }
static void on_wl_pointer_frame(void* d, struct wl_pointer* ptr) { (void)d; (void)ptr; }
static void on_wl_pointer_axis_source(void* d, struct wl_pointer* ptr, uint32_t s) { (void)d; (void)ptr; (void)s; }
static void on_wl_pointer_axis_stop(void* d, struct wl_pointer* ptr, uint32_t t, uint32_t a) { (void)d; (void)ptr; (void)t; (void)a; }
static void on_wl_pointer_axis_discrete(void* d, struct wl_pointer* ptr, uint32_t a, int32_t disc) { (void)d; (void)ptr; (void)a; (void)disc; }
static void on_wl_pointer_axis_v120(void* d, struct wl_pointer* ptr, uint32_t a, int32_t v) { (void)d; (void)ptr; (void)a; (void)v; }
static void on_wl_pointer_axis_reldir(void* d, struct wl_pointer* ptr, uint32_t a, uint32_t dir) { (void)d; (void)ptr; (void)a; (void)dir; }

static const struct {
    void (*enter)(void*, struct wl_pointer*, uint32_t, struct wl_surface*, wl_fixed_t, wl_fixed_t);
    void (*leave)(void*, struct wl_pointer*, uint32_t, struct wl_surface*);
    void (*motion)(void*, struct wl_pointer*, uint32_t, wl_fixed_t, wl_fixed_t);
    void (*button)(void*, struct wl_pointer*, uint32_t, uint32_t, uint32_t, uint32_t);
    void (*axis)(void*, struct wl_pointer*, uint32_t, uint32_t, wl_fixed_t);
    void (*frame)(void*, struct wl_pointer*);
    void (*axis_source)(void*, struct wl_pointer*, uint32_t);
    void (*axis_stop)(void*, struct wl_pointer*, uint32_t, uint32_t);
    void (*axis_discrete)(void*, struct wl_pointer*, uint32_t, int32_t);
    void (*axis_value120)(void*, struct wl_pointer*, uint32_t, int32_t);
    void (*axis_relative_direction)(void*, struct wl_pointer*, uint32_t, uint32_t);
} g_wl_pointer_listener = {
    on_wl_pointer_enter,
    on_wl_pointer_leave,
    on_wl_pointer_motion,
    on_wl_pointer_button,
    on_wl_pointer_axis,
    on_wl_pointer_frame,
    on_wl_pointer_axis_source,
    on_wl_pointer_axis_stop,
    on_wl_pointer_axis_discrete,
    on_wl_pointer_axis_v120,
    on_wl_pointer_axis_reldir,
};

/* --- wl_keyboard listener (xkbcommon translation) --- */
static void on_wl_keyboard_keymap(void* data, struct wl_keyboard* kb, uint32_t format, int32_t fd, uint32_t size) {
    (void)kb;
    VitroPlatformState* p = (VitroPlatformState*)data;
    if (!p) { close(fd); return; }
    if (format == WL_KEYBOARD_KEYMAP_FORMAT_XKB_V1 && p->xkb.lib && p->xkb_ctx && size > 0) {
        void* map = mmap(NULL, size, PROT_READ, MAP_PRIVATE, fd, 0);
        if (map != MAP_FAILED) {
            if (p->xkb_state) { p->xkb.state_unref(p->xkb_state); p->xkb_state = NULL; }
            if (p->xkb_keymap) { p->xkb.keymap_unref(p->xkb_keymap); p->xkb_keymap = NULL; }
            p->xkb_keymap = p->xkb.keymap_new_from_string(
                p->xkb_ctx, (const char*)map, XKB_KEYMAP_FORMAT_TEXT_V1, XKB_KEYMAP_COMPILE_NO_FLAGS);
            if (p->xkb_keymap) {
                p->xkb_state = p->xkb.state_new(p->xkb_keymap);
            }
            munmap(map, size);
        }
    }
    close(fd);
}

static void on_wl_keyboard_enter(void* data, struct wl_keyboard* kb, uint32_t serial, struct wl_surface* surf, struct wl_array* keys) {
    (void)kb; (void)surf; (void)keys;
    VitroPlatformState* p = (VitroPlatformState*)data;
    if (!p) return;
    p->wl_last_serial = serial;
    if (p->force_redraw) *p->force_redraw = 1;
    p->wl_non_motion_event = 1;
}

static void on_wl_keyboard_leave(void* data, struct wl_keyboard* kb, uint32_t serial, struct wl_surface* surf) {
    (void)kb; (void)surf;
    VitroPlatformState* p = (VitroPlatformState*)data;
    if (!p) return;
    p->wl_last_serial = serial;
    if (p->pending_input) {
        if (p->pending_input->mouse_down) {
            p->pending_input->mouse_down = 0;
            p->pending_input->mouse_just_released = 1;
        }
        p->pending_input->key_activate_held = 0;
        p->pending_input->key_shift = 0;
        p->pending_input->key_ctrl = 0;
    }
    p->wl_non_motion_event = 1;
}

static void on_wl_keyboard_key(void* data, struct wl_keyboard* kb, uint32_t serial, uint32_t time_ms, uint32_t key, uint32_t state) {
    (void)kb; (void)time_ms;
    VitroPlatformState* p = (VitroPlatformState*)data;
    if (!p || !p->pending_input) return;
    p->wl_last_serial = serial;
    p->wl_non_motion_event = 1;

    int pressed = (state == WL_KEYBOARD_KEY_STATE_PRESSED) ? 1 : 0;
    if (p->xkb.lib && p->xkb_state) {
        xkb_keycode_t kc = key + 8u;
        xkb_keysym_t sym = p->xkb.state_key_get_one_sym(p->xkb_state, kc);
        int shift_dn = p->xkb.state_mod_name_is_active(p->xkb_state, "Shift", XKB_STATE_MODS_EFFECTIVE) > 0;
        int ctrl_dn  = p->xkb.state_mod_name_is_active(p->xkb_state, "Control", XKB_STATE_MODS_EFFECTIVE) > 0;
        char utf8[32] = {0};
        int n = 0;
        if (pressed) {
            n = p->xkb.state_key_get_utf8(p->xkb_state, kc, utf8, sizeof(utf8));
            if (n < 0) n = 0;
        }
        linux_handle_key_event(p->pending_input, (uint32_t)sym, pressed, shift_dn, ctrl_dn, utf8, (size_t)n);
    }
}

static void on_wl_keyboard_modifiers(void* data, struct wl_keyboard* kb, uint32_t serial, uint32_t depressed, uint32_t latched, uint32_t locked, uint32_t group) {
    (void)kb;
    VitroPlatformState* p = (VitroPlatformState*)data;
    if (!p) return;
    p->wl_last_serial = serial;
    if (p->xkb.lib && p->xkb_state) {
        p->xkb.state_update_mask(p->xkb_state, depressed, latched, locked, 0, 0, group);
        if (p->pending_input) {
            p->pending_input->key_shift = p->xkb.state_mod_name_is_active(p->xkb_state, "Shift", XKB_STATE_MODS_EFFECTIVE) > 0 ? 1 : 0;
            p->pending_input->key_ctrl  = p->xkb.state_mod_name_is_active(p->xkb_state, "Control", XKB_STATE_MODS_EFFECTIVE) > 0 ? 1 : 0;
        }
    }
}

static void on_wl_keyboard_repeat_info(void* d, struct wl_keyboard* kb, int32_t rate, int32_t delay) {
    (void)d; (void)kb; (void)rate; (void)delay;
}

static const struct {
    void (*keymap)(void*, struct wl_keyboard*, uint32_t, int32_t, uint32_t);
    void (*enter)(void*, struct wl_keyboard*, uint32_t, struct wl_surface*, struct wl_array*);
    void (*leave)(void*, struct wl_keyboard*, uint32_t, struct wl_surface*);
    void (*key)(void*, struct wl_keyboard*, uint32_t, uint32_t, uint32_t, uint32_t);
    void (*modifiers)(void*, struct wl_keyboard*, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t);
    void (*repeat_info)(void*, struct wl_keyboard*, int32_t, int32_t);
} g_wl_keyboard_listener = {
    on_wl_keyboard_keymap,
    on_wl_keyboard_enter,
    on_wl_keyboard_leave,
    on_wl_keyboard_key,
    on_wl_keyboard_modifiers,
    on_wl_keyboard_repeat_info,
};

/* --- wl_seat listener --- */
static void on_wl_seat_capabilities(void* data, struct wl_seat* seat, uint32_t caps) {
    VitroPlatformState* p = (VitroPlatformState*)data;
    if (!p || !seat) return;
    uint32_t ver = p->wl.proxy_get_version((struct wl_proxy*)seat);

    if ((caps & WL_SEAT_CAPABILITY_POINTER) && !p->wl_pointer) {
        /* wl_seat::get_pointer is opcode 0 */
        p->wl_pointer = (struct wl_pointer*)p->wl.proxy_marshal_flags(
            (struct wl_proxy*)seat, 0, p->wl.pointer_iface, ver, 0);
        if (p->wl_pointer) {
            p->wl.proxy_add_listener((struct wl_proxy*)p->wl_pointer, (void (**)(void))&g_wl_pointer_listener, p);
        }
    } else if (!(caps & WL_SEAT_CAPABILITY_POINTER) && p->wl_pointer) {
        p->wl.proxy_destroy((struct wl_proxy*)p->wl_pointer);
        p->wl_pointer = NULL;
    }

    if ((caps & WL_SEAT_CAPABILITY_KEYBOARD) && !p->wl_keyboard) {
        /* wl_seat::get_keyboard is opcode 1 */
        p->wl_keyboard = (struct wl_keyboard*)p->wl.proxy_marshal_flags(
            (struct wl_proxy*)seat, 1, p->wl.keyboard_iface, ver, 0);
        if (p->wl_keyboard) {
            p->wl.proxy_add_listener((struct wl_proxy*)p->wl_keyboard, (void (**)(void))&g_wl_keyboard_listener, p);
        }
    } else if (!(caps & WL_SEAT_CAPABILITY_KEYBOARD) && p->wl_keyboard) {
        p->wl.proxy_destroy((struct wl_proxy*)p->wl_keyboard);
        p->wl_keyboard = NULL;
    }
}
static void on_wl_seat_name(void* d, struct wl_seat* s, const char* name) { (void)d; (void)s; (void)name; }
static const struct {
    void (*capabilities)(void*, struct wl_seat*, uint32_t);
    void (*name)(void*, struct wl_seat*, const char*);
} g_wl_seat_listener = {
    on_wl_seat_capabilities,
    on_wl_seat_name,
};

/* --- Wayland Clipboard Listeners (wl_data_offer, wl_data_source, wl_data_device) --- */
static void on_wl_data_offer_offer(void* data, struct wl_data_offer* offer, const char* mime) {
    VitroPlatformState* p = (VitroPlatformState*)data;
    if (!p || !mime || offer != p->pending_offer) return;
    if (strcmp(mime, "text/plain;charset=utf-8") == 0) {
        snprintf(p->pending_offer_mime, sizeof(p->pending_offer_mime), "%s", mime);
    } else if (strcmp(mime, "text/plain") == 0 && p->pending_offer_mime[0] == '\0') {
        snprintf(p->pending_offer_mime, sizeof(p->pending_offer_mime), "%s", mime);
    }
}
static void on_wl_data_offer_source_actions(void* d, struct wl_data_offer* o, uint32_t a) { (void)d; (void)o; (void)a; }
static void on_wl_data_offer_action(void* d, struct wl_data_offer* o, uint32_t a) { (void)d; (void)o; (void)a; }
static const struct {
    void (*offer)(void*, struct wl_data_offer*, const char*);
    void (*source_actions)(void*, struct wl_data_offer*, uint32_t);
    void (*action)(void*, struct wl_data_offer*, uint32_t);
} g_wl_data_offer_listener = {
    on_wl_data_offer_offer,
    on_wl_data_offer_source_actions,
    on_wl_data_offer_action,
};

static void on_wl_data_device_data_offer(void* data, struct wl_data_device* dev, struct wl_data_offer* offer) {
    (void)dev;
    VitroPlatformState* p = (VitroPlatformState*)data;
    if (!p || !offer) return;
    if (p->pending_offer && p->pending_offer != p->selection_offer) {
        p->wl.proxy_destroy((struct wl_proxy*)p->pending_offer);
    }
    p->pending_offer = offer;
    p->pending_offer_mime[0] = '\0';
    p->wl.proxy_add_listener((struct wl_proxy*)offer, (void (**)(void))&g_wl_data_offer_listener, p);
}
static void on_wl_data_device_enter(void* d, struct wl_data_device* dev, uint32_t s, struct wl_surface* surf, wl_fixed_t x, wl_fixed_t y, struct wl_data_offer* id) {
    (void)d; (void)dev; (void)s; (void)surf; (void)x; (void)y; (void)id;
}
static void on_wl_data_device_leave(void* d, struct wl_data_device* dev) { (void)d; (void)dev; }
static void on_wl_data_device_motion(void* d, struct wl_data_device* dev, uint32_t t, wl_fixed_t x, wl_fixed_t y) {
    (void)d; (void)dev; (void)t; (void)x; (void)y;
}
static void on_wl_data_device_drop(void* d, struct wl_data_device* dev) { (void)d; (void)dev; }
static void on_wl_data_device_selection(void* data, struct wl_data_device* dev, struct wl_data_offer* offer) {
    (void)dev;
    VitroPlatformState* p = (VitroPlatformState*)data;
    if (!p) return;
    if (p->selection_offer && p->selection_offer != offer) {
        p->wl.proxy_destroy((struct wl_proxy*)p->selection_offer);
    }
    p->selection_offer = offer;
    if (offer && offer == p->pending_offer) {
        snprintf(p->selection_offer_mime, sizeof(p->selection_offer_mime), "%s", p->pending_offer_mime);
        p->pending_offer = NULL;
        p->pending_offer_mime[0] = '\0';
    } else if (!offer) {
        p->selection_offer_mime[0] = '\0';
    }
}
static const struct {
    void (*data_offer)(void*, struct wl_data_device*, struct wl_data_offer*);
    void (*enter)(void*, struct wl_data_device*, uint32_t, struct wl_surface*, wl_fixed_t, wl_fixed_t, struct wl_data_offer*);
    void (*leave)(void*, struct wl_data_device*);
    void (*motion)(void*, struct wl_data_device*, uint32_t, wl_fixed_t, wl_fixed_t);
    void (*drop)(void*, struct wl_data_device*);
    void (*selection)(void*, struct wl_data_device*, struct wl_data_offer*);
} g_wl_data_device_listener = {
    on_wl_data_device_data_offer,
    on_wl_data_device_enter,
    on_wl_data_device_leave,
    on_wl_data_device_motion,
    on_wl_data_device_drop,
    on_wl_data_device_selection,
};

static void on_wl_data_source_target(void* d, struct wl_data_source* src, const char* mime) { (void)d; (void)src; (void)mime; }
static void on_wl_data_source_send(void* data, struct wl_data_source* src, const char* mime, int32_t fd) {
    (void)src; (void)mime;
    VitroPlatformState* p = (VitroPlatformState*)data;
    if (p && fd >= 0) {
        size_t len = strlen(p->wl_clip_owned);
        size_t off = 0;
        while (off < len) {
            ssize_t w = write(fd, p->wl_clip_owned + off, len - off);
            if (w <= 0) break;
            off += (size_t)w;
        }
    }
    if (fd >= 0) close(fd);
}
static void on_wl_data_source_cancelled(void* data, struct wl_data_source* src) {
    VitroPlatformState* p = (VitroPlatformState*)data;
    if (!p) return;
    if (p->data_source == src) {
        p->data_source = NULL;
        p->wl_clip_is_owner = 0;
    }
    if (src) p->wl.proxy_destroy((struct wl_proxy*)src);
}
static void on_wl_data_source_dnd_drop(void* d, struct wl_data_source* s) { (void)d; (void)s; }
static void on_wl_data_source_dnd_finish(void* d, struct wl_data_source* s) { (void)d; (void)s; }
static void on_wl_data_source_action(void* d, struct wl_data_source* s, uint32_t a) { (void)d; (void)s; (void)a; }
static const struct {
    void (*target)(void*, struct wl_data_source*, const char*);
    void (*send)(void*, struct wl_data_source*, const char*, int32_t);
    void (*cancelled)(void*, struct wl_data_source*);
    void (*dnd_drop_performed)(void*, struct wl_data_source*);
    void (*dnd_finished)(void*, struct wl_data_source*);
    void (*action)(void*, struct wl_data_source*, uint32_t);
} g_wl_data_source_listener = {
    on_wl_data_source_target,
    on_wl_data_source_send,
    on_wl_data_source_cancelled,
    on_wl_data_source_dnd_drop,
    on_wl_data_source_dnd_finish,
    on_wl_data_source_action,
};

/* --- wl_registry listener --- */
static void on_wl_registry_global(void* data, struct wl_registry* reg, uint32_t name, const char* iface, uint32_t version) {
    VitroPlatformState* p = (VitroPlatformState*)data;
    if (!p || !iface) return;

    if (strcmp(iface, "wl_compositor") == 0 && !p->wl_compositor) {
        uint32_t v = version < 6u ? version : 6u;
        /* wl_registry::bind is opcode 0 */
        p->wl_compositor = (struct wl_compositor*)p->wl.proxy_marshal_flags(
            (struct wl_proxy*)reg, 0, p->wl.compositor_iface, v, 0, name, iface, v, NULL);
    } else if (strcmp(iface, "xdg_wm_base") == 0 && !p->xdg_wm_base) {
        uint32_t v = version < 6u ? version : 6u;
        p->xdg_wm_base = (struct xdg_wm_base*)p->wl.proxy_marshal_flags(
            (struct wl_proxy*)reg, 0, &g_xdg_wm_base_iface, v, 0, name, iface, v, NULL);
        if (p->xdg_wm_base) {
            p->wl.proxy_add_listener((struct wl_proxy*)p->xdg_wm_base, (void (**)(void))&g_xdg_wm_base_listener, p);
        }
    } else if (strcmp(iface, "wl_seat") == 0 && !p->wl_seat) {
        uint32_t v = version < 7u ? version : 7u;
        p->wl_seat = (struct wl_seat*)p->wl.proxy_marshal_flags(
            (struct wl_proxy*)reg, 0, p->wl.seat_iface, v, 0, name, iface, v, NULL);
        if (p->wl_seat) {
            p->wl.proxy_add_listener((struct wl_proxy*)p->wl_seat, (void (**)(void))&g_wl_seat_listener, p);
        }
    } else if (strcmp(iface, "wl_output") == 0 && !p->wl_output) {
        uint32_t v = version < 4u ? version : 4u;
        p->wl_output = (struct wl_output*)p->wl.proxy_marshal_flags(
            (struct wl_proxy*)reg, 0, p->wl.output_iface, v, 0, name, iface, v, NULL);
        if (p->wl_output) {
            p->wl.proxy_add_listener((struct wl_proxy*)p->wl_output, (void (**)(void))&g_wl_output_listener, p);
        }
    } else if (strcmp(iface, "wp_fractional_scale_manager_v1") == 0 && !p->frac_scale_mgr) {
        p->frac_scale_mgr = (struct wp_fractional_scale_manager_v1*)p->wl.proxy_marshal_flags(
            (struct wl_proxy*)reg, 0, &g_wp_frac_mgr_iface, 1u, 0, name, iface, 1u, NULL);
    } else if (strcmp(iface, "wl_data_device_manager") == 0 && !p->data_dev_mgr) {
        uint32_t v = version < 3u ? version : 3u;
        p->data_dev_mgr = (struct wl_data_device_manager*)p->wl.proxy_marshal_flags(
            (struct wl_proxy*)reg, 0, p->wl.data_device_manager_iface, v, 0, name, iface, v, NULL);
    }
}
static void on_wl_registry_global_remove(void* d, struct wl_registry* reg, uint32_t name) {
    (void)d; (void)reg; (void)name;
}
static const struct {
    void (*global)(void*, struct wl_registry*, uint32_t, const char*, uint32_t);
    void (*global_remove)(void*, struct wl_registry*, uint32_t);
} g_wl_registry_listener = {
    on_wl_registry_global,
    on_wl_registry_global_remove,
};

static void wayland_cleanup(VitroPlatformState* p) {
    if (!p) return;
    if (p->wl.lib) {
        if (p->data_source)    { p->wl.proxy_destroy((struct wl_proxy*)p->data_source); p->data_source = NULL; }
        if (p->pending_offer)  { p->wl.proxy_destroy((struct wl_proxy*)p->pending_offer); p->pending_offer = NULL; }
        if (p->selection_offer){ p->wl.proxy_destroy((struct wl_proxy*)p->selection_offer); p->selection_offer = NULL; }
        if (p->data_device)    { p->wl.proxy_destroy((struct wl_proxy*)p->data_device); p->data_device = NULL; }
        if (p->data_dev_mgr)   { p->wl.proxy_destroy((struct wl_proxy*)p->data_dev_mgr); p->data_dev_mgr = NULL; }
        if (p->frac_scale)     { p->wl.proxy_destroy((struct wl_proxy*)p->frac_scale); p->frac_scale = NULL; }
        if (p->frac_scale_mgr) { p->wl.proxy_destroy((struct wl_proxy*)p->frac_scale_mgr); p->frac_scale_mgr = NULL; }
        if (p->wl_pointer)     { p->wl.proxy_destroy((struct wl_proxy*)p->wl_pointer); p->wl_pointer = NULL; }
        if (p->wl_keyboard)    { p->wl.proxy_destroy((struct wl_proxy*)p->wl_keyboard); p->wl_keyboard = NULL; }
        if (p->wl_seat)        { p->wl.proxy_destroy((struct wl_proxy*)p->wl_seat); p->wl_seat = NULL; }
        if (p->wl_output)      { p->wl.proxy_destroy((struct wl_proxy*)p->wl_output); p->wl_output = NULL; }
        if (p->xdg_toplevel)   { p->wl.proxy_destroy((struct wl_proxy*)p->xdg_toplevel); p->xdg_toplevel = NULL; }
        if (p->xdg_surface)    { p->wl.proxy_destroy((struct wl_proxy*)p->xdg_surface); p->xdg_surface = NULL; }
        if (p->xdg_wm_base)    { p->wl.proxy_destroy((struct wl_proxy*)p->xdg_wm_base); p->xdg_wm_base = NULL; }
        if (p->wl_surface)     { p->wl.proxy_destroy((struct wl_proxy*)p->wl_surface); p->wl_surface = NULL; }
        if (p->wl_compositor)  { p->wl.proxy_destroy((struct wl_proxy*)p->wl_compositor); p->wl_compositor = NULL; }
        if (p->wl_registry)    { p->wl.proxy_destroy((struct wl_proxy*)p->wl_registry); p->wl_registry = NULL; }
        if (p->wl_display)     { p->wl.display_disconnect(p->wl_display); p->wl_display = NULL; }
        dlclose(p->wl.lib);
        p->wl.lib = NULL;
    }
    if (p->xkb.lib) {
        if (p->xkb_state)  { p->xkb.state_unref(p->xkb_state); p->xkb_state = NULL; }
        if (p->xkb_keymap) { p->xkb.keymap_unref(p->xkb_keymap); p->xkb_keymap = NULL; }
        if (p->xkb_ctx)    { p->xkb.context_unref(p->xkb_ctx); p->xkb_ctx = NULL; }
        dlclose(p->xkb.lib);
        p->xkb.lib = NULL;
    }
}

static int try_init_wayland(VitroPlatformState* p, int32_t width, int32_t height, const char* title) {
    if (!load_wayland_api(&p->wl)) return 0;
    init_wayland_ext_interfaces(p->wl.surface_iface);

    if (load_xkb_api(&p->xkb)) {
        p->xkb_ctx = p->xkb.context_new(XKB_CONTEXT_NO_FLAGS);
    }

    p->wl_display = p->wl.display_connect(NULL);
    if (!p->wl_display) {
        wayland_cleanup(p);
        return 0;
    }

    /* wl_display::get_registry is opcode 1 */
    p->wl_registry = (struct wl_registry*)p->wl.proxy_marshal_flags(
        (struct wl_proxy*)p->wl_display, 1, p->wl.registry_iface, 1, 0, NULL);
    if (!p->wl_registry) {
        wayland_cleanup(p);
        return 0;
    }
    p->wl.proxy_add_listener((struct wl_proxy*)p->wl_registry, (void (**)(void))&g_wl_registry_listener, p);
    p->wl.display_roundtrip(p->wl_display);

    if (!p->wl_compositor || !p->xdg_wm_base) {
        wayland_cleanup(p);
        return 0;
    }

    /* wl_compositor::create_surface is opcode 0 */
    p->wl_surface = (struct wl_surface*)p->wl.proxy_marshal_flags(
        (struct wl_proxy*)p->wl_compositor, 0, p->wl.surface_iface,
        p->wl.proxy_get_version((struct wl_proxy*)p->wl_compositor), 0, NULL);
    if (!p->wl_surface) {
        wayland_cleanup(p);
        return 0;
    }
    p->wl.proxy_add_listener((struct wl_proxy*)p->wl_surface, (void (**)(void))&g_wl_surface_listener, p);

    if (p->frac_scale_mgr) {
        /* wp_fractional_scale_manager_v1::get_fractional_scale is opcode 1 */
        p->frac_scale = (struct wp_fractional_scale_v1*)p->wl.proxy_marshal_flags(
            (struct wl_proxy*)p->frac_scale_mgr, 1, &g_wp_frac_scale_iface, 1, 0, NULL, p->wl_surface);
        if (p->frac_scale) {
            p->wl.proxy_add_listener((struct wl_proxy*)p->frac_scale, (void (**)(void))&g_frac_scale_listener, p);
        }
    }

    /* xdg_wm_base::get_xdg_surface is opcode 2 */
    p->xdg_surface = (struct xdg_surface*)p->wl.proxy_marshal_flags(
        (struct wl_proxy*)p->xdg_wm_base, 2, &g_xdg_surface_iface,
        p->wl.proxy_get_version((struct wl_proxy*)p->xdg_wm_base), 0, NULL, p->wl_surface);
    if (!p->xdg_surface) {
        wayland_cleanup(p);
        return 0;
    }
    p->wl.proxy_add_listener((struct wl_proxy*)p->xdg_surface, (void (**)(void))&g_xdg_surface_listener, p);

    /* xdg_surface::get_toplevel is opcode 1 */
    p->xdg_toplevel = (struct xdg_toplevel*)p->wl.proxy_marshal_flags(
        (struct wl_proxy*)p->xdg_surface, 1, &g_xdg_toplevel_iface,
        p->wl.proxy_get_version((struct wl_proxy*)p->xdg_surface), 0, NULL);
    if (!p->xdg_toplevel) {
        wayland_cleanup(p);
        return 0;
    }
    p->wl.proxy_add_listener((struct wl_proxy*)p->xdg_toplevel, (void (**)(void))&g_xdg_toplevel_listener, p);

    const char* win_title = title ? title : "Tesla / Vitro - Liquid Glass Sandbox Studio";
    /* xdg_toplevel::set_title is opcode 2, set_app_id is opcode 3 */
    uint32_t tl_ver = p->wl.proxy_get_version((struct wl_proxy*)p->xdg_toplevel);
    p->wl.proxy_marshal_flags((struct wl_proxy*)p->xdg_toplevel, 2, NULL, tl_ver, 0, win_title);
    p->wl.proxy_marshal_flags((struct wl_proxy*)p->xdg_toplevel, 3, NULL, tl_ver, 0, "vitro.tesla-gui");

    if (p->data_dev_mgr && p->wl_seat) {
        /* wl_data_device_manager::get_data_device is opcode 1 */
        p->data_device = (struct wl_data_device*)p->wl.proxy_marshal_flags(
            (struct wl_proxy*)p->data_dev_mgr, 1, p->wl.data_device_iface,
            p->wl.proxy_get_version((struct wl_proxy*)p->data_dev_mgr), 0, NULL, p->wl_seat);
        if (p->data_device) {
            p->wl.proxy_add_listener((struct wl_proxy*)p->data_device, (void (**)(void))&g_wl_data_device_listener, p);
        }
    }

    p->logical_w = width;
    p->logical_h = height;
    p->phys_w = width;
    p->phys_h = height;
    p->dpi_scale = 1.0f;
    p->wl_output_scale = 1;

    wl_surface_commit_proxy(p);
    p->wl.display_roundtrip(p->wl_display);
    if (!p->wl_configured) {
        p->wl.display_roundtrip(p->wl_display);
    }

    p->kind = LINUX_DISP_WAYLAND;
    fprintf(stderr, "[vitro] Linux display backend: Wayland (%dx%d logical, %dx%d physical, scale=%.2f)\n",
            p->logical_w, p->logical_h, p->phys_w, p->phys_h, p->dpi_scale);
    return 1;
}

/* ============================================================================
 * X11 / Xlib Fallback Implementation
 * ============================================================================ */

static void x11_cleanup(VitroPlatformState* p) {
    if (!p) return;
    if (p->x11.lib) {
        if (p->x11_display) {
            if (p->x11_window) {
                p->x11.DestroyWindow(p->x11_display, p->x11_window);
                p->x11_window = 0;
            }
            p->x11.CloseDisplay(p->x11_display);
            p->x11_display = NULL;
        }
        dlclose(p->x11.lib);
        p->x11.lib = NULL;
    }
}

static int try_init_x11(VitroPlatformState* p, int32_t width, int32_t height, const char* title) {
    if (!load_x11_api(&p->x11)) return 0;

    p->x11_display = p->x11.OpenDisplay(NULL);
    if (!p->x11_display) {
        x11_cleanup(p);
        return 0;
    }

    int screen = p->x11.DefaultScreen(p->x11_display);
    Window root = p->x11.RootWindow(p->x11_display, screen);
    p->x11_window = p->x11.CreateSimpleWindow(
        p->x11_display, root, 0, 0,
        (unsigned int)(width > 64 ? width : 1280),
        (unsigned int)(height > 64 ? height : 720),
        0, 0, 0
    );
    if (!p->x11_window) {
        x11_cleanup(p);
        return 0;
    }

    p->x11.StoreName(p->x11_display, p->x11_window,
                     title ? title : "Tesla / Vitro - Liquid Glass Sandbox Studio");
    p->x11.SelectInput(
        p->x11_display, p->x11_window,
        X11_ExposureMask | X11_StructureNotifyMask |
        X11_KeyPressMask | X11_KeyReleaseMask |
        X11_ButtonPressMask | X11_ButtonReleaseMask |
        X11_PointerMotionMask | X11_FocusChangeMask |
        X11_PropertyChangeMask
    );

    p->atom_wm_delete   = p->x11.InternAtom(p->x11_display, "WM_DELETE_WINDOW", 0);
    p->atom_clipboard   = p->x11.InternAtom(p->x11_display, "CLIPBOARD", 0);
    p->atom_targets     = p->x11.InternAtom(p->x11_display, "TARGETS", 0);
    p->atom_utf8_string = p->x11.InternAtom(p->x11_display, "UTF8_STRING", 0);
    p->atom_string      = p->x11.InternAtom(p->x11_display, "STRING", 0);
    p->atom_text        = p->x11.InternAtom(p->x11_display, "TEXT", 0);
    p->atom_vitro_clip  = p->x11.InternAtom(p->x11_display, "VITRO_CLIPBOARD_PROP", 0);
    p->x11.SetWMProtocols(p->x11_display, p->x11_window, &p->atom_wm_delete, 1);

    p->x11.MapWindow(p->x11_display, p->x11_window);
    p->x11.Flush(p->x11_display);

    p->logical_w = width;
    p->logical_h = height;
    p->phys_w = width;
    p->phys_h = height;
    p->dpi_scale = 1.0f;
    p->kind = LINUX_DISP_X11;

    fprintf(stderr, "[vitro] Linux display backend: X11 (%dx%d)\n", p->logical_w, p->logical_h);
    return 1;
}

static void x11_handle_selection_request(VitroPlatformState* p, const XSelectionRequestEvent* req) {
    if (!p || !req || !p->x11_display) return;
    XEvent resp;
    memset(&resp, 0, sizeof(resp));
    resp.xselection.type = X11_SelectionNotify;
    resp.xselection.requestor = req->requestor;
    resp.xselection.selection = req->selection;
    resp.xselection.target = req->target;
    resp.xselection.time = req->time;
    resp.xselection.property = X11_None;

    Atom prop = (req->property != X11_None) ? req->property : req->target;
    if (req->target == p->atom_targets) {
        Atom supported[3] = { p->atom_targets, p->atom_utf8_string, p->atom_string };
        p->x11.ChangeProperty(
            p->x11_display, req->requestor, prop,
            p->x11.InternAtom(p->x11_display, "ATOM", 0), 32,
            X11_PropModeReplace, (const unsigned char*)supported, 3
        );
        resp.xselection.property = prop;
    } else if (req->target == p->atom_utf8_string || req->target == p->atom_string || req->target == p->atom_text) {
        p->x11.ChangeProperty(
            p->x11_display, req->requestor, prop, req->target, 8,
            X11_PropModeReplace,
            (const unsigned char*)p->x11_clip_owned,
            (int)strlen(p->x11_clip_owned)
        );
        resp.xselection.property = prop;
    }

    p->x11.SendEvent(p->x11_display, req->requestor, 0, 0, &resp);
    p->x11.Flush(p->x11_display);
}

static void x11_dispatch_event(VitroPlatformState* p, XEvent* ev) {
    if (!p || !ev) return;
    VitroInput* in = p->pending_input;
    int32_t* force_redraw = p->force_redraw;

    switch (ev->type) {
        case X11_ClientMessage:
            if ((Atom)ev->xclient.data.l[0] == p->atom_wm_delete) {
                p->urgent_quit = 1;
                if (in) in->should_close = 1;
            }
            break;
        case X11_ConfigureNotify: {
            int32_t nw = ev->xconfigure.width;
            int32_t nh = ev->xconfigure.height;
            if (nw > 64 && nh > 64 && (nw != p->logical_w || nh != p->logical_h)) {
                linux_update_physical_size(p, nw, nh, p->dpi_scale);
            }
            break;
        }
        case X11_Expose:
        case X11_FocusIn:
            if (force_redraw) *force_redraw = 1;
            break;
        case X11_FocusOut:
            if (in) {
                if (in->mouse_down) {
                    in->mouse_down = 0;
                    in->mouse_just_released = 1;
                }
                in->key_activate_held = 0;
                in->key_shift = 0;
                in->key_ctrl = 0;
            }
            break;
        case X11_MotionNotify:
            if (in) {
                in->mouse_x = (float)ev->xmotion.x;
                in->mouse_y = (float)ev->xmotion.y;
            }
            break;
        case X11_ButtonPress:
            if (in && ev->xbutton.button == X11_Button1) {
                in->mouse_x = (float)ev->xbutton.x;
                in->mouse_y = (float)ev->xbutton.y;
                in->mouse_down = 1;
                in->mouse_just_pressed = 1;
            }
            break;
        case X11_ButtonRelease:
            if (in && ev->xbutton.button == X11_Button1) {
                in->mouse_x = (float)ev->xbutton.x;
                in->mouse_y = (float)ev->xbutton.y;
                in->mouse_down = 0;
                in->mouse_just_released = 1;
            }
            break;
        case X11_KeyPress:
        case X11_KeyRelease: {
            if (in) {
                int pressed = (ev->type == X11_KeyPress) ? 1 : 0;
                int shift_dn = (ev->xkey.state & X11_ShiftMask) != 0;
                int ctrl_dn  = (ev->xkey.state & X11_ControlMask) != 0;
                char buf[32] = {0};
                KeySym ks = 0;
                int n = 0;
                if (pressed) {
                    n = p->x11.LookupString(&ev->xkey, buf, (int)sizeof(buf) - 1, &ks, NULL);
                    if (n < 0) n = 0;
                } else {
                    ks = p->x11.LookupKeysym(&ev->xkey, 0);
                }
                linux_handle_key_event(in, (uint32_t)ks, pressed, shift_dn, ctrl_dn, buf, (size_t)n);
            }
            break;
        }
        case X11_SelectionRequest:
            x11_handle_selection_request(p, &ev->xselectionrequest);
            break;
        case X11_SelectionClear:
            p->x11_clip_is_owner = 0;
            break;
        default:
            break;
    }
}

/* ============================================================================
 * Public PAL Implementation (vitro_platform.h)
 * ============================================================================ */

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
    if (!out_plat) return VITRO_PLAT_ERR;
    *out_plat = NULL;

    const char* override_env = getenv("VITRO_LINUX_DISPLAY");
    const char* wl_env = getenv("WAYLAND_DISPLAY");
    const char* x11_env = getenv("DISPLAY");

    int want_wl = 0;
    int want_x11 = 0;
    if (override_env && override_env[0]) {
        if (strcmp(override_env, "headless") == 0 || strcmp(override_env, "none") == 0) {
            return VITRO_PLAT_HEADLESS_ONLY;
        } else if (strcmp(override_env, "wayland") == 0) {
            want_wl = 1;
        } else if (strcmp(override_env, "x11") == 0) {
            want_x11 = 1;
        } else {
            want_wl = (wl_env && wl_env[0]) ? 1 : 0;
            want_x11 = (x11_env && x11_env[0]) ? 1 : 0;
        }
    } else {
        want_wl = (wl_env && wl_env[0]) ? 1 : 0;
        want_x11 = (x11_env && x11_env[0]) ? 1 : 0;
    }

    if (!want_wl && !want_x11) {
        return VITRO_PLAT_HEADLESS_ONLY;
    }

    VitroPlatformState* p = (VitroPlatformState*)calloc(1, sizeof(VitroPlatformState));
    if (!p) return VITRO_PLAT_ERR;

    p->logical_w = width > 64 ? width : 1280;
    p->logical_h = height > 64 ? height : 720;
    p->phys_w = p->logical_w;
    p->phys_h = p->logical_h;
    p->dpi_scale = 1.0f;
    p->pending_input = pending_input;
    p->force_redraw = force_redraw;

    int ok = 0;
    if (want_wl) {
        ok = try_init_wayland(p, p->logical_w, p->logical_h, title);
    }
    if (!ok && want_x11) {
        ok = try_init_x11(p, p->logical_w, p->logical_h, title);
    }

    if (!ok) {
        free(p);
        /* Gracefully fall back to headless if no interactive server could be opened */
        return VITRO_PLAT_HEADLESS_ONLY;
    }

    if (pending_input) {
        pending_input->window_width = p->logical_w;
        pending_input->window_height = p->logical_h;
    }
    *out_plat = p;
    return VITRO_PLAT_OK;
}

void vitro_plat_shutdown_window(VitroPlatformState* plat) {
    if (!plat) return;
    if (plat->kind == LINUX_DISP_WAYLAND) {
        wayland_cleanup(plat);
    } else if (plat->kind == LINUX_DISP_X11) {
        x11_cleanup(plat);
    }
    free(plat);
}

WGPUSurface vitro_plat_create_surface(VitroPlatformState* plat, WGPUInstance instance) {
    if (!plat || !instance) return NULL;

    if (plat->kind == LINUX_DISP_WAYLAND && plat->wl_display && plat->wl_surface) {
        WGPUSurfaceSourceWaylandSurface src = WGPU_SURFACE_SOURCE_WAYLAND_SURFACE_INIT;
        src.display = plat->wl_display;
        src.surface = plat->wl_surface;
        WGPUSurfaceDescriptor sdesc = WGPU_SURFACE_DESCRIPTOR_INIT;
        sdesc.nextInChain = &src.chain;
        return wgpuInstanceCreateSurface(instance, &sdesc);
    }

    if (plat->kind == LINUX_DISP_X11 && plat->x11_display && plat->x11_window) {
        WGPUSurfaceSourceXlibWindow src = WGPU_SURFACE_SOURCE_XLIB_WINDOW_INIT;
        src.display = plat->x11_display;
        src.window = (uint64_t)plat->x11_window;
        WGPUSurfaceDescriptor sdesc = WGPU_SURFACE_DESCRIPTOR_INIT;
        sdesc.nextInChain = &src.chain;
        return wgpuInstanceCreateSurface(instance, &sdesc);
    }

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
    if (!plat) {
        if (out_dpi_scale) *out_dpi_scale = 1.0f;
        return;
    }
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

    if (plat->kind == LINUX_DISP_WAYLAND && plat->wl_display) {
        while (plat->wl.display_prepare_read(plat->wl_display) != 0) {
            plat->wl.display_dispatch_pending(plat->wl_display);
        }
        plat->wl.display_flush(plat->wl_display);

        struct pollfd pfd;
        pfd.fd = plat->wl.display_get_fd(plat->wl_display);
        pfd.events = POLLIN;
        pfd.revents = 0;
        if (poll(&pfd, 1, 0) > 0 && (pfd.revents & POLLIN)) {
            plat->wl.display_read_events(plat->wl_display);
        } else {
            plat->wl.display_cancel_read(plat->wl_display);
        }
        plat->wl.display_dispatch_pending(plat->wl_display);
    } else if (plat->kind == LINUX_DISP_X11 && plat->x11_display) {
        while (plat->x11.Pending(plat->x11_display) > 0) {
            XEvent ev;
            plat->x11.NextEvent(plat->x11_display, &ev);
            x11_dispatch_event(plat, &ev);
        }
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
    plat->pending_input = pending_input;
    int wait_ms = is_solid_frame ? -1 : ((timeout_ms > 0) ? timeout_ms : 50);

    if (plat->kind == LINUX_DISP_WAYLAND && plat->wl_display) {
        for (;;) {
            while (plat->wl.display_prepare_read(plat->wl_display) != 0) {
                plat->wl.display_dispatch_pending(plat->wl_display);
                if (!is_solid_frame) return;
            }
            plat->wl.display_flush(plat->wl_display);

            struct pollfd pfd;
            pfd.fd = plat->wl.display_get_fd(plat->wl_display);
            pfd.events = POLLIN;
            pfd.revents = 0;

            int prc = poll(&pfd, 1, wait_ms);
            if (prc > 0 && (pfd.revents & POLLIN)) {
                plat->wl.display_read_events(plat->wl_display);
                float prev_x = pending_input ? pending_input->mouse_x : 0.0f;
                float prev_y = pending_input ? pending_input->mouse_y : 0.0f;
                plat->wl_non_motion_event = 0;
                plat->wl_motion_event = 0;
                plat->wl.display_dispatch_pending(plat->wl_display);

                if (is_solid_frame &&
                    !plat->wl_non_motion_event &&
                    plat->wl_motion_event &&
                    pending_input &&
                    !pending_input->mouse_down &&
                    !pending_input->should_close &&
                    has_ui_rects &&
                    point_in_ui_fn) {
                    if (!point_in_ui_fn(prev_x, prev_y, 8.0f) &&
                        !point_in_ui_fn(pending_input->mouse_x, pending_input->mouse_y, 8.0f)) {
                        /* Background pointer motion outside all UI bounds: stay asleep (0% idle GPU) */
                        continue;
                    }
                }
                break;
            } else {
                plat->wl.display_cancel_read(plat->wl_display);
                if (prc < 0 && errno == EINTR) continue;
                break;
            }
        }
    } else if (plat->kind == LINUX_DISP_X11 && plat->x11_display) {
        int fd = plat->x11.ConnectionNumber(plat->x11_display);
        for (;;) {
            if (plat->x11.Pending(plat->x11_display) == 0) {
                struct pollfd pfd;
                pfd.fd = fd;
                pfd.events = POLLIN;
                pfd.revents = 0;
                int prc = poll(&pfd, 1, wait_ms);
                if (prc == 0) break;
                if (prc < 0) {
                    if (errno == EINTR) continue;
                    break;
                }
            }
            if (!is_solid_frame) break;
            if (plat->x11.Pending(plat->x11_display) <= 0) continue;

            XEvent ev;
            plat->x11.PeekEvent(plat->x11_display, &ev);
            if (ev.type == X11_MotionNotify &&
                ev.xmotion.window == plat->x11_window &&
                pending_input &&
                !pending_input->mouse_down &&
                has_ui_rects &&
                point_in_ui_fn) {
                float nx = (float)ev.xmotion.x;
                float ny = (float)ev.xmotion.y;
                if (!point_in_ui_fn(pending_input->mouse_x, pending_input->mouse_y, 8.0f) &&
                    !point_in_ui_fn(nx, ny, 8.0f)) {
                    plat->x11.NextEvent(plat->x11_display, &ev);
                    pending_input->mouse_x = nx;
                    pending_input->mouse_y = ny;
                    continue;
                }
            }
            break;
        }
    }
}

int vitro_plat_check_urgent_quit(VitroPlatformState* plat) {
    if (!plat) return 0;
    if (plat->urgent_quit) return 1;
    if (plat->pending_input && plat->pending_input->should_close) return 1;

    if (plat->kind == LINUX_DISP_X11 && plat->x11_display && plat->x11.Pending(plat->x11_display) > 0) {
        XEvent ev;
        plat->x11.PeekEvent(plat->x11_display, &ev);
        if (ev.type == X11_ClientMessage && (Atom)ev.xclient.data.l[0] == plat->atom_wm_delete) {
            plat->urgent_quit = 1;
            return 1;
        }
    }
    return 0;
}

void vitro_plat_clipboard_set(VitroPlatformState* plat, const char* utf8) {
    if (!plat) return;
    if (!utf8) utf8 = "";

    if (plat->kind == LINUX_DISP_WAYLAND && plat->data_dev_mgr && plat->data_device) {
        snprintf(plat->wl_clip_owned, sizeof(plat->wl_clip_owned), "%s", utf8);
        if (plat->data_source) {
            plat->wl.proxy_destroy((struct wl_proxy*)plat->data_source);
            plat->data_source = NULL;
        }
        /* wl_data_device_manager::create_data_source is opcode 0 */
        plat->data_source = (struct wl_data_source*)plat->wl.proxy_marshal_flags(
            (struct wl_proxy*)plat->data_dev_mgr, 0, plat->wl.data_source_iface,
            plat->wl.proxy_get_version((struct wl_proxy*)plat->data_dev_mgr), 0, NULL);
        if (plat->data_source) {
            plat->wl.proxy_add_listener((struct wl_proxy*)plat->data_source, (void (**)(void))&g_wl_data_source_listener, plat);
            uint32_t ds_ver = plat->wl.proxy_get_version((struct wl_proxy*)plat->data_source);
            /* wl_data_source::offer is opcode 0 */
            plat->wl.proxy_marshal_flags((struct wl_proxy*)plat->data_source, 0, NULL, ds_ver, 0, "text/plain;charset=utf-8");
            plat->wl.proxy_marshal_flags((struct wl_proxy*)plat->data_source, 0, NULL, ds_ver, 0, "text/plain");
            /* wl_data_device::set_selection is opcode 1 */
            plat->wl.proxy_marshal_flags(
                (struct wl_proxy*)plat->data_device, 1, NULL,
                plat->wl.proxy_get_version((struct wl_proxy*)plat->data_device), 0,
                plat->data_source, plat->wl_last_serial);
            plat->wl.display_flush(plat->wl_display);
            plat->wl_clip_is_owner = 1;
        }
    } else if (plat->kind == LINUX_DISP_X11 && plat->x11_display && plat->x11_window) {
        snprintf(plat->x11_clip_owned, sizeof(plat->x11_clip_owned), "%s", utf8);
        plat->x11.SetSelectionOwner(plat->x11_display, plat->atom_clipboard, plat->x11_window, X11_CurrentTime);
        plat->x11.Flush(plat->x11_display);
        plat->x11_clip_is_owner = 1;
    }
}

static void copy_printable_ascii(char* dst, size_t cap, const char* src, size_t src_len) {
    size_t out_i = 0;
    for (size_t i = 0; i < src_len && out_i + 1 < cap; i++) {
        unsigned char c = (unsigned char)src[i];
        if (c >= 32u && c <= 126u) {
            dst[out_i++] = (char)c;
        }
    }
    dst[out_i] = '\0';
}

int vitro_plat_clipboard_get(VitroPlatformState* plat, char* buf, size_t cap) {
    if (!plat || !buf || cap == 0) return 0;

    if (plat->kind == LINUX_DISP_WAYLAND) {
        if (plat->wl_clip_is_owner) {
            copy_printable_ascii(buf, cap, plat->wl_clip_owned, strlen(plat->wl_clip_owned));
            return 1;
        }
        if (plat->selection_offer && plat->selection_offer_mime[0]) {
            int fds[2];
            if (pipe(fds) != 0) return 0;
            /* wl_data_offer::receive is opcode 1 */
            plat->wl.proxy_marshal_flags(
                (struct wl_proxy*)plat->selection_offer, 1, NULL,
                plat->wl.proxy_get_version((struct wl_proxy*)plat->selection_offer), 0,
                plat->selection_offer_mime, fds[1]);
            plat->wl.display_flush(plat->wl_display);
            close(fds[1]);

            char raw[VITRO_LINUX_CLIP_CAP];
            size_t total = 0;
            struct pollfd pfd;
            pfd.fd = fds[0];
            pfd.events = POLLIN;
            while (total + 1 < sizeof(raw)) {
                pfd.revents = 0;
                int rc = poll(&pfd, 1, 150);
                if (rc <= 0) break;
                ssize_t n = read(fds[0], raw + total, sizeof(raw) - 1 - total);
                if (n <= 0) break;
                total += (size_t)n;
            }
            close(fds[0]);
            raw[total] = '\0';
            copy_printable_ascii(buf, cap, raw, total);
            return 1;
        }
        return 0;
    }

    if (plat->kind == LINUX_DISP_X11 && plat->x11_display && plat->x11_window) {
        if (plat->x11_clip_is_owner) {
            copy_printable_ascii(buf, cap, plat->x11_clip_owned, strlen(plat->x11_clip_owned));
            return 1;
        }
        Window owner = plat->x11.GetSelectionOwner(plat->x11_display, plat->atom_clipboard);
        if (owner == X11_None) return 0;

        plat->x11.ConvertSelection(
            plat->x11_display, plat->atom_clipboard, plat->atom_utf8_string,
            plat->atom_vitro_clip, plat->x11_window, X11_CurrentTime
        );
        plat->x11.Flush(plat->x11_display);

        double deadline = vitro_plat_now_sec() + 0.15;
        int fd = plat->x11.ConnectionNumber(plat->x11_display);
        while (vitro_plat_now_sec() < deadline) {
            while (plat->x11.Pending(plat->x11_display) > 0) {
                XEvent ev;
                plat->x11.NextEvent(plat->x11_display, &ev);
                if (ev.type == X11_SelectionNotify && ev.xselection.selection == plat->atom_clipboard) {
                    if (ev.xselection.property == X11_None) return 0;
                    Atom actual_type = X11_None;
                    int actual_fmt = 0;
                    unsigned long nitems = 0, bytes_after = 0;
                    unsigned char* data = NULL;
                    if (plat->x11.GetWindowProperty(
                            plat->x11_display, plat->x11_window, plat->atom_vitro_clip,
                            0, (long)(VITRO_LINUX_CLIP_CAP / 4), 1, X11_AnyPropertyType,
                            &actual_type, &actual_fmt, &nitems, &bytes_after, &data) == 0 && data) {
                        copy_printable_ascii(buf, cap, (const char*)data, (size_t)nitems);
                        plat->x11.Free(data);
                        return 1;
                    }
                    return 0;
                }
                x11_dispatch_event(plat, &ev);
            }
            struct pollfd pfd;
            pfd.fd = fd;
            pfd.events = POLLIN;
            pfd.revents = 0;
            poll(&pfd, 1, 10);
        }
        return 0;
    }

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

static void linux_scan_dir_rec(const char* base_dir, int depth, int max_depth, VitroScanEntryFn on_file, void* user_data) {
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
            linux_scan_dir_rec(full, depth + 1, max_depth, on_file, user_data);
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
    linux_scan_dir_rec(base_dir, 0, max_depth, on_file, user_data);
}

int vitro_plat_download_file(const char* url, const char* tmp_path) {
    if (!url || !tmp_path) return -1;
    char cmd[2048];
    snprintf(cmd, sizeof(cmd),
        "curl -fsSL --max-time 18 -A 'Mozilla/5.0 (compatible; Vitro-Wallpaper-Cache/0.9)' -o '%s' '%s' >/dev/null 2>&1",
        tmp_path, url);
    return system(cmd);
}
