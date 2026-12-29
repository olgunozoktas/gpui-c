#include "gpui/kit.h"
#ifndef GPUI_WEB_BUILD
#include "../app/agent_internal.h"
#endif

#include <math.h>
#include <stdio.h>
#include <string.h>

void gpui_dock_init(gpui_dock_tree_t *dock, uint32_t root_panel_id, const char *root_title) {
    if (dock == nullptr) {
        return;
    }
    memset(dock, 0, sizeof(*dock));
    dock->node_count = 1U;
    dock->root = 0U;
    dock->nodes[0].is_leaf = true;
    dock->nodes[0].panel_id = root_panel_id;
    dock->nodes[0].ratio = 0.5f;
    if (root_title != nullptr) {
        snprintf(dock->nodes[0].title, sizeof(dock->nodes[0].title), "%s", root_title);
    }
}

gpui_status_t gpui_dock_split(
    gpui_dock_tree_t *dock,
    uint32_t leaf_node_idx,
    gpui_split_axis_t axis,
    float ratio,
    uint32_t new_panel_id,
    const char *new_title,
    uint32_t *out_new_leaf_idx) {
    if (dock == nullptr || dock->node_count == 0U || dock->node_count > 64U ||
        leaf_node_idx >= dock->node_count || !dock->nodes[leaf_node_idx].is_leaf) {
        return GPUI_ERR_INVALID_ARG;
    }
    if (dock->node_count > 62U) {
        return GPUI_ERR_CAPACITY_EXCEEDED;
    }
    if (!GPUI_ISFINITE(ratio)) {
        ratio = 0.5f;
    }
    if (ratio < 0.05f) { ratio = 0.05f; }
    if (ratio > 0.95f) { ratio = 0.95f; }

    uint32_t c1 = dock->node_count++;
    uint32_t c2 = dock->node_count++;
    dock->nodes[c1] = dock->nodes[leaf_node_idx];
    dock->nodes[c1].is_leaf = true;

    memset(&dock->nodes[c2], 0, sizeof(gpui_dock_node_t));
    dock->nodes[c2].is_leaf = true;
    dock->nodes[c2].panel_id = new_panel_id;
    dock->nodes[c2].ratio = 0.5f;
    if (new_title != nullptr) {
        snprintf(dock->nodes[c2].title, sizeof(dock->nodes[c2].title), "%s", new_title);
    }

    dock->nodes[leaf_node_idx].is_leaf = false;
    dock->nodes[leaf_node_idx].axis = axis;
    dock->nodes[leaf_node_idx].ratio = ratio;
    dock->nodes[leaf_node_idx].first_child = c1;
    dock->nodes[leaf_node_idx].second_child = c2;

    if (out_new_leaf_idx != nullptr) {
        *out_new_leaf_idx = c2;
    }
    return GPUI_OK;
}

static void dock_layout_rec(gpui_dock_tree_t *dock, uint32_t idx, gpui_rect_f_t bounds, uint32_t depth) {
    if (idx >= dock->node_count || idx >= 64U || depth >= 64U) {
        return;
    }
    if (!GPUI_ISFINITE(bounds.x)) { bounds.x = 0.0f; }
    if (!GPUI_ISFINITE(bounds.y)) { bounds.y = 0.0f; }
    if (!GPUI_ISFINITE(bounds.w) || bounds.w < 0.0f) { bounds.w = 0.0f; }
    if (!GPUI_ISFINITE(bounds.h) || bounds.h < 0.0f) { bounds.h = 0.0f; }

    gpui_dock_node_t *n = &dock->nodes[idx];
    n->computed_rect = bounds;
    if (n->is_leaf) {
        return;
    }
    float ratio = GPUI_ISFINITE(n->ratio) ? n->ratio : 0.5f;
    if (ratio < 0.05f) { ratio = 0.05f; }
    if (ratio > 0.95f) { ratio = 0.95f; }

    const float divider = 4.0f;
    if (n->axis == GPUI_SPLIT_HORIZONTAL) {
        float avail = bounds.w > divider ? (bounds.w - divider) : 0.0f;
        float w1 = avail * ratio;
        float w2 = avail - w1;
        dock_layout_rec(dock, n->first_child, (gpui_rect_f_t){bounds.x, bounds.y, w1, bounds.h}, depth + 1U);
        dock_layout_rec(dock, n->second_child, (gpui_rect_f_t){bounds.x + w1 + (avail > 0.0f ? divider : 0.0f), bounds.y, w2, bounds.h}, depth + 1U);
    } else {
        float avail = bounds.h > divider ? (bounds.h - divider) : 0.0f;
        float h1 = avail * ratio;
        float h2 = avail - h1;
        dock_layout_rec(dock, n->first_child, (gpui_rect_f_t){bounds.x, bounds.y, bounds.w, h1}, depth + 1U);
        dock_layout_rec(dock, n->second_child, (gpui_rect_f_t){bounds.x, bounds.y + h1 + (avail > 0.0f ? divider : 0.0f), bounds.w, h2}, depth + 1U);
    }
}

void gpui_dock_layout(gpui_dock_tree_t *dock, gpui_rect_f_t bounds) {
    if (dock != nullptr && dock->node_count > 0U && dock->node_count <= 64U && dock->root < dock->node_count) {
        dock_layout_rec(dock, dock->root, bounds, 0U);
    }
}

void gpui_dock_paint(gpui_widget_ctx_t *ctx, const gpui_dock_tree_t *dock) {
    if (ctx == nullptr || ctx->win == nullptr || ctx->theme == nullptr || dock == nullptr) {
        return;
    }
    const gpui_theme_t *th = ctx->theme;
    gpui_scene_t *scene = gpui_window_scene(ctx->win);
    uint32_t count = dock->node_count <= 64U ? dock->node_count : 64U;
    for (uint32_t i = 0U; i < count; ++i) {
        const gpui_dock_node_t *n = &dock->nodes[i];
        if (!n->is_leaf) {
            continue;
        }
#ifndef GPUI_WEB_BUILD
        gpui_a11y_node_t semantic = {
            .id = UINT64_MAX - gpui_agent_pending_count(ctx->win), .role = GPUI_A11Y_GROUP,
            .bounds = n->computed_rect, .label = "Dock panel",
        };
        (void)gpui_window_agent_emit(ctx->win, &semantic);
#endif
        gpui_quad_t pane = {
            .bounds = n->computed_rect,
            .bg_rgba = th->bg_surface,
            .border_rgba = th->border_subtle,
            .corner_radius = th->radius_sm,
            .border_width = 1.0f,
        };
        float tb_w = n->computed_rect.w > 2.0f ? (n->computed_rect.w - 2.0f) : 0.0f;
        float tb_h = n->computed_rect.h > 26.0f ? 26.0f : n->computed_rect.h;
        gpui_quad_t title_bar = {
            .bounds = {n->computed_rect.x + 1.0f, n->computed_rect.y + 1.0f, tb_w, tb_h},
            .bg_rgba = th->bg_elevated,
        };
        (void)gpui_scene_push_quad(scene, &pane);
        (void)gpui_scene_push_quad(scene, &title_bar);
        const char *nul = (const char *)memchr(n->title, '\0', sizeof(n->title));
        size_t tlen = nul != nullptr ? (size_t)(nul - n->title) : sizeof(n->title);
        (void)gpui_window_paint_text(
            ctx->win, n->computed_rect.x + 10.0f, n->computed_rect.y + 6.0f,
            n->title, tlen, th->font_size_sm, th->text_primary);
    }
}
