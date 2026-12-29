#include "gpui/gpui.h"
#include "gpui/vk_offscreen.h"
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void rect(gpui_scene_t *s, unsigned x, unsigned y, unsigned w, unsigned h, uint32_t color) {
    gpui_quad_t q = {.bounds = {(float)x, (float)y, (float)w, (float)h}, .bg_rgba = color};
    if (gpui_scene_push_quad(s, &q) != GPUI_OK) abort();
}

int main(int argc, char **argv) {
    bool profile = getenv("PROFILE_PASS") != nullptr;
    bool dump = getenv("DUMP_FRAMES") != nullptr;
    bool vk = argc == 2 && strcmp(argv[1], "vk") == 0;
    gpui_allocator_t alloc = gpui_allocator_system();
    gpui_vk_surface_t *surface = vk ? gpui_vk_surface_create(640, 480) : nullptr;
    gpui_renderer_t *renderer = vk ? nullptr :
        gpui_renderer_create(GPUI_BACKEND_SOFTWARE_SIMD, 640, 480, alloc);
    gpui_arena_t arena;
    if ((!surface && !renderer) ||
        gpui_arena_init_with_allocator(&arena, 65536, alloc) != GPUI_OK) return 1;
    if (vk) fprintf(stderr, "Vulkan: %s\n", gpui_vk_surface_device(surface));
    for (unsigned frame = 0; frame < 40; ++frame) {
        gpui_arena_reset(&arena);
        gpui_scene_t scene;
        if (gpui_scene_begin(&scene, &arena, 640, 480, 97, 1) != GPUI_OK) abort();
        rect(&scene, 0, 0, 640, 480, gpui_rgba8(0,0,0,255));
        for (unsigned i = 0; i < 96; ++i) {
            unsigned h = 12 + (i * 53 + frame * 7) % 368;
            rect(&scene, 32 + 6*i, 440-h, 4, h,
                 h > 320 ? gpui_rgba8(255,0,0,255) : gpui_rgba8(0,255,255,255));
        }
        gpui_scene_finish(&scene);
        if (profile) {
            uint64_t elapsed;
            if (!gpui_vk_surface_profile(surface, &scene, &elapsed)) return 1;
            printf("pass %u %" PRIu64 "\n", frame, elapsed);
            continue;
        }
        uint64_t start = gpui_time_now_ns();
        const uint32_t *pixels;
        if (vk) {
            pixels = gpui_vk_surface_draw(surface, &scene);
        } else {
            if (gpui_renderer_render(renderer, &scene, 0xff000000, nullptr, 0, 0) != GPUI_OK) abort();
            pixels = gpui_renderer_framebuffer(renderer, nullptr, nullptr);
        }
        /* Match GPUI's owned RgbaImage, including a copy from the borrowed view. */
        uint8_t *image = malloc(640 * 480 * 4);
        if (!pixels || !image) abort();
        memcpy(image, pixels, 640 * 480 * 4);
        uint64_t ns = gpui_time_now_ns() - start;
        if (dump) {
            if (fwrite(image, 1, 640 * 480 * 4, stdout) != 640 * 480 * 4) abort();
            free(image);
            continue;
        }
        uint64_t hash = 0;
        for (size_t j = 0; j < 640 * 480 * 4; ++j)
            hash = hash * 257 + image[j];
        free(image);
        printf("raster %u %" PRIu64 " %" PRIu64 "\n", frame, hash, ns);
    }
    gpui_arena_destroy(&arena);
    if (vk) gpui_vk_surface_destroy(surface);
    else gpui_renderer_destroy(renderer);
}
