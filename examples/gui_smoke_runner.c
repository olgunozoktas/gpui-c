/*
 * Native GUI Smoke & Screenshot Verification Runner (X11 / Wayland / Win32 / macOS / Headless)
 * Opens a real platform window, runs 20 animated frames of the shared Animated Dashboard scene,
 * verifies non-empty RGBA8 framebuffer presentation, and optionally writes a PPM screenshot.
 */
#include "gpui/gpui.h"
#include "animated_dashboard_scene.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void smoke_render_cb(gpui_window_t *win, void *ctx) {
    gpui_dash_render(win, ctx);
}

static void smoke_anim_cb(double dt_sec, uint64_t frame_token, void *ctx, bool *out_changed, bool *out_needs_next) {
    gpui_dash_step_anim(dt_sec, frame_token, ctx, out_changed, out_needs_next);
}

static bool write_ppm(const char *path, const uint32_t *rgba, uint32_t w, uint32_t h) {
    FILE *f = fopen(path, "wb");
    if (f == nullptr) { return false; }
    fprintf(f, "P6\n%u %u\n255\n", w, h);
    for (size_t i = 0U; i < (size_t)w * (size_t)h; ++i) {
        uint32_t p = rgba[i];
        uint8_t rgb[3] = {
            (uint8_t)(p & 0xFFU),
            (uint8_t)((p >> 8U) & 0xFFU),
            (uint8_t)((p >> 16U) & 0xFFU),
        };
        if (fwrite(rgb, 1U, 3U, f) != 3U) {
            fclose(f);
            return false;
        }
    }
    fclose(f);
    return true;
}

int main(int argc, char **argv) {
    gpui_platform_kind_t req = GPUI_PLATFORM_AUTO;
    const char *req_name = "auto";
    const char *ppm_path = nullptr;
    bool require_exact = false;

    for (int i = 1; i < argc; ++i) {
        if (strcmp(argv[i], "--platform") == 0 && i + 1 < argc) {
            req_name = argv[++i];
            if (strcmp(req_name, "wayland") == 0) { req = GPUI_PLATFORM_LINUX_WAYLAND; require_exact = true; }
            else if (strcmp(req_name, "x11") == 0) { req = GPUI_PLATFORM_LINUX_X11; require_exact = true; }
            else if (strcmp(req_name, "win32") == 0) { req = GPUI_PLATFORM_WIN32; require_exact = true; }
            else if (strcmp(req_name, "macos") == 0) { req = GPUI_PLATFORM_MACOS; require_exact = true; }
            else if (strcmp(req_name, "headless") == 0) { req = GPUI_PLATFORM_HEADLESS; }
            else { req = GPUI_PLATFORM_AUTO; }
        } else if (strcmp(argv[i], "--screenshot") == 0 && i + 1 < argc) {
            ppm_path = argv[++i];
        }
    }

    if (require_exact) {
        if (req == GPUI_PLATFORM_LINUX_WAYLAND && !gpui_platform_wayland_available()) {
            fprintf(stderr, "ERROR: Native Wayland requested but WAYLAND_DISPLAY / wl_display_connect unavailable\n");
            return 2;
        }
        if (req == GPUI_PLATFORM_LINUX_X11 && !gpui_platform_x11_available()) {
            fprintf(stderr, "ERROR: Native X11 requested but DISPLAY / XOpenDisplay unavailable\n");
            return 2;
        }
    }

    gpui_debug_allocator_t *dbg = gpui_debug_allocator_create(0U);
    if (dbg == nullptr) { return 3; }
    gpui_allocator_t alloc = gpui_debug_allocator_as_base(dbg);

    gpui_app_config_t acfg = gpui_app_config_default();
    acfg.allocator = alloc;
    gpui_app_t *app = gpui_app_create(&acfg);
    if (app == nullptr) { return 4; }

    gpui_window_desc_t wd = {
        .title = "GPUI-C Native GUI Smoke",
        .width = 800U,
        .height = 500U,
        .scale_factor = 1.0f,
        .target_hz = 60U,
        .platform = req,
    };
    gpui_window_t *win = gpui_window_create(app, &wd);
    if (win == nullptr || (require_exact && gpui_window_platform_kind(win) != req)) {
        fprintf(stderr, "Could not open requested platform %s\n", req_name);
        gpui_app_destroy(app);
        gpui_debug_allocator_destroy(dbg);
        return 5;
    }

    gpui_dash_state_t dash = {0};
    if (gpui_dash_init(&dash, alloc) != GPUI_OK) { return 6; }
    gpui_window_set_render_cb(win, smoke_render_cb, &dash);
    gpui_window_set_animation_cb(win, smoke_anim_cb, &dash);

    double t = 0.0;
    uint32_t rendered_frames = 0U;
    uint32_t idle_skips = 0U;
    for (uint32_t f = 0U; f < 24U; ++f) {
        if (f == 2U) {
            gpui_dash_toggle_sidebar(&dash);
            gpui_dash_trigger_bars(&dash, true);
            gpui_window_invalidate(win);
        } else if (f == 10U) {
            gpui_dash_reverse_sidebar(&dash);
        }
        bool rendered = false, needs = false;
        if (gpui_window_step_frame_timed(win, t, 0xFF0C0E13U, &rendered, &needs) != GPUI_OK) {
            return 7;
        }
        if (rendered) { rendered_frames += 1U; }
        else { idle_skips += 1U; }
        t += 1.0 / 60.0;
    }

    uint32_t fbw = 0U, fbh = 0U;
    const uint32_t *fb = gpui_renderer_framebuffer(gpui_window_renderer(win), &fbw, &fbh);
    uint64_t hash = gpui_renderer_framebuffer_hash(gpui_window_renderer(win));
    size_t non_bg = 0U;
    if (fb != nullptr) {
        for (size_t i = 0U; i < (size_t)fbw * (size_t)fbh; ++i) {
            if (fb[i] != 0xFF0C0E13U && fb[i] != 0U) { non_bg += 1U; }
        }
        if (ppm_path != nullptr) {
            if (!write_ppm(ppm_path, fb, fbw, fbh)) {
                fprintf(stderr, "ERROR: failed writing screenshot %s\n", ppm_path);
                return 8;
            }
        }
    }

    gpui_dash_destroy(&dash);
    gpui_window_destroy(win);
    gpui_app_destroy(app);
    gpui_alloc_stats_t st = gpui_debug_allocator_stats(dbg);
    gpui_debug_allocator_destroy(dbg);

    printf("{\"platform\":\"%s\",\"simd\":\"%s\",\"rendered_frames\":%u,\"idle_skips\":%u,"
           "\"fb_w\":%u,\"fb_h\":%u,\"non_bg_pixels\":%zu,\"fb_hash\":\"0x%08x\",\"live_bytes\":%llu}\n",
           req_name, gpui_simd_get()->name, rendered_frames, idle_skips,
           fbw, fbh, non_bg, (uint32_t)hash, (unsigned long long)st.live_bytes);

    return (rendered_frames >= 10U && non_bg > 5000U && st.live_bytes == 0U) ? 0 : 9;
}
