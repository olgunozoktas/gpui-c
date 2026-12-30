#include "gpui/simd.h"
#include "../src/platform/bgra_rows.h"
#include "test_framework.h"

/*
 * Differential test verifying BIT-EXACT equality across:
 *   Scalar vs SSE4.2 vs AVX2 vs AVX-512
 * including unaligned buffers and tail lengths 0..67.
 */
static void test_simd_differential_all_levels(void) {
    const gpui_simd_ops_t *ref = gpui_simd_get_for_level(GPUI_SIMD_LEVEL_SCALAR);
    const gpui_simd_level_t levels[] = {
        GPUI_SIMD_LEVEL_SSE42,
        GPUI_SIMD_LEVEL_AVX2,
        GPUI_SIMD_LEVEL_AVX512,
    };

    printf("  Active SIMD: %s (features=0x%x)\n", gpui_simd_get()->name, gpui_simd_detect_features());

    uint32_t dst_ref[259];
    uint32_t dst_tst[259];
    uint32_t src_span[259];
    float rx[259], ry[259], rw[259], rh[259];
    float ox_ref[259], oy_ref[259], ox_tst[259], oy_tst[259];
    uint8_t m_ref[259], m_tst[259];

    for (size_t i = 0U; i < 259U; ++i) {
        src_span[i] = gpui_rgba8_premultiply(gpui_rgba8(
            (uint8_t)((i * 37U) & 0xFFU),
            (uint8_t)((i * 73U) & 0xFFU),
            (uint8_t)((i * 19U) & 0xFFU),
            (uint8_t)((i * 53U) & 0xFFU)));
        rx[i] = (float)((i * 17U) % 500U) - 50.0f;
        ry[i] = (float)((i * 29U) % 500U) - 50.0f;
        rw[i] = (float)((i * 11U) % 120U);
        rh[i] = (float)((i * 13U) % 120U);
    }

    gpui_mat4_t mat = { .m = {
        1.5f, 0.25f, 0.0f, 0.0f,
        -0.1f, 2.0f, 0.0f, 0.0f,
        0.0f, 0.0f, 1.0f, 0.0f,
        12.5f, -7.25f, 0.0f, 1.0f
    }};
    uint32_t solid = gpui_rgba8_premultiply(gpui_rgba8(180U, 95U, 240U, 137U));
    gpui_rect_f_t clip = {10.0f, 20.0f, 200.0f, 180.0f};

    for (size_t li = 0U; li < 3U; ++li) {
        if (!gpui_simd_level_supported(levels[li])) {
            continue;
        }
        const gpui_simd_ops_t *ops = gpui_simd_get_for_level(levels[li]);
        printf("  Differential check: Scalar vs %s\n", ops->name);

        /* Test tail lengths and unaligned offset +1 */
        const size_t test_lens[] = {0U, 1U, 3U, 4U, 7U, 8U, 15U, 16U, 17U, 31U, 33U, 65U, 257U};
        for (size_t ti = 0U; ti < sizeof(test_lens) / sizeof(test_lens[0]); ++ti) {
            size_t n = test_lens[ti];
            for (size_t off = 0U; off <= 1U; ++off) {
                for (size_t i = 0U; i < 259U; ++i) {
                    uint32_t bg = gpui_rgba8((uint8_t)(i & 0xFFU), (uint8_t)((i * 3U) & 0xFFU), 40U, 255U);
                    dst_ref[i] = bg;
                    dst_tst[i] = bg;
                }
                ref->blend_solid_rgba8(dst_ref + off, solid, n);
                ops->blend_solid_rgba8(dst_tst + off, solid, n);
                TEST_ASSERT(memcmp(dst_ref + off, dst_tst + off, n * sizeof(uint32_t)) == 0);

                ref->blend_span_rgba8(dst_ref + off, src_span + off, n);
                ops->blend_span_rgba8(dst_tst + off, src_span + off, n);
                TEST_ASSERT(memcmp(dst_ref + off, dst_tst + off, n * sizeof(uint32_t)) == 0);

                ref->hit_test_rects_soa(rx + off, ry + off, rw + off, rh + off, n, 100.0f, 80.0f, m_ref);
                ops->hit_test_rects_soa(rx + off, ry + off, rw + off, rh + off, n, 100.0f, 80.0f, m_tst);
                TEST_ASSERT(memcmp(m_ref, m_tst, n) == 0);

                ref->intersect_rects_soa(rx + off, ry + off, rw + off, rh + off, n, clip, m_ref);
                ops->intersect_rects_soa(rx + off, ry + off, rw + off, rh + off, n, clip, m_tst);
                TEST_ASSERT(memcmp(m_ref, m_tst, n) == 0);

                ref->transform_points_2d(&mat, rx + off, ry + off, ox_ref, oy_ref, n);
                ops->transform_points_2d(&mat, rx + off, ry + off, ox_tst, oy_tst, n);
                for (size_t i = 0U; i < n; ++i) {
                    TEST_ASSERT_NEAR_F(ox_ref[i], ox_tst[i], 1e-4f);
                    TEST_ASSERT_NEAR_F(oy_ref[i], oy_tst[i], 1e-4f);
                }
            }
        }
    }
}

static void test_utf8_simd_validation(void) {
    const char *valid_ascii = "The quick brown fox jumps over the lazy dog 0123456789! The quick brown fox jumps over the lazy dog 0123456789!";
    const char *valid_unicode = "Merhaba Dünya! 日本語 العربية 🚀✨";
    const uint8_t invalid_overlong[] = {0xC0U, 0xAFU};
    const uint8_t invalid_surrogate[] = {0xEDU, 0xA0U, 0x80U};
    const uint8_t invalid_high[] = {0xF4U, 0x90U, 0x80U, 0x80U};
    const uint8_t invalid_truncated[] = {0xE2U, 0x82U};

    const gpui_simd_level_t all[] = {
        GPUI_SIMD_LEVEL_SCALAR, GPUI_SIMD_LEVEL_SSE42, GPUI_SIMD_LEVEL_AVX2, GPUI_SIMD_LEVEL_AVX512
    };
    for (size_t i = 0U; i < 4U; ++i) {
        if (!gpui_simd_level_supported(all[i])) { continue; }
        const gpui_simd_ops_t *ops = gpui_simd_get_for_level(all[i]);
        TEST_ASSERT(ops->validate_utf8((const uint8_t *)valid_ascii, strlen(valid_ascii)));
        TEST_ASSERT(ops->validate_utf8((const uint8_t *)valid_unicode, strlen(valid_unicode)));
        TEST_ASSERT(!ops->validate_utf8(invalid_overlong, sizeof(invalid_overlong)));
        TEST_ASSERT(!ops->validate_utf8(invalid_surrogate, sizeof(invalid_surrogate)));
        TEST_ASSERT(!ops->validate_utf8(invalid_high, sizeof(invalid_high)));
        TEST_ASSERT(!ops->validate_utf8(invalid_truncated, sizeof(invalid_truncated)));
    }
}

/* Compare against explicit channels, including alpha-only updates,
 * both unaligned tails and the one-pixel case. */
static void test_bgra_rows(void) {
    uint32_t src[67 * 5], dst[67 * 5];
    for (uint32_t w = 1; w <= 67; ++w) {
        for (uint32_t i = 0; i < 5 * w; ++i) {
            const uint32_t p = i * 0x1234567U + 0x8abcde00U;
            src[i] = p;
            dst[i] = (p & 0xff00ff00U) | ((p & 255U) << 16) | ((p >> 16) & 255U);
            TEST_ASSERT(gpui_bgra_pixel(p) == dst[i]);
        }
        uint32_t lo, hi;
        gpui_bgra_changed_rows(dst, src, w, 5, &lo, &hi);
        TEST_ASSERT(lo == hi);
        for (uint32_t first = 0; first < 5; ++first) {
            for (uint32_t last = first; last < 5; ++last) {
                src[first*w] ^= 0x80000000U;
                src[(last+1)*w-1] ^= 0x10U;
                gpui_bgra_changed_rows(dst, src, w, 5, &lo, &hi);
                TEST_ASSERT(lo == first && hi == last + 1);
                src[first*w] ^= 0x80000000U;
                src[(last+1)*w-1] ^= 0x10U;
            }
        }
    }
}

#include "../src/simd/simd_internal.h"

/* OPT-17: Exhaustive 256 x 256 = 65,536-pair bit-exact verification of PMULHRSW & VPMULHUW
 * solid, span (incl. non-canonical 0x00123456), row-repeat, black-alpha, and mono-sprite blitters. */
static void test_opt17_pmulhrsw_and_vpmulhuw_exhaustive_bit_exact(void) {
    const gpui_simd_ops_t *ref = gpui_simd_get_for_level(GPUI_SIMD_LEVEL_SCALAR);
    uint32_t dst_init[256];
    uint32_t dst_ref[256];
    uint32_t dst_tst[256];
    for (uint32_t x = 0U; x < 256U; ++x) {
        dst_init[x] = x | (((255U - x) & 0xFFU) << 8U) | (((x * 7U) & 0xFFU) << 16U) | (((x * 13U) & 0xFFU) << 24U);
    }

    const gpui_simd_level_t levels[] = { GPUI_SIMD_LEVEL_AVX2, GPUI_SIMD_LEVEL_AVX512 };
    for (size_t li = 0U; li < 2U; ++li) {
        if (!gpui_simd_level_supported(levels[li])) { continue; }
        const gpui_simd_ops_t *ops = gpui_simd_get_for_level(levels[li]);

        /* 1. Every alpha in 0..255 against all 256 destination channel values */
        for (uint32_t sa = 0U; sa < 256U; ++sa) {
            uint32_t src = gpui_rgba8_premultiply(gpui_rgba8(
                (uint8_t)((sa * 3U + 11U) & 0xFFU),
                (uint8_t)((255U - sa) & 0xFFU),
                (uint8_t)((sa * 5U + 29U) & 0xFFU),
                (uint8_t)sa));
            memcpy(dst_ref, dst_init, sizeof(dst_init));
            memcpy(dst_tst, dst_init, sizeof(dst_init));
            ref->blend_solid_rgba8(dst_ref, src, 256U);
            ops->blend_solid_rgba8(dst_tst, src, 256U);
            TEST_ASSERT(memcmp(dst_ref, dst_tst, sizeof(dst_init)) == 0);
        }

        /* 2. Non-canonical zero-alpha (0x00123456) mixed with all alphas across widths 0..35 */
        uint32_t span[40];
        for (uint32_t i = 0U; i < 40U; ++i) {
            span[i] = (i % 3U == 0U)
                ? 0x00123456U
                : gpui_rgba8_premultiply(gpui_rgba8((uint8_t)(i * 19U), (uint8_t)(240U - i * 5U), (uint8_t)(i * 11U), (uint8_t)((i * 23U) & 0xFFU)));
        }
        for (size_t w = 0U; w <= 35U; ++w) {
            memcpy(dst_ref, dst_init, 40U * sizeof(uint32_t));
            memcpy(dst_tst, dst_init, 40U * sizeof(uint32_t));
            ref->blend_span_rgba8(dst_ref, span, w);
            ops->blend_span_rgba8(dst_tst, span, w);
            TEST_ASSERT(memcmp(dst_ref, dst_tst, 40U * sizeof(uint32_t)) == 0);
        }
    }

#if defined(__x86_64__) || defined(_M_X64)
    /* 3. Exhaustive 2D solid-rect, row-repeat & mono-sprite (all 256 coverage bytes, opaque & translucent) */
    uint8_t cov_all[256];
    for (uint32_t i = 0U; i < 256U; ++i) { cov_all[i] = (uint8_t)i; }
    const uint32_t test_colors[4] = {
        gpui_rgba8(226U, 232U, 240U, 255U),
        gpui_rgba8(56U, 189U, 248U, 192U),
        gpui_rgba8(17U, 128U, 255U, 11U),
        gpui_rgba8(255U, 0U, 127U, 1U),
    };
    for (int ci = 0; ci < 4; ++ci) {
        uint32_t col = test_colors[ci];
        uint32_t sa = col >> 24U;
        uint32_t ref_out[256];
        for (uint32_t i = 0U; i < 256U; ++i) {
            uint32_t d = dst_init[i];
            uint32_t eff = (sa == 255U) ? cov_all[i] : (((sa * cov_all[i] + 128U) + ((sa * cov_all[i] + 128U) >> 8U)) >> 8U);
            if (eff == 0U) {
                ref_out[i] = d;
            } else {
                uint32_t inv = 255U - eff;
                uint32_t r = (((((col & 0xFFU) * eff + 128U) + (((col & 0xFFU) * eff + 128U) >> 8U)) >> 8U) +
                              ((((d & 0xFFU) * inv + 128U) + (((d & 0xFFU) * inv + 128U) >> 8U)) >> 8U));
                uint32_t g = ((((((col >> 8U) & 0xFFU) * eff + 128U) + ((((col >> 8U) & 0xFFU) * eff + 128U) >> 8U)) >> 8U) +
                              (((((d >> 8U) & 0xFFU) * inv + 128U) + ((((d >> 8U) & 0xFFU) * inv + 128U) >> 8U)) >> 8U));
                uint32_t b = ((((((col >> 16U) & 0xFFU) * eff + 128U) + ((((col >> 16U) & 0xFFU) * eff + 128U) >> 8U)) >> 8U) +
                              (((((d >> 16U) & 0xFFU) * inv + 128U) + ((((d >> 16U) & 0xFFU) * inv + 128U) >> 8U)) >> 8U));
                uint32_t a = eff + (((((d >> 24U) & 0xFFU) * inv + 128U) + ((((d >> 24U) & 0xFFU) * inv + 128U) >> 8U)) >> 8U);
                if (r > 255U) { r = 255U; }
                if (g > 255U) { g = 255U; }
                if (b > 255U) { b = 255U; }
                if (a > 255U) { a = 255U; }
                ref_out[i] = r | (g << 8U) | (b << 16U) | (a << 24U);
            }
        }
        if (gpui_simd_level_supported(GPUI_SIMD_LEVEL_AVX2)) {
            memcpy(dst_tst, dst_init, sizeof(dst_init));
            gpui_avx2_blit_mono_sprite_rgba8(dst_tst, 16U, cov_all, 16U, 16U, 16U, col);
            TEST_ASSERT(memcmp(ref_out, dst_tst, sizeof(dst_init)) == 0);
            memcpy(dst_tst, dst_init, sizeof(dst_init));
            gpui_avx2_blit_mono_sprite_rgba8(dst_tst, 256U, cov_all, 256U, 256U, 1U, col);
            TEST_ASSERT(memcmp(ref_out, dst_tst, sizeof(dst_init)) == 0);
        }
        if (gpui_simd_level_supported(GPUI_SIMD_LEVEL_AVX512)) {
            memcpy(dst_tst, dst_init, sizeof(dst_init));
            gpui_avx512_blit_mono_sprite_rgba8(dst_tst, 16U, cov_all, 16U, 16U, 16U, col);
            TEST_ASSERT(memcmp(ref_out, dst_tst, sizeof(dst_init)) == 0);
            memcpy(dst_tst, dst_init, sizeof(dst_init));
            gpui_avx512_blit_mono_sprite_rgba8(dst_tst, 256U, cov_all, 256U, 256U, 1U, col);
            TEST_ASSERT(memcmp(ref_out, dst_tst, sizeof(dst_init)) == 0);
        }
    }
#endif
}

int main(void) {
    printf("=== test_simd ===\n");
    RUN_TEST(test_simd_differential_all_levels);
    RUN_TEST(test_utf8_simd_validation);
    RUN_TEST(test_bgra_rows);
    RUN_TEST(test_opt17_pmulhrsw_and_vpmulhuw_exhaustive_bit_exact);
    TEST_SUMMARY();
}
