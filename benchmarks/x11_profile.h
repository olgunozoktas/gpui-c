#include "x11_calls.h"

/* Direct platform control: alternate solid colors, wait for the server, then
 * present the same image again. Keep these timings out of the widget loop. */
static void profile_dense(gpui_window_t *win, Display *d, Window id) {
    static uint32_t pixels[180 * 240];
    const gpui_platform_vtable_t *api = gpui_platform_x11();
    gpui_platform_window_t *window = gpui_window_platform_window(win);
    for (int i = -8; i < 100; ++i) {
        const uint32_t color = i % 2 ? UINT32_C(0xff883311) : UINT32_C(0xff223399);
        for (unsigned j = 0; j < 180 * 240; ++j) pixels[j] = color;
        upload_bytes = 0;
        const uint64_t start = gpui_time_now_ns();
        TEST_ASSERT(api->present_rgba8(window, pixels, 180, 240) == GPUI_OK);
        const uint64_t dense_ns = gpui_time_now_ns() - start;
        TEST_ASSERT(upload_bytes == 180 * 240 * 4 && observed(d, id, color));
        upload_bytes = 0;
        const uint64_t repeat = gpui_time_now_ns();
        TEST_ASSERT(api->present_rgba8(window, pixels, 180, 240) == GPUI_OK);
        const uint64_t repeat_ns = gpui_time_now_ns() - repeat;
        if (i >= 0) printf("x11_control %" PRIu64 " %" PRIu64 " %" PRIu64 "\n",
                           dense_ns, repeat_ns, upload_bytes);
        TEST_ASSERT(observed(d, id, color));
    }
}
