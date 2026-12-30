#include "../examples/account.h"
#include "test_framework.h"
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

static const char title[] = "GPUI account Win32 fixture";
static const char address[] = "probe@example.test";

typedef struct fixture {
    account_t account;
    unsigned text_events, pairs, closes;
    bool lost_focus, gained_focus, control_text;
} fixture_t;

/* Only consider top-level windows owned by this test thread. */
static BOOL CALLBACK find_window(HWND hwnd, LPARAM data) {
    char name[128];
    if (GetWindowTextA(hwnd, name, (int)sizeof(name)) && !strcmp(name, title)) {
        *(HWND *)data = hwnd;
        return FALSE;
    }
    return TRUE;
}

static void paint(gpui_window_t *win, void *ctx) {
    account_paint(ctx, win);
}

static bool handle(gpui_window_t *win, const gpui_event_t *ev, void *ctx) {
    fixture_t *f = ctx;
    if (ev->kind == GPUI_EVENT_WINDOW_CLOSE) ++f->closes;
    if (ev->kind == GPUI_EVENT_FOCUS_CHANGE) {
        if (ev->button) f->gained_focus = true;
        else f->lost_focus = true;
    }
    if (ev->kind == GPUI_EVENT_TEXT_INPUT) {
        ++f->text_events;
        if (ev->text_len == 4 && !memcmp(ev->text, "\xf0\x9f\x98\x80", 4)) ++f->pairs;
        if (!ev->text_len || (unsigned char)ev->text[0] < 32) f->control_text = true;
    }
    return account_event(&f->account, win, ev);
}

static bool frame(gpui_window_t *win) {
    bool rendered = false;
    return gpui_window_step_frame(win, 0, &rendered) == GPUI_OK && rendered;
}

/* Let the backend pump translate control keys, including any resulting WM_CHAR. */
static bool key(HWND hwnd, gpui_window_t *win, UINT vk) {
    LPARAM down = 1 | ((LPARAM)MapVirtualKeyW(vk, MAPVK_VK_TO_VSC) << 16);
    return PostMessageW(hwnd, WM_KEYDOWN, vk, down) &&
           PostMessageW(hwnd, WM_KEYUP, vk, down | (LPARAM)0xc0000000u) && frame(win);
}

static bool focused(gpui_window_t *win, uint64_t id) {
    const gpui_a11y_node_t *node = gpui_window_agent_find(win, id);
    return node && node->focused && gpui_window_focused_id(win) == id;
}

/* Read only the fixture client on a private, unobscured desktop. */
static bool client_matches(HWND hwnd, const uint32_t *src, int width, int height) {
    HDC client = GetDC(hwnd);
    if (!client) return false;
    HDC copy = CreateCompatibleDC(client);
    BITMAPINFO info = {0};
    info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    info.bmiHeader.biWidth = width;
    info.bmiHeader.biHeight = -height;
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    info.bmiHeader.biCompression = BI_RGB;
    void *bits = nullptr;
    HBITMAP bitmap = CreateDIBSection(client, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
    HGDIOBJ old = copy && bitmap ? SelectObject(copy, bitmap) : nullptr;
    bool match = old && bits && BitBlt(copy, 0, 0, width, height, client, 0, 0, SRCCOPY) && GdiFlush();
    const uint8_t *bgr = bits;
    for (size_t i = 0; match && i < (size_t)width * (size_t)height; ++i) {
        match = bgr[4*i] == (uint8_t)(src[i] >> 16) && bgr[4*i+1] == (uint8_t)(src[i] >> 8) &&
                bgr[4*i+2] == (uint8_t)src[i] && (src[i] >> 24) == 255U;
    }
    if (old) SelectObject(copy, old);
    if (bitmap) DeleteObject(bitmap);
    if (copy) DeleteDC(copy);
    ReleaseDC(hwnd, client);
    return match;
}

/* Opt-in on an unobscured, private desktop. Save only our empty software
 * frame, never unverified screen contents. GDI ignores the fourth byte. */
static bool capture(HWND hwnd, gpui_window_t *win, const account_t *account, const char *state) {
    RECT rect;
    uint32_t width, height;
    const uint32_t *src = gpui_renderer_framebuffer(gpui_window_renderer(win), &width, &height);
    if (!src || width != 390 || height != 640 || account->email[0] || account->password_length ||
        !IsWindowVisible(hwnd) || IsIconic(hwnd) || !GetClientRect(hwnd, &rect) ||
        rect.right != 390 || rect.bottom != 640) return false;

    if (!client_matches(hwnd, src, 390, 640)) return false;

    char path[64];
    int n = snprintf(path, sizeof(path), "%s-%s.rgba", state, account->dark ? "dark" : "light");
    if (n <= 0 || (size_t)n >= sizeof(path)) return false;
    HANDLE file = CreateFileA(path, GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return false;
    DWORD written = 0;
    const DWORD size = 390U * 640U * 4U;
    bool ok = WriteFile(file, src, size, &written, nullptr) && written == size;
    return CloseHandle(file) && ok;
}

static void capture_states(HWND hwnd, gpui_window_t *win, fixture_t *f, bool dark) {
    account_init(&f->account);
    f->account.dark = dark;
    gpui_window_set_focus(win, ACCOUNT_EMAIL);
    gpui_window_invalidate(win);
    TEST_ASSERT(frame(win) && focused(win, ACCOUNT_EMAIL));
    TEST_ASSERT(!gpui_window_agent_find(win, ACCOUNT_EMAIL_ERROR));
    TEST_ASSERT(capture(hwnd, win, &f->account, "email"));
    TEST_ASSERT(key(hwnd, win, VK_TAB) && focused(win, ACCOUNT_PASSWORD));
    TEST_ASSERT(capture(hwnd, win, &f->account, "password"));
    TEST_ASSERT(key(hwnd, win, VK_RETURN) && focused(win, ACCOUNT_EMAIL));
    TEST_ASSERT(gpui_window_agent_find(win, ACCOUNT_EMAIL_ERROR) && gpui_window_agent_find(win, ACCOUNT_PASSWORD_ERROR));
    TEST_ASSERT(!f->text_events && capture(hwnd, win, &f->account, "errors"));
}

static void capture_account(void) {
    gpui_app_t *app = gpui_app_create(nullptr);
    TEST_ASSERT(app);
    gpui_window_t *win = gpui_window_create(app, &(gpui_window_desc_t){
        .title = title, .width = 390, .height = 640, .scale_factor = 1,
        .target_hz = 60, .platform = GPUI_PLATFORM_WIN32});
    fixture_t f = {0};
    HWND hwnd = nullptr;
    EnumThreadWindows(GetCurrentThreadId(), find_window, (LPARAM)&hwnd);
    bool ready = hwnd && win && gpui_window_platform_kind(win) == GPUI_PLATFORM_WIN32;
    if (ready) {
        gpui_window_set_render_cb(win, paint, &f.account);
        gpui_window_set_event_handler(win, handle, &f);
        capture_states(hwnd, win, &f, true);
        capture_states(hwnd, win, &f, false);
    }
    if (win) gpui_window_destroy(win);
    gpui_app_destroy(app);
    TEST_ASSERT(ready);
}

typedef struct stripes {
    uint32_t top, bottom;
    unsigned paints;
} stripes_t;

static void paint_stripes(gpui_window_t *win, void *ctx) {
    stripes_t *s = ctx;
    ++s->paints;
    uint32_t w, h;
    gpui_window_get_size(win, &w, &h, nullptr);
    gpui_scene_t *scene = gpui_window_scene(win);
    gpui_quad_t q = {.bounds = {0, 0, (float)w, (float)h}, .bg_rgba = gpui_rgba8(29, 93, 157, 255)};
    TEST_ASSERT(gpui_scene_push_quad(scene, &q) == GPUI_OK);
    q.bounds.h = 1;
    q.bg_rgba = s->top;
    TEST_ASSERT(gpui_scene_push_quad(scene, &q) == GPUI_OK);
    q.bounds.y = (float)h - 1;
    q.bg_rgba = s->bottom;
    TEST_ASSERT(gpui_scene_push_quad(scene, &q) == GPUI_OK);
}

static bool stripes_match(HWND hwnd, gpui_window_t *win, const stripes_t *s, int width, int height) {
    RECT rect;
    uint32_t w, h;
    const uint32_t *src = gpui_renderer_framebuffer(gpui_window_renderer(win), &w, &h);
    return src && w == (uint32_t)width && h == (uint32_t)height &&
           GetClientRect(hwnd, &rect) && rect.right == width && rect.bottom == height &&
           src[0] == s->top && src[(size_t)w * h - 1] == s->bottom &&
           client_matches(hwnd, src, width, height);
}

static void check_repaint(HWND hwnd, gpui_window_t *win, stripes_t *s, int width, int height) {
    TEST_ASSERT(stripes_match(hwnd, win, s, width, height));
    unsigned paints = s->paints;
    RECT rect = {0, 0, width, height};
    HDC dc = GetDC(hwnd);
    TEST_ASSERT(dc);
    bool damaged = FillRect(dc, &rect, (HBRUSH)GetStockObject(BLACK_BRUSH)) &&
                   GetPixel(dc, 0, 0) == RGB(0, 0, 0) &&
                   GetPixel(dc, width - 1, height - 1) == RGB(0, 0, 0);
    ReleaseDC(hwnd, dc);
    TEST_ASSERT(damaged);
    /* No frame step here. WM_PAINT alone must restore the latest image. */
    TEST_ASSERT(InvalidateRect(hwnd, &rect, FALSE) && UpdateWindow(hwnd));
    TEST_ASSERT(s->paints == paints && stripes_match(hwnd, win, s, width, height));
}

static void exercise_repaint(HWND hwnd, gpui_window_t *win, stripes_t *s) {
    TEST_ASSERT(frame(win) && stripes_match(hwnd, win, s, 391, 641));
    s->top = gpui_rgba8(199, 37, 51, 255);
    gpui_window_invalidate(win);
    TEST_ASSERT(frame(win) && stripes_match(hwnd, win, s, 391, 641));
    s->bottom = gpui_rgba8(43, 107, 211, 255);
    gpui_window_invalidate(win);
    TEST_ASSERT(frame(win));
    check_repaint(hwnd, win, s, 391, 641);

    RECT outer;
    TEST_ASSERT(GetWindowRect(hwnd, &outer));
    gpui_window_invalidate(win);
    TEST_ASSERT(frame(win)); /* Identical frame must leave a valid cache. */
    SendMessageW(hwnd, WM_DPICHANGED, MAKELONG(96, 96), (LPARAM)&outer);
    check_repaint(hwnd, win, s, 391, 641);
    TEST_ASSERT(SetWindowPos(hwnd, nullptr, 0, 0, outer.right - outer.left + 2,
                             outer.bottom - outer.top + 2, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE));
    TEST_ASSERT(frame(win));
    check_repaint(hwnd, win, s, 393, 643);
}

static void repaint_win32(void) {
    gpui_app_t *app = gpui_app_create(nullptr);
    TEST_ASSERT(app);
    gpui_window_t *win = gpui_window_create(app, &(gpui_window_desc_t){
        .title = title, .width = 391, .height = 641, .scale_factor = 1,
        .target_hz = 60, .platform = GPUI_PLATFORM_WIN32});
    HWND hwnd = nullptr;
    EnumThreadWindows(GetCurrentThreadId(), find_window, (LPARAM)&hwnd);
    bool ready = hwnd && win && gpui_window_platform_kind(win) == GPUI_PLATFORM_WIN32;
    stripes_t stripes = {.top = gpui_rgba8(83, 197, 57, 255), .bottom = gpui_rgba8(251, 153, 27, 255)};
    if (ready) {
        gpui_window_set_render_cb(win, paint_stripes, &stripes);
        exercise_repaint(hwnd, win, &stripes);
    }
    if (win) gpui_window_destroy(win);
    gpui_app_destroy(app);
    TEST_ASSERT(ready);
}

static bool reverse_tab(HWND hwnd, gpui_window_t *win) {
    BYTE original[256], keys[256];
    if (!GetKeyboardState(original)) return false;
    memcpy(keys, original, sizeof(keys));
    keys[VK_SHIFT] = 0x80;
    if (!SetKeyboardState(keys)) return false;
    SendMessageW(hwnd, WM_KEYDOWN, VK_TAB, 1);
    SendMessageW(hwnd, WM_KEYUP, VK_TAB, 1);
    return SetKeyboardState(original) && frame(win);
}

static void exercise(gpui_window_t *win, fixture_t *f) {
    HWND hwnd = nullptr;
    EnumThreadWindows(GetCurrentThreadId(), find_window, (LPARAM)&hwnd);
    TEST_ASSERT(hwnd && frame(win) && focused(win, ACCOUNT_EMAIL));

    SendMessageW(hwnd, WM_SIZE, SIZE_MINIMIZED, 0);
    bool rendered = true;
    TEST_ASSERT(gpui_window_step_frame(win, 0, &rendered) == GPUI_OK && !rendered);
    for (int i = 0; i < 600; ++i)
        SendMessageW(hwnd, WM_SIZE, SIZE_RESTORED, MAKELPARAM(359 + i % 2, 600));
    TEST_ASSERT(frame(win) && focused(win, ACCOUNT_EMAIL));
    TEST_ASSERT(reverse_tab(hwnd, win) && focused(win, ACCOUNT_SUBMIT));
    TEST_ASSERT(key(hwnd, win, VK_TAB) && focused(win, ACCOUNT_EMAIL));

    BYTE original[256], shortcut[256];
    TEST_ASSERT(GetKeyboardState(original));
    memcpy(shortcut, original, sizeof(shortcut));
    shortcut[VK_CONTROL] = 0x80;
    TEST_ASSERT(SetKeyboardState(shortcut));
    SendMessageW(hwnd, WM_CHAR, ' ', 1);
    TEST_ASSERT(SetKeyboardState(original));
    SendMessageW(hwnd, WM_CHAR, 127, 1);
    SendMessageW(hwnd, WM_CHAR, 159, 1);
    TEST_ASSERT(gpui_window_step_frame(win, 0, nullptr) == GPUI_OK && !f->text_events);

    /* U+1F600 arrives in two UTF-16 messages, possibly in different polls. */
    SendMessageW(hwnd, WM_CHAR, 0xd83d, 1);
    TEST_ASSERT(gpui_window_step_frame(win, 0, nullptr) == GPUI_OK && !f->text_events);
    SendMessageW(hwnd, WM_CHAR, 0xde00, 1);
    TEST_ASSERT(frame(win) && f->text_events == 1 && f->pairs == 1);
    TEST_ASSERT(!f->account.email[0]); /* The portable font does not include emoji. */

    const gpui_a11y_node_t *button = gpui_window_agent_find(win, ACCOUNT_SUBMIT);
    uint32_t width;
    gpui_window_get_size(win, &width, nullptr, nullptr);
    TEST_ASSERT(button && button->bounds.x + button->bounds.w <= (float)width);
    LPARAM point = MAKELPARAM((int)button->bounds.x + 5, (int)button->bounds.y + 5);
    SendMessageW(hwnd, WM_LBUTTONDOWN, MK_LBUTTON, point);
    TEST_ASSERT(frame(win) && f->account.pressed == ACCOUNT_SUBMIT);
    TEST_ASSERT(GetCapture() == hwnd && ReleaseCapture());
    SendMessageW(hwnd, WM_LBUTTONUP, 0, point);
    TEST_ASSERT(frame(win) && !f->account.pressed && !f->account.email_error);
    SendMessageW(hwnd, WM_LBUTTONDOWN, MK_LBUTTON, point);
    TEST_ASSERT(frame(win) && f->account.pressed == ACCOUNT_SUBMIT);
    f->lost_focus = f->gained_focus = false;
    SendMessageW(hwnd, WM_CHAR, 0xd83d, 1);
    SendMessageW(hwnd, WM_KILLFOCUS, 0, 0);
    SendMessageW(hwnd, WM_SETFOCUS, 0, 0);
    SendMessageW(hwnd, WM_CHAR, 0xde00, 1);
    SendMessageW(hwnd, WM_LBUTTONUP, 0, point);
    TEST_ASSERT(frame(win) && f->lost_focus && f->gained_focus && !f->account.pressed);
    TEST_ASSERT(f->text_events == 1 && !gpui_window_agent_find(win, ACCOUNT_EMAIL_ERROR));

    gpui_window_set_focus(win, ACCOUNT_EMAIL);
    SendMessageW(hwnd, WM_CHAR, 0x131, 1);
    TEST_ASSERT(frame(win) && !strcmp(f->account.email, "\xc4\xb1"));
    TEST_ASSERT(key(hwnd, win, VK_BACK) && !f->account.email[0]);

    /* Releasing capture on an ordinary click must still allow submission. */
    SendMessageW(hwnd, WM_LBUTTONDOWN, MK_LBUTTON, point);
    SendMessageW(hwnd, WM_LBUTTONUP, 0, point);
    TEST_ASSERT(frame(win) && focused(win, ACCOUNT_EMAIL));
    TEST_ASSERT(gpui_window_agent_find(win, ACCOUNT_EMAIL_ERROR));
    TEST_ASSERT(gpui_window_agent_find(win, ACCOUNT_PASSWORD_ERROR));
    for (size_t i = 0; i < sizeof(address) - 1; ++i)
        SendMessageW(hwnd, WM_CHAR, (WPARAM)address[i], 1);
    TEST_ASSERT(frame(win) && !strcmp(f->account.email, address));
    TEST_ASSERT(!gpui_window_agent_find(win, ACCOUNT_EMAIL_ERROR));
    TEST_ASSERT(gpui_window_agent_find(win, ACCOUNT_PASSWORD_ERROR));
    TEST_ASSERT(key(hwnd, win, VK_TAB) && focused(win, ACCOUNT_PASSWORD));

    /* A physical-space message pair must translate to exactly one edit.
     * Backspace's generated control WM_CHAR must not undo the deletion. */
    unsigned before = f->text_events;
    TEST_ASSERT(key(hwnd, win, VK_SPACE) && f->account.password_length == 1);
    TEST_ASSERT(f->text_events == before + 1);
    TEST_ASSERT(key(hwnd, win, VK_BACK) && !f->account.password_length);
    TEST_ASSERT(f->text_events == before + 1);
    SendMessageW(hwnd, WM_CHAR, 0x15f, 8);
    TEST_ASSERT(frame(win) && f->account.password_length == 8);
    TEST_ASSERT(key(hwnd, win, VK_BACK) && f->account.password_length == 7);
    TEST_ASSERT(key(hwnd, win, VK_TAB) && focused(win, ACCOUNT_SUBMIT));
    TEST_ASSERT(key(hwnd, win, VK_RETURN) && focused(win, ACCOUNT_PASSWORD));
    TEST_ASSERT(gpui_window_agent_find(win, ACCOUNT_PASSWORD_ERROR));
    TEST_ASSERT(!gpui_window_agent_find(win, ACCOUNT_SUCCESS));
    SendMessageW(hwnd, WM_CHAR, 'x', 1);
    TEST_ASSERT(key(hwnd, win, VK_RETURN) && focused(win, ACCOUNT_SUBMIT));
    TEST_ASSERT(gpui_window_agent_find(win, ACCOUNT_SUCCESS) && !f->account.password_length);
    TEST_ASSERT(!gpui_window_agent_find(win, ACCOUNT_EMAIL_ERROR));
    TEST_ASSERT(!gpui_window_agent_find(win, ACCOUNT_PASSWORD_ERROR));
    TEST_ASSERT(!f->control_text && !f->closes);
    /* A second close before the next poll must not trigger a second callback. */
    SendMessageW(hwnd, WM_CLOSE, 0, 0);
    TEST_ASSERT(PostMessageW(hwnd, WM_CLOSE, 0, 0) && frame(win) && f->closes == 1);
}

static void overflow(gpui_window_t *win, fixture_t *f) {
    HWND hwnd = nullptr;
    EnumThreadWindows(GetCurrentThreadId(), find_window, (LPARAM)&hwnd);
    TEST_ASSERT(hwnd && frame(win));
    SendMessageW(hwnd, WM_CHAR, 'x', 513);
    SendMessageW(hwnd, WM_KEYDOWN, VK_RETURN, 1);
    TEST_ASSERT(gpui_window_step_frame(win, 0, nullptr) == GPUI_ERR_IO);
    TEST_ASSERT(!f->text_events && !f->account.email_error && !f->account.password_error);
}

static void account_win32(void) {
    gpui_app_t *app = gpui_app_create(nullptr);
    TEST_ASSERT(app);
    gpui_window_desc_t desc = {.title = title, .width = 360, .height = 600,
        .scale_factor = 1, .target_hz = 60, .platform = GPUI_PLATFORM_WIN32};
    gpui_window_t *win = gpui_window_create(app, &desc);
    TEST_ASSERT(win && gpui_window_platform_kind(win) == GPUI_PLATFORM_WIN32);
    fixture_t f = {0};
    account_init(&f.account);
    gpui_window_set_render_cb(win, paint, &f.account);
    gpui_window_set_event_handler(win, handle, &f);
    exercise(win, &f);
    gpui_window_destroy(win);
    win = gpui_window_create(app, &desc);
    TEST_ASSERT(win && gpui_window_platform_kind(win) == GPUI_PLATFORM_WIN32);
    f = (fixture_t){0};
    account_init(&f.account);
    gpui_window_set_render_cb(win, paint, &f.account);
    gpui_window_set_event_handler(win, handle, &f);
    overflow(win, &f);
    gpui_window_destroy(win);
    gpui_app_destroy(app);
}

/* Measure synchronous input dispatch through GDI submission. Screen scanout
 * and the demo host's sleep interval are outside the timed region. */
static void sample_tabs(uint32_t width, uint32_t height) {
    gpui_app_t *app = gpui_app_create(nullptr);
    TEST_ASSERT(app);
    gpui_window_t *win = gpui_window_create(app, &(gpui_window_desc_t){
        .title = title, .width = width, .height = height, .scale_factor = 1,
        .target_hz = 60, .platform = GPUI_PLATFORM_WIN32});
    TEST_ASSERT(win && gpui_window_platform_kind(win) == GPUI_PLATFORM_WIN32);
    fixture_t f = {0};
    account_init(&f.account);
    gpui_window_set_render_cb(win, paint, &f.account);
    gpui_window_set_event_handler(win, handle, &f);
    HWND hwnd = nullptr;
    EnumThreadWindows(GetCurrentThreadId(), find_window, (LPARAM)&hwnd);
    TEST_ASSERT(hwnd && frame(win) && focused(win, ACCOUNT_EMAIL));
    uint64_t samples[102];
    for (unsigned i = 0; i < 114; ++i) {
        uint64_t start = gpui_time_now_ns();
        bool ok = key(hwnd, win, VK_TAB);
        uint64_t delta = gpui_time_now_ns() - start;
        TEST_ASSERT(ok && focused(win, ACCOUNT_EMAIL + (i + 1) % 3) && !f.text_events);
        if (i >= 12) samples[i - 12] = delta;
    }
    printf("{\"width\":%u,\"height\":%u,\"warmups\":12,\"tab_to_gdi_ns\":[", width, height);
    for (unsigned i = 0; i < 102; ++i)
        printf("%s%llu", i ? "," : "", (unsigned long long)samples[i]);
    printf("]}");
    gpui_window_destroy(win);
    gpui_app_destroy(app);
}

int main(int argc, char **argv) {
    if (argc == 2 && !strcmp(argv[1], "--bench")) {
        printf("[");
        sample_tabs(390, 640);
        printf(",");
        sample_tabs(1120, 760);
        puts("]");
        return g_test_failed ? 1 : 0;
    }
    if (argc == 2 && !strcmp(argv[1], "--capture")) {
        RUN_TEST(capture_account);
    } else if (argc == 2 && !strcmp(argv[1], "--repaint")) {
        RUN_TEST(repaint_win32);
    } else {
        RUN_TEST(account_win32);
    }
    TEST_SUMMARY();
}
