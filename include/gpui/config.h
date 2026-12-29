#ifndef GPUI_CONFIG_H
#define GPUI_CONFIG_H

#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>
#include <limits.h>

#if defined(__has_include)
#  if __has_include(<stdckdint.h>)
#    include <stdckdint.h>
#    define GPUI_HAS_STDCKDINT 1
#  else
#    define GPUI_HAS_STDCKDINT 0
#  endif
#else
#  define GPUI_HAS_STDCKDINT 0
#endif

#ifdef __cplusplus
#  define GPUI_EXTERN_C_BEGIN extern "C" {
#  define GPUI_EXTERN_C_END }
#else
#  define GPUI_EXTERN_C_BEGIN
#  define GPUI_EXTERN_C_END
#endif

/* ABI Version */
#define GPUI_ABI_VERSION_MAJOR 0U
#define GPUI_ABI_VERSION_MINOR 1U
#define GPUI_ABI_VERSION_PATCH 0U
#define GPUI_ABI_VERSION ((GPUI_ABI_VERSION_MAJOR << 16U) | (GPUI_ABI_VERSION_MINOR << 8U) | GPUI_ABI_VERSION_PATCH)

/* Symbol visibility */
#if defined(GPUI_STATIC)
#  define GPUI_API
#elif defined(_WIN32) || defined(__CYGWIN__)
#  if defined(GPUI_BUILDING_LIBRARY)
#    define GPUI_API __declspec(dllexport)
#  else
#    define GPUI_API __declspec(dllimport)
#  endif
#elif defined(__GNUC__) || defined(__clang__)
#  define GPUI_API __attribute__((visibility("default")))
#else
#  define GPUI_API
#endif

/* Compiler hints (C23 & C++20 compatible GPUI_RESTRICT) */
#if defined(__cplusplus)
#  if defined(__GNUC__) || defined(__clang__)
#    define GPUI_RESTRICT __restrict__
#  elif defined(_MSC_VER)
#    define GPUI_RESTRICT __restrict
#  else
#    define GPUI_RESTRICT
#  endif
#else
#  define GPUI_RESTRICT restrict
#endif

#if defined(__GNUC__) || defined(__clang__)
#  define GPUI_LIKELY(x)   __builtin_expect(!!(x), 1)
#  define GPUI_UNLIKELY(x) __builtin_expect(!!(x), 0)
#  define GPUI_INLINE      static inline __attribute__((always_inline))
#  define GPUI_NOINLINE    __attribute__((noinline))
#  define GPUI_PREFETCH_R(p) __builtin_prefetch((p), 0, 3)
#  define GPUI_PREFETCH_W(p) __builtin_prefetch((p), 1, 3)
#  define GPUI_ISFINITE(x)   (__builtin_isfinite(x) != 0)
#else
#  define GPUI_LIKELY(x)   (x)
#  define GPUI_UNLIKELY(x) (x)
#  define GPUI_INLINE      static inline
#  define GPUI_NOINLINE
#  define GPUI_PREFETCH_R(p) ((void)(p))
#  define GPUI_PREFETCH_W(p) ((void)(p))
#  define GPUI_ISFINITE(x)   (isfinite(x) != 0)
#endif

/* Conservative cache-line alignment (avoid false sharing across x86_64 64B and Apple Silicon 128B) */
#if defined(__APPLE__) && defined(__aarch64__)
#  define GPUI_CACHE_LINE_SIZE 128U
#else
#  define GPUI_CACHE_LINE_SIZE 64U
#endif
#define GPUI_ALIGNAS(n) alignas(n)

/* Feature macro normalization for -Wundef safety */
#ifndef GPUI_HAS_FREETYPE
#  define GPUI_HAS_FREETYPE 0
#endif
#ifndef GPUI_HAS_HARFBUZZ
#  define GPUI_HAS_HARFBUZZ 0
#endif
#ifndef GPUI_HAS_FRIBIDI
#  define GPUI_HAS_FRIBIDI 0
#endif
#ifndef GPUI_HAS_FONTCONFIG
#  define GPUI_HAS_FONTCONFIG 0
#endif
#ifndef GPUI_HAS_LIBPNG
#  define GPUI_HAS_LIBPNG 0
#endif
#ifndef GPUI_HAS_X11
#  define GPUI_HAS_X11 0
#endif
#ifndef GPUI_HAS_WAYLAND
#  define GPUI_HAS_WAYLAND 0
#endif
#ifndef GPUI_HAS_WIN32
#  define GPUI_HAS_WIN32 0
#endif
#ifndef GPUI_HAS_MACOS
#  define GPUI_HAS_MACOS 0
#endif
#ifndef GPUI_HAS_ANDROID
#  define GPUI_HAS_ANDROID 0
#endif
#ifndef GPUI_HAS_IOS
#  define GPUI_HAS_IOS 0
#endif
#ifndef GPUI_HAS_VULKAN
#  define GPUI_HAS_VULKAN 0
#endif

/* Checked unsigned size_t arithmetic (ISO C23 <stdckdint.h> with portable fallback) */
GPUI_INLINE bool gpui_ckd_add_size(size_t *out, size_t a, size_t b) {
#if GPUI_HAS_STDCKDINT
    return ckd_add(out, a, b);
#else
    if (a > SIZE_MAX - b) {
        return true;
    }
    *out = a + b;
    return false;
#endif
}

GPUI_INLINE bool gpui_ckd_mul_size(size_t *out, size_t a, size_t b) {
#if GPUI_HAS_STDCKDINT
    return ckd_mul(out, a, b);
#else
    if (a != 0U && b > SIZE_MAX / a) {
        return true;
    }
    *out = a * b;
    return false;
#endif
}

GPUI_INLINE bool gpui_ckd_sub_size(size_t *out, size_t a, size_t b) {
#if GPUI_HAS_STDCKDINT
    return ckd_sub(out, a, b);
#else
    if (b > a) {
        return true;
    }
    *out = a - b;
    return false;
#endif
}

GPUI_INLINE bool gpui_is_power_of_two(size_t v) {
    return v != 0U && (v & (v - 1U)) == 0U;
}

GPUI_INLINE bool gpui_align_up_checked(size_t *out, size_t value, size_t align) {
    if (!gpui_is_power_of_two(align)) {
        return true;
    }
    size_t mask = align - 1U;
    size_t sum = 0U;
    if (gpui_ckd_add_size(&sum, value, mask)) {
        return true;
    }
    *out = sum & ~mask;
    return false;
}

static_assert(sizeof(uint32_t) == 4U, "uint32_t must be 4 bytes");
static_assert(sizeof(uint64_t) == 8U, "uint64_t must be 8 bytes");
static_assert(sizeof(float) == 4U, "IEEE-754 float must be 4 bytes");

#endif /* GPUI_CONFIG_H */
