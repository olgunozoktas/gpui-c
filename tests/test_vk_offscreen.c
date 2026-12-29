#include "gpui/vk_offscreen.h"
#include "gpui/renderer.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(expr) do { if (!(expr)) { fprintf(stderr, "failed: %s\n", #expr); abort(); } } while (0)

int main(void) {
    CHECK(!gpui_vk_surface_create(0, 32));
    gpui_vk_surface_t *s = gpui_vk_surface_create(127, 85);
    if (!s) return 77;
    printf("Vulkan device: %s\n", gpui_vk_surface_device(s));
    gpui_allocator_t a = gpui_allocator_system();
    gpui_arena_t arena;
    CHECK(gpui_arena_init_with_allocator(&arena, 65536, a) == GPUI_OK);
    gpui_renderer_t *sw = gpui_renderer_create(GPUI_BACKEND_SOFTWARE_SIMD, 127, 85, a);
    CHECK(sw);
    gpui_scene_t scene;
    for (unsigned frame = 0; frame < 9; ++frame) {
        gpui_arena_reset(&arena);
        CHECK(gpui_scene_begin(&scene, &arena, 127, 85, 64, 1) == GPUI_OK);
        CHECK(gpui_scene_push_clip(&scene, (gpui_rect_f_t){3, 4, 120, 77}) == GPUI_OK);
        for (unsigned i = 0; i < frame * 7; ++i) {
            gpui_quad_t q = {
                .bounds = {(float)((frame + i * 17) % 120) - 4, (float)(i * 23 % 79), 34, 29},
                .bg_rgba = gpui_rgba8((uint8_t)(i * 41), (uint8_t)i, 115, 255)
            };
            CHECK(gpui_scene_push_quad(&scene, &q) == GPUI_OK);
        }
        gpui_scene_pop_clip(&scene);
        gpui_scene_finish(&scene);
        const uint32_t *gpu = gpui_vk_surface_draw(s, &scene);
        CHECK(gpu);
        CHECK(gpui_renderer_render(sw, &scene, 0xff000000U, nullptr, 0, 0) == GPUI_OK);
        CHECK(memcmp(gpu, gpui_renderer_framebuffer(sw, nullptr, nullptr), 127 * 85 * 4) == 0);
    }
    gpui_scene_t bad = scene;
    uint64_t ns;
    CHECK(!gpui_vk_surface_profile(s, &scene, nullptr));
    if (gpui_vk_surface_profile(s, &scene, &ns)) {
        CHECK(gpui_vk_surface_profile(s, &scene, &ns));
        CHECK(gpui_vk_surface_draw(s, &scene));
    }
    bad.cmd_count = bad.cmd_cap + 1;
    CHECK(!gpui_vk_surface_draw(s, &bad));
    bad = scene;
    bad.quad_count = bad.quad_cap + 1;
    CHECK(!gpui_vk_surface_draw(s, &bad));
    gpui_scene_cmd_t original = scene.commands[0];
    scene.commands[0].kind = GPUI_PRIM_SHADOW;
    CHECK(!gpui_vk_surface_draw(s, &scene));
    scene.commands[0] = original;
    scene.commands[0].index = scene.quad_count;
    CHECK(!gpui_vk_surface_draw(s, &scene));
    scene.commands[0] = original;
    scene.quads[0].clip.x = 0.5f;
    CHECK(!gpui_vk_surface_draw(s, &scene));
    scene.quads[0].clip.x = 3.0f;
    scene.quads[0].corner_radius = 3;
    CHECK(!gpui_vk_surface_draw(s, &scene));
    scene.quads[0].corner_radius = 0;
    scene.quads[0].bg_rgba &= 0x7fffffffU;
    CHECK(!gpui_vk_surface_draw(s, &scene));
    scene.quads[0].bg_rgba |= 0xff000000U;
    CHECK(gpui_vk_surface_draw(s, &scene));
    gpui_renderer_destroy(sw);
    gpui_arena_destroy(&arena);
    gpui_vk_surface_destroy(s);
    return 0;
}
