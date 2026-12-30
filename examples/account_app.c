#if !defined(_WIN32) && !defined(_POSIX_C_SOURCE)
#  define _POSIX_C_SOURCE 200809L
#endif

#include "account.h"

#include <stdio.h>
#include <string.h>
#ifdef _WIN32
#  include <windows.h>
#else
#  include <time.h>
#endif

typedef struct account_host {
    account_t account;
    bool closed;
} account_host_t;

static void paint(gpui_window_t *win, void *ctx) {
    account_paint(ctx, win);
}

static bool handle_event(gpui_window_t *win, const gpui_event_t *event, void *ctx) {
    account_host_t *host = ctx;
    if (event->kind == GPUI_EVENT_WINDOW_CLOSE) {
        host->closed = true;
        return true;
    }
    return !host->closed && account_event(&host->account, win, event);
}

static int run(gpui_window_t *win, bool dark, bool smoke) {
    account_host_t host = {0};
    account_init(&host.account);
    host.account.dark = dark;
    gpui_window_set_render_cb(win, paint, &host.account);
    gpui_window_set_event_handler(win, handle_event, &host);
    uint32_t clear = (dark ? gpui_kit_theme_dark() : gpui_kit_theme_light()).bg_canvas;

    int result = 0;
    unsigned attempts = 0;
    while (!host.closed) {
        bool rendered = false;
        gpui_status_t status = gpui_window_step_frame(win, clear, &rendered);
        if (status != GPUI_OK) {
            fprintf(stderr, "Account frame failed (%s)\n", gpui_status_str(status));
            result = 1;
            break;
        }
        if (smoke && rendered) break;
        if (smoke && ++attempts >= 120U) {
            result = 1;
            break;
        }
        if (host.closed) break;
#ifdef _WIN32
        Sleep(16);
#else
        const struct timespec delay = {.tv_nsec = 16000000L};
        (void)nanosleep(&delay, nullptr);
#endif
    }
    gpui_window_set_event_handler(win, nullptr, nullptr);
    gpui_window_set_render_cb(win, nullptr, nullptr);
    return result;
}

int main(int argc, char **argv) {
    bool dark = true, smoke = false, wayland = false, win32 = false;
    for (int i = 1; i < argc; ++i) {
        if (strcmp(argv[i], "--light") == 0) dark = false;
        else if (strcmp(argv[i], "--smoke") == 0) smoke = true;
        else if (strcmp(argv[i], "--wayland") == 0) wayland = true;
#ifdef _WIN32
        else if (strcmp(argv[i], "--win32") == 0) win32 = true;
#endif
        else {
            fprintf(stderr, "Usage: %s [--light] [--smoke] [--wayland | --win32]\n", argv[0]);
            return 2;
        }
    }

    if (win32 && wayland) return 2;
#if !defined(GPUI_HAS_WAYLAND_XKB)
    if (wayland && !smoke) {
        fputs("Wayland keyboard input requires a build with xkbcommon.\n", stderr);
        return 1;
    }
#endif
    gpui_app_t *app = gpui_app_create(nullptr);
    if (!app) {
        fputs("Could not initialize GPUI.\n", stderr);
        return 1;
    }
    const gpui_window_desc_t desc = {
        .title = "GPUI-C Account",
        .width = 1120U, .height = 760U,
        .scale_factor = 1.0f,
        .target_hz = 60U,
#if defined(__linux__) && !defined(__ANDROID__)
        .platform = wayland ? GPUI_PLATFORM_LINUX_WAYLAND : GPUI_PLATFORM_LINUX_X11,
#else
        .platform = GPUI_PLATFORM_AUTO,
#endif
    };
    gpui_window_t *win = gpui_window_create(app, &desc);
    int result = 1;
    gpui_platform_kind_t kind = win ? gpui_window_platform_kind(win) : GPUI_PLATFORM_HEADLESS;
    if (kind == GPUI_PLATFORM_HEADLESS || (wayland && kind != GPUI_PLATFORM_LINUX_WAYLAND) ||
        (win32 && kind != GPUI_PLATFORM_WIN32) ||
        (!smoke && !wayland && !win32 && kind != GPUI_PLATFORM_LINUX_X11)) {
        fputs("A native display is required. Use X11, --wayland or experimental --win32 on Windows.\n", stderr);
    } else {
        result = run(win, dark, smoke);
    }
    if (win) gpui_window_destroy(win);
    gpui_app_destroy(app);
    return result;
}
