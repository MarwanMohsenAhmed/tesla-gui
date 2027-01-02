#ifndef VITRO_PACER_H
#define VITRO_PACER_H

/*
 * Vitro Frame Pacer (Neon brief 100, Web/WASM Phase 4 guard)
 *
 * Enforces exact wall-clock FPS caps (24 / 30 / 60 / unlimited) without being
 * defeated by high-frequency OS input messages (e.g., 125-1000 Hz WM_MOUSEMOVE)
 * and selects the matching WebGPU swapchain PresentMode so `unlimited` is not
 * silently throttled by VSync (Fifo) and capped modes avoid VSync quantization.
 *
 * On Web/WASM (`__EMSCRIPTEN__` or `__wasm__`), blocking sleep/spin-wait loops
 * are illegal on the browser main thread. `vitro_pacer_pace()` becomes a
 * non-blocking no-op and `packages/vitro_host/web/vitro_web_host.js` enforces
 * 24/30/60 FPS caps via a timestamp accumulator inside `requestAnimationFrame`.
 */

#include <stdint.h>

#if defined(__EMSCRIPTEN__)
#include <emscripten/emscripten.h>
#elif defined(__wasm__)
__attribute__((import_module("vitro_web"), import_name("now_sec")))
extern double vitro_web_now_sec(void);
#elif defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#ifndef CREATE_WAITABLE_TIMER_HIGH_RESOLUTION
#define CREATE_WAITABLE_TIMER_HIGH_RESOLUTION 0x00000002
#endif
#else
#include <time.h>
#include <sched.h>
#endif

typedef struct VitroFramePacer {
    double next_deadline_sec;
    int32_t initialized;
#ifdef _WIN32
    HANDLE hi_res_timer;
#endif
} VitroFramePacer;

/* Portable monotonic clock in seconds */
static inline double vitro_pacer_now_sec(void) {
#if defined(__EMSCRIPTEN__)
    return emscripten_get_now() * 1e-3;
#elif defined(__wasm__)
    return vitro_web_now_sec();
#elif defined(_WIN32)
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

static inline void vitro_pacer_init(VitroFramePacer* p) {
    if (!p) return;
    p->next_deadline_sec = 0.0;
    p->initialized = 0;
#ifdef _WIN32
    p->hi_res_timer = CreateWaitableTimerExW(
        NULL, NULL, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS
    );
#endif
}

static inline void vitro_pacer_shutdown(VitroFramePacer* p) {
    if (!p) return;
#ifdef _WIN32
    if (p->hi_res_timer) {
        CloseHandle(p->hi_res_timer);
        p->hi_res_timer = NULL;
    }
#endif
    p->initialized = 0;
    p->next_deadline_sec = 0.0;
}

static inline void vitro_pacer_reset(VitroFramePacer* p) {
    if (!p) return;
    p->initialized = 0;
    p->next_deadline_sec = 0.0;
}

/*
 * PresentMode selection result:
 *   0 = Fifo (VSync)
 *   1 = Mailbox (tear-free, non-blocking)
 *   2 = Immediate (uncapped, no VSync wait)
 */
#define VITRO_PRESENT_FIFO      0
#define VITRO_PRESENT_MAILBOX   1
#define VITRO_PRESENT_IMMEDIATE 2

static inline int32_t vitro_pacer_select_present_mode(
    int32_t eff_fps,
    int has_immediate,
    int has_mailbox
) {
    if (eff_fps <= 0) {
        /* Unlimited: bypass VSync so fps=unlimited actually runs uncapped */
        if (has_immediate) return VITRO_PRESENT_IMMEDIATE;
        if (has_mailbox) return VITRO_PRESENT_MAILBOX;
        return VITRO_PRESENT_FIFO;
    }
    /* Capped (24 / 30 / 60): prefer Mailbox so software pacer controls exact
     * cadence without VSync quantization; fall back to Immediate or Fifo. */
    if (has_mailbox) return VITRO_PRESENT_MAILBOX;
    if (has_immediate) return VITRO_PRESENT_IMMEDIATE;
    return VITRO_PRESENT_FIFO;
}

/*
 * Pace the current frame to enforce `eff_fps` (0 = unlimited).
 * `work_end_sec` is the monotonic timestamp right after frame submission/present.
 * `should_abort` (optional) returns non-zero ONLY for urgent close/quit (never
 * for WM_MOUSEMOVE or routine input, which previously broke FPS capping).
 * Returns actual waited duration in milliseconds.
 */
static inline double vitro_pacer_pace(
    VitroFramePacer* p,
    int32_t eff_fps,
    double work_end_sec,
    int (*should_abort)(void)
) {
#if defined(__EMSCRIPTEN__) || defined(__wasm__)
    /* Browser main thread must never block; rAF accumulator in vitro_web_host.js
     * enforces 24/30/60 caps non-blockingly. */
    (void)p;
    (void)eff_fps;
    (void)work_end_sec;
    (void)should_abort;
    return 0.0;
#else
    if (!p || eff_fps <= 0) {
        if (p) vitro_pacer_reset(p);
        return 0.0;
    }

    const double target_sec = 1.0 / (double)eff_fps;

    /* First frame after startup or idle wake: anchor cadence without stalling */
    if (!p->initialized) {
        p->next_deadline_sec = work_end_sec + target_sec;
        p->initialized = 1;
        return 0.0;
    }

    const double deadline = p->next_deadline_sec;
    double rem = deadline - work_end_sec;

    if (rem > 0.0001) {
#ifdef _WIN32
        const double spin_margin = 0.0012; /* 1.2 ms precision spin tail */
        if (rem > spin_margin) {
            double sleep_sec = rem - spin_margin;
            if (p->hi_res_timer) {
                LARGE_INTEGER due;
                /* Negative value = relative time in 100-nanosecond intervals */
                due.QuadPart = -(LONGLONG)(sleep_sec * 1e7);
                if (due.QuadPart < 0 && SetWaitableTimer(p->hi_res_timer, &due, 0, NULL, NULL, FALSE)) {
                    WaitForSingleObject(p->hi_res_timer, INFINITE);
                }
            } else {
                DWORD sleep_ms = (DWORD)(sleep_sec * 1000.0);
                if (sleep_ms > 0) {
                    Sleep(sleep_ms);
                }
            }
        }
        while (vitro_pacer_now_sec() < deadline) {
            if (should_abort && should_abort()) break;
            SwitchToThread();
        }
#else
        const double spin_margin = 0.0003; /* 0.3 ms precision spin tail */
        if (rem > spin_margin) {
            double sleep_sec = rem - spin_margin;
            struct timespec req;
            req.tv_sec = (time_t)sleep_sec;
            req.tv_nsec = (long)((sleep_sec - (double)req.tv_sec) * 1e9);
            if (req.tv_nsec < 0) req.tv_nsec = 0;
            if (req.tv_nsec >= 1000000000L) {
                req.tv_sec += 1;
                req.tv_nsec -= 1000000000L;
            }
            nanosleep(&req, NULL);
        }
        while (vitro_pacer_now_sec() < deadline) {
            if (should_abort && should_abort()) break;
            sched_yield();
        }
#endif
    }

    double after = vitro_pacer_now_sec();
    /* Drift-free cadence advance: stay locked to exact 1/eff_fps grid unless we
     * fell more than one full frame behind (e.g. debugger pause or resize). */
    if (after > deadline + target_sec) {
        p->next_deadline_sec = after + target_sec;
    } else {
        p->next_deadline_sec = deadline + target_sec;
    }
    return (after > work_end_sec) ? ((after - work_end_sec) * 1000.0) : 0.0;
#endif
}

#endif /* VITRO_PACER_H */
