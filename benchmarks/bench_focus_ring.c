#define _POSIX_C_SOURCE 200809L
#include "gpui/kit.h"
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

static uint64_t now_ns(void) {
    struct timespec t;
    if (clock_gettime(CLOCK_THREAD_CPUTIME_ID, &t)) abort();
    return (uint64_t)t.tv_sec * UINT64_C(1000000000) + (uint64_t)t.tv_nsec;
}

static void rebuild(gpui_focus_ring_t *ring, uint32_t size, bool reverse) {
    gpui_focus_ring_begin_frame(ring);
    for (uint32_t i = 0; i < size; ++i) {
        uint64_t id = reverse ? size - i : i + 1U;
        if (gpui_focus_ring_register(ring, id) != GPUI_OK) abort();
    }
}

int main(void) {
    for (uint32_t n = 16; n <= 256; n *= 4) {
        gpui_focus_ring_t ring;
        gpui_focus_ring_init(&ring);
        rebuild(&ring, n, false);
        for (uint32_t i = 0; i < n / 2; ++i) (void)gpui_focus_ring_next(&ring);
        const uint32_t frames = 2097152U / n;
        for (uint32_t i = 0; i < 256; ++i) rebuild(&ring, n, i % 2 != 0);
        uint32_t hits = 0;
        uint64_t start = now_ns();
        for (uint32_t i = 0; i < frames; ++i) {
            rebuild(&ring, n, i % 2 != 0);
            hits += gpui_focus_ring_current(&ring) == n / 2;
        }
        printf("%u %u %u %" PRIu64 "\n", n, frames, hits, now_ns() - start);
    }
}
