#ifndef GPUI_HOVER_BENCH_H
#define GPUI_HOVER_BENCH_H

#include "gpui/simd.h"

/* Keep the scene, pointer paths and hit ordering in sync with src/hover.rs. */
enum { HOVER_COUNT = 2 + 8 * 2 + 36 * 2 + 44 * 14 };

typedef struct hover_rects {
    float x[HOVER_COUNT], y[HOVER_COUNT], w[HOVER_COUNT], h[HOVER_COUNT];
    size_t count;
} hover_rects_t;

static inline void hover_add(hover_rects_t *rects, uint32_t x, uint32_t y, uint32_t w, uint32_t h) {
    size_t i = rects->count++;
    rects->x[i] = (float)x;
    rects->y[i] = (float)y;
    rects->w[i] = (float)w;
    rects->h[i] = (float)h;
}

static uint64_t hover_run(uint32_t frame) {
    /* Paint order: panes, tabs and close buttons, files and icons, then code. */
    hover_rects_t rects = {0};
    hover_add(&rects, 0, 0, 240, 960);
    hover_add(&rects, 240, 0, 1200, 960);
    for (uint32_t tab = 0; tab < 8; ++tab) {
        uint32_t x = 240 + tab * 148;
        hover_add(&rects, x, 0, 148, 40);
        hover_add(&rects, x + 124, 12, 16, 16);
    }
    for (uint32_t file = 0; file < 36; ++file) {
        uint32_t y = 48 + file * 24;
        hover_add(&rects, 4, y, 232, 24);
        hover_add(&rects, 12 + 12 * (file % 4), y + 4, 16, 16);
    }
    for (uint32_t row = 0; row < 44; ++row) {
        uint32_t y = 48 + row * 20;
        uint32_t line = row + frame % 4096;
        hover_add(&rects, 240, y, 1200, 20);
        hover_add(&rects, 244, y, 48, 20);
        uint32_t x = 304 + 24 * (line % 5);
        for (uint32_t word = 0; word < 12; ++word) {
            uint32_t width = 8 * (2 + (line * 3 + word * 7) % 10);
            hover_add(&rects, x, y + 1, width, 18);
            x += width + 8;
        }
    }

    const gpui_simd_ops_t *ops = gpui_simd_get();
    uint64_t checksum = 0;
    uint8_t hits[HOVER_COUNT];
    uint32_t phase = frame * 137U;
    for (uint32_t step = 0; step < 16; ++step) {
        uint32_t x, y;
        switch (phase % 4) {
            case 0: x = 22 + phase % 192; y = 52 + phase % 780 + step * 5; break;
            case 1: x = 248 + phase % 1050 + step * 7; y = 20; break;
            case 2: x = 270; y = 52 + phase % 760 + step * 7; break;
            default: x = 300 + phase % 780 + step * 9; y = 58 + (phase % 44) * 20; break;
        }
        ops->hit_test_rects_soa(rects.x, rects.y, rects.w, rects.h, rects.count,
                                (float)x + 0.5f, (float)y + 0.5f, hits);
        checksum = checksum * 257 + step;
        for (size_t i = 0; i < rects.count; ++i) {
            if (hits[i]) checksum = checksum * 1009 + i + 1;
        }
    }
    return checksum;
}

#endif
