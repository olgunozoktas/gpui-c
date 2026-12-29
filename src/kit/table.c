#include "gpui/kit.h"
#ifndef GPUI_WEB_BUILD
#include "../app/agent_internal.h"
#endif

#include <math.h>
#include <stdio.h>
#include <string.h>

gpui_status_t gpui_table_init(
    gpui_data_table_t *tbl,
    const gpui_table_column_t *cols,
    uint32_t col_count,
    size_t row_count,
    float row_height,
    float viewport_height,
    gpui_allocator_t backing) {
    if (tbl == nullptr || cols == nullptr || col_count == 0U || row_count > UINT32_MAX ||
        !GPUI_ISFINITE(row_height) || row_height <= 0.0f ||
        !GPUI_ISFINITE(viewport_height) || viewport_height <= 0.0f ||
        backing.alloc == nullptr || backing.free == nullptr) {
        return GPUI_ERR_INVALID_ARG;
    }
    size_t col_bytes = 0U;
    size_t row_bytes = 0U;
    if (gpui_ckd_mul_size(&col_bytes, (size_t)col_count, sizeof(gpui_table_column_t)) ||
        gpui_ckd_mul_size(&row_bytes, row_count, sizeof(uint32_t))) {
        return GPUI_ERR_OVERFLOW;
    }
    memset(tbl, 0, sizeof(*tbl));
    tbl->backing = backing;
    tbl->col_count = col_count;
    tbl->row_count = row_count;
    tbl->sort_col = -1;
    tbl->selected_row = SIZE_MAX;

    tbl->columns = (gpui_table_column_t *)backing.alloc(backing.ctx, col_bytes, alignof(gpui_table_column_t));
    if (tbl->columns == nullptr) {
        return GPUI_ERR_OUT_OF_MEMORY;
    }
    memcpy(tbl->columns, cols, col_bytes);
    for (uint32_t i = 0U; i < col_count; ++i) {
        tbl->columns[i].title[sizeof(tbl->columns[i].title) - 1U] = '\0';
    }

    if (row_count > 0U) {
        tbl->row_order = (uint32_t *)backing.alloc(backing.ctx, row_bytes, alignof(uint32_t));
        if (tbl->row_order == nullptr) {
            gpui_table_destroy(tbl);
            return GPUI_ERR_OUT_OF_MEMORY;
        }
        for (size_t i = 0U; i < row_count; ++i) {
            tbl->row_order[i] = (uint32_t)i;
        }
    }

    gpui_status_t st = gpui_vlist_init(&tbl->vlist, row_count, (double)row_height, viewport_height, 4U, backing);
    if (st != GPUI_OK) {
        gpui_table_destroy(tbl);
        return st;
    }
    return GPUI_OK;
}

void gpui_table_destroy(gpui_data_table_t *tbl) {
    if (tbl == nullptr) {
        return;
    }
    gpui_vlist_destroy(&tbl->vlist);
    if (tbl->columns != nullptr && tbl->backing.free != nullptr) {
        tbl->backing.free(tbl->backing.ctx, tbl->columns, (size_t)tbl->col_count * sizeof(gpui_table_column_t));
    }
    if (tbl->row_order != nullptr && tbl->backing.free != nullptr) {
        tbl->backing.free(tbl->backing.ctx, tbl->row_order, tbl->row_count * sizeof(uint32_t));
    }
    memset(tbl, 0, sizeof(*tbl));
}

gpui_status_t gpui_table_resize_col(gpui_data_table_t *tbl, uint32_t col_idx, float new_width) {
    if (tbl == nullptr || col_idx >= tbl->col_count || !GPUI_ISFINITE(new_width)) {
        return GPUI_ERR_INVALID_ARG;
    }
    gpui_table_column_t *c = &tbl->columns[col_idx];
    if (c->fixed) {
        return GPUI_ERR_INVALID_STATE;
    }
    c->width = new_width < c->min_width ? c->min_width : new_width;
    return GPUI_OK;
}

static bool table_less(
    uint32_t a,
    uint32_t b,
    uint32_t col_idx,
    bool asc,
    gpui_table_cmp_fn cmp,
    void *user_ctx) {
    int d = cmp(a, b, col_idx, user_ctx);
    return asc ? (d < 0) : (d > 0);
}

static void table_sift_down(
    uint32_t *arr,
    size_t root,
    size_t end,
    uint32_t col_idx,
    bool asc,
    gpui_table_cmp_fn cmp,
    void *user_ctx) {
    while ((root * 2U + 1U) <= end) {
        size_t child = root * 2U + 1U;
        size_t swap_idx = root;
        if (table_less(arr[swap_idx], arr[child], col_idx, asc, cmp, user_ctx)) {
            swap_idx = child;
        }
        if (child + 1U <= end && table_less(arr[swap_idx], arr[child + 1U], col_idx, asc, cmp, user_ctx)) {
            swap_idx = child + 1U;
        }
        if (swap_idx == root) {
            return;
        }
        uint32_t tmp = arr[root];
        arr[root] = arr[swap_idx];
        arr[swap_idx] = tmp;
        root = swap_idx;
    }
}

gpui_status_t gpui_table_sort(
    gpui_data_table_t *tbl,
    uint32_t col_idx,
    bool ascending,
    gpui_table_cmp_fn cmp,
    void *user_ctx) {
    if (tbl == nullptr || cmp == nullptr || col_idx >= tbl->col_count) {
        return GPUI_ERR_INVALID_ARG;
    }
    tbl->sort_col = (int32_t)col_idx;
    tbl->columns[col_idx].sort_asc = ascending;
    if (tbl->row_count < 2U || tbl->row_order == nullptr) {
        return GPUI_OK;
    }
    /* Deterministic worst-case O(N log N) iterative Heapsort (0 heap allocs, immune to QSort DoS) */
    size_t n = tbl->row_count;
    for (size_t start = (n / 2U); start > 0U; --start) {
        table_sift_down(tbl->row_order, start - 1U, n - 1U, col_idx, ascending, cmp, user_ctx);
    }
    for (size_t end = n - 1U; end > 0U; --end) {
        uint32_t tmp = tbl->row_order[end];
        tbl->row_order[end] = tbl->row_order[0];
        tbl->row_order[0] = tmp;
        table_sift_down(tbl->row_order, 0U, end - 1U, col_idx, ascending, cmp, user_ctx);
    }
    return GPUI_OK;
}

void gpui_table_paint_chrome(gpui_widget_ctx_t *ctx, gpui_data_table_t *tbl, gpui_rect_f_t bounds) {
    if (ctx == nullptr || ctx->win == nullptr || ctx->theme == nullptr || tbl == nullptr) {
        return;
    }
#ifndef GPUI_WEB_BUILD
    gpui_a11y_node_t semantic = {
        .id = UINT64_MAX - gpui_agent_pending_count(ctx->win), .role = GPUI_A11Y_TABLE,
        .bounds = bounds, .label = "Table",
    };
    (void)gpui_window_agent_emit(ctx->win, &semantic);
#endif
    const gpui_theme_t *th = ctx->theme;
    gpui_scene_t *scene = gpui_window_scene(ctx->win);

    gpui_quad_t frame = {
        .bounds = bounds,
        .bg_rgba = th->bg_surface,
        .border_rgba = th->border_subtle,
        .corner_radius = th->radius_md,
        .border_width = 1.0f,
    };
    (void)gpui_scene_push_quad(scene, &frame);

    /* Header row */
    float header_h = 30.0f;
    gpui_quad_t hdr = {
        .bounds = {bounds.x + 1.0f, bounds.y + 1.0f, bounds.w - 2.0f, header_h},
        .bg_rgba = th->bg_elevated,
    };
    (void)gpui_scene_push_quad(scene, &hdr);

    float cx = bounds.x + 8.0f;
    for (uint32_t c = 0U; c < tbl->col_count; ++c) {
        (void)gpui_window_paint_text(
            ctx->win, cx, bounds.y + 7.0f,
            tbl->columns[c].title, strlen(tbl->columns[c].title),
            th->font_size_sm, th->text_secondary);
        cx += tbl->columns[c].width;
    }

    /* Visible virtualized rows only (O(visible rows), constant cost at 1M rows!) */
    gpui_rect_f_t body = {bounds.x + 1.0f, bounds.y + header_h + 1.0f, bounds.w - 2.0f, bounds.h - header_h - 2.0f};
    if (gpui_scene_push_clip(scene, body) == GPUI_OK) {
        gpui_visible_range_t vis = gpui_vlist_visible_range(&tbl->vlist);
        float y = body.y + (float)vis.first_item_y;
        for (size_t r = vis.start_index; r < vis.end_index; ++r) {
            float rh = (float)gpui_fenwick_get(&tbl->vlist.heights, r);
            if ((r & 1U) == 1U) {
                gpui_quad_t stripe = {
                    .bounds = {body.x, y, body.w, rh},
                    .bg_rgba = th->bg_canvas,
                };
                (void)gpui_scene_push_quad(scene, &stripe);
            }
            char row_label[48];
            snprintf(row_label, sizeof(row_label), "Row #%zu", r);
            (void)gpui_window_paint_text(ctx->win, body.x + 8.0f, y + 4.0f, row_label, strlen(row_label), th->font_size_sm, th->text_primary);
            y += rh;
        }
        gpui_scene_pop_clip(scene);
    }
}
