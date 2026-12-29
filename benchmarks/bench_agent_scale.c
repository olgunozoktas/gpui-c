/* One million semantic nodes, no per-node drawing. Time each complete
 * headless frame separately. Verify snapshots outside the timed regions. */
#include "gpui/gpui.h"

#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef __linux__
#include <sys/resource.h>
#endif

enum { NODES = 1000000, STRIDE = 1000, REMOVED = 10000 };
typedef enum phase { INITIAL, UNCHANGED, UPDATED, SHRUNK, PHASES } phase_t;
static const char *const names[] = {"initial", "unchanged", "updated", "shrunk"};

typedef struct workload {
    phase_t phase;
    bool sparse, truncate, range;
    uint32_t first;
    uint64_t paint_start, paint_end;
    uint64_t revision;
    float value;
    gpui_a11y_node_t updates[NODES / STRIDE];
    gpui_status_t error;
} workload_t;

static uint64_t node_id(uint32_t index) {
    return UINT64_C(0x100000001) + 2U * index;
}

static uint32_t count_for(phase_t phase) {
    return phase == SHRUNK ? NODES - REMOVED : NODES;
}

static uint32_t source_index(uint32_t i, uint32_t first) {
    return i >= first ? i + REMOVED : i;
}

static void emit_work(gpui_window_t *win, void *ctx) {
    workload_t *work = ctx;
    const uint32_t count = count_for(work->phase);
    gpui_a11y_node_t node = {.role=GPUI_A11Y_LABEL, .label="Cell", .bounds={0,0,1,1}};
    if (work->range && work->phase == SHRUNK) {
        work->error = gpui_window_agent_remove_range(win, work->revision, work->first, REMOVED);
        return;
    }
    if (work->truncate && work->phase == SHRUNK) {
        work->error = gpui_window_agent_truncate(win, work->revision, count);
        return;
    }
    const bool patch = work->sparse && work->phase != INITIAL && work->phase != SHRUNK;
    if (patch && work->phase == UNCHANGED) {
        work->error = gpui_window_agent_patch(win, work->revision, nullptr, 0);
        return;
    }
    for (uint32_t j = 0; j < count; j += patch ? STRIDE : 1U) {
        uint32_t i = source_index(j, work->phase == SHRUNK ? work->first : NODES);
        node.id = node_id(i);
        node.bounds.x = (float)(i % 1000U);
        node.bounds.y = (float)(i / 1000U);
        node.value_num = i % STRIDE == 0 ? work->value : 0.0f;
        if (patch) {
            work->updates[i / STRIDE] = node;
            continue;
        }
        work->error = gpui_window_agent_emit(win, &node);
        if (work->error != GPUI_OK) return;
    }
    if (patch) work->error = gpui_window_agent_patch(win, work->revision, work->updates, NODES / STRIDE);
}

static void paint(gpui_window_t *win, void *ctx) {
    workload_t *work = ctx;
    if (work->phase == SHRUNK) work->paint_start = gpui_time_now_ns();
    emit_work(win, ctx);
    if (work->phase == SHRUNK) work->paint_end = gpui_time_now_ns();
}

/* An unchanged commit retains the previous revision's delta. Only apply
 * changed_indices and removed_ids when a new revision was published. */
static bool verify(const gpui_window_t *win, const gpui_agent_snapshot_t *s,
                   phase_t phase, uint64_t prior, float value, uint32_t first) {
    if (s->count != count_for(phase) || !s->nodes) return false;
    if (phase == UNCHANGED) {
        if (s->revision != prior) return false;
    } else {
        if (s->previous_revision != prior || s->revision != prior + 1U) return false;
        uint32_t changed = phase == INITIAL ? NODES : phase == UPDATED ? NODES / STRIDE : 0;
        if (phase == SHRUNK) changed = s->count - first;
        uint32_t removed = phase == SHRUNK ? REMOVED : 0;
        if (s->changed_count != changed || s->removed_count != removed) return false;
        for (uint32_t i = 0; i < changed; ++i) {
            if (s->changed_indices[i] != (phase == INITIAL ? i : phase == SHRUNK ? first + i : i * STRIDE)) return false;
        }
        for (uint32_t i = 0; i < removed; ++i) {
            uint64_t id = node_id(first + i);
            if (s->removed_ids[i] != id || gpui_window_agent_find(win, id)) return false;
        }
    }
    for (uint32_t i = 0; i < s->count; ++i) {
        const gpui_a11y_node_t *n = &s->nodes[i];
        uint32_t src = source_index(i, phase == SHRUNK ? first : NODES);
        float expected = src % STRIDE == 0 ? value : 0.0f;
        if (n->id != node_id(src) || n->bounds.x != (float)(src % 1000U) ||
            n->bounds.y != (float)(src / 1000U) || n->value_num != expected || n->role != GPUI_A11Y_LABEL ||
            n->bounds.w != 1.0f || n->bounds.h != 1.0f || n->parent_id || n->checked ||
            n->expanded || n->focused || n->disabled || strcmp(n->label, "Cell") ||
            gpui_window_agent_find(win, n->id) != n) return false;
    }
    return true;
}

static bool run(gpui_window_t *win, bool sparse, bool repeat, bool truncate, bool range, uint32_t first) {
    const uint64_t start = gpui_time_now_ns();
    gpui_status_t status = gpui_window_agent_reserve(win, NODES);
    const uint64_t reserve_ns = gpui_time_now_ns() - start;
    if (status != GPUI_OK) {
        fprintf(stderr, "Reserve failed: %s\n", gpui_status_str(status));
        return false;
    }
    workload_t work = {.sparse=sparse, .truncate=truncate, .range=range, .first=first};
    gpui_window_set_render_cb(win, paint, &work);
    uint64_t prior = 0, elapsed[PHASES], lookup_ns = 0;
    enum { SAMPLES = 6 };
    uint64_t samples[SAMPLES][2] = {0};
    long peak = 0;
#ifdef __linux__
    struct rusage pre = {0}, post = {0};
#endif
    for (phase_t phase = INITIAL; phase < PHASES; ++phase) {
        work.phase = phase;
        work.value = phase >= UPDATED ? 1.0f : 0.0f;
        work.revision = prior;
        bool rendered = false;
        gpui_window_invalidate(win);
#ifdef __linux__
        if (phase == SHRUNK && getrusage(RUSAGE_SELF, &pre)) return false;
#endif
        uint64_t before = gpui_time_now_ns();
        status = gpui_window_step_frame(win, 0, &rendered);
        elapsed[phase] = gpui_time_now_ns() - before;
#ifdef __linux__
        if (phase == SHRUNK && getrusage(RUSAGE_SELF, &post)) return false;
#endif
        gpui_agent_snapshot_t snap;
        if (status != GPUI_OK || !rendered || work.error != GPUI_OK ||
            gpui_window_agent_snapshot(win, &snap) != GPUI_OK || !verify(win, &snap, phase, prior, work.value, first)) {
            fprintf(stderr, "%s verification failed (frame %d, emit %d)\n", names[phase], status, work.error);
            return false;
        }
        prior = snap.revision;
        if (phase == UPDATED) {
            if (repeat) {
                /* Six pairs after the first touch of both paths. The caller
                 * knows the changed row positions. Build records inside paint. */
                for (unsigned i = 0; i < SAMPLES; i++) {
                    for (unsigned j = 0; j < 2; j++) {
                        work.phase = j ? UPDATED : UNCHANGED;
                        if (j) work.value = 1.0f - work.value;
                        work.revision = prior;
                        gpui_window_invalidate(win);
                        before = gpui_time_now_ns();
                        status = gpui_window_step_frame(win, 0, &rendered);
                        samples[i][j] = gpui_time_now_ns() - before;
                        if (status != GPUI_OK || !rendered || work.error != GPUI_OK ||
                            gpui_window_agent_snapshot(win, &snap) != GPUI_OK ||
                            !verify(win, &snap, work.phase, prior, work.value, first)) return false;
                        prior = snap.revision;
                    }
                }
#ifdef __linux__
                struct rusage usage;
                if (getrusage(RUSAGE_SELF, &usage)) return false;
                peak = usage.ru_maxrss;
#endif
            }
            /* Coprime stride visits every index once, with one in eight IDs absent. */
            uint32_t hits = 0, index = 0;
            before = gpui_time_now_ns();
            for (uint32_t i = 0; i < NODES; ++i) {
                index = (index + 104729U) % NODES;
                uint64_t id = node_id(index) + (i % 8U == 0);
                hits += gpui_window_agent_find(win, id) != nullptr;
            }
            lookup_ns = gpui_time_now_ns() - before;
            if (hits != NODES - NODES / 8U) {
                fprintf(stderr, "Unexpected mixed lookup hits: %u\n", hits);
                return false;
            }
        }
    }
    /* Measure the next no-op patch separately. A full rebuild leaves a
     * populated spare index to clear on that frame. Check delta retention. */
    work.sparse = true;
    work.phase = UNCHANGED;
    work.revision = prior;
    bool rendered = false;
    gpui_window_invalidate(win);
    uint64_t start_patch = gpui_time_now_ns();
    status = gpui_window_step_frame(win, 0, &rendered);
    uint64_t patch_ns = gpui_time_now_ns() - start_patch;
    gpui_agent_snapshot_t retained;
    if (!rendered || status != GPUI_OK || work.error != GPUI_OK ||
        gpui_window_agent_snapshot(win, &retained) != GPUI_OK ||
        !verify(win, &retained, SHRUNK, prior - 1U, work.value, first)) return false;

    /* Independent warmed map calibration, after all frame/RSS measurements.
     * This is not a subtraction from the end-to-end measurements. */
    gpui_id_map_t map = {0};
    if (gpui_id_map_reserve(&map, NODES)) return false;
    uint64_t clear_ns = 0, rebuild_ns = 0;
    for (unsigned pass = 0; pass < 2; ++pass) {
        uint64_t t = gpui_time_now_ns();
        gpui_id_map_reset(&map);
        clear_ns = gpui_time_now_ns() - t;
        t = gpui_time_now_ns();
        for (uint32_t i = 0; i < retained.count; ++i) {
            if (gpui_id_map_insert(&map, node_id(source_index(i, first))) != (int)i) {
                gpui_id_map_destroy(&map);
                return false;
            }
        }
        rebuild_ns = gpui_time_now_ns() - t;
    }
    gpui_id_map_destroy(&map);
    uint64_t paint_ns = work.paint_end - work.paint_start;
    printf("{\"first\":%u,\"moved\":%u,\"range\":%s,", first, NODES - REMOVED - first, range ? "true" : "false");
    printf("\"following_patch_ms\":%.6f,\"map_clear_ms\":%.6f,\"map_rebuild_ms\":%.6f,",
           (double)patch_ns / 1e6, (double)clear_ns / 1e6, (double)rebuild_ns / 1e6);
    printf("\"paint_ms\":%.6f,\"outside_paint_ms\":%.6f,",
           (double)paint_ns / 1e6, (double)(elapsed[SHRUNK] - paint_ns) / 1e6);
#ifdef __linux__
    printf("\"minor_faults\":%ld,\"major_faults\":%ld,\"before_kib\":%ld,\"after_kib\":%ld,",
           post.ru_minflt - pre.ru_minflt, post.ru_majflt - pre.ru_majflt, pre.ru_maxrss, post.ru_maxrss);
#endif
    printf("\"nodes\":%d,\"updated\":%d,\"removed\":%d,\"final_revision\":%" PRIu64
           ",\"reserve_ms\":%.3f,\"frame_ms\":{", NODES, NODES / STRIDE, REMOVED, prior, (double)reserve_ns / 1e6);
    for (phase_t phase = INITIAL; phase < PHASES; ++phase)
        printf("%s\"%s\":%.3f", phase ? "," : "", names[phase], (double)elapsed[phase] / 1e6);
    if (repeat) {
        printf("},\"patch\":%s,\"stable_peak_kib\":%ld,\"warm_ms\":[", sparse ? "true" : "false", peak);
        for (unsigned i = 0; i < SAMPLES; ++i)
            printf("%s[%.6f,%.6f]", i ? "," : "", (double)samples[i][0]/1e6, (double)samples[i][1]/1e6);
        printf("]");
    } else printf("}");
    printf(",\"queries\":%d,\"misses\":%d,\"mixed_lookup_ns_per_query\":%.3f}\n",
           NODES, NODES / 8, (double)lookup_ns / (double)NODES);
    return true;
}

int main(int argc, char **argv) {
    const bool truncate = argc == 2 && !strcmp(argv[1], "truncate");
    const bool middle = argc == 2 && !strcmp(argv[1], "middle");
    const bool range = argc == 3 && !strcmp(argv[1], "range");
    bool sparse = truncate || middle || (argc == 2 && !strcmp(argv[1], "patch"));
    uint32_t first = middle ? NODES / 2 : NODES - REMOVED;
    if (argc == 3 && (range || !strcmp(argv[1], "rebuild"))) {
        sparse = true;
        if (!strcmp(argv[2], "front")) first = 0;
        else if (!strcmp(argv[2], "middle")) first = NODES / 2;
        else if (!strcmp(argv[2], "near")) first = NODES - REMOVED - 1000;
        else if (strcmp(argv[2], "tail")) return EXIT_FAILURE;
    } else if (argc > 2 || (argc == 2 && !sparse && strcmp(argv[1], "full"))) return EXIT_FAILURE;
    gpui_app_config_t cfg = gpui_app_config_default();
    cfg.preferred_backend = GPUI_BACKEND_SOFTWARE_SIMD;
    gpui_app_t *app = gpui_app_create(&cfg);
    if (!app) return EXIT_FAILURE;
    const gpui_window_desc_t desc = {
        .title="Agent scale", .width=1000, .height=1000, .scale_factor=1,
        .target_hz=60, .platform=GPUI_PLATFORM_HEADLESS
    };
    gpui_window_t *win = gpui_window_create(app, &desc);
    bool success = win && run(win, sparse, argc >= 2, truncate, range, first);
    gpui_window_destroy(win);
    gpui_app_destroy(app);
    return success ? EXIT_SUCCESS : EXIT_FAILURE;
}
