#include "gpui/renderer.h"
#include "bench_common.h"

static void bench_scene_render(uint32_t w, uint32_t h, uint32_t num_quads, bool dirty_only, const char *label) {
    gpui_arena_t arena;
    (void)gpui_arena_init(&arena, 16U * 1024U * 1024U, 4U * 1024U * 1024U);
    gpui_debug_allocator_t *dbg = gpui_debug_allocator_create(0U);
    gpui_renderer_t *rend = gpui_renderer_create(GPUI_BACKEND_SOFTWARE_SIMD, w, h, gpui_debug_allocator_as_base(dbg));

    const size_t RUNS = 60U;
    double samples[60];
    uint32_t bg = gpui_rgba8(18U, 20U, 26U, 255U);

    for (size_t r = 0U; r < RUNS + 5U; ++r) {
        gpui_arena_reset(&arena);
        gpui_scene_t scene;
        (void)gpui_scene_begin(&scene, &arena, (float)w, (float)h, num_quads + 64U, 64U);
        for (uint32_t i = 0U; i < num_quads; ++i) {
            gpui_quad_t q = {
                .bounds = {
                    .x = (float)((i * 37U) % (w - 64U)),
                    .y = (float)((i * 29U) % (h - 32U)),
                    .w = 60.0f,
                    .h = 28.0f,
                },
                .bg_rgba = gpui_rgba8(59U, 130U, 246U, 210U),
                .corner_radius = 0.0f,
            };
            (void)gpui_scene_push_quad(&scene, &q);
        }
        if (dirty_only) {
            gpui_scene_add_dirty_rect(&scene, (gpui_rect_f_t){64.0f, 64.0f, 128.0f, 128.0f});
        }
        gpui_scene_finish(&scene);

        if (r == 5U) {
            gpui_debug_allocator_reset_frame_counters(dbg);
        }
        uint64_t t0 = gpui_time_now_ns();
        (void)gpui_renderer_render(rend, &scene, bg, nullptr, 0U, 0U);
        uint64_t t1 = gpui_time_now_ns();
        if (r >= 5U) {
            samples[r - 5U] = (double)(t1 - t0) / 1e3;
        }
        bench_do_not_optimize_u64(gpui_renderer_stats(rend).last_pixels_shaded);
    }

    bench_print(label, bench_compute_stats(samples, RUNS));
    gpui_alloc_stats_t as = gpui_debug_allocator_stats(dbg);
    if (as.frame_allocs != 0U) {
        fprintf(stderr, "WARNING: steady-state frame_allocs=%llu\n", (unsigned long long)as.frame_allocs);
    }

    gpui_renderer_destroy(rend);
    gpui_debug_allocator_destroy(dbg);
    gpui_arena_destroy(&arena);
}

int main(void) {
    bench_scene_render(1920U, 1080U, 1000U, false, "Render 1080p 1K quads (FULL)");
    bench_scene_render(1920U, 1080U, 1000U, true,  "Render 1080p 1K quads (DIRTY 128x128)");
    bench_scene_render(1920U, 1080U, 10000U, false, "Render 1080p 10K quads (FULL)");
    bench_scene_render(3840U, 2160U, 1000U, true,  "Render 4K 1K quads (DIRTY 128x128)");
    return 0;
}
