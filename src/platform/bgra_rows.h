#ifndef GPUI_BGRA_ROWS_H
#define GPUI_BGRA_ROWS_H

#include <stddef.h>
#include <stdint.h>

static inline uint32_t gpui_bgra_pixel(uint32_t p) {
    /* Flip only the bits where red and blue differ. Keeping this a single
     * unsigned expression lets the portable GCC build vectorize both loops. */
    const uint32_t flip = (p ^ (p >> 16U)) & 0xffU;
    return p ^ flip ^ (flip << 16U);
}

/* Check only the outer rows. Fail fast for a changed first pixel on
 * dense frames, then allow the compiler to vectorize the reduction. */
static inline bool gpui_bgra_same_row(const uint32_t *dst, const uint32_t *src, uint32_t width) {
    if (gpui_bgra_pixel(src[0]) != dst[0]) return false;
    uint32_t changed = 0;
    for (uint32_t x = 1; x < width; ++x) changed |= gpui_bgra_pixel(src[x]) ^ dst[x];
    return changed == 0;
}

/* Exact comparison against the previous converted frame. A nonempty
 * source and equal, positive dimensions are required. */
static inline void gpui_bgra_changed_rows(const uint32_t *dst, const uint32_t *src,
                                          uint32_t width, uint32_t height,
                                          uint32_t *first, uint32_t *end) {
    uint32_t lo = 0, hi = height;
    while (lo < hi) {
        const size_t offset = (size_t)lo * width;
        if (!gpui_bgra_same_row(dst + offset, src + offset, width)) break;
        ++lo;
    }
    while (hi - lo > 1U) {
        const size_t offset = (size_t)(hi - 1U) * width;
        if (!gpui_bgra_same_row(dst + offset, src + offset, width)) break;
        --hi;
    }
    *first = lo;
    *end = hi;
}

#endif
