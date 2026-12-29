#include "gpui/gpui.h"

#include <stdio.h>
#include <unistd.h>
#include <time.h>
#include <inttypes.h>

int main(void) {
    gpui_app_config_t config = gpui_app_config_default();
    gpui_app_t *app = gpui_app_create(&config);
    if (app == nullptr) {
        fputs("GPUI-C app creation failed\n", stderr);
        return 1;
    }
    const gpui_window_desc_t desc = {
        .title = "GPUI Window Probe",
        .width = 640U,
        .height = 480U,
        .scale_factor = 1.0f,
        .target_hz = 60U,
        .platform = GPUI_PLATFORM_LINUX_X11,
    };

    struct timespec start;
    if (timespec_get(&start, TIME_UTC) != TIME_UTC) return 1;
    uint64_t ns = (uint64_t)start.tv_sec * 1000000000ULL + (uint64_t)start.tv_nsec;
    if (printf("START %" PRIu64 "\n", ns) < 0 || fflush(stdout) == EOF) {
        gpui_app_destroy(app);
        return 1;
    }
    gpui_window_t *window = gpui_window_create(app, &desc);
    if (window == nullptr) {
        fputs("GPUI-C window creation failed\n", stderr);
        gpui_app_destroy(app);
        return 1;
    }
    bool rendered = false;
    if (gpui_window_step_frame(window, gpui_rgba8(0,255,255,255), &rendered) != GPUI_OK || !rendered) {
        gpui_app_destroy(app);
        return 1;
    }
    /* The observer requires an actual X11 map, so a headless fallback
       cannot pass. Hold the window until the observer terminates us. */
    for (;;) {
        pause();
    }
}
