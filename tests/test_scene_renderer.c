#include "gpui/renderer.h"
#include "gpui/scene.h"
#include "simd/simd_internal.h"
#include "test_framework.h"

static void test_scene_culling_and_spatial_hit_test(void) {
    gpui_arena_t arena;
    TEST_ASSERT(gpui_arena_init(&arena, 2U * 1024U * 1024U, 65536U) == GPUI_OK);

    gpui_scene_t scene;
    TEST_ASSERT(gpui_scene_begin(&scene, &arena, 800.0f, 600.0f, 1024U, 1024U) == GPUI_OK);

    gpui_quad_t vis = {.bounds = {10.0f, 10.0f, 100.0f, 100.0f}, .bg_rgba = gpui_rgba8(255U, 0U, 0U, 255U)};
    gpui_quad_t offscreen = {.bounds = {900.0f, 10.0f, 100.0f, 100.0f}, .bg_rgba = gpui_rgba8(0U, 255U, 0U, 255U)};
    TEST_ASSERT(gpui_scene_push_quad(&scene, &vis) == GPUI_OK);
    TEST_ASSERT(gpui_scene_push_quad(&scene, &offscreen) == GPUI_OK);
    TEST_ASSERT_EQ_U64(scene.quad_count, 1U);
    TEST_ASSERT_EQ_U64(scene.culled_count, 1U);

    TEST_ASSERT(gpui_scene_push_hitbox(&scene, 101ULL, (gpui_rect_f_t){50.0f, 50.0f, 200.0f, 200.0f}, false) == GPUI_OK);
    TEST_ASSERT(gpui_scene_push_hitbox(&scene, 202ULL, (gpui_rect_f_t){80.0f, 80.0f, 100.0f, 100.0f}, true) == GPUI_OK);

    gpui_spatial_index_t *idx = gpui_spatial_build(&arena, scene.hitboxes, scene.hitbox_count, scene.viewport);
    TEST_ASSERT(idx != nullptr);

    uint64_t hits[4] = {0};
    /* Overlapping region: opaque topmost 202 stops propagation */
    uint32_t n = gpui_spatial_hit_test(idx, 100.0f, 100.0f, hits, 4U);
    TEST_ASSERT_EQ_U64(n, 1U);
    TEST_ASSERT_EQ_U64(hits[0], 202ULL);

    /* Non-overlapping region of 101 */
    n = gpui_spatial_hit_test(idx, 60.0f, 60.0f, hits, 4U);
    TEST_ASSERT_EQ_U64(n, 1U);
    TEST_ASSERT_EQ_U64(hits[0], 101ULL);

    gpui_arena_destroy(&arena);
}

static void test_dirty_rect_bit_exact_and_device_loss(void) {
    gpui_debug_allocator_t *dbg = gpui_debug_allocator_create(0U);
    gpui_allocator_t a = gpui_debug_allocator_as_base(dbg);
    gpui_arena_t arena;
    TEST_ASSERT(gpui_arena_init(&arena, 2U * 1024U * 1024U, 65536U) == GPUI_OK);

    gpui_renderer_t *r_full = gpui_renderer_create(GPUI_BACKEND_SOFTWARE_SIMD, 320U, 240U, a);
    gpui_renderer_t *r_dirty = gpui_renderer_create(GPUI_BACKEND_SOFTWARE_SIMD, 320U, 240U, a);
    TEST_ASSERT(r_full != nullptr && r_dirty != nullptr);

    gpui_scene_t scene;
    uint32_t bg = gpui_rgba8(20U, 24U, 34U, 255U);

    /* Frame 1: full draw identical on both */
    TEST_ASSERT(gpui_scene_begin(&scene, &arena, 320.0f, 240.0f, 128U, 128U) == GPUI_OK);
    gpui_shadow_t sh = {.bounds = {20.0f, 20.0f, 120.0f, 80.0f}, .color_rgba = gpui_rgba8(0U, 0U, 0U, 120U), .corner_radius = 8.0f, .blur_radius = 10.0f, .offset_y = 4.0f};
    gpui_quad_t q1 = {.bounds = {20.0f, 20.0f, 120.0f, 80.0f}, .bg_rgba = gpui_rgba8(59U, 130U, 246U, 255U), .border_rgba = gpui_rgba8(255U, 255U, 255U, 255U), .corner_radius = 8.0f, .border_width = 1.5f};
    gpui_quad_t q2 = {.bounds = {200.0f, 140.0f, 90.0f, 60.0f}, .bg_rgba = gpui_rgba8(34U, 197U, 94U, 200U), .corner_radius = 6.0f};
    TEST_ASSERT(gpui_scene_push_shadow(&scene, &sh) == GPUI_OK);
    TEST_ASSERT(gpui_scene_push_quad(&scene, &q1) == GPUI_OK);
    TEST_ASSERT(gpui_scene_push_quad(&scene, &q2) == GPUI_OK);
    gpui_scene_finish(&scene);

    TEST_ASSERT(gpui_renderer_render(r_full, &scene, bg, nullptr, 0U, 0U) == GPUI_OK);
    TEST_ASSERT(gpui_renderer_render(r_dirty, &scene, bg, nullptr, 0U, 0U) == GPUI_OK);

    /* Frame 2: mutate q2 color only, render full on r_full vs dirty-rect on r_dirty */
    gpui_arena_reset(&arena);
    TEST_ASSERT(gpui_scene_begin(&scene, &arena, 320.0f, 240.0f, 128U, 128U) == GPUI_OK);
    q2.bg_rgba = gpui_rgba8(239U, 68U, 68U, 220U);
    TEST_ASSERT(gpui_scene_push_shadow(&scene, &sh) == GPUI_OK);
    TEST_ASSERT(gpui_scene_push_quad(&scene, &q1) == GPUI_OK);
    TEST_ASSERT(gpui_scene_push_quad(&scene, &q2) == GPUI_OK);
    gpui_scene_finish(&scene);
    TEST_ASSERT(gpui_renderer_render(r_full, &scene, bg, nullptr, 0U, 0U) == GPUI_OK);

    gpui_scene_add_dirty_rect(&scene, q2.bounds);
    TEST_ASSERT(gpui_renderer_render(r_dirty, &scene, bg, nullptr, 0U, 0U) == GPUI_OK);
    TEST_ASSERT(gpui_renderer_stats(r_dirty).last_tiles_skipped > 0U);

    uint32_t w = 0U, h = 0U;
    const uint32_t *full = gpui_renderer_framebuffer(r_full, &w, &h);
    uint64_t diff = gpui_framebuffer_diff(
        full,
        gpui_renderer_framebuffer(r_dirty, nullptr, nullptr),
        w, h, 0U);
    TEST_ASSERT_EQ_U64(diff, 0U); /* Bit-exact match between full redraw & partial dirty-rect redraw! */

    /* Device loss & recovery test (matches FrameSyncGpuLifecycle.tla) */
    TEST_ASSERT(gpui_renderer_simulate_device_loss(r_full) == GPUI_OK);
    TEST_ASSERT(gpui_renderer_render(r_full, &scene, bg, nullptr, 0U, 0U) == GPUI_ERR_DEVICE_LOST);
    TEST_ASSERT(gpui_renderer_recover_device(r_full) == GPUI_OK);
    TEST_ASSERT(gpui_renderer_render(r_full, &scene, bg, nullptr, 0U, 0U) == GPUI_OK);

    /* Golden PNG export test */
    TEST_ASSERT(gpui_renderer_save_png(r_full, "/tmp/gpui_c_test_golden.png") == GPUI_OK);

    gpui_renderer_destroy(r_full);
    gpui_renderer_destroy(r_dirty);
    gpui_arena_destroy(&arena);
    TEST_ASSERT_EQ_U64(gpui_debug_allocator_stats(dbg).live_allocs, 0U);
    gpui_debug_allocator_destroy(dbg);
}

static void test_rounded_quad_spans_match_transposed_edges(void) {
    gpui_debug_allocator_t *dbg = gpui_debug_allocator_create(0U);
    gpui_renderer_t *r = gpui_renderer_create(GPUI_BACKEND_SOFTWARE_SIMD, 164U, 164U,
                                               gpui_debug_allocator_as_base(dbg));
    TEST_ASSERT(r != nullptr);
    gpui_arena_t arena;
    TEST_ASSERT(gpui_arena_init(&arena, 2U * 1024U * 1024U, 65536U) == GPUI_OK);
    gpui_scene_t scene;
    TEST_ASSERT(gpui_scene_begin(&scene, &arena, 164.0f, 164.0f, 16U, 16U) == GPUI_OK);

    /* The long horizontal edges use spans across multiple tiles. The transposed
       capsule has no flat horizontal span and samples the same edges vertically. */
    gpui_quad_t q = {
        .bounds = {27.5f, 1.25f, 133.75f, 20.5f},
        .corner_radius = 10.25f, .border_width = 1.5f,
        .bg_rgba = gpui_rgba8(239U, 68U, 68U, 220U),
        .border_rgba = gpui_rgba8(60U, 135U, 246U, 190U),
    };
    TEST_ASSERT(gpui_scene_push_quad(&scene, &q) == GPUI_OK);
    q.bounds = (gpui_rect_f_t){q.bounds.y, q.bounds.x, q.bounds.h, q.bounds.w};
    TEST_ASSERT(gpui_scene_push_quad(&scene, &q) == GPUI_OK);
    gpui_scene_finish(&scene);
    uint32_t bg = gpui_rgba8(20U, 24U, 34U, 255U);
    TEST_ASSERT(gpui_renderer_render(r, &scene, bg, nullptr, 0U, 0U) == GPUI_OK);
    const uint32_t *fb = gpui_renderer_framebuffer(r, nullptr, nullptr);
    TEST_ASSERT(fb[164U + 64U] != bg);
    for (size_t y = 0U; y < 24U; ++y) {
        for (size_t x = 24U; x < 164U; ++x) {
            TEST_ASSERT_EQ_U64(fb[y * 164U + x], fb[x * 164U + y]);
        }
    }

    gpui_renderer_destroy(r);
    gpui_arena_destroy(&arena);
    gpui_debug_allocator_destroy(dbg);
}

/* Measure the distance to the inset rectangle directly. Only exterior
   distance matters because the shadow has full coverage inside the shape. */
static uint32_t shadow_pixel(const gpui_shadow_t *s, float x, float y, uint32_t dst) {
    float r = s->corner_radius;
    float left = s->bounds.x + s->offset_x, top = s->bounds.y + s->offset_y;
    float dx = x - fminf(fmaxf(x, left + r), left + s->bounds.w - r);
    float dy = y - fminf(fmaxf(y, top + r), top + s->bounds.h - r);
    float distance = fmaxf(0.0f, sqrtf(dx * dx + dy * dy) - r);
    float t = fmaxf(0.0f, 1.0f - distance / s->blur_radius);
    uint32_t coverage = (uint32_t)(t * t * 255.0f);
    uint32_t alpha = ((s->color_rgba >> 24U) * coverage + 127U) / 255U;
    uint32_t out = gpui_rgba8_premultiply((s->color_rgba & 0xffffffU) | (alpha << 24U));
    for (unsigned shift = 0U; shift < 32U; shift += 8U) {
        uint32_t channel = (dst >> shift) & 255U;
        out += ((channel * (255U - alpha) + 127U) / 255U) << shift;
    }
    return out;
}

static void test_fractional_shadow_pixels(void) {
    gpui_arena_t arena;
    TEST_ASSERT(gpui_arena_init(&arena, 2U * 1024U * 1024U, 65536U) == GPUI_OK);
    gpui_renderer_t *renderer = gpui_renderer_create(GPUI_BACKEND_SOFTWARE_SIMD, 337U, 121U,
                                                       gpui_allocator_system());
    TEST_ASSERT(renderer != nullptr);
    gpui_scene_t scene;
    TEST_ASSERT(gpui_scene_begin(&scene, &arena, 337.0f, 121.0f, 16U, 16U) == GPUI_OK);
    gpui_shadow_t shadow = {
        .bounds = {29.25f, 19.5f, 281.75f, 70.25f},
        .offset_x = -3.5f, .offset_y = 5.25f, .corner_radius = 13.5f, .blur_radius = 16.0f,
        .color_rgba = gpui_rgba8(217U, 41U, 137U, 183U),
    };
    TEST_ASSERT(gpui_scene_push_clip(&scene, (gpui_rect_f_t){17.5f, 13.25f, 301.25f, 93.5f}) == GPUI_OK);
    TEST_ASSERT(gpui_scene_push_shadow(&scene, &shadow) == GPUI_OK);
    gpui_scene_pop_clip(&scene);

    /* Split both the top falloff and the solid interior across tile boundaries.
       The shadow must resume at the cover's clip, before the quad ends. */
    gpui_quad_t cover = {.bounds = {78.0f, 8.0f, 184.0f, 63.0f}, .bg_rgba = gpui_rgba8(31U, 90U, 41U, 255U)};
    TEST_ASSERT(gpui_scene_push_clip(&scene, (gpui_rect_f_t){91.0f, 6.0f, 129.0f, 90.0f}) == GPUI_OK);
    TEST_ASSERT(gpui_scene_push_quad(&scene, &cover) == GPUI_OK);
    gpui_scene_pop_clip(&scene);
    gpui_scene_finish(&scene);
    uint32_t bg = gpui_rgba8(38U, 106U, 219U, 153U);
    TEST_ASSERT(gpui_renderer_render(renderer, &scene, bg, nullptr, 0U, 0U) == GPUI_OK);
    const uint32_t *fb = gpui_renderer_framebuffer(renderer, nullptr, nullptr);
    for (size_t y = 0U; y < 121U; ++y) {
        for (size_t x = 0U; x < 337U; ++x) {
            uint32_t expected = gpui_rgba8_premultiply(bg);
            if (x >= 91U && x < 220U && y >= 8U && y < 71U) {
                expected = cover.bg_rgba;
            } else if (x >= 17U && x < 319U && y >= 13U && y < 107U) {
                expected = shadow_pixel(&shadow, (float)x + 0.5f, (float)y + 0.5f, expected);
            }
            TEST_ASSERT_EQ_U64(fb[y * 337U + x], expected);
        }
    }
    gpui_renderer_destroy(renderer);
    gpui_arena_destroy(&arena);
}

static void test_clear_replaces_previous_pixels(void) {
    gpui_arena_t arena;
    TEST_ASSERT(gpui_arena_init(&arena, 2U * 1024U * 1024U, 65536U) == GPUI_OK);
    gpui_scene_t scene;
    TEST_ASSERT(gpui_scene_begin(&scene, &arena, 67.0f, 2.0f, 8U, 8U) == GPUI_OK);
    gpui_scene_finish(&scene);
    gpui_renderer_t *r = gpui_renderer_create(GPUI_BACKEND_SOFTWARE_SIMD, 67U, 2U, gpui_allocator_system());
    TEST_ASSERT(r != nullptr);
    const uint32_t clears[] = {0xffffffffU, gpui_rgba8(40U, 80U, 160U, 128U), 0U};
    for (size_t i = 0; i < 3U; ++i) {
        TEST_ASSERT(gpui_renderer_render(r, &scene, clears[i], nullptr, 0U, 0U) == GPUI_OK);
        const uint32_t *fb = gpui_renderer_framebuffer(r, nullptr, nullptr);
        for (size_t j = 0; j < 134U; ++j) {
            TEST_ASSERT_EQ_U64(fb[j], gpui_rgba8_premultiply(clears[i]));
        }
    }
    gpui_renderer_destroy(r);
    gpui_arena_destroy(&arena);
}

static uint32_t sprite_ref_pixel(uint32_t dst, uint32_t color_rgba, uint8_t cov) {
    if (cov == 0U) { return dst; }
    uint32_t sa = (((color_rgba >> 24U) & 0xFFU) * (uint32_t)cov + 127U) / 255U;
    if (sa == 0U) { return dst; }
    if (sa == 255U) { return (color_rgba & 0x00FFFFFFU) | (255U << 24U); }
    uint32_t sr = ((color_rgba & 0xFFU) * sa + 127U) / 255U;
    uint32_t sg = (((color_rgba >> 8U) & 0xFFU) * sa + 127U) / 255U;
    uint32_t sb = (((color_rgba >> 16U) & 0xFFU) * sa + 127U) / 255U;
    uint32_t inv_a = 255U - sa;
    uint32_t r = sr + ((dst & 0xFFU) * inv_a + 127U) / 255U;
    uint32_t g = sg + (((dst >> 8U) & 0xFFU) * inv_a + 127U) / 255U;
    uint32_t b = sb + (((dst >> 16U) & 0xFFU) * inv_a + 127U) / 255U;
    uint32_t a = sa + (((dst >> 24U) & 0xFFU) * inv_a + 127U) / 255U;
    if (r > 255U) { r = 255U; }
    if (g > 255U) { g = 255U; }
    if (b > 255U) { b = 255U; }
    if (a > 255U) { a = 255U; }
    return r | (g << 8U) | (b << 16U) | (a << 24U);
}

static void test_mono_sprite_swar_bit_exact_and_clipping(void) {
    gpui_arena_t arena;
    TEST_ASSERT(gpui_arena_init(&arena, 2U * 1024U * 1024U, 65536U) == GPUI_OK);
    const uint32_t W = 280U, H = 96U;
    gpui_renderer_t *r = gpui_renderer_create(GPUI_BACKEND_SOFTWARE_SIMD, W, H, gpui_allocator_system());
    TEST_ASSERT(r != nullptr);

    /* 256x4 atlas: every column x carries exact coverage x in [0..255]. */
    const uint32_t AW = 256U, AH = 4U;
    uint8_t atlas[256U * 4U];
    for (uint32_t y = 0U; y < AH; ++y) {
        for (uint32_t x = 0U; x < AW; ++x) {
            atlas[y * AW + x] = (uint8_t)x;
        }
    }

    const uint32_t bg = gpui_rgba8(38U, 106U, 219U, 153U);
    const uint32_t bg_premul = gpui_rgba8_premultiply(bg);
    const uint32_t c_opaque = gpui_rgba8(241U, 196U, 15U, 255U);
    const uint32_t c_alpha  = gpui_rgba8(217U, 41U, 137U, 183U);
    const uint32_t c_low    = gpui_rgba8(12U, 250U, 99U, 1U);
    const uint32_t c_zero   = gpui_rgba8(255U, 255U, 255U, 0U);

    gpui_scene_t scene;
    TEST_ASSERT(gpui_scene_begin(&scene, &arena, (float)W, (float)H, 16U, 16U) == GPUI_OK);

    /* Row y=8..11: opaque color across full 0..255 coverage + 4 tiles */
    gpui_mono_sprite_t sp0 = {
        .bounds = {10.0f, 8.0f, 256.0f, 4.0f},
        .atlas_x = 0U, .atlas_y = 0U, .atlas_w = 256U, .atlas_h = 4U,
        .color_rgba = c_opaque,
    };
    /* Row y=24..27: translucent color (alpha=183) across full 0..255 coverage */
    gpui_mono_sprite_t sp1 = {
        .bounds = {10.0f, 24.0f, 256.0f, 4.0f},
        .atlas_x = 0U, .atlas_y = 0U, .atlas_w = 256U, .atlas_h = 4U,
        .color_rgba = c_alpha,
    };
    /* Row y=40..43: very low alpha (alpha=1) + atlas-edge overshoot (atlas_x=240, atlas_w=32 -> only 16 cols valid) */
    gpui_mono_sprite_t sp2 = {
        .bounds = {10.0f, 40.0f, 32.0f, 8.0f},
        .atlas_x = 240U, .atlas_y = 2U, .atlas_w = 32U, .atlas_h = 8U,
        .color_rgba = c_low,
    };
    /* Row y=56..59: alpha=0 must be a complete no-op */
    gpui_mono_sprite_t sp3 = {
        .bounds = {10.0f, 56.0f, 64.0f, 4.0f},
        .atlas_x = 0U, .atlas_y = 0U, .atlas_w = 64U, .atlas_h = 4U,
        .color_rgba = c_zero,
    };
    TEST_ASSERT(gpui_scene_push_mono_sprite(&scene, &sp0) == GPUI_OK);
    TEST_ASSERT(gpui_scene_push_mono_sprite(&scene, &sp1) == GPUI_OK);
    TEST_ASSERT(gpui_scene_push_mono_sprite(&scene, &sp2) == GPUI_OK);
    TEST_ASSERT(gpui_scene_push_mono_sprite(&scene, &sp3) == GPUI_OK);
    gpui_scene_finish(&scene);

    TEST_ASSERT(gpui_renderer_render(r, &scene, bg, atlas, AW, AH) == GPUI_OK);
    const uint32_t *fb = gpui_renderer_framebuffer(r, nullptr, nullptr);

    for (uint32_t x = 0U; x < 256U; ++x) {
        TEST_ASSERT_EQ_U64(fb[8U * W + (10U + x)], sprite_ref_pixel(bg_premul, c_opaque, (uint8_t)x));
        TEST_ASSERT_EQ_U64(fb[24U * W + (10U + x)], sprite_ref_pixel(bg_premul, c_alpha, (uint8_t)x));
    }
    /* Atlas overshoot clamped strictly to valid 16x2 region; pixels beyond stay bg_premul */
    for (uint32_t dy = 0U; dy < 8U; ++dy) {
        for (uint32_t dx = 0U; dx < 32U; ++dx) {
            uint32_t expected = (dy < 2U && dx < 16U)
                ? sprite_ref_pixel(bg_premul, c_low, (uint8_t)(240U + dx))
                : bg_premul;
            TEST_ASSERT_EQ_U64(fb[(40U + dy) * W + (10U + dx)], expected);
        }
    }
    /* alpha=0 row untouched */
    for (uint32_t dx = 0U; dx < 64U; ++dx) {
        TEST_ASSERT_EQ_U64(fb[56U * W + (10U + dx)], bg_premul);
    }

#if defined(__x86_64__) || defined(_M_X64)
    /* Direct OPT-13 differential verification for both AVX-512 (8-wide predicated) and AVX2 (4-wide + tail)
       across every width w in [1..33], opaque + translucent + low-alpha colors, and empty rows! */
    const uint32_t opt13_colors[3] = { c_opaque, c_alpha, c_low };
    uint8_t cov_block[3U * 40U];
    for (size_t i = 0U; i < 40U; ++i) {
        cov_block[i] = (uint8_t)((i * 7U + 3U) & 0xFFU);
        cov_block[40U + i] = 0U; /* completely empty middle row */
        cov_block[80U + i] = (uint8_t)(255U - ((i * 11U) & 0xFFU));
    }
    for (int ci = 0; ci < 3; ++ci) {
        for (size_t w = 1U; w <= 33U; ++w) {
            uint32_t dst_ref[3U * 40U], dst_avx2[3U * 40U], dst_avx512[3U * 40U];
            for (size_t i = 0U; i < 3U * 40U; ++i) {
                uint32_t px = gpui_rgba8((uint8_t)(i * 5U), (uint8_t)(i * 9U + 17U), (uint8_t)(250U - i), 200U);
                px = gpui_rgba8_premultiply(px);
                dst_ref[i] = px;
                dst_avx2[i] = px;
                dst_avx512[i] = px;
            }
            for (size_t y = 0U; y < 3U; ++y) {
                for (size_t x = 0U; x < w; ++x) {
                    dst_ref[y * 40U + x] = sprite_ref_pixel(dst_ref[y * 40U + x], opt13_colors[ci], cov_block[y * 40U + x]);
                }
            }
            if (gpui_simd_level_supported(GPUI_SIMD_LEVEL_AVX2)) {
                gpui_avx2_blit_mono_sprite_rgba8(dst_avx2, 40U, cov_block, 40U, w, 3U, opt13_colors[ci]);
                for (size_t i = 0U; i < 3U * 40U; ++i) {
                    TEST_ASSERT_EQ_U64(dst_avx2[i], dst_ref[i]);
                }
            }
            if (gpui_simd_level_supported(GPUI_SIMD_LEVEL_AVX512)) {
                gpui_avx512_blit_mono_sprite_rgba8(dst_avx512, 40U, cov_block, 40U, w, 3U, opt13_colors[ci]);
                for (size_t i = 0U; i < 3U * 40U; ++i) {
                    TEST_ASSERT_EQ_U64(dst_avx512[i], dst_ref[i]);
                }
            }
        }
    }
#endif

    gpui_renderer_destroy(r);
    gpui_arena_destroy(&arena);
}

static uint32_t ref_div255(uint32_t x) {
    uint32_t t = x + 128U;
    return (t + (t >> 8U)) >> 8U;
}

static uint32_t ref_blend_premul(uint32_t dst, uint32_t src) {
    uint32_t sa = (src >> 24U) & 0xFFU;
    if (sa == 0U) return dst;
    if (sa == 255U) return src;
    uint32_t inv = 255U - sa;
    uint32_t r = (src & 0xFFU) + ref_div255((dst & 0xFFU) * inv);
    uint32_t g = ((src >> 8U) & 0xFFU) + ref_div255(((dst >> 8U) & 0xFFU) * inv);
    uint32_t b = ((src >> 16U) & 0xFFU) + ref_div255(((dst >> 16U) & 0xFFU) * inv);
    uint32_t a = sa + ref_div255(((dst >> 24U) & 0xFFU) * inv);
    if (r > 255U) r = 255U;
    if (g > 255U) g = 255U;
    if (b > 255U) b = 255U;
    if (a > 255U) a = 255U;
    return r | (g << 8U) | (b << 16U) | (a << 24U);
}

static uint32_t ref_scale_alpha(uint32_t straight, uint32_t cov) {
    uint32_t a = ref_div255(((straight >> 24U) & 0xFFU) * cov);
    if (a == 0U) return 0U;
    uint32_t r = ref_div255((straight & 0xFFU) * a);
    uint32_t g = ref_div255(((straight >> 8U) & 0xFFU) * a);
    uint32_t b = ref_div255(((straight >> 16U) & 0xFFU) * a);
    return r | (g << 8U) | (b << 16U) | (a << 24U);
}

static float ref_sdf(float px, float py, float cx, float cy, float hx, float hy, float rad) {
    float qx = fabsf(px - cx) - (hx - rad);
    float qy = fabsf(py - cy) - (hy - rad);
    float mx = qx > 0.0f ? qx : 0.0f;
    float my = qy > 0.0f ? qy : 0.0f;
    float inside = qx > qy ? qx : qy;
    if (inside > 0.0f) inside = 0.0f;
    return sqrtf(mx * mx + my * my) + inside - rad;
}

/* Scan the frame without tile or span shortcuts. Scene clips round outwards. */
static void ref_draw_rounded_quad(uint32_t *ref, uint32_t w, uint32_t h,
                                  const gpui_quad_t *q, gpui_rect_f_t clip) {
    float hx = q->bounds.w * 0.5f, hy = q->bounds.h * 0.5f;
    float cx = q->bounds.x + hx, cy = q->bounds.y + hy;
    float radius = fminf(q->corner_radius, fminf(hx, hy));
    for (uint32_t y = 0U; y < h; ++y) {
        if ((float)y < floorf(clip.y) || (float)y >= ceilf(clip.y + clip.h)) continue;
        for (uint32_t x = 0U; x < w; ++x) {
            if ((float)x < floorf(clip.x) || (float)x >= ceilf(clip.x + clip.w)) continue;
            float d = ref_sdf((float)x + 0.5f, (float)y + 0.5f, cx, cy, hx, hy, radius);
            if (d >= 0.5f) continue;
            bool border = q->border_width > 0.0f && d > -q->border_width;
            uint32_t color = border ? q->border_rgba : q->bg_rgba;
            uint32_t src = d <= -0.5f ? gpui_rgba8_premultiply(color)
                                      : ref_scale_alpha(color, (uint32_t)((0.5f - d) * 255.0f));
            ref[y * w + x] = ref_blend_premul(ref[y * w + x], src);
        }
    }
}

static void test_rounded_quad_clipped_tiles_bit_exact(void) {
    const uint32_t W = 265U, H = 139U;
    const uint32_t bg = gpui_rgba8(27U, 83U, 154U, 147U);
    const gpui_rect_f_t frame = {0, 0, (float)W, (float)H};
    const struct {
        gpui_rect_f_t bounds, clip;
        float radius, border;
        uint8_t fill_alpha, border_alpha;
    } cases[] = {
        /* Interior tiles cut through both edge bands and the flat middle. */
        {{-31.3f, 3.7f, 329.8f, 130.6f}, {63.8f, 0, 129.4f, 139}, 28.4f, 0, 177, 0},
        {{-8.5f, -8.5f, 288, 164}, {64, 64, 128, 64}, 32, 2, 255, 255},
        {{2.25f, 62.75f, 259.5f, 66.5f}, {7.5f, 63.5f, 249, 65}, 33.25f, 0.25f, 1, 223},
        /* Border equality, transparent fill, and a border wider than the radius. */
        {{60, 0, 140, 128}, {64, 0, 128, 128}, 4, 8, 255, 191},
        {{56, 0, 140, 128}, {64, 0, 128, 128}, 4, 8, 255, 191},
        {{64.25f, 0, 127.5f, 128}, frame, 0.25f, 0, 255, 0},
        {{63, 1, 130, 128}, frame, 18, 1.5f, 0, 191},
        {{0.75f, 61.25f, 263.5f, 19.5f}, frame, 4, 32, 255, 87},
        {{63.5f, 63.5f, 129, 65}, frame, 11.5f, 4, 213, 0},
        /* Subpixel shapes straddle tile seams and force radius clamping. */
        {{63.625f, 63.625f, 0.75f, 0.75f}, frame, 8, 0, 255, 0},
        {{127.25f, 126.75f, 1.5f, 3.5f}, frame, 4, 0.5f, 139, 255},
    };
    gpui_arena_t arena;
    TEST_ASSERT(gpui_arena_init(&arena, 2U * 1024U * 1024U, 65536U) == GPUI_OK);
    gpui_renderer_t *r = gpui_renderer_create(GPUI_BACKEND_SOFTWARE_SIMD, W, H, gpui_allocator_system());
    TEST_ASSERT(r != nullptr);
    uint32_t *ref = malloc((size_t)W * H * sizeof(*ref));
    TEST_ASSERT(ref != nullptr);
    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) {
        gpui_quad_t q = {
            .bounds = cases[i].bounds,
            .corner_radius = cases[i].radius, .border_width = cases[i].border,
            .bg_rgba = gpui_rgba8(241U, 56U, 123U, cases[i].fill_alpha),
            .border_rgba = gpui_rgba8(41U, 234U, 75U, cases[i].border_alpha),
        };
        gpui_scene_t scene;
        TEST_ASSERT(gpui_scene_begin(&scene, &arena, (float)W, (float)H, 16U, 4U) == GPUI_OK);
        TEST_ASSERT(gpui_scene_push_clip(&scene, cases[i].clip) == GPUI_OK);
        TEST_ASSERT(gpui_scene_push_quad(&scene, &q) == GPUI_OK);
        gpui_scene_pop_clip(&scene);
        gpui_scene_finish(&scene);
        TEST_ASSERT(gpui_renderer_render(r, &scene, bg, nullptr, 0U, 0U) == GPUI_OK);
        const uint32_t *fb = gpui_renderer_framebuffer(r, nullptr, nullptr);
        for (uint32_t j = 0U; j < W * H; ++j) ref[j] = gpui_rgba8_premultiply(bg);
        ref_draw_rounded_quad(ref, W, H, &q, cases[i].clip);
        for (uint32_t j = 0U; j < W * H; ++j) {
            if (fb[j] != ref[j]) {
                printf("Rounded quad case %zu at (%u, %u)\n", i, j % W, j / W);
                TEST_ASSERT_EQ_U64(fb[j], ref[j]);
            }
        }
    }
    free(ref);
    gpui_renderer_destroy(r);
    gpui_arena_destroy(&arena);
}

static void test_rounded_quad_and_shadow_bit_exact_reference(void) {
    const uint32_t W = 160U, H = 128U;
    gpui_arena_t arena;
    TEST_ASSERT(gpui_arena_init(&arena, 2U * 1024U * 1024U, 256U * 1024U) == GPUI_OK);
    gpui_renderer_t *r = gpui_renderer_create(GPUI_BACKEND_SOFTWARE_SIMD, W, H, gpui_allocator_system());
    TEST_ASSERT(r != nullptr);

    gpui_scene_t scene;
    TEST_ASSERT(gpui_scene_begin(&scene, &arena, (float)W, (float)H, 16U, 4U) == GPUI_OK);

    /* Case 1: Black soft shadow + translucent bordered rounded card crossing 64px tile boundary */
    gpui_shadow_t sh1 = {
        .bounds = { 21.3f, 17.7f, 96.4f, 64.2f },
        .color_rgba = gpui_rgba8(0U, 0U, 0U, 110U),
        .corner_radius = 16.5f,
        .blur_radius = 14.0f,
        .offset_x = 2.5f,
        .offset_y = 5.5f,
    };
    gpui_quad_t q1 = {
        .bounds = { 21.3f, 17.7f, 96.4f, 64.2f },
        .bg_rgba = gpui_rgba8(30U, 41U, 59U, 220U),
        .border_rgba = gpui_rgba8(56U, 189U, 248U, 200U),
        .corner_radius = 16.5f,
        .border_width = 2.5f,
    };
    /* Case 2: Colored soft shadow + opaque rounded card (exercises cover-skip + colored SWAR shadow) */
    gpui_shadow_t sh2 = {
        .bounds = { 76.2f, 52.4f, 62.0f, 48.0f },
        .color_rgba = gpui_rgba8(236U, 72U, 153U, 140U),
        .corner_radius = 12.0f,
        .blur_radius = 11.5f,
        .offset_x = -3.0f,
        .offset_y = 4.0f,
    };
    gpui_quad_t q2 = {
        .bounds = { 76.2f, 52.4f, 62.0f, 48.0f },
        .bg_rgba = gpui_rgba8(16U, 185U, 129U, 255U),
        .border_rgba = gpui_rgba8(255U, 255U, 255U, 255U),
        .corner_radius = 12.0f,
        .border_width = 1.5f,
    };
    TEST_ASSERT(gpui_scene_push_shadow(&scene, &sh1) == GPUI_OK);
    TEST_ASSERT(gpui_scene_push_quad(&scene, &q1) == GPUI_OK);
    TEST_ASSERT(gpui_scene_push_shadow(&scene, &sh2) == GPUI_OK);
    TEST_ASSERT(gpui_scene_push_quad(&scene, &q2) == GPUI_OK);
    gpui_scene_finish(&scene);

    uint32_t bg = gpui_rgba8(18U, 24U, 38U, 255U);
    TEST_ASSERT(gpui_renderer_render(r, &scene, bg, nullptr, 0U, 0U) == GPUI_OK);
    const uint32_t *fb = gpui_renderer_framebuffer(r, nullptr, nullptr);

    /* Compute pure scalar reference framebuffer */
    uint32_t *ref = (uint32_t *)malloc((size_t)W * H * sizeof(uint32_t));
    TEST_ASSERT(ref != nullptr);
    uint32_t bg_p = gpui_rgba8_premultiply(bg);
    for (uint32_t i = 0U; i < W * H; ++i) ref[i] = bg_p;

    const gpui_shadow_t shadows[2] = { sh1, sh2 };
    const gpui_quad_t quads[2] = { q1, q2 };
    for (uint32_t k = 0U; k < 2U; ++k) {
        const gpui_shadow_t *s = &shadows[k];
        float blur = s->blur_radius;
        float inv_b = 1.0f / blur;
        float hx = s->bounds.w * 0.5f, hy = s->bounds.h * 0.5f;
        float cx = s->bounds.x + hx + s->offset_x, cy = s->bounds.y + hy + s->offset_y;
        for (uint32_t y = 0U; y < H; ++y) {
            for (uint32_t x = 0U; x < W; ++x) {
                float d = ref_sdf((float)x + 0.5f, (float)y + 0.5f, cx, cy, hx, hy, s->corner_radius);
                if (d < blur) {
                    float t = 1.0f - ((d > 0.0f ? d : 0.0f) * inv_b);
                    uint32_t sc = ref_scale_alpha(s->color_rgba, (uint32_t)((t * t) * 255.0f));
                    ref[y * W + x] = ref_blend_premul(ref[y * W + x], sc);
                }
            }
        }
        ref_draw_rounded_quad(ref, W, H, &quads[k], (gpui_rect_f_t){0, 0, (float)W, (float)H});
    }

    uint32_t mismatches = 0U;
    for (uint32_t i = 0U; i < W * H; ++i) {
        if (fb[i] != ref[i]) {
            mismatches++;
        }
    }
    TEST_ASSERT_EQ_U64(mismatches, 0U);

#if defined(__x86_64__) || defined(_M_X64)
    /* Also directly verify AVX2 8-wide shadow span kernel (black + colored, qy<=0 + qy>0) bit-for-bit */
    if (gpui_simd_level_supported(GPUI_SIMD_LEVEL_AVX2)) {
        const uint32_t colors[2] = { gpui_rgba8(0U, 0U, 0U, 130U), gpui_rgba8(236U, 72U, 153U, 155U) };
        const float qys[2] = { -4.5f, 7.25f };
        for (int ci = 0; ci < 2; ++ci) {
            for (int qi = 0; qi < 2; ++qi) {
                uint32_t row_avx2[40], row_ref[40];
                for (int i = 0; i < 40; ++i) {
                    uint32_t seed = gpui_rgba8((uint8_t)(i * 6), (uint8_t)(40 + i * 3), (uint8_t)(200 - i * 4), 255U);
                    row_avx2[i] = seed;
                    row_ref[i] = seed;
                }
                const float cx = 19.3f, hx_r = 6.5f, rad = 9.0f, blur = 12.0f, inv_blur = 1.0f / blur;
                const float qy = qys[qi];
                const float my = qy > 0.0f ? qy : 0.0f;
                const float my2 = my * my;
                int32_t end_avx2 = gpui_avx2_shadow_span_rgba8(row_avx2, 0, 37, colors[ci], cx, hx_r, qy, my, my2, rad, blur, inv_blur);
                TEST_ASSERT(end_avx2 == 32);
                for (int32_t x = 0; x < end_avx2; ++x) {
                    float qx = fabsf(((float)x + 0.5f) - cx) - hx_r;
                    float d = (qy <= 0.0f) ? (qx - rad)
                                           : (qx > 0.0f ? (sqrtf(qx * qx + my2) - rad) : (my - rad));
                    if (d < blur) {
                        float t = 1.0f - ((d > 0.0f ? d : 0.0f) * inv_blur);
                        uint32_t sc = ref_scale_alpha(colors[ci], (uint32_t)((t * t) * 255.0f));
                        if (sc != 0U) { row_ref[x] = ref_blend_premul(row_ref[x], sc); }
                    }
                    TEST_ASSERT_EQ_U64(row_avx2[x], row_ref[x]);
                }
            }
        }
    }
#endif

    free(ref);
    gpui_renderer_destroy(r);
    gpui_arena_destroy(&arena);
}

static void test_opt11_extreme_radii_and_nan_cover(void) {
    /* Regression test for Audit HIGH-4 (clamp_f_to_i32 +Inf / max_d2 overflow),
       MEDIUM-1 (rad + 0.5f float32 precision absorption), and LOW-2 (NaN cover bounds). */
    const uint32_t W = 64U, H = 64U;
    gpui_arena_t arena;
    TEST_ASSERT(gpui_arena_init(&arena, 2U * 1024U * 1024U, 256U * 1024U) == GPUI_OK);

    gpui_renderer_t *r = gpui_renderer_create(GPUI_BACKEND_SOFTWARE_SIMD, W, H, gpui_allocator_system());
    TEST_ASSERT(r != nullptr);

    /* Case 1 (HIGH-4): shadow with blur_radius = 1e20f overflows max_d2 to +Inf.
       Must draw shadow pixels (0x80000000 over clear 0), not drop the tile! */
    gpui_scene_t scene1;
    TEST_ASSERT(gpui_scene_begin(&scene1, &arena, (float)W, (float)H, 8U, 4U) == GPUI_OK);
    gpui_shadow_t sh_huge = {
        .bounds = { 16.0f, 16.0f, 32.0f, 32.0f },
        .color_rgba = 0x80000000U,
        .corner_radius = 4.0f,
        .blur_radius = 1e20f,
        .offset_x = 0.0f,
        .offset_y = 0.0f,
    };
    TEST_ASSERT(gpui_scene_push_shadow(&scene1, &sh_huge) == GPUI_OK);
    gpui_scene_finish(&scene1);
    TEST_ASSERT(gpui_renderer_render(r, &scene1, 0x00000000U, nullptr, 0U, 0U) == GPUI_OK);
    const uint32_t *fb = gpui_renderer_framebuffer(r, nullptr, nullptr);
    TEST_ASSERT_EQ_U64(fb[32U * W + 32U], 0x80000000U);
    TEST_ASSERT_EQ_U64(fb[0U], 0x80000000U);

    /* Case 2 (HIGH-4): huge rounded quad with rad = 1e20f overflows rad_out2 to +Inf.
       Center of viewport is well inside the quad -> must fill solid color. */
    gpui_scene_t scene2;
    TEST_ASSERT(gpui_scene_begin(&scene2, &arena, (float)W, (float)H, 8U, 4U) == GPUI_OK);
    gpui_quad_t q_huge = {
        .bounds = { -1e20f, -1e20f, 2e20f, 2e20f },
        .bg_rgba = 0xFFCC4411U,
        .border_rgba = 0x00000000U,
        .corner_radius = 1e20f,
        .border_width = 0.0f,
    };
    TEST_ASSERT(gpui_scene_push_quad(&scene2, &q_huge) == GPUI_OK);
    gpui_scene_finish(&scene2);
    TEST_ASSERT(gpui_renderer_render(r, &scene2, 0x00000000U, nullptr, 0U, 0U) == GPUI_OK);
    fb = gpui_renderer_framebuffer(r, nullptr, nullptr);
    TEST_ASSERT_EQ_U64(fb[32U * W + 32U], 0xFFCC4411U);

    /* Case 3 (MEDIUM-1): rad = 2^24 where float32 (rad + 0.5f == rad) precision absorption occurs. */
    gpui_scene_t scene3;
    TEST_ASSERT(gpui_scene_begin(&scene3, &arena, (float)W, (float)H, 8U, 4U) == GPUI_OK);
    const float big_r = 16777216.0f;
    gpui_quad_t q_bigr = {
        .bounds = { 32.0f - big_r, 32.0f - big_r, big_r * 2.0f, big_r * 2.0f },
        .bg_rgba = 0xFF22AA55U,
        .border_rgba = 0x00000000U,
        .corner_radius = big_r,
        .border_width = 0.0f,
    };
    TEST_ASSERT(gpui_scene_push_quad(&scene3, &q_bigr) == GPUI_OK);
    gpui_scene_finish(&scene3);
    TEST_ASSERT(gpui_renderer_render(r, &scene3, 0x00000000U, nullptr, 0U, 0U) == GPUI_OK);
    fb = gpui_renderer_framebuffer(r, nullptr, nullptr);
    TEST_ASSERT_EQ_U64(fb[32U * W + 32U], 0xFF22AA55U);
    TEST_ASSERT_EQ_U64(fb[0U], 0xFF22AA55U);

    /* Case 4 (LOW-2): opaque cover quad with NaN bounds immediately following a shadow
       must NOT suppress shadow pixels via IEEE-754 fmaxf(NaN, clip.x). */
    gpui_scene_t scene4;
    TEST_ASSERT(gpui_scene_begin(&scene4, &arena, (float)W, (float)H, 8U, 4U) == GPUI_OK);
    gpui_shadow_t sh_norm = {
        .bounds = { 16.0f, 16.0f, 32.0f, 32.0f },
        .color_rgba = 0x80000000U,
        .corner_radius = 4.0f,
        .blur_radius = 8.0f,
        .offset_x = 0.0f,
        .offset_y = 0.0f,
    };
    gpui_quad_t q_nan = {
        .bounds = { NAN, NAN, 32.0f, 32.0f },
        .bg_rgba = 0xFFFFFFFFU,
        .border_rgba = 0x00000000U,
        .corner_radius = 0.0f,
        .border_width = 0.0f,
    };
    TEST_ASSERT(gpui_scene_push_shadow(&scene4, &sh_norm) == GPUI_OK);
    TEST_ASSERT(gpui_scene_push_quad(&scene4, &q_nan) == GPUI_OK);
    gpui_scene_finish(&scene4);
    TEST_ASSERT(gpui_renderer_render(r, &scene4, 0x00000000U, nullptr, 0U, 0U) == GPUI_OK);
    fb = gpui_renderer_framebuffer(r, nullptr, nullptr);
    TEST_ASSERT_EQ_U64(fb[32U * W + 32U], 0x80000000U);

    /* Case 5 (OPT-12 Audit MEDIUM-1): large rad >= 2^20 where fl(rad + blur) rounds down
       must match the unculled reference SDF bit-for-bit across the corner arc. */
    gpui_scene_t scene5;
    TEST_ASSERT(gpui_scene_begin(&scene5, &arena, (float)W, (float)H, 8U, 4U) == GPUI_OK);
    const float rad_m1 = 8388609.0f;
    const float blur_m1 = 1.4f;
    gpui_shadow_t sh_m1 = {
        .bounds = { 32.0f - 2.0f * rad_m1, 30.0f - rad_m1, rad_m1 * 2.0f, rad_m1 * 2.0f },
        .color_rgba = 0xFF000000U,
        .corner_radius = rad_m1,
        .blur_radius = blur_m1,
        .offset_x = 0.0f,
        .offset_y = 0.0f,
    };
    TEST_ASSERT(gpui_scene_push_shadow(&scene5, &sh_m1) == GPUI_OK);
    gpui_scene_finish(&scene5);
    TEST_ASSERT(gpui_renderer_render(r, &scene5, 0x00000000U, nullptr, 0U, 0U) == GPUI_OK);
    const uint32_t *fb5 = gpui_renderer_framebuffer(r, nullptr, nullptr);
    uint32_t nonzero_m1 = 0U;
    float hx5 = sh_m1.bounds.w * 0.5f, hy5 = sh_m1.bounds.h * 0.5f;
    float cx5 = sh_m1.bounds.x + hx5, cy5 = sh_m1.bounds.y + hy5;
    float inv_b5 = 1.0f / blur_m1;
    for (uint32_t y = 0U; y < H; ++y) {
        for (uint32_t x = 0U; x < W; ++x) {
            float d = ref_sdf((float)x + 0.5f, (float)y + 0.5f, cx5, cy5, hx5, hy5, rad_m1);
            uint32_t expected = 0U;
            if (d < blur_m1) {
                float t = 1.0f - ((d > 0.0f ? d : 0.0f) * inv_b5);
                expected = ref_scale_alpha(sh_m1.color_rgba, (uint32_t)((t * t) * 255.0f));
            }
            if (expected != 0U && expected != 0xFF000000U) { nonzero_m1++; }
            TEST_ASSERT_EQ_U64(fb5[y * W + x], expected);
        }
    }
    TEST_ASSERT(nonzero_m1 > 0U);

    gpui_renderer_destroy(r);
    gpui_arena_destroy(&arena);
}

static void test_opt14_rect_blit_occlusion_and_dirty_cull(void) {
    /* 1. Direct width-sweep {0, 1..33, 64, 67} & rows=0 bit-exact differential test for OPT-14 2D fill & blend */
#if defined(__x86_64__) || defined(_M_X64)
    const uint32_t colors[6] = {
        gpui_rgba8(241U, 196U, 15U, 255U),
        gpui_rgba8_premultiply(gpui_rgba8(140U, 210U, 60U, 254U)),
        gpui_rgba8_premultiply(gpui_rgba8(217U, 41U, 137U, 183U)),
        gpui_rgba8_premultiply(gpui_rgba8(90U, 120U, 240U, 128U)),
        gpui_rgba8_premultiply(gpui_rgba8(12U, 250U, 99U, 1U)),
        0U,
    };
    const size_t extra_w[3] = { 0U, 64U, 67U };
    for (int ci = 0; ci < 6; ++ci) {
        for (size_t wi = 0U; wi < 36U; ++wi) {
            size_t w = wi < 33U ? (wi + 1U) : extra_w[wi - 33U];
            uint32_t ref_f[3U * 72U], a2_f[3U * 72U], a5_f[3U * 72U];
            uint32_t ref_b[3U * 72U], a2_b[3U * 72U], a5_b[3U * 72U];
            for (size_t i = 0U; i < 3U * 72U; ++i) {
                uint32_t px = gpui_rgba8_premultiply(gpui_rgba8((uint8_t)(i * 7U), (uint8_t)(i * 11U + 5U), (uint8_t)(255U - i), 210U));
                ref_f[i] = a2_f[i] = a5_f[i] = px;
                ref_b[i] = a2_b[i] = a5_b[i] = px;
            }
            for (size_t y = 0U; y < 3U; ++y) {
                for (size_t x = 0U; x < w; ++x) {
                    ref_f[y * 72U + x] = colors[ci];
                    ref_b[y * 72U + x] = ref_blend_premul(ref_b[y * 72U + x], colors[ci]);
                }
            }
            if (gpui_simd_level_supported(GPUI_SIMD_LEVEL_AVX2)) {
                gpui_avx2_fill_rect_rgba8(a2_f, 72U, w, 3U, colors[ci]);
                gpui_avx2_blend_solid_rect_rgba8(a2_b, 72U, w, 3U, colors[ci]);
                gpui_avx2_fill_rect_rgba8(a2_f, 72U, w, 0U, 0xDEADBEEFU);
                gpui_avx2_blend_solid_rect_rgba8(a2_b, 72U, w, 0U, 0xDEADBEEFU);
                for (size_t i = 0U; i < 3U * 72U; ++i) {
                    TEST_ASSERT_EQ_U64(a2_f[i], ref_f[i]);
                    TEST_ASSERT_EQ_U64(a2_b[i], ref_b[i]);
                }
            }
            if (gpui_simd_level_supported(GPUI_SIMD_LEVEL_AVX512)) {
                gpui_avx512_fill_rect_rgba8(a5_f, 72U, w, 3U, colors[ci]);
                gpui_avx512_blend_solid_rect_rgba8(a5_b, 72U, w, 3U, colors[ci]);
                gpui_avx512_fill_rect_rgba8(a5_f, 72U, w, 0U, 0xDEADBEEFU);
                gpui_avx512_blend_solid_rect_rgba8(a5_b, 72U, w, 0U, 0xDEADBEEFU);
                for (size_t i = 0U; i < 3U * 72U; ++i) {
                    TEST_ASSERT_EQ_U64(a5_f[i], ref_f[i]);
                    TEST_ASSERT_EQ_U64(a5_b[i], ref_b[i]);
                }
            }
        }
    }
#endif

    /* 2. Back-to-front opaque tile occlusion (sharp + rounded/bordered + NaN) + disjoint & adversarial dirty rects */
    gpui_arena_t arena;
    TEST_ASSERT(gpui_arena_init(&arena, 2U * 1024U * 1024U, 65536U) == GPUI_OK);
    const uint32_t W = 256U, H = 192U;
    gpui_renderer_t *r_full = gpui_renderer_create(GPUI_BACKEND_SOFTWARE_SIMD, W, H, gpui_allocator_system());
    gpui_renderer_t *r_dirty = gpui_renderer_create(GPUI_BACKEND_SOFTWARE_SIMD, W, H, gpui_allocator_system());
    TEST_ASSERT(r_full != nullptr && r_dirty != nullptr);

    const uint32_t bg = gpui_rgba8(15U, 23U, 42U, 255U);
    gpui_scene_t sc_full, sc_dirty;
    TEST_ASSERT(gpui_scene_begin(&sc_full, &arena, (float)W, (float)H, 64U, 16U) == GPUI_OK);
    TEST_ASSERT(gpui_scene_begin(&sc_dirty, &arena, (float)W, (float)H, 64U, 16U) == GPUI_OK);

    gpui_quad_t q_under = {.bounds = {0.0f, 0.0f, (float)W, (float)H}, .bg_rgba = gpui_rgba8(220U, 38U, 38U, 128U)};
    gpui_quad_t q_occl  = {.bounds = {0.0f, 0.0f, 192.0f, 128.0f}, .bg_rgba = gpui_rgba8(30U, 64U, 175U, 255U)};
    gpui_quad_t q_over  = {.bounds = {20.0f, 20.0f, 100.0f, 80.0f}, .bg_rgba = gpui_rgba8(16U, 185U, 129U, 160U)};
    gpui_quad_t q_right = {.bounds = {192.0f, 0.0f, 64.0f, 192.0f}, .bg_rgba = gpui_rgba8(245U, 158U, 11U, 100U)};
    gpui_quad_t q_rnd   = {
        .bounds = {56.0f, 110.0f, 144.0f, 96.0f},
        .bg_rgba = gpui_rgba8(14U, 165U, 233U, 255U),
        .border_rgba = gpui_rgba8(255U, 255U, 255U, 255U),
        .corner_radius = 6.0f,
        .border_width = 1.0f,
    };
    TEST_ASSERT(gpui_scene_push_quad(&sc_full, &q_under) == GPUI_OK);
    TEST_ASSERT(gpui_scene_push_quad(&sc_full, &q_occl) == GPUI_OK);
    TEST_ASSERT(gpui_scene_push_quad(&sc_full, &q_over) == GPUI_OK);
    TEST_ASSERT(gpui_scene_push_quad(&sc_full, &q_right) == GPUI_OK);
    TEST_ASSERT(gpui_scene_push_quad(&sc_full, &q_rnd) == GPUI_OK);
    gpui_scene_finish(&sc_full);

    TEST_ASSERT(gpui_renderer_render(r_full, &sc_full, bg, nullptr, 0U, 0U) == GPUI_OK);
    TEST_ASSERT(gpui_renderer_render(r_dirty, &sc_full, bg, nullptr, 0U, 0U) == GPUI_OK);

    const uint32_t *fb_f = gpui_renderer_framebuffer(r_full, nullptr, nullptr);
    uint32_t expect_occl_over = ref_blend_premul(q_occl.bg_rgba, gpui_rgba8_premultiply(q_over.bg_rgba));
    uint32_t expect_occl_only = q_occl.bg_rgba;
    uint32_t expect_right = ref_blend_premul(
        ref_blend_premul(bg, gpui_rgba8_premultiply(q_under.bg_rgba)),
        gpui_rgba8_premultiply(q_right.bg_rgba));
    TEST_ASSERT_EQ_U64(fb_f[50U * W + 50U], expect_occl_over);
    TEST_ASSERT_EQ_U64(fb_f[10U * W + 150U], expect_occl_only);
    TEST_ASSERT_EQ_U64(fb_f[80U * W + 210U], expect_right);
    TEST_ASSERT_EQ_U64(fb_f[150U * W + 100U], q_rnd.bg_rgba);

    /* Disjoint in-viewport dirty rects with a clean column gap between tx=0 and tx=3 */
    gpui_quad_t q_over2 = q_over;
    q_over2.bg_rgba = gpui_rgba8(236U, 72U, 153U, 190U);
    gpui_quad_t q_right2 = q_right;
    q_right2.bg_rgba = gpui_rgba8(99U, 102U, 241U, 120U);
    TEST_ASSERT(gpui_scene_push_quad(&sc_dirty, &q_under) == GPUI_OK);
    TEST_ASSERT(gpui_scene_push_quad(&sc_dirty, &q_occl) == GPUI_OK);
    TEST_ASSERT(gpui_scene_push_quad(&sc_dirty, &q_over2) == GPUI_OK);
    TEST_ASSERT(gpui_scene_push_quad(&sc_dirty, &q_right2) == GPUI_OK);
    TEST_ASSERT(gpui_scene_push_quad(&sc_dirty, &q_rnd) == GPUI_OK);
    gpui_scene_add_dirty_rect(&sc_dirty, (gpui_rect_f_t){0.0f, 0.0f, 128.0f, 128.0f});
    gpui_scene_add_dirty_rect(&sc_dirty, (gpui_rect_f_t){192.0f, 0.0f, 64.0f, 192.0f});
    gpui_scene_finish(&sc_dirty);

    TEST_ASSERT(gpui_renderer_render(r_dirty, &sc_dirty, bg, nullptr, 0U, 0U) == GPUI_OK);
    gpui_render_stats_t ds = gpui_renderer_stats(r_dirty);
    TEST_ASSERT_EQ_U64(ds.last_tiles_drawn + ds.last_tiles_skipped, 12U);
    TEST_ASSERT_EQ_U64(ds.last_tiles_drawn, 7U);

    sc_dirty.full_redraw = true;
    TEST_ASSERT(gpui_renderer_render(r_full, &sc_dirty, bg, nullptr, 0U, 0U) == GPUI_OK);
    TEST_ASSERT_EQ_U64(gpui_renderer_framebuffer_hash(r_dirty), gpui_renderer_framebuffer_hash(r_full));

    /* Audit CRITICAL-1 regression: after a full-screen frame populated stale tile_offsets across all tiles,
       mix one valid dirty rect (tx=1,ty=0) with adversarial direct dirty rects (-w, +INF, float32-collapsed 1e-20f).
       Must NEVER read tile_offsets outside [dtx0..dtx1] or crash under ASan! */
    gpui_scene_t sc_adv;
    TEST_ASSERT(gpui_scene_begin(&sc_adv, &arena, (float)W, (float)H, 8U, 8U) == GPUI_OK);
    TEST_ASSERT(gpui_scene_push_quad(&sc_adv, &q_under) == GPUI_OK);
    sc_adv.dirty_rects[0] = (gpui_rect_f_t){64.0f, 0.0f, 64.0f, 64.0f};
    sc_adv.dirty_rects[1] = (gpui_rect_f_t){150.0f, 10.0f, -10.0f, 20.0f};
    sc_adv.dirty_rects[2] = (gpui_rect_f_t){0.0f, 10.0f, INFINITY, 20.0f};
    sc_adv.dirty_rects[3] = (gpui_rect_f_t){10.0f, 10.0f, 1e-20f, 10.0f};
    sc_adv.dirty_rect_count = 4U;
    sc_adv.full_redraw = false;
    gpui_scene_finish(&sc_adv);
    TEST_ASSERT(gpui_renderer_render(r_dirty, &sc_adv, bg, nullptr, 0U, 0U) == GPUI_OK);
    ds = gpui_renderer_stats(r_dirty);
    TEST_ASSERT_EQ_U64(ds.last_tiles_drawn, 1U);
    TEST_ASSERT_EQ_U64(ds.last_tiles_skipped, 11U);

    /* Audit MEDIUM-3 regression: dirty_rect_count > 64 safely falls back to full redraw without OOB read */
    sc_adv.dirty_rect_count = 99U;
    TEST_ASSERT(gpui_renderer_render(r_dirty, &sc_adv, bg, nullptr, 0U, 0U) == GPUI_OK);
    ds = gpui_renderer_stats(r_dirty);
    TEST_ASSERT_EQ_U64(ds.last_tiles_drawn, 12U);
    TEST_ASSERT_EQ_U64(ds.last_tiles_skipped, 0U);

    /* Pure offscreen/NaN dirty rects draw 0 and skip all 12 tiles cleanly */
    gpui_scene_t sc_off;
    TEST_ASSERT(gpui_scene_begin(&sc_off, &arena, (float)W, (float)H, 8U, 8U) == GPUI_OK);
    TEST_ASSERT(gpui_scene_push_quad(&sc_off, &q_under) == GPUI_OK);
    sc_off.dirty_rects[0] = (gpui_rect_f_t){999.0f, 999.0f, 10.0f, 10.0f};
    sc_off.dirty_rects[1] = (gpui_rect_f_t){NAN, 0.0f, 10.0f, 10.0f};
    sc_off.dirty_rect_count = 2U;
    sc_off.full_redraw = false;
    gpui_scene_finish(&sc_off);
    TEST_ASSERT(gpui_renderer_render(r_dirty, &sc_off, bg, nullptr, 0U, 0U) == GPUI_OK);
    ds = gpui_renderer_stats(r_dirty);
    TEST_ASSERT_EQ_U64(ds.last_tiles_drawn, 0U);
    TEST_ASSERT_EQ_U64(ds.last_tiles_skipped, 12U);

    gpui_renderer_destroy(r_dirty);
    gpui_renderer_destroy(r_full);
    gpui_arena_destroy(&arena);
}

static void test_opt15_row_repeat_and_middle_band_bit_exact(void) {
    /* 1. Direct width sweep {0, 1..33, 64, 67} & rows={0,1,5} for OPT-15 blend_row_repeat_rgba8:
     *    mode 0: mixed alphas incl. 0; mode 1: all-nonzero (exercises AVX-512 k_nz==0xFFFF fast path);
     *    mode 2: all-zero 32px+ strips (exercises k_nz==0 skip); mode 3: non-canonical 0x00RRGGBB (Audit MEDIUM-1). */
#if defined(__x86_64__) || defined(_M_X64)
    const size_t extra_w[3] = { 0U, 64U, 67U };
    const uint8_t alphas[6] = { 0U, 1U, 128U, 183U, 254U, 255U };
    const size_t row_cases[3] = { 0U, 1U, 5U };
    for (int mode = 0; mode < 4; ++mode) {
        uint32_t src_row[72];
        for (size_t x = 0U; x < 72U; ++x) {
            if (mode == 2) {
                src_row[x] = 0U;
            } else if (mode == 3) {
                src_row[x] = ((x & 1U) == 0U)
                    ? 0x00112233U /* non-canonical alpha==0 with non-zero RGB */
                    : gpui_rgba8_premultiply(gpui_rgba8(200U, 90U, 40U, 183U));
            } else {
                uint8_t a = (mode == 1) ? alphas[1U + (x % 5U)] : alphas[x % 6U];
                src_row[x] = (a == 0U)
                    ? 0U
                    : gpui_rgba8_premultiply(gpui_rgba8((uint8_t)(x * 19U + 13U), (uint8_t)(251U - x * 7U), (uint8_t)(x * 29U + 3U), a));
            }
        }
        for (size_t ri = 0U; ri < 3U; ++ri) {
            size_t nrows = row_cases[ri];
            for (size_t wi = 0U; wi < 36U; ++wi) {
                size_t w = wi < 33U ? (wi + 1U) : extra_w[wi - 33U];
                uint32_t ref_b[5U * 72U], a2_b[5U * 72U], a5_b[5U * 72U];
                for (size_t i = 0U; i < 5U * 72U; ++i) {
                    uint32_t px = gpui_rgba8_premultiply(gpui_rgba8((uint8_t)(i * 13U + 9U), (uint8_t)(i * 5U + 41U), (uint8_t)(240U - i), 220U));
                    ref_b[i] = a2_b[i] = a5_b[i] = px;
                }
                for (size_t y = 0U; y < nrows; ++y) {
                    for (size_t x = 0U; x < w; ++x) {
                        ref_b[y * 72U + x] = ref_blend_premul(ref_b[y * 72U + x], src_row[x]);
                    }
                }
                if (gpui_simd_level_supported(GPUI_SIMD_LEVEL_AVX2)) {
                    gpui_avx2_blend_row_repeat_rgba8(a2_b, 72U, src_row, w, nrows);
                    for (size_t i = 0U; i < 5U * 72U; ++i) {
                        TEST_ASSERT_EQ_U64(a2_b[i], ref_b[i]);
                    }
                }
                if (gpui_simd_level_supported(GPUI_SIMD_LEVEL_AVX512)) {
                    gpui_avx512_blend_row_repeat_rgba8(a5_b, 72U, src_row, w, nrows);
                    for (size_t i = 0U; i < 5U * 72U; ++i) {
                        TEST_ASSERT_EQ_U64(a5_b[i], ref_b[i]);
                    }
                }
            }
        }
    }
#endif

    /* 2. End-to-end bit-exact differential verification for tall rounded quads
     *    (including integer-aligned bw=0 opaque & translucent hitting w==1U branches, fractional 2px, and >=3px)
     *    and black/colored shadows with single-tile 3-way vertical cover splits */
    gpui_arena_t arena;
    TEST_ASSERT_EQ_U64(gpui_arena_init(&arena, 2U * 1024U * 1024U, 256U * 1024U), GPUI_OK);
    const uint32_t W = 192U, H = 192U;
    gpui_renderer_t *r = gpui_renderer_create(GPUI_BACKEND_SOFTWARE_SIMD, W, H, gpui_allocator_system());
    TEST_ASSERT(r != nullptr);
    const uint32_t clear_rgba = gpui_rgba8(22U, 31U, 48U, 255U);

    const gpui_quad_t quads[5] = {
        { .bounds = { 10.0f, 8.0f, 96.0f, 110.0f }, .bg_rgba = gpui_rgba8(30U, 90U, 180U, 255U), .border_rgba = 0U, .corner_radius = 12.0f, .border_width = 0.0f },
        { .bounds = { 10.0f, 8.0f, 96.0f, 110.0f }, .bg_rgba = gpui_rgba8(30U, 90U, 180U, 210U), .border_rgba = 0U, .corner_radius = 12.0f, .border_width = 0.0f },
        { .bounds = { 10.3f, 8.2f, 96.4f, 110.6f }, .bg_rgba = gpui_rgba8(30U, 90U, 180U, 210U), .border_rgba = 0U, .corner_radius = 12.0f, .border_width = 0.0f },
        { .bounds = { 54.0f, 18.0f, 84.0f, 120.0f }, .bg_rgba = gpui_rgba8(40U, 50U, 70U, 235U), .border_rgba = gpui_rgba8(56U, 189U, 248U, 190U), .corner_radius = 14.0f, .border_width = 1.5f },
        { .bounds = { 76.5f, 34.5f, 102.0f, 130.0f }, .bg_rgba = gpui_rgba8(18U, 28U, 42U, 255U), .border_rgba = gpui_rgba8(245U, 158U, 11U, 255U), .corner_radius = 16.0f, .border_width = 4.0f },
    };
    for (int qi = 0; qi < 5; ++qi) {
        gpui_arena_reset(&arena);
        gpui_scene_t sc;
        TEST_ASSERT_EQ_U64(gpui_scene_begin(&sc, &arena, (float)W, (float)H, 8U, 4U), GPUI_OK);
        TEST_ASSERT_EQ_U64(gpui_scene_push_quad(&sc, &quads[qi]), GPUI_OK);
        gpui_scene_finish(&sc);
        TEST_ASSERT_EQ_U64(gpui_renderer_render(r, &sc, clear_rgba, nullptr, 0U, 0U), GPUI_OK);

        const uint32_t *fb = gpui_renderer_framebuffer(r, nullptr, nullptr);
        const gpui_quad_t *q = &quads[qi];
        float hx = q->bounds.w * 0.5f, hy = q->bounds.h * 0.5f;
        float cx = q->bounds.x + hx, cy = q->bounds.y + hy;
        float rad = q->corner_radius;
        uint32_t bg_p = gpui_rgba8_premultiply(q->bg_rgba);
        uint32_t bdr_p = q->border_width > 0.0f ? gpui_rgba8_premultiply(q->border_rgba) : bg_p;
        for (uint32_t y = 0U; y < H; ++y) {
            for (uint32_t x = 0U; x < W; ++x) {
                uint32_t expected = gpui_rgba8_premultiply(clear_rgba);
                if ((float)x >= floorf(q->bounds.x) && (float)x < ceilf(q->bounds.x + q->bounds.w) &&
                    (float)y >= floorf(q->bounds.y) && (float)y < ceilf(q->bounds.y + q->bounds.h)) {
                    float d = ref_sdf((float)x + 0.5f, (float)y + 0.5f, cx, cy, hx, hy, rad);
                    if (d < 0.5f) {
                        bool is_bdr = (q->border_width > 0.0f && d > -q->border_width);
                        uint32_t col = (d <= -0.5f)
                            ? (is_bdr ? bdr_p : bg_p)
                            : ref_scale_alpha(is_bdr ? q->border_rgba : q->bg_rgba, (uint32_t)((0.5f - d) * 255.0f));
                        expected = ref_blend_premul(expected, col);
                    }
                }
                TEST_ASSERT_EQ_U64(fb[y * W + x], expected);
            }
        }
    }

    /* Case B: Tall shadows (black & colored) including single-tile 3-way vertical cover split (si==2) */
    const gpui_shadow_t shadows[3] = {
        { .bounds = { 24.0f, 16.0f, 108.0f, 128.0f }, .color_rgba = gpui_rgba8(0U, 0U, 0U, 112U), .corner_radius = 12.0f, .blur_radius = 14.0f, .offset_x = 4.0f, .offset_y = 8.0f },
        { .bounds = { 30.5f, 20.5f, 112.0f, 120.0f }, .color_rgba = gpui_rgba8(32U, 110U, 220U, 140U), .corner_radius = 10.0f, .blur_radius = 12.0f, .offset_x = -2.0f, .offset_y = 6.0f },
        { .bounds = { 20.0f, 16.0f, 120.0f, 140.0f }, .color_rgba = gpui_rgba8(0U, 0U, 0U, 128U), .corner_radius = 8.0f, .blur_radius = 10.0f, .offset_x = 0.0f, .offset_y = 0.0f },
    };
    const gpui_quad_t covers[3] = {
        { .bounds = { 24.0f, 16.0f, 108.0f, 128.0f }, .bg_rgba = gpui_rgba8(35U, 45U, 65U, 255U), .border_rgba = gpui_rgba8(90U, 180U, 255U, 255U), .corner_radius = 12.0f, .border_width = 1.5f },
        { .bounds = { 50.0f, 60.0f, 64.0f, 40.0f }, .bg_rgba = gpui_rgba8(200U, 60U, 90U, 255U), .border_rgba = 0U, .corner_radius = 0.0f, .border_width = 0.0f },
        { .bounds = { 50.0f, 74.0f, 64.0f, 24.0f }, .bg_rgba = gpui_rgba8(20U, 180U, 120U, 255U), .border_rgba = 0U, .corner_radius = 0.0f, .border_width = 0.0f },
    };
    for (int si = 0; si < 3; ++si) {
        gpui_arena_reset(&arena);
        gpui_scene_t sc;
        TEST_ASSERT_EQ_U64(gpui_scene_begin(&sc, &arena, (float)W, (float)H, 8U, 4U), GPUI_OK);
        TEST_ASSERT_EQ_U64(gpui_scene_push_shadow(&sc, &shadows[si]), GPUI_OK);
        TEST_ASSERT_EQ_U64(gpui_scene_push_quad(&sc, &covers[si]), GPUI_OK);
        gpui_scene_finish(&sc);
        TEST_ASSERT_EQ_U64(gpui_renderer_render(r, &sc, clear_rgba, nullptr, 0U, 0U), GPUI_OK);
        TEST_ASSERT(gpui_renderer_stats(r).last_pixels_shaded > 0U);

        const uint32_t *fb = gpui_renderer_framebuffer(r, nullptr, nullptr);
        const gpui_shadow_t *s = &shadows[si];
        const gpui_quad_t *q = &covers[si];
        float shx = s->bounds.w * 0.5f, shy = s->bounds.h * 0.5f;
        float scx = s->bounds.x + shx + s->offset_x, scy = s->bounds.y + shy + s->offset_y;
        float inv_blur = 1.0f / s->blur_radius;
        float qhx = q->bounds.w * 0.5f, qhy = q->bounds.h * 0.5f;
        float qcx = q->bounds.x + qhx, qcy = q->bounds.y + qhy;
        uint32_t bg_p = gpui_rgba8_premultiply(q->bg_rgba);
        uint32_t bdr_p = q->border_width > 0.0f ? gpui_rgba8_premultiply(q->border_rgba) : bg_p;
        for (uint32_t y = 0U; y < H; ++y) {
            for (uint32_t x = 0U; x < W; ++x) {
                uint32_t expected = gpui_rgba8_premultiply(clear_rgba);
                float sd = ref_sdf((float)x + 0.5f, (float)y + 0.5f, scx, scy, shx, shy, s->corner_radius);
                if (sd < s->blur_radius) {
                    float t = 1.0f - ((sd > 0.0f ? sd : 0.0f) * inv_blur);
                    uint32_t scol = ref_scale_alpha(s->color_rgba, (uint32_t)((t * t) * 255.0f));
                    expected = ref_blend_premul(expected, scol);
                }
                if ((float)x >= floorf(q->bounds.x) && (float)x < ceilf(q->bounds.x + q->bounds.w) &&
                    (float)y >= floorf(q->bounds.y) && (float)y < ceilf(q->bounds.y + q->bounds.h)) {
                    if (q->corner_radius <= 0.01f && q->border_width <= 0.01f) {
                        expected = ref_blend_premul(expected, bg_p);
                    } else {
                        float qd = ref_sdf((float)x + 0.5f, (float)y + 0.5f, qcx, qcy, qhx, qhy, q->corner_radius);
                        if (qd < 0.5f) {
                            bool is_bdr = (q->border_width > 0.0f && qd > -q->border_width);
                            uint32_t col = (qd <= -0.5f)
                                ? (is_bdr ? bdr_p : bg_p)
                                : ref_scale_alpha(is_bdr ? q->border_rgba : q->bg_rgba, (uint32_t)((0.5f - qd) * 255.0f));
                            expected = ref_blend_premul(expected, col);
                        }
                    }
                }
                TEST_ASSERT_EQ_U64(fb[y * W + x], expected);
            }
        }
    }

    gpui_renderer_destroy(r);
    gpui_arena_destroy(&arena);
}

static void test_opt16_corner_lut_and_black_alpha_bit_exact(void) {
#if defined(__x86_64__) || defined(_M_X64)
    /* 1. Direct width sweep {0, 1..33, 64, 67} for OPT-16 blend_black_alpha_u8 & avx512_blend_span tail */
    const size_t extra_w[3] = { 0U, 64U, 67U };
    const uint8_t alphas[6] = { 0U, 1U, 96U, 183U, 254U, 255U };
    for (int mode = 0; mode < 3; ++mode) {
        uint8_t sa_row[72];
        for (size_t x = 0U; x < 72U; ++x) {
            if (mode == 0) { sa_row[x] = alphas[x % 6U]; }
            else if (mode == 1) { sa_row[x] = 0U; }
            else { sa_row[x] = (x % 3U == 0U) ? 255U : (uint8_t)(1U + (x * 7U) % 254U); }
        }
        for (size_t wi = 0U; wi < 36U; ++wi) {
            size_t w = wi < 33U ? (wi + 1U) : extra_w[wi - 33U];
            uint32_t ref_b[72], a2_b[72], a5_b[72];
            for (size_t i = 0U; i < 72U; ++i) {
                uint32_t px = gpui_rgba8_premultiply(gpui_rgba8((uint8_t)(i * 17U + 5U), (uint8_t)(240U - i * 3U), (uint8_t)(i * 11U + 21U), (uint8_t)(180U + (i % 76U))));
                ref_b[i] = a2_b[i] = a5_b[i] = px;
            }
            for (size_t x = 0U; x < w; ++x) {
                if (sa_row[x] != 0U) {
                    ref_b[x] = ref_blend_premul(ref_b[x], ((uint32_t)sa_row[x]) << 24U);
                }
            }
            if (gpui_simd_level_supported(GPUI_SIMD_LEVEL_AVX2)) {
                gpui_avx2_blend_black_alpha_u8_rgba8(a2_b, sa_row, w);
                for (size_t i = 0U; i < 72U; ++i) { TEST_ASSERT_EQ_U64(a2_b[i], ref_b[i]); }
            }
            if (gpui_simd_level_supported(GPUI_SIMD_LEVEL_AVX512)) {
                gpui_avx512_blend_black_alpha_u8_rgba8(a5_b, sa_row, w);
                for (size_t i = 0U; i < 72U; ++i) { TEST_ASSERT_EQ_U64(a5_b[i], ref_b[i]); }
            }
        }
    }

    /* 2. Vectorized AVX-512 blend_span_rgba8 tail {0..35} incl. non-canonical alpha=0 */
    if (gpui_simd_level_supported(GPUI_SIMD_LEVEL_AVX512)) {
        const gpui_simd_ops_t *avx512 = gpui_simd_get_for_level(GPUI_SIMD_LEVEL_AVX512);
        uint32_t src_span[40];
        for (size_t x = 0U; x < 40U; ++x) {
            if (x % 5U == 0U) {
                src_span[x] = 0x00123456U; /* non-canonical alpha=0 with non-zero RGB */
            } else {
                src_span[x] = gpui_rgba8_premultiply(gpui_rgba8((uint8_t)(x * 23U), (uint8_t)(250U - x * 5U), (uint8_t)(x * 13U + 7U), alphas[1U + (x % 5U)]));
            }
        }
        for (size_t w = 0U; w <= 35U; ++w) {
            uint32_t ref_s[40], got_s[40];
            for (size_t i = 0U; i < 40U; ++i) {
                ref_s[i] = got_s[i] = gpui_rgba8_premultiply(gpui_rgba8((uint8_t)(i * 7U + 30U), (uint8_t)(i * 19U + 10U), (uint8_t)(200U - i * 4U), 230U));
            }
            for (size_t x = 0U; x < w; ++x) {
                ref_s[x] = ref_blend_premul(ref_s[x], src_span[x]);
            }
            avx512->blend_span_rgba8(got_s, src_span, w);
            for (size_t i = 0U; i < 40U; ++i) {
                TEST_ASSERT_EQ_U64(got_s[i], ref_s[i]);
            }
        }
        /* 3. Defensive bounds & overflow guards on 2D AVX-512 LUT band blitters (Audit HIGH #3 / OPT-20) */
        uint32_t dummy_fb[8] = {
            0x11223344U, 0x55667788U, 0x99AABBCCU, 0xDDEEFF00U,
            0x11223344U, 0x55667788U, 0x99AABBCCU, 0xDDEEFF00U
        };
        uint8_t dummy_u8[4] = { 0U, 0U, 0U, 0U };
        uint8_t bad_end[4] = { 255U, 255U, 255U, 255U };
        uint32_t dummy_u32[4] = { 0U, 0U, 0U, 0U };
        int16_t dummy_i16[4] = { 0, 0, 0, 0 };
        gpui_avx512_blend_quad_lut_band_rgba8(nullptr);
        gpui_avx512_blend_shadow_black_lut_band_rgba8(nullptr);
        const gpui_quad_lut_band_args_t q_cases[] = {
            { dummy_fb, 4U, 0, 4, 1, 1, 2, true, 0, 4, 1, 1U, dummy_u8, dummy_u8, dummy_u32, dummy_u32, dummy_u32, dummy_i16, dummy_i16 },
            { dummy_fb, 4U, -1, 4, 0, 2, 2, true, 0, 4, 1, 1U, dummy_u8, dummy_u8, dummy_u32, dummy_u32, dummy_u32, dummy_i16, dummy_i16 },
            { dummy_fb, 4U, 0, 4, 0, 2, 2, true, 0, 4, 2, 1U, dummy_u8, bad_end, dummy_u32, dummy_u32, dummy_u32, dummy_i16, dummy_i16 },
            { dummy_fb, 2U, 0, 4, 0, 2, 2, true, 0, 4, 1, 1U, dummy_u8, bad_end, dummy_u32, dummy_u32, dummy_u32, dummy_i16, dummy_i16 },
            { dummy_fb, 4U, 0, 4, 0, 2, INT32_MIN, true, INT32_MIN, INT32_MAX, 2, 2U, dummy_u8, bad_end, dummy_u32, dummy_u32, dummy_u32, dummy_i16, dummy_i16 },
            { dummy_fb, 4U, 0, 4, 0, 2, 2, true, 2, 3, 2, 2U, dummy_u8, bad_end, dummy_u32, dummy_u32, dummy_u32, dummy_i16, dummy_i16 },
            { dummy_fb, 4U, 0, 4, 0, 2, 2, true, 2, 3, 2, 2U, dummy_u8, bad_end, dummy_u32, dummy_u32, dummy_u32, nullptr, dummy_i16 },
        };
        for (size_t ci = 0U; ci < sizeof(q_cases) / sizeof(q_cases[0]); ++ci) {
            gpui_avx512_blend_quad_lut_band_rgba8(&q_cases[ci]);
        }
        const gpui_shadow_lut_band_args_t s_cases[] = {
            { dummy_fb, 4U, 0, 4, -1, 2, 2, false, 0, 4, 1, 1U, dummy_u8, dummy_u8, dummy_u32, dummy_u32, dummy_u32 },
            { dummy_fb, 4U, 0, 4, 0, 2, 2, false, 0, 4, 0, 1U, dummy_u8, dummy_u8, dummy_u32, dummy_u32, dummy_u32 },
            { dummy_fb, 4U, 0, 4, 0, 2, INT32_MIN, true, INT32_MIN, INT32_MAX, 2, 2U, dummy_u8, bad_end, dummy_u32, dummy_u32, dummy_u32 },
            { dummy_fb, 4U, 0, 4, 0, 2, 0, false, 2, 3, 2, 2U, dummy_u8, bad_end, dummy_u32, dummy_u32, dummy_u32 },
            { dummy_fb, 4U, 0, 4, 0, 2, 0, false, 2, 3, 2, 2U, dummy_u8, bad_end, dummy_u32, nullptr, dummy_u32 },
        };
        for (size_t ci = 0U; ci < sizeof(s_cases) / sizeof(s_cases[0]); ++ci) {
            gpui_avx512_blend_shadow_black_lut_band_rgba8(&s_cases[ci]);
        }
        TEST_ASSERT_EQ_U64(dummy_fb[0], 0x11223344U);
        TEST_ASSERT_EQ_U64(dummy_fb[3], 0xDDEEFF00U);
    }
#endif

    /* 4. Full-scene bit-exact differential test against scalar ref_sdf across:
     *    circles (L==R, T==B), odd dimensions (half-integer cx/cy), fractional integer-corner & non-integer-corner,
     *    10 distinct styles (FIFO cache eviction > 4 slots), large rad+blur>48, rad<bw, viewport clipping,
     *    transparent bg + opaque border, transparent border + opaque bg, colored & black shadows + opaque cover! */
    gpui_arena_t arena;
    TEST_ASSERT_EQ_U64(gpui_arena_init(&arena, 2U * 1024U * 1024U, 256U * 1024U), GPUI_OK);
    const uint32_t W = 224U, H = 224U;
    gpui_renderer_t *r = gpui_renderer_create(GPUI_BACKEND_SOFTWARE_SIMD, W, H, gpui_allocator_system());
    TEST_ASSERT(r != nullptr);
    const uint32_t clear_rgba = gpui_rgba8(15U, 23U, 42U, 255U);

    const gpui_quad_t qcases[10] = {
        /* 0: exact circle (L==R, T==B) */
        { .bounds = { 20.0f, 20.0f, 28.0f, 28.0f }, .bg_rgba = gpui_rgba8(56U, 189U, 248U, 235U), .border_rgba = gpui_rgba8(255U, 255U, 255U, 200U), .corner_radius = 14.0f, .border_width = 2.0f },
        /* 1: odd width & height -> half-integer cx/cy/hx_r/hy_r, exact integer L/R/T/B */
        { .bounds = { 17.0f, 23.0f, 113.0f, 65.0f }, .bg_rgba = gpui_rgba8(30U, 41U, 59U, 235U), .border_rgba = gpui_rgba8(56U, 189U, 248U, 180U), .corner_radius = 14.0f, .border_width = 1.5f },
        /* 2: fractional box + fractional rad yielding integer L/R/T/B */
        { .bounds = { 16.5f, 18.5f, 112.0f, 64.0f }, .bg_rgba = gpui_rgba8(99U, 102U, 241U, 220U), .border_rgba = gpui_rgba8(248U, 250U, 252U, 180U), .corner_radius = 14.5f, .border_width = 2.5f },
        /* 3: non-integer corner fallback */
        { .bounds = { 16.25f, 18.75f, 110.0f, 62.0f }, .bg_rgba = gpui_rgba8(16U, 185U, 129U, 240U), .border_rgba = gpui_rgba8(255U, 255U, 255U, 160U), .corner_radius = 12.0f, .border_width = 1.5f },
        /* 4: opaque bw=0 */
        { .bounds = { 48.0f, 48.0f, 96.0f, 80.0f }, .bg_rgba = gpui_rgba8(244U, 63U, 94U, 255U), .border_rgba = 0U, .corner_radius = 20.0f, .border_width = 0.0f },
        /* 5: rad < bw fallback */
        { .bounds = { 30.0f, 30.0f, 80.0f, 60.0f }, .bg_rgba = gpui_rgba8(234U, 179U, 8U, 230U), .border_rgba = gpui_rgba8(15U, 23U, 42U, 255U), .corner_radius = 3.0f, .border_width = 6.0f },
        /* 6: large rad > CORNER_LUT_MAX_E fallback */
        { .bounds = { 10.0f, 10.0f, 140.0f, 120.0f }, .bg_rgba = gpui_rgba8(168U, 85U, 247U, 200U), .border_rgba = gpui_rgba8(255U, 255U, 255U, 220U), .corner_radius = 52.0f, .border_width = 2.0f },
        /* 7: viewport clipped negative origin */
        { .bounds = { -12.0f, -8.0f, 96.0f, 84.0f }, .bg_rgba = gpui_rgba8(20U, 184U, 166U, 225U), .border_rgba = gpui_rgba8(226U, 232U, 240U, 200U), .corner_radius = 16.0f, .border_width = 2.0f },
        /* 8: transparent bg_rgba + opaque border (Audit LOW #5) */
        { .bounds = { 24.0f, 24.0f, 96.0f, 72.0f }, .bg_rgba = gpui_rgba8(0U, 0U, 0U, 0U), .border_rgba = gpui_rgba8(56U, 189U, 248U, 255U), .corner_radius = 14.0f, .border_width = 2.0f },
        /* 9: opaque bg_rgba + transparent border (Audit LOW #5) */
        { .bounds = { 24.0f, 24.0f, 96.0f, 72.0f }, .bg_rgba = gpui_rgba8(236U, 72U, 153U, 255U), .border_rgba = gpui_rgba8(255U, 255U, 255U, 0U), .corner_radius = 14.0f, .border_width = 2.0f },
    };
    for (int qi = 0; qi < 10; ++qi) {
        gpui_arena_reset(&arena);
        gpui_scene_t sc;
        TEST_ASSERT_EQ_U64(gpui_scene_begin(&sc, &arena, (float)W, (float)H, 16U, 4U), GPUI_OK);
        /* Push same style twice to exercise both LUT miss and LUT hit */
        TEST_ASSERT_EQ_U64(gpui_scene_push_quad(&sc, &qcases[qi]), GPUI_OK);
        gpui_quad_t q2 = qcases[qi];
        q2.bounds.x += 40.0f;
        q2.bounds.y += 40.0f;
        TEST_ASSERT_EQ_U64(gpui_scene_push_quad(&sc, &q2), GPUI_OK);
        gpui_scene_finish(&sc);
        TEST_ASSERT_EQ_U64(gpui_renderer_render(r, &sc, clear_rgba, nullptr, 0U, 0U), GPUI_OK);

        const uint32_t *fb = gpui_renderer_framebuffer(r, nullptr, nullptr);
        const gpui_quad_t pair[2] = { qcases[qi], q2 };
        for (uint32_t y = 0U; y < H; ++y) {
            for (uint32_t x = 0U; x < W; ++x) {
                uint32_t expected = gpui_rgba8_premultiply(clear_rgba);
                for (int pi = 0; pi < 2; ++pi) {
                    const gpui_quad_t *q = &pair[pi];
                    if ((float)x >= floorf(q->bounds.x) && (float)x < ceilf(q->bounds.x + q->bounds.w) &&
                        (float)y >= floorf(q->bounds.y) && (float)y < ceilf(q->bounds.y + q->bounds.h)) {
                        float hx = q->bounds.w * 0.5f, hy = q->bounds.h * 0.5f;
                        float cx = q->bounds.x + hx, cy = q->bounds.y + hy;
                        float rad = q->corner_radius > (hx < hy ? hx : hy) ? (hx < hy ? hx : hy) : q->corner_radius;
                        float d = ref_sdf((float)x + 0.5f, (float)y + 0.5f, cx, cy, hx, hy, rad);
                        if (d < 0.5f) {
                            uint32_t bg_p = gpui_rgba8_premultiply(q->bg_rgba);
                            uint32_t bdr_p = q->border_width > 0.0f ? gpui_rgba8_premultiply(q->border_rgba) : bg_p;
                            bool is_bdr = (q->border_width > 0.0f && d > -q->border_width);
                            uint32_t col = (d <= -0.5f)
                                ? (is_bdr ? bdr_p : bg_p)
                                : ref_scale_alpha(is_bdr ? q->border_rgba : q->bg_rgba, (uint32_t)((0.5f - d) * 255.0f));
                            expected = ref_blend_premul(expected, col);
                        }
                    }
                }
                TEST_ASSERT_EQ_U64(fb[y * W + x], expected);
            }
        }
    }

    /* 5. Shadow LUT differential test: 6 distinct shadow styles (triggers cache eviction > 4 slots),
     *    black + colored, odd sizes, rad=0, opaque cover overlapping corner band, and rad+blur>48 fallback */
    const gpui_shadow_t scases[6] = {
        { .bounds = { 24.0f, 24.0f, 113.0f, 65.0f }, .color_rgba = gpui_rgba8(0U, 0U, 0U, 96U), .corner_radius = 14.0f, .blur_radius = 14.0f, .offset_x = 0.0f, .offset_y = 6.0f },
        { .bounds = { 30.0f, 28.0f, 96.0f, 72.0f }, .color_rgba = gpui_rgba8(56U, 189U, 248U, 140U), .corner_radius = 16.0f, .blur_radius = 12.0f, .offset_x = 4.0f, .offset_y = 4.0f },
        { .bounds = { 40.0f, 40.0f, 32.0f, 32.0f }, .color_rgba = gpui_rgba8(0U, 0U, 0U, 180U), .corner_radius = 16.0f, .blur_radius = 10.0f, .offset_x = 0.0f, .offset_y = 0.0f },
        { .bounds = { 20.0f, 20.0f, 100.0f, 60.0f }, .color_rgba = gpui_rgba8(0U, 0U, 0U, 110U), .corner_radius = 0.0f, .blur_radius = 14.0f, .offset_x = 2.0f, .offset_y = 5.0f },
        { .bounds = { -8.0f, -6.0f, 90.0f, 70.0f }, .color_rgba = gpui_rgba8(244U, 63U, 94U, 120U), .corner_radius = 10.0f, .blur_radius = 14.0f, .offset_x = 0.0f, .offset_y = 4.0f },
        { .bounds = { 50.0f, 50.0f, 96.0f, 80.0f }, .color_rgba = gpui_rgba8(0U, 0U, 0U, 100U), .corner_radius = 28.0f, .blur_radius = 28.0f, .offset_x = 0.0f, .offset_y = 4.0f },
    };
    const gpui_quad_t cover_corner = {
        .bounds = { 30.0f, 22.0f, 80.0f, 48.0f },
        .bg_rgba = gpui_rgba8(30U, 41U, 59U, 255U),
        .border_rgba = 0U,
        .corner_radius = 0.0f,
        .border_width = 0.0f,
    };
    for (int si = 0; si < 6; ++si) {
        gpui_arena_reset(&arena);
        gpui_scene_t sc;
        TEST_ASSERT_EQ_U64(gpui_scene_begin(&sc, &arena, (float)W, (float)H, 16U, 4U), GPUI_OK);
        TEST_ASSERT_EQ_U64(gpui_scene_push_shadow(&sc, &scases[si]), GPUI_OK);
        if (si == 0 || si == 1) {
            TEST_ASSERT_EQ_U64(gpui_scene_push_quad(&sc, &cover_corner), GPUI_OK);
        }
        gpui_scene_finish(&sc);
        TEST_ASSERT_EQ_U64(gpui_renderer_render(r, &sc, clear_rgba, nullptr, 0U, 0U), GPUI_OK);

        const uint32_t *fb = gpui_renderer_framebuffer(r, nullptr, nullptr);
        const gpui_shadow_t *s = &scases[si];
        float shx = s->bounds.w * 0.5f, shy = s->bounds.h * 0.5f;
        float scx = s->bounds.x + shx + s->offset_x, scy = s->bounds.y + shy + s->offset_y;
        float inv_blur = 1.0f / s->blur_radius;
        uint32_t cov_p = gpui_rgba8_premultiply(cover_corner.bg_rgba);
        for (uint32_t y = 0U; y < H; ++y) {
            for (uint32_t x = 0U; x < W; ++x) {
                uint32_t expected = gpui_rgba8_premultiply(clear_rgba);
                float sd = ref_sdf((float)x + 0.5f, (float)y + 0.5f, scx, scy, shx, shy, s->corner_radius);
                if (sd < s->blur_radius) {
                    float t = 1.0f - ((sd > 0.0f ? sd : 0.0f) * inv_blur);
                    uint32_t scol = ref_scale_alpha(s->color_rgba, (uint32_t)((t * t) * 255.0f));
                    expected = ref_blend_premul(expected, scol);
                }
                if ((si == 0 || si == 1) &&
                    (float)x >= cover_corner.bounds.x && (float)x < cover_corner.bounds.x + cover_corner.bounds.w &&
                    (float)y >= cover_corner.bounds.y && (float)y < cover_corner.bounds.y + cover_corner.bounds.h) {
                    expected = ref_blend_premul(expected, cov_p);
                }
                TEST_ASSERT_EQ_U64(fb[y * W + x], expected);
            }
        }
    }

    /* 6. Giant scrolled box centered near origin (cx=0 < 1e6, hx_r=1e10) — Audit HIGH #2 UBSan regression */
    gpui_arena_reset(&arena);
    gpui_scene_t sc_giant;
    TEST_ASSERT_EQ_U64(gpui_scene_begin(&sc_giant, &arena, (float)W, (float)H, 8U, 4U), GPUI_OK);
    gpui_shadow_t giant_sh = {
        .bounds = { -1e10f, 10.0f, 2e10f, 80.0f },
        .color_rgba = gpui_rgba8(0U, 0U, 0U, 100U),
        .corner_radius = 12.0f,
        .blur_radius = 10.0f,
        .offset_x = 0.0f,
        .offset_y = 4.0f,
    };
    gpui_quad_t giant_q = {
        .bounds = { -1e10f, 10.0f, 2e10f, 80.0f },
        .bg_rgba = gpui_rgba8(40U, 70U, 120U, 240U),
        .border_rgba = gpui_rgba8(200U, 220U, 255U, 255U),
        .corner_radius = 12.0f,
        .border_width = 2.0f,
    };
    TEST_ASSERT_EQ_U64(gpui_scene_push_shadow(&sc_giant, &giant_sh), GPUI_OK);
    TEST_ASSERT_EQ_U64(gpui_scene_push_quad(&sc_giant, &giant_q), GPUI_OK);
    gpui_scene_finish(&sc_giant);
    TEST_ASSERT_EQ_U64(gpui_renderer_render(r, &sc_giant, clear_rgba, nullptr, 0U, 0U), GPUI_OK);
    TEST_ASSERT(gpui_renderer_stats(r).last_pixels_shaded > 0U);

    gpui_renderer_destroy(r);
    gpui_arena_destroy(&arena);
}

static void test_opt17_zero_plt_rounding_and_occlusion_edge_cases(void) {
    gpui_arena_t arena;
    TEST_ASSERT_EQ_U64(gpui_arena_init(&arena, 1024U * 1024U, 256U * 1024U), GPUI_OK);

    /* 1. Non-64-multiple framebuffer (100x100 -> bottom-right edge tile is 36x36):
     *    Opaque 40x40 quad covering [64..100, 64..100] MUST trigger edge-tile occlusion bit-exactly! */
    const uint32_t W = 100U, H = 100U;
    gpui_renderer_t *r = gpui_renderer_create(GPUI_BACKEND_SOFTWARE_SIMD, W, H, gpui_allocator_system());
    TEST_ASSERT(r != nullptr);
    const uint32_t clear_rgba = gpui_rgba8(10U, 20U, 30U, 255U);
    gpui_scene_t sc;
    TEST_ASSERT_EQ_U64(gpui_scene_begin(&sc, &arena, (float)W, (float)H, 16U, 16U), GPUI_OK);
    gpui_quad_t underneath = { .bounds = { 64.0f, 64.0f, 36.0f, 36.0f }, .bg_rgba = gpui_rgba8(255U, 0U, 0U, 180U) };
    gpui_quad_t edge_cover = { .bounds = { 60.0f, 60.0f, 40.0f, 40.0f }, .bg_rgba = gpui_rgba8(0U, 200U, 100U, 255U) };
    TEST_ASSERT_EQ_U64(gpui_scene_push_quad(&sc, &underneath), GPUI_OK);
    TEST_ASSERT_EQ_U64(gpui_scene_push_quad(&sc, &edge_cover), GPUI_OK);
    gpui_scene_finish(&sc);
    TEST_ASSERT_EQ_U64(gpui_renderer_render(r, &sc, clear_rgba, nullptr, 0U, 0U), GPUI_OK);
    const uint32_t *fb = gpui_renderer_framebuffer(r, nullptr, nullptr);
    uint32_t want_cover = gpui_rgba8_premultiply(edge_cover.bg_rgba);
    for (uint32_t y = 64U; y < 100U; ++y) {
        for (uint32_t x = 64U; x < 100U; ++x) {
            TEST_ASSERT_EQ_U64(fb[y * W + x], want_cover);
        }
    }

    /* 2. Exact lroundf edge cases for sprite bounds: 0.49999997f -> 0, 0.5f -> 1, -0.49999997f -> 0, -0.5f -> -1 */
    uint8_t atlas[16];
    memset(atlas, 255, sizeof(atlas));
    gpui_arena_reset(&arena);
    TEST_ASSERT_EQ_U64(gpui_scene_begin(&sc, &arena, (float)W, (float)H, 4U, 8U), GPUI_OK);
    const float xs[4] = { 10.4999990f, 20.5f, 30.4999981f, -0.5f };
    const float ys[4] = { 10.4999990f, 20.5f, 30.5f, -0.49999997f };
    for (int i = 0; i < 4; ++i) {
        gpui_mono_sprite_t sp = {
            .bounds = { xs[i], ys[i], 2.0f, 2.0f },
            .atlas_x = 0U, .atlas_y = 0U, .atlas_w = 2U, .atlas_h = 2U,
            .color_rgba = gpui_rgba8(255U, 255U, 255U, 255U),
        };
        TEST_ASSERT_EQ_U64(gpui_scene_push_mono_sprite(&sc, &sp), GPUI_OK);
    }
    gpui_scene_finish(&sc);
    TEST_ASSERT_EQ_U64(gpui_renderer_render(r, &sc, clear_rgba, atlas, 4U, 4U), GPUI_OK);
    fb = gpui_renderer_framebuffer(r, nullptr, nullptr);
    const uint32_t white = gpui_rgba8(255U, 255U, 255U, 255U);
    const uint32_t bg = gpui_rgba8_premultiply(clear_rgba);
    /* 10.499999f rounds to 10 (not 11!) */
    TEST_ASSERT_EQ_U64(fb[10U * W + 10U], white);
    TEST_ASSERT_EQ_U64(fb[10U * W + 12U], bg);
    /* 20.5f rounds to 21 */
    TEST_ASSERT_EQ_U64(fb[21U * W + 21U], white);
    TEST_ASSERT_EQ_U64(fb[20U * W + 20U], bg);
    /* (-0.5f, -0.49999997f) rounds to (-1, 0): pixel (0, 0) and (0, 1) covered, (1, 0) not covered */
    TEST_ASSERT_EQ_U64(fb[0U * W + 0U], white);
    TEST_ASSERT_EQ_U64(fb[1U * W + 0U], white);
    TEST_ASSERT_EQ_U64(fb[0U * W + 1U], bg);

    /* 3. Sub-ULP float32 round-up occlusion check (Audit LOW #2): 64.0f + nextafterf(64.0f, 0.0f) == 128.0f */
    gpui_renderer_t *r128 = gpui_renderer_create(GPUI_BACKEND_SOFTWARE_SIMD, 128U, 128U, gpui_allocator_system());
    TEST_ASSERT(r128 != nullptr);
    gpui_arena_reset(&arena);
    TEST_ASSERT_EQ_U64(gpui_scene_begin(&sc, &arena, 128.0f, 128.0f, 8U, 4U), GPUI_OK);
    gpui_quad_t sub_under = { .bounds = { 64.0f, 64.0f, 64.0f, 64.0f }, .bg_rgba = gpui_rgba8(200U, 20U, 20U, 180U) };
    gpui_quad_t sub_cover = { .bounds = { 64.0f, 64.0f, nextafterf(64.0f, 0.0f), 64.0f }, .bg_rgba = gpui_rgba8(16U, 185U, 129U, 255U) };
    TEST_ASSERT_EQ_U64(gpui_scene_push_quad(&sc, &sub_under), GPUI_OK);
    TEST_ASSERT_EQ_U64(gpui_scene_push_quad(&sc, &sub_cover), GPUI_OK);
    gpui_scene_finish(&sc);
    TEST_ASSERT_EQ_U64(gpui_renderer_render(r128, &sc, clear_rgba, nullptr, 0U, 0U), GPUI_OK);
    /* Occlusion must skip sub_under, shading exactly 64*64 = 4096 pixels! */
    TEST_ASSERT_EQ_U64(gpui_renderer_stats(r128).last_pixels_shaded, 4096U);
    gpui_renderer_destroy(r128);

    gpui_renderer_destroy(r);
    gpui_arena_destroy(&arena);
}

static void test_opt18_midband_lut_and_black_row_repeat(void) {
    /* 1. Direct width-sweep {0, 1..33, 48} x rows {0, 1, 5} bit-exact differential test
     * for gpui_avx512_blend_black_row_repeat_u8_rgba8 and gpui_avx2_blend_black_row_repeat_u8_rgba8 */
#if defined(__x86_64__) || defined(_M_X64)
    const size_t widths[35] = {
        0U, 1U, 2U, 3U, 4U, 5U, 6U, 7U, 8U, 9U, 10U, 11U, 12U, 13U, 14U, 15U, 16U,
        17U, 18U, 19U, 20U, 21U, 22U, 23U, 24U, 25U, 26U, 27U, 28U, 29U, 30U, 31U, 32U, 33U, 48U
    };
    const size_t row_counts[3] = { 0U, 1U, 5U };
    const size_t stride = 56U;
    uint8_t sa_patterns[3][48];
    for (size_t i = 0U; i < 48U; ++i) {
        sa_patterns[0][i] = 0U; /* all-zero early skip */
        sa_patterns[1][i] = (i % 5U == 0U) ? 0U : (i % 7U == 0U) ? 255U : (uint8_t)(1U + ((i * 37U) % 254U));
        sa_patterns[2][i] = (uint8_t)(255U - i * 4U); /* all non-zero dense */
    }
    for (int pi = 0; pi < 3; ++pi) {
        for (size_t wi = 0U; wi < 35U; ++wi) {
            size_t w = widths[wi];
            for (size_t ri = 0U; ri < 3U; ++ri) {
                size_t rows = row_counts[ri];
                uint32_t ref[6U * 56U], a2[6U * 56U], a5[6U * 56U];
                for (size_t i = 0U; i < 6U * 56U; ++i) {
                    uint32_t px;
                    if (i % 19U == 0U) {
                        px = 0x00FFFFFFU; /* non-canonical RGB > A */
                    } else if (i % 23U == 0U) {
                        px = 0xFFFFFFFFU;
                    } else {
                        px = gpui_rgba8_premultiply(gpui_rgba8(
                            (uint8_t)((i * 13U + 17U) & 0xFFU),
                            (uint8_t)((i * 29U + 5U) & 0xFFU),
                            (uint8_t)((255U - i * 3U) & 0xFFU),
                            (uint8_t)(120U + (i % 136U))));
                    }
                    ref[i] = a2[i] = a5[i] = px;
                }
                for (size_t y = 0U; y < rows; ++y) {
                    for (size_t x = 0U; x < w; ++x) {
                        uint32_t sa = (uint32_t)sa_patterns[pi][x];
                        ref[y * stride + x] = ref_blend_premul(ref[y * stride + x], sa << 24U);
                    }
                }
                if (gpui_simd_level_supported(GPUI_SIMD_LEVEL_AVX2)) {
                    gpui_avx2_blend_black_row_repeat_u8_rgba8(a2, stride, sa_patterns[pi], w, rows);
                    TEST_ASSERT(memcmp(a2, ref, sizeof(ref)) == 0);
                }
                if (gpui_simd_level_supported(GPUI_SIMD_LEVEL_AVX512)) {
                    gpui_avx512_blend_black_row_repeat_u8_rgba8(a5, stride, sa_patterns[pi], w, rows);
                    TEST_ASSERT(memcmp(a5, ref, sizeof(ref)) == 0);
                }
            }
        }
    }
#endif

    /* 2. Exact pixel-by-pixel mathematical SDF reference check exercising OPT-18A:
     * - quad middle-band LUT (bordered, borderless, rad==bw, bg alpha=0, border alpha=0, L==R, clipped)
     * - shadow middle-band LUT (black & colored, uncovered & opaque-covered)
     * - covered black-shadow corner band split incl. Audit CRITICAL #1 pill cover (skip_top > skip_bottom)! */
    gpui_arena_t arena;
    TEST_ASSERT_EQ_U64(gpui_arena_init(&arena, 2U * 1024U * 1024U, 65536U), GPUI_OK);
    const uint32_t W = 256U, H = 256U;
    const uint32_t clear_rgba = gpui_rgba8(24U, 32U, 48U, 255U);

    gpui_scene_t sc;
    TEST_ASSERT_EQ_U64(gpui_scene_begin(&sc, &arena, (float)W, (float)H, 64U, 16U), GPUI_OK);

    /* Card 1: Opaque cover + positive offset_y black shadow (covers top corner band & mid-band) */
    gpui_shadow_t s1 = {
        .bounds = { 40.0f, 36.0f, 108.0f, 84.0f },
        .color_rgba = gpui_rgba8(0U, 0U, 0U, 112U),
        .corner_radius = 12.0f,
        .blur_radius = 14.0f,
        .offset_x = 3.0f,
        .offset_y = 6.0f,
    };
    gpui_quad_t q1 = {
        .bounds = { 40.0f, 36.0f, 108.0f, 84.0f },
        .bg_rgba = gpui_rgba8(240U, 244U, 248U, 255U),
        .border_rgba = gpui_rgba8(56U, 189U, 248U, 220U),
        .corner_radius = 12.0f,
        .border_width = 2.0f,
    };
    TEST_ASSERT_EQ_U64(gpui_scene_push_shadow(&sc, &s1), GPUI_OK);
    TEST_ASSERT_EQ_U64(gpui_scene_push_quad(&sc, &q1), GPUI_OK);

    /* Card 2: Opaque cover + negative offset_y black shadow (covers bottom corner band & mid-band) */
    gpui_shadow_t s2 = {
        .bounds = { 120.0f, 130.0f, 100.0f, 80.0f },
        .color_rgba = gpui_rgba8(0U, 0U, 0U, 160U),
        .corner_radius = 10.0f,
        .blur_radius = 12.0f,
        .offset_x = -4.0f,
        .offset_y = -5.0f,
    };
    gpui_quad_t q2 = {
        .bounds = { 120.0f, 130.0f, 100.0f, 80.0f },
        .bg_rgba = gpui_rgba8(30U, 41U, 59U, 255U),
        .border_rgba = gpui_rgba8(16U, 185U, 129U, 255U),
        .corner_radius = 10.0f,
        .border_width = 0.0f,
    };
    TEST_ASSERT_EQ_U64(gpui_scene_push_shadow(&sc, &s2), GPUI_OK);
    TEST_ASSERT_EQ_U64(gpui_scene_push_quad(&sc, &q2), GPUI_OK);

    /* Card 3: Colored non-black shadow + translucent card with rad == bw + clip cutting mid-band */
    gpui_shadow_t s3 = {
        .bounds = { 16.0f, 144.0f, 92.0f, 76.0f },
        .clip = { 24.0f, 140.0f, 78.0f, 82.0f },
        .color_rgba = gpui_rgba8(99U, 102U, 241U, 140U),
        .corner_radius = 8.0f,
        .blur_radius = 10.0f,
        .offset_x = 0.0f,
        .offset_y = 4.0f,
    };
    gpui_quad_t q3 = {
        .bounds = { 16.0f, 144.0f, 92.0f, 76.0f },
        .clip = { 24.0f, 140.0f, 78.0f, 82.0f },
        .bg_rgba = gpui_rgba8(51U, 65U, 85U, 180U),
        .border_rgba = gpui_rgba8(244U, 63U, 94U, 200U),
        .corner_radius = 6.0f,
        .border_width = 6.0f,
    };
    TEST_ASSERT_EQ_U64(gpui_scene_push_clip(&sc, s3.clip), GPUI_OK);
    TEST_ASSERT_EQ_U64(gpui_scene_push_shadow(&sc, &s3), GPUI_OK);
    TEST_ASSERT_EQ_U64(gpui_scene_push_quad(&sc, &q3), GPUI_OK);
    gpui_scene_pop_clip(&sc);

    /* Card 4: Audit CRITICAL #1 regression — opaque pill button (h=20, rad=10 -> skip_top=61 > skip_bottom=59)
     * with black shadow across tile boundary [40, 64) so uncovered rows [59, 61) must NOT double-blend! */
    gpui_shadow_t s4 = {
        .bounds = { 50.0f, 50.0f, 120.0f, 20.0f },
        .color_rgba = gpui_rgba8(0U, 0U, 0U, 128U),
        .corner_radius = 10.0f,
        .blur_radius = 10.0f,
        .offset_x = 0.0f,
        .offset_y = 2.0f,
    };
    gpui_quad_t q4 = {
        .bounds = { 50.0f, 50.0f, 120.0f, 20.0f },
        .bg_rgba = gpui_rgba8(255U, 255U, 255U, 255U),
        .corner_radius = 10.0f,
        .border_width = 0.0f,
    };
    TEST_ASSERT_EQ_U64(gpui_scene_push_shadow(&sc, &s4), GPUI_OK);
    TEST_ASSERT_EQ_U64(gpui_scene_push_quad(&sc, &q4), GPUI_OK);

    /* Card 5: Transparent bg (alpha=0) + opaque border in quad middle-band LUT */
    gpui_shadow_t s5 = {
        .bounds = { 170.0f, 16.0f, 64.0f, 48.0f },
        .color_rgba = gpui_rgba8(0U, 0U, 0U, 0U),
        .corner_radius = 8.0f,
        .blur_radius = 4.0f,
    };
    gpui_quad_t q5 = {
        .bounds = { 170.0f, 16.0f, 64.0f, 48.0f },
        .bg_rgba = gpui_rgba8(123U, 45U, 67U, 0U),
        .border_rgba = gpui_rgba8(250U, 204U, 21U, 255U),
        .corner_radius = 8.0f,
        .border_width = 2.0f,
    };
    TEST_ASSERT_EQ_U64(gpui_scene_push_quad(&sc, &q5), GPUI_OK);

    /* Card 6: Transparent border (alpha=0) + opaque bg, L == R (hx_r == 0 vertical capsule) */
    gpui_shadow_t s6 = {
        .bounds = { 216.0f, 76.0f, 16.0f, 44.0f },
        .color_rgba = gpui_rgba8(0U, 0U, 0U, 0U),
        .corner_radius = 8.0f,
        .blur_radius = 4.0f,
    };
    gpui_quad_t q6 = {
        .bounds = { 216.0f, 76.0f, 16.0f, 44.0f },
        .bg_rgba = gpui_rgba8(56U, 189U, 248U, 255U),
        .border_rgba = gpui_rgba8(255U, 0U, 0U, 0U),
        .corner_radius = 8.0f,
        .border_width = 2.0f,
    };
    TEST_ASSERT_EQ_U64(gpui_scene_push_quad(&sc, &q6), GPUI_OK);
    gpui_scene_finish(&sc);

    /* Compute exact mathematical pixel-by-pixel reference for all 6 shadow+quad pairs! */
    uint32_t *ref_fb = (uint32_t *)malloc((size_t)W * (size_t)H * sizeof(uint32_t));
    TEST_ASSERT(ref_fb != nullptr);
    const uint32_t bg_p = gpui_rgba8_premultiply(clear_rgba);
    const gpui_shadow_t shadows[6] = { s1, s2, s3, s4, s5, s6 };
    const gpui_quad_t quads[6] = { q1, q2, q3, q4, q5, q6 };
    for (uint32_t y = 0U; y < H; ++y) {
        for (uint32_t x = 0U; x < W; ++x) {
            uint32_t px = bg_p;
            float pxf = (float)x + 0.5f;
            float pyf = (float)y + 0.5f;
            for (int ci = 0; ci < 6; ++ci) {
                const gpui_shadow_t *s = &shadows[ci];
                bool in_sclip = (s->clip.w <= 0.0f) ||
                    ((float)x >= s->clip.x && (float)x < s->clip.x + s->clip.w &&
                     (float)y >= s->clip.y && (float)y < s->clip.y + s->clip.h);
                if (in_sclip && (s->color_rgba >> 24U) != 0U) {
                    float shx = s->bounds.w * 0.5f, shy = s->bounds.h * 0.5f;
                    float scx = s->bounds.x + shx + s->offset_x;
                    float scy = s->bounds.y + shy + s->offset_y;
                    float sd = ref_sdf(pxf, pyf, scx, scy, shx, shy, s->corner_radius);
                    if (sd < s->blur_radius) {
                        float inv_blur = 1.0f / s->blur_radius;
                        float t = 1.0f - ((sd > 0.0f ? sd : 0.0f) * inv_blur);
                        uint32_t scol = ref_scale_alpha(s->color_rgba, (uint32_t)((t * t) * 255.0f));
                        px = ref_blend_premul(px, scol);
                    }
                }
                const gpui_quad_t *q = &quads[ci];
                bool in_q = (float)x >= q->bounds.x && (float)x < q->bounds.x + q->bounds.w &&
                            (float)y >= q->bounds.y && (float)y < q->bounds.y + q->bounds.h;
                bool in_qclip = (q->clip.w <= 0.0f) ||
                    ((float)x >= q->clip.x && (float)x < q->clip.x + q->clip.w &&
                     (float)y >= q->clip.y && (float)y < q->clip.y + q->clip.h);
                if (in_q && in_qclip) {
                    float qhx = q->bounds.w * 0.5f, qhy = q->bounds.h * 0.5f;
                    float qcx = q->bounds.x + qhx, qcy = q->bounds.y + qhy;
                    float qd = ref_sdf(pxf, pyf, qcx, qcy, qhx, qhy, q->corner_radius);
                    if (qd < 0.5f) {
                        bool is_b = (q->border_width > 0.0f && qd > -q->border_width);
                        uint32_t col = is_b ? q->border_rgba : q->bg_rgba;
                        uint32_t qcol = (qd <= -0.5f)
                            ? gpui_rgba8_premultiply(col)
                            : ref_scale_alpha(col, (uint32_t)((0.5f - qd) * 255.0f));
                        px = ref_blend_premul(px, qcol);
                    }
                }
            }
            ref_fb[y * W + x] = px;
        }
    }

    gpui_renderer_t *r = gpui_renderer_create(GPUI_BACKEND_SOFTWARE_SIMD, W, H, gpui_allocator_system());
    TEST_ASSERT(r != nullptr);
    TEST_ASSERT_EQ_U64(gpui_renderer_render(r, &sc, clear_rgba, nullptr, 0U, 0U), GPUI_OK);
    const uint32_t *fb = gpui_renderer_framebuffer(r, nullptr, nullptr);
    for (uint32_t i = 0U; i < W * H; ++i) {
        TEST_ASSERT_EQ_U64(fb[i], ref_fb[i]);
    }
    TEST_ASSERT(gpui_renderer_stats(r).last_pixels_shaded > 0U);
    gpui_renderer_destroy(r);
    free(ref_fb);
    gpui_arena_destroy(&arena);
}

static void test_opt19_avx512_glyph16_and_tile_scratchpad_bit_exact(void) {
#if defined(__x86_64__) || defined(_M_X64)
    /* 1. Exhaustive bit-exact differential test of OPT-19A 16-wide AVX-512 glyph blitter
     *    (widths 0..35, sparse 0/255 solid-stem rows, all-zero veff16 chunk for sa=1,
     *     sa=0/rows=0 guards, dst extremes 0x00000000/0xFFFFFFFF, exact-size heap ASan buffers) */
    if (gpui_simd_level_supported(GPUI_SIMD_LEVEL_AVX512)) {
        const uint32_t colors[5] = {
            gpui_rgba8(240U, 244U, 248U, 255U), /* opaque bright text */
            gpui_rgba8(18U, 130U, 250U, 255U),  /* opaque saturated */
            gpui_rgba8(230U, 95U, 45U, 192U),   /* translucent alpha */
            gpui_rgba8(120U, 200U, 80U, 1U),    /* minimal non-zero alpha -> all-zero veff16 */
            gpui_rgba8(255U, 255U, 255U, 0U),   /* sa == 0 no-op guard */
        };
        const size_t rows = 8U;
        for (size_t ci = 0U; ci < 5U; ++ci) {
            uint32_t col = colors[ci];
            uint32_t r_c = col & 0xFFU;
            uint32_t g_c = (col >> 8U) & 0xFFU;
            uint32_t b_c = (col >> 16U) & 0xFFU;
            uint32_t a_c = (col >> 24U) & 0xFFU;
            for (size_t w = 0U; w <= 35U; ++w) {
                /* Exact-size heap allocations so ASan catches even a 1-byte over-read/write */
                size_t alloc_n = (w == 0U ? 1U : w) * rows;
                uint8_t *cov_buf = (uint8_t *)malloc(alloc_n);
                uint32_t *ref_fb = (uint32_t *)malloc(alloc_n * sizeof(uint32_t));
                uint32_t *simd_fb = (uint32_t *)malloc(alloc_n * sizeof(uint32_t));
                TEST_ASSERT(cov_buf != nullptr && ref_fb != nullptr && simd_fb != nullptr);
                for (size_t ry = 0U; ry < rows; ++ry) {
                    for (size_t rx = 0U; rx < w; ++rx) {
                        uint8_t cov;
                        if (ry == 0U) {
                            cov = 0U; /* all-zero row fast skip */
                        } else if (ry == 1U) {
                            cov = 255U; /* full solid-stem opaque direct store */
                        } else if (ry == 2U) {
                            cov = ((rx & 1U) == 0U) ? 255U : 0U; /* sparse 0/255 solid-stem */
                        } else if (ry == 3U) {
                            cov = (uint8_t)(1U + (rx % 126U)); /* with sa=1: all-zero veff16 */
                        } else if (ry == 4U) {
                            cov = (rx % 3U == 0U) ? 255U : ((rx % 3U == 1U) ? 0U : 128U);
                        } else {
                            cov = (uint8_t)((rx * 37U + ry * 73U + ci * 19U + w * 11U) & 0xFFU);
                        }
                        cov_buf[ry * w + rx] = cov;
                        uint32_t bg;
                        if (ry == 5U && (rx & 1U) == 0U) {
                            bg = 0x00000000U;
                        } else if (ry == 5U) {
                            bg = 0xFFFFFFFFU;
                        } else {
                            bg = gpui_rgba8_premultiply(gpui_rgba8(
                                (uint8_t)(rx * 9U + 15U), (uint8_t)(ry * 31U + 20U),
                                (uint8_t)(250U - rx * 5U), (uint8_t)(200U + (rx & 31U))));
                        }
                        ref_fb[ry * w + rx] = bg;
                        simd_fb[ry * w + rx] = bg;
                    }
                    for (size_t rx = 0U; rx < w; ++rx) {
                        uint32_t cov = cov_buf[ry * w + rx];
                        if (cov == 0U) {
                            continue;
                        }
                        uint32_t eff_a = (a_c * cov + 127U) / 255U;
                        if (eff_a == 0U) {
                            continue;
                        }
                        uint32_t sr = (r_c * eff_a + 127U) / 255U;
                        uint32_t sg = (g_c * eff_a + 127U) / 255U;
                        uint32_t sb = (b_c * eff_a + 127U) / 255U;
                        uint32_t src_p = sr | (sg << 8U) | (sb << 16U) | (eff_a << 24U);
                        ref_fb[ry * w + rx] = ref_blend_premul(ref_fb[ry * w + rx], src_p);
                    }
                }
                gpui_avx512_blit_mono_sprite_rgba8(simd_fb, w, cov_buf, w, w, rows, col);
                gpui_avx512_blit_mono_sprite_rgba8(simd_fb, w, cov_buf, w, w, 0U, col); /* rows==0 guard */
                for (size_t i = 0U; i < w * rows; ++i) {
                    TEST_ASSERT_EQ_U64(simd_fb[i], ref_fb[i]);
                }
                free(cov_buf);
                free(ref_fb);
                free(simd_fb);
            }
        }
    }

    /* 1b. Direct x0 > 0 unit verification for OPT-19B dst-at-x0 SIMD shadow & quad spans */
    {
        const int32_t x0 = 13, x1 = 50;
        const size_t span_n = (size_t)(x1 - x0);
        const uint32_t sh_col = gpui_rgba8(32U, 110U, 220U, 150U);
        const float cx = 30.0f, hx_r = 10.0f, qy = 2.5f, my = 2.5f, my2 = 6.25f;
        const float rad = 6.0f, blur = 12.0f, inv_blur = 1.0f / 12.0f;
        uint32_t ref_s[40], a2_s[40], a5_s[40];
        for (size_t i = 0U; i < span_n; ++i) {
            uint32_t bg = gpui_rgba8_premultiply(gpui_rgba8((uint8_t)(20U + i * 5U), 45U, 90U, 255U));
            ref_s[i] = a2_s[i] = a5_s[i] = bg;
            float qx = fabsf(((float)(x0 + (int32_t)i) + 0.5f) - cx) - hx_r;
            float mx = qx > 0.0f ? qx : 0.0f;
            float inside = qx > qy ? qx : qy;
            float sd = sqrtf(mx * mx + my2) + (inside < 0.0f ? inside : 0.0f) - rad;
            if (sd < blur) {
                float t = 1.0f - ((sd > 0.0f ? sd : 0.0f) * inv_blur);
                ref_s[i] = ref_blend_premul(ref_s[i], ref_scale_alpha(sh_col, (uint32_t)((t * t) * 255.0f)));
            }
        }
        if (gpui_simd_level_supported(GPUI_SIMD_LEVEL_AVX2)) {
            int32_t end_x = gpui_avx2_shadow_span_rgba8(a2_s, x0, x1, sh_col, cx, hx_r, qy, my, my2, rad, blur, inv_blur);
            for (int32_t x = x0; x < end_x; ++x) {
                TEST_ASSERT_EQ_U64(a2_s[x - x0], ref_s[x - x0]);
            }
        }
        if (gpui_simd_level_supported(GPUI_SIMD_LEVEL_AVX512)) {
            gpui_avx512_shadow_span_rgba8(a5_s, x0, x1, sh_col, cx, hx_r, qy, my, my2, rad, blur, inv_blur);
            for (size_t i = 0U; i < span_n; ++i) {
                TEST_ASSERT_EQ_U64(a5_s[i], ref_s[i]);
            }
            const uint32_t bg_c = gpui_rgba8(40U, 60U, 90U, 220U);
            const uint32_t bd_c = gpui_rgba8(245U, 158U, 11U, 200U);
            uint32_t ref_q[40], a5_q[40];
            for (size_t i = 0U; i < span_n; ++i) {
                uint32_t bg = gpui_rgba8_premultiply(gpui_rgba8(15U, 25U, (uint8_t)(80U + i * 3U), 255U));
                ref_q[i] = a5_q[i] = bg;
                float qx = fabsf(((float)(x0 + (int32_t)i) + 0.5f) - cx) - hx_r;
                float mx = qx > 0.0f ? qx : 0.0f;
                float inside = qx > qy ? qx : qy;
                float qd = sqrtf(mx * mx + my2) + (inside < 0.0f ? inside : 0.0f) - rad;
                if (qd < 0.5f) {
                    bool is_b = (qd > -2.0f);
                    uint32_t col = is_b ? bd_c : bg_c;
                    uint32_t qc = (qd <= -0.5f) ? gpui_rgba8_premultiply(col)
                                                : ref_scale_alpha(col, (uint32_t)((0.5f - qd) * 255.0f));
                    ref_q[i] = ref_blend_premul(ref_q[i], qc);
                }
            }
            gpui_avx512_quad_span_rgba8(a5_q, x0, x1, bg_c, bd_c,
                gpui_rgba8_premultiply(bg_c), gpui_rgba8_premultiply(bd_c),
                cx, hx_r, qy, my, my2, rad, 2.0f);
            for (size_t i = 0U; i < span_n; ++i) {
                TEST_ASSERT_EQ_U64(a5_q[i], ref_q[i]);
            }
        }
    }
#endif

    /* 2. End-to-end wide-surface (1050x270, tiles_y=5 >= 4 -> exercises parallel worker tile_buf
     *    slots 1..MAX_SW_WORKERS under TSan + partial right/bottom edge tiles tw=26, th=14!):
     *    includes opaque covered black-shadow LUT, fractional covered shadow, negative-coord
     *    clipped primitives, custom sub-tile clip rects, >=16-cmd dirty-rect scratchpad, and sprites. */
    const uint32_t W = 1050U;
    const uint32_t H = 270U;
    const uint32_t clear_rgba = gpui_rgba8(15U, 23U, 42U, 255U);

    gpui_arena_t arena;
    TEST_ASSERT_EQ_U64(gpui_arena_init(&arena, 4U * 1024U * 1024U, 256U * 1024U), GPUI_OK);

    const uint32_t atlas_w = 64U, atlas_h = 32U;
    uint8_t atlas[64U * 32U];
    for (uint32_t y = 0U; y < atlas_h; ++y) {
        for (uint32_t x = 0U; x < atlas_w; ++x) {
            if (x >= 4U && x < 24U && y >= 2U && y < 14U) {
                atlas[y * atlas_w + x] = 255U;
            } else if (((x + y) & 3U) == 0U) {
                atlas[y * atlas_w + x] = 0U;
            } else {
                atlas[y * atlas_w + x] = (uint8_t)((x * 29U + y * 53U) & 0xFFU);
            }
        }
    }

    gpui_scene_t sc;
    TEST_ASSERT_EQ_U64(gpui_scene_begin(&sc, &arena, (float)W, (float)H, 512U, 64U), GPUI_OK);

    /* Negative-coordinate clipped primitives spanning (x<0, y<0) into tile (0,0) */
    gpui_shadow_t neg_sh = {
        .bounds = { -18.0f, -12.0f, 90.0f, 110.0f },
        .color_rgba = gpui_rgba8(0U, 0U, 0U, 120U),
        .corner_radius = 10.0f, .blur_radius = 10.0f, .offset_x = 4.0f, .offset_y = 6.0f,
        .clip = { 4.0f, 6.0f, 56.0f, 80.0f },
    };
    gpui_quad_t neg_q = {
        .bounds = { -18.0f, -12.0f, 90.0f, 110.0f },
        .bg_rgba = gpui_rgba8(45U, 70U, 120U, 255U),
        .border_rgba = gpui_rgba8(180U, 220U, 255U, 255U),
        .corner_radius = 10.0f, .border_width = 2.0f,
        .clip = { 4.0f, 6.0f, 56.0f, 80.0f },
    };
    TEST_ASSERT_EQ_U64(gpui_scene_push_shadow(&sc, &neg_sh), GPUI_OK);
    TEST_ASSERT_EQ_U64(gpui_scene_push_quad(&sc, &neg_q), GPUI_OK);

    /* Dense stacks across interior, middle, and partial right/bottom edge tiles (y up to 270) */
    const float base_xs[3] = { 10.0f, 512.0f, 972.0f };
    for (int bi = 0; bi < 3; ++bi) {
        float bx = base_xs[bi];
        /* 8 translucent flat quads (ensures >=17 commands/tile in stack 0 to trigger scratchpad on dirty-rect too!) */
        int nq = (bi == 0) ? 10 : 3;
        for (int qi = 0; qi < nq; ++qi) {
            gpui_quad_t fq = {
                .bounds = { bx + (float)(qi * 3), 8.0f + (float)(qi * 5), 96.0f, 240.0f },
                .bg_rgba = gpui_rgba8((uint8_t)(40 + qi * 17), (uint8_t)(90 + bi * 40), (uint8_t)(210 - qi * 13), 140U),
                .border_rgba = 0U, .corner_radius = 0.0f, .border_width = 0.0f,
            };
            TEST_ASSERT_EQ_U64(gpui_scene_push_quad(&sc, &fq), GPUI_OK);
        }
        /* Integer-aligned black shadow + OPAQUE (a=255) rounded cover -> exercises covered black-shadow LUT sub-bands */
        gpui_shadow_t sh_lut = {
            .bounds = { bx + 8.0f, 20.0f, 84.0f, 128.0f },
            .color_rgba = gpui_rgba8(0U, 0U, 0U, 128U),
            .corner_radius = 12.0f, .blur_radius = 12.0f, .offset_x = 3.0f, .offset_y = 6.0f,
        };
        gpui_quad_t card_lut = {
            .bounds = { bx + 8.0f, 20.0f, 84.0f, 128.0f },
            .bg_rgba = gpui_rgba8(30U, 41U, 59U, 255U),
            .border_rgba = gpui_rgba8(56U, 189U, 248U, 255U),
            .corner_radius = 12.0f, .border_width = 2.0f,
        };
        TEST_ASSERT_EQ_U64(gpui_scene_push_shadow(&sc, &sh_lut), GPUI_OK);
        TEST_ASSERT_EQ_U64(gpui_scene_push_quad(&sc, &card_lut), GPUI_OK);

        /* Fractional black shadow + OPAQUE cover -> exercises non-LUT covered shadow path on tile_buf */
        gpui_shadow_t sh_frac = {
            .bounds = { bx + 12.3f, 138.7f, 76.0f, 122.0f },
            .color_rgba = gpui_rgba8(0U, 0U, 0U, 112U),
            .corner_radius = 10.0f, .blur_radius = 10.0f, .offset_x = -2.0f, .offset_y = 4.0f,
        };
        gpui_quad_t card_frac = {
            .bounds = { bx + 12.3f, 138.7f, 76.0f, 122.0f },
            .bg_rgba = gpui_rgba8(16U, 185U, 129U, 255U),
            .border_rgba = gpui_rgba8(248U, 250U, 252U, 255U),
            .corner_radius = 10.0f, .border_width = 1.5f,
        };
        TEST_ASSERT_EQ_U64(gpui_scene_push_shadow(&sc, &sh_frac), GPUI_OK);
        TEST_ASSERT_EQ_U64(gpui_scene_push_quad(&sc, &card_frac), GPUI_OK);

        /* Colored shadow crossing bottom partial edge (y=256..270) */
        gpui_shadow_t sh_col = {
            .bounds = { bx + 18.0f, 196.0f, 72.0f, 84.0f },
            .color_rgba = gpui_rgba8(37U, 99U, 235U, 140U),
            .corner_radius = 10.0f, .blur_radius = 12.0f, .offset_x = 0.0f, .offset_y = 4.0f,
            .clip = { bx + 20.0f, 200.0f, 68.0f, 68.0f },
        };
        TEST_ASSERT_EQ_U64(gpui_scene_push_shadow(&sc, &sh_col), GPUI_OK);

        /* Opaque and translucent mono sprites crossing interior and bottom edge tiles */
        gpui_mono_sprite_t sp1 = {
            .bounds = { bx + 20.0f, 44.0f, 34.0f, 20.0f },
            .atlas_x = 0U, .atlas_y = 0U, .atlas_w = 34U, .atlas_h = 20U,
            .color_rgba = gpui_rgba8(248U, 250U, 252U, 255U),
        };
        gpui_mono_sprite_t sp2 = {
            .bounds = { bx + 48.0f, 244.0f, 35.0f, 24.0f },
            .atlas_x = 4U, .atlas_y = 2U, .atlas_w = 35U, .atlas_h = 24U,
            .color_rgba = gpui_rgba8(251U, 191U, 36U, 192U),
        };
        TEST_ASSERT_EQ_U64(gpui_scene_push_mono_sprite(&sc, &sp1), GPUI_OK);
        TEST_ASSERT_EQ_U64(gpui_scene_push_mono_sprite(&sc, &sp2), GPUI_OK);
    }
    gpui_scene_finish(&sc);

    /* Independent scalar pixel-by-pixel reference across the full 1050x270 surface */
    uint32_t *ref_fb = (uint32_t *)malloc((size_t)W * (size_t)H * sizeof(uint32_t));
    TEST_ASSERT(ref_fb != nullptr);
    uint32_t clear_p = gpui_rgba8_premultiply(clear_rgba);
    for (uint32_t y = 0U; y < H; ++y) {
        for (uint32_t x = 0U; x < W; ++x) {
            uint32_t px = clear_p;
            float pxf = (float)x + 0.5f;
            float pyf = (float)y + 0.5f;
            for (uint32_t ci = 0U; ci < sc.cmd_count; ++ci) {
                const gpui_scene_cmd_t *cmd = &sc.commands[ci];
                if (cmd->kind == GPUI_PRIM_QUAD) {
                    const gpui_quad_t *q = &sc.quads[cmd->index];
                    bool in_clip = (q->clip.w <= 0.0f) ||
                        ((float)x >= floorf(q->clip.x) && (float)x < ceilf(q->clip.x + q->clip.w) &&
                         (float)y >= floorf(q->clip.y) && (float)y < ceilf(q->clip.y + q->clip.h));
                    if (in_clip &&
                        (float)x >= floorf(q->bounds.x) && (float)x < ceilf(q->bounds.x + q->bounds.w) &&
                        (float)y >= floorf(q->bounds.y) && (float)y < ceilf(q->bounds.y + q->bounds.h)) {
                        if (q->corner_radius <= 0.0f && q->border_width <= 0.0f) {
                            px = ref_blend_premul(px, gpui_rgba8_premultiply(q->bg_rgba));
                        } else {
                            float qhx = q->bounds.w * 0.5f, qhy = q->bounds.h * 0.5f;
                            float qcx = q->bounds.x + qhx, qcy = q->bounds.y + qhy;
                            float qd = ref_sdf(pxf, pyf, qcx, qcy, qhx, qhy, q->corner_radius);
                            if (qd < 0.5f) {
                                bool is_b = (q->border_width > 0.0f && qd > -q->border_width);
                                uint32_t col = is_b ? q->border_rgba : q->bg_rgba;
                                uint32_t qcol = (qd <= -0.5f)
                                    ? gpui_rgba8_premultiply(col)
                                    : ref_scale_alpha(col, (uint32_t)((0.5f - qd) * 255.0f));
                                px = ref_blend_premul(px, qcol);
                            }
                        }
                    }
                } else if (cmd->kind == GPUI_PRIM_SHADOW) {
                    const gpui_shadow_t *s = &sc.shadows[cmd->index];
                    bool in_clip = (s->clip.w <= 0.0f) ||
                        ((float)x >= floorf(s->clip.x) && (float)x < ceilf(s->clip.x + s->clip.w) &&
                         (float)y >= floorf(s->clip.y) && (float)y < ceilf(s->clip.y + s->clip.h));
                    if (in_clip) {
                        float shx = s->bounds.w * 0.5f, shy = s->bounds.h * 0.5f;
                        float scx = s->bounds.x + shx + s->offset_x;
                        float scy = s->bounds.y + shy + s->offset_y;
                        float sd = ref_sdf(pxf, pyf, scx, scy, shx, shy, s->corner_radius);
                        if (sd < s->blur_radius) {
                            float t = 1.0f - ((sd > 0.0f ? sd : 0.0f) / s->blur_radius);
                            uint32_t scol = ref_scale_alpha(s->color_rgba, (uint32_t)((t * t) * 255.0f));
                            px = ref_blend_premul(px, scol);
                        }
                    }
                } else if (cmd->kind == GPUI_PRIM_MONO_SPRITE) {
                    const gpui_mono_sprite_t *sp = &sc.sprites[cmd->index];
                    int32_t sx0 = (int32_t)lroundf(sp->bounds.x);
                    int32_t sy0 = (int32_t)lroundf(sp->bounds.y);
                    int32_t sx1 = sx0 + (int32_t)sp->atlas_w;
                    int32_t sy1 = sy0 + (int32_t)sp->atlas_h;
                    if ((int32_t)x >= sx0 && (int32_t)x < sx1 && (int32_t)y >= sy0 && (int32_t)y < sy1) {
                        uint32_t ax = sp->atlas_x + (uint32_t)((int32_t)x - sx0);
                        uint32_t ay = sp->atlas_y + (uint32_t)((int32_t)y - sy0);
                        uint32_t cov = atlas[ay * atlas_w + ax];
                        if (cov != 0U) {
                            uint32_t col = sp->color_rgba;
                            uint32_t eff_a = (((col >> 24U) & 0xFFU) * cov + 127U) / 255U;
                            if (eff_a != 0U) {
                                uint32_t sr = ((col & 0xFFU) * eff_a + 127U) / 255U;
                                uint32_t sg = (((col >> 8U) & 0xFFU) * eff_a + 127U) / 255U;
                                uint32_t sb = (((col >> 16U) & 0xFFU) * eff_a + 127U) / 255U;
                                px = ref_blend_premul(px, sr | (sg << 8U) | (sb << 16U) | (eff_a << 24U));
                            }
                        }
                    }
                }
            }
            ref_fb[y * W + x] = px;
        }
    }

    gpui_renderer_t *r_scratch = gpui_renderer_create(GPUI_BACKEND_SOFTWARE_SIMD, W, H, gpui_allocator_system());
    gpui_renderer_t *r_direct = gpui_renderer_create(GPUI_BACKEND_SOFTWARE_SIMD, W, H, gpui_allocator_system());
    TEST_ASSERT(r_scratch != nullptr && r_direct != nullptr);

    /* Full-frame parallel render across 5 tile rows (workers 0..3 own disjoint tile_bufs) */
    TEST_ASSERT_EQ_U64(gpui_renderer_render(r_scratch, &sc, clear_rgba, atlas, atlas_w, atlas_h), GPUI_OK);
    const uint32_t *fb_scratch = gpui_renderer_framebuffer(r_scratch, nullptr, nullptr);
    for (uint32_t i = 0U; i < W * H; ++i) {
        TEST_ASSERT_EQ_U64(fb_scratch[i], ref_fb[i]);
    }

    /* Clip the same reference scene at an exact tile boundary, then
     * leave one final row and column. Keep the oracle's original stride. */
    for (uint32_t extra = 0U; extra <= 1U; ++extra) {
        const uint32_t width = 1024U + extra, height = 256U + extra;
        gpui_renderer_t *edge = gpui_renderer_create(GPUI_BACKEND_SOFTWARE_SIMD,
                                                     width, height, gpui_allocator_system());
        TEST_ASSERT(edge != nullptr);
        gpui_scene_t clipped = sc;
        clipped.viewport = (gpui_rect_f_t){0.0f, 0.0f, (float)width, (float)height};
        TEST_ASSERT_EQ_U64(gpui_renderer_render(edge, &clipped, clear_rgba, atlas, atlas_w, atlas_h), GPUI_OK);
        const uint32_t *pixels = gpui_renderer_framebuffer(edge, nullptr, nullptr);
        for (uint32_t y = 0U; y < height; ++y) {
            for (uint32_t x = 0U; x < width; ++x) {
                TEST_ASSERT_EQ_U64(pixels[y * width + x], ref_fb[y * W + x]);
            }
        }
        gpui_renderer_destroy(edge);
    }

    /* Partial dirty-rect covering BOTH >=16-cmd stack 0 (scratchpad) AND <16-cmd stacks 1,2 (direct) */
    sc.full_redraw = false;
    sc.dirty_rect_count = 3U;
    sc.dirty_rects[0] = (gpui_rect_f_t){ 0.0f, 0.0f, 128.0f, (float)H };
    sc.dirty_rects[1] = (gpui_rect_f_t){ 512.0f, 0.0f, 128.0f, (float)H };
    sc.dirty_rects[2] = (gpui_rect_f_t){ 960.0f, 0.0f, 90.0f, (float)H };
    TEST_ASSERT_EQ_U64(gpui_renderer_render(r_direct, &sc, clear_rgba, atlas, atlas_w, atlas_h), GPUI_OK);
    const uint32_t *fb_direct = gpui_renderer_framebuffer(r_direct, nullptr, nullptr);
    for (uint32_t y = 0U; y < H; ++y) {
        for (uint32_t x = 0U; x < 128U; ++x) {
            TEST_ASSERT_EQ_U64(fb_direct[y * W + x], ref_fb[y * W + x]);
        }
        for (uint32_t x = 512U; x < 640U; ++x) {
            TEST_ASSERT_EQ_U64(fb_direct[y * W + x], ref_fb[y * W + x]);
        }
        for (uint32_t x = 960U; x < W; ++x) {
            TEST_ASSERT_EQ_U64(fb_direct[y * W + x], ref_fb[y * W + x]);
        }
    }

    gpui_renderer_destroy(r_scratch);
    gpui_renderer_destroy(r_direct);
    free(ref_fb);
    gpui_arena_destroy(&arena);
}

static void test_opt20_pmulhrsw_lut_and_pixel_box_bit_exact(void) {
#if defined(__x86_64__) || defined(_M_X64)
    if (gpui_simd_level_supported(GPUI_SIMD_LEVEL_AVX512)) {
        /* 1. Direct bit-exact test of precomputed-scale quad & packed black-shadow LUT bands
         *    across <16px (13px), exact 16px, and >16px (34px) corner arcs (ext=36). */
        const uint32_t W = 96U, H = 40U;
        const int32_t ext = 36;
        uint32_t *fb_simd = (uint32_t *)malloc((size_t)W * H * sizeof(uint32_t));
        uint32_t *fb_ref = (uint32_t *)malloc((size_t)W * H * sizeof(uint32_t));
        TEST_ASSERT(fb_simd != nullptr && fb_ref != nullptr);
        for (uint32_t i = 0U; i < W * H; ++i) {
            uint32_t bg = gpui_rgba8((uint8_t)((i * 37U + 13U) & 0xFFU),
                                     (uint8_t)((i * 71U + 29U) & 0xFFU),
                                     (uint8_t)((i * 113U + 5U) & 0xFFU), 255U);
            fb_simd[i] = bg;
            fb_ref[i] = bg;
        }
        uint8_t solid_end[48], arc_end[48];
        uint32_t flat_col[48];
        uint32_t q_left[48 * 48], q_right[48 * 48];
        int16_t q_sleft[48 * 48], q_sright[48 * 48];
        uint32_t sh_left[48 * 48], sh_right[48 * 48];
        memset(q_left, 0, sizeof(q_left));
        memset(q_right, 0, sizeof(q_right));
        memset(q_sleft, 0, sizeof(q_sleft));
        memset(q_sright, 0, sizeof(q_sright));
        memset(sh_left, 0, sizeof(sh_left));
        memset(sh_right, 0, sizeof(sh_right));

        for (int32_t dy = 0; dy < ext; ++dy) {
            /* Exercise <16px (13px), exact 16px, and >16px (34px) arc spans */
            if (dy % 3 == 0) {
                solid_end[dy] = 10U;
                arc_end[dy] = 26U; /* exact 16px unmasked single-chunk path */
            } else if (dy % 3 == 1) {
                solid_end[dy] = 20U;
                arc_end[dy] = 33U; /* 13px masked single-chunk path */
            } else {
                solid_end[dy] = 2U;
                arc_end[dy] = 36U; /* 34px multi-chunk loop path */
            }
            flat_col[dy] = (dy % 3 == 0) ? gpui_rgba8_premultiply(gpui_rgba8(40U, 120U, 210U, 255U))
                                         : gpui_rgba8_premultiply(gpui_rgba8(40U, 120U, 210U, 190U));
            for (int32_t dx = 0; dx < ext; ++dx) {
                uint8_t a = (uint8_t)((dx == 35) ? 0U : ((dx == 0) ? 255U : ((dx * 29 + dy * 17) & 0xFF)));
                uint32_t c = gpui_rgba8_premultiply(gpui_rgba8((uint8_t)(dx * 7), (uint8_t)(dy * 6), 199U, a));
                uint32_t ca = (c >> 24U) & 0xFFU;
                int16_t sc = gpui_pmulhrsw_scale[255U - ca];
                q_right[dy * 48 + dx] = c;
                q_left[dy * 48 + (ext - 1 - dx)] = c;
                q_sright[dy * 48 + dx] = sc;
                q_sleft[dy * 48 + (ext - 1 - dx)] = sc;

                uint32_t sa = (uint32_t)a;
                int16_t ssc = gpui_pmulhrsw_scale[255U - sa];
                uint32_t pk = (sa == 0U) ? 0U : ((sa << 24U) | (uint32_t)(uint16_t)ssc);
                sh_right[dy * 48 + dx] = pk;
                sh_left[dy * 48 + (ext - 1 - dx)] = pk;
            }
        }
        const gpui_quad_lut_band_args_t qargs = {
            .fb = fb_simd, .fb_stride = W, .rx0 = 3, .rx1 = 93, .by0 = 2, .by1 = 38,
            .anchor_y = 38, .is_top = true, .L = 40, .R = 54, .ext = ext, .lut_stride = 48U,
            .solid_end = solid_end, .arc_end = arc_end, .flat_col = flat_col,
            .left_lut = q_left, .right_lut = q_right, .left_scale = q_sleft, .right_scale = q_sright,
        };
        gpui_avx512_blend_quad_lut_band_rgba8(&qargs);
        for (int32_t y = 2; y < 38; ++y) {
            int32_t dy = 37 - y;
            int32_t s = (int32_t)solid_end[dy], a = (int32_t)arc_end[dy];
            for (int32_t x = 3; x < 93; ++x) {
                if (x >= 40 - a && x < 40 - s) {
                    uint32_t c = q_left[dy * 48 + (x - (40 - ext))];
                    if ((c >> 24U) != 0U) { fb_ref[y * (int32_t)W + x] = ref_blend_premul(fb_ref[y * (int32_t)W + x], c); }
                } else if (x >= 40 - s && x < 54 + s) {
                    uint32_t fc = flat_col[dy];
                    if ((fc >> 24U) != 0U) { fb_ref[y * (int32_t)W + x] = ref_blend_premul(fb_ref[y * (int32_t)W + x], fc); }
                } else if (x >= 54 + s && x < 54 + a) {
                    uint32_t c = q_right[dy * 48 + (x - 54)];
                    if ((c >> 24U) != 0U) { fb_ref[y * (int32_t)W + x] = ref_blend_premul(fb_ref[y * (int32_t)W + x], c); }
                }
            }
        }
        for (uint32_t i = 0U; i < W * H; ++i) {
            TEST_ASSERT_EQ_U64(fb_simd[i], fb_ref[i]);
        }

        const gpui_shadow_lut_band_args_t sargs = {
            .fb = fb_simd, .fb_stride = W, .rx0 = 3, .rx1 = 93, .by0 = 2, .by1 = 38,
            .anchor_y = 2, .is_top = false, .L = 40, .R = 54, .ext = ext, .lut_stride = 48U,
            .full_end = solid_end, .nz_end = arc_end, .flat_col = flat_col,
            .left_packed = sh_left, .right_packed = sh_right,
        };
        gpui_avx512_blend_shadow_black_lut_band_rgba8(&sargs);
        for (int32_t y = 2; y < 38; ++y) {
            int32_t dy = y - 2;
            int32_t s = (int32_t)solid_end[dy], a = (int32_t)arc_end[dy];
            for (int32_t x = 3; x < 93; ++x) {
                if (x >= 40 - a && x < 40 - s) {
                    uint32_t sa = sh_left[dy * 48 + (x - (40 - ext))] & 0xFF000000U;
                    if (sa != 0U) { fb_ref[y * (int32_t)W + x] = ref_blend_premul(fb_ref[y * (int32_t)W + x], sa); }
                } else if (x >= 40 - s && x < 54 + s) {
                    uint32_t fc = flat_col[dy];
                    if ((fc >> 24U) != 0U) { fb_ref[y * (int32_t)W + x] = ref_blend_premul(fb_ref[y * (int32_t)W + x], fc); }
                } else if (x >= 54 + s && x < 54 + a) {
                    uint32_t sa = sh_right[dy * 48 + (x - 54)] & 0xFF000000U;
                    if (sa != 0U) { fb_ref[y * (int32_t)W + x] = ref_blend_premul(fb_ref[y * (int32_t)W + x], sa); }
                }
            }
        }
        for (uint32_t i = 0U; i < W * H; ++i) {
            TEST_ASSERT_EQ_U64(fb_simd[i], fb_ref[i]);
        }
        free(fb_simd);
        free(fb_ref);
    }
#endif

    /* 2. Pass-1 cmd_pixel_box, small-scene (<64 refs) & parallel (>=64 refs) verification
     *    against an independent pixel-level scalar reference oracle! */
    gpui_arena_t arena;
    TEST_ASSERT_EQ_U64(gpui_arena_init(&arena, 2U * 1024U * 1024U, 256U * 1024U), GPUI_OK);
    const uint32_t W = 256U, H = 256U;
    gpui_renderer_t *r = gpui_renderer_create(GPUI_BACKEND_SOFTWARE_SIMD, W, H, gpui_allocator_system());
    TEST_ASSERT(r != nullptr);

    uint8_t atlas[32 * 32];
    for (uint32_t i = 0U; i < 32U * 32U; ++i) {
        atlas[i] = (uint8_t)(((i * 31U) % 256U));
    }

    /* Empty scene (total_refs == 0 < 64 -> inline path) */
    gpui_scene_t sc;
    TEST_ASSERT_EQ_U64(gpui_scene_begin(&sc, &arena, (float)W, (float)H, 32U, 32U), GPUI_OK);
    gpui_scene_finish(&sc);
    uint32_t clear_c = gpui_rgba8(11U, 22U, 33U, 255U);
    TEST_ASSERT_EQ_U64(gpui_renderer_render(r, &sc, clear_c, atlas, 32U, 32U), GPUI_OK);
    const uint32_t *fb = gpui_renderer_framebuffer(r, nullptr, nullptr);
    TEST_ASSERT_EQ_U64(fb[0], clear_c);
    TEST_ASSERT_EQ_U64(fb[W * H - 1U], clear_c);
    TEST_ASSERT_EQ_U64(gpui_renderer_stats(r).last_pixels_shaded, 0U);

    /* Alpha==0 quad MUST preserve last_pixels_shaded == 20*10 == 200 (wasm_tile_rows contract);
     * alpha==0 shadow & sprite + NaN/Inf/nullptr-atlas primitives must render cleanly with 0 extra shaded pixels */
    gpui_arena_reset(&arena);
    TEST_ASSERT_EQ_U64(gpui_scene_begin(&sc, &arena, (float)W, (float)H, 32U, 32U), GPUI_OK);
    gpui_quad_t q_zero = { .bounds = { 10.0f, 10.0f, 20.0f, 10.0f }, .bg_rgba = 0U };
    TEST_ASSERT_EQ_U64(gpui_scene_push_quad(&sc, &q_zero), GPUI_OK);
    gpui_shadow_t sh_zero = { .bounds = { 10.0f, 10.0f, 40.0f, 40.0f }, .color_rgba = 0U, .corner_radius = 8.0f, .blur_radius = 8.0f };
    TEST_ASSERT_EQ_U64(gpui_scene_push_shadow(&sc, &sh_zero), GPUI_OK);
    gpui_mono_sprite_t sp_zero = {
        .bounds = { 100.0f, 100.0f, 12.0f, 12.0f }, .atlas_x = 0U, .atlas_y = 0U, .atlas_w = 12U, .atlas_h = 12U,
        .color_rgba = 0U,
    };
    TEST_ASSERT_EQ_U64(gpui_scene_push_mono_sprite(&sc, &sp_zero), GPUI_OK);
    gpui_mono_sprite_t sp_nan = {
        .bounds = { NAN, INFINITY, 12.0f, 12.0f }, .atlas_x = 0U, .atlas_y = 0U, .atlas_w = 12U, .atlas_h = 12U,
        .color_rgba = gpui_rgba8(255U, 0U, 0U, 255U),
    };
    TEST_ASSERT_EQ_U64(gpui_scene_push_mono_sprite(&sc, &sp_nan), GPUI_OK);
    gpui_scene_finish(&sc);
    TEST_ASSERT_EQ_U64(gpui_renderer_render(r, &sc, clear_c, nullptr, 0U, 0U), GPUI_OK);
    TEST_ASSERT_EQ_U64(gpui_renderer_stats(r).last_pixels_shaded, 200U);

    /* Independent scalar pixel-oracle verification for:
     * - large-arc shadow (rad=22, blur=18, ext=40 -> >16px chunks) + opaque covered rounded+border quad
     * - tile-boundary sprite (63.6f -> sx=64) with out-of-atlas clamp (24+20 > 32 -> 8px)
     * - negative-offset sprite (-5.4f -> sx=-5)
     * - NaN/Inf clip primitive
     * - partial straddling dirty rect [64, 64, 128, 128) (Pass 1/Pass 2 dtx0/dtx1 clamping) */
    gpui_arena_reset(&arena);
    TEST_ASSERT_EQ_U64(gpui_scene_begin(&sc, &arena, (float)W, (float)H, 64U, 64U), GPUI_OK);
    gpui_shadow_t sh_big = {
        .bounds = { 44.0f, 44.0f, 120.0f, 96.0f }, .color_rgba = gpui_rgba8(0U, 0U, 0U, 110U),
        .corner_radius = 22.0f, .blur_radius = 18.0f, .offset_y = 4.0f,
    };
    TEST_ASSERT_EQ_U64(gpui_scene_push_shadow(&sc, &sh_big), GPUI_OK);
    gpui_quad_t q_big = {
        .bounds = { 44.0f, 44.0f, 120.0f, 96.0f },
        .bg_rgba = gpui_rgba8(24U, 36U, 54U, 255U),
        .border_rgba = gpui_rgba8(96U, 165U, 250U, 200U),
        .corner_radius = 22.0f, .border_width = 2.0f,
    };
    TEST_ASSERT_EQ_U64(gpui_scene_push_quad(&sc, &q_big), GPUI_OK);
    gpui_mono_sprite_t sp_neg = {
        .bounds = { -5.4f, 12.0f, 16.0f, 16.0f }, .atlas_x = 4U, .atlas_y = 4U, .atlas_w = 16U, .atlas_h = 16U,
        .color_rgba = gpui_rgba8(240U, 240U, 240U, 255U),
    };
    TEST_ASSERT_EQ_U64(gpui_scene_push_mono_sprite(&sc, &sp_neg), GPUI_OK);
    gpui_mono_sprite_t sp_edge = {
        .bounds = { 63.6f, 63.6f, 20.0f, 20.0f }, .atlas_x = 24U, .atlas_y = 24U, .atlas_w = 20U, .atlas_h = 20U,
        .color_rgba = gpui_rgba8(250U, 204U, 21U, 180U),
    };
    TEST_ASSERT_EQ_U64(gpui_scene_push_mono_sprite(&sc, &sp_edge), GPUI_OK);
    /* Push 8 more full-tile translucent quads to exceed total_refs >= 64 (parallel path) */
    for (uint32_t k = 0U; k < 4U; ++k) {
        gpui_quad_t q_ov = {
            .bounds = { 0.0f, 0.0f, (float)W, (float)H },
            .bg_rgba = gpui_rgba8((uint8_t)(20U + k * 15U), 40U, 80U, 32U),
        };
        TEST_ASSERT_EQ_U64(gpui_scene_push_quad(&sc, &q_ov), GPUI_OK);
    }
    gpui_scene_finish(&sc);

    /* Independent scalar pixel oracle */
    uint32_t *ref_fb = (uint32_t *)malloc((size_t)W * H * sizeof(uint32_t));
    TEST_ASSERT(ref_fb != nullptr);
    for (uint32_t y = 0U; y < H; ++y) {
        for (uint32_t x = 0U; x < W; ++x) {
            uint32_t px = clear_c;
            for (uint32_t ci = 0U; ci < sc.cmd_count; ++ci) {
                const gpui_scene_cmd_t *cmd = &sc.commands[ci];
                if (cmd->kind == GPUI_PRIM_SHADOW) {
                    const gpui_shadow_t *s = &sc.shadows[cmd->index];
                    float blur = s->blur_radius > 1.0f ? s->blur_radius : 1.0f;
                    float hx = s->bounds.w * 0.5f, hy = s->bounds.h * 0.5f;
                    float d = ref_sdf((float)x + 0.5f, (float)y + 0.5f,
                                      s->bounds.x + hx + s->offset_x, s->bounds.y + hy + s->offset_y,
                                      hx, hy, s->corner_radius);
                    if (d < blur) {
                        float t = 1.0f - (d > 0.0f ? d : 0.0f) / blur;
                        uint32_t a = (((s->color_rgba >> 24U) * (uint32_t)((t * t) * 255.0f)) + 127U) / 255U;
                        if (a != 0U) { px = ref_blend_premul(px, a << 24U); }
                    }
                } else if (cmd->kind == GPUI_PRIM_QUAD) {
                    const gpui_quad_t *q = &sc.quads[cmd->index];
                    if (q->corner_radius <= 0.01f && q->border_width <= 0.01f) {
                        if ((float)x >= q->bounds.x && (float)x < q->bounds.x + q->bounds.w &&
                            (float)y >= q->bounds.y && (float)y < q->bounds.y + q->bounds.h) {
                            px = ref_blend_premul(px, gpui_rgba8_premultiply(q->bg_rgba));
                        }
                    } else {
                        float hx = q->bounds.w * 0.5f, hy = q->bounds.h * 0.5f;
                        float d = ref_sdf((float)x + 0.5f, (float)y + 0.5f,
                                          q->bounds.x + hx, q->bounds.y + hy, hx, hy, q->corner_radius);
                        if (d < 0.5f) {
                            bool is_b = (q->border_width > 0.0f && d > -q->border_width);
                            uint32_t col = is_b ? q->border_rgba : q->bg_rgba;
                            uint32_t cov = (d <= -0.5f) ? 255U : (uint32_t)((0.5f - d) * 255.0f);
                            uint32_t a = (((col >> 24U) * cov) + 127U) / 255U;
                            if (a != 0U) {
                                uint32_t sr = ((col & 0xFFU) * a + 127U) / 255U;
                                uint32_t sg = (((col >> 8U) & 0xFFU) * a + 127U) / 255U;
                                uint32_t sb = (((col >> 16U) & 0xFFU) * a + 127U) / 255U;
                                px = ref_blend_premul(px, sr | (sg << 8U) | (sb << 16U) | (a << 24U));
                            }
                        }
                    }
                } else if (cmd->kind == GPUI_PRIM_MONO_SPRITE) {
                    const gpui_mono_sprite_t *sp = &sc.sprites[cmd->index];
                    int32_t sx = (int32_t)lroundf(sp->bounds.x);
                    int32_t sy = (int32_t)lroundf(sp->bounds.y);
                    int32_t lx = (int32_t)x - sx, ly = (int32_t)y - sy;
                    if (lx >= 0 && lx < (int32_t)sp->atlas_w && ly >= 0 && ly < (int32_t)sp->atlas_h &&
                        sp->atlas_x + lx < 32 && sp->atlas_y + ly < 32) {
                        uint8_t cov = atlas[(sp->atlas_y + ly) * 32 + (sp->atlas_x + lx)];
                        if (cov != 0U) {
                            uint32_t sa = (sp->color_rgba >> 24U) & 0xFFU;
                            uint32_t eff_a = (sa == 255U) ? (uint32_t)cov : ((sa * (uint32_t)cov + 127U) / 255U);
                            if (eff_a != 0U) {
                                uint32_t sr = ((sp->color_rgba & 0xFFU) * eff_a + 127U) / 255U;
                                uint32_t sg = (((sp->color_rgba >> 8U) & 0xFFU) * eff_a + 127U) / 255U;
                                uint32_t sb = (((sp->color_rgba >> 16U) & 0xFFU) * eff_a + 127U) / 255U;
                                px = ref_blend_premul(px, sr | (sg << 8U) | (sb << 16U) | (eff_a << 24U));
                            }
                        }
                    }
                }
            }
            ref_fb[y * W + x] = px;
        }
    }

    TEST_ASSERT_EQ_U64(gpui_renderer_render(r, &sc, clear_c, atlas, 32U, 32U), GPUI_OK);
    const uint32_t *fb_full = gpui_renderer_framebuffer(r, nullptr, nullptr);
    for (uint32_t i = 0U; i < W * H; ++i) {
        TEST_ASSERT_EQ_U64(fb_full[i], ref_fb[i]);
    }

    /* Partial straddling dirty rect [64, 64, 128, 128) (exercises Pass 1/Pass 2 dtx0=1, dtx1=2 clamping) */
    gpui_renderer_t *r2 = gpui_renderer_create(GPUI_BACKEND_SOFTWARE_SIMD, W, H, gpui_allocator_system());
    TEST_ASSERT(r2 != nullptr);
    sc.full_redraw = false;
    sc.dirty_rect_count = 1U;
    sc.dirty_rects[0] = (gpui_rect_f_t){ 64.0f, 64.0f, 128.0f, 128.0f };
    TEST_ASSERT_EQ_U64(gpui_renderer_render(r2, &sc, clear_c, atlas, 32U, 32U), GPUI_OK);
    const uint32_t *fb_dirty = gpui_renderer_framebuffer(r2, nullptr, nullptr);
    for (uint32_t y = 64U; y < 192U; ++y) {
        for (uint32_t x = 64U; x < 192U; ++x) {
            TEST_ASSERT_EQ_U64(fb_dirty[y * W + x], ref_fb[y * W + x]);
        }
    }

    free(ref_fb);
    gpui_renderer_destroy(r2);
    gpui_renderer_destroy(r);
    gpui_arena_destroy(&arena);
}

int main(void) {
    RUN_TEST(test_clear_replaces_previous_pixels);
    printf("=== test_scene_renderer ===\n");
    RUN_TEST(test_scene_culling_and_spatial_hit_test);
    RUN_TEST(test_dirty_rect_bit_exact_and_device_loss);
    RUN_TEST(test_rounded_quad_spans_match_transposed_edges);
    RUN_TEST(test_fractional_shadow_pixels);
    RUN_TEST(test_mono_sprite_swar_bit_exact_and_clipping);
    RUN_TEST(test_rounded_quad_and_shadow_bit_exact_reference);
    RUN_TEST(test_rounded_quad_clipped_tiles_bit_exact);
    RUN_TEST(test_opt11_extreme_radii_and_nan_cover);
    RUN_TEST(test_opt14_rect_blit_occlusion_and_dirty_cull);
    RUN_TEST(test_opt15_row_repeat_and_middle_band_bit_exact);
    RUN_TEST(test_opt16_corner_lut_and_black_alpha_bit_exact);
    RUN_TEST(test_opt17_zero_plt_rounding_and_occlusion_edge_cases);
    RUN_TEST(test_opt18_midband_lut_and_black_row_repeat);
    RUN_TEST(test_opt19_avx512_glyph16_and_tile_scratchpad_bit_exact);
    RUN_TEST(test_opt20_pmulhrsw_lut_and_pixel_box_bit_exact);
    TEST_SUMMARY();
}
