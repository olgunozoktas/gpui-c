/* Only for the isolated 24-bit Xvfb fixture, with no reparenting window manager. */
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <inttypes.h>

static Window mapped_window(Display *d, const char *title) {
    const uint64_t start = gpui_time_now_ns();
    do {
        Window root, parent, *children = nullptr, found = None;
        unsigned count = 0;
        if (!XQueryTree(d, DefaultRootWindow(d), &root, &parent, &children, &count)) return None;
        for (unsigned i = 0; i < count; ++i) {
            char *name = nullptr;
            XWindowAttributes a;
            if (XFetchName(d, children[i], &name) && name && !strcmp(title, name) &&
                XGetWindowAttributes(d, children[i], &a) && a.map_state == IsViewable &&
                a.width == 180 && a.height == 240 && a.depth == 24)
                found = children[i];
            if (name) XFree(name);
        }
        if (children) XFree(children);
        if (found != None) return found;
    } while (gpui_time_now_ns() - start < UINT64_C(1000000000));
    return None;
}

/* XFlush is asynchronous. The observer may still see the previous frame. */
static bool observed(Display *d, Window id, uint32_t rgba) {
    const unsigned long rgb = ((rgba & 255U) << 16) | (rgba & 0xff00U) | ((rgba >> 16) & 255U);
    const uint64_t start = gpui_time_now_ns();
    do {
        XImage *im = XGetImage(d, id, 14, 46, 1, 1, AllPlanes, ZPixmap);
        if (!im) return false;
        const bool ok = im->red_mask == 0xff0000 && im->green_mask == 0xff00 &&
                        im->blue_mask == 0xff && (XGetPixel(im, 0, 0) & 0xffffffUL) == rgb;
        XDestroyImage(im);
        if (ok) return true;
    } while (gpui_time_now_ns() - start < UINT64_C(1000000000));
    return false;
}

#ifdef GPUI_X11_PROFILE
#include "../benchmarks/x11_profile.h"
#else
static bool observed_frame(gpui_window_t *win, Display *d, Window id,
                           const uint32_t *source, unsigned width, unsigned height) {
    const uint64_t start = gpui_time_now_ns();
    do {
        /* Poll for cached presentation without invalidating the application scene. */
        bool painted = true;
        if (gpui_window_step_frame(win, CLEAR, &painted) != GPUI_OK || painted) return false;
        XImage *im = XGetImage(d, id, 0, 0, width, height, AllPlanes, ZPixmap);
        if (!im) return false;
        bool match = im->red_mask == 0xff0000 && im->green_mask == 0xff00 && im->blue_mask == 0xff;
        for (unsigned y = 0; match && y < height; ++y) {
            for (unsigned x = 0; x < width; ++x) {
                const uint32_t rgba = source[y * width + x];
                const unsigned long rgb = ((rgba & 255U) << 16) | (rgba & 0xff00U) | ((rgba >> 16) & 255U);
                if ((XGetPixel(im, (int)x, (int)y) & 0xffffffUL) != rgb) {
                    match = false;
                    break;
                }
            }
        }
        XDestroyImage(im);
        if (match) return true;
    } while (gpui_time_now_ns() - start < UINT64_C(1000000000));
    return false;
}

static void check_expose(gpui_window_t *win, Display *d, Window id) {
    unsigned width, height;
    const uint32_t *source = gpui_renderer_framebuffer(gpui_window_renderer(win), &width, &height);
    TEST_ASSERT(source && width == 180 && height == 240);
    TEST_ASSERT(observed_frame(win, d, id, source, width, height));

    TEST_ASSERT(gpui_window_agent_set_checked(win, 1, true) == GPUI_OK && frame(win));
    source = gpui_renderer_framebuffer(gpui_window_renderer(win), &width, &height);
    TEST_ASSERT(source && observed_frame(win, d, id, source, width, height));
    TEST_ASSERT(gpui_window_agent_set_checked(win, 1, false) == GPUI_OK && frame(win));
    source = gpui_renderer_framebuffer(gpui_window_renderer(win), &width, &height);
    TEST_ASSERT(source && observed_frame(win, d, id, source, width, height));

    /* The checkbox is white. Clear to black and verify the damage before polling. */
    XSetWindowBackground(d, id, BlackPixel(d, DefaultScreen(d)));
    XClearArea(d, id, 0, 0, 0, 0, True);
    TEST_ASSERT(observed(d, id, 0));
    TEST_ASSERT(observed_frame(win, d, id, source, width, height));

    /* Resize the presentation image, including an odd stride and disjoint
     * single-pixel changes. Compare the entire transferred rectangle. */
    enum { W = 177, H = 237 };
    static uint32_t pattern[W * H];
    const gpui_platform_vtable_t *api = gpui_platform_x11();
    gpui_platform_window_t *window = gpui_window_platform_window(win);
    for (unsigned i = 0; i < W * H; ++i) pattern[i] = 0xff000000U | (i * 37U);
    for (unsigned step = 0; step < 6; ++step) {
        if (step == 1) pattern[0] ^= 0xffU;
        if (step == 2) pattern[W * H - 1] ^= 0xff00U;
        if (step == 3) {
            pattern[W * 11 + 42] ^= 0xff0000U;
            pattern[W * 203 - 1] ^= 0xffU;
        }
        if (step == 4) pattern[W * 80 + 176] ^= 0xffU;
        TEST_ASSERT(api->present_rgba8(window, pattern, W, H) == GPUI_OK);
        TEST_ASSERT(observed_frame(win, d, id, pattern, W, H));
    }
    /* Two odd-sized images cover all 65536 red/blue pairs. The observer
     * computes expected RGB independently with shifts and masks. */
    for (unsigned batch = 0; batch < 2; ++batch) {
        for (unsigned i = 0; i < W * H; ++i) {
            const uint32_t pair = (batch * W * H + i) & 0xffffU;
            pattern[i] = 0xff000000U | ((pair & 0xff00U) << 8U) |
                         (((pair * 73U) & 255U) << 8U) | (pair & 255U);
        }
        TEST_ASSERT(api->present_rgba8(window, pattern, W, H) == GPUI_OK);
        TEST_ASSERT(observed_frame(win, d, id, pattern, W, H));
    }
    TEST_ASSERT(api->present_rgba8(window, source, width, height) == GPUI_OK);
    TEST_ASSERT(observed_frame(win, d, id, source, width, height));
}

#endif

static void check_display(gpui_window_t *win, Display *d, Window id) {
    const gpui_theme_t th = gpui_kit_theme_light();
    uint32_t pixel;
    TEST_ASSERT(gpui_window_agent_pixel(win, 14, 46, &pixel) == GPUI_OK);
    TEST_ASSERT(pixel == th.bg_surface && observed(d, id, pixel));
    const uint32_t mask = GPUI_AGENT_FOCUS | GPUI_AGENT_CLICK | GPUI_AGENT_SET_CHECKED;
    for (int i = -8; i < 100; ++i) {
        const bool checked = i % 2 == 0;
#ifdef GPUI_X11_PROFILE
        upload_ns = upload_bytes = 0;
        const uint64_t cpu = thread_ns();
#endif
        const uint64_t start = gpui_time_now_ns();
        TEST_ASSERT(gpui_window_agent_actions(win, 1) == mask);
        TEST_ASSERT(gpui_window_agent_set_checked(win, 1, checked) == GPUI_OK && frame(win));
        const uint64_t submitted = gpui_time_now_ns();
#ifdef GPUI_X11_PROFILE
        const uint64_t cpu_ns = thread_ns() - cpu;
#endif
        gpui_a11y_node_t node;
        TEST_ASSERT(gpui_window_agent_properties(win, 1, &node) == GPUI_OK);
        TEST_ASSERT(node.focused && node.checked == checked && node.bounds.w == 160);
        TEST_ASSERT(gpui_window_agent_pixel(win, 14, 46, &pixel) == GPUI_OK);
        TEST_ASSERT(pixel == (checked ? th.accent_primary : th.bg_surface));
        TEST_ASSERT(observed(d, id, pixel));
        const uint64_t end = gpui_time_now_ns();
#ifdef GPUI_X11_PROFILE
        gpui_render_stats_t stats = gpui_renderer_stats(gpui_window_renderer(win));
        if (i >= 0) printf("x11_stage %" PRIu64 " %" PRIu64 " %" PRIu64 " %" PRIu64 " %" PRIu64 " %" PRIu64 "\n",
                           (uint64_t)(stats.last_render_ms * 1e6 + 0.5), upload_ns, submitted - start,
                           end - submitted, cpu_ns, upload_bytes);
#else
        if (i >= 0) printf("agent_x11_ns %" PRIu64 " %" PRIu64 "\n", submitted - start, end - start);
#endif
    }
#ifdef GPUI_X11_PROFILE
    profile_dense(win, d, id);
#else
    check_expose(win, d, id);
#endif
}
