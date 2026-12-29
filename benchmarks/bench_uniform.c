/* Match the WASM scene's list geometry. Bytes are live allocator requests, not RSS. */
#include "gpui/kit.h"
#include "gpui/scheduler.h"

#include <inttypes.h>
#include <stdio.h>

enum { ROWS = 1000000, JUMPS = 4096, WARMUPS = 4, PAIRS = 40 };
static gpui_visible_range_t ranges[JUMPS];

typedef struct sample {
    uint64_t init, jumps, change, before, after;
} sample_t;

/* Keep jumps away from clamped edges for an exact range oracle. */
static size_t target(size_t i) {
    return 3U + (i * 137191U) % (ROWS - 32U);
}

static bool visit(bool uniform, sample_t *s) {
    gpui_debug_allocator_t *dbg = gpui_debug_allocator_create(0U);
    if (!dbg) { return false; }
    gpui_allocator_t alloc = gpui_debug_allocator_as_base(dbg);
    gpui_virtual_list_t list = {0};
    bool ok = false;
    uint64_t start = gpui_time_now_ns();
    gpui_status_t status = (uniform ? gpui_vlist_init_uniform : gpui_vlist_init)(
        &list, ROWS, 24.0, 260.0f, 3U, alloc);
    s->init = gpui_time_now_ns() - start;
    if (status != GPUI_OK) { goto cleanup; }

    start = gpui_time_now_ns();
    for (size_t i = 0; i < JUMPS; ++i) {
        if (gpui_vlist_scroll_to_item(&list, target(i), 0.5) != GPUI_OK) { goto cleanup; }
        ranges[i] = gpui_vlist_visible_range(&list);
    }
    s->jumps = gpui_time_now_ns() - start;
    for (size_t i = 0; i < JUMPS; ++i) {
        if (ranges[i].start_index != target(i) - 3U || ranges[i].end_index != target(i) + 14U ||
            ranges[i].first_item_y != -72.5) { goto cleanup; }
    }
    s->before = gpui_debug_allocator_stats(dbg).live_bytes;
    start = gpui_time_now_ns();
    status = gpui_vlist_set_item_height(&list, ROWS / 2, 36.0);
    s->change = gpui_time_now_ns() - start;
    s->after = gpui_debug_allocator_stats(dbg).live_bytes;
    ok = status == GPUI_OK && gpui_fenwick_total(&list.heights) == ROWS * 24.0 + 12.0 &&
         gpui_vlist_scroll_to_item(&list, ROWS / 2 + 1, 0.5) == GPUI_OK &&
         list.scroll_offset == (ROWS / 2 + 1) * 24.0 + 12.5;

cleanup:
    gpui_vlist_destroy(&list);
    gpui_alloc_stats_t stats = gpui_debug_allocator_stats(dbg);
    gpui_debug_allocator_destroy(dbg);
    return ok && !stats.live_allocs && !stats.live_bytes && !stats.failed_allocs;
}

int main(void) {
    sample_t samples[PAIRS + WARMUPS][2];
    for (size_t i = 0; i < PAIRS + WARMUPS; ++i) {
        for (size_t j = 0; j < 2; ++j) {
            size_t mode = (i + j) % 2U;
            if (!visit(mode != 0, &samples[i][mode])) {
                fprintf(stderr, "uniform benchmark failed at pair %zu mode %zu\n", i, mode);
                return 1;
            }
        }
    }
    printf("{\"rows\":%d,\"height\":24,\"jumps\":%d,\"warmup_pairs\":%d,\"visits\":[",
           ROWS, JUMPS, WARMUPS);
    for (size_t i = WARMUPS; i < PAIRS + WARMUPS; ++i) {
        for (size_t j = 0; j < 2; ++j) {
            size_t mode = (i + j) % 2U;
            sample_t s = samples[i][mode];
            printf("%s\n{\"pair\":%zu,\"mode\":\"%s\",\"init_ns\":%" PRIu64
                   ",\"jumps_ns\":%" PRIu64 ",\"first_change_ns\":%" PRIu64
                   ",\"bytes_before\":%" PRIu64 ",\"bytes_after\":%" PRIu64 "}",
                   i == WARMUPS && !j ? "" : ",", i - WARMUPS, mode ? "uniform" : "eager",
                   s.init, s.jumps, s.change, s.before, s.after);
        }
    }
    puts("]}");
    return 0;
}
