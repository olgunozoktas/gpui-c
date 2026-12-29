/* Linux static benchmark only. Observe actual client calls without changing
 * the library ABI or adding instrumentation to production builds. */
#include <time.h>

static uint64_t upload_ns, upload_bytes, first_put_ns;
static Display *sender;
static Drawable target;

#define IMAGE_ARGS Display *d, Drawable dst, GC gc, XImage *image, int sx, int sy, int dx, int dy, unsigned w, unsigned h
int __real_XPutImage(IMAGE_ARGS);
int __wrap_XPutImage(IMAGE_ARGS);
int __wrap_XPutImage(IMAGE_ARGS) {
    const uint64_t start = gpui_time_now_ns();
    if (!upload_bytes) first_put_ns = start;
    sender = d;
    target = dst;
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
