#pragma once
#include "gpui/scene.h"
#include <stdlib.h>

/* Same 12 telemetry charts as src/scene.rs. Allocate a fresh heap arena each
   frame. C counts contiguous batches in insertion order, while upstream GPUI
   tracks overlap and sorts primitives. Neither path includes rasterization. */
static void scene_quad(gpui_scene_t *scene, uint32_t x, uint32_t y, uint32_t w,
                       uint32_t h, float radius, uint32_t rgb) {
    gpui_quad_t q = {
        .bounds = {(float)x, (float)y, (float)w, (float)h},
        .corner_radius = radius,
        .bg_rgba = gpui_rgba8((uint8_t)(rgb >> 16U), (uint8_t)(rgb >> 8U), (uint8_t)rgb, 255U),
    };
    if (gpui_scene_push_quad(scene, &q) != GPUI_OK) { abort(); }
}

static uint64_t scene_run(uint32_t frame) {
    gpui_arena_t arena;
    gpui_scene_t scene;
    if (gpui_arena_init_with_allocator(&arena, 128U * 1024U, gpui_allocator_system()) != GPUI_OK ||
        gpui_scene_begin(&scene, &arena, 1280.0f, 720.0f, 769U, 1U) != GPUI_OK) {
        abort();
    }
    scene_quad(&scene, 0U, 0U, 1280U, 720U, 0.0f, 0x101622U);
    for (uint32_t panel = 0U; panel < 12U; ++panel) {
        uint32_t x = 16U + (panel % 4U) * 316U;
        uint32_t y = 16U + (panel / 4U) * 232U;
        scene_quad(&scene, x, y, 300U, 216U, 10.0f, 0x202a3cU);
        for (uint32_t line = 1U; line <= 3U; ++line) {
            scene_quad(&scene, x + 16U, y + 196U - line * 44U, 268U, 1U, 0.0f, 0x34425cU);
        }
        for (uint32_t bar = 0U; bar < 60U; ++bar) {
            uint32_t sample = (frame % 256U + bar) % 256U;
            uint32_t height = 8U + (sample * (panel + 5U) + sample * sample / 17U) % 168U;
            uint32_t color = height >= 150U ? 0xf59e0bU : 0x38bdf8U;
            scene_quad(&scene, x + 30U + 4U * bar, y + 196U - height, 3U, height, 1.0f, color);
        }
    }
    gpui_scene_finish(&scene);
    if (scene.quad_count != 769U || scene.batch_count != 1U) { abort(); }
    /* Match the Rust checksum regardless of internal draw order. */
    uint64_t sum = scene.quad_count;
    for (uint32_t i = 0U; i < scene.quad_count; ++i) {
        gpui_rect_f_t b = scene.quads[i].bounds;
        uint64_t packed = ((uint64_t)b.x << 48U) | ((uint64_t)b.y << 32U) |
                          ((uint64_t)b.w << 16U) | (uint64_t)b.h;
        uint64_t mixed = (packed ^ (packed >> 30)) * UINT64_C(0xbf58476d1ce4e5b9);
        mixed = (mixed ^ (mixed >> 27)) * UINT64_C(0x94d049bb133111eb);
        sum += mixed ^ (mixed >> 31);
    }
    gpui_arena_destroy(&arena);
    return sum;
}
