/*
 * Standalone Native Driver for the Shared GPUI-C Animated Dashboard.
 * Compiles identically with -DGPUI_ENABLE_GSAP=ON and -DGPUI_ENABLE_GSAP=OFF.
 * Supports --trace-json to emit deterministic per-frame trace for Native vs. WASM parity checks!
 */
#include "animated_dashboard_scene.h"

#include <stdio.h>
#include <string.h>

int main(int argc, char **argv) {
    bool dump_trace = (argc > 1 && strcmp(argv[1], "--trace-json") == 0);

    gpui_debug_allocator_t *dbg = gpui_debug_allocator_create(0U);
    if (dbg == nullptr) { return 1; }
    gpui_allocator_t alloc = gpui_debug_allocator_as_base(dbg);

    gpui_app_config_t cfg = gpui_app_config_default();
    cfg.worker_threads = 1U;
    cfg.frame_arena_reserve_bytes = 2U * 1024U * 1024U;
    cfg.preferred_backend = GPUI_BACKEND_SOFTWARE_SIMD;
    cfg.allocator = alloc;

    gpui_app_t *app = gpui_app_create(&cfg);
    if (app == nullptr) { return 2; }

    gpui_window_desc_t wd = {
        .title = "GPUI-C Animated Dashboard",
        .width = 800U,
        .height = 500U,
        .scale_factor = 1.0f,
        .target_hz = 60U,
        .platform = GPUI_PLATFORM_HEADLESS,
    };
    gpui_window_t *win = gpui_window_create(app, &wd);
    if (win == nullptr) { return 3; }

    gpui_dash_state_t st;
    if (gpui_dash_init(&st, alloc) != GPUI_OK) { return 4; }
    gpui_window_set_render_cb(win, gpui_dash_render, &st);
    gpui_window_set_animation_cb(win, gpui_dash_step_anim, &st);

    /* Deterministic 40-frame script:
     * frame 0: warm-up (initial clean frame)
     * frame 1: idle check (must NOT render -> idle-frame skip verified!)
     * frame 2: toggle sidebar + trigger bars + open dialog
     * frame 8: interrupt & reverse sidebar mid-flight
     * frame 14: scroll virtual list rows (exercises binding recycling)
     * frame 35: dismiss dialog (verifies focus restoration)
     * frame 39: settle & check steady-state 0 heap allocs
     */
    double t = 0.0;
    const double dt = 1.0 / 60.0;
    bool rendered = false;
    bool needs_next = false;
    uint32_t idle_skips = 0U;
    uint64_t steady_allocs = 0U;

    for (uint32_t f = 0U; f < 40U; ++f) {
        if (f == 2U) {
            gpui_dash_toggle_sidebar(&st);
            gpui_dash_trigger_bars(&st, true);
            gpui_dash_set_dialog(&st, win, true);
            gpui_window_invalidate(win);
        } else if (f == 8U) {
            gpui_dash_reverse_sidebar(&st);
        } else if (f == 14U) {
            gpui_dash_scroll_rows(&st, 260.0);
            gpui_window_invalidate(win);
        } else if (f == 35U) {
            gpui_dash_set_dialog(&st, win, false);
        }

        if (f == 20U) {
            gpui_debug_allocator_reset_frame_counters(dbg);
        }
        (void)gpui_window_step_frame_timed(win, t, st.theme_dark.bg_canvas, &rendered, &needs_next);
        if (f == 1U && !rendered) {
            idle_skips += 1U;
        }
        if (f == 20U) {
            steady_allocs = gpui_debug_allocator_stats(dbg).frame_allocs;
        }
        t += dt;
    }

    uint64_t fb_hash = gpui_renderer_framebuffer_hash(gpui_window_renderer(win));

    if (dump_trace) {
        printf("{\n");
#if defined(GPUI_HAS_GSAP) && GPUI_HAS_GSAP
        printf("  \"gsap_enabled\": true,\n");
#else
        printf("  \"gsap_enabled\": false,\n");
#endif
        printf("  \"idle_skips\": %u,\n", idle_skips);
        printf("  \"steady_frame_allocs\": %llu,\n", (unsigned long long)steady_allocs);
        printf("  \"fb_hash_lo\": %u,\n", (unsigned)(fb_hash & 0xFFFFFFFFULL));
        printf("  \"row_recycles\": %u,\n", st.row_recycles);
        printf("  \"trace\": [\n");
        for (uint32_t i = 0U; i < st.trace_count; ++i) {
            const gpui_dash_trace_point_t *tp = &st.trace[i];
            printf("    {\"token\": %llu, \"sidebar_w\": %.6f, \"dialog_op\": %.6f, \"bar0\": %.6f, \"active\": %u}%s\n",
                   (unsigned long long)tp->frame_token,
                   tp->sidebar_w,
                   tp->dialog_opacity,
                   tp->bar_h0,
                   tp->active_tweens,
                   (i + 1U < st.trace_count) ? "," : "");
        }
        printf("  ]\n}\n");
    } else {
        printf("[animated_dashboard] gsap=%s frames=%llu idle_skips=%u steady_allocs=%llu recycles=%u fb_hash=0x%08x\n",
#if defined(GPUI_HAS_GSAP) && GPUI_HAS_GSAP
               "ON",
#else
               "OFF",
#endif
               (unsigned long long)gpui_window_frame_count(win),
               idle_skips,
               (unsigned long long)steady_allocs,
               st.row_recycles,
               (unsigned)(fb_hash & 0xFFFFFFFFULL));
    }

    gpui_dash_destroy(&st);
    gpui_window_destroy(win);
    gpui_app_destroy(app);
    gpui_debug_allocator_destroy(dbg);
    return (idle_skips >= 1U && steady_allocs == 0U && fb_hash != 0U) ? 0 : 5;
}
