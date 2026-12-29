#include "simd/simd_internal.h"

#include <stdatomic.h>

#if defined(__x86_64__) || defined(_M_X64)
#  include <cpuid.h>

static uint64_t xgetbv_0(void) {
    uint32_t eax = 0U;
    uint32_t edx = 0U;
    __asm__ volatile("xgetbv" : "=a"(eax), "=d"(edx) : "c"(0U));
    return ((uint64_t)edx << 32U) | (uint64_t)eax;
}
#endif

static _Atomic uint32_t g_cached_features = 0U;
static _Atomic bool g_detected = false;

uint32_t gpui_simd_detect_features(void) {
    if (atomic_load_explicit(&g_detected, memory_order_acquire)) {
        return atomic_load_explicit(&g_cached_features, memory_order_relaxed);
    }

    uint32_t feats = 0U;
#if defined(__x86_64__) || defined(_M_X64)
    unsigned int eax = 0U, ebx = 0U, ecx = 0U, edx = 0U;
    unsigned int max_leaf = __get_cpuid_max(0U, nullptr);
    if (max_leaf >= 1U) {
        __cpuid_count(1U, 0U, eax, ebx, ecx, edx);
        if ((edx & (1U << 26U)) != 0U) {
            feats |= GPUI_SIMD_SSE2;
        }
        if ((ecx & (1U << 20U)) != 0U) {
            feats |= GPUI_SIMD_SSE42;
        }
        bool osxsave = (ecx & (1U << 27U)) != 0U;
        bool avx = (ecx & (1U << 28U)) != 0U;
        bool fma = (ecx & (1U << 12U)) != 0U;
        if (osxsave && avx) {
            uint64_t xcr0 = xgetbv_0();
            bool ymm_enabled = (xcr0 & 0x6ULL) == 0x6ULL;
            bool zmm_enabled = (xcr0 & 0xE6ULL) == 0xE6ULL;
            if (max_leaf >= 7U && ymm_enabled) {
                __cpuid_count(7U, 0U, eax, ebx, ecx, edx);
                if ((ebx & (1U << 5U)) != 0U && fma) {
                    feats |= GPUI_SIMD_AVX2 | GPUI_SIMD_FMA;
                }
                /* Require AVX512F + AVX512DQ + AVX512BW + AVX512VL */
                uint32_t avx512_req = (1U << 16U) | (1U << 17U) | (1U << 30U) | (1U << 31U);
                if (zmm_enabled && ((ebx & avx512_req) == avx512_req)) {
                    feats |= GPUI_SIMD_AVX512F;
                }
            }
        }
    }
#elif defined(__aarch64__) || defined(_M_ARM64)
    feats |= GPUI_SIMD_NEON;
#elif defined(__wasm_simd128__)
    feats |= GPUI_SIMD_WASM128;
#endif

    atomic_store_explicit(&g_cached_features, feats, memory_order_relaxed);
    atomic_store_explicit(&g_detected, true, memory_order_release);
    return feats;
}

bool gpui_simd_level_supported(gpui_simd_level_t level) {
    uint32_t f = gpui_simd_detect_features();
    (void)f;
    switch (level) {
        case GPUI_SIMD_LEVEL_SCALAR:
            return true;
        case GPUI_SIMD_LEVEL_SSE42:
#if defined(__x86_64__) || defined(_M_X64)
            return (f & GPUI_SIMD_SSE42) != 0U;
#else
            return false;
#endif
        case GPUI_SIMD_LEVEL_AVX2:
#if defined(__x86_64__) || defined(_M_X64)
            return (f & (GPUI_SIMD_AVX2 | GPUI_SIMD_FMA)) == (GPUI_SIMD_AVX2 | GPUI_SIMD_FMA);
#else
            return false;
#endif
        case GPUI_SIMD_LEVEL_AVX512:
#if defined(__x86_64__) || defined(_M_X64)
            return (f & GPUI_SIMD_AVX512F) != 0U;
#else
            return false;
#endif
        case GPUI_SIMD_LEVEL_NEON:
#if defined(__aarch64__) || defined(_M_ARM64)
            return (f & GPUI_SIMD_NEON) != 0U;
#else
            return false;
#endif
        case GPUI_SIMD_LEVEL_WASM128:
#if defined(__wasm_simd128__)
            return (f & GPUI_SIMD_WASM128) != 0U;
#else
            return false;
#endif
    }
    return false;
}

const gpui_simd_ops_t *gpui_simd_get_for_level(gpui_simd_level_t level) {
    if (!gpui_simd_level_supported(level)) {
        return &gpui_simd_ops_scalar;
    }
#if defined(__x86_64__) || defined(_M_X64)
    switch (level) {
        case GPUI_SIMD_LEVEL_AVX512:
            return &gpui_simd_ops_avx512;
        case GPUI_SIMD_LEVEL_AVX2:
            return &gpui_simd_ops_avx2;
        case GPUI_SIMD_LEVEL_SSE42:
            return &gpui_simd_ops_sse42;
        case GPUI_SIMD_LEVEL_SCALAR:
        case GPUI_SIMD_LEVEL_NEON:
        case GPUI_SIMD_LEVEL_WASM128:
            return &gpui_simd_ops_scalar;
    }
#elif defined(__aarch64__) || defined(_M_ARM64)
    if (level == GPUI_SIMD_LEVEL_NEON) {
        return &gpui_simd_ops_neon;
    }
#elif defined(__wasm_simd128__)
    if (level == GPUI_SIMD_LEVEL_WASM128) {
        return &gpui_simd_ops_wasm128;
    }
#endif
    return &gpui_simd_ops_scalar;
}

static _Atomic(const gpui_simd_ops_t *) g_active_ops = nullptr;

const gpui_simd_ops_t *gpui_simd_get(void) {
    const gpui_simd_ops_t *ops = atomic_load_explicit(&g_active_ops, memory_order_acquire);
    if (GPUI_LIKELY(ops != nullptr)) {
        return ops;
    }
    ops = &gpui_simd_ops_scalar;
#if defined(__x86_64__) || defined(_M_X64)
    if (gpui_simd_level_supported(GPUI_SIMD_LEVEL_AVX512)) {
        ops = &gpui_simd_ops_avx512;
    } else if (gpui_simd_level_supported(GPUI_SIMD_LEVEL_AVX2)) {
        ops = &gpui_simd_ops_avx2;
    } else if (gpui_simd_level_supported(GPUI_SIMD_LEVEL_SSE42)) {
        ops = &gpui_simd_ops_sse42;
    }
#elif defined(__aarch64__) || defined(_M_ARM64)
    if (gpui_simd_level_supported(GPUI_SIMD_LEVEL_NEON)) {
        ops = &gpui_simd_ops_neon;
    }
#elif defined(__wasm_simd128__)
    ops = &gpui_simd_ops_wasm128;
#endif
    atomic_store_explicit(&g_active_ops, ops, memory_order_release);
    return ops;
}
