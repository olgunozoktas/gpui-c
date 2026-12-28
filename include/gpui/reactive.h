#ifndef GPUI_REACTIVE_H
#define GPUI_REACTIVE_H

#include "gpui/config.h"
#include "gpui/error.h"
#include "gpui/handle.h"
#include "gpui/memory.h"

GPUI_EXTERN_C_BEGIN

/* =========================================================================
 * Generational Entity Store (GPUI App EntityMap redesign in C23)
 * ========================================================================= */
typedef void (*gpui_entity_dtor_fn)(void *data, void *user_ctx);

typedef struct gpui_entity_store gpui_entity_store_t;

GPUI_API gpui_entity_store_t *gpui_entity_store_create(uint32_t max_entities, gpui_allocator_t backing);
GPUI_API void gpui_entity_store_destroy(gpui_entity_store_t *store);

GPUI_API gpui_status_t gpui_entity_create(
    gpui_entity_store_t *store,
    uint32_t type_id,
    size_t data_size,
    const void *initial_data,
    gpui_entity_dtor_fn dtor,
    void *dtor_ctx,
    gpui_handle_t *out_entity);

GPUI_API void *gpui_entity_get_mut(gpui_entity_store_t *store, gpui_handle_t entity, uint32_t expected_type_id);
GPUI_API const void *gpui_entity_get(const gpui_entity_store_t *store, gpui_handle_t entity, uint32_t expected_type_id);
GPUI_API bool gpui_entity_is_alive(const gpui_entity_store_t *store, gpui_handle_t entity);
GPUI_API gpui_status_t gpui_entity_destroy(gpui_entity_store_t *store, gpui_handle_t entity);
GPUI_API uint32_t gpui_entity_live_count(const gpui_entity_store_t *store);

/* =========================================================================
 * Fine-Grained Reactive Dependency Graph (matches ReactiveDependencyGraph.tla)
 * Enforces acyclic DAG edges, transitive dirty propagation, topological flush,
 * and zero recomputation of clean nodes.
 * ========================================================================= */
typedef uint32_t gpui_node_id_t;
#define GPUI_NODE_INVALID UINT32_MAX

typedef void (*gpui_reactive_compute_fn)(gpui_node_id_t node, void *user_ctx);

typedef struct gpui_reactive_graph gpui_reactive_graph_t;

typedef struct gpui_reactive_stats {
    uint64_t total_mutations;
    uint64_t total_recomputes;
    uint64_t last_flush_recomputed;
    uint64_t last_flush_skipped_clean;
} gpui_reactive_stats_t;

GPUI_API gpui_reactive_graph_t *gpui_reactive_create(uint32_t max_nodes, gpui_allocator_t backing);
GPUI_API void gpui_reactive_destroy(gpui_reactive_graph_t *g);

GPUI_API gpui_status_t gpui_reactive_add_node(
    gpui_reactive_graph_t *g,
    gpui_reactive_compute_fn compute_fn,
    void *user_ctx,
    gpui_node_id_t *out_node);

/* Adds directed dependency edge: upstream -> downstream (rejects cycles!) */
GPUI_API gpui_status_t gpui_reactive_add_edge(
    gpui_reactive_graph_t *g,
    gpui_node_id_t upstream,
    gpui_node_id_t downstream);

GPUI_API gpui_status_t gpui_reactive_mark_dirty(gpui_reactive_graph_t *g, gpui_node_id_t node);
GPUI_API bool gpui_reactive_is_dirty(const gpui_reactive_graph_t *g, gpui_node_id_t node);
GPUI_API uint64_t gpui_reactive_node_version(const gpui_reactive_graph_t *g, gpui_node_id_t node);

/* Recomputes ONLY dirty nodes in topological order; clean nodes are untouched */
GPUI_API gpui_status_t gpui_reactive_flush(gpui_reactive_graph_t *g);
GPUI_API uint64_t gpui_reactive_epoch(const gpui_reactive_graph_t *g);
GPUI_API gpui_reactive_stats_t gpui_reactive_stats(const gpui_reactive_graph_t *g);

GPUI_EXTERN_C_END

#endif /* GPUI_REACTIVE_H */
