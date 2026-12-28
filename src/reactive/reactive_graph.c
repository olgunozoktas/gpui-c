#include "gpui/reactive.h"

#include <string.h>

typedef struct edge_entry {
    uint32_t to;
    uint32_t next; /* linked list index (UINT32_MAX = end) */
} edge_entry_t;

struct gpui_reactive_graph {
    uint32_t max_nodes;
    uint32_t node_count;
    gpui_reactive_compute_fn *compute_fns;
    void **user_ctxs;
    uint32_t *head_edge;
    uint8_t *dirty;
    uint64_t *versions;
    uint32_t *bfs_queue;
    uint32_t *flush_queue;
    uint32_t *scratch_in_deg;

    edge_entry_t *edges;
    uint32_t edge_count;
    uint32_t edge_cap;

    bool in_flush;
    uint64_t epoch;
    gpui_reactive_stats_t stats;
    gpui_allocator_t backing;
};

gpui_reactive_graph_t *gpui_reactive_create(uint32_t max_nodes, gpui_allocator_t backing) {
    if (max_nodes == 0U || backing.alloc == nullptr || backing.realloc == nullptr || backing.free == nullptr) {
        return nullptr;
    }
    size_t n = (size_t)max_nodes;
    size_t ecap = (n <= (UINT32_MAX / 4U)) ? (n * 4U) : UINT32_MAX;
    if (ecap < 64U) { ecap = 64U; }

    size_t fn_bytes = 0U, ctx_bytes = 0U, u32_bytes = 0U, ver_bytes = 0U, edge_bytes = 0U;
    if (gpui_ckd_mul_size(&fn_bytes, n, sizeof(gpui_reactive_compute_fn)) ||
        gpui_ckd_mul_size(&ctx_bytes, n, sizeof(void *)) ||
        gpui_ckd_mul_size(&u32_bytes, n, sizeof(uint32_t)) ||
        gpui_ckd_mul_size(&ver_bytes, n, sizeof(uint64_t)) ||
        gpui_ckd_mul_size(&edge_bytes, ecap, sizeof(edge_entry_t))) {
        return nullptr;
    }

    gpui_reactive_graph_t *g = (gpui_reactive_graph_t *)backing.alloc(
        backing.ctx, sizeof(gpui_reactive_graph_t), alignof(gpui_reactive_graph_t));
    if (g == nullptr) {
        return nullptr;
    }
    memset(g, 0, sizeof(*g));
    g->backing = backing;
    g->max_nodes = max_nodes;
    g->edge_cap = (uint32_t)ecap;

    g->compute_fns = (gpui_reactive_compute_fn *)backing.alloc(backing.ctx, fn_bytes, alignof(gpui_reactive_compute_fn));
    g->user_ctxs = (void **)backing.alloc(backing.ctx, ctx_bytes, alignof(void *));
    g->head_edge = (uint32_t *)backing.alloc(backing.ctx, u32_bytes, alignof(uint32_t));
    g->dirty = (uint8_t *)backing.alloc(backing.ctx, n, GPUI_CACHE_LINE_SIZE);
    g->versions = (uint64_t *)backing.alloc(backing.ctx, ver_bytes, alignof(uint64_t));
    g->bfs_queue = (uint32_t *)backing.alloc(backing.ctx, u32_bytes, alignof(uint32_t));
    g->flush_queue = (uint32_t *)backing.alloc(backing.ctx, u32_bytes, alignof(uint32_t));
    g->scratch_in_deg = (uint32_t *)backing.alloc(backing.ctx, u32_bytes, alignof(uint32_t));
    g->edges = (edge_entry_t *)backing.alloc(backing.ctx, edge_bytes, alignof(edge_entry_t));

    if (g->compute_fns == nullptr || g->user_ctxs == nullptr || g->head_edge == nullptr ||
        g->dirty == nullptr || g->versions == nullptr || g->bfs_queue == nullptr ||
        g->flush_queue == nullptr || g->scratch_in_deg == nullptr || g->edges == nullptr) {
        gpui_reactive_destroy(g);
        return nullptr;
    }

    memset(g->dirty, 0, n);
    memset(g->versions, 0, ver_bytes);
    for (uint32_t i = 0U; i < max_nodes; ++i) {
        g->head_edge[i] = UINT32_MAX;
    }
    return g;
}

void gpui_reactive_destroy(gpui_reactive_graph_t *g) {
    if (g == nullptr) {
        return;
    }
    gpui_allocator_t b = g->backing;
    size_t n = (size_t)g->max_nodes;
    if (g->compute_fns != nullptr) { b.free(b.ctx, g->compute_fns, n * sizeof(gpui_reactive_compute_fn)); }
    if (g->user_ctxs != nullptr) { b.free(b.ctx, g->user_ctxs, n * sizeof(void *)); }
    if (g->head_edge != nullptr) { b.free(b.ctx, g->head_edge, n * sizeof(uint32_t)); }
    if (g->dirty != nullptr) { b.free(b.ctx, g->dirty, n); }
    if (g->versions != nullptr) { b.free(b.ctx, g->versions, n * sizeof(uint64_t)); }
    if (g->bfs_queue != nullptr) { b.free(b.ctx, g->bfs_queue, n * sizeof(uint32_t)); }
    if (g->flush_queue != nullptr) { b.free(b.ctx, g->flush_queue, n * sizeof(uint32_t)); }
    if (g->scratch_in_deg != nullptr) { b.free(b.ctx, g->scratch_in_deg, n * sizeof(uint32_t)); }
    if (g->edges != nullptr) { b.free(b.ctx, g->edges, (size_t)g->edge_cap * sizeof(edge_entry_t)); }
    b.free(b.ctx, g, sizeof(gpui_reactive_graph_t));
}

gpui_status_t gpui_reactive_add_node(
    gpui_reactive_graph_t *g,
    gpui_reactive_compute_fn compute_fn,
    void *user_ctx,
    gpui_node_id_t *out_node) {
    if (g == nullptr || out_node == nullptr) {
        return GPUI_ERR_INVALID_ARG;
    }
    if (g->in_flush) {
        return GPUI_ERR_INVALID_STATE;
    }
    if (g->node_count >= g->max_nodes) {
        return GPUI_ERR_CAPACITY_EXCEEDED;
    }
    uint32_t id = g->node_count++;
    g->compute_fns[id] = compute_fn;
    g->user_ctxs[id] = user_ctx;
    g->dirty[id] = 0U;
    g->versions[id] = 0U;
    g->head_edge[id] = UINT32_MAX;
    *out_node = id;
    return GPUI_OK;
}

static bool reactive_can_reach(gpui_reactive_graph_t *g, uint32_t src, uint32_t target) {
    if (src == target) {
        return true;
    }
    memset(g->scratch_in_deg, 0, (size_t)g->node_count * sizeof(uint32_t));
    uint32_t q_head = 0U;
    uint32_t q_tail = 0U;
    g->bfs_queue[q_tail++] = src;
    g->scratch_in_deg[src] = 1U;
    while (q_head < q_tail) {
        uint32_t u = g->bfs_queue[q_head++];
        for (uint32_t e = g->head_edge[u]; e != UINT32_MAX; e = g->edges[e].next) {
            uint32_t v = g->edges[e].to;
            if (v == target) {
                return true;
            }
            if (g->scratch_in_deg[v] == 0U) {
                g->scratch_in_deg[v] = 1U;
                g->bfs_queue[q_tail++] = v;
            }
        }
    }
    return false;
}

static void propagate_dirty_bfs(gpui_reactive_graph_t *g, gpui_node_id_t node) {
    if (g->dirty[node] != 0U) {
        return;
    }
    uint32_t q_head = 0U;
    uint32_t q_tail = 0U;
    g->dirty[node] = 1U;
    g->bfs_queue[q_tail++] = node;
    while (q_head < q_tail) {
        uint32_t u = g->bfs_queue[q_head++];
        for (uint32_t e = g->head_edge[u]; e != UINT32_MAX; e = g->edges[e].next) {
            uint32_t v = g->edges[e].to;
            if (g->dirty[v] == 0U) {
                g->dirty[v] = 1U;
                g->bfs_queue[q_tail++] = v;
            }
        }
    }
}

gpui_status_t gpui_reactive_add_edge(
    gpui_reactive_graph_t *g,
    gpui_node_id_t upstream,
    gpui_node_id_t downstream) {
    if (g == nullptr || upstream >= g->node_count || downstream >= g->node_count) {
        return GPUI_ERR_INVALID_ARG;
    }
    if (g->in_flush) {
        return GPUI_ERR_INVALID_STATE;
    }
    for (uint32_t e = g->head_edge[upstream]; e != UINT32_MAX; e = g->edges[e].next) {
        if (g->edges[e].to == downstream) {
            return GPUI_OK;
        }
    }
    if (reactive_can_reach(g, downstream, upstream)) {
        return GPUI_ERR_CYCLE_DETECTED;
    }
    if (g->edge_count >= g->edge_cap) {
        if (g->edge_cap > (UINT32_MAX / 2U)) {
            return GPUI_ERR_OVERFLOW;
        }
        uint32_t new_cap = g->edge_cap * 2U;
        size_t new_bytes = 0U;
        if (gpui_ckd_mul_size(&new_bytes, (size_t)new_cap, sizeof(edge_entry_t))) {
            return GPUI_ERR_OVERFLOW;
        }
        edge_entry_t *ne = (edge_entry_t *)g->backing.realloc(
            g->backing.ctx,
            g->edges,
            (size_t)g->edge_cap * sizeof(edge_entry_t),
            new_bytes,
            alignof(edge_entry_t));
        if (ne == nullptr) {
            return GPUI_ERR_OUT_OF_MEMORY;
        }
        g->edges = ne;
        g->edge_cap = new_cap;
    }
    uint32_t ei = g->edge_count++;
    g->edges[ei].to = downstream;
    g->edges[ei].next = g->head_edge[upstream];
    g->head_edge[upstream] = ei;

    if (g->dirty[upstream] != 0U) {
        propagate_dirty_bfs(g, downstream);
    }
    return GPUI_OK;
}

gpui_status_t gpui_reactive_mark_dirty(gpui_reactive_graph_t *g, gpui_node_id_t node) {
    if (g == nullptr || node >= g->node_count) {
        return GPUI_ERR_INVALID_ARG;
    }
    g->stats.total_mutations += 1U;
    g->versions[node] += 1U;
    propagate_dirty_bfs(g, node);
    return GPUI_OK;
}

bool gpui_reactive_is_dirty(const gpui_reactive_graph_t *g, gpui_node_id_t node) {
    return g != nullptr && node < g->node_count && g->dirty[node] != 0U;
}

uint64_t gpui_reactive_node_version(const gpui_reactive_graph_t *g, gpui_node_id_t node) {
    return (g != nullptr && node < g->node_count) ? g->versions[node] : 0U;
}

gpui_status_t gpui_reactive_flush(gpui_reactive_graph_t *g) {
    if (g == nullptr) {
        return GPUI_ERR_INVALID_ARG;
    }
    if (g->in_flush) {
        return GPUI_ERR_INVALID_STATE;
    }
    g->in_flush = true;

    memset(g->scratch_in_deg, 0, (size_t)g->node_count * sizeof(uint32_t));
    uint64_t dirty_total = 0U;
    for (uint32_t u = 0U; u < g->node_count; ++u) {
        if (g->dirty[u] == 0U) {
            continue;
        }
        dirty_total += 1U;
        for (uint32_t e = g->head_edge[u]; e != UINT32_MAX; e = g->edges[e].next) {
            uint32_t v = g->edges[e].to;
            if (g->dirty[v] != 0U) {
                g->scratch_in_deg[v] += 1U;
            }
        }
    }

    if (dirty_total == 0U) {
        g->stats.last_flush_recomputed = 0U;
        g->stats.last_flush_skipped_clean = g->node_count;
        g->in_flush = false;
        return GPUI_OK;
    }

    uint32_t q_head = 0U;
    uint32_t q_tail = 0U;
    for (uint32_t u = 0U; u < g->node_count; ++u) {
        if (g->dirty[u] != 0U && g->scratch_in_deg[u] == 0U) {
            g->flush_queue[q_tail++] = u;
        }
    }

    uint64_t recomputed = 0U;
    while (q_head < q_tail) {
        uint32_t u = g->flush_queue[q_head++];
        g->dirty[u] = 0U;
        if (g->compute_fns[u] != nullptr) {
            g->compute_fns[u](u, g->user_ctxs[u]);
        }
        recomputed += 1U;
        for (uint32_t e = g->head_edge[u]; e != UINT32_MAX; e = g->edges[e].next) {
            uint32_t v = g->edges[e].to;
            if (g->dirty[v] != 0U && g->scratch_in_deg[v] > 0U) {
                g->scratch_in_deg[v] -= 1U;
                if (g->scratch_in_deg[v] == 0U) {
                    g->flush_queue[q_tail++] = v;
                }
            }
        }
    }

    g->epoch += 1U;
    g->stats.total_recomputes += recomputed;
    g->stats.last_flush_recomputed = recomputed;
    g->stats.last_flush_skipped_clean = (recomputed <= g->node_count) ? ((uint64_t)g->node_count - recomputed) : 0U;
    g->in_flush = false;
    return GPUI_OK;
}

uint64_t gpui_reactive_epoch(const gpui_reactive_graph_t *g) {
    return g != nullptr ? g->epoch : 0U;
}

gpui_reactive_stats_t gpui_reactive_stats(const gpui_reactive_graph_t *g) {
    gpui_reactive_stats_t s = {0};
    if (g != nullptr) {
        s = g->stats;
    }
    return s;
}
