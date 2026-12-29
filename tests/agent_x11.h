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

static void check_display(gpui_window_t *win, Display *d, Window id) {
    const gpui_theme_t th = gpui_kit_theme_light();
    uint32_t pixel;
    TEST_ASSERT(gpui_window_agent_pixel(win, 14, 46, &pixel) == GPUI_OK);
    TEST_ASSERT(pixel == th.bg_surface && observed(d, id, pixel));
    const uint32_t mask = GPUI_AGENT_FOCUS | GPUI_AGENT_CLICK | GPUI_AGENT_SET_CHECKED;
    for (int i = -8; i < 100; ++i) {
        const bool checked = i % 2 == 0;
        const uint64_t start = gpui_time_now_ns();
        TEST_ASSERT(gpui_window_agent_actions(win, 1) == mask);
        TEST_ASSERT(gpui_window_agent_set_checked(win, 1, checked) == GPUI_OK && frame(win));
        const uint64_t submitted = gpui_time_now_ns();
        gpui_a11y_node_t node;
        TEST_ASSERT(gpui_window_agent_properties(win, 1, &node) == GPUI_OK);
        TEST_ASSERT(node.focused && node.checked == checked && node.bounds.w == 160);
        TEST_ASSERT(gpui_window_agent_pixel(win, 14, 46, &pixel) == GPUI_OK);
        TEST_ASSERT(pixel == (checked ? th.accent_primary : th.bg_surface));
        TEST_ASSERT(observed(d, id, pixel));
        const uint64_t end = gpui_time_now_ns();
        if (i >= 0) printf("agent_x11_ns %" PRIu64 " %" PRIu64 "\n", submitted - start, end - start);
    }
}
