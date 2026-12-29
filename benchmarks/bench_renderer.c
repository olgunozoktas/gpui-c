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

static void bench_glyph_render(uint32_t w, uint32_t h, uint32_t num_glyphs, uint8_t text_alpha, const char *label) {
    gpui_arena_t arena;
    (void)gpui_arena_init(&arena, 16U * 1024U * 1024U, 4U * 1024U * 1024U);
    gpui_debug_allocator_t *dbg = gpui_debug_allocator_create(0U);
    gpui_renderer_t *rend = gpui_renderer_create(GPUI_BACKEND_SOFTWARE_SIMD, w, h, gpui_debug_allocator_as_base(dbg));

    const uint32_t aw = 256U, ah = 256U;
    uint8_t *atlas = (uint8_t *)calloc((size_t)aw * ah, 1U);
    /* Populate realistic 12x18 anti-aliased glyph cells: ~35% empty, ~35% AA edge, ~30% solid interior */
    for (uint32_t gy = 0U; gy < 12U; ++gy) {
        for (uint32_t gx = 0U; gx < 16U; ++gx) {
            uint32_t ox = gx * 12U;
            uint32_t oy = gy * 18U;
            for (uint32_t y = 0U; y < 18U; ++y) {
                for (uint32_t x = 0U; x < 12U; ++x) {
                    uint8_t v = 0U;
                    if (y >= 2U && y <= 15U && x >= 1U && x <= 10U) {
                        bool stem = (x >= 2U && x <= 4U) || (x >= 8U && x <= 9U) || (y >= 7U && y <= 9U);
                        bool edge = (x == 1U || x == 5U || x == 7U || x == 10U || y == 2U || y == 15U);
                        if (stem) { v = 255U; }
                        else if (edge) { v = (uint8_t)(48U + ((x * 29U + y * 17U + gx * 13U) % 180U)); }
                    }
                    atlas[(oy + y) * aw + (ox + x)] = v;
                }
            }
        }
    }

    const size_t RUNS = 60U;
    double samples[60];
    uint32_t bg = gpui_rgba8(18U, 20U, 26U, 255U);
    uint32_t fg = gpui_rgba8(226U, 232U, 240U, text_alpha);

    for (size_t r = 0U; r < RUNS + 5U; ++r) {
        gpui_arena_reset(&arena);
        gpui_scene_t scene;
        (void)gpui_scene_begin(&scene, &arena, (float)w, (float)h, 64U, num_glyphs + 64U);
        uint32_t cols = (w - 32U) / 10U;
        for (uint32_t i = 0U; i < num_glyphs; ++i) {
            uint32_t col = i % cols;
            uint32_t row = (i / cols) % ((h - 32U) / 20U);
            uint32_t gid = i & 127U;
            gpui_mono_sprite_t sp = {
                .bounds = {
                    .x = 16.0f + (float)(col * 10U),
                    .y = 16.0f + (float)(row * 20U),
                    .w = 12.0f,
                    .h = 18.0f,
                },
                .atlas_x = (uint16_t)((gid % 16U) * 12U),
                .atlas_y = (uint16_t)((gid / 16U) * 18U),
                .atlas_w = 12U,
                .atlas_h = 18U,
                .color_rgba = fg,
            };
            (void)gpui_scene_push_mono_sprite(&scene, &sp);
        }
        gpui_scene_finish(&scene);

        if (r == 5U) {
            gpui_debug_allocator_reset_frame_counters(dbg);
        }
        uint64_t t0 = gpui_time_now_ns();
        (void)gpui_renderer_render(rend, &scene, bg, atlas, aw, ah);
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

    free(atlas);
    gpui_renderer_destroy(rend);
    gpui_debug_allocator_destroy(dbg);
    gpui_arena_destroy(&arena);
}

static void bench_rounded_shadow_render(uint32_t w, uint32_t h, uint32_t num_cards, const char *label) {
    gpui_arena_t arena;
    (void)gpui_arena_init(&arena, 16U * 1024U * 1024U, 4U * 1024U * 1024U);
    gpui_debug_allocator_t *dbg = gpui_debug_allocator_create(0U);
    gpui_renderer_t *rend = gpui_renderer_create(GPUI_BACKEND_SOFTWARE_SIMD, w, h, gpui_debug_allocator_as_base(dbg));

    const size_t RUNS = 60U;
    double samples[60];
    uint32_t bg = gpui_rgba8(15U, 23U, 42U, 255U);

    for (size_t r = 0U; r < RUNS + 5U; ++r) {
        gpui_arena_reset(&arena);
        gpui_scene_t scene;
        (void)gpui_scene_begin(&scene, &arena, (float)w, (float)h, num_cards * 2U + 64U, 64U);
        for (uint32_t i = 0U; i < num_cards; ++i) {
            float x = 16.0f + (float)((i * 53U) % (w - 140U));
            float y = 16.0f + (float)((i * 37U) % (h - 92U));
            gpui_shadow_t sh = {
                .bounds = { x, y, 112.0f, 64.0f },
                .color_rgba = gpui_rgba8(0U, 0U, 0U, 96U),
                .corner_radius = 14.0f,
                .blur_radius = 14.0f,
                .offset_x = 0.0f,
                .offset_y = 6.0f,
            };
            (void)gpui_scene_push_shadow(&scene, &sh);
            gpui_quad_t q = {
                .bounds = { x, y, 112.0f, 64.0f },
                .bg_rgba = gpui_rgba8(30U, 41U, 59U, 235U),
                .border_rgba = gpui_rgba8(56U, 189U, 248U, 180U),
                .corner_radius = 14.0f,
                .border_width = 1.5f,
            };
            (void)gpui_scene_push_quad(&scene, &q);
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
    bench_glyph_render(1920U, 1080U, 12000U, 255U, "Render 1080p 12K glyphs opaque (FULL)");
    bench_glyph_render(1920U, 1080U, 12000U, 192U, "Render 1080p 12K glyphs alpha (FULL)");
    bench_rounded_shadow_render(1920U, 1080U, 1500U, "Render 1080p 1.5K rounded+shadow (FULL)");
    return 0;
}
