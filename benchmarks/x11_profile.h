/* Linux static benchmark only. Observe actual client calls without changing
 * the library ABI or adding instrumentation to production builds. */
#include <time.h>

static uint64_t upload_ns, upload_bytes;

#define IMAGE_ARGS Display *d, Drawable dst, GC gc, XImage *image, int sx, int sy, int dx, int dy, unsigned w, unsigned h
int __real_XPutImage(IMAGE_ARGS);
int __wrap_XPutImage(IMAGE_ARGS);
int __wrap_XPutImage(IMAGE_ARGS) {
    const uint64_t start = gpui_time_now_ns();
    int result = __real_XPutImage(d, dst, gc, image, sx, sy, dx, dy, w, h);
    upload_ns += gpui_time_now_ns() - start;
    upload_bytes += (uint64_t)w * h * (unsigned)image->bits_per_pixel / 8U;
    return result;
}
#undef IMAGE_ARGS

int __real_XFlush(Display *d);
int __wrap_XFlush(Display *d);
int __wrap_XFlush(Display *d) {
    const uint64_t start = gpui_time_now_ns();
    int result = __real_XFlush(d);
    upload_ns += gpui_time_now_ns() - start;
    return result;
}

static uint64_t thread_ns(void) {
    struct timespec t;
    if (clock_gettime(CLOCK_THREAD_CPUTIME_ID, &t)) abort();
    return (uint64_t)t.tv_sec * UINT64_C(1000000000) + (uint64_t)t.tv_nsec;
}

/* Direct platform control: alternate solid colors, wait for the server, then
 * present the same image again. Keep these timings out of the widget loop. */
static void profile_dense(gpui_window_t *win, Display *d, Window id) {
    static uint32_t pixels[180 * 240];
    const gpui_platform_vtable_t *api = gpui_platform_x11();
    gpui_platform_window_t *window = gpui_window_platform_window(win);
    for (int i = -8; i < 100; ++i) {
        const uint32_t color = i % 2 ? UINT32_C(0xff883311) : UINT32_C(0xff223399);
        for (unsigned j = 0; j < 180 * 240; ++j) pixels[j] = color;
        upload_bytes = 0;
        const uint64_t start = gpui_time_now_ns();
        TEST_ASSERT(api->present_rgba8(window, pixels, 180, 240) == GPUI_OK);
        const uint64_t dense_ns = gpui_time_now_ns() - start;
        TEST_ASSERT(upload_bytes == 180 * 240 * 4 && observed(d, id, color));
        upload_bytes = 0;
        const uint64_t repeat = gpui_time_now_ns();
        TEST_ASSERT(api->present_rgba8(window, pixels, 180, 240) == GPUI_OK);
        const uint64_t repeat_ns = gpui_time_now_ns() - repeat;
        if (i >= 0) printf("x11_control %" PRIu64 " %" PRIu64 " %" PRIu64 "\n",
                           dense_ns, repeat_ns, upload_bytes);
        TEST_ASSERT(observed(d, id, color));
    }
}
