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
    bool sparse;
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

static void paint(gpui_window_t *win, void *ctx) {
    workload_t *work = ctx;
    const uint32_t count = count_for(work->phase);
    gpui_a11y_node_t node = {.role=GPUI_A11Y_LABEL, .label="Cell", .bounds={0,0,1,1}};
    const bool patch = work->sparse && work->phase != INITIAL && work->phase != SHRUNK;
    if (patch && work->phase == UNCHANGED) {
        work->error = gpui_window_agent_patch(win, work->revision, nullptr, 0);
        return;
    }
    for (uint32_t i = 0; i < count; i += patch ? STRIDE : 1U) {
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

/* An unchanged commit retains the previous revision's delta. Only apply
 * changed_indices and removed_ids when a new revision was published. */
static bool verify(const gpui_window_t *win, const gpui_agent_snapshot_t *s,
                   phase_t phase, uint64_t prior, float value) {
    if (s->count != count_for(phase) || !s->nodes) return false;
    if (phase == UNCHANGED) {
        if (s->revision != prior) return false;
    } else {
        if (s->previous_revision != prior || s->revision != prior + 1U) return false;
        uint32_t changed = phase == INITIAL ? NODES : phase == UPDATED ? NODES / STRIDE : 0;
        uint32_t removed = phase == SHRUNK ? REMOVED : 0;
        if (s->changed_count != changed || s->removed_count != removed) return false;
        for (uint32_t i = 0; i < changed; ++i) {
            if (s->changed_indices[i] != (phase == INITIAL ? i : i * STRIDE)) return false;
        }
        for (uint32_t i = 0; i < removed; ++i) {
            uint64_t id = node_id(s->count + i);
            if (s->removed_ids[i] != id || gpui_window_agent_find(win, id)) return false;
        }
    }
    for (uint32_t i = 0; i < s->count; ++i) {
        const gpui_a11y_node_t *n = &s->nodes[i];
        float expected = i % STRIDE == 0 ? value : 0.0f;
        if (n->id != node_id(i) || n->value_num != expected || n->role != GPUI_A11Y_LABEL ||
            gpui_window_agent_find(win, n->id) != n) return false;
    }
    return true;
}

static bool run(gpui_window_t *win, bool sparse, bool repeat) {
    const uint64_t start = gpui_time_now_ns();
    gpui_status_t status = gpui_window_agent_reserve(win, NODES);
    const uint64_t reserve_ns = gpui_time_now_ns() - start;
    if (status != GPUI_OK) {
        fprintf(stderr, "Reserve failed: %s\n", gpui_status_str(status));
        return false;
    }
    workload_t work = {.sparse=sparse};
    gpui_window_set_render_cb(win, paint, &work);
    uint64_t prior = 0, elapsed[PHASES], lookup_ns = 0;
    enum { SAMPLES = 6 };
    uint64_t samples[SAMPLES][2] = {0};
    long peak = 0;
    for (phase_t phase = INITIAL; phase < PHASES; ++phase) {
        work.phase = phase;
        work.value = phase >= UPDATED ? 1.0f : 0.0f;
        work.revision = prior;
        bool rendered = false;
        gpui_window_invalidate(win);
        uint64_t before = gpui_time_now_ns();
        status = gpui_window_step_frame(win, 0, &rendered);
        elapsed[phase] = gpui_time_now_ns() - before;
        gpui_agent_snapshot_t snap;
        if (status != GPUI_OK || !rendered || work.error != GPUI_OK ||
            gpui_window_agent_snapshot(win, &snap) != GPUI_OK || !verify(win, &snap, phase, prior, work.value)) {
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
                            !verify(win, &snap, work.phase, prior, work.value)) return false;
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
    printf("{\"nodes\":%d,\"updated\":%d,\"removed\":%d,\"final_revision\":%" PRIu64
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
    bool sparse = argc == 2 && !strcmp(argv[1], "patch");
    if (argc > 2 || (argc == 2 && !sparse && strcmp(argv[1], "full"))) return EXIT_FAILURE;
    gpui_app_config_t cfg = gpui_app_config_default();
    cfg.preferred_backend = GPUI_BACKEND_SOFTWARE_SIMD;
    gpui_app_t *app = gpui_app_create(&cfg);
    if (!app) return EXIT_FAILURE;
    const gpui_window_desc_t desc = {
        .title="Agent scale", .width=1000, .height=1000, .scale_factor=1,
        .target_hz=60, .platform=GPUI_PLATFORM_HEADLESS
    };
    gpui_window_t *win = gpui_window_create(app, &desc);
    bool success = win && run(win, sparse, argc == 2);
    gpui_window_destroy(win);
    gpui_app_destroy(app);
    return success ? EXIT_SUCCESS : EXIT_FAILURE;
}
