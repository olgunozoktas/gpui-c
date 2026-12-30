/* Portable iOS account adapter on a headless window. Timings include state
 * checks and exclude UIKit, the software keyboard and frame presentation. */
#include "../ports/ios/ios_account.h"
#include <stdio.h>
#include <string.h>

enum { PAIRS = 2048, WARMUP = 10, SAMPLES = 101 };

static bool measure(ios_account_t *host, gpui_window_t *win, bool focus) {
    const uint16_t units[] = {0x015f};
    printf("{\"case\":\"%s\",\"pairs\":%d,\"warmup\":%d,\"batch_ns\":[",
           focus ? "focus" : "edit", PAIRS, WARMUP);
    for (int n = -WARMUP; n < SAMPLES; ++n) {
        uint64_t start = gpui_time_now_ns();
        for (int i = 0; i < PAIRS; ++i) {
            if (focus) {
                if (!ios_account_return(host, win, ACCOUNT_EMAIL) ||
                    gpui_window_focused_id(win) != ACCOUNT_PASSWORD ||
                    !ios_account_click(host, win, ACCOUNT_EMAIL) ||
                    gpui_window_focused_id(win) != ACCOUNT_EMAIL) return false;
            } else {
                if (!ios_account_insert(host, win, ACCOUNT_EMAIL, units, 1) ||
                    strcmp(host->form.email, "\xc5\x9f") ||
                    !ios_account_delete(host, win, ACCOUNT_EMAIL) ||
                    host->form.email[0]) return false;
            }
        }
        uint64_t elapsed = gpui_time_now_ns() - start;
        if (n >= 0) printf("%s%llu", n ? "," : "", (unsigned long long)elapsed);
    }
    printf("]}");
    return true;
}

int main(void) {
    gpui_app_t *app = gpui_app_create(nullptr);
    if (!app) return 1;
    gpui_window_t *win = gpui_window_create(app, &(gpui_window_desc_t){
        .platform=GPUI_PLATFORM_HEADLESS, .width=780, .height=480, .scale_factor=2, .target_hz=60});
    int result = 1;
    if (win) {
        ios_account_t host = {0};
        account_init(&host.form);
        gpui_window_set_render_cb(win, ios_account_paint, &host);
        bool rendered = false;
        if (gpui_window_step_frame(win, 0, &rendered) == GPUI_OK && rendered &&
            ios_account_publish(&host, win) && ios_account_click(&host, win, ACCOUNT_EMAIL) &&
            gpui_window_focused_id(win) == ACCOUNT_EMAIL) {
            printf("[");
            if (measure(&host, win, false)) {
                printf(",");
                if (measure(&host, win, true)) result = 0;
            }
            puts("]");
        }
        gpui_window_destroy(win);
    }
    gpui_app_destroy(app);
    return result;
}
