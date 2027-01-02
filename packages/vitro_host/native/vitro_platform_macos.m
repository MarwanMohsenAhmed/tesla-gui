/* ============================================================================
 * Vitro Platform Backend: macOS (Cocoa + CAMetalLayer, Metal)
 *
 * Implements the internal PAL contract (vitro_platform.h) for Apple Silicon
 * (arm64) and Intel (x86_64) macOS hosts:
 *   - NSApplication + NSWindow + CAMetalLayer-backed NSView
 *   - WGPUSurface creation via WGPUSurfaceSourceMetalLayer
 *   - Retina backingScaleFactor handling (logical points at Blood boundary,
 *     physical drawable pixels on Metal swapchain / render targets) and live
 *     display-change updates via windowDidChangeBackingProperties:
 *   - Flipped Cocoa Y -> Vitro top-left logical pointer coordinate conversion
 *   - NSEvent keyboard/text/modifier translation with macOS Command -> Vitro
 *     Ctrl shortcut mapping (Cmd+C/V/X/A/Z/Y/S/D/M/F)
 *   - NSPasteboard UTF-8 clipboard integration
 *   - Event-driven idle sleep via nextEventMatchingMask:untilDate: with
 *     pointer-outside-UI filtering in Solid mode (0% idle GPU)
 *   - _NSGetExecutablePath + realpath executable directory resolution
 *
 * Compiled with Objective-C ARC (-fobjc-arc).
 * ============================================================================ */

#include "vitro_platform.h"

#import <Cocoa/Cocoa.h>
#import <QuartzCore/CAMetalLayer.h>
#import <Metal/Metal.h>

#include <mach-o/dyld.h>
#include <dirent.h>
#include <limits.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

/* Standard macOS virtual keycodes (Carbon/HIToolbox Events.h values,
 * inlined here so we do not depend on linking the Carbon framework). */
enum {
    VITRO_KVK_ANSI_A            = 0x00,
    VITRO_KVK_ANSI_S            = 0x01,
    VITRO_KVK_ANSI_D            = 0x02,
    VITRO_KVK_ANSI_F            = 0x03,
    VITRO_KVK_ANSI_Z            = 0x06,
    VITRO_KVK_ANSI_X            = 0x07,
    VITRO_KVK_ANSI_C            = 0x08,
    VITRO_KVK_ANSI_V            = 0x09,
    VITRO_KVK_ANSI_Q            = 0x0C,
    VITRO_KVK_ANSI_W            = 0x0D,
    VITRO_KVK_ANSI_R            = 0x0F,
    VITRO_KVK_ANSI_Y            = 0x10,
    VITRO_KVK_ANSI_0            = 0x1D,
    VITRO_KVK_Return            = 0x24,
    VITRO_KVK_ANSI_L            = 0x25,
    VITRO_KVK_ANSI_M            = 0x2E,
    VITRO_KVK_Tab               = 0x30,
    VITRO_KVK_Space             = 0x31,
    VITRO_KVK_Delete            = 0x33, /* Backspace */
    VITRO_KVK_Escape            = 0x35,
    VITRO_KVK_ANSI_KeypadEnter  = 0x4C,
    VITRO_KVK_F6                = 0x61,
    VITRO_KVK_F7                = 0x62,
    VITRO_KVK_Home              = 0x73,
    VITRO_KVK_ForwardDelete     = 0x75, /* Forward Delete */
    VITRO_KVK_End               = 0x77,
    VITRO_KVK_LeftArrow         = 0x7B,
    VITRO_KVK_RightArrow        = 0x7C,
    VITRO_KVK_DownArrow         = 0x7D,
    VITRO_KVK_UpArrow           = 0x7E
};

/* C-compatible platform state; Objective-C objects are retained via
 * CFBridgingRetain / CFBridgingRelease so this struct stays ARC-compliant. */
struct VitroPlatformState {
    void* window_ref;    /* NSWindow* */
    void* view_ref;      /* VitroMetalView* */
    void* layer_ref;     /* CAMetalLayer* */
    void* delegate_ref;  /* VitroWindowDelegate* */
    int32_t logical_w;
    int32_t logical_h;
    int32_t phys_w;
    int32_t phys_h;
    float dpi_scale;
    int32_t close_requested;
    VitroInput* pending_input;
    int32_t* force_redraw;
};

static void macos_sync_layer_metrics(VitroPlatformState* plat, int mark_resized);

/* ============================================================================
 * Custom CAMetalLayer-backed NSView
 * ============================================================================ */

@interface VitroMetalView : NSView
@end

@implementation VitroMetalView

+ (Class)layerClass {
    return [CAMetalLayer class];
}

- (instancetype)initWithFrame:(NSRect)frameRect {
    self = [super initWithFrame:frameRect];
    if (self) {
        self.wantsLayer = YES;
        self.layerContentsRedrawPolicy = NSViewLayerContentsRedrawDuringViewResize;
    }
    return self;
}

- (CALayer*)makeBackingLayer {
    CAMetalLayer* layer = [CAMetalLayer layer];
    layer.pixelFormat = MTLPixelFormatBGRA8Unorm;
    layer.framebufferOnly = YES;
    return layer;
}

- (BOOL)wantsUpdateLayer {
    return YES;
}

- (BOOL)acceptsFirstResponder {
    return YES;
}

- (BOOL)isOpaque {
    return YES;
}

@end

/* ============================================================================
 * NSWindowDelegate (Resize, Retina Backing Change, Focus, Close)
 * ============================================================================ */

@interface VitroWindowDelegate : NSObject <NSWindowDelegate> {
@public
    VitroPlatformState* _plat;
}
@end

@implementation VitroWindowDelegate

- (BOOL)windowShouldClose:(NSWindow*)sender {
    (void)sender;
    if (_plat) {
        _plat->close_requested = 1;
        if (_plat->pending_input) {
            _plat->pending_input->should_close = 1;
        }
    }
    /* Return NO so vitro_host_shutdown() releases WGPUSurface before the
     * NSWindow and CAMetalLayer are torn down. */
    return NO;
}

- (void)windowWillClose:(NSNotification*)notification {
    (void)notification;
    if (_plat) {
        _plat->close_requested = 1;
        if (_plat->pending_input) {
            _plat->pending_input->should_close = 1;
        }
    }
}

- (void)windowDidResize:(NSNotification*)notification {
    (void)notification;
    if (_plat) {
        macos_sync_layer_metrics(_plat, 1);
    }
}

- (void)windowDidChangeBackingProperties:(NSNotification*)notification {
    (void)notification;
    if (_plat) {
        macos_sync_layer_metrics(_plat, 1);
    }
}

- (void)windowDidBecomeKey:(NSNotification*)notification {
    (void)notification;
    if (_plat && _plat->force_redraw) {
        *_plat->force_redraw = 1;
    }
}

- (void)windowDidResignKey:(NSNotification*)notification {
    (void)notification;
    if (_plat && _plat->pending_input) {
        VitroInput* in = _plat->pending_input;
        if (in->mouse_down) {
            in->mouse_down = 0;
            in->mouse_just_released = 1;
        }
        in->key_activate_held = 0;
        in->key_shift = 0;
        in->key_ctrl = 0;
    }
}

- (void)windowDidExpose:(NSNotification*)notification {
    (void)notification;
    if (_plat && _plat->force_redraw) {
        *_plat->force_redraw = 1;
    }
}

- (void)windowDidDeminiaturize:(NSNotification*)notification {
    (void)notification;
    if (_plat && _plat->force_redraw) {
        *_plat->force_redraw = 1;
    }
}

@end

/* ============================================================================
 * Internal Helpers: Backing Scale, Coordinates, Input Translation
 * ============================================================================ */

static void macos_sync_layer_metrics(VitroPlatformState* plat, int mark_resized) {
    if (!plat || !plat->window_ref || !plat->view_ref || !plat->layer_ref) return;

    NSWindow* window = (__bridge NSWindow*)plat->window_ref;
    NSView* view = (__bridge NSView*)plat->view_ref;
    CAMetalLayer* layer = (__bridge CAMetalLayer*)plat->layer_ref;

    NSRect bounds = [view bounds];
    CGFloat backing = [window backingScaleFactor];
    float scale = (backing >= 0.5 && backing <= 8.0) ? (float)backing : 1.0f;

    int32_t lw = (int32_t)lround(bounds.size.width);
    int32_t lh = (int32_t)lround(bounds.size.height);
    if (lw <= 64 || lh <= 64) {
        return;
    }

    int32_t pw = (int32_t)lround((double)lw * (double)scale);
    int32_t ph = (int32_t)lround((double)lh * (double)scale);
    if (pw < 1) pw = 1;
    if (ph < 1) ph = 1;

    layer.contentsScale = (CGFloat)scale;
    layer.drawableSize = CGSizeMake((CGFloat)pw, (CGFloat)ph);

    int changed = (lw != plat->logical_w ||
                   lh != plat->logical_h ||
                   pw != plat->phys_w ||
                   ph != plat->phys_h ||
                   fabsf(scale - plat->dpi_scale) > 0.001f);

    plat->logical_w = lw;
    plat->logical_h = lh;
    plat->phys_w = pw;
    plat->phys_h = ph;
    plat->dpi_scale = scale;

    if (mark_resized && changed) {
        if (plat->pending_input) {
            plat->pending_input->window_width = lw;
            plat->pending_input->window_height = lh;
            plat->pending_input->resized = 1;
        }
        if (plat->force_redraw) {
            *plat->force_redraw = 1;
        }
    }
}

static void macos_event_to_logical_xy(VitroPlatformState* plat, NSEvent* ev, float* out_x, float* out_y) {
    NSView* view = (__bridge NSView*)plat->view_ref;
    NSPoint pt = [view convertPoint:[ev locationInWindow] fromView:nil];
    NSRect bounds = [view bounds];
    *out_x = (float)pt.x;
    *out_y = (float)(bounds.size.height - pt.y);
}

static void macos_push_char(VitroInput* in, uint32_t cp) {
    if (!in) return;
    if (cp < 32u || cp == 127u) return;
    /* Ignore macOS Private Use Area function-key scalars (NSF1FunctionKey..). */
    if (cp >= 0xF700u && cp <= 0xF8FFu) return;
    int c = in->char_count;
    if (c == 0)      in->char_0 = (int32_t)cp;
    else if (c == 1) in->char_1 = (int32_t)cp;
    else if (c == 2) in->char_2 = (int32_t)cp;
    else if (c == 3) in->char_3 = (int32_t)cp;
    if (c < 4) in->char_count = c + 1;
}

static int macos_handle_key_down(VitroPlatformState* plat, NSEvent* ev, VitroInput* in) {
    if (!in) return 0;

    NSEventModifierFlags mods = [ev modifierFlags];
    int shift_dn = (mods & NSEventModifierFlagShift) != 0 ? 1 : 0;
    int cmd_dn   = (mods & NSEventModifierFlagCommand) != 0 ? 1 : 0;
    int ctrl_dn  = (mods & NSEventModifierFlagControl) != 0 ? 1 : 0;
    /* Map macOS Command (and Control) to Vitro's primary shortcut modifier. */
    int primary_dn = (cmd_dn || ctrl_dn) ? 1 : 0;
    int is_repeat = [ev isARepeat] ? 1 : 0;
    unsigned short kc = [ev keyCode];

    in->key_shift = shift_dn;
    in->key_ctrl = primary_dn;

    unichar base_ch = 0;
    NSString* chars_nomod = [ev charactersIgnoringModifiers];
    if (chars_nomod && [chars_nomod length] > 0) {
        base_ch = [chars_nomod characterAtIndex:0];
        if (base_ch >= 'A' && base_ch <= 'Z') {
            base_ch = (unichar)(base_ch - 'A' + 'a');
        }
    }

    if (!is_repeat) {
        if (cmd_dn && (kc == VITRO_KVK_ANSI_Q || base_ch == 'q' ||
                       kc == VITRO_KVK_ANSI_W || base_ch == 'w')) {
            if (plat) plat->close_requested = 1;
            in->should_close = 1;
            return 1;
        }
        if ((kc == VITRO_KVK_ANSI_R || base_ch == 'r') && !primary_dn) in->key_toggle_variant = 1;
        if ((kc == VITRO_KVK_ANSI_0 || base_ch == '0') && !primary_dn) in->key_reset = 1;
        if ((kc == VITRO_KVK_ANSI_S || base_ch == 's') && !primary_dn) in->key_screenshot = 1;
        if ((kc == VITRO_KVK_ANSI_S || base_ch == 's') && primary_dn)  in->key_save = 1;
        if ((kc == VITRO_KVK_ANSI_D || base_ch == 'd') && primary_dn)  in->key_duplicate = 1;
        if (kc == VITRO_KVK_F6 || ((kc == VITRO_KVK_ANSI_M || base_ch == 'm') && primary_dn)) {
            in->key_cycle_render_mode = 1;
        }
        if (kc == VITRO_KVK_F7 || ((kc == VITRO_KVK_ANSI_F || base_ch == 'f') && primary_dn)) {
            in->key_cycle_fps_cap = 1;
        }
        if ((kc == VITRO_KVK_ANSI_L || base_ch == 'l') && !primary_dn) in->key_toggle_loading = 1;
        if ((kc == VITRO_KVK_ANSI_A || base_ch == 'a') && primary_dn)  in->key_select_all = 1;
        if ((kc == VITRO_KVK_ANSI_C || base_ch == 'c') && primary_dn)  in->key_copy = 1;
        if ((kc == VITRO_KVK_ANSI_V || base_ch == 'v') && primary_dn)  in->key_paste = 1;
        if ((kc == VITRO_KVK_ANSI_X || base_ch == 'x') && primary_dn)  in->key_cut = 1;
        if ((kc == VITRO_KVK_ANSI_Z || base_ch == 'z') && primary_dn && !shift_dn) in->key_undo = 1;
        if (((kc == VITRO_KVK_ANSI_Y || base_ch == 'y') && primary_dn) ||
            ((kc == VITRO_KVK_ANSI_Z || base_ch == 'z') && primary_dn && shift_dn)) {
            in->key_redo = 1;
        }
        if (kc == VITRO_KVK_Tab) in->key_tab = 1;
        if (kc == VITRO_KVK_Space || kc == VITRO_KVK_Return || kc == VITRO_KVK_ANSI_KeypadEnter) {
            in->key_activate = 1;
            in->key_activate_held = 1;
        }
        if (kc == VITRO_KVK_Return || kc == VITRO_KVK_ANSI_KeypadEnter) in->key_enter = 1;
        if (kc == VITRO_KVK_Escape) in->key_escape = 1;
    }

    if (kc == VITRO_KVK_LeftArrow)     in->key_left = 1;
    if (kc == VITRO_KVK_RightArrow)    in->key_right = 1;
    if (kc == VITRO_KVK_UpArrow)       in->key_up = 1;
    if (kc == VITRO_KVK_DownArrow)     in->key_down = 1;
    if (kc == VITRO_KVK_Delete)        in->key_backspace = 1;
    if (kc == VITRO_KVK_ForwardDelete) in->key_delete = 1;
    if (kc == VITRO_KVK_Home)          in->key_home = 1;
    if (kc == VITRO_KVK_End)           in->key_end = 1;

    /* Emit printable text characters when Command/Control shortcuts are not held. */
    if (!cmd_dn && !ctrl_dn) {
        NSString* chars = [ev characters];
        if (chars) {
            NSUInteger len = [chars length];
            for (NSUInteger i = 0; i < len && in->char_count < 4; i++) {
                unichar u = [chars characterAtIndex:i];
                macos_push_char(in, (uint32_t)u);
            }
        }
    }

    /* Consume keyDown so AppKit does not play NSBeep for unhandled keys. */
    return 1;
}

static void macos_handle_key_up(NSEvent* ev, VitroInput* in) {
    if (!in) return;
    NSEventModifierFlags mods = [ev modifierFlags];
    int shift_dn = (mods & NSEventModifierFlagShift) != 0 ? 1 : 0;
    int primary_dn = ((mods & (NSEventModifierFlagCommand | NSEventModifierFlagControl)) != 0) ? 1 : 0;
    unsigned short kc = [ev keyCode];

    if (kc == VITRO_KVK_Space || kc == VITRO_KVK_Return || kc == VITRO_KVK_ANSI_KeypadEnter) {
        in->key_activate_held = 0;
    }
    in->key_shift = shift_dn;
    in->key_ctrl = primary_dn;
}

static void macos_process_event(VitroPlatformState* plat, NSEvent* ev, VitroInput* in) {
    NSEventType type = [ev type];
    switch (type) {
        case NSEventTypeMouseMoved:
        case NSEventTypeLeftMouseDragged:
        case NSEventTypeRightMouseDragged:
        case NSEventTypeOtherMouseDragged:
            if (in) {
                macos_event_to_logical_xy(plat, ev, &in->mouse_x, &in->mouse_y);
            }
            [NSApp sendEvent:ev];
            break;

        case NSEventTypeLeftMouseDown:
            if (in) {
                macos_event_to_logical_xy(plat, ev, &in->mouse_x, &in->mouse_y);
                in->mouse_down = 1;
                in->mouse_just_pressed = 1;
            }
            [NSApp sendEvent:ev];
            break;

        case NSEventTypeLeftMouseUp:
            if (in) {
                macos_event_to_logical_xy(plat, ev, &in->mouse_x, &in->mouse_y);
                in->mouse_down = 0;
                in->mouse_just_released = 1;
            }
            [NSApp sendEvent:ev];
            break;

        case NSEventTypeKeyDown:
            if (!macos_handle_key_down(plat, ev, in)) {
                [NSApp sendEvent:ev];
            }
            break;

        case NSEventTypeKeyUp:
            macos_handle_key_up(ev, in);
            break;

        case NSEventTypeFlagsChanged:
            if (in) {
                NSEventModifierFlags mods = [ev modifierFlags];
                in->key_shift = (mods & NSEventModifierFlagShift) != 0 ? 1 : 0;
                in->key_ctrl = ((mods & (NSEventModifierFlagCommand | NSEventModifierFlagControl)) != 0) ? 1 : 0;
            }
            [NSApp sendEvent:ev];
            break;

        default:
            [NSApp sendEvent:ev];
            break;
    }
}

/* ============================================================================
 * Clock & Backend Policy
 * ============================================================================ */

double vitro_plat_now_sec(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + (double)ts.tv_nsec * 1e-9;
}

int32_t vitro_plat_default_backend(void) {
    return VITRO_BACKEND_METAL;
}

int32_t vitro_plat_fallback_backend(void) {
    return 0;
}

int vitro_plat_supports_backend(int32_t backend_mode) {
    return (backend_mode == VITRO_BACKEND_METAL) ? 1 : 0;
}

/* ============================================================================
 * Window Lifecycle, WebGPU Metal Surface & Retina HiDPI
 * ============================================================================ */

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

    @autoreleasepool {
        [NSApplication sharedApplication];
        [NSApp setActivationPolicy:NSApplicationActivationPolicyRegular];

        VitroPlatformState* p = (VitroPlatformState*)calloc(1, sizeof(VitroPlatformState));
        if (!p) return VITRO_PLAT_ERR;

        p->logical_w = width > 64 ? width : 1280;
        p->logical_h = height > 64 ? height : 720;
        p->phys_w = p->logical_w;
        p->phys_h = p->logical_h;
        p->dpi_scale = 1.0f;
        p->close_requested = 0;
        p->pending_input = pending_input;
        p->force_redraw = force_redraw;

        NSRect frame = NSMakeRect(0.0, 0.0, (CGFloat)p->logical_w, (CGFloat)p->logical_h);
        NSWindowStyleMask style =
            NSWindowStyleMaskTitled |
            NSWindowStyleMaskClosable |
            NSWindowStyleMaskMiniaturizable |
            NSWindowStyleMaskResizable;

        NSWindow* window = [[NSWindow alloc]
            initWithContentRect:frame
                      styleMask:style
                        backing:NSBackingStoreBuffered
                          defer:NO];
        if (!window) {
            free(p);
            return VITRO_PLAT_ERR;
        }

        NSString* ns_title = [NSString stringWithUTF8String:(title ? title : "Tesla / Vitro - Liquid Glass Sandbox Studio")];
        if (ns_title) {
            [window setTitle:ns_title];
        }
        [window setAcceptsMouseMovedEvents:YES];
        [window setReleasedWhenClosed:NO];
        [window center];

        VitroMetalView* view = [[VitroMetalView alloc] initWithFrame:frame];
        if (!view) {
            [window close];
            free(p);
            return VITRO_PLAT_ERR;
        }
        [window setContentView:view];
        [window makeFirstResponder:view];

        CAMetalLayer* layer = (CAMetalLayer*)[view layer];
        if (!layer || ![layer isKindOfClass:[CAMetalLayer class]]) {
            layer = [CAMetalLayer layer];
            layer.pixelFormat = MTLPixelFormatBGRA8Unorm;
            layer.framebufferOnly = YES;
            [view setLayer:layer];
        }

        VitroWindowDelegate* delegate = [[VitroWindowDelegate alloc] init];
        delegate->_plat = p;
        [window setDelegate:delegate];

        p->window_ref   = (void*)CFBridgingRetain(window);
        p->view_ref     = (void*)CFBridgingRetain(view);
        p->layer_ref    = (void*)CFBridgingRetain(layer);
        p->delegate_ref = (void*)CFBridgingRetain(delegate);

        [window makeKeyAndOrderFront:nil];
        [NSApp finishLaunching];
        [NSApp activateIgnoringOtherApps:YES];

        macos_sync_layer_metrics(p, 0);
        if (pending_input) {
            pending_input->window_width = p->logical_w;
            pending_input->window_height = p->logical_h;
        }

        *out_plat = p;
        return VITRO_PLAT_OK;
    }
}

void vitro_plat_shutdown_window(VitroPlatformState* plat) {
    if (!plat) return;
    @autoreleasepool {
        if (plat->delegate_ref) {
            VitroWindowDelegate* delegate = (__bridge VitroWindowDelegate*)plat->delegate_ref;
            delegate->_plat = NULL;
        }
        if (plat->window_ref) {
            NSWindow* window = (__bridge NSWindow*)plat->window_ref;
            [window setDelegate:nil];
            [window orderOut:nil];
            [window close];
        }
        if (plat->layer_ref) {
            CFBridgingRelease(plat->layer_ref);
            plat->layer_ref = NULL;
        }
        if (plat->view_ref) {
            CFBridgingRelease(plat->view_ref);
            plat->view_ref = NULL;
        }
        if (plat->delegate_ref) {
            CFBridgingRelease(plat->delegate_ref);
            plat->delegate_ref = NULL;
        }
        if (plat->window_ref) {
            CFBridgingRelease(plat->window_ref);
            plat->window_ref = NULL;
        }
        free(plat);
    }
}

WGPUSurface vitro_plat_create_surface(VitroPlatformState* plat, WGPUInstance instance) {
    if (!plat || !plat->layer_ref || !instance) return NULL;
    WGPUSurfaceSourceMetalLayer src = WGPU_SURFACE_SOURCE_METAL_LAYER_INIT;
    src.layer = plat->layer_ref;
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

/* ============================================================================
 * Event Polling, Event-Driven Idle Wait & Urgent Quit Check
 * ============================================================================ */

void vitro_plat_poll_events(
    VitroPlatformState* plat,
    VitroInput* pending_input,
    int32_t* force_redraw
) {
    if (!plat) return;
    plat->pending_input = pending_input;
    plat->force_redraw = force_redraw;

    @autoreleasepool {
        NSEvent* ev = nil;
        while ((ev = [NSApp nextEventMatchingMask:NSEventMaskAny
                                        untilDate:[NSDate distantPast]
                                           inMode:NSDefaultRunLoopMode
                                          dequeue:YES]) != nil) {
            macos_process_event(plat, ev, pending_input);
        }
        [NSApp updateWindows];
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
    if (!plat || plat->close_requested) return;
    plat->pending_input = pending_input;

    @autoreleasepool {
        if (is_solid_frame) {
            /* True event-driven sleep in Solid mode (0% idle GPU) with
             * pointer-outside-UI filtering matching Win32/Linux hosts. */
            for (;;) {
                NSEvent* ev = [NSApp nextEventMatchingMask:NSEventMaskAny
                                                 untilDate:[NSDate distantFuture]
                                                    inMode:NSDefaultRunLoopMode
                                                   dequeue:YES];
                if (!ev || plat->close_requested) {
                    break;
                }
                if ([ev type] == NSEventTypeMouseMoved &&
                    pending_input &&
                    !pending_input->mouse_down &&
                    has_ui_rects &&
                    point_in_ui_fn) {
                    float nx = 0.0f, ny = 0.0f;
                    macos_event_to_logical_xy(plat, ev, &nx, &ny);
                    if (!point_in_ui_fn(pending_input->mouse_x, pending_input->mouse_y, 8.0f) &&
                        !point_in_ui_fn(nx, ny, 8.0f)) {
                        pending_input->mouse_x = nx;
                        pending_input->mouse_y = ny;
                        continue;
                    }
                }
                [NSApp postEvent:ev atStart:YES];
                break;
            }
        } else {
            double wait_sec = (timeout_ms > 0) ? ((double)timeout_ms / 1000.0) : 0.05;
            NSDate* until = [NSDate dateWithTimeIntervalSinceNow:wait_sec];
            NSEvent* ev = [NSApp nextEventMatchingMask:NSEventMaskAny
                                             untilDate:until
                                                inMode:NSDefaultRunLoopMode
                                               dequeue:YES];
            if (ev) {
                [NSApp postEvent:ev atStart:YES];
            }
        }
    }
}

int vitro_plat_check_urgent_quit(VitroPlatformState* plat) {
    if (!plat) return 0;
    if (plat->close_requested) return 1;
    if (plat->pending_input && plat->pending_input->should_close) return 1;
    return 0;
}

/* ============================================================================
 * Clipboard (NSPasteboard)
 * ============================================================================ */

void vitro_plat_clipboard_set(VitroPlatformState* plat, const char* utf8) {
    (void)plat;
    if (!utf8) utf8 = "";
    @autoreleasepool {
        NSPasteboard* pb = [NSPasteboard generalPasteboard];
        if (!pb) return;
        [pb clearContents];
        NSString* s = [NSString stringWithUTF8String:utf8];
        if (s) {
            [pb setString:s forType:NSPasteboardTypeString];
        }
    }
}

int vitro_plat_clipboard_get(VitroPlatformState* plat, char* buf, size_t cap) {
    (void)plat;
    if (!buf || cap == 0) return 0;
    @autoreleasepool {
        NSPasteboard* pb = [NSPasteboard generalPasteboard];
        if (!pb) return 0;
        NSString* s = [pb stringForType:NSPasteboardTypeString];
        if (!s) return 0;
        const char* src = [s UTF8String];
        if (!src) return 0;
        size_t out_i = 0;
        for (size_t i = 0; src[i] != '\0' && out_i + 1 < cap; i++) {
            unsigned char ch = (unsigned char)src[i];
            if (ch >= 32u && ch <= 126u) {
                buf[out_i++] = (char)ch;
            }
        }
        buf[out_i] = '\0';
        return 1;
    }
}

/* ============================================================================
 * OS Filesystem & Network Utilities
 * ============================================================================ */

void vitro_plat_get_exe_dir(char* buf, size_t cap) {
    if (!buf || cap < 2) return;
    buf[0] = '.';
    buf[1] = '\0';

    char raw[PATH_MAX];
    uint32_t sz = (uint32_t)sizeof(raw);
    if (_NSGetExecutablePath(raw, &sz) == 0) {
        char resolved[PATH_MAX];
        const char* path = realpath(raw, resolved);
        if (!path) {
            raw[sizeof(raw) - 1] = '\0';
            path = raw;
        }
        char copy[PATH_MAX];
        snprintf(copy, sizeof(copy), "%s", path);
        char* slash = strrchr(copy, '/');
        if (slash) {
            if (slash == copy) {
                slash[1] = '\0';
            } else {
                *slash = '\0';
            }
            snprintf(buf, cap, "%s", copy);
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

static void macos_scan_dir_rec(
    const char* base_dir,
    int depth,
    int max_depth,
    VitroScanEntryFn on_file,
    void* user_data
) {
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
            macos_scan_dir_rec(full, depth + 1, max_depth, on_file, user_data);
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
    macos_scan_dir_rec(base_dir, 0, max_depth, on_file, user_data);
}

int vitro_plat_download_file(const char* url, const char* tmp_path) {
    if (!url || !tmp_path) return -1;
    char cmd[2048];
    snprintf(cmd, sizeof(cmd),
        "curl -fsSL --max-time 18 -A 'Mozilla/5.0 (compatible; Vitro-Wallpaper-Cache/0.9)' -o '%s' '%s' >/dev/null 2>&1",
        tmp_path, url);
    return system(cmd);
}
