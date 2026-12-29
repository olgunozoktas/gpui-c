/* One list size per fresh Linux process. Keep warmup and probes in sync with src/bin/memory.rs. */
#include "gpui/kit.h"
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int64_t anonymous_kib(void) {
    FILE *file = fopen("/proc/self/smaps_rollup", "r");
    if (!file) {
        perror("read smaps_rollup");
        exit(EXIT_FAILURE);
    }
    char line[256];
    while (fgets(line, sizeof line, file)) {
        int64_t value;
        char unit[8];
        if (sscanf(line, "Anonymous: %" SCNd64 " %7s", &value, unit) == 2 &&
            strcmp(unit, "kB") == 0) {
            fclose(file);
            return value;
        }
    }
    fputs("missing Anonymous field in smaps_rollup\n", stderr);
    exit(EXIT_FAILURE);
}

static uint64_t probe(gpui_virtual_list_t *state, size_t rows) {
    if (gpui_vlist_init(state, rows, 24, 960, 0, gpui_allocator_system()) != GPUI_OK ||
        state->heights.count != rows) abort();
    uint64_t checksum = 0;
    size_t last = 0;
    /* Visit 512 permuted positions, leaving 40 rows for a 960 px viewport. */
    for (size_t i = 0; i < 512; ++i) {
        size_t row = (i * 193 % 512) * (rows - 41) / 511;
        size_t target = row * 24 + 1 + i % 23;
        gpui_vlist_scroll_by(state, (double)target - (double)last);
        size_t index;
        double offset;
        if (gpui_vlist_logical_scroll_top(state, &index, &offset) != GPUI_OK ||
            index != row || offset != (double)(target % 24)) abort();
        checksum = checksum * 257 + target;
        last = target;
    }
    return checksum;
}

int main(int argc, char **argv) {
    if (argc != 2 || (strcmp(argv[1], "50000") != 0 && strcmp(argv[1], "500000") != 0)) {
        fputs("expected row count 50000 or 500000\n", stderr);
        return EXIT_FAILURE;
    }
    size_t rows = (size_t)strtoul(argv[1], NULL, 10);
    gpui_virtual_list_t state;
    (void)anonymous_kib();
    (void)probe(&state, 256);
    gpui_vlist_destroy(&state);
    int64_t before = anonymous_kib();
    uint64_t checksum = probe(&state, rows);
    int64_t after = anonymous_kib();
    gpui_vlist_destroy(&state);
    printf("{\"rows\":%zu,\"before_kib\":%" PRId64 ",\"after_kib\":%" PRId64
           ",\"delta_kib\":%" PRId64 ",\"checksum\":%" PRIu64 "}\n",
           rows, before, after, after - before, checksum);
}
