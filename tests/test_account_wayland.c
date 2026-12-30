/* Driven only by scripts/test_account_wayland.py in a private compositor.
 * Report transitions, never the contents of input events. */
#define _POSIX_C_SOURCE 200809L
#include "account.h"
#include <stdio.h>
#include <string.h>
#include <time.h>

typedef struct {
    account_t form;
    bool closed;
} fixture_t;

static void paint(gpui_window_t *win, void *ctx) {
    account_paint(ctx, win);
}

static bool handle(gpui_window_t *win, const gpui_event_t *event, void *ctx) {
    fixture_t *f = ctx;
    if (event->kind == GPUI_EVENT_WINDOW_CLOSE) {
        f->closed = true;
        return true;
    }
    return account_event(&f->form, win, event);
}

static const char *transition(account_t *a, uint64_t id, unsigned stage) {
    switch (stage) {
    case 0: if (id == ACCOUNT_EMAIL) return "ready"; break;
    case 1: if (a->email_error && a->password_error && id == ACCOUNT_EMAIL) return "invalid"; break;
    case 2: if (id == ACCOUNT_SUBMIT) return "reverse"; break;
    case 3: if (id == ACCOUNT_EMAIL && strlen(a->email) >= 2) return "repeat"; break;
    case 4: if (id == ACCOUNT_EMAIL && !*a->email) return "cleared"; break;
    case 5: if (id == ACCOUNT_PASSWORD && !strcmp(a->email, "\xc4\xb1\xc5\x9f@b.c") &&
                a->password_length == 1 && a->password_error) return "short";
            break;
    case 6: if (id == ACCOUNT_SUBMIT && a->success && !a->password_length) return "accepted"; break;
    }
    return nullptr;
}

int main(void) {
    gpui_app_t *app = gpui_app_create(nullptr);
    if (!app) return 1;
    gpui_window_t *win = gpui_window_create(app, &(gpui_window_desc_t){
        .title = "GPUI-C Wayland test", .width = 1120, .height = 760,
        .scale_factor = 1, .target_hz = 60, .platform = GPUI_PLATFORM_LINUX_WAYLAND});
    fixture_t f = {0};
    unsigned stage = 0;
    if (win && gpui_window_platform_kind(win) == GPUI_PLATFORM_LINUX_WAYLAND) {
        account_init(&f.form);
        gpui_window_set_render_cb(win, paint, &f.form);
        gpui_window_set_event_handler(win, handle, &f);
        for (unsigned i = 0; i < 2500 && !f.closed; ++i) {
            bool rendered = false;
            if (gpui_window_step_frame(win, gpui_kit_theme_dark().bg_canvas, &rendered) != GPUI_OK) break;
            const char *label = transition(&f.form, gpui_window_focused_id(win), stage);
            if (rendered && label) {
                puts(label);
                fflush(stdout);
                ++stage;
            }
            (void)nanosleep(&(struct timespec){.tv_nsec = 8000000L}, nullptr);
        }
        gpui_window_set_event_handler(win, nullptr, nullptr);
        gpui_window_set_render_cb(win, nullptr, nullptr);
    }
    if (win) gpui_window_destroy(win);
    gpui_app_destroy(app);
    return f.closed && stage == 7 ? 0 : 1;
}
