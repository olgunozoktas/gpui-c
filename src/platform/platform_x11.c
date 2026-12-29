#include "gpui/platform.h"

#include <stdlib.h>
#include <string.h>

#if GPUI_HAS_X11
#  include <X11/Xlib.h>
#  include <X11/Xutil.h>
#endif

#if GPUI_HAS_X11
typedef struct x11_window_impl {
    Display *display;
    XImage *image; /* Reuse the conversion buffer between equal-sized presents. */
    Window window;
    GC gc;
    uint32_t width;
    uint32_t height;
    float scale;
    gpui_allocator_t backing;
} x11_window_impl_t;

bool gpui_platform_x11_available(void) {
    const char *disp_env = getenv("DISPLAY");
    if (disp_env == nullptr || disp_env[0] == '\0') {
        return false;
    }
    Display *d = XOpenDisplay(nullptr);
    if (d == nullptr) {
        return false;
    }
    XCloseDisplay(d);
    return true;
}

static gpui_status_t x11_create(
    const gpui_window_desc_t *desc,
    gpui_allocator_t backing,
    gpui_platform_window_t **out_win) {
    if (desc == nullptr || out_win == nullptr || backing.alloc == nullptr || backing.free == nullptr) {
        return GPUI_ERR_INVALID_ARG;
    }
    Display *d = XOpenDisplay(nullptr);
    if (d == nullptr) {
        return GPUI_ERR_BACKEND_UNAVAILABLE;
    }
    x11_window_impl_t *w = (x11_window_impl_t *)backing.alloc(
        backing.ctx, sizeof(x11_window_impl_t), alignof(x11_window_impl_t));
    if (w == nullptr) {
        XCloseDisplay(d);
        return GPUI_ERR_OUT_OF_MEMORY;
    }
    memset(w, 0, sizeof(*w));
    w->display = d;
    w->width = desc->width > 0U ? desc->width : 800U;
    w->height = desc->height > 0U ? desc->height : 600U;
    w->scale = desc->scale_factor > 0.0f ? desc->scale_factor : 1.0f;
    w->backing = backing;

    int screen = DefaultScreen(d);
    w->window = XCreateSimpleWindow(
        d, RootWindow(d, screen),
        0, 0, w->width, w->height, 0,
        BlackPixel(d, screen), WhitePixel(d, screen));
    if (desc->title != nullptr) {
        XStoreName(d, w->window, desc->title);
    }
    XSelectInput(d, w->window, ExposureMask | KeyPressMask | ButtonPressMask | ButtonReleaseMask | PointerMotionMask | StructureNotifyMask);
    w->gc = DefaultGC(d, screen);
    XMapWindow(d, w->window);
    XFlush(d);
    *out_win = (gpui_platform_window_t *)w;
    return GPUI_OK;
}

static void x11_destroy(gpui_platform_window_t *win) {
    if (win == nullptr) {
        return;
    }
    x11_window_impl_t *w = (x11_window_impl_t *)win;
    if (w->image != nullptr) { XDestroyImage(w->image); }
    if (w->display != nullptr) {
        XDestroyWindow(w->display, w->window);
        XCloseDisplay(w->display);
    }
    gpui_allocator_t b = w->backing;
    b.free(b.ctx, w, sizeof(x11_window_impl_t));
}

static gpui_status_t x11_poll(gpui_platform_window_t *win, gpui_event_queue_t *out_queue, uint32_t wait_timeout_ms) {
    (void)wait_timeout_ms;
    if (win == nullptr || out_queue == nullptr) {
        return GPUI_ERR_INVALID_ARG;
    }
    x11_window_impl_t *w = (x11_window_impl_t *)win;
    while (XPending(w->display) > 0) {
        XEvent xev;
        XNextEvent(w->display, &xev);
        gpui_event_t ev = {0};
        if (xev.type == MotionNotify) {
            ev.kind = GPUI_EVENT_POINTER_MOVE;
            ev.x = (float)xev.xmotion.x;
            ev.y = (float)xev.xmotion.y;
            (void)gpui_event_push(out_queue, &ev);
        } else if (xev.type == ButtonPress) {
            ev.kind = GPUI_EVENT_POINTER_DOWN;
            ev.button = (uint8_t)xev.xbutton.button;
            ev.x = (float)xev.xbutton.x;
            ev.y = (float)xev.xbutton.y;
            (void)gpui_event_push(out_queue, &ev);
        } else if (xev.type == ButtonRelease) {
            ev.kind = GPUI_EVENT_POINTER_UP;
            ev.button = (uint8_t)xev.xbutton.button;
            ev.x = (float)xev.xbutton.x;
            ev.y = (float)xev.xbutton.y;
            (void)gpui_event_push(out_queue, &ev);
        } else if (xev.type == KeyPress) {
            ev.kind = GPUI_EVENT_KEY_DOWN;
            ev.key_code = (uint32_t)xev.xkey.keycode;
            (void)gpui_event_push(out_queue, &ev);
        } else if (xev.type == ConfigureNotify) {
            if (xev.xconfigure.width > 0 && xev.xconfigure.height > 0) {
                ev.kind = GPUI_EVENT_WINDOW_RESIZE;
                ev.width = (uint32_t)xev.xconfigure.width;
                ev.height = (uint32_t)xev.xconfigure.height;
                w->width = ev.width;
                w->height = ev.height;
                (void)gpui_event_push(out_queue, &ev);
            }
        }
    }
    return GPUI_OK;
}

static gpui_status_t x11_present(gpui_platform_window_t *win, const uint32_t *pixels, uint32_t width, uint32_t height) {
    if (win == nullptr || pixels == nullptr || width == 0U || height == 0U) {
        return GPUI_ERR_INVALID_ARG;
    }
    x11_window_impl_t *w = (x11_window_impl_t *)win;
    int screen = DefaultScreen(w->display);
    size_t n = 0U;
    size_t bytes = 0U;
    if (gpui_ckd_mul_size(&n, (size_t)width, (size_t)height) ||
        gpui_ckd_mul_size(&bytes, n, sizeof(uint32_t))) {
        return GPUI_ERR_OVERFLOW;
    }
    if (width > INT32_MAX / 4U || height > INT32_MAX) { return GPUI_ERR_OVERFLOW; }
    if (w->image == nullptr || (uint32_t)w->image->width != width ||
        (uint32_t)w->image->height != height) {
        XImage *img = XCreateImage(
            w->display, DefaultVisual(w->display, screen),
            (unsigned int)DefaultDepth(w->display, screen),
            ZPixmap, 0, nullptr, width, height, 32, 0);
        if (img == nullptr) { return GPUI_ERR_IO; }
        if (img->bits_per_pixel != 32 || img->bytes_per_line != (int)(width * 4U)) {
            XDestroyImage(img);
            return GPUI_ERR_BACKEND_UNAVAILABLE;
        }
        img->data = (char *)malloc(bytes);
        if (img->data == nullptr) {
            XDestroyImage(img);
            return GPUI_ERR_OUT_OF_MEMORY;
        }
        if (w->image != nullptr) { XDestroyImage(w->image); }
        w->image = img;
    }
    uint32_t *bgra = (uint32_t *)(void *)w->image->data;
    for (size_t i = 0U; i < n; ++i) {
        uint32_t p = pixels[i];
        bgra[i] = ((p & 0x000000FFU) << 16U) | (p & 0x0000FF00U) | ((p & 0x00FF0000U) >> 16U) | (p & 0xFF000000U);
    }
    XPutImage(w->display, w->window, w->gc, w->image, 0, 0, 0, 0, width, height);
    XFlush(w->display);
    return GPUI_OK;
}

static void x11_get_size(const gpui_platform_window_t *win, uint32_t *out_w, uint32_t *out_h, float *out_scale) {
    if (win == nullptr) {
        return;
    }
    const x11_window_impl_t *w = (const x11_window_impl_t *)win;
    if (out_w != nullptr) { *out_w = w->width; }
    if (out_h != nullptr) { *out_h = w->height; }
    if (out_scale != nullptr) { *out_scale = w->scale; }
}

static const gpui_platform_vtable_t kX11Vtable = {
    .kind = GPUI_PLATFORM_LINUX_X11,
    .name = "Linux X11 Native Platform",
    .create_window = x11_create,
    .destroy_window = x11_destroy,
    .poll_events = x11_poll,
    .present_rgba8 = x11_present,
    .get_size = x11_get_size,
};

const gpui_platform_vtable_t *gpui_platform_x11(void) {
    return &kX11Vtable;
}
#else
bool gpui_platform_x11_available(void) {
    return false;
}
const gpui_platform_vtable_t *gpui_platform_x11(void) {
    return gpui_platform_headless();
}
#endif
