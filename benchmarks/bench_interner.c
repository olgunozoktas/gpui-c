/* Standalone Linux sample. Add -DGPUI_INTERN_CHUNKED for the storage comparison.
 * clang -O3 -std=c23 -Iinclude benchmarks/bench_interner.c src/core/intern.c \
 *   src/core/memory.c src/core/collections.c -lm -Wl,--wrap=gpui_arena_init \
 *   -Wl,--wrap=gpui_arena_destroy -o /tmp/bench_interner
 * /tmp/bench_interner [count [key_bytes [duplicate_passes]]]
 *
 * Debug allocator requests include both buffers during a moving realloc.
 * Report the native arena separately since it bypasses this allocator.
 * Neither counter measures RSS. Fixture buffers use malloc outside timing.
 */
#define _POSIX_C_SOURCE 200809L
#include "gpui/memory.h"
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static gpui_arena_t *storage;
gpui_status_t __real_gpui_arena_init(gpui_arena_t *, size_t, size_t);
void __real_gpui_arena_destroy(gpui_arena_t *);

gpui_status_t __wrap_gpui_arena_init(gpui_arena_t *a, size_t reserve, size_t commit) {
    gpui_status_t status = __real_gpui_arena_init(a, reserve, commit);
    if (status == GPUI_OK) {
        if (storage) abort();
        storage = a;
    }
    return status;
}

void __wrap_gpui_arena_destroy(gpui_arena_t *a) {
    __real_gpui_arena_destroy(a);
    if (a == storage) storage = nullptr;
}

static uint64_t cpu_ns(void) {
    struct timespec t;
    if (clock_gettime(CLOCK_THREAD_CPUTIME_ID, &t)) abort();
    return (uint64_t)t.tv_sec * UINT64_C(1000000000) + (uint64_t)t.tv_nsec;
}

static size_t number(const char *s) {
    char *end;
    unsigned long n = strtoul(s, &end, 10);
    if (!n || n > UINT32_MAX || *end || *s == '-') return 0;
    return (size_t)n;
}

static void verify_ids(const gpui_symbol_t *ids, size_t count) {
    for (size_t i = 0; i < count; ++i) {
        if (ids[i] != i + 1) abort();
    }
}

int main(int argc, char **argv) {
    size_t count = argc > 1 ? number(argv[1]) : 100000;
    size_t len = argc > 2 ? number(argv[2]) : 16;
    size_t passes = argc > 3 ? number(argv[3]) : 10;
    const size_t limit = 64U * 1024U * 1024U;
    if (argc > 4 || !count || !passes || len < 8 || len >= limit || count > limit / (len + 1)) {
        fprintf(stderr, "usage: %s [count [key_bytes>=8 [duplicate_passes]]] (64 MiB incl. NULs)\n", argv[0]);
        return 2;
    }

    char *keys = malloc(count * len);
    gpui_symbol_t *ids = malloc(count * sizeof(*ids));
    gpui_debug_allocator_t *dbg = gpui_debug_allocator_create(0);
    if (!keys || !ids || !dbg) abort();
    memset(keys, 'x', count * len);
    for (size_t i = 0; i < count; ++i) {
        for (size_t j = 0; j < 8; ++j) {
            keys[i * len + j] = "0123456789abcdef"[(i >> (4 * j)) & 15];
        }
    }

    gpui_interner_t *in = gpui_interner_create(1024, gpui_debug_allocator_as_base(dbg));
    if (!in) abort();
    gpui_alloc_stats_t startup = gpui_debug_allocator_stats(dbg);
    size_t initial_commit = storage ? storage->committed : 0;
    size_t initial_reserve = storage ? storage->reserved : 0;

    /* Save a borrowed pointer before any growth. Time first insertion separately. */
    uint64_t start = cpu_ns();
    ids[0] = gpui_intern(in, keys, len);
    uint64_t first = cpu_ns() - start;
    const char *borrowed = gpui_intern_resolve(in, ids[0], nullptr);
    if (!borrowed) abort();
    start = cpu_ns();
    for (size_t i = 1; i < count; ++i) ids[i] = gpui_intern(in, keys + i * len, len);
    uint64_t insert = cpu_ns() - start + first;
    verify_ids(ids, count);
    gpui_alloc_stats_t filled = gpui_debug_allocator_stats(dbg);

    uint64_t duplicate = 0;
    for (size_t pass = 0; pass < passes; ++pass) {
        start = cpu_ns();
        for (size_t i = 0; i < count; ++i) ids[i] = gpui_intern(in, keys + i * len, len);
        duplicate += cpu_ns() - start;
        verify_ids(ids, count);
    }
    if (!insert || !duplicate || gpui_interner_count(in) != count) abort();
    for (size_t i = 0; i < count; ++i) {
        size_t n;
        const char *s = gpui_intern_resolve(in, ids[i], &n);
        if (!s || n != len || s[n] || memcmp(s, keys + i * len, n)) abort();
        if (i == 0 && s != borrowed) abort();
    }

    gpui_alloc_stats_t end = gpui_debug_allocator_stats(dbg);
    size_t reserve = storage ? storage->reserved : 0;
    size_t commit = storage ? storage->committed : 0;
    gpui_interner_destroy(in);
    gpui_alloc_stats_t done = gpui_debug_allocator_stats(dbg);
    if (storage || done.failed_allocs || done.live_allocs || done.live_bytes) abort();
    gpui_debug_allocator_destroy(dbg);
    free(ids);
    free(keys);

    printf("{\"count\":%zu,\"key_bytes\":%zu,\"duplicate_passes\":%zu,"
           "\"first_cpu_ns\":%" PRIu64 ",\"insert_cpu_ns\":%" PRIu64 ",\"duplicate_cpu_ns\":%" PRIu64 ","
           "\"insert_ops_s\":%.2f,\"duplicate_ops_s\":%.2f,"
           "\"startup_allocs\":%" PRIu64 ",\"startup_live_bytes\":%" PRIu64 ",\"startup_peak_bytes\":%" PRIu64 ","
           "\"startup_reserved_bytes\":%zu,\"startup_committed_bytes\":%zu,"
           "\"insert_allocs\":%" PRIu64 ",\"duplicate_allocs\":%" PRIu64 ","
           "\"live_bytes\":%" PRIu64 ",\"peak_bytes\":%" PRIu64 ","
           "\"reserved_bytes\":%zu,\"committed_bytes\":%zu,\"destroyed_live_bytes\":%" PRIu64 "}\n",
           count, len, passes, first, insert, duplicate, 1e9 * count / insert, 1e9 * count * passes / duplicate,
           startup.total_allocs, startup.live_bytes, startup.peak_bytes, initial_reserve, initial_commit,
           filled.total_allocs - startup.total_allocs, end.total_allocs - filled.total_allocs,
           end.live_bytes, end.peak_bytes, reserve, commit, done.live_bytes);
}
