/* Standalone Linux CPU control. See TESTING.md for build instructions. */
#define _POSIX_C_SOURCE 200809L
#include "../src/platform/bgra_rows.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static uint64_t now_ns(void) {
    struct timespec t;
    if (clock_gettime(CLOCK_MONOTONIC, &t)) abort();
    return (uint64_t)t.tv_sec * 1000000000U + (uint64_t)t.tv_nsec;
}

static void full(uint32_t *dst, const uint32_t *src, size_t n) {
    for (size_t i = 0; i < n; ++i) {
        uint32_t p = src[i];
        dst[i] = ((p & 255U) << 16) | (p & 0xff00ff00U) | ((p >> 16) & 255U);
    }
}

static void band(uint32_t *dst, const uint32_t *src, uint32_t w, uint32_t h) {
    uint32_t first, end;
    gpui_bgra_changed_rows(dst, src, w, h, &first, &end);
    for (size_t i = (size_t)first * w; i < (size_t)end * w; ++i)
        dst[i] = gpui_bgra_pixel(src[i]);
}

static void measure(uint32_t w, uint32_t h, uint32_t rows) {
    size_t n = (size_t)w * h, bytes = n * sizeof(uint32_t);
    uint32_t *src = malloc(bytes), *ref = malloc(bytes), *out = malloc(bytes);
    if (!src || !ref || !out) abort();
    for (size_t i = 0; i < n; ++i) src[i] = (uint32_t)i * 2654435761U;
    full(out, src, n);
    full(ref, src, n);
    for (int run = -12; run < 102; ++run) {
        size_t start = (size_t)((h - rows) / 2) * w;
        for (size_t i = start; i < start + (size_t)rows * w; ++i) src[i] ^= 0xff00ffffU;
        uint64_t times[2];
        for (int j = 0; j < 2; ++j) {
            int variant = (run + 12 + j) % 2;
            uint64_t t = now_ns();
            if (variant) band(out, src, w, h);
            else full(ref, src, n);
            times[variant] = now_ns() - t;
        }
        if (memcmp(ref, out, bytes)) abort();
        if (run >= 0) printf("%u,%u,%u,%llu,%llu\n", w, h, rows,
                             (unsigned long long)times[0], (unsigned long long)times[1]);
    }
    free(src);
    free(ref);
    free(out);
}

int main(void) {
    puts("width,height,rows,full_ns,band_ns");
    measure(390, 640, 0);
    measure(390, 640, 80);
    measure(390, 640, 640);
    measure(1120, 760, 0);
    measure(1120, 760, 80);
    measure(1120, 760, 760);
}
