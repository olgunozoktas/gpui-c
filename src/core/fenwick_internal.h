#ifndef GPUI_FENWICK_INTERNAL_H
#define GPUI_FENWICK_INTERNAL_H

#include "gpui/collections.h"
#include <math.h>

/* Both endpoints follow the same binary lifting path until a cumulative
 * height falls between them. Keep the original addition order on each path. */
GPUI_INLINE size_t fenwick_top_bit(size_t count) {
#if defined(__GNUC__) || defined(__clang__)
    return (size_t)(1ULL << (63U - (unsigned)__builtin_clzll(count)));
#else
    size_t bit = 1U;
    while (bit <= count / 2U) { bit <<= 1U; }
    return bit;
#endif
}

GPUI_INLINE size_t fenwick_descend(const gpui_fenwick_t *ft, double target,
                                   size_t idx, double acc, size_t bit) {
    for (; bit != 0U; bit >>= 1U) {
        size_t next = idx + bit;
        if (next <= ft->count) {
            double sum = acc + ft->tree[next];
            if (sum <= target) {
                idx = next;
                acc = sum;
            }
        }
    }
    return idx < ft->count ? idx : ft->count - 1U;
}

GPUI_INLINE void fenwick_find_range(const gpui_fenwick_t *ft, double top, double bottom,
                                     size_t *first, size_t *last) {
    if (top <= 0.0 || bottom >= ft->total_sum || !GPUI_ISFINITE(bottom)) {
        *first = gpui_fenwick_find_offset(ft, top);
        *last = gpui_fenwick_find_offset(ft, bottom);
        return;
    }
    size_t idx = 0U;
    double acc = 0.0;
    for (size_t bit = fenwick_top_bit(ft->count); bit != 0U; bit >>= 1U) {
        size_t next = idx + bit;
        if (next > ft->count) { continue; }
        if (bit >= 8U) {
            GPUI_PREFETCH_R(&ft->tree[next - bit / 2U]);
            if (next + bit / 2U <= ft->count) {
                GPUI_PREFETCH_R(&ft->tree[next + bit / 2U]);
            }
        }
        double sum = acc + ft->tree[next];
        if (sum <= top) {
            idx = next;
            acc = sum;
        } else if (sum <= bottom) {
            *first = fenwick_descend(ft, top, idx, acc, bit / 2U);
            *last = fenwick_descend(ft, bottom, next, sum, bit / 2U);
            return;
        }
    }
    *first = *last = idx < ft->count ? idx : ft->count - 1U;
}
#endif
