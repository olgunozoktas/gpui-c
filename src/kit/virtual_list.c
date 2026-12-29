#include "gpui/kit.h"
#include "../core/fenwick_internal.h"

#include <math.h>
#include <string.h>

/* Keep positive half-open boundaries exclusive even when floating-point
 * addition or subtraction rounds a position to the next row. */
static double before_edge(double edge) {
#ifdef __wasm__
    /* WebAssembly f64 uses IEEE binary64. The freestanding libc lacks nextafter. */
    uint64_t bits;
    memcpy(&bits, &edge, sizeof(bits));
    --bits;
    memcpy(&edge, &bits, sizeof(bits));
    return edge;
#else
    return nextafter(edge, 0.0);
#endif
}

static void clamp_scroll(gpui_virtual_list_t *vl) {
    if (!GPUI_ISFINITE(vl->scroll_offset)) {
        vl->scroll_offset = 0.0;
    }
    double total = gpui_fenwick_total(&vl->heights);
    double max_scroll = total - (double)vl->viewport_height;
    if (max_scroll >= total && total > 0.0 && GPUI_ISFINITE(total)) max_scroll = before_edge(total);
    if (max_scroll < 0.0) {
        max_scroll = 0.0;
    }
    if (vl->scroll_offset < 0.0) {
        vl->scroll_offset = 0.0;
    } else if (vl->scroll_offset > max_scroll) {
        vl->scroll_offset = max_scroll;
    }
}

gpui_status_t gpui_vlist_init_uniform(
    gpui_virtual_list_t *vl, size_t item_count, double height, float viewport_height,
    uint32_t overscan, gpui_allocator_t backing) {
    if (!vl || !backing.alloc || !backing.free || !GPUI_ISFINITE(height) ||
        height <= 0.0 || height >= 0x1p53 || height != (double)(uint64_t)height ||
        !GPUI_ISFINITE(viewport_height) || viewport_height <= 0.0f)
        return GPUI_ERR_INVALID_ARG;
    /* Every prefix must be exactly representable. Keep enough address space
     * for the eventual 1-based array, including its unused first element. */
    double total = (double)item_count * height;
    if (total >= 0x1p53 || item_count >= SIZE_MAX / sizeof(double)) return GPUI_ERR_OVERFLOW;
    *vl = (gpui_virtual_list_t){
        .heights = {.count = item_count, .total_sum = total, .backing = backing},
        .viewport_height = viewport_height, .overscan = overscan
    };
    return GPUI_OK;
}

gpui_status_t gpui_vlist_init(
    gpui_virtual_list_t *vl,
    size_t item_count,
    double default_item_height,
    float viewport_height,
    uint32_t overscan,
    gpui_allocator_t backing) {
    if (vl == nullptr || !GPUI_ISFINITE(default_item_height) || default_item_height <= 0.0 ||
        !GPUI_ISFINITE(viewport_height) || viewport_height <= 0.0f) {
        return GPUI_ERR_INVALID_ARG;
    }
    memset(vl, 0, sizeof(*vl));
    gpui_status_t st = gpui_fenwick_init(&vl->heights, item_count, default_item_height, backing);
    if (st != GPUI_OK) {
        return st;
    }
    /* The unused slot of the 1-based tree can hold a uniform height until
     * the first change. Restrict this shortcut to exact integer prefixes. */
    if (item_count != 0U && vl->heights.total_sum < 0x1p53 &&
        default_item_height == (double)(uint64_t)default_item_height) {
        vl->heights.tree[0] = default_item_height;
    }
    vl->viewport_height = viewport_height;
    vl->overscan = overscan;
    vl->scroll_offset = 0.0;
    return GPUI_OK;
}

void gpui_vlist_destroy(gpui_virtual_list_t *vl) {
    if (vl == nullptr) {
        return;
    }
    gpui_fenwick_destroy(&vl->heights);
    memset(vl, 0, sizeof(*vl));
}

gpui_status_t gpui_vlist_set_item_height(gpui_virtual_list_t *vl, size_t index, double height) {
    if (vl == nullptr || !GPUI_ISFINITE(height) || height <= 0.0) {
        return GPUI_ERR_INVALID_ARG;
    }
    gpui_status_t st = gpui_fenwick_set(&vl->heights, index, height);
    if (st == GPUI_OK) {
        clamp_scroll(vl);
    }
    return st;
}

void gpui_vlist_scroll_by(gpui_virtual_list_t *vl, double delta_y) {
    if (vl == nullptr || !GPUI_ISFINITE(delta_y)) {
        return;
    }
    vl->scroll_offset += delta_y;
    clamp_scroll(vl);
}

void gpui_vlist_scroll_to(gpui_virtual_list_t *vl, double offset_y) {
    if (vl == nullptr || !GPUI_ISFINITE(offset_y)) {
        return;
    }
    vl->scroll_offset = offset_y;
    clamp_scroll(vl);
}

gpui_status_t gpui_vlist_scroll_to_item(
    gpui_virtual_list_t *vl, size_t index, double offset_in_item) {
    if (vl == nullptr || index >= vl->heights.count || !GPUI_ISFINITE(offset_in_item) ||
        offset_in_item < 0.0) {
        return GPUI_ERR_INVALID_ARG;
    }
    const double uniform = fenwick_uniform_height(&vl->heights);
    const double height = uniform > 0.0 ? uniform : gpui_fenwick_get(&vl->heights, index);
    if (offset_in_item >= height) { return GPUI_ERR_INVALID_ARG; }
    double start = uniform > 0.0 ? (double)index * uniform : gpui_fenwick_prefix_sum(&vl->heights, index);
    double target = start + offset_in_item;
    if (!GPUI_ISFINITE(target)) { return GPUI_ERR_OVERFLOW; }
    if (uniform > 0.0 && target >= start + height) target = before_edge(start + height);
    gpui_vlist_scroll_to(vl, target);
    return GPUI_OK;
}

gpui_status_t gpui_vlist_logical_scroll_top(
    const gpui_virtual_list_t *vl, size_t *out_index, double *out_offset_in_item) {
    if (vl == nullptr || out_index == nullptr || out_offset_in_item == nullptr) {
        return GPUI_ERR_INVALID_ARG;
    }
    const gpui_fenwick_t *ft = &vl->heights;
    if (ft->count == 0U) { return GPUI_ERR_NOT_FOUND; }
    const double top = vl->scroll_offset;
    if (!GPUI_ISFINITE(top) || top < 0.0 || top >= ft->total_sum) {
        return GPUI_ERR_INVALID_STATE;
    }

    size_t index;
    double prefix;
    const double uniform = fenwick_uniform_height(ft);
    if (uniform > 0.0) {
        index = uniform_index(top, uniform);
        prefix = (double)index * uniform;
    } else {
        index = fenwick_descend(ft, top, 0U, 0.0, fenwick_top_bit(ft->count), &prefix);
    }
    *out_index = index;
    *out_offset_in_item = top - prefix;
    return GPUI_OK;
}

gpui_visible_range_t gpui_vlist_visible_range(const gpui_virtual_list_t *vl) {
    gpui_visible_range_t r = {0U, 0U, 0.0};
    if (vl == nullptr || vl->heights.count == 0U) {
        return r;
    }
    size_t first, last;
    const double top = vl->scroll_offset;
    const double bottom = top + (double)vl->viewport_height;
    const double uniform = fenwick_uniform_height(&vl->heights);
    if (uniform > 0.0 && top >= 0.0 && top < vl->heights.total_sum && bottom >= top) {
        first = uniform_index(top, uniform);
        last = bottom >= vl->heights.total_sum ? vl->heights.count - 1U : uniform_index(bottom, uniform);
    } else {
        fenwick_find_range(&vl->heights, top, bottom, &first, &last);
    }

    size_t start = (first > vl->overscan) ? (first - vl->overscan) : 0U;
    size_t end = last + 1U;
    if (vl->heights.count - end < vl->overscan) {
        end = vl->heights.count;
    } else {
        end += vl->overscan;
    }
    r.start_index = start;
    r.end_index = end;
    double prefix = uniform > 0.0 ? (double)start * uniform : gpui_fenwick_prefix_sum(&vl->heights, start);
    r.first_item_y = prefix - top;
    return r;
}
