#include "../examples/account.h"
#include "test_framework.h"
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <inttypes.h>
#define XK_PUBLISHING
#include <X11/keysym.h>

typedef struct fixture {
    account_t account;
    bool lost_focus, closed;
    unsigned text_events, supplementary;
} fixture_t;

static void paint(gpui_window_t *win, void *ctx) {
    account_paint(ctx, win);
}

static bool handle(gpui_window_t *win, const gpui_event_t *event, void *ctx) {
    fixture_t *f = ctx;
    if (event->kind == GPUI_EVENT_WINDOW_CLOSE) f->closed = true;
    if (event->kind == GPUI_EVENT_FOCUS_CHANGE && !event->button) f->lost_focus = true;
    if (event->kind == GPUI_EVENT_TEXT_INPUT) {
        ++f->text_events;
        if (event->text_len == 4 && !memcmp(event->text, "🙂", 4)) ++f->supplementary;
    }
    return account_event(&f->account, win, event);
}

/* Xvfb fixture without a window manager. Only target the named test window. */
static Window find_window(Display *d, const char *title) {
    uint64_t start = gpui_time_now_ns();
    do {
        Window root, parent, *children = nullptr, found = None;
        unsigned count = 0;
        if (!XQueryTree(d, DefaultRootWindow(d), &root, &parent, &children, &count)) return None;
        for (unsigned i = 0; i < count; ++i) {
            char *name = nullptr;
            if (XFetchName(d, children[i], &name) && name && !strcmp(name, title)) found = children[i];
            if (name) XFree(name);
        }
        if (children) XFree(children);
        if (found != None) return found;
    } while (gpui_time_now_ns() - start < UINT64_C(1000000000));
    return None;
}

static bool has_delete(Display *d, Window w, Atom close) {
    Atom *list = nullptr;
    int count = 0;
    bool found = false;
    if (XGetWMProtocols(d, w, &list, &count)) {
        for (int i = 0; i < count; ++i) if (list[i] == close) found = true;
        XFree(list);
    }
    return found;
}

static void key(Display *d, Window w, KeySym sym, unsigned mods) {
    XEvent event = {.xkey = {.type = KeyPress, .display = d, .window = w,
        .root = DefaultRootWindow(d), .state = mods, .keycode = XKeysymToKeycode(d, sym)}};
    TEST_ASSERT(event.xkey.keycode && XSendEvent(d, w, False, KeyPressMask, &event));
}

static bool frame(Display *d, gpui_window_t *win) {
    XSync(d, False);
    bool rendered = false;
    return gpui_window_step_frame(win, 0, &rendered) == GPUI_OK && rendered;
}

/* XFlush can return before the server presents. Compare the entire mapped
 * RGB image on another connection before saving the software frame. */
static bool matches_server(Display *d, Window w, gpui_window_t *win) {
    uint32_t width, height;
    const uint32_t *pixels = gpui_renderer_framebuffer(gpui_window_renderer(win), &width, &height);
    if (!pixels || width != 390 || height != 640) return false;
    const uint64_t start = gpui_time_now_ns();
    do {
        XImage *im = XGetImage(d, w, 0, 0, width, height, AllPlanes, ZPixmap);
        if (!im) return false;
        bool match = im->red_mask == 0xff0000 && im->green_mask == 0xff00 && im->blue_mask == 0xff;
        for (uint32_t y = 0; match && y < height; ++y) {
            for (uint32_t x = 0; x < width; ++x) {
                const uint32_t p = pixels[y * width + x];
                const uint32_t rgb = ((p & 255U) << 16) | (p & 0xff00U) | ((p >> 16) & 255U);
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

static bool focus_visible(gpui_window_t *win, uint64_t id, bool dark) {
    const gpui_a11y_node_t *field = gpui_window_agent_find(win, id);
    if (!field || gpui_window_focused_id(win) != id) return false;
    uint32_t width, height;
    const uint32_t *pixels = gpui_renderer_framebuffer(gpui_window_renderer(win), &width, &height);
    float x = field->bounds.x + field->bounds.w / 2, y = field->bounds.y - 2;
    if (!pixels || !(x >= 0 && x < (float)width && y >= 0 && y < (float)height)) return false;
    gpui_theme_t theme = dark ? gpui_kit_theme_dark() : gpui_kit_theme_light();
    return pixels[(size_t)y * width + (size_t)x] == theme.border_focus;
}

static bool capture(gpui_window_t *win, const account_t *account, const char *state) {
    const char *dir = getenv("GPUI_ACCOUNT_CAPTURE_DIR");
    if (!dir) return true;
    if (!*dir || account->email[0] || account->password_length) return false;
    char path[1024];
    int n = snprintf(path, sizeof(path), "%s/%s-%s.png", dir, state, account->dark ? "dark" : "light");
    return n > 0 && (size_t)n < sizeof(path) && gpui_renderer_save_png(gpui_window_renderer(win), path) == GPUI_OK;
}

static void account_views(Display *d, Window w, gpui_window_t *win, account_t *account, bool dark) {
    XWindowAttributes a;
    TEST_ASSERT(XGetWindowAttributes(d, w, &a) && a.map_state == IsViewable &&
                a.width == 390 && a.height == 640 && a.depth == 24);
    account_init(account);
    account->dark = dark;
    gpui_window_set_focus(win, ACCOUNT_EMAIL);
    gpui_window_invalidate(win);
    TEST_ASSERT(frame(d, win) && matches_server(d, w, win));
    TEST_ASSERT(focus_visible(win, ACCOUNT_EMAIL, dark));
    TEST_ASSERT(gpui_window_agent_find(win, ACCOUNT_EMAIL) && gpui_window_agent_find(win, ACCOUNT_PASSWORD));
    TEST_ASSERT(!gpui_window_agent_find(win, ACCOUNT_EMAIL_ERROR));
    TEST_ASSERT(capture(win, account, "email"));

    const bool bench = getenv("GPUI_BENCH_ACCOUNT") != nullptr;
    for (unsigned i = 0; i < (bench ? 36U : 1U); ++i) {
        const bool back = (i & 1U) != 0;
        const uint64_t start = gpui_time_now_ns();
        key(d, w, XK_Tab, back ? ShiftMask : 0);
        TEST_ASSERT(frame(d, win) && matches_server(d, w, win));
        const uint64_t elapsed = gpui_time_now_ns() - start;
        TEST_ASSERT(focus_visible(win, back ? ACCOUNT_EMAIL : ACCOUNT_PASSWORD, dark));
        if (!i) TEST_ASSERT(capture(win, account, "password"));
        if (i >= 4) printf("account_x11_ns %s %" PRIu64 "\n", dark ? "dark" : "light", elapsed);
    }
    key(d, w, XK_Return, 0);
    TEST_ASSERT(frame(d, win) && matches_server(d, w, win));
    TEST_ASSERT(gpui_window_agent_find(win, ACCOUNT_EMAIL_ERROR) && gpui_window_agent_find(win, ACCOUNT_PASSWORD_ERROR));
    TEST_ASSERT(focus_visible(win, ACCOUNT_EMAIL, dark));
    TEST_ASSERT(capture(win, account, "errors"));
}

static void exercise(Display *d, Window w, gpui_window_t *win) {
    fixture_t f = {0};
    account_init(&f.account);
    Atom close = XInternAtom(d, "WM_DELETE_WINDOW", False);
    TEST_ASSERT(!has_delete(d, w, close));
    gpui_window_set_render_cb(win, paint, &f.account);
    gpui_window_set_event_handler(win, handle, &f);
    TEST_ASSERT(has_delete(d, w, close));
    TEST_ASSERT(frame(d, win));
    XResizeWindow(d, w, 390, 640);
    XSetInputFocus(d, w, RevertToParent, CurrentTime);
    XSync(d, False);
    account_views(d, w, win, &f.account, true);
    account_views(d, w, win, &f.account, false);
    account_init(&f.account);
    XResizeWindow(d, w, 360, 600);
    XSetInputFocus(d, w, RevertToParent, CurrentTime);
    TEST_ASSERT(frame(d, win));
    uint32_t width, height;
    gpui_window_get_size(win, &width, &height, nullptr);
    TEST_ASSERT(width == 360 && height == 600);

    const gpui_a11y_node_t *button = gpui_window_agent_find(win, ACCOUNT_SUBMIT);
    TEST_ASSERT(button && button->bounds.x + button->bounds.w <= (float)width);
    XEvent press = {.xbutton = {.type = ButtonPress, .display = d, .window = w,
        .button = Button1, .x = (int)button->bounds.x + 5, .y = (int)button->bounds.y + 5}};
    TEST_ASSERT(XSendEvent(d, w, False, ButtonPressMask, &press));
    TEST_ASSERT(frame(d, win) && f.account.pressed == ACCOUNT_SUBMIT);
    XSetInputFocus(d, PointerRoot, RevertToParent, CurrentTime);
    TEST_ASSERT(frame(d, win) && f.lost_focus && !f.account.pressed);

    XSetInputFocus(d, w, RevertToParent, CurrentTime);
    key(d, w, XK_Return, 0);
    TEST_ASSERT(frame(d, win) && gpui_window_agent_find(win, ACCOUNT_EMAIL_ERROR));
    key(d, w, XK_Tab, ShiftMask);
    TEST_ASSERT(frame(d, win) && gpui_window_focused_id(win) == ACCOUNT_SUBMIT);
    key(d, w, XK_Tab, 0);
    key(d, w, XK_a, ControlMask);
    TEST_ASSERT(frame(d, win) && gpui_window_focused_id(win) == ACCOUNT_EMAIL && !f.account.email[0]);

    /* Both legacy and direct Unicode keysyms. Shortcuts, surrogates and
     * out-of-range symbols must not produce text. The form rejects emoji. */
    key(d, w, XK_scedilla, ControlMask);
    key(d, w, XK_gbreve, Mod1Mask);
    key(d, w, 0x010020ba, Mod4Mask);
    key(d, w, XK_gbreve, 0);
    key(d, w, XK_gbreve, ShiftMask);
    key(d, w, XK_idotless, 0);
    key(d, w, XK_idotless, ShiftMask);
    key(d, w, XK_scedilla, 0);
    key(d, w, XK_scedilla, ShiftMask);
    key(d, w, XK_udiaeresis, 0);
    key(d, w, XK_endash, 0);
    key(d, w, XK_endash, ShiftMask);
    key(d, w, XK_leftsinglequotemark, 0);
    key(d, w, XK_leftsinglequotemark, ShiftMask);
    key(d, w, XK_leftdoublequotemark, 0);
    key(d, w, XK_leftdoublequotemark, ShiftMask);
    key(d, w, XK_enfilledcircbullet, 0);
    key(d, w, XK_enfilledcircbullet, ShiftMask);
    key(d, w, XK_EuroSign, 0);
    key(d, w, 0x010020ba, 0);
    key(d, w, 0x0101f642, 0);
    key(d, w, 0x0100d800, 0);
    key(d, w, 0x0100d800, ShiftMask);
    TEST_ASSERT(frame(d, win) && f.text_events == 18 && f.supplementary == 1);
    TEST_ASSERT(!strcmp(f.account.email, "ğĞıİşŞü–—‘’“”•…€₺"));
    key(d, w, XK_BackSpace, 0);
    TEST_ASSERT(frame(d, win) && !strcmp(f.account.email, "ğĞıİşŞü–—‘’“”•…€"));
    for (unsigned i = 0; i < 16; ++i) key(d, w, XK_BackSpace, 0);
    TEST_ASSERT(frame(d, win) && !f.account.email[0]);

    /* Exercise shifted printable input on the default Xvfb US keymap. */
    key(d, w, XK_a, 0);
    key(d, w, XK_2, ShiftMask);
    key(d, w, XK_b, 0);
    key(d, w, XK_period, 0);
    key(d, w, XK_c, 0);
    key(d, w, XK_Tab, 0);
    for (unsigned i = 0; i < 8; ++i) key(d, w, XK_scedilla, 0);
    key(d, w, XK_BackSpace, 0);
    key(d, w, XK_Return, 0);
    TEST_ASSERT(frame(d, win) && gpui_window_agent_find(win, ACCOUNT_PASSWORD_ERROR));
    TEST_ASSERT(gpui_window_focused_id(win) == ACCOUNT_PASSWORD);
    key(d, w, XK_x, 0);
    key(d, w, XK_Return, 0);
    TEST_ASSERT(frame(d, win) && gpui_window_agent_find(win, ACCOUNT_SUCCESS));

    XEvent message = {.xclient = {.type = ClientMessage, .window = w, .format = 32,
        .message_type = XInternAtom(d, "WM_PROTOCOLS", False)}};
    message.xclient.data.l[0] = (long)close;
    TEST_ASSERT(!f.closed && XSendEvent(d, w, False, NoEventMask, &message));
    TEST_ASSERT(frame(d, win) && f.closed);
    gpui_window_set_event_handler(win, nullptr, nullptr);
    TEST_ASSERT(!has_delete(d, w, close));
}

static void account_window(void) {
    gpui_app_t *app = gpui_app_create(nullptr);
    TEST_ASSERT(app);
    gpui_window_desc_t desc = {.title = "GPUI account X11 fixture", .width = 800, .height = 600,
        .scale_factor = 1, .target_hz = 60, .platform = GPUI_PLATFORM_LINUX_X11};
    gpui_window_t *win = gpui_window_create(app, &desc);
    TEST_ASSERT(win && gpui_window_platform_kind(win) == GPUI_PLATFORM_LINUX_X11);
    Display *d = XOpenDisplay(nullptr);
    TEST_ASSERT(d);
    Window w = find_window(d, desc.title);
    TEST_ASSERT(w != None);
    exercise(d, w, win);
    XCloseDisplay(d);
    gpui_window_destroy(win);
    gpui_app_destroy(app);
}

static void account_x11(void) {
    /* Never remap keys on the caller's desktop. CTest launches a private
     * xvfb-run instance and opts in only for this fixture. */
    const char *isolated = getenv("GPUI_TEST_XVFB");
    TEST_ASSERT(isolated && !strcmp(isolated, "1"));
    Display *d = XOpenDisplay(nullptr);
    TEST_ASSERT(d);
    KeySym mapping[] = {
        XK_gbreve, XK_Gbreve, XK_idotless, XK_Iabovedot,
        XK_scedilla, XK_Scedilla, XK_udiaeresis, XK_Udiaeresis,
        XK_endash, XK_emdash, XK_leftsinglequotemark, XK_rightsinglequotemark,
        XK_leftdoublequotemark, XK_rightdoublequotemark, XK_enfilledcircbullet, XK_ellipsis,
        XK_EuroSign, NoSymbol, 0x010020ba, NoSymbol,
        0x0101f642, NoSymbol, 0x0100d800, 0x01110000,
    };
    const int count = sizeof(mapping) / (2 * sizeof(KeySym));
    KeyCode first = XKeysymToKeycode(d, XK_q);
    int width = 0;
    KeySym *original = XGetKeyboardMapping(d, first, count, &width);
    TEST_ASSERT(original);
    XChangeKeyboardMapping(d, first, 2, mapping, count);
    XSync(d, False);
    account_window();
    XChangeKeyboardMapping(d, first, width, original, count);
    XSync(d, False);
    XFree(original);
    XCloseDisplay(d);
}

int main(void) {
    RUN_TEST(account_x11);
    TEST_SUMMARY();
}
