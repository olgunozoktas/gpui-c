#include "gpui/collections.h"
#include "gpui/text.h"
#include "test_framework.h"

/* Deterministic PRNG (xorshift64*) with logged seed for reproducibility */
static uint64_t rng_next(uint64_t *state) {
    uint64_t x = *state;
    x ^= x >> 12U;
    x ^= x << 25U;
    x ^= x >> 27U;
    *state = x;
    return x * 2685821657736338717ULL;
}

static void test_property_piece_table_vs_flat_reference(void) {
    const uint64_t SEED = 0xC0FFEE20261228ULL;
    uint64_t rng = SEED;
    printf("  Property test seed: 0x%016llx\n", (unsigned long long)SEED);

    char ref[8192];
    size_t ref_len = 5U;
    memcpy(ref, "start", 5U);

    gpui_piece_table_t *pt = gpui_piece_table_create("start", 5U, gpui_allocator_system());
    TEST_ASSERT(pt != nullptr);

    char check[8192];
    for (int step = 0; step < 500; ++step) {
        uint64_t r = rng_next(&rng);
        if ((r & 1U) == 0U && ref_len + 16U < sizeof(ref)) {
            size_t pos = (size_t)(rng_next(&rng) % (ref_len + 1U));
            char ins[8];
            size_t ilen = (size_t)((rng_next(&rng) % 7U) + 1U);
            for (size_t k = 0U; k < ilen; ++k) {
                ins[k] = ((rng_next(&rng) % 9U) == 0U) ? '\n' : (char)('a' + (rng_next(&rng) % 26U));
            }
            memmove(ref + pos + ilen, ref + pos, ref_len - pos);
            memcpy(ref + pos, ins, ilen);
            ref_len += ilen;
            TEST_ASSERT(gpui_piece_table_insert(pt, pos, ins, ilen) == GPUI_OK);
        } else if (ref_len > 0U) {
            size_t pos = (size_t)(rng_next(&rng) % ref_len);
            size_t max_del = ref_len - pos;
            size_t dlen = (size_t)((rng_next(&rng) % (max_del < 8U ? max_del : 8U)) + 1U);
            memmove(ref + pos, ref + pos + dlen, ref_len - pos - dlen);
            ref_len -= dlen;
            TEST_ASSERT(gpui_piece_table_delete(pt, pos, dlen) == GPUI_OK);
        }

        TEST_ASSERT_EQ_U64(gpui_piece_table_byte_len(pt), ref_len);
        size_t got = gpui_piece_table_read(pt, 0U, check, sizeof(check));
        TEST_ASSERT_EQ_U64(got, ref_len);
        TEST_ASSERT(memcmp(check, ref, ref_len) == 0);
    }
    gpui_piece_table_destroy(pt);
}

static void test_property_fenwick_vs_linear_reference(void) {
    const uint64_t SEED = 0x51A7F00DULL;
    uint64_t rng = SEED;
    const size_t N = 512U;
    double ref[512];
    gpui_fenwick_t ft;
    TEST_ASSERT(gpui_fenwick_init(&ft, N, 10.0, gpui_allocator_system()) == GPUI_OK);
    for (size_t i = 0U; i < N; ++i) { ref[i] = 10.0; }

    for (int step = 0; step < 400; ++step) {
        size_t idx = (size_t)(rng_next(&rng) % N);
        double val = (double)((rng_next(&rng) % 90U) + 10U);
        ref[idx] = val;
        TEST_ASSERT(gpui_fenwick_set(&ft, idx, val) == GPUI_OK);

        size_t q = (size_t)(rng_next(&rng) % (N + 1U));
        double expected = 0.0;
        for (size_t i = 0U; i < q; ++i) { expected += ref[i]; }
        TEST_ASSERT(fabs(gpui_fenwick_prefix_sum(&ft, q) - expected) < 1e-6);
    }
    gpui_fenwick_destroy(&ft);
}

int main(void) {
    printf("=== test_property_fuzz ===\n");
    RUN_TEST(test_property_piece_table_vs_flat_reference);
    RUN_TEST(test_property_fenwick_vs_linear_reference);
    TEST_SUMMARY();
}
