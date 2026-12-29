/* Paired headless native semantic frames. No per-label drawing. */
#include "gpui/gpui.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>

enum { TOTAL = 1000000, TAIL = 10000, KEEP = TOTAL - TAIL };
typedef enum { BUILD, PATCH, TRIM, REFILL, RETAIN } stage_t;

typedef struct {
    stage_t stage;
    bool fresh, batch;
    uint64_t revision;
    gpui_status_t status;
    gpui_a11y_node_t tail[TAIL];
} fixture_t;

static uint64_t key(uint32_t pos, bool fresh) {
    return UINT64_C(0x100000001) + 2U * pos + (fresh && pos >= KEEP);
}

static void paint(gpui_window_t *w, void *ctx) {
    fixture_t *f = ctx;
    if (f->stage == TRIM) {
        f->status = gpui_window_agent_truncate(w, f->revision, KEEP);
        return;
    }
    if (f->stage == RETAIN) {
        f->status = gpui_window_agent_patch(w, f->revision, nullptr, 0);
        return;
    }
    gpui_a11y_node_t row = {.role=GPUI_A11Y_LABEL, .label="Cell", .bounds={0,0,1,1}};
    const bool batch = f->batch && f->stage == REFILL;
    const bool patch = f->stage == PATCH;
    for (uint32_t i = batch ? KEEP : 0; i < TOTAL; i += patch ? 1000U : 1U) {
        row.id = key(i, f->fresh && f->stage == REFILL);
        row.bounds.x = (float)(i % 1000U);
        row.bounds.y = (float)(i / 1000U);
        row.value_num = f->stage != BUILD && !(i % 1000U) ? 1.0f : 0.0f;
        if (patch) f->tail[i / 1000U] = row;
        else if (batch) f->tail[i - KEEP] = row;
        else if ((f->status = gpui_window_agent_emit(w, &row)) != GPUI_OK) return;
    }
    if (patch) f->status = gpui_window_agent_patch(w, f->revision, f->tail, TOTAL / 1000);
    if (batch) f->status = gpui_window_agent_append(w, f->revision, f->tail, TAIL);
}

static bool verify(gpui_window_t *win, fixture_t *f) {
    gpui_agent_snapshot_t s;
    const uint32_t n = f->stage == TRIM ? KEEP : TOTAL;
    const bool refilled = f->stage >= REFILL;
    const uint32_t changed = refilled ? TAIL : f->stage == BUILD ? TOTAL :
                             f->stage == PATCH ? TOTAL / 1000 : 0;
    if (gpui_window_agent_snapshot(win, &s) != GPUI_OK || s.count != n ||
        s.revision != f->revision + (f->stage != RETAIN) ||
        s.previous_revision + 1 != s.revision || s.changed_count != changed ||
        s.removed_count != TOTAL - n) return false;
    for (uint32_t i = 0; i < changed; ++i) {
        if (s.changed_indices[i] != (refilled ? KEEP+i : f->stage == PATCH ? i*1000U : i))
            return false;
    }
    for (uint32_t i = 0; i < n; ++i) {
        const gpui_a11y_node_t *p = &s.nodes[i];
        if (p->id != key(i, refilled && f->fresh) || gpui_window_agent_find(win, p->id) != p ||
            p->parent_id || p->focused || p->disabled || p->checked || p->expanded ||
            p->bounds.w != 1.0f || p->bounds.h != 1.0f ||
            p->role != GPUI_A11Y_LABEL || strcmp(p->label, "Cell") ||
            p->bounds.x != (float)(i % 1000U) || p->bounds.y != (float)(i / 1000U) ||
            p->value_num != (f->stage != BUILD && !(i % 1000U) ? 1.0f : 0.0f) ||
            gpui_window_agent_actions(win, p->id) != 0) return false;
    }
    for (uint32_t i = KEEP; i < TOTAL; ++i) {
        if (f->stage == TRIM && s.removed_ids[i-KEEP] != key(i, false)) return false;
        if ((f->stage == TRIM || (refilled && f->fresh)) &&
            gpui_window_agent_find(win, key(i, false))) return false;
    }
    f->revision = s.revision;
    return true;
}

static bool run(gpui_window_t *win, fixture_t *f) {
    if (gpui_window_agent_reserve(win, TOTAL) != GPUI_OK) return false;
    gpui_window_set_render_cb(win, paint, f);
    struct rusage before, after;
    double elapsed[RETAIN+1];
    for (stage_t stage = BUILD; stage <= RETAIN; ++stage) {
        f->stage = stage;
        bool rendered = false;
        gpui_window_invalidate(win);
        if (stage == REFILL && getrusage(RUSAGE_SELF, &before)) return false;
        uint64_t start = gpui_time_now_ns();
        gpui_status_t status = gpui_window_step_frame(win, 0, &rendered);
        elapsed[stage] = (double)(gpui_time_now_ns() - start) / 1e6;
        if (stage == REFILL && getrusage(RUSAGE_SELF, &after)) return false;
        if (status || !rendered || f->status || !verify(win, f)) {
            fprintf(stderr, "Snapshot mismatch at stage %d\n", (int)stage);
            return false;
        }
    }
    printf("{\"mode\":\"%s\",\"keys\":\"%s\",\"refill_ms\":%.6f,\"next_ms\":%.6f,"
           "\"before_kib\":%ld,\"after_kib\":%ld,\"minor_faults\":%ld,\"major_faults\":%ld,"
           "\"caller_batch_bytes\":%zu}\n",
           f->batch ? "append" : "full", f->fresh ? "fresh" : "reuse",
           elapsed[REFILL], elapsed[RETAIN], before.ru_maxrss, after.ru_maxrss,
           after.ru_minflt-before.ru_minflt, after.ru_majflt-before.ru_majflt, sizeof(f->tail));
    return true;
}

int main(int argc, char **argv) {
    if (argc != 3 || (strcmp(argv[1],"append") && strcmp(argv[1],"full")) ||
        (strcmp(argv[2],"fresh") && strcmp(argv[2],"reuse"))) return EXIT_FAILURE;
    static fixture_t f;
    f.batch = !strcmp(argv[1], "append");
    f.fresh = !strcmp(argv[2], "fresh");
    gpui_app_config_t cfg = gpui_app_config_default();
    cfg.preferred_backend = GPUI_BACKEND_SOFTWARE_SIMD;
    gpui_app_t *app = gpui_app_create(&cfg);
    if (!app) return EXIT_FAILURE;
    gpui_window_desc_t desc = {.title="Append", .width=1000, .height=1000,
        .scale_factor=1, .target_hz=60, .platform=GPUI_PLATFORM_HEADLESS};
    gpui_window_t *win = gpui_window_create(app, &desc);
    bool ok = win && run(win, &f);
    gpui_window_destroy(win);
    gpui_app_destroy(app);
    return ok ? EXIT_SUCCESS : EXIT_FAILURE;
}
