#include "gpui/reactive.h"
#include "test_framework.h"

typedef struct compute_log {
    uint32_t order[16];
    uint32_t count;
    uint32_t counts_per_node[16];
} compute_log_t;

static void record_compute(gpui_node_id_t node, void *ctx) {
    compute_log_t *log = (compute_log_t *)ctx;
    if (log->count < 16U) {
        log->order[log->count++] = node;
    }
    if (node < 16U) {
        log->counts_per_node[node] += 1U;
    }
}

static void test_reactive_dag_tla_conformance(void) {
    gpui_debug_allocator_t *dbg = gpui_debug_allocator_create(0U);
    gpui_reactive_graph_t *g = gpui_reactive_create(16U, gpui_debug_allocator_as_base(dbg));
    TEST_ASSERT(g != nullptr);

    compute_log_t log = {0};
    gpui_node_id_t n0 = 0U, n1 = 0U, n2 = 0U, n3 = 0U, n_isolated = 0U;
    TEST_ASSERT(gpui_reactive_add_node(g, record_compute, &log, &n0) == GPUI_OK);
    TEST_ASSERT(gpui_reactive_add_node(g, record_compute, &log, &n1) == GPUI_OK);
    TEST_ASSERT(gpui_reactive_add_node(g, record_compute, &log, &n2) == GPUI_OK);
    TEST_ASSERT(gpui_reactive_add_node(g, record_compute, &log, &n3) == GPUI_OK);
    TEST_ASSERT(gpui_reactive_add_node(g, record_compute, &log, &n_isolated) == GPUI_OK);

    /* Diamond DAG: n0 -> n1 -> n3, n0 -> n2 -> n3; n_isolated unconnected */
    TEST_ASSERT(gpui_reactive_add_edge(g, n0, n1) == GPUI_OK);
    TEST_ASSERT(gpui_reactive_add_edge(g, n0, n2) == GPUI_OK);
    TEST_ASSERT(gpui_reactive_add_edge(g, n1, n3) == GPUI_OK);
    TEST_ASSERT(gpui_reactive_add_edge(g, n2, n3) == GPUI_OK);
    /* Cycle must be rejected */
    TEST_ASSERT(gpui_reactive_add_edge(g, n3, n0) == GPUI_ERR_CYCLE_DETECTED);

    TEST_ASSERT(gpui_reactive_mark_dirty(g, n0) == GPUI_OK);
    TEST_ASSERT(gpui_reactive_is_dirty(g, n0));
    TEST_ASSERT(gpui_reactive_is_dirty(g, n1));
    TEST_ASSERT(gpui_reactive_is_dirty(g, n2));
    TEST_ASSERT(gpui_reactive_is_dirty(g, n3));
    TEST_ASSERT(!gpui_reactive_is_dirty(g, n_isolated));

    TEST_ASSERT(gpui_reactive_flush(g) == GPUI_OK);
    /* n0 computed first, n3 computed LAST, n_isolated NEVER computed! */
    TEST_ASSERT_EQ_U64(log.count, 4U);
    TEST_ASSERT_EQ_U64(log.order[0], n0);
    TEST_ASSERT_EQ_U64(log.order[3], n3);
    TEST_ASSERT_EQ_U64(log.counts_per_node[n_isolated], 0U);
    TEST_ASSERT_EQ_U64(gpui_reactive_stats(g).last_flush_skipped_clean, 1U);

    /* Second flush with no mutations recomputes 0 nodes */
    TEST_ASSERT(gpui_reactive_flush(g) == GPUI_OK);
    TEST_ASSERT_EQ_U64(gpui_reactive_stats(g).last_flush_recomputed, 0U);

    gpui_reactive_destroy(g);
    TEST_ASSERT_EQ_U64(gpui_debug_allocator_stats(dbg).live_allocs, 0U);
    gpui_debug_allocator_destroy(dbg);
}

static void test_entity_store_lifecycle(void) {
    gpui_debug_allocator_t *dbg = gpui_debug_allocator_create(0U);
    gpui_entity_store_t *s = gpui_entity_store_create(32U, gpui_debug_allocator_as_base(dbg));
    TEST_ASSERT(s != nullptr);

    int init_val = 777;
    gpui_handle_t e = GPUI_HANDLE_INVALID;
    TEST_ASSERT(gpui_entity_create(s, 10U, sizeof(int), &init_val, nullptr, nullptr, &e) == GPUI_OK);
    TEST_ASSERT(gpui_entity_is_alive(s, e));
    TEST_ASSERT(gpui_entity_get(s, e, 99U) == nullptr); /* Type safety */
    TEST_ASSERT_EQ_U64(*(const int *)gpui_entity_get(s, e, 10U), 777U);

    TEST_ASSERT(gpui_entity_destroy(s, e) == GPUI_OK);
    TEST_ASSERT(!gpui_entity_is_alive(s, e));
    TEST_ASSERT(gpui_entity_get(s, e, 10U) == nullptr);

    gpui_entity_store_destroy(s);
    TEST_ASSERT_EQ_U64(gpui_debug_allocator_stats(dbg).live_allocs, 0U);
    gpui_debug_allocator_destroy(dbg);
}

int main(void) {
    printf("=== test_reactive ===\n");
    RUN_TEST(test_reactive_dag_tla_conformance);
    RUN_TEST(test_entity_store_lifecycle);
    TEST_SUMMARY();
}
