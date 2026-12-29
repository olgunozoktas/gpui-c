/* Compare lookup on a presented frame with the same nodes in emission order.
 * Frame preparation, query shuffling and per-ID verification are untimed. */
#include "gpui/gpui.h"

#include <stdio.h>
#include <stdlib.h>

enum { MAX_NODES = 512, QUERIES = 65536, MISSES = QUERIES / 8, SAMPLES = 8 };

typedef struct workload {
    gpui_a11y_tree_t tree;
    gpui_status_t status;
    uint64_t ids[QUERIES];
} workload_t;

typedef struct result {
    double linear_ns;
    double agent_ns;
    double standalone_ns;
    double build_ns;
} result_t;

static void emit_nodes(gpui_window_t *win, void *context) {
    workload_t *work = context;
    for (uint32_t i = 0; i < work->tree.count; ++i) {
        work->status = gpui_window_agent_emit(win, &work->tree.nodes[i]);
        if (work->status != GPUI_OK) return;
    }
}

static void shuffle(uint64_t *ids, uint32_t seed) {
    for (uint32_t i = QUERIES; i > 1U; --i) {
        seed ^= seed << 13;
        seed ^= seed >> 17;
        seed ^= seed << 5;
        const uint32_t j = seed % i;
        const uint64_t tmp = ids[j];
        ids[j] = ids[i - 1U];
        ids[i - 1U] = tmp;
    }
}

static int compare_ns(const void *a, const void *b) {
    const double x = *(const double *)a;
    const double y = *(const double *)b;
    return (x > y) - (x < y);
}

static double median(double samples[SAMPLES]) {
    qsort(samples, SAMPLES, sizeof(double), compare_ns);
    return (samples[SAMPLES / 2 - 1] + samples[SAMPLES / 2]) * 0.5;
}

static bool measure(const gpui_window_t *win, const workload_t *work, bool agent, double *ns) {
    uint32_t hits = 0;
    const uint64_t start = gpui_time_now_ns();
    if (agent) {
        for (uint32_t i = 0; i < QUERIES; ++i)
            hits += gpui_window_agent_find(win, work->ids[i]) != nullptr;
    } else {
        for (uint32_t i = 0; i < QUERIES; ++i)
            hits += gpui_a11y_find(&work->tree, work->ids[i]) != nullptr;
    }
    const uint64_t end = gpui_time_now_ns();
    if (end <= start || hits != QUERIES - MISSES) return false;
    *ns = (double)(end - start) / QUERIES;
    return true;
}

static bool run_case(gpui_window_t *win, workload_t *work, uint32_t count, result_t *result) {
    work->tree.count = count;
    for (uint32_t i = 0; i < count; ++i) {
        work->tree.nodes[i] = (gpui_a11y_node_t){
            .id = UINT64_C(0x100000001) + 2U * i,
            .role = GPUI_A11Y_BUTTON, .label = "Item", .value_num = (float)i,
            .bounds = {(float)(i % 32U), (float)(i / 32U), 1.0f, 1.0f},
        };
    }
    bool rendered = false;
    gpui_window_invalidate(win);
    if (gpui_window_step_frame(win, 0U, &rendered) != GPUI_OK ||
        !rendered || work->status != GPUI_OK) return false;

    /* Odd IDs hit, adjacent even IDs miss. Check every possible pair before timing. */
    for (uint32_t i = 0; i < count; ++i) {
        const gpui_a11y_node_t *expected = &work->tree.nodes[i];
        const uint64_t id = expected->id;
        const gpui_a11y_node_t *actual = gpui_window_agent_find(win, id);
        if (gpui_a11y_find(&work->tree, id) != expected ||
            actual == nullptr || actual->id != id || actual->role != expected->role ||
            actual->value_num != expected->value_num ||
            gpui_window_agent_find(win, id + 1U) != nullptr ||
            gpui_a11y_find(&work->tree, id + 1U) != nullptr) return false;
    }
    for (uint32_t i = 0; i < QUERIES; ++i)
        work->ids[i] = work->tree.nodes[i % count].id + (i < MISSES ? 1U : 0U);

    double linear[SAMPLES], agent[SAMPLES], build[SAMPLES], standalone[SAMPLES];
    gpui_id_index_t index;
    gpui_id_index_reset(&index);
    for (uint32_t j = 0; j < count; j++) {
        if (gpui_id_index_insert(&index, work->tree.nodes[j].id) != (int)j) return false;
    }
    for (uint32_t i = 0; i < SAMPLES; ++i) {
        shuffle(work->ids, 12345U + i);
        const bool agent_first = i % 2U != 0U;
        if (!measure(win, work, agent_first, agent_first ? &agent[i] : &linear[i]) ||
            !measure(win, work, !agent_first, agent_first ? &linear[i] : &agent[i])) return false;
    }
    for (uint32_t i = 0; i < SAMPLES; ++i) {
        shuffle(work->ids, 12345U + i);
        uint32_t hits = 0;
        uint64_t t = gpui_time_now_ns();
        for (uint32_t j = 0; j < QUERIES; j++)
            hits += gpui_id_index_find(&index, work->ids[j]) >= 0;
        standalone[i] = (double)(gpui_time_now_ns() - t) / QUERIES;
        if (hits != QUERIES - MISSES) return false;

        enum { REBUILDS = 1024 };
        t = gpui_time_now_ns();
        for (uint32_t k = 0; k < REBUILDS; k++) {
            gpui_id_index_reset(&index);
            for (uint32_t j = 0; j < count; j++) {
                if (gpui_id_index_insert(&index, work->tree.nodes[j].id) != (int)j) return false;
            }
            uint32_t check = k % count;
            if (gpui_id_index_find(&index, work->tree.nodes[check].id) != (int)check) return false;
        }
        build[i] = (double)(gpui_time_now_ns() - t) / REBUILDS;
    }
    *result = (result_t){.linear_ns = median(linear), .agent_ns = median(agent),
                        .standalone_ns = median(standalone), .build_ns = median(build)};
    return true;
}

int main(void) {
    static gpui_a11y_node_t nodes[MAX_NODES];
    static workload_t work = {.tree = {.nodes = nodes, .capacity = MAX_NODES}};
    gpui_app_config_t config = gpui_app_config_default();
    config.preferred_backend = GPUI_BACKEND_SOFTWARE_SIMD;
    gpui_app_t *app = gpui_app_create(&config);
    if (!app) return EXIT_FAILURE;
    const gpui_window_desc_t desc = {
        .title = "Agent lookup", .width = 64U, .height = 64U, .scale_factor = 1.0f,
        .target_hz = 60U, .platform = GPUI_PLATFORM_HEADLESS,
    };
    gpui_window_t *win = gpui_window_create(app, &desc);
    if (!win) {
        gpui_app_destroy(app);
        return EXIT_FAILURE;
    }
    gpui_window_set_render_cb(win, emit_nodes, &work);
    const uint32_t sizes[] = {8U, 64U, 256U, MAX_NODES};
    enum { CASES = sizeof(sizes) / sizeof(sizes[0]) };
    result_t results[CASES];
    int status = EXIT_SUCCESS;
    for (size_t i = 0; i < CASES; ++i) {
        if (!run_case(win, &work, sizes[i], &results[i])) {
            fprintf(stderr, "Agent benchmark failed at %u nodes\n", (unsigned)sizes[i]);
            status = EXIT_FAILURE;
            break;
        }
    }
    gpui_window_destroy(win);
    gpui_app_destroy(app);
    if (status != EXIT_SUCCESS) return status;

    printf("{\"index_bytes\":%zu,\"samples\":%d,\"queries_per_sample\":%d,\"misses_per_sample\":%d,\"results\":[",
           sizeof(gpui_id_index_t), SAMPLES, QUERIES, MISSES);
    for (size_t i = 0; i < CASES; ++i) {
        printf("%s{\"nodes\":%u,\"linear_median_ns\":%.3f,\"agent_median_ns\":%.3f,\"speedup\":%.3f,\"header_ns\":%.3f,\"rebuild_ns\":%.3f}",
               i ? "," : "", (unsigned)sizes[i], results[i].linear_ns, results[i].agent_ns,
               results[i].linear_ns / results[i].agent_ns, results[i].standalone_ns, results[i].build_ns);
    }
    puts("]}");
    return EXIT_SUCCESS;
}
