#include "gpui/platform.h"

#include <string.h>

struct gpui_platform_window {
    uint32_t width;
    uint32_t height;
    float scale;
    uint64_t presented_frames;
    gpui_allocator_t backing;
};

static gpui_status_t headless_create(
    const gpui_window_desc_t *desc,
    gpui_allocator_t backing,
    gpui_platform_window_t **out_win) {
    if (desc == nullptr || out_win == nullptr || backing.alloc == nullptr) {
        return GPUI_ERR_INVALID_ARG;
    }
    gpui_platform_window_t *w = (gpui_platform_window_t *)backing.alloc(
        backing.ctx, sizeof(gpui_platform_window_t), alignof(gpui_platform_window_t));
    if (w == nullptr) {
        return GPUI_ERR_OUT_OF_MEMORY;
    }
    memset(w, 0, sizeof(*w));
    w->width = desc->width > 0U ? desc->width : 800U;
    w->height = desc->height > 0U ? desc->height : 600U;
    w->scale = desc->scale_factor > 0.0f ? desc->scale_factor : 1.0f;
    w->backing = backing;
    *out_win = w;
    return GPUI_OK;
}

static void headless_destroy(gpui_platform_window_t *win) {
    if (win == nullptr) {
        return;
    }
    gpui_allocator_t b = win->backing;
    b.free(b.ctx, win, sizeof(gpui_platform_window_t));
}

static gpui_status_t headless_poll(gpui_platform_window_t *win, gpui_event_queue_t *out_queue, uint32_t wait_timeout_ms) {
    (void)win;
    (void)out_queue;
    (void)wait_timeout_ms;
    return GPUI_OK;
}

static gpui_status_t headless_present(gpui_platform_window_t *win, const uint32_t *pixels, uint32_t w, uint32_t h) {
    if (win == nullptr || pixels == nullptr) {
        return GPUI_ERR_INVALID_ARG;
    }
    win->width = w;
    win->height = h;
    win->presented_frames += 1U;
    return GPUI_OK;
}

static void headless_get_size(const gpui_platform_window_t *win, uint32_t *out_w, uint32_t *out_h, float *out_scale) {
    if (win == nullptr) {
        return;
    }
    if (out_w != nullptr) { *out_w = win->width; }
    if (out_h != nullptr) { *out_h = win->height; }
    if (out_scale != nullptr) { *out_scale = win->scale; }
}

static const gpui_platform_vtable_t kHeadlessVtable = {
    .kind = GPUI_PLATFORM_HEADLESS,
    .name = "Headless Deterministic Test Platform",
    .create_window = headless_create,
    .destroy_window = headless_destroy,
    .poll_events = headless_poll,
    .present_rgba8 = headless_present,
    .get_size = headless_get_size,
};

const gpui_platform_vtable_t *gpui_platform_headless(void) {
    return &kHeadlessVtable;
}
