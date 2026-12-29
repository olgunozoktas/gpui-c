#include "gpui/layout.h"

#include <math.h>
#include <string.h>

/*
 * Data-Oriented Structure-of-Arrays (SoA) Incremental Layout Engine
 * with Hot/Cold Style Splitting:
 * - Hot geometry arrays (x, y, w, h) are contiguous 64-byte aligned floats
 *   ready for SIMD batch culling and hit-testing.
 * - Hot layout metadata (layout_hot_t, 16 bytes/node) keeps width/height/flex_grow
 *   and fast flags inside L2/L3 cache (1.6 MB for 100K nodes vs 10 MB for full styles).
 * - Cold style array (styles[], margin/padding/min/max) is ONLY touched when
 *   HOT_FLAG_HAS_EXTRAS is set.
 * - Dirty flags propagate upward (NODE_DIRTY | SUBTREE_DIRTY).
 * - Constraint memoization skips clean subtrees in O(1).
 */
#define LAYOUT_FLAG_SELF_DIRTY    ((uint8_t)(1U << 0U))
#define LAYOUT_FLAG_SUBTREE_DIRTY ((uint8_t)(1U << 1U))
#define LAYOUT_FLAG_HAS_CACHE     ((uint8_t)(1U << 2U))

/* Start-justified flex children with fixed main sizes are independent of
   the parent's available main size. Valid only with a clean layout cache. */
#define LAYOUT_FLAG_FIXED_MAIN    ((uint8_t)(1U << 3U))

#define HOT_FLAG_DISPLAY_NONE     ((uint8_t)(1U << 0U))
#define HOT_FLAG_DISPLAY_GRID     ((uint8_t)(1U << 1U))
#define HOT_FLAG_FLEX_ROW         ((uint8_t)(1U << 2U))
#define HOT_FLAG_HAS_EXTRAS       ((uint8_t)(1U << 3U))
#define HOT_FLAG_CONTIG_LEAVES    ((uint8_t)(1U << 4U))

typedef struct layout_hot {
    float width;
    float height;
    float flex_grow;
    uint8_t hflags;
    uint8_t align_items;
    uint8_t justify_content;
    uint8_t grid_cols;
} layout_hot_t;

typedef struct layout_cache {
    float avail_w;
    float avail_h;
    float ox;
    float oy;
} layout_cache_t;

static_assert(sizeof(layout_hot_t) == 16U, "layout_hot_t must stay 16 bytes (4 nodes per cache line)");
static_assert(sizeof(layout_cache_t) == 16U, "layout_cache_t must stay 16 bytes (4 nodes per cache line)");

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

    /* Hot 16-byte split layout descriptor (4 nodes per 64B cache line) */
    layout_hot_t *hot;

    /* Hot incremental cache & dirty bits (packed 16B per node -> 4x fewer cache misses) */
    uint8_t *flags;
    layout_cache_t *cache;

    /* Cold full style array (only touched when HOT_FLAG_HAS_EXTRAS is set) */
    gpui_layout_style_t *styles;

    gpui_layout_stats_t stats;
    gpui_allocator_t backing;
};

static inline float clamp_dim(float v, float min_v, float max_v) {
    if (v < min_v) {
        v = min_v;
    }
    if (max_v > 0.0f && v > max_v) {
        v = max_v;
    }
    return v < 0.0f ? 0.0f : v;
}

static inline bool feq(float a, float b) {
    return (a == b) || (fabsf(a - b) <= 1e-4f);
}

static inline float sanitize_dim(float v) {
    return (GPUI_ISFINITE(v) && v > 0.0f) ? v : 0.0f;
}

static gpui_layout_style_t sanitize_style(gpui_layout_style_t s, layout_hot_t *out_hot) {
    s.width = sanitize_dim(s.width);
    s.height = sanitize_dim(s.height);
    s.min_width = sanitize_dim(s.min_width);
    s.min_height = sanitize_dim(s.min_height);
    s.max_width = sanitize_dim(s.max_width);
    s.max_height = sanitize_dim(s.max_height);
    s.flex_grow = sanitize_dim(s.flex_grow);
    s.gap_x = sanitize_dim(s.gap_x);
    s.gap_y = sanitize_dim(s.gap_y);
    if (!GPUI_ISFINITE(s.margin.left)) { s.margin.left = 0.0f; }
    if (!GPUI_ISFINITE(s.margin.right)) { s.margin.right = 0.0f; }
    if (!GPUI_ISFINITE(s.margin.top)) { s.margin.top = 0.0f; }
    if (!GPUI_ISFINITE(s.margin.bottom)) { s.margin.bottom = 0.0f; }
    if (!GPUI_ISFINITE(s.padding.left)) { s.padding.left = 0.0f; }
    if (!GPUI_ISFINITE(s.padding.right)) { s.padding.right = 0.0f; }
    if (!GPUI_ISFINITE(s.padding.top)) { s.padding.top = 0.0f; }
    if (!GPUI_ISFINITE(s.padding.bottom)) { s.padding.bottom = 0.0f; }

    uint8_t hf = 0U;
    if (s.display == GPUI_DISPLAY_NONE) { hf |= HOT_FLAG_DISPLAY_NONE; }
    if (s.display == GPUI_DISPLAY_GRID) { hf |= HOT_FLAG_DISPLAY_GRID; }
    if (s.flex_dir == GPUI_FLEX_ROW) { hf |= HOT_FLAG_FLEX_ROW; }
    if (s.min_width != 0.0f || s.min_height != 0.0f ||
        s.max_width != 0.0f || s.max_height != 0.0f ||
        s.margin.left != 0.0f || s.margin.right != 0.0f ||
        s.margin.top != 0.0f || s.margin.bottom != 0.0f ||
        s.padding.left != 0.0f || s.padding.right != 0.0f ||
        s.padding.top != 0.0f || s.padding.bottom != 0.0f ||
        s.gap_x != 0.0f || s.gap_y != 0.0f) {
        hf |= HOT_FLAG_HAS_EXTRAS;
    }

    out_hot->width = s.width;
    out_hot->height = s.height;
    out_hot->flex_grow = s.flex_grow;
    out_hot->hflags = hf;
    out_hot->align_items = (uint8_t)s.align_items;
    out_hot->justify_content = (uint8_t)s.justify_content;
    out_hot->grid_cols = (uint8_t)(s.grid_cols > 255U ? 255U : s.grid_cols);
    return s;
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
    size_t hot_bytes = 0U;
    size_t cache_bytes = 0U;
    size_t style_bytes = 0U;
    if (gpui_ckd_mul_size(&u32_bytes, n, sizeof(uint32_t)) ||
        gpui_ckd_mul_size(&f32_bytes, n, sizeof(float)) ||
        gpui_ckd_mul_size(&hot_bytes, n, sizeof(layout_hot_t)) ||
        gpui_ckd_mul_size(&cache_bytes, n, sizeof(layout_cache_t)) ||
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
    e->hot = (layout_hot_t *)backing.alloc(backing.ctx, hot_bytes, GPUI_CACHE_LINE_SIZE);

    e->flags = (uint8_t *)backing.alloc(backing.ctx, n, GPUI_CACHE_LINE_SIZE);
    e->cache = (layout_cache_t *)backing.alloc(backing.ctx, cache_bytes, GPUI_CACHE_LINE_SIZE);

    e->styles = (gpui_layout_style_t *)backing.alloc(backing.ctx, style_bytes, GPUI_CACHE_LINE_SIZE);

    if (e->parent == nullptr || e->first_child == nullptr || e->last_child == nullptr ||
        e->next_sibling == nullptr || e->child_count == nullptr || e->out_x == nullptr ||
        e->out_y == nullptr || e->out_w == nullptr || e->out_h == nullptr || e->hot == nullptr ||
        e->flags == nullptr || e->cache == nullptr || e->styles == nullptr) {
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
    if (e->hot != nullptr) { b.free(b.ctx, e->hot, n * sizeof(layout_hot_t)); }
    if (e->flags != nullptr) { b.free(b.ctx, e->flags, n); }
    if (e->cache != nullptr) { b.free(b.ctx, e->cache, n * sizeof(layout_cache_t)); }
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
            break;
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
    engine->cache[id] = (layout_cache_t){-1.0f, -1.0f, -1.0f, -1.0f};
    engine->styles[id] = sanitize_style((style != nullptr) ? *style : gpui_layout_style_default(), &engine->hot[id]);
    engine->hot[id].hflags |= HOT_FLAG_CONTIG_LEAVES;

    if (parent != GPUI_LAYOUT_INVALID) {
        uint32_t grandparent = engine->parent[parent];
        if (grandparent != GPUI_LAYOUT_INVALID) {
            engine->hot[grandparent].hflags &= (uint8_t)~HOT_FLAG_CONTIG_LEAVES;
        }
        if (engine->first_child[parent] == GPUI_LAYOUT_INVALID) {
            engine->first_child[parent] = id;
            engine->last_child[parent] = id;
        } else {
            if (id != engine->last_child[parent] + 1U) {
                engine->hot[parent].hflags &= (uint8_t)~HOT_FLAG_CONTIG_LEAVES;
            }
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
    uint8_t keep_topo = (uint8_t)(engine->hot[id].hflags & HOT_FLAG_CONTIG_LEAVES);
    engine->styles[id] = sanitize_style(*style, &engine->hot[id]);
    engine->hot[id].hflags |= keep_topo;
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

static inline bool layout_cache_eq(layout_cache_t c, float avail_w, float avail_h, float ox, float oy) {
    return feq(c.avail_w, avail_w) &&
           feq(c.avail_h, avail_h) &&
           feq(c.ox, ox) &&
           feq(c.oy, oy);
}

static inline void layout_leaf_inline(
    gpui_layout_engine_t *GPUI_RESTRICT e,
    uint32_t id,
    const layout_hot_t *GPUI_RESTRICT h,
    float ox,
    float oy,
    float avail_w,
    float avail_h) {
    uint8_t fl = e->flags[id];
    if ((fl & (LAYOUT_FLAG_SELF_DIRTY | LAYOUT_FLAG_SUBTREE_DIRTY)) == 0U &&
        (fl & LAYOUT_FLAG_HAS_CACHE) != 0U &&
        layout_cache_eq(e->cache[id], avail_w, avail_h, ox, oy)) {
        e->stats.last_cache_hits += 1U;
        e->stats.last_pruned_subtrees += 1U;
        return;
    }
    e->stats.last_computed_nodes += 1U;
    if (GPUI_LIKELY((h->hflags & HOT_FLAG_HAS_EXTRAS) == 0U)) {
        /* Hot-only path: NEVER touches cold 96B styles[] array! */
        float nw = (h->width > 0.0f) ? h->width : avail_w;
        float nh = (h->height > 0.0f) ? h->height : avail_h;
        e->out_x[id] = ox;
        e->out_y[id] = oy;
        e->out_w[id] = nw < 0.0f ? 0.0f : nw;
        e->out_h[id] = nh < 0.0f ? 0.0f : nh;
    } else {
        const gpui_layout_style_t *st = &e->styles[id];
        float node_x = ox + st->margin.left;
        float node_y = oy + st->margin.top;
        float inner_w = avail_w - (st->margin.left + st->margin.right);
        float inner_h = avail_h - (st->margin.top + st->margin.bottom);
        if (inner_w < 0.0f) { inner_w = 0.0f; }
        if (inner_h < 0.0f) { inner_h = 0.0f; }
        float node_w = clamp_dim((h->width > 0.0f) ? h->width : inner_w, st->min_width, st->max_width);
        float node_h = clamp_dim((h->height > 0.0f) ? h->height : inner_h, st->min_height, st->max_height);
        e->out_x[id] = node_x;
        e->out_y[id] = node_y;
        e->out_w[id] = node_w;
        e->out_h[id] = node_h;
    }
    e->cache[id] = (layout_cache_t){avail_w, avail_h, ox, oy};
    e->flags[id] = LAYOUT_FLAG_HAS_CACHE;
}

static void layout_node_recursive(
    gpui_layout_engine_t *GPUI_RESTRICT e,
    uint32_t id,
    float ox,
    float oy,
    float avail_w,
    float avail_h,
    uint32_t depth) {
    if (GPUI_UNLIKELY(depth >= MAX_LAYOUT_DEPTH)) {
        return;
    }
    uint8_t fl = e->flags[id];
    layout_cache_t self_cache = e->cache[id];
    bool same_constraints = (fl & LAYOUT_FLAG_HAS_CACHE) != 0U &&
                            layout_cache_eq(self_cache, avail_w, avail_h, ox, oy);

    if (same_constraints && (fl & (LAYOUT_FLAG_SELF_DIRTY | LAYOUT_FLAG_SUBTREE_DIRTY)) == 0U) {
        e->stats.last_cache_hits += 1U;
        e->stats.last_pruned_subtrees += 1U;
        return;
    }

    const layout_hot_t *h = &e->hot[id];
    if (GPUI_UNLIKELY((h->hflags & HOT_FLAG_DISPLAY_NONE) != 0U)) {
        e->out_x[id] = ox;
        e->out_y[id] = oy;
        e->out_w[id] = 0.0f;
        e->out_h[id] = 0.0f;
        e->flags[id] = LAYOUT_FLAG_HAS_CACHE;
        e->cache[id] = (layout_cache_t){avail_w, avail_h, ox, oy};
        return;
    }

    if (same_constraints && (fl & LAYOUT_FLAG_SELF_DIRTY) == 0U) {
        e->stats.last_cache_hits += 1U;
        for (uint32_t c = e->first_child[id]; c != GPUI_LAYOUT_INVALID; c = e->next_sibling[c]) {
            uint8_t cfl = e->flags[c];
            if ((cfl & (LAYOUT_FLAG_SELF_DIRTY | LAYOUT_FLAG_SUBTREE_DIRTY)) != 0U &&
                (cfl & LAYOUT_FLAG_HAS_CACHE) != 0U) {
                layout_cache_t cc = e->cache[c];
                layout_node_recursive(e, c, cc.ox, cc.oy, cc.avail_w, cc.avail_h, depth + 1U);
            } else {
                e->stats.last_pruned_subtrees += 1U;
            }
        }
        e->flags[id] = LAYOUT_FLAG_HAS_CACHE;
        return;
    }

    e->stats.last_computed_nodes += 1U;

    float node_x = ox;
    float node_y = oy;
    float node_w = (h->width > 0.0f) ? h->width : avail_w;
    float node_h = (h->height > 0.0f) ? h->height : avail_h;
    float pad_l = 0.0f, pad_r = 0.0f, pad_t = 0.0f, pad_b = 0.0f;
    float gap_x = 0.0f, gap_y = 0.0f;

    if ((h->hflags & HOT_FLAG_HAS_EXTRAS) != 0U) {
        const gpui_layout_style_t *st = &e->styles[id];
        node_x = ox + st->margin.left;
        node_y = oy + st->margin.top;
        float inner_avail_w = avail_w - (st->margin.left + st->margin.right);
        float inner_avail_h = avail_h - (st->margin.top + st->margin.bottom);
        if (inner_avail_w < 0.0f) { inner_avail_w = 0.0f; }
        if (inner_avail_h < 0.0f) { inner_avail_h = 0.0f; }
        node_w = clamp_dim((h->width > 0.0f) ? h->width : inner_avail_w, st->min_width, st->max_width);
        node_h = clamp_dim((h->height > 0.0f) ? h->height : inner_avail_h, st->min_height, st->max_height);
        pad_l = st->padding.left;
        pad_r = st->padding.right;
        pad_t = st->padding.top;
        pad_b = st->padding.bottom;
        gap_x = st->gap_x;
        gap_y = st->gap_y;
    } else {
        if (node_w < 0.0f) { node_w = 0.0f; }
        if (node_h < 0.0f) { node_h = 0.0f; }
    }

    e->out_x[id] = node_x;
    e->out_y[id] = node_y;
    e->out_w[id] = node_w;
    e->out_h[id] = node_h;

    uint32_t n_children = e->child_count[id];
    if (n_children == 0U) {
        e->cache[id] = (layout_cache_t){avail_w, avail_h, ox, oy};
        e->flags[id] = LAYOUT_FLAG_HAS_CACHE;
        return;
    }

    float content_x = node_x + pad_l;
    float content_y = node_y + pad_t;
    float content_w = node_w - (pad_l + pad_r);
    float content_h = node_h - (pad_t + pad_b);
    if (content_w < 0.0f) { content_w = 0.0f; }
    if (content_h < 0.0f) { content_h = 0.0f; }

    uint8_t cache_flags = LAYOUT_FLAG_HAS_CACHE;
    if (GPUI_UNLIKELY((h->hflags & HOT_FLAG_DISPLAY_GRID) != 0U)) {
        uint32_t vis_grid = 0U;
        for (uint32_t c = e->first_child[id]; c != GPUI_LAYOUT_INVALID; c = e->next_sibling[c]) {
            if ((e->hot[c].hflags & HOT_FLAG_DISPLAY_NONE) == 0U) {
                vis_grid += 1U;
            }
        }
        uint32_t cols = h->grid_cols > 0U ? (uint32_t)h->grid_cols : 1U;
        uint32_t rows = vis_grid > 0U ? (vis_grid + cols - 1U) / cols : 1U;
        float total_gap_x = (cols > 1U) ? gap_x * (float)(cols - 1U) : 0.0f;
        float total_gap_y = (rows > 1U) ? gap_y * (float)(rows - 1U) : 0.0f;
        float cell_w = (content_w > total_gap_x) ? (content_w - total_gap_x) / (float)cols : 0.0f;
        float cell_h = (content_h > total_gap_y) ? (content_h - total_gap_y) / (float)rows : 0.0f;

        uint32_t idx = 0U;
        for (uint32_t c = e->first_child[id]; c != GPUI_LAYOUT_INVALID; c = e->next_sibling[c]) {
            const layout_hot_t *ch = &e->hot[c];
            if (GPUI_UNLIKELY((ch->hflags & HOT_FLAG_DISPLAY_NONE) != 0U)) {
                layout_node_recursive(e, c, content_x, content_y, 0.0f, 0.0f, depth + 1U);
                continue;
            }
            uint32_t col = idx % cols;
            uint32_t row = idx / cols;
            float cx = content_x + (float)col * (cell_w + gap_x);
            float cy = content_y + (float)row * (cell_h + gap_y);
            if (e->child_count[c] == 0U) {
                layout_leaf_inline(e, c, ch, cx, cy, cell_w, cell_h);
            } else {
                layout_node_recursive(e, c, cx, cy, cell_w, cell_h, depth + 1U);
            }
            idx += 1U;
        }
    } else {
        bool is_row = (h->hflags & HOT_FLAG_FLEX_ROW) != 0U;
        /* A main-axis resize still updates this container's rectangle. Reuse
           all child constraints only when the origin and cross axis match
           exactly, avoiding drift across successive near-equal resizes. */
        if (fl == (LAYOUT_FLAG_HAS_CACHE | LAYOUT_FLAG_FIXED_MAIN) &&
            self_cache.ox == ox && self_cache.oy == oy &&
            (is_row ? self_cache.avail_h == avail_h : self_cache.avail_w == avail_w)) {
            e->stats.last_cache_hits += n_children;
            e->stats.last_pruned_subtrees += n_children;
            e->cache[id].avail_w = avail_w;
            e->cache[id].avail_h = avail_h;
            return;
        }

        float main_avail = is_row ? content_w : content_h;
        float cross_avail = is_row ? content_h : content_w;
        float gap = is_row ? gap_x : gap_y;

        float fixed_sum = 0.0f;
        float total_grow = 0.0f;
        uint32_t auto_count = 0U;
        uint32_t vis_count = 0U;
        const bool contig_leaves = (h->hflags & HOT_FLAG_CONTIG_LEAVES) != 0U;
        const uint32_t base = e->first_child[id];
        uint8_t child_or_flags = 0U;
        bool any_fixed_cross = false;

        /* Pass 1: scans ONLY 16-byte hot[] array; zero pointer chasing when contiguous leaves */
        if (GPUI_LIKELY(contig_leaves)) {
            const layout_hot_t *GPUI_RESTRICT ch_arr = e->hot + base;
            for (uint32_t i = 0U; i < n_children; ++i) {
                const layout_hot_t ch = ch_arr[i];
                child_or_flags |= ch.hflags;
                if (GPUI_UNLIKELY((ch.hflags & HOT_FLAG_DISPLAY_NONE) != 0U)) {
                    continue;
                }
                vis_count += 1U;
                float m_margin = 0.0f;
                if (GPUI_UNLIKELY((ch.hflags & HOT_FLAG_HAS_EXTRAS) != 0U)) {
                    const gpui_layout_style_t *cs = &e->styles[base + i];
                    m_margin = is_row ? (cs->margin.left + cs->margin.right) : (cs->margin.top + cs->margin.bottom);
                }
                float basis = is_row ? ch.width : ch.height;
                float cross_b = is_row ? ch.height : ch.width;
                if (cross_b > 0.0f) {
                    any_fixed_cross = true;
                }
                if (basis > 0.0f) {
                    fixed_sum += basis + m_margin;
                } else if (ch.flex_grow > 0.0f) {
                    fixed_sum += m_margin;
                    total_grow += ch.flex_grow;
                } else {
                    fixed_sum += m_margin;
                    auto_count += 1U;
                }
            }
        } else {
            for (uint32_t c = base; c != GPUI_LAYOUT_INVALID; c = e->next_sibling[c]) {
                const layout_hot_t *ch = &e->hot[c];
                if (GPUI_UNLIKELY((ch->hflags & HOT_FLAG_DISPLAY_NONE) != 0U)) {
                    continue;
                }
                vis_count += 1U;
                float m_margin = 0.0f;
                if (GPUI_UNLIKELY((ch->hflags & HOT_FLAG_HAS_EXTRAS) != 0U)) {
                    const gpui_layout_style_t *cs = &e->styles[c];
                    m_margin = is_row ? (cs->margin.left + cs->margin.right) : (cs->margin.top + cs->margin.bottom);
                }
                float basis = is_row ? ch->width : ch->height;
                if (basis > 0.0f) {
                    fixed_sum += basis + m_margin;
                } else if (ch->flex_grow > 0.0f) {
                    fixed_sum += m_margin;
                    total_grow += ch->flex_grow;
                } else {
                    fixed_sum += m_margin;
                    auto_count += 1U;
                }
            }
        }

        if (h->justify_content == GPUI_JUSTIFY_START && vis_count == n_children &&
            auto_count == 0U && total_grow == 0.0f) {
            cache_flags |= LAYOUT_FLAG_FIXED_MAIN;
        }

        float total_gap = (vis_count > 1U) ? gap * (float)(vis_count - 1U) : 0.0f;
        float free_main = main_avail - total_gap - fixed_sum;
        if (free_main < 0.0f) {
            free_main = 0.0f;
        }
        float inv_total_grow = (total_grow > 0.0f) ? (free_main / total_grow) : 0.0f;
        float auto_share = (total_grow <= 0.0f && auto_count > 0U) ? (free_main / (float)auto_count) : 0.0f;
        float used_main = total_gap + fixed_sum + ((total_grow > 0.0f || auto_count > 0U) ? free_main : 0.0f);

        float cursor = 0.0f;
        float extra_gap = 0.0f;
        float leftover = main_avail - used_main;
        if (leftover > 0.0f) {
            if (h->justify_content == GPUI_JUSTIFY_CENTER) {
                cursor = leftover * 0.5f;
            } else if (h->justify_content == GPUI_JUSTIFY_END) {
                cursor = leftover;
            } else if (h->justify_content == GPUI_JUSTIFY_SPACE_BETWEEN && vis_count > 1U) {
                extra_gap = leftover / (float)(vis_count - 1U);
            }
        }

        /* Pass 2 (final): specialized sequential streaming loop for contiguous plain leaves */
        if (GPUI_LIKELY(contig_leaves && (child_or_flags & (HOT_FLAG_DISPLAY_NONE | HOT_FLAG_HAS_EXTRAS)) == 0U)) {
            const layout_hot_t *GPUI_RESTRICT ch_arr = e->hot + base;
            float *GPUI_RESTRICT ox_arr = e->out_x + base;
            float *GPUI_RESTRICT oy_arr = e->out_y + base;
            float *GPUI_RESTRICT ow_arr = e->out_w + base;
            float *GPUI_RESTRICT oh_arr = e->out_h + base;
            layout_cache_t *GPUI_RESTRICT ca_arr = e->cache + base;
            uint8_t *GPUI_RESTRICT fl_arr = e->flags + base;
            const uint8_t align = h->align_items;
            const float step_gap = gap + extra_gap;
            uint64_t local_computed = 0U;
            uint64_t local_hits = 0U;

            /* Guaranteed-miss streaming fast-path: if parent cross-axis changed cleanly with no fixed-cross
               children and no self-dirty style change, every leaf's cached cross_avail is stale -> zero reads! */
            const bool parent_plain = (h->hflags & HOT_FLAG_HAS_EXTRAS) == 0U &&
                                      (fl & LAYOUT_FLAG_SELF_DIRTY) == 0U &&
                                      (fl & LAYOUT_FLAG_HAS_CACHE) != 0U;
            const bool cross_invalidated = parent_plain && !any_fixed_cross &&
                                           (is_row ? (h->height == 0.0f && !feq(self_cache.avail_h, avail_h))
                                                   : (h->width == 0.0f && !feq(self_cache.avail_w, avail_w)));

            if (is_row) {
                if (GPUI_LIKELY(cross_invalidated)) {
                    if (fixed_sum == 0.0f && auto_count == 0U && total_grow > 0.0f) {
                        for (uint32_t i = 0U; i < n_children; ++i) {
                            float main_sz = ch_arr[i].flex_grow * inv_total_grow;
                            float child_ox = content_x + cursor;
                            ox_arr[i] = child_ox;
                            oy_arr[i] = content_y;
                            ow_arr[i] = main_sz;
                            oh_arr[i] = cross_avail;
                            ca_arr[i] = (layout_cache_t){main_sz, cross_avail, child_ox, content_y};
                            cursor += main_sz + step_gap;
                        }
                    } else {
                        for (uint32_t i = 0U; i < n_children; ++i) {
                            const layout_hot_t ch = ch_arr[i];
                            float main_sz = (ch.width > 0.0f)
                                                ? ch.width
                                                : ((ch.flex_grow > 0.0f && total_grow > 0.0f)
                                                       ? (ch.flex_grow * inv_total_grow)
                                                       : auto_share);
                            float child_ox = content_x + cursor;
                            ox_arr[i] = child_ox;
                            oy_arr[i] = content_y;
                            ow_arr[i] = main_sz;
                            oh_arr[i] = cross_avail;
                            ca_arr[i] = (layout_cache_t){main_sz, cross_avail, child_ox, content_y};
                            cursor += main_sz + step_gap;
                        }
                    }
                    memset(fl_arr, LAYOUT_FLAG_HAS_CACHE, n_children);
                    local_computed = n_children;
                } else {
                    for (uint32_t i = 0U; i < n_children; ++i) {
                        const layout_hot_t ch = ch_arr[i];
                        float main_sz = (ch.width > 0.0f)
                                            ? ch.width
                                            : ((ch.flex_grow > 0.0f && total_grow > 0.0f)
                                                   ? (ch.flex_grow * inv_total_grow)
                                                   : auto_share);
                        float cross_sz = (ch.height > 0.0f) ? ch.height : cross_avail;
                        float cross_off = 0.0f;
                        if (cross_sz < cross_avail) {
                            if (align == GPUI_ALIGN_CENTER) {
                                cross_off = (cross_avail - cross_sz) * 0.5f;
                            } else if (align == GPUI_ALIGN_END) {
                                cross_off = cross_avail - cross_sz;
                            }
                        }
                        float child_ox = content_x + cursor;
                        float child_oy = content_y + cross_off;
                        uint8_t cfl = fl_arr[i];
                        if ((cfl & (LAYOUT_FLAG_SELF_DIRTY | LAYOUT_FLAG_SUBTREE_DIRTY)) == 0U &&
                            (cfl & LAYOUT_FLAG_HAS_CACHE) != 0U &&
                            layout_cache_eq(ca_arr[i], main_sz, cross_sz, child_ox, child_oy)) {
                            local_hits += 1U;
                        } else {
                            local_computed += 1U;
                            float nw = (ch.width > 0.0f) ? ch.width : main_sz;
                            float nh = (ch.height > 0.0f) ? ch.height : cross_sz;
                            ox_arr[i] = child_ox;
                            oy_arr[i] = child_oy;
                            ow_arr[i] = nw < 0.0f ? 0.0f : nw;
                            oh_arr[i] = nh < 0.0f ? 0.0f : nh;
                            ca_arr[i] = (layout_cache_t){main_sz, cross_sz, child_ox, child_oy};
                            fl_arr[i] = LAYOUT_FLAG_HAS_CACHE;
                        }
                        cursor += main_sz + step_gap;
                    }
                }
            } else {
                if (GPUI_LIKELY(cross_invalidated)) {
                    for (uint32_t i = 0U; i < n_children; ++i) {
                        const layout_hot_t ch = ch_arr[i];
                        float main_sz = (ch.height > 0.0f)
                                            ? ch.height
                                            : ((ch.flex_grow > 0.0f && total_grow > 0.0f)
                                                   ? (ch.flex_grow * inv_total_grow)
                                                   : auto_share);
                        float child_oy = content_y + cursor;
                        ox_arr[i] = content_x;
                        oy_arr[i] = child_oy;
                        ow_arr[i] = cross_avail;
                        oh_arr[i] = main_sz;
                        ca_arr[i] = (layout_cache_t){cross_avail, main_sz, content_x, child_oy};
                        cursor += main_sz + step_gap;
                    }
                    memset(fl_arr, LAYOUT_FLAG_HAS_CACHE, n_children);
                    local_computed = n_children;
                } else {
                    for (uint32_t i = 0U; i < n_children; ++i) {
                        const layout_hot_t ch = ch_arr[i];
                        float main_sz = (ch.height > 0.0f)
                                            ? ch.height
                                            : ((ch.flex_grow > 0.0f && total_grow > 0.0f)
                                                   ? (ch.flex_grow * inv_total_grow)
                                                   : auto_share);
                        float cross_sz = (ch.width > 0.0f) ? ch.width : cross_avail;
                        float cross_off = 0.0f;
                        if (cross_sz < cross_avail) {
                            if (align == GPUI_ALIGN_CENTER) {
                                cross_off = (cross_avail - cross_sz) * 0.5f;
                            } else if (align == GPUI_ALIGN_END) {
                                cross_off = cross_avail - cross_sz;
                            }
                        }
                        float child_ox = content_x + cross_off;
                        float child_oy = content_y + cursor;
                        uint8_t cfl = fl_arr[i];
                        if ((cfl & (LAYOUT_FLAG_SELF_DIRTY | LAYOUT_FLAG_SUBTREE_DIRTY)) == 0U &&
                            (cfl & LAYOUT_FLAG_HAS_CACHE) != 0U &&
                            layout_cache_eq(ca_arr[i], cross_sz, main_sz, child_ox, child_oy)) {
                            local_hits += 1U;
                        } else {
                            local_computed += 1U;
                            float nw = (ch.width > 0.0f) ? ch.width : cross_sz;
                            float nh = (ch.height > 0.0f) ? ch.height : main_sz;
                            ox_arr[i] = child_ox;
                            oy_arr[i] = child_oy;
                            ow_arr[i] = nw < 0.0f ? 0.0f : nw;
                            oh_arr[i] = nh < 0.0f ? 0.0f : nh;
                            ca_arr[i] = (layout_cache_t){cross_sz, main_sz, child_ox, child_oy};
                            fl_arr[i] = LAYOUT_FLAG_HAS_CACHE;
                        }
                        cursor += main_sz + step_gap;
                    }
                }
            }
            e->stats.last_computed_nodes += local_computed;
            e->stats.last_cache_hits += local_hits;
            e->stats.last_pruned_subtrees += local_hits;
        } else {
            for (uint32_t c = base; c != GPUI_LAYOUT_INVALID; c = e->next_sibling[c]) {
                const layout_hot_t *ch = &e->hot[c];
                if (GPUI_UNLIKELY((ch->hflags & HOT_FLAG_DISPLAY_NONE) != 0U)) {
                    layout_node_recursive(e, c, content_x, content_y, 0.0f, 0.0f, depth + 1U);
                    continue;
                }
                float m_margin = 0.0f;
                if (GPUI_UNLIKELY((ch->hflags & HOT_FLAG_HAS_EXTRAS) != 0U)) {
                    const gpui_layout_style_t *cs = &e->styles[c];
                    m_margin = is_row ? (cs->margin.left + cs->margin.right) : (cs->margin.top + cs->margin.bottom);
                }
                float basis = is_row ? ch->width : ch->height;
                float main_sz = (basis > 0.0f)
                                    ? basis
                                    : ((ch->flex_grow > 0.0f && total_grow > 0.0f)
                                           ? (ch->flex_grow * inv_total_grow)
                                           : auto_share);
                float cross_basis = is_row ? ch->height : ch->width;
                float cross_sz = (cross_basis > 0.0f) ? cross_basis : cross_avail;
                float cross_off = 0.0f;
                if (cross_sz < cross_avail) {
                    if (h->align_items == GPUI_ALIGN_CENTER) {
                        cross_off = (cross_avail - cross_sz) * 0.5f;
                    } else if (h->align_items == GPUI_ALIGN_END) {
                        cross_off = cross_avail - cross_sz;
                    }
                }

                float child_ox = is_row ? (content_x + cursor) : (content_x + cross_off);
                float child_oy = is_row ? (content_y + cross_off) : (content_y + cursor);
                float child_aw = is_row ? (main_sz + m_margin) : cross_sz;
                float child_ah = is_row ? cross_sz : (main_sz + m_margin);

                if (e->child_count[c] == 0U) {
                    layout_leaf_inline(e, c, ch, child_ox, child_oy, child_aw, child_ah);
                } else {
                    layout_node_recursive(e, c, child_ox, child_oy, child_aw, child_ah, depth + 1U);
                }
                cursor += main_sz + m_margin + gap + extra_gap;
            }
        }
    }

    e->cache[id] = (layout_cache_t){avail_w, avail_h, ox, oy};
    e->flags[id] = cache_flags;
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
    /* Computing a child as an independent root can replace the constraints
       recorded by its parent. Revalidate on the next enclosing layout, even
       if that layout has unchanged constraints. */
    uint32_t parent = engine->parent[root];
    if (parent != GPUI_LAYOUT_INVALID) {
        propagate_dirty_up(engine, parent);
        engine->flags[parent] |= LAYOUT_FLAG_SELF_DIRTY;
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
