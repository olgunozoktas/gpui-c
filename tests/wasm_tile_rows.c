/* Link only into the test module. Return the failing source line. */
#include "gpui/renderer.h"
#include "gpui/scene.h"

#define CHECK(test) do { if (!(test)) return __LINE__; } while (0)

static uint32_t over(uint32_t dst, uint32_t src) {
    uint32_t out = 0;
    for (unsigned shift = 0; shift < 32; shift += 8) {
        unsigned d = (dst >> shift) & 255U;
        unsigned s = (src >> shift) & 255U;
        out |= (s + (d * (255U - (src >> 24)) + 127U) / 255U) << shift;
    }
    return out;
}

int test_tile_rows(void) {
    gpui_arena_t arena;
    CHECK(gpui_arena_init(&arena, 2U * 1024U * 1024U, 65536U) == GPUI_OK);
    const uint32_t colors[] = {0xff134275U, 0x7ffe3321U, 0U};
    const uint32_t widths[] = {63, 64, 65, 127, 128, 129, 193};
    for (size_t i = 0; i < sizeof(widths) / sizeof(widths[0]); ++i) {
        const uint32_t w = widths[i], h = 7U;
        gpui_renderer_t *r = gpui_renderer_create(GPUI_BACKEND_SOFTWARE_SIMD, w, h, gpui_allocator_system());
        CHECK(r);
        for (unsigned c = 0; c < 3; ++c) {
            for (unsigned q = 0; q < 4; ++q) {
                gpui_arena_reset(&arena);
                gpui_scene_t scene;
                CHECK(gpui_scene_begin(&scene, &arena, (float)w, (float)h, 8, 8) == GPUI_OK);
                /* Uncovered top and bottom prevent fusion with the clear. */
                if (q < 3) {
                    gpui_quad_t quad = {.bounds = {0, 1, (float)w, 5}, .bg_rgba = colors[q]};
                    CHECK(gpui_scene_push_quad(&scene, &quad) == GPUI_OK);
                }
                gpui_scene_finish(&scene);
                CHECK(gpui_renderer_render(r, &scene, colors[c], nullptr, 0, 0) == GPUI_OK);
                const uint32_t *fb = gpui_renderer_framebuffer(r, nullptr, nullptr);
                CHECK(fb);
                CHECK(gpui_renderer_stats(r).last_pixels_shaded == (q < 3 ? w * 5U : 0U));
                uint32_t bg = gpui_rgba8_premultiply(colors[c]);
                uint32_t middle = q < 3 ? over(bg, gpui_rgba8_premultiply(colors[q])) : bg;
                for (uint32_t j = 0; j < w*h; ++j)
                    CHECK(fb[j] == ((j >= w && j < w * 6U) ? middle : bg));
            }
        }
        gpui_renderer_destroy(r);
    }
    gpui_arena_destroy(&arena);
    return 0;
}
