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

    while (!host.closed) {
        bool rendered = false;
        gpui_status_t status = gpui_window_step_frame(win, clear, &rendered);
        if (status != GPUI_OK) {
            fprintf(stderr, "Account frame failed (%s)\n", gpui_status_str(status));
            return 1;
        }
        if (smoke) return rendered ? 0 : 1;
        if (host.closed) break;
#ifdef _WIN32
        Sleep(16);
#else
        const struct timespec delay = {.tv_nsec = 16000000L};
        (void)nanosleep(&delay, nullptr);
#endif
    }
    return 0;
}

int main(int argc, char **argv) {
    bool dark = true, smoke = false;
    for (int i = 1; i < argc; ++i) {
        if (strcmp(argv[i], "--light") == 0) dark = false;
        else if (strcmp(argv[i], "--smoke") == 0) smoke = true;
        else {
            fprintf(stderr, "Usage: %s [--light] [--smoke]\n", argv[0]);
            return 2;
        }
    }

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
        /* The Wayland adapter does not yet deliver text input. */
        .platform = GPUI_PLATFORM_LINUX_X11,
#else
        .platform = GPUI_PLATFORM_AUTO,
#endif
    };
    gpui_window_t *win = gpui_window_create(app, &desc);
    int result = 1;
    if (!win || gpui_window_platform_kind(win) == GPUI_PLATFORM_HEADLESS ||
        (!smoke && gpui_window_platform_kind(win) != GPUI_PLATFORM_LINUX_X11)) {
        fputs("A native display is required. Interactive input currently requires X11.\n", stderr);
    } else {
        result = run(win, dark, smoke);
    }
    if (win) gpui_window_destroy(win);
    gpui_app_destroy(app);
    return result;
}
