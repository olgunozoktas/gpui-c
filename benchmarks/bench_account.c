#include "../examples/account.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void paint(gpui_window_t *win, void *ctx) {
    account_paint(ctx, win);
}

static bool snapshot(gpui_window_t *win, const char *path) {
    uint32_t w, h;
    const uint32_t *pixels = gpui_renderer_framebuffer(gpui_window_renderer(win), &w, &h);
    if (!pixels) return false;
    FILE *out = fopen(path, "wb");
    if (!out) return false;
    fprintf(out, "P6\n%u %u\n255\n", w, h);
    for (size_t i = 0; i < (size_t)w*h; ++i) {
        uint32_t p = pixels[i];
        uint8_t rgb[] = {(uint8_t)p, (uint8_t)(p >> 8), (uint8_t)(p >> 16)};
        if (fwrite(rgb, 1, 3, out) != 3) {
            fclose(out);
            return false;
        }
    }
    return fclose(out) == 0;
}

int main(int argc, char **argv) {
    if (argc != 3 || (strcmp(argv[1], "compact") && strcmp(argv[1], "desktop"))) {
        fprintf(stderr, "Usage: bench_account compact|desktop output.ppm\n");
        return 2;
    }
    bool compact = !strcmp(argv[1], "compact");
    gpui_window_desc_t desc = {.platform=GPUI_PLATFORM_HEADLESS, .title="Account",
        .scale_factor=1, .width=compact ? 390U : 1120U, .height=compact ? 640U : 760U, .target_hz=60};
    uint64_t start = gpui_time_now_ns();
    account_t form;
    account_init(&form);
    form.dark = !compact;
    gpui_app_t *app = gpui_app_create(nullptr);
    if (!app) return 1;
    gpui_window_t *win = gpui_window_create(app, &desc);
    int status = 1;
    if (!win) goto done;
    gpui_window_set_render_cb(win, paint, &form);
    bool rendered = false;
    if (gpui_window_step_frame(win, 0, &rendered) != GPUI_OK || !rendered) goto done;
    uint64_t startup = gpui_time_now_ns() - start;
    if (compact) {
        gpui_event_t event = {.kind=GPUI_EVENT_KEY_DOWN, .key_code=13};
        (void)account_event(&form, win, &event);
    }
    uint64_t times[101];
    for (int i = -10; i < 101; ++i) {
        gpui_window_invalidate(win);
        start = gpui_time_now_ns();
        if (gpui_window_step_frame(win, 0, &rendered) != GPUI_OK || !rendered) goto done;
        if (i >= 0) times[i] = gpui_time_now_ns() - start;
    }
    if (!gpui_window_agent_find(win, ACCOUNT_EMAIL) ||
        (compact && !gpui_window_agent_find(win, ACCOUNT_PASSWORD_ERROR)) ||
        !snapshot(win, argv[2])) goto done;
    printf("{\"view\":\"%s\",\"startup_ns\":%llu,\"redraw_ns\":[", argv[1], (unsigned long long)startup);
    for (int i = 0; i < 101; ++i) printf("%s%llu", i ? "," : "", (unsigned long long)times[i]);
    puts("]}");
    status = 0;
done:
    if (win) gpui_window_destroy(win);
    gpui_app_destroy(app);
    return status;
}
