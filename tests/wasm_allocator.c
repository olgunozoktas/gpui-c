/* Direct wasm32 runtime tests. Each export starts with a fresh 256 KiB memory. */
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition) do { if (!(condition)) return __LINE__; } while (0)

static bool filled(const uint8_t *p, size_t size, uint8_t value) {
    for (size_t i = 0; i < size; ++i) {
        if (p[i] != value) return false;
    }
    return true;
}

int test_allocator(void) {
    size_t initial = __builtin_wasm_memory_size(0);
    uint8_t *guard = realloc(nullptr, 257);
    CHECK(guard && (uintptr_t)guard % 16 == 0);
    memset(guard, 0xa5, 257);
    for (size_t align = 16; align <= 65536; align *= 2) {
        void *p = aligned_alloc(align, align);
        CHECK(p && (uintptr_t)p % align == 0);
        memset(p, 0x55, align);
        free(p);
    }
    CHECK(!aligned_alloc(48, 96));
    CHECK(!aligned_alloc(131072, 131072));
    CHECK(!malloc(SIZE_MAX));
    CHECK(!aligned_alloc(65536, SIZE_MAX - 15));
    CHECK(!calloc(SIZE_MAX / 2 + 2, 2));

    uint8_t *large = realloc(guard, 524289);
    CHECK(large && filled(large, 257, 0xa5));
    CHECK(__builtin_wasm_memory_size(0) > initial);
    memset(large, 0x78, 524289);
    CHECK(!realloc(large, 4194304));
    CHECK(!malloc(4194304));
    uint8_t *fresh = calloc(513, 3);
    CHECK(fresh && filled(fresh, 1539, 0));
    CHECK(filled(large, 524289, 0x78));
    uint8_t *small = realloc(large, 71);
    CHECK(small && filled(small, 71, 0x78));
    CHECK(!realloc(small, 0));
    free(fresh);
    free(nullptr);
    return 0;
}

/* Recreate the same live set with different teardown orders, including
 * replacing half of the set while the other allocations remain live. */
int test_reuse(void) {
    enum { COUNT = 8 };
    uint8_t *live[COUNT] = {};
    const size_t sizes[COUNT] = {98304, 196608, 393216, 786432,
                                 98304, 196608, 393216, 786432};
    for (unsigned cycle = 0; cycle < 32; ++cycle) {
        for (unsigned i = 0; i < COUNT; ++i) {
            if (live[i]) continue;
            live[i] = aligned_alloc(64, sizes[i]);
            CHECK(live[i] && (uintptr_t)live[i] % 64 == 0);
            for (unsigned j = 0; j < COUNT; ++j) {
                if (!live[j] || j == i) continue;
                uintptr_t a = (uintptr_t)live[i], b = (uintptr_t)live[j];
                CHECK(a + sizes[i] <= b || b + sizes[j] <= a);
            }
            memset(live[i], i + 1, sizes[i]);
        }
        if (cycle % 2) CHECK(!malloc(2 * 1024 * 1024));
        for (unsigned i = 0; i < COUNT; ++i) {
            CHECK(filled(live[i], sizes[i], i + 1));
        }
        unsigned release = cycle % 4 == 2 ? COUNT / 2 : COUNT;
        for (unsigned i = 0; i < release; ++i) {
            unsigned index = (cycle + i * (2 * (cycle / COUNT) + 1)) % COUNT;
            free(live[index]);
            live[index] = nullptr;
        }
    }
    return 0;
}

int test_growth(void) {
    uint8_t *p = malloc(3U << 20);
    CHECK(p && __builtin_wasm_memory_size(0) > 48);
    memset(p, 0xaa, 3U << 20);
    /* The default 16-page increment no longer fits, but eight pages do. */
    uint8_t *q = malloc(512U << 10);
    CHECK(q && filled(p, 3U << 20, 0xaa));
    CHECK(!malloc(512U << 10));
    free(p);
    free(q);
    return 0;
}

int test_merge(void) {
    uint8_t *hole = malloc(196608), *guard = malloc(128);
    CHECK(hole && guard);
    uintptr_t original = (uintptr_t)hole;
    memset(guard, 0x7b, 128);
    free(hole);
    uint8_t *a = malloc(256);
    uint8_t *b = aligned_alloc(65536, 65536);
    uint8_t *c = malloc(128);
    CHECK(a && b && c && (uintptr_t)a == original && (uintptr_t)b % 65536 == 0);
    CHECK((uintptr_t)c + 128 <= original + 196608);
    memset(b, 0x5a, 65536);
    free(c);
    free(a);
    CHECK(filled(b, 65536, 0x5a));
    free(b);
    uint8_t *full = malloc(196608);
    CHECK((uintptr_t)full == original && filled(guard, 128, 0x7b));
    free(full);
    free(guard);
    full = malloc(262144);
    CHECK((uintptr_t)full == original);
    free(full);
    return 0;
}
