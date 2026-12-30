#include "gpui/platform.h"

#include <stdlib.h>
#include <string.h>

/* Private hook for gpui_window_set_event_handler. */
void gpui_x11_set_close_handler(gpui_platform_window_t *win, bool enabled);

#if GPUI_HAS_X11
#  include <X11/Xlib.h>
#  include <X11/Xutil.h>
#  define XK_PUBLISHING
#  include <X11/keysym.h>
#endif

#if GPUI_HAS_X11
typedef struct x11_window_impl {
    Display *display;
    XImage *image; /* Reuse the conversion buffer between equal-sized presents. */
    Window window;
    Atom protocols;
    Atom delete_window;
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
    XSelectInput(d, w->window, ExposureMask | KeyPressMask | ButtonPressMask | ButtonReleaseMask |
                               PointerMotionMask | StructureNotifyMask | FocusChangeMask);
    w->gc = DefaultGC(d, screen);
    XMapWindow(d, w->window);
    XFlush(d);
    *out_win = (gpui_platform_window_t *)w;
    return GPUI_OK;
}

void gpui_x11_set_close_handler(gpui_platform_window_t *win, bool enabled) {
    x11_window_impl_t *w = (x11_window_impl_t *)win;
    if (!w || enabled == (w->delete_window != None)) return;
    /* Without a close callback the window manager must retain its normal
     * close behavior. The X11 backend currently owns just this protocol. */
    if (enabled) {
        w->protocols = XInternAtom(w->display, "WM_PROTOCOLS", False);
        w->delete_window = XInternAtom(w->display, "WM_DELETE_WINDOW", False);
        XSetWMProtocols(w->display, w->window, &w->delete_window, 1);
    } else {
        XDeleteProperty(w->display, w->window, w->protocols);
        w->delete_window = None;
    }
    XSync(w->display, False);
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

static uint8_t x11_modifiers(unsigned state) {
    uint8_t mods = GPUI_MOD_NONE;
    if (state & ShiftMask) mods |= GPUI_MOD_SHIFT;
    if (state & ControlMask) mods |= GPUI_MOD_CTRL;
    if (state & Mod1Mask) mods |= GPUI_MOD_ALT;
    if (state & Mod4Mask) mods |= GPUI_MOD_SUPER;
    return mods;
}

/* XLookupString returns Latin-1 bytes, but XKB also uses legacy and direct
 * Unicode keysyms. Keep keypad text via the byte fallback. */
static uint32_t x11_scalar(KeySym sym, const char *bytes, int count) {
    switch (sym) {
        case XK_Gbreve: return 0x011eU;
        case XK_gbreve: return 0x011fU;
        case XK_Iabovedot: return 0x0130U;
        case XK_idotless: return 0x0131U;
        case XK_Scedilla: return 0x015eU;
        case XK_scedilla: return 0x015fU;
        case XK_endash: return 0x2013U;
        case XK_emdash: return 0x2014U;
        case XK_leftsinglequotemark: return 0x2018U;
        case XK_rightsinglequotemark: return 0x2019U;
        case XK_leftdoublequotemark: return 0x201cU;
        case XK_rightdoublequotemark: return 0x201dU;
        case XK_enfilledcircbullet: return 0x2022U;
        case XK_ellipsis: return 0x2026U;
        case XK_EuroSign: return 0x20acU;
        default: break;
    }
    if (sym >= 0x01000000UL && sym <= 0x01ffffffUL) {
        uint32_t c = (uint32_t)(sym - 0x01000000UL);
        if (c > 0x10ffffU || (c >= 0xd800U && c <= 0xdfffU)) return 0;
        return c;
    }
    return count == 1 ? (unsigned char)bytes[0] : 0;
}

static void x11_key_press(XKeyEvent *key, gpui_event_queue_t *queue) {
    gpui_event_t down = {
        .kind = GPUI_EVENT_KEY_DOWN,
        .key_code = key->keycode,
        .modifiers = x11_modifiers(key->state),
    };
    char bytes[16];
    KeySym sym = NoSymbol;
    int count = XLookupString(key, bytes, sizeof(bytes), &sym, nullptr);
    switch (sym) {
        case XK_ISO_Left_Tab:
        case XK_Tab: down.text[0] = '\t'; break;
        case XK_KP_Enter:
        case XK_Return: down.text[0] = '\r'; break;
        case XK_BackSpace: down.text[0] = '\b'; break;
        case XK_Escape: down.text[0] = '\x1b'; break;
        default: break;
    }
    if (down.text[0]) down.text_len = 1U;
    if (gpui_event_push(queue, &down) != GPUI_OK || down.text_len ||
        (down.modifiers & (GPUI_MOD_CTRL | GPUI_MOD_ALT | GPUI_MOD_SUPER))) return;

    uint32_t c = x11_scalar(sym, bytes, count);
    if (c < 32U || (c >= 127U && c < 160U)) return;
    gpui_event_t text = {.kind = GPUI_EVENT_TEXT_INPUT, .modifiers = down.modifiers};
    if (c < 128U) {
        text.text[0] = (char)c;
        text.text_len = 1U;
    } else if (c < 0x800U) {
        text.text[0] = (char)(0xc0U | (c >> 6U));
        text.text[1] = (char)(0x80U | (c & 63U));
        text.text_len = 2U;
    } else if (c < 0x10000U) {
        text.text[0] = (char)(0xe0U | (c >> 12U));
        text.text[1] = (char)(0x80U | ((c >> 6U) & 63U));
        text.text[2] = (char)(0x80U | (c & 63U));
        text.text_len = 3U;
    } else {
        text.text[0] = (char)(0xf0U | (c >> 18U));
        text.text[1] = (char)(0x80U | ((c >> 12U) & 63U));
        text.text[2] = (char)(0x80U | ((c >> 6U) & 63U));
        text.text[3] = (char)(0x80U | (c & 63U));
        text.text_len = 4U;
    }
    (void)gpui_event_push(queue, &text);
}

static gpui_status_t x11_poll(gpui_platform_window_t *win, gpui_event_queue_t *out_queue, uint32_t wait_timeout_ms) {
    (void)wait_timeout_ms;
    if (win == nullptr || out_queue == nullptr) {
        return GPUI_ERR_INVALID_ARG;
    }
    x11_window_impl_t *w = (x11_window_impl_t *)win;
    bool exposed = false;
    while (XPending(w->display) > 0) {
        XEvent xev;
        XNextEvent(w->display, &xev);
        gpui_event_t ev = {0};
        if (xev.type == Expose) {
            exposed = true;
        } else if (xev.type == MotionNotify) {
            ev.kind = GPUI_EVENT_POINTER_MOVE;
            ev.modifiers = x11_modifiers(xev.xmotion.state);
            ev.x = (float)xev.xmotion.x;
            ev.y = (float)xev.xmotion.y;
            (void)gpui_event_push(out_queue, &ev);
        } else if (xev.type == ButtonPress) {
            ev.kind = GPUI_EVENT_POINTER_DOWN;
            ev.modifiers = x11_modifiers(xev.xbutton.state);
            ev.button = (uint8_t)xev.xbutton.button;
            ev.x = (float)xev.xbutton.x;
            ev.y = (float)xev.xbutton.y;
            (void)gpui_event_push(out_queue, &ev);
        } else if (xev.type == ButtonRelease) {
            ev.kind = GPUI_EVENT_POINTER_UP;
            ev.modifiers = x11_modifiers(xev.xbutton.state);
            ev.button = (uint8_t)xev.xbutton.button;
            ev.x = (float)xev.xbutton.x;
            ev.y = (float)xev.xbutton.y;
            (void)gpui_event_push(out_queue, &ev);
        } else if (xev.type == KeyPress) {
            x11_key_press(&xev.xkey, out_queue);
        } else if (xev.type == MappingNotify) {
            XRefreshKeyboardMapping(&xev.xmapping);
        } else if (xev.type == FocusIn || xev.type == FocusOut) {
            ev.kind = GPUI_EVENT_FOCUS_CHANGE;
            ev.button = xev.type == FocusIn ? 1U : 0U;
            (void)gpui_event_push(out_queue, &ev);
        } else if (xev.type == ClientMessage && w->delete_window != None &&
                   xev.xclient.message_type == w->protocols &&
                   xev.xclient.format == 32 && (Atom)xev.xclient.data.l[0] == w->delete_window) {
            ev.kind = GPUI_EVENT_WINDOW_CLOSE;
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
    /* Restore lost window contents even when the application frame is idle.
     * One request per poll suffices for a batch of exposure rectangles. */
    if (exposed && w->image) {
        XPutImage(w->display, w->window, w->gc, w->image, 0, 0, 0, 0,
                  (unsigned)w->image->width, (unsigned)w->image->height);
        XFlush(w->display);
    }
    return GPUI_OK;
}

static inline uint32_t x11_bgra(uint32_t p) {
    /* Flip only the bits where red and blue differ. Keeping this a single
     * unsigned expression lets the portable GCC build vectorize both loops. */
    const uint32_t flip = (p ^ (p >> 16U)) & 0xffU;
    return p ^ flip ^ (flip << 16U);
}

/* Check only the outer rows. Fail fast for a changed first pixel on
 * dense frames, then allow the compiler to vectorize the reduction. */
static bool x11_same_row(const uint32_t *dst, const uint32_t *src, uint32_t width) {
    if (x11_bgra(src[0]) != dst[0]) return false;
    uint32_t changed = 0;
    for (uint32_t x = 1; x < width; ++x) changed |= x11_bgra(src[x]) ^ dst[x];
    return changed == 0;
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
    const bool fresh = !w->image || (uint32_t)w->image->width != width ||
                       (uint32_t)w->image->height != height;
    if (fresh) {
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
    uint32_t first = 0, end = height;
    if (!fresh) {
        while (first < height) {
            const size_t offset = (size_t)first * width;
            if (!x11_same_row(bgra + offset, pixels + offset, width)) break;
            ++first;
        }
        if (first == height) return GPUI_OK;
        while (end > first + 1U) {
            const size_t offset = (size_t)(end - 1U) * width;
            if (!x11_same_row(bgra + offset, pixels + offset, width)) break;
            --end;
        }
        /* X11 destination coordinates are signed 16-bit values. */
        if (first > INT16_MAX) first = 0;
    }
    for (size_t i = (size_t)first * width; i < (size_t)end * width; ++i) {
        bgra[i] = x11_bgra(pixels[i]);
    }
    XPutImage(w->display, w->window, w->gc, w->image, 0, (int)first, 0, (int)first, width, end - first);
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
void gpui_x11_set_close_handler(gpui_platform_window_t *win, bool enabled) {
    (void)win;
    (void)enabled;
}

bool gpui_platform_x11_available(void) {
    return false;
}
const gpui_platform_vtable_t *gpui_platform_x11(void) {
    return gpui_platform_headless();
}
#endif
