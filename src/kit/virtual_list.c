#include "gpui/kit.h"
#include "../core/fenwick_internal.h"

#include <math.h>
#include <string.h>

static void clamp_scroll(gpui_virtual_list_t *vl) {
    if (!GPUI_ISFINITE(vl->scroll_offset)) {
        vl->scroll_offset = 0.0;
    }
    double max_scroll = gpui_fenwick_total(&vl->heights) - (double)vl->viewport_height;
    if (max_scroll < 0.0) {
        max_scroll = 0.0;
    }
    if (vl->scroll_offset < 0.0) {
        vl->scroll_offset = 0.0;
    } else if (vl->scroll_offset > max_scroll) {
        vl->scroll_offset = max_scroll;
    }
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

gpui_visible_range_t gpui_vlist_visible_range(const gpui_virtual_list_t *vl) {
    gpui_visible_range_t r = {0U, 0U, 0.0};
    if (vl == nullptr || vl->heights.count == 0U) {
        return r;
    }
    size_t first, last;
    fenwick_find_range(&vl->heights, vl->scroll_offset,
                       vl->scroll_offset + (double)vl->viewport_height, &first, &last);

    size_t start = (first > vl->overscan) ? (first - vl->overscan) : 0U;
    size_t end = last + 1U;
    if (vl->heights.count - end < vl->overscan) {
        end = vl->heights.count;
    } else {
        end += vl->overscan;
    }
    r.start_index = start;
    r.end_index = end;
    r.first_item_y = gpui_fenwick_prefix_sum(&vl->heights, start) - vl->scroll_offset;
    return r;
}
