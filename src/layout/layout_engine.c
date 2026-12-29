#include "gpui/layout.h"

#include <math.h>
#include <string.h>

/*
 * Data-Oriented Structure-of-Arrays (SoA) Incremental Layout Engine:
 * - Hot geometry arrays (x, y, w, h) are contiguous 64-byte aligned floats
 *   ready for SIMD batch culling and hit-testing.
 * - Dirty flags propagate upward (NODE_DIRTY | SUBTREE_DIRTY).
 * - Constraint memoization (cached_avail_w, cached_avail_h, cached_origin_x/y)
 *   skips clean subtrees in O(1) when neither subtree nor incoming constraints changed.
 */
#define LAYOUT_FLAG_SELF_DIRTY    ((uint8_t)(1U << 0U))
#define LAYOUT_FLAG_SUBTREE_DIRTY ((uint8_t)(1U << 1U))
#define LAYOUT_FLAG_HAS_CACHE     ((uint8_t)(1U << 2U))

struct gpui_layout_engine {
    uint32_t max_nodes;
    uint32_t count;

    /* Tree topology (compact indices, zero pointer chasing) */
    uint32_t *parent;
    uint32_t *first_child;
    uint32_t *last_child;
    uint32_t *next_sibling;
    uint32_t *child_count;

    /* Hot computed SoA rectangles (64-byte aligned for AVX2/AVX-512) */
    float *out_x;
    float *out_y;
    float *out_w;
    float *out_h;

    /* Hot incremental cache & dirty bits */
    uint8_t *flags;
    float *cached_avail_w;
    float *cached_avail_h;
    float *cached_ox;
    float *cached_oy;

    /* Cold style array */
    gpui_layout_style_t *styles;

    gpui_layout_stats_t stats;
    gpui_allocator_t backing;
};

static float clamp_dim(float v, float min_v, float max_v) {
    if (v < min_v) {
        v = min_v;
    }
    if (max_v > 0.0f && v > max_v) {
        v = max_v;
    }
    return v < 0.0f ? 0.0f : v;
}

static bool feq(float a, float b) {
    return fabsf(a - b) <= 1e-4f;
}

gpui_layout_engine_t *gpui_layout_create(uint32_t max_nodes, gpui_allocator_t backing) {
    if (max_nodes == 0U || backing.alloc == nullptr || backing.free == nullptr) {
        return nullptr;
    }
    gpui_layout_engine_t *e = (gpui_layout_engine_t *)backing.alloc(
        backing.ctx, sizeof(gpui_layout_engine_t), alignof(gpui_layout_engine_t));
    if (e == nullptr) {
        return nullptr;
    }
    memset(e, 0, sizeof(*e));
    e->backing = backing;
    e->max_nodes = max_nodes;
    size_t n = (size_t)max_nodes;
    size_t u32_bytes = 0U;
    size_t f32_bytes = 0U;
    size_t style_bytes = 0U;
    if (gpui_ckd_mul_size(&u32_bytes, n, sizeof(uint32_t)) ||
        gpui_ckd_mul_size(&f32_bytes, n, sizeof(float)) ||
        gpui_ckd_mul_size(&style_bytes, n, sizeof(gpui_layout_style_t))) {
        backing.free(backing.ctx, e, sizeof(gpui_layout_engine_t));
        return nullptr;
    }

    e->parent = (uint32_t *)backing.alloc(backing.ctx, u32_bytes, GPUI_CACHE_LINE_SIZE);
    e->first_child = (uint32_t *)backing.alloc(backing.ctx, u32_bytes, GPUI_CACHE_LINE_SIZE);
    e->last_child = (uint32_t *)backing.alloc(backing.ctx, u32_bytes, GPUI_CACHE_LINE_SIZE);
    e->next_sibling = (uint32_t *)backing.alloc(backing.ctx, u32_bytes, GPUI_CACHE_LINE_SIZE);
    e->child_count = (uint32_t *)backing.alloc(backing.ctx, u32_bytes, GPUI_CACHE_LINE_SIZE);

    e->out_x = (float *)backing.alloc(backing.ctx, f32_bytes, GPUI_CACHE_LINE_SIZE);
    e->out_y = (float *)backing.alloc(backing.ctx, f32_bytes, GPUI_CACHE_LINE_SIZE);
    e->out_w = (float *)backing.alloc(backing.ctx, f32_bytes, GPUI_CACHE_LINE_SIZE);
    e->out_h = (float *)backing.alloc(backing.ctx, f32_bytes, GPUI_CACHE_LINE_SIZE);

    e->flags = (uint8_t *)backing.alloc(backing.ctx, n, GPUI_CACHE_LINE_SIZE);
    e->cached_avail_w = (float *)backing.alloc(backing.ctx, f32_bytes, GPUI_CACHE_LINE_SIZE);
    e->cached_avail_h = (float *)backing.alloc(backing.ctx, f32_bytes, GPUI_CACHE_LINE_SIZE);
    e->cached_ox = (float *)backing.alloc(backing.ctx, f32_bytes, GPUI_CACHE_LINE_SIZE);
    e->cached_oy = (float *)backing.alloc(backing.ctx, f32_bytes, GPUI_CACHE_LINE_SIZE);

    e->styles = (gpui_layout_style_t *)backing.alloc(backing.ctx, style_bytes, GPUI_CACHE_LINE_SIZE);

    if (e->parent == nullptr || e->first_child == nullptr || e->last_child == nullptr ||
        e->next_sibling == nullptr || e->child_count == nullptr || e->out_x == nullptr ||
        e->out_y == nullptr || e->out_w == nullptr || e->out_h == nullptr ||
        e->flags == nullptr || e->cached_avail_w == nullptr || e->cached_avail_h == nullptr ||
        e->cached_ox == nullptr || e->cached_oy == nullptr || e->styles == nullptr) {
        gpui_layout_destroy(e);
        return nullptr;
    }
    return e;
}

void gpui_layout_destroy(gpui_layout_engine_t *e) {
    if (e == nullptr) {
        return;
    }
    gpui_allocator_t b = e->backing;
    size_t n = (size_t)e->max_nodes;
    if (e->parent != nullptr) { b.free(b.ctx, e->parent, n * sizeof(uint32_t)); }
    if (e->first_child != nullptr) { b.free(b.ctx, e->first_child, n * sizeof(uint32_t)); }
    if (e->last_child != nullptr) { b.free(b.ctx, e->last_child, n * sizeof(uint32_t)); }
    if (e->next_sibling != nullptr) { b.free(b.ctx, e->next_sibling, n * sizeof(uint32_t)); }
    if (e->child_count != nullptr) { b.free(b.ctx, e->child_count, n * sizeof(uint32_t)); }
    if (e->out_x != nullptr) { b.free(b.ctx, e->out_x, n * sizeof(float)); }
    if (e->out_y != nullptr) { b.free(b.ctx, e->out_y, n * sizeof(float)); }
    if (e->out_w != nullptr) { b.free(b.ctx, e->out_w, n * sizeof(float)); }
    if (e->out_h != nullptr) { b.free(b.ctx, e->out_h, n * sizeof(float)); }
    if (e->flags != nullptr) { b.free(b.ctx, e->flags, n); }
    if (e->cached_avail_w != nullptr) { b.free(b.ctx, e->cached_avail_w, n * sizeof(float)); }
    if (e->cached_avail_h != nullptr) { b.free(b.ctx, e->cached_avail_h, n * sizeof(float)); }
    if (e->cached_ox != nullptr) { b.free(b.ctx, e->cached_ox, n * sizeof(float)); }
    if (e->cached_oy != nullptr) { b.free(b.ctx, e->cached_oy, n * sizeof(float)); }
    if (e->styles != nullptr) { b.free(b.ctx, e->styles, n * sizeof(gpui_layout_style_t)); }
    b.free(b.ctx, e, sizeof(gpui_layout_engine_t));
}

void gpui_layout_clear(gpui_layout_engine_t *engine) {
    if (engine != nullptr) {
        engine->count = 0U;
        memset(&engine->stats, 0, sizeof(engine->stats));
    }
}

static void propagate_dirty_up(gpui_layout_engine_t *e, uint32_t id) {
    e->flags[id] |= (uint8_t)(LAYOUT_FLAG_SELF_DIRTY | LAYOUT_FLAG_SUBTREE_DIRTY);
    uint32_t cur = e->parent[id];
    while (cur != GPUI_LAYOUT_INVALID) {
        if ((e->flags[cur] & LAYOUT_FLAG_SUBTREE_DIRTY) != 0U) {
            break; /* Ancestors already marked dirty */
        }
        e->flags[cur] |= LAYOUT_FLAG_SUBTREE_DIRTY;
        cur = e->parent[cur];
    }
}

gpui_status_t gpui_layout_add_node(
    gpui_layout_engine_t *engine,
    gpui_layout_id_t parent,
    const gpui_layout_style_t *style,
    gpui_layout_id_t *out_id) {
    if (engine == nullptr || out_id == nullptr) {
        return GPUI_ERR_INVALID_ARG;
    }
    if (engine->count >= engine->max_nodes) {
        return GPUI_ERR_CAPACITY_EXCEEDED;
    }
    if (parent != GPUI_LAYOUT_INVALID && parent >= engine->count) {
        return GPUI_ERR_INVALID_ARG;
    }
    uint32_t id = engine->count++;
    engine->parent[id] = parent;
    engine->first_child[id] = GPUI_LAYOUT_INVALID;
    engine->last_child[id] = GPUI_LAYOUT_INVALID;
    engine->next_sibling[id] = GPUI_LAYOUT_INVALID;
    engine->child_count[id] = 0U;
    engine->out_x[id] = 0.0f;
    engine->out_y[id] = 0.0f;
    engine->out_w[id] = 0.0f;
    engine->out_h[id] = 0.0f;
    engine->flags[id] = (uint8_t)(LAYOUT_FLAG_SELF_DIRTY | LAYOUT_FLAG_SUBTREE_DIRTY);
    engine->cached_avail_w[id] = -1.0f;
    engine->cached_avail_h[id] = -1.0f;
    engine->cached_ox[id] = -1.0f;
    engine->cached_oy[id] = -1.0f;
    engine->styles[id] = (style != nullptr) ? *style : gpui_layout_style_default();

    if (parent != GPUI_LAYOUT_INVALID) {
        if (engine->first_child[parent] == GPUI_LAYOUT_INVALID) {
            engine->first_child[parent] = id;
            engine->last_child[parent] = id;
        } else {
            engine->next_sibling[engine->last_child[parent]] = id;
            engine->last_child[parent] = id;
        }
        engine->child_count[parent] += 1U;
        propagate_dirty_up(engine, parent);
    }

    *out_id = id;
    engine->stats.total_nodes = engine->count;
    return GPUI_OK;
}

gpui_status_t gpui_layout_set_style(
    gpui_layout_engine_t *engine,
    gpui_layout_id_t id,
    const gpui_layout_style_t *style) {
    if (engine == nullptr || style == nullptr || id >= engine->count) {
        return GPUI_ERR_INVALID_ARG;
    }
    engine->styles[id] = *style;
    propagate_dirty_up(engine, id);
    if (engine->parent[id] != GPUI_LAYOUT_INVALID) {
        engine->flags[engine->parent[id]] |= LAYOUT_FLAG_SELF_DIRTY;
    }
    return GPUI_OK;
}

gpui_status_t gpui_layout_mark_dirty(gpui_layout_engine_t *engine, gpui_layout_id_t id) {
    if (engine == nullptr || id >= engine->count) {
        return GPUI_ERR_INVALID_ARG;
    }
    propagate_dirty_up(engine, id);
    return GPUI_OK;
}

#define MAX_LAYOUT_DEPTH 256U

static void layout_node_recursive(
    gpui_layout_engine_t *e,
    uint32_t id,
    float ox,
    float oy,
    float avail_w,
    float avail_h,
    uint32_t depth) {
    if (depth >= MAX_LAYOUT_DEPTH) {
        return;
    }
    uint8_t fl = e->flags[id];
    bool same_constraints = (fl & LAYOUT_FLAG_HAS_CACHE) != 0U &&
                            feq(e->cached_avail_w[id], avail_w) &&
                            feq(e->cached_avail_h[id], avail_h) &&
                            feq(e->cached_ox[id], ox) &&
                            feq(e->cached_oy[id], oy);

    /* Fast path: subtree completely clean & incoming constraints identical -> O(1) prune! */
    if (same_constraints && (fl & (LAYOUT_FLAG_SELF_DIRTY | LAYOUT_FLAG_SUBTREE_DIRTY)) == 0U) {
        e->stats.last_cache_hits += 1U;
        e->stats.last_pruned_subtrees += 1U;
        return;
    }

    const gpui_layout_style_t *st = &e->styles[id];
    if (st->display == GPUI_DISPLAY_NONE) {
        e->out_x[id] = ox;
        e->out_y[id] = oy;
        e->out_w[id] = 0.0f;
        e->out_h[id] = 0.0f;
        e->flags[id] = LAYOUT_FLAG_HAS_CACHE;
        e->cached_avail_w[id] = avail_w;
        e->cached_avail_h[id] = avail_h;
        e->cached_ox[id] = ox;
        e->cached_oy[id] = oy;
        return;
    }

    /* Fast path 2: self is clean & constraints identical, descend only dirty children with valid cache */
    if (same_constraints && (fl & LAYOUT_FLAG_SELF_DIRTY) == 0U) {
        e->stats.last_cache_hits += 1U;
        for (uint32_t c = e->first_child[id]; c != GPUI_LAYOUT_INVALID; c = e->next_sibling[c]) {
            uint8_t cfl = e->flags[c];
            if ((cfl & (LAYOUT_FLAG_SELF_DIRTY | LAYOUT_FLAG_SUBTREE_DIRTY)) != 0U &&
                (cfl & LAYOUT_FLAG_HAS_CACHE) != 0U) {
                layout_node_recursive(e, c, e->cached_ox[c], e->cached_oy[c],
                                      e->cached_avail_w[c], e->cached_avail_h[c], depth + 1U);
            } else {
                e->stats.last_pruned_subtrees += 1U;
            }
        }
        e->flags[id] = LAYOUT_FLAG_HAS_CACHE;
        return;
    }

    e->stats.last_computed_nodes += 1U;

    float node_x = ox + st->margin.left;
    float node_y = oy + st->margin.top;
    float inner_avail_w = avail_w - (st->margin.left + st->margin.right);
    float inner_avail_h = avail_h - (st->margin.top + st->margin.bottom);
    if (!GPUI_ISFINITE(inner_avail_w) || inner_avail_w < 0.0f) { inner_avail_w = 0.0f; }
    if (!GPUI_ISFINITE(inner_avail_h) || inner_avail_h < 0.0f) { inner_avail_h = 0.0f; }

    float node_w = (GPUI_ISFINITE(st->width) && st->width > 0.0f) ? st->width : inner_avail_w;
    float node_h = (GPUI_ISFINITE(st->height) && st->height > 0.0f) ? st->height : inner_avail_h;
    node_w = clamp_dim(node_w, st->min_width, st->max_width);
    node_h = clamp_dim(node_h, st->min_height, st->max_height);

    e->out_x[id] = node_x;
    e->out_y[id] = node_y;
    e->out_w[id] = node_w;
    e->out_h[id] = node_h;

    uint32_t n_children = e->child_count[id];
    float content_x = node_x + st->padding.left;
    float content_y = node_y + st->padding.top;
    float content_w = node_w - (st->padding.left + st->padding.right);
    float content_h = node_h - (st->padding.top + st->padding.bottom);
    if (content_w < 0.0f) { content_w = 0.0f; }
    if (content_h < 0.0f) { content_h = 0.0f; }

    if (n_children > 0U && st->display == GPUI_DISPLAY_GRID) {
        uint32_t vis_grid = 0U;
        for (uint32_t c = e->first_child[id]; c != GPUI_LAYOUT_INVALID; c = e->next_sibling[c]) {
            if (e->styles[c].display != GPUI_DISPLAY_NONE) {
                vis_grid += 1U;
            }
        }
        uint32_t cols = st->grid_cols > 0U ? (uint32_t)st->grid_cols : 1U;
        uint32_t rows = vis_grid > 0U ? (vis_grid + cols - 1U) / cols : 1U;
        float total_gap_x = (cols > 1U) ? st->gap_x * (float)(cols - 1U) : 0.0f;
        float total_gap_y = (rows > 1U) ? st->gap_y * (float)(rows - 1U) : 0.0f;
        float cell_w = (content_w > total_gap_x) ? (content_w - total_gap_x) / (float)cols : 0.0f;
        float cell_h = (content_h > total_gap_y) ? (content_h - total_gap_y) / (float)rows : 0.0f;

        uint32_t idx = 0U;
        for (uint32_t c = e->first_child[id]; c != GPUI_LAYOUT_INVALID; c = e->next_sibling[c]) {
            if (e->styles[c].display == GPUI_DISPLAY_NONE) {
                layout_node_recursive(e, c, content_x, content_y, 0.0f, 0.0f, depth + 1U);
                continue;
            }
            uint32_t col = idx % cols;
            uint32_t row = idx / cols;
            float cx = content_x + (float)col * (cell_w + st->gap_x);
            float cy = content_y + (float)row * (cell_h + st->gap_y);
            layout_node_recursive(e, c, cx, cy, cell_w, cell_h, depth + 1U);
            idx += 1U;
        }
    } else if (n_children > 0U) {
        bool is_row = (st->flex_dir == GPUI_FLEX_ROW);
        float main_avail = is_row ? content_w : content_h;
        float cross_avail = is_row ? content_h : content_w;
        float gap = is_row ? st->gap_x : st->gap_y;

        float fixed_sum = 0.0f;
        float total_grow = 0.0f;
        uint32_t auto_count = 0U;
        uint32_t vis_count = 0U;

        /* Pass 1: single measurement sweep (replaces redundant Pass 2!) */
        for (uint32_t c = e->first_child[id]; c != GPUI_LAYOUT_INVALID; c = e->next_sibling[c]) {
            const gpui_layout_style_t *cs = &e->styles[c];
            if (cs->display == GPUI_DISPLAY_NONE) {
                continue;
            }
            vis_count += 1U;
            float m_margin = is_row ? (cs->margin.left + cs->margin.right) : (cs->margin.top + cs->margin.bottom);
            float basis = is_row ? cs->width : cs->height;
            if (GPUI_ISFINITE(basis) && basis > 0.0f) {
                fixed_sum += basis + m_margin;
            } else if (GPUI_ISFINITE(cs->flex_grow) && cs->flex_grow > 0.0f) {
                fixed_sum += m_margin;
                total_grow += cs->flex_grow;
            } else {
                fixed_sum += m_margin;
                auto_count += 1U;
            }
        }

        float total_gap = (vis_count > 1U) ? gap * (float)(vis_count - 1U) : 0.0f;
        float free_main = main_avail - total_gap - fixed_sum;
        if (free_main < 0.0f) {
            free_main = 0.0f;
        }
        float inv_total_grow = (total_grow > 0.0f) ? (free_main / total_grow) : 0.0f;
        float auto_share = (total_grow <= 0.0f && auto_count > 0U) ? (free_main / (float)auto_count) : 0.0f;

        /* O(1) algebraic used_main (eliminates redundant child list traversal!) */
        float used_main = total_gap + fixed_sum + ((total_grow > 0.0f || auto_count > 0U) ? free_main : 0.0f);

        float cursor = 0.0f;
        float extra_gap = 0.0f;
        float leftover = main_avail - used_main;
        if (leftover > 0.0f) {
            if (st->justify_content == GPUI_JUSTIFY_CENTER) {
                cursor = leftover * 0.5f;
            } else if (st->justify_content == GPUI_JUSTIFY_END) {
                cursor = leftover;
            } else if (st->justify_content == GPUI_JUSTIFY_SPACE_BETWEEN && vis_count > 1U) {
                extra_gap = leftover / (float)(vis_count - 1U);
            }
        }

        /* Pass 2 (final): position & recurse into children */
        for (uint32_t c = e->first_child[id]; c != GPUI_LAYOUT_INVALID; c = e->next_sibling[c]) {
            const gpui_layout_style_t *cs = &e->styles[c];
            if (cs->display == GPUI_DISPLAY_NONE) {
                layout_node_recursive(e, c, content_x, content_y, 0.0f, 0.0f, depth + 1U);
                continue;
            }
            float m_margin = is_row ? (cs->margin.left + cs->margin.right) : (cs->margin.top + cs->margin.bottom);
            float basis = is_row ? cs->width : cs->height;
            float main_sz = (GPUI_ISFINITE(basis) && basis > 0.0f)
                                ? basis
                                : ((GPUI_ISFINITE(cs->flex_grow) && cs->flex_grow > 0.0f && total_grow > 0.0f)
                                       ? (cs->flex_grow * inv_total_grow)
                                       : auto_share);
            float cross_basis = is_row ? cs->height : cs->width;
            float cross_sz = (GPUI_ISFINITE(cross_basis) && cross_basis > 0.0f) ? cross_basis : cross_avail;
            float cross_off = 0.0f;
            if (cross_sz < cross_avail) {
                if (st->align_items == GPUI_ALIGN_CENTER) {
                    cross_off = (cross_avail - cross_sz) * 0.5f;
                } else if (st->align_items == GPUI_ALIGN_END) {
                    cross_off = cross_avail - cross_sz;
                }
            }

            if (is_row) {
                layout_node_recursive(e, c, content_x + cursor, content_y + cross_off, main_sz + m_margin, cross_sz, depth + 1U);
            } else {
                layout_node_recursive(e, c, content_x + cross_off, content_y + cursor, cross_sz, main_sz + m_margin, depth + 1U);
            }
            cursor += main_sz + m_margin + gap + extra_gap;
        }
    }

    e->cached_avail_w[id] = avail_w;
    e->cached_avail_h[id] = avail_h;
    e->cached_ox[id] = ox;
    e->cached_oy[id] = oy;
    e->flags[id] = LAYOUT_FLAG_HAS_CACHE;
}

gpui_status_t gpui_layout_compute(
    gpui_layout_engine_t *engine,
    gpui_layout_id_t root,
    float available_w,
    float available_h) {
    if (engine == nullptr || root >= engine->count ||
        !GPUI_ISFINITE(available_w) || !GPUI_ISFINITE(available_h) ||
        available_w < 0.0f || available_h < 0.0f) {
        return GPUI_ERR_INVALID_ARG;
    }
    engine->stats.last_computed_nodes = 0U;
    engine->stats.last_cache_hits = 0U;
    engine->stats.last_pruned_subtrees = 0U;
    layout_node_recursive(engine, root, 0.0f, 0.0f, available_w, available_h, 0U);
    return GPUI_OK;
}

gpui_rect_f_t gpui_layout_get_rect(const gpui_layout_engine_t *engine, gpui_layout_id_t id) {
    gpui_rect_f_t r = {0.0f, 0.0f, 0.0f, 0.0f};
    if (engine != nullptr && id < engine->count) {
        r.x = engine->out_x[id];
        r.y = engine->out_y[id];
        r.w = engine->out_w[id];
        r.h = engine->out_h[id];
    }
    return r;
}

uint32_t gpui_layout_node_count(const gpui_layout_engine_t *engine) {
    return engine != nullptr ? engine->count : 0U;
}

gpui_layout_stats_t gpui_layout_stats(const gpui_layout_engine_t *engine) {
    gpui_layout_stats_t s = {0};
    if (engine != nullptr) {
        s = engine->stats;
    }
    return s;
}

void gpui_layout_get_soa_rects(
    const gpui_layout_engine_t *engine,
    const float **out_x,
    const float **out_y,
    const float **out_w,
    const float **out_h,
    uint32_t *out_count) {
    if (engine == nullptr) {
        if (out_count != nullptr) { *out_count = 0U; }
        return;
    }
    if (out_x != nullptr) { *out_x = engine->out_x; }
    if (out_y != nullptr) { *out_y = engine->out_y; }
    if (out_w != nullptr) { *out_w = engine->out_w; }
    if (out_h != nullptr) { *out_h = engine->out_h; }
    if (out_count != nullptr) { *out_count = engine->count; }
}
