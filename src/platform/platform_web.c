#include "gpui/platform.h"

#include <string.h>

extern uint32_t gpui_verified_ring_next(uint32_t idx, uint32_t cap);

#define GPUI_WEB_PENDING_CAP 256U

struct gpui_platform_window {
    gpui_allocator_t backing;
    uint32_t width;
    uint32_t height;
    float scale_factor;
    const uint32_t *last_fb;
    uint32_t last_fb_w;
    uint32_t last_fb_h;
    uint64_t present_count;
    gpui_event_t pending[GPUI_WEB_PENDING_CAP];
    uint32_t head;
    uint32_t tail;
    uint32_t count;
};

static gpui_status_t web_create_window(
    const gpui_window_desc_t *desc,
    gpui_allocator_t backing,
    gpui_platform_window_t **out_win) {
    if (desc == nullptr || out_win == nullptr || backing.alloc == nullptr || backing.free == nullptr) {
        return GPUI_ERR_INVALID_ARG;
    }
    gpui_platform_window_t *w = (gpui_platform_window_t *)backing.alloc(
        backing.ctx, sizeof(gpui_platform_window_t), alignof(gpui_platform_window_t));
    if (w == nullptr) {
        return GPUI_ERR_OUT_OF_MEMORY;
    }
    memset(w, 0, sizeof(*w));
    w->backing = backing;
    w->width = desc->width > 0U ? desc->width : 800U;
    w->height = desc->height > 0U ? desc->height : 600U;
    w->scale_factor = desc->scale_factor > 0.0f ? desc->scale_factor : 1.0f;
    *out_win = w;
    return GPUI_OK;
}

static void web_destroy_window(gpui_platform_window_t *win) {
    if (win == nullptr) {
        return;
    }
    gpui_allocator_t a = win->backing;
    a.free(a.ctx, win, sizeof(gpui_platform_window_t));
}

/* Nonblocking drain of browser-queued input events (zero main-thread blocking) */
static gpui_status_t web_poll_events(
    gpui_platform_window_t *win,
    gpui_event_queue_t *out_queue,
    uint32_t wait_timeout_ms) {
    (void)wait_timeout_ms;
    if (win == nullptr || out_queue == nullptr) {
        return GPUI_ERR_INVALID_ARG;
    }
    while (win->count > 0U) {
        const gpui_event_t *ev = &win->pending[win->head];
        gpui_status_t st = gpui_event_push(out_queue, ev);
        if (st != GPUI_OK) {
            return st;
        }
        win->head = gpui_verified_ring_next(win->head, GPUI_WEB_PENDING_CAP);
        win->count -= 1U;
    }
    return GPUI_OK;
}

/* Zero-copy borrowed framebuffer metadata recording for Canvas 2D host presentation */
static gpui_status_t web_present_rgba8(
    gpui_platform_window_t *win,
    const uint32_t *pixels,
    uint32_t w,
    uint32_t h) {
    if (win == nullptr) {
        return GPUI_ERR_INVALID_ARG;
    }
    win->last_fb = pixels;
    win->last_fb_w = w;
    win->last_fb_h = h;
    win->width = w > 0U ? w : win->width;
    win->height = h > 0U ? h : win->height;
    win->present_count += 1U;
    return GPUI_OK;
}

static void web_get_size(
    const gpui_platform_window_t *win,
    uint32_t *out_w,
    uint32_t *out_h,
    float *out_scale) {
    if (win == nullptr) {
        return;
    }
    if (out_w != nullptr) { *out_w = win->width; }
    if (out_h != nullptr) { *out_h = win->height; }
    if (out_scale != nullptr) { *out_scale = win->scale_factor; }
}

gpui_status_t gpui_platform_web_push_event(gpui_platform_window_t *win, const gpui_event_t *ev) {
    if (win == nullptr || ev == nullptr) {
        return GPUI_ERR_INVALID_ARG;
    }
    /* Safely coalesce consecutive pointer move events while preserving all button/key transitions */
    if (ev->kind == GPUI_EVENT_POINTER_MOVE && win->count > 0U) {
        uint32_t last_idx = (win->tail + GPUI_WEB_PENDING_CAP - 1U) % GPUI_WEB_PENDING_CAP;
        if (win->pending[last_idx].kind == GPUI_EVENT_POINTER_MOVE) {
            win->pending[last_idx] = *ev;
            return GPUI_OK;
        }
    }
    if (win->count >= GPUI_WEB_PENDING_CAP) {
        return GPUI_ERR_CAPACITY_EXCEEDED;
    }
    win->pending[win->tail] = *ev;
    win->tail = gpui_verified_ring_next(win->tail, GPUI_WEB_PENDING_CAP);
    win->count += 1U;
    return GPUI_OK;
}

const uint32_t *gpui_platform_web_last_fb(
    const gpui_platform_window_t *win,
    uint32_t *out_w,
    uint32_t *out_h,
    uint64_t *out_present_count) {
    if (win == nullptr) {
        return nullptr;
    }
    if (out_w != nullptr) { *out_w = win->last_fb_w; }
    if (out_h != nullptr) { *out_h = win->last_fb_h; }
    if (out_present_count != nullptr) { *out_present_count = win->present_count; }
    return win->last_fb;
}

static const gpui_platform_vtable_t k_web_vtable = {
    .kind = GPUI_PLATFORM_WEB,
    .name = "web-canvas2d",
    .create_window = web_create_window,
    .destroy_window = web_destroy_window,
    .poll_events = web_poll_events,
    .present_rgba8 = web_present_rgba8,
    .get_size = web_get_size,
};

const gpui_platform_vtable_t *gpui_platform_web(void) {
    return &k_web_vtable;
}
