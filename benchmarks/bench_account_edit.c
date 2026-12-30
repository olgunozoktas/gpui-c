/* Isolate the native form handler, excluding event delivery and painting. */
#include "../examples/account.h"
#include <stdio.h>
#include <string.h>

static bool measure(gpui_window_t *win, uint64_t field, const char *input, const char *name) {
    const gpui_event_t back = {.kind=GPUI_EVENT_KEY_DOWN, .text_len=1, .text={'\b'}};
    gpui_event_t append = {.kind=GPUI_EVENT_TEXT_INPUT, .text_len=(uint8_t)strlen(input)};
    memcpy(append.text, input, append.text_len);
    account_t form = {0};
    memset(form.email, 'a', 96);
    gpui_window_set_focus(win, field);
    printf("{\"field\":%llu,\"case\":\"%s\",\"batch_ns\":[", (unsigned long long)field, name);
    for (int r = -10; r < 101; ++r) {
        uint64_t start = gpui_time_now_ns();
        for (int i = 0; i < 4096; ++i) {
            if (!account_event(&form, win, &append) || !account_event(&form, win, &back)) return false;
        }
        uint64_t delta = gpui_time_now_ns() - start;
        if (strlen(form.email) != 96 || form.password_length != 0) return false;
        if (r >= 0) printf("%s%llu", r ? "," : "", (unsigned long long)delta);
    }
    printf("]}");
    return true;
}

int main(int argc, char **argv) {
    bool ascii_only = argc == 2 && !strcmp(argv[1], "--ascii-only");
    if (argc != 1 && !ascii_only) return 2;
    gpui_app_t *app = gpui_app_create(nullptr);
    if (!app) return 1;
    gpui_window_t *win = gpui_window_create(app, &(gpui_window_desc_t){
        .platform=GPUI_PLATFORM_HEADLESS, .width=390, .height=640, .scale_factor=1, .target_hz=60});
    bool ok = win != nullptr;
    printf("[");
    const char *inputs[] = {"x", "\xc5\x9f", "\xe2\x82\xba"};
    const char *names[] = {"ascii", "turkish", "currency"};
    for (unsigned i = 0; ok && i < (ascii_only ? 1U : 3U); ++i) {
        if (i) printf(",");
        ok = measure(win, ACCOUNT_EMAIL, inputs[i], names[i]);
        if (!ok) break;
        printf(",");
        ok = measure(win, ACCOUNT_PASSWORD, inputs[i], names[i]);
    }
    puts("]");
    if (win) gpui_window_destroy(win);
    gpui_app_destroy(app);
    return ok ? 0 : 1;
}
