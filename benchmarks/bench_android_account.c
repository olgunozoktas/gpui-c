/* Time the Android host adapter against real headless controls. Excludes JNI
 * and frame presentation. Each input must produce the expected state. */
#include "../ports/android/account_host.h"
#include <stdio.h>
#include <string.h>

static bool measure(android_account_t *host, gpui_window_t *win, bool click) {
    printf("{\"case\":\"%s\",\"pairs\":2048,\"batch_ns\":[", click ? "focus" : "edit");
    for (int n = -10; n < 101; ++n) {
        uint64_t start = gpui_time_now_ns();
        for (unsigned i = 0; i < 2048; ++i) {
            if (click) {
                if (!android_account_click(host, win, ACCOUNT_PASSWORD) ||
                    gpui_window_focused_id(win) != ACCOUNT_PASSWORD ||
                    !android_account_click(host, win, ACCOUNT_EMAIL) ||
                    gpui_window_focused_id(win) != ACCOUNT_EMAIL) return false;
            } else {
                if (!android_account_key(host, win, 0, 0x15f, false) || !host->form.email[0] ||
                    !android_account_key(host, win, 67, 0, false) || host->form.email[0]) return false;
            }
        }
        uint64_t elapsed = gpui_time_now_ns() - start;
        if (n >= 0) printf("%s%llu", n ? "," : "", (unsigned long long)elapsed);
    }
    printf("]}");
    return true;
}

static bool composition(android_account_t *host, gpui_window_t *win) {
    const uint16_t first[] = {'g', 'u'};
    const uint16_t final[] = {'g', 0xfc, 'n'};
    printf("{\"cycles\":2048,\"batch_ns\":[");
    for (int n = -10; n < 101; ++n) {
        uint64_t start = gpui_time_now_ns();
        for (unsigned i = 0; i < 2048; ++i) {
            if (!android_account_replace(host, win, ACCOUNT_EMAIL, 0, first, 2) ||
                !android_account_replace(host, win, ACCOUNT_EMAIL, 2, final, 3) ||
                strcmp(host->form.email, "gün") ||
                !android_account_replace(host, win, ACCOUNT_EMAIL, 3, nullptr, 0) ||
                host->form.email[0]) return false;
        }
        uint64_t elapsed = gpui_time_now_ns() - start;
        if (n >= 0) printf("%s%llu", n ? "," : "", (unsigned long long)elapsed);
    }
    puts("]}");
    return true;
}

int main(int argc, char **argv) {
    bool ime = argc == 2 && !strcmp(argv[1], "--ime");
    if (argc != 1 && !ime) return 2;
    gpui_app_t *app = gpui_app_create(nullptr);
    if (!app) return 1;
    gpui_window_t *win = gpui_window_create(app, &(gpui_window_desc_t){
        .platform=GPUI_PLATFORM_HEADLESS, .width=780, .height=480, .scale_factor=2, .target_hz=60});
    int result = 1;
    if (win) {
        android_account_t host = {0};
        account_init(&host.form);
        gpui_window_set_render_cb(win, android_account_paint, &host);
        bool rendered = false;
        if (!ime) printf("[");
        if (gpui_window_step_frame(win, 0, &rendered) == GPUI_OK && rendered &&
            android_account_publish(&host, win)) {
            if (ime) result = composition(&host, win) ? 0 : 1;
            else if (measure(&host, win, false)) {
                printf(",");
                if (measure(&host, win, true)) result = 0;
            }
        }
        if (!ime) puts("]");
        gpui_window_destroy(win);
    }
    gpui_app_destroy(app);
    return result;
}
