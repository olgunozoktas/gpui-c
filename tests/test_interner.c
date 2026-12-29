#include "gpui/memory.h"

#include <string.h>
#if !defined(__wasm__)
#include <stdio.h>
#endif

/* The freestanding WASM harness reads the failing line directly. */
#define CHECK(cond) do { if (!(cond)) return __LINE__; } while (0)

static int test_creation(void) {
    gpui_debug_allocator_t *dbg = gpui_debug_allocator_create(0U);
    CHECK(dbg != nullptr);
    gpui_allocator_t backing = gpui_debug_allocator_as_base(dbg);
    gpui_interner_t *in = gpui_interner_create(64U, backing);
    CHECK(in != nullptr);
    uint64_t allocations = gpui_debug_allocator_stats(dbg).total_allocs;
    gpui_interner_destroy(in);
    for (uint64_t i = 0U; i < allocations; ++i) {
        gpui_debug_allocator_set_fail_after(dbg, i);
        CHECK(gpui_interner_create(64U, backing) == nullptr);
        CHECK(gpui_debug_allocator_stats(dbg).live_allocs == 0U);
        CHECK(gpui_debug_allocator_stats(dbg).live_bytes == 0U);
    }
    gpui_debug_allocator_destroy(dbg);
    return 0;
}

static int test_bytes(void) {
    gpui_interner_t *in = gpui_interner_create(0U, gpui_allocator_system());
    CHECK(in != nullptr);
    CHECK(gpui_intern(in, nullptr, 1U) == GPUI_SYMBOL_INVALID);
    CHECK(gpui_interner_count(in) == 0U);
    gpui_symbol_t empty = gpui_intern(in, nullptr, 0U);
    CHECK(empty != GPUI_SYMBOL_INVALID);
    CHECK(gpui_intern(in, "", 0U) == empty);
    size_t len = SIZE_MAX;
    const char *ptr = gpui_intern_resolve(in, empty, &len);
    CHECK(ptr != nullptr && len == 0U && ptr[0] == '\0');

    char bytes[] = {'x', '\0', 'y'};
    gpui_symbol_t sym = gpui_intern(in, bytes, sizeof(bytes));
    CHECK(sym != GPUI_SYMBOL_INVALID);
    bytes[2] = 'z';
    CHECK(gpui_intern(in, bytes, sizeof(bytes)) != sym);
    CHECK(gpui_intern(in, bytes, 1U) != sym);
    CHECK(gpui_intern(in, "x\0y", 3U) == sym);
    CHECK(gpui_interner_count(in) == 4U);
    ptr = gpui_intern_resolve(in, sym, &len);
    CHECK(ptr != nullptr && len == 3U && memcmp(ptr, "x\0y", 4U) == 0);
    CHECK(gpui_intern_resolve(in, GPUI_SYMBOL_INVALID, &len) == nullptr && len == 0U);
    gpui_interner_destroy(in);
    return 0;
}

/* Use the same mutable source for every insert. Force a large string at the
 * first entry-array growth and rehash, so chunk allocation can fail after
 * the table has already grown. */
static size_t make_key(char *buf, unsigned i) {
    size_t len = i == 30U ? 16385U : (i == 43U ? 16383U : 257U);
    memset(buf, 'a' + (int)(i % 26U), len);
    buf[0] = (char)('A' + i / 26U);
    return len;
}

static int test_growth(void) {
    enum { count = 512 };
    const char *saved[count];
    char key[16385];
    gpui_debug_allocator_t *dbg = gpui_debug_allocator_create(0U);
    CHECK(dbg != nullptr);
    gpui_interner_t *in = gpui_interner_create(64U, gpui_debug_allocator_as_base(dbg));
    CHECK(in != nullptr);
    size_t prev_len = 0U;
    for (unsigned i = 0U; i < count; ++i) {
        gpui_alloc_stats_t before = gpui_debug_allocator_stats(dbg);
        gpui_debug_allocator_set_fail_after(dbg, 0U);
        if (i > 0U) {
            CHECK(gpui_intern(in, key, prev_len) == i);
            CHECK(gpui_debug_allocator_stats(dbg).failed_allocs == before.failed_allocs);
            CHECK(gpui_debug_allocator_stats(dbg).total_allocs == before.total_allocs);
        }

        size_t len = make_key(key, i);
        gpui_symbol_t sym = gpui_intern(in, key, len);
        if (i == 30U || i == 43U) {
            CHECK(sym == GPUI_SYMBOL_INVALID);
        }
#if defined(GPUI_INTERN_CHUNKED) || defined(__wasm__)
        if (i == 31U || i == 44U) { CHECK(sym != GPUI_SYMBOL_INVALID); }
        if (i == 0U) {
            CHECK(sym == GPUI_SYMBOL_INVALID);
        }
#endif
        if (sym == GPUI_SYMBOL_INVALID) {
            CHECK(gpui_debug_allocator_stats(dbg).failed_allocs == before.failed_allocs + 1U);
            CHECK(gpui_interner_count(in) == i);
            CHECK(gpui_intern_resolve(in, i + 1U, nullptr) == nullptr);
            if (i > 0U) {
                CHECK(gpui_intern_resolve(in, i, nullptr) == saved[i - 1U]);
                CHECK(gpui_intern(in, saved[i - 1U], prev_len) == i);
            }
#if defined(GPUI_INTERN_CHUNKED) || defined(__wasm__)
            if (i == 30U || i == 43U) {
                gpui_debug_allocator_set_fail_after(dbg, 1U);
                CHECK(gpui_intern(in, key, len) == GPUI_SYMBOL_INVALID);
                CHECK(gpui_interner_count(in) == i);
                CHECK(gpui_intern_resolve(in, i + 1U, nullptr) == nullptr);
            }
#endif
            gpui_debug_allocator_clear_fail(dbg);
            sym = gpui_intern(in, key, len);
        }
        CHECK(sym == i + 1U);
        prev_len = len;
        saved[i] = gpui_intern_resolve(in, sym, nullptr);
        CHECK(saved[i] != nullptr && saved[i] != key);
    }

    gpui_debug_allocator_set_fail_after(dbg, 0U);
    gpui_alloc_stats_t before = gpui_debug_allocator_stats(dbg);
    for (unsigned i = 0U; i < count; ++i) {
        size_t expected = make_key(key, i);
        size_t len = 0U;
        CHECK(gpui_intern_resolve(in, i + 1U, &len) == saved[i]);
        CHECK(len == expected && memcmp(saved[i], key, len) == 0 && saved[i][len] == '\0');
        CHECK(gpui_intern(in, key, len) == i + 1U);
    }
    CHECK(gpui_debug_allocator_stats(dbg).failed_allocs == before.failed_allocs);
    CHECK(gpui_interner_count(in) == count);
    gpui_interner_destroy(in);
    CHECK(gpui_debug_allocator_stats(dbg).live_allocs == 0U);
    CHECK(gpui_debug_allocator_stats(dbg).live_bytes == 0U);
    gpui_debug_allocator_destroy(dbg);
    return 0;
}

static int test_capacity(void) {
    gpui_allocator_t backing = gpui_allocator_system();
    gpui_interner_t *in = gpui_interner_create(64U, backing);
    CHECK(in != nullptr);
    const size_t len = 1024U * 1024U - 1U;
    char *key = backing.alloc(backing.ctx, len, alignof(char));
    CHECK(key != nullptr);
    memset(key, 'a', len);
    /* Include all 64 terminators in the 64 MiB budget. */
    for (unsigned i = 1U; i <= 64U; ++i) {
        key[0] = (char)i;
        CHECK(gpui_intern(in, key, len) == i);
    }
    CHECK(gpui_intern(in, nullptr, 0U) == GPUI_SYMBOL_INVALID);
    CHECK(gpui_interner_count(in) == 64U);
    key[0] = 1;
    CHECK(gpui_intern(in, key, len) == 1U);
    backing.free(backing.ctx, key, len);
    gpui_interner_destroy(in);
    return 0;
}

int test_interner(void);
int test_interner(void) {
    int line = test_creation();
    if (line == 0) {
        line = test_bytes();
    }
    if (line == 0) {
        line = test_growth();
    }
    return line == 0 ? test_capacity() : line;
}

#if !defined(__wasm__)
int main(void) {
    int line = test_interner();
    if (line != 0) {
        fprintf(stderr, "Interner check failed at %s:%d\n", __FILE__, line);
        return 1;
    }
    return 0;
}
#endif
