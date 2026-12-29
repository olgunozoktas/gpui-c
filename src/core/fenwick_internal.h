#ifndef GPUI_FENWICK_INTERNAL_H
#define GPUI_FENWICK_INTERNAL_H

#include "gpui/collections.h"
#include <math.h>

/* For a nonempty implicit list the height and total are exact integers.
 * Eager lists retain their original uniform-height cache in tree[0]. */
GPUI_INLINE double fenwick_uniform_height(const gpui_fenwick_t *ft) {
    return ft->tree ? ft->tree[0] : ft->total_sum / (double)ft->count;
}

/* Only called for finite offsets inside the list and exact integer prefixes. */
GPUI_INLINE size_t uniform_index(double top, double height) {
    size_t index = (size_t)(top / height);
    /* Division can round up just below a boundary. */
    return (double)index * height > top ? index - 1U : index;
}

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

GPUI_INLINE void fenwick_prefetch_children(const gpui_fenwick_t *ft, size_t next, size_t bit) {
    if (bit >= 8U) {
        GPUI_PREFETCH_R(&ft->tree[next - bit / 2U]);
        if (next + bit / 2U <= ft->count) {
            GPUI_PREFETCH_R(&ft->tree[next + bit / 2U]);
        }
    }
}

GPUI_INLINE size_t fenwick_descend(const gpui_fenwick_t *ft, double target,
                                   size_t idx, double acc, size_t bit, double *prefix) {
    for (; bit != 0U; bit >>= 1U) {
        size_t next = idx + bit;
        if (next < ft->count || (prefix == nullptr && next == ft->count)) {
            fenwick_prefetch_children(ft, next, bit);
            double sum = acc + ft->tree[next];
            if (sum <= target) {
                idx = next;
                acc = sum;
            }
        }
    }
    if (prefix != nullptr) { *prefix = acc; }
    return idx < ft->count ? idx : ft->count - 1U;
}

GPUI_INLINE void fenwick_find_range(const gpui_fenwick_t *ft, double top, double bottom,
                                     size_t *first, size_t *last) {
    if (!ft->tree || top <= 0.0 || bottom >= ft->total_sum || !GPUI_ISFINITE(bottom)) {
        *first = gpui_fenwick_find_offset(ft, top);
        *last = gpui_fenwick_find_offset(ft, bottom);
        return;
    }
    size_t idx = 0U;
    double acc = 0.0;
    for (size_t bit = fenwick_top_bit(ft->count); bit != 0U; bit >>= 1U) {
        size_t next = idx + bit;
        if (next > ft->count) { continue; }
        fenwick_prefetch_children(ft, next, bit);
        double sum = acc + ft->tree[next];
        if (sum <= top) {
            idx = next;
            acc = sum;
        } else if (sum <= bottom) {
            *first = fenwick_descend(ft, top, idx, acc, bit / 2U, nullptr);
            *last = fenwick_descend(ft, bottom, next, sum, bit / 2U, nullptr);
            return;
        }
    }
    *first = *last = idx < ft->count ? idx : ft->count - 1U;
}
#endif
