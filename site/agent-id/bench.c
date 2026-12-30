/* cc -O3 -std=c99 -DNDEBUG bench.c -o bench
 * Both builds consume the same precomputed IDs in insertion order. Retained
 * bytes exclude the common input, lookup buffers, and temporary sorting space.
 */
#define _POSIX_C_SOURCE 200809L
#include <inttypes.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

#include "id_map.h"

enum { BUILD_RUNS = 3, LOOKUP_RUNS = 7, QUERY_COUNT = 262144 };

typedef struct {
    uint64_t id;
    uint32_t position;
} entry_t;

typedef struct {
    uint64_t *keys;
    int *expected;
    int *actual;
} queries_t;

static void *allocate(size_t count, size_t size) {
    void *ptr = malloc(count * size);
    if (!ptr) {
        perror("malloc");
        exit(EXIT_FAILURE);
    }
    return ptr;
}

static uint64_t now_ns(void) {
    struct timespec t;
    if (clock_gettime(CLOCK_MONOTONIC, &t) != 0) {
        perror("clock_gettime");
        exit(EXIT_FAILURE);
    }
    return (uint64_t)t.tv_sec * UINT64_C(1000000000) + (uint64_t)t.tv_nsec;
}

/* The SplitMix64 finalizer permutes all 64 bits. Disjoint positive input
 * ranges guarantee unique nonzero keys and misses without a membership test. */
static uint64_t permute(uint64_t x) {
    x = (x ^ (x >> 30)) * UINT64_C(0xbf58476d1ce4e5b9);
    x = (x ^ (x >> 27)) * UINT64_C(0x94d049bb133111eb);
    return x ^ (x >> 31);
}

static int compare_entries(const void *a, const void *b) {
    uint64_t x = ((const entry_t *)a)->id, y = ((const entry_t *)b)->id;
    return (x > y) - (x < y);
}

static int sorted_find(const entry_t *sorted, uint32_t n, uint64_t key) {
    uint32_t lo = 0, hi = n;
    while (lo < hi) {
        uint32_t mid = lo + (hi - lo) / 2;
        if (sorted[mid].id == key) return (int)sorted[mid].position;
        if (sorted[mid].id < key) lo = mid + 1;
        else hi = mid;
    }
    return -1;
}

static double median(double *values, int count) {
    for (int i = 1; i < count; ++i) {
        double value = values[i];
        int j = i;
        while (j > 0 && values[j - 1] > value) {
            values[j] = values[j - 1];
            --j;
        }
        values[j] = value;
    }
    return values[count / 2];
}

static void check_position(const char *operation, uint64_t key, int expected, int actual) {
    if (actual != expected) {
        fprintf(stderr, "%s: ID %" PRIu64 " expected %d, got %d\n",
                operation, key, expected, actual);
        exit(EXIT_FAILURE);
    }
}

static double build_map(gpui_id_map_t *map, const uint64_t *ids, uint32_t n) {
    uint64_t start = now_ns();
    if (gpui_id_map_reserve(map, n) != 0) {
        fprintf(stderr, "Reserve failed for %" PRIu32 " IDs\n", n);
        exit(EXIT_FAILURE);
    }
    for (uint32_t i = 0; i < n; ++i)
        check_position("insert", ids[i], (int)i, gpui_id_map_insert(map, ids[i]));
    return (double)(now_ns() - start) / 1e6;
}

static double build_sorted(entry_t **sorted, const uint64_t *ids, uint32_t n) {
    uint64_t start = now_ns();
    entry_t *rows = allocate(n, sizeof(*rows));
    for (uint32_t i = 0; i < n; ++i)
        rows[i] = (entry_t){ids[i], i};
    qsort(rows, n, sizeof(*rows), compare_entries);
    *sorted = rows;
    return (double)(now_ns() - start) / 1e6;
}

static void prepare_queries(queries_t q, const uint64_t *ids, uint32_t n, uint64_t seed) {
    for (uint32_t i = 0; i < QUERY_COUNT; ++i) {
        uint64_t x = permute(seed + i);
        uint32_t index = (uint32_t)((x >> 32) * n >> 32);
        int miss = i < QUERY_COUNT / 4;
        q.keys[i] = miss ? permute((uint64_t)n + index + 1) : ids[index];
        q.expected[i] = miss ? -1 : (int)index;
    }
    /* Shuffle the exact 1:3 miss/hit mix independently of the chosen IDs. */
    for (uint32_t i = QUERY_COUNT; i > 1; --i) {
        uint32_t j = (uint32_t)(permute((seed + i) ^ (UINT64_C(1) << 63)) % i);
        uint64_t key = q.keys[j];
        int position = q.expected[j];
        q.keys[j] = q.keys[i - 1];
        q.expected[j] = q.expected[i - 1];
        q.keys[i - 1] = key;
        q.expected[i - 1] = position;
    }
}

static double lookup(queries_t q, gpui_id_map_t *map, const entry_t *sorted, uint32_t n) {
    uint64_t start = now_ns();
    if (map) {
        for (uint32_t i = 0; i < QUERY_COUNT; ++i)
            q.actual[i] = gpui_id_map_find(map, q.keys[i]);
    } else {
        for (uint32_t i = 0; i < QUERY_COUNT; ++i)
            q.actual[i] = sorted_find(sorted, n, q.keys[i]);
    }
    uint64_t elapsed = now_ns() - start;
    for (uint32_t i = 0; i < QUERY_COUNT; ++i)
        check_position(map ? "map" : "sorted", q.keys[i], q.expected[i], q.actual[i]);
    return (double)elapsed / QUERY_COUNT;
}

static void benchmark(uint32_t n) {
    uint64_t *ids = allocate(n, sizeof(*ids));
    for (uint32_t i = 0; i < n; ++i) ids[i] = permute((uint64_t)i + 1);
    gpui_id_map_t map = {0};
    entry_t *sorted = NULL;
    double map_ms[BUILD_RUNS], sorted_ms[BUILD_RUNS];
    for (int run = 0; run < BUILD_RUNS; ++run) {
        if (run % 2 == 0) {
            map_ms[run] = build_map(&map, ids, n);
            sorted_ms[run] = build_sorted(&sorted, ids, n);
        } else {
            sorted_ms[run] = build_sorted(&sorted, ids, n);
            map_ms[run] = build_map(&map, ids, n);
        }
        if (run + 1 < BUILD_RUNS) {
            gpui_id_map_destroy(&map);
            map = (gpui_id_map_t){0};
            free(sorted);
        }
    }
    /* Verify the full map and every sorted payload outside the timed loops. */
    for (uint32_t i = 0; i < n; ++i) {
        check_position("map", ids[i], (int)i, gpui_id_map_find(&map, ids[i]));
        if (sorted[i].position >= n || ids[sorted[i].position] != sorted[i].id ||
            (i > 0 && sorted[i - 1].id >= sorted[i].id)) {
            fprintf(stderr, "Invalid sorted entry at %" PRIu32 "\n", i);
            exit(EXIT_FAILURE);
        }
    }
    queries_t q = {allocate(QUERY_COUNT, sizeof(uint64_t)), allocate(QUERY_COUNT, sizeof(int)),
                   allocate(QUERY_COUNT, sizeof(int))};
    double map_ns[LOOKUP_RUNS], sorted_ns[LOOKUP_RUNS];
    for (int run = 0; run < LOOKUP_RUNS; ++run) {
        prepare_queries(q, ids, n, UINT64_C(0x5ad04329) + (uint64_t)run * QUERY_COUNT);
        if (run % 2 == 0) {
            map_ns[run] = lookup(q, &map, NULL, n);
            sorted_ns[run] = lookup(q, NULL, sorted, n);
        } else {
            sorted_ns[run] = lookup(q, NULL, sorted, n);
            map_ns[run] = lookup(q, &map, NULL, n);
        }
    }
    double map_time = median(map_ns, LOOKUP_RUNS);
    double sorted_time = median(sorted_ns, LOOKUP_RUNS);
    printf("{\"ids\":%" PRIu32 ",\"map\":{\"build_ms\":%.6f,\"lookup_ns\":%.3f,\"bytes\":%zu},"
           "\"sorted\":{\"build_ms\":%.6f,\"lookup_ns\":%.3f,\"bytes\":%zu},"
           "\"lookup_speedup\":%.3f}", n,
           median(map_ms, BUILD_RUNS), map_time, gpui_id_map_bytes(&map),
           median(sorted_ms, BUILD_RUNS), sorted_time, n * sizeof(*sorted), sorted_time / map_time);
    fflush(stdout);
    free(q.keys);
    free(q.expected);
    free(q.actual);
    gpui_id_map_destroy(&map);
    free(sorted);
    free(ids);
}

int main(void) {
    const uint32_t sizes[] = {512U, 1000000U, 5000000U, 10000000U};
    printf("{\"statistic\":\"median\",\"build_runs\":%d,\"lookup_runs\":%d,"
           "\"queries_per_run\":%d,\"misses_per_run\":%d,\"results\":[",
           BUILD_RUNS, LOOKUP_RUNS, QUERY_COUNT, QUERY_COUNT / 4);
    for (size_t i = 0; i < sizeof(sizes) / sizeof(sizes[0]); ++i) {
        if (i) putchar(',');
        benchmark(sizes[i]);
    }
    puts("]}");
    return EXIT_SUCCESS;
}
