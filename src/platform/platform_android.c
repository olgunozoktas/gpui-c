#include "gpui/platform.h"

#include <string.h>

#if defined(__ANDROID__)
#  include <android/native_window.h>


typedef struct android_window_impl {
    ANativeWindow *native_win;
    uint32_t width;
    uint32_t height;
    float scale;
    bool surface_valid;
    gpui_event_t pending_evs[128];
    uint32_t pending_head;
    uint32_t pending_tail;
    uint32_t pending_count;
    gpui_allocator_t backing;
} android_window_impl_t;

/* The caller keeps its reference. The platform retains one until detach or destroy. */
GPUI_API bool gpui_platform_android_attach(gpui_platform_window_t *win, ANativeWindow *surface,
                                           uint32_t width, uint32_t height, float density) {
    android_window_impl_t *w = (android_window_impl_t *)win;
    if (w == nullptr) return false;
    if (surface != nullptr) {
        /* Keep the SurfaceView's default size so rotation can resize the buffer. */
        if (ANativeWindow_setBuffersGeometry(surface, 0, 0, WINDOW_FORMAT_RGBA_8888) != 0) return false;
        ANativeWindow_acquire(surface);
        w->width = width;
        w->height = height;
        w->scale = density;
    }
    if (w->native_win != nullptr) ANativeWindow_release(w->native_win);
    w->native_win = surface;
    w->surface_valid = surface != nullptr;
    return true;
}

bool gpui_platform_android_available(void) {
    return true;
}

static gpui_status_t android_create(
    const gpui_window_desc_t *desc,
    gpui_allocator_t backing,
    gpui_platform_window_t **out_win) {
    if (desc == nullptr || out_win == nullptr || backing.alloc == nullptr || backing.free == nullptr) {
        return GPUI_ERR_INVALID_ARG;
    }
    android_window_impl_t *w = (android_window_impl_t *)backing.alloc(
        backing.ctx, sizeof(android_window_impl_t), alignof(android_window_impl_t));
    if (w == nullptr) { return GPUI_ERR_OUT_OF_MEMORY; }
    memset(w, 0, sizeof(*w));
    w->width = desc->width > 0U ? desc->width : 1080U;
    w->height = desc->height > 0U ? desc->height : 1920U;
    w->scale = desc->scale_factor > 0.0f ? desc->scale_factor : 2.0f;
    w->backing = backing;
    *out_win = (gpui_platform_window_t *)w;
    return GPUI_OK;
}

static void android_destroy(gpui_platform_window_t *win) {
    if (win == nullptr) { return; }
    android_window_impl_t *w = (android_window_impl_t *)win;
    if (w->native_win != nullptr) {
        ANativeWindow_release(w->native_win);
        w->native_win = nullptr;
    }
    gpui_allocator_t b = w->backing;
    b.free(b.ctx, w, sizeof(android_window_impl_t));
}

static gpui_status_t android_poll(gpui_platform_window_t *win, gpui_event_queue_t *out_queue, uint32_t wait_timeout_ms) {
    (void)wait_timeout_ms;
    if (win == nullptr || out_queue == nullptr) { return GPUI_ERR_INVALID_ARG; }
    android_window_impl_t *w = (android_window_impl_t *)win;
    while (w->pending_count > 0U) {
        gpui_event_t ev = w->pending_evs[w->pending_head & 127U];
        w->pending_head += 1U;
        w->pending_count -= 1U;
        (void)gpui_event_push(out_queue, &ev);
    }
    return GPUI_OK;
}

static gpui_status_t android_present(gpui_platform_window_t *win, const uint32_t *pixels, uint32_t width, uint32_t height) {
    if (win == nullptr || pixels == nullptr || width == 0U || height == 0U) {
        return GPUI_ERR_INVALID_ARG;
    }
    android_window_impl_t *w = (android_window_impl_t *)win;
    if (w->native_win == nullptr || !w->surface_valid) {
        return GPUI_OK; /* Surface suspended/lost — preserve persistent C state cleanly */
    }
    ANativeWindow_Buffer buf;
    if (ANativeWindow_lock(w->native_win, &buf, nullptr) != 0) {
        return GPUI_ERR_IO;
    }
    uint32_t copy_w = width < (uint32_t)buf.width ? width : (uint32_t)buf.width;
    uint32_t copy_h = height < (uint32_t)buf.height ? height : (uint32_t)buf.height;
    uint32_t *dst = (uint32_t *)buf.bits;
    for (uint32_t y = 0U; y < copy_h; ++y) {
        memcpy(dst + (size_t)y * (size_t)buf.stride,
               pixels + (size_t)y * (size_t)width,
               (size_t)copy_w * sizeof(uint32_t));
    }
    (void)ANativeWindow_unlockAndPost(w->native_win);
    return GPUI_OK;
}

static void android_get_size(const gpui_platform_window_t *win, uint32_t *out_w, uint32_t *out_h, float *out_scale) {
    if (win == nullptr) { return; }
    const android_window_impl_t *w = (const android_window_impl_t *)win;
    if (out_w != nullptr) { *out_w = w->width; }
    if (out_h != nullptr) { *out_h = w->height; }
    if (out_scale != nullptr) { *out_scale = w->scale; }
}

static const gpui_platform_vtable_t kAndroidVtable = {
    .kind = GPUI_PLATFORM_ANDROID,
    .name = "Android NDK Native Platform (ANativeWindow RGBA_8888)",
    .create_window = android_create,
    .destroy_window = android_destroy,
    .poll_events = android_poll,
    .present_rgba8 = android_present,
    .get_size = android_get_size,
};

const gpui_platform_vtable_t *gpui_platform_android(void) {
    return &kAndroidVtable;
}
#else
bool gpui_platform_android_available(void) {
    return false;
}
const gpui_platform_vtable_t *gpui_platform_android(void) {
    return gpui_platform_headless();
}
#endif
