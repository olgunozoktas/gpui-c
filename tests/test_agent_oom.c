#include "gpui/gpui.h"
#ifdef GPUI_TEST_AGENT_INTERNAL
#include "../src/app/agent_internal.h"
#endif
#include "test_framework.h"

typedef struct {
    gpui_debug_allocator_t *allocator;
    uint32_t count;
    uint32_t first;
    bool inject;
    uint64_t countdown;
    gpui_status_t status;
    gpui_status_t retry;
    uint32_t emitted;
} scene_t;

static void emit_scene(gpui_window_t *win, void *context) {
    scene_t *scene = context;
    scene->emitted = 0;
    scene->status = GPUI_OK;
    if (scene->inject) gpui_debug_allocator_set_fail_after(scene->allocator, scene->countdown);
    for (uint32_t i = 0; i < scene->count; ++i) {
        gpui_a11y_node_t node = {
            .id = gpui_id_make(9, scene->first + i),
            .role = GPUI_A11Y_LABEL, .label = "Row", .value_num = (float)i,
        };
        scene->status = gpui_window_agent_emit(win, &node);
        if (scene->status != GPUI_OK) {
            gpui_debug_allocator_clear_fail(scene->allocator);
            /* Restoring memory mid-frame must not let an incomplete tree through. */
            scene->retry = gpui_window_agent_emit(win, &node);
            return;
        }
        ++scene->emitted;
    }
    gpui_debug_allocator_clear_fail(scene->allocator);
}

static void fail_patch(gpui_window_t *win, void *context) {
    scene_t *scene = context;
    gpui_a11y_node_t updates[33] = {0};
    gpui_agent_snapshot_t prior;
    TEST_ASSERT(gpui_window_agent_snapshot(win, &prior) == GPUI_OK && prior.count == 33);
    for (uint32_t i = 0; i < 33; i++) {
        updates[i] = prior.nodes[i];
        updates[i].value_num += 1;
    }
    gpui_debug_allocator_set_fail_after(scene->allocator, scene->countdown);
    scene->status = gpui_window_agent_patch(win, prior.revision, updates, 33);
    gpui_debug_allocator_clear_fail(scene->allocator);
    scene->retry = gpui_window_agent_patch(win, prior.revision, updates, 33);
}

static bool present(gpui_window_t *win) {
    bool rendered = false;
    gpui_window_invalidate(win);
    return gpui_window_step_frame(win, 0, &rendered) == GPUI_OK && rendered;
}

static void truncate_scene(gpui_window_t *win, void *context) {
    scene_t *scene = context;
    scene->status = gpui_window_agent_truncate(win, 1, 48);
    /* The old tail and delta remain visible until presentation. */
    gpui_agent_snapshot_t prior;
    TEST_ASSERT(gpui_window_agent_snapshot(win, &prior) == GPUI_OK);
    TEST_ASSERT(prior.revision == 1 && prior.count == 96 && prior.changed_count == 96);
    TEST_ASSERT(prior.changed_indices[95] == 95 && !prior.removed_count);
    TEST_ASSERT(gpui_window_agent_find(win, gpui_id_make(9, 96)) == &prior.nodes[95]);
}

static void retry_truncate(gpui_window_t *win, void *context) {
    scene_t *scene = context;
    scene->status = gpui_window_agent_truncate(win, 2, 0);
}

static void truncate_recovery(gpui_window_t *win, gpui_debug_allocator_t *dbg) {
    /* Both halves exceed the spare bank's initial capacity of 32. */
    scene_t scene = {.allocator = dbg, .first = 1, .count = 96};
    gpui_window_set_render_cb(win, emit_scene, &scene);
    TEST_ASSERT(present(win) && scene.status == GPUI_OK);
    gpui_window_set_render_cb(win, truncate_scene, &scene);
    gpui_alloc_stats_t before = gpui_debug_allocator_stats(dbg);
    gpui_debug_allocator_set_fail_after(dbg, 0);
    bool rendered = present(win);
    gpui_debug_allocator_clear_fail(dbg);
    gpui_alloc_stats_t after = gpui_debug_allocator_stats(dbg);
    TEST_ASSERT(rendered && scene.status == GPUI_OK);
    TEST_ASSERT(after.total_allocs == before.total_allocs && after.failed_allocs == before.failed_allocs);

    gpui_agent_snapshot_t snap;
    TEST_ASSERT(gpui_window_agent_snapshot(win, &snap) == GPUI_OK);
    TEST_ASSERT(snap.revision == 2 && snap.count == 48 && snap.removed_count == 48);

    /* Fail index growth, then payload growth on the next full emission. */
    gpui_window_set_render_cb(win, emit_scene, &scene);
    scene.inject = true;
    for (scene.countdown = 0; scene.countdown < 2; ++scene.countdown) {
        TEST_ASSERT(present(win) && scene.emitted == 32);
        TEST_ASSERT(scene.status == GPUI_ERR_OUT_OF_MEMORY && scene.retry == GPUI_ERR_OUT_OF_MEMORY);
        TEST_ASSERT(gpui_window_agent_snapshot(win, &snap) == GPUI_ERR_OUT_OF_MEMORY);
        TEST_ASSERT(!snap.count && !snap.nodes && !snap.revision);
        TEST_ASSERT(!gpui_window_agent_find(win, gpui_id_make(9, 1)));
    }
    gpui_window_set_render_cb(win, retry_truncate, &scene);
    TEST_ASSERT(present(win) && scene.status == GPUI_ERR_INVALID_STATE);

    /* Re-emitting the prefix recovers the exact last published delta. */
    gpui_window_set_render_cb(win, emit_scene, &scene);
    scene.inject = false;
    scene.count = 48;
    TEST_ASSERT(present(win) && scene.status == GPUI_OK);
    TEST_ASSERT(gpui_window_agent_snapshot(win, &snap) == GPUI_OK);
    TEST_ASSERT(snap.previous_revision == 1 && snap.revision == 2);
    TEST_ASSERT(snap.count == 48 && !snap.changed_count && snap.removed_count == 48);
    for (uint32_t i = 0; i < 48; ++i) {
        TEST_ASSERT(gpui_window_agent_find(win, gpui_id_make(9, i + 1)) == &snap.nodes[i]);
        TEST_ASSERT(snap.removed_ids[i] == gpui_id_make(9, i + 49));
        TEST_ASSERT(!gpui_window_agent_find(win, snap.removed_ids[i]));
    }
}

static void check_range_base(gpui_window_t *win) {
    gpui_agent_snapshot_t prior;
    TEST_ASSERT(gpui_window_agent_snapshot(win, &prior) == GPUI_OK);
    TEST_ASSERT(prior.previous_revision == 1 && prior.revision == 2 && prior.count == 128);
    TEST_ASSERT(prior.changed_count == 128 && prior.removed_count == 32);
    for (uint32_t i = 0; i < 128; ++i) {
        const uint64_t id = gpui_id_make(9, i + 1);
        TEST_ASSERT(prior.changed_indices[i] == i && prior.nodes[i].id == id);
        TEST_ASSERT(prior.nodes[i].value_num == (float)i);
        TEST_ASSERT(gpui_window_agent_find(win, id) == &prior.nodes[i]);
    }
    for (uint32_t i = 0; i < 32; ++i) {
        TEST_ASSERT(prior.removed_ids[i] == gpui_id_make(9, 129 + i));
        TEST_ASSERT(!gpui_window_agent_find(win, prior.removed_ids[i]));
    }
}

static void remove_range_scene(gpui_window_t *win, void *context) {
    scene_t *scene = context;
    scene->status = gpui_window_agent_remove_range(win, 2, scene->first, scene->count);
    check_range_base(win);
}

static void range_recovery(gpui_window_t *win, gpui_debug_allocator_t *dbg) {
    /* Leave the spare bank at 32 while publishing both kinds of delta. */
    scene_t scene = {.allocator = dbg, .first = 129, .count = 32};
    gpui_window_set_render_cb(win, emit_scene, &scene);
    TEST_ASSERT(present(win) && scene.status == GPUI_OK);
    scene.first = 1;
    scene.count = 128;
    TEST_ASSERT(present(win) && scene.status == GPUI_OK);
    check_range_base(win);

    gpui_window_set_render_cb(win, remove_range_scene, &scene);
    gpui_alloc_stats_t before = gpui_debug_allocator_stats(dbg);
    gpui_debug_allocator_set_fail_after(dbg, 0);
#ifdef GPUI_TEST_AGENT_INTERNAL
    /* Discard a different, overlapping removal before presentation. */
    scene.first = 16;
    scene.count = 48;
    agent_state_t *state = gpui_agent_storage(win);
    gpui_agent_begin(state);
    remove_range_scene(win, &scene);
    state->collecting = false;
    TEST_ASSERT(scene.status == GPUI_OK);
    check_range_base(win);
#endif
    /* Prefix, removed range and moved suffix each exceed spare capacity. */
    scene.first = 40;
    scene.count = 36;
    bool rendered = present(win);
    gpui_debug_allocator_clear_fail(dbg);
    gpui_alloc_stats_t after = gpui_debug_allocator_stats(dbg);
    TEST_ASSERT(rendered && scene.status == GPUI_OK);
    TEST_ASSERT(after.total_allocs == before.total_allocs && after.failed_allocs == before.failed_allocs);

    gpui_agent_snapshot_t snap;
    TEST_ASSERT(gpui_window_agent_snapshot(win, &snap) == GPUI_OK);
    TEST_ASSERT(snap.previous_revision == 2 && snap.revision == 3 && snap.count == 92);
    TEST_ASSERT(snap.changed_count == 52 && snap.removed_count == 36);
    for (uint32_t i = 0; i < 92; ++i) {
        const uint32_t original = i < 40 ? i : i + 36;
        TEST_ASSERT(snap.nodes[i].id == gpui_id_make(9, original + 1));
        TEST_ASSERT(snap.nodes[i].value_num == (float)original);
        TEST_ASSERT(gpui_window_agent_find(win, snap.nodes[i].id) == &snap.nodes[i]);
        if (i >= 40) TEST_ASSERT(snap.changed_indices[i - 40] == i);
    }
    for (uint32_t i = 0; i < 36; ++i) {
        TEST_ASSERT(snap.removed_ids[i] == gpui_id_make(9, 41 + i));
        TEST_ASSERT(!gpui_window_agent_find(win, snap.removed_ids[i]));
    }
}

static void check_append_base(gpui_window_t *win) {
    gpui_agent_snapshot_t prior;
    TEST_ASSERT(gpui_window_agent_snapshot(win, &prior) == GPUI_OK);
    TEST_ASSERT(prior.revision == 2 && prior.previous_revision == 1 && prior.count == 1);
    TEST_ASSERT(prior.changed_count == 1 && prior.changed_indices[0] == 0);
    TEST_ASSERT(prior.removed_count == 1 && prior.removed_ids[0] == gpui_id_make(9, 1));
    TEST_ASSERT(prior.nodes[0].id == gpui_id_make(9, 2) && prior.nodes[0].value_num == 0);
    TEST_ASSERT(gpui_window_agent_find(win, prior.nodes[0].id) == prior.nodes);
    TEST_ASSERT(!gpui_window_agent_find(win, prior.removed_ids[0]));
    for (uint32_t i = 0; i < 33; ++i)
        TEST_ASSERT(!gpui_window_agent_find(win, gpui_id_make(9, 3 + i)));
}

static void append_scene(gpui_window_t *win, void *context) {
    scene_t *scene = context;
    gpui_a11y_node_t rows[32];
    for (uint32_t i = 0; i < 32; ++i)
        rows[i] = (gpui_a11y_node_t){.id = gpui_id_make(9, scene->first + i),
            .role = GPUI_A11Y_LABEL, .label = "Row", .value_num = (float)(i + 1)};
    scene->status = gpui_window_agent_append(win, 2, rows, 32);
    check_append_base(win);
    if (scene->status != GPUI_OK)
        scene->retry = gpui_window_agent_append(win, 2, rows, 1);
}

static void append_recovery(gpui_window_t *win, gpui_debug_allocator_t *dbg) {
    scene_t scene = {.allocator = dbg, .first = 1, .count = 2};
    gpui_window_set_render_cb(win, emit_scene, &scene);
    TEST_ASSERT(present(win) && scene.status == GPUI_OK);
    scene.first = 2;
    scene.count = 1;
    TEST_ASSERT(present(win) && scene.status == GPUI_OK);

    /* Let the index grow, then fail the payload allocation. The batch fits
     * the spare bank, but the retained row makes 33 in the published bank. */
    gpui_debug_allocator_set_fail_after(dbg, 1);
    gpui_status_t status = gpui_window_agent_reserve(win, 33);
    gpui_debug_allocator_clear_fail(dbg);
    TEST_ASSERT(status == GPUI_ERR_OUT_OF_MEMORY);
    check_append_base(win);
    scene.first = 3;
    gpui_window_set_render_cb(win, append_scene, &scene);
    gpui_alloc_stats_t before = gpui_debug_allocator_stats(dbg);
    gpui_debug_allocator_set_fail_after(dbg, 0);
    bool rendered = present(win);
    gpui_debug_allocator_clear_fail(dbg);
    gpui_alloc_stats_t after = gpui_debug_allocator_stats(dbg);
    TEST_ASSERT(rendered && scene.status == GPUI_ERR_CAPACITY_EXCEEDED);
    TEST_ASSERT(scene.retry == scene.status);
    TEST_ASSERT(after.total_allocs == before.total_allocs && after.failed_allocs == before.failed_allocs);
    gpui_agent_snapshot_t snap;
    TEST_ASSERT(gpui_window_agent_snapshot(win, &snap) == GPUI_ERR_CAPACITY_EXCEEDED);
    TEST_ASSERT(!snap.nodes && !snap.revision && !gpui_window_agent_find(win, gpui_id_make(9, 2)));

    scene.first = 2;
    gpui_window_set_render_cb(win, emit_scene, &scene);
    TEST_ASSERT(present(win) && scene.status == GPUI_OK);
    check_append_base(win);
    TEST_ASSERT(gpui_window_agent_reserve(win, 33) == GPUI_OK);

    /* Simulate presentation failure by ending collection without commit.
     * Retry with overlapping IDs so leaked entries would reject the batch. */
    scene.first = 3;
    gpui_window_set_render_cb(win, append_scene, &scene);
    before = gpui_debug_allocator_stats(dbg);
    gpui_debug_allocator_set_fail_after(dbg, 0);
#ifdef GPUI_TEST_AGENT_INTERNAL
    agent_state_t *state = gpui_agent_storage(win);
    gpui_agent_begin(state);
    append_scene(win, &scene);
    state->collecting = false;
    TEST_ASSERT(scene.status == GPUI_OK);
    check_append_base(win);
#endif
    scene.first = 4;
    rendered = present(win);
    gpui_debug_allocator_clear_fail(dbg);
    after = gpui_debug_allocator_stats(dbg);
    TEST_ASSERT(rendered && scene.status == GPUI_OK);
    TEST_ASSERT(after.total_allocs == before.total_allocs && after.failed_allocs == before.failed_allocs);
    TEST_ASSERT(gpui_window_agent_snapshot(win, &snap) == GPUI_OK);
    TEST_ASSERT(snap.previous_revision == 2 && snap.revision == 3 && snap.count == 33);
    TEST_ASSERT(snap.changed_count == 32 && !snap.removed_count);
    TEST_ASSERT(!gpui_window_agent_find(win, gpui_id_make(9, 1)));
    TEST_ASSERT(!gpui_window_agent_find(win, gpui_id_make(9, 3)));
    for (uint32_t i = 0; i < 33; ++i) {
        TEST_ASSERT(snap.nodes[i].id == gpui_id_make(9, i ? 3 + i : 2));
        TEST_ASSERT(snap.nodes[i].value_num == (float)i);
        TEST_ASSERT(gpui_window_agent_find(win, snap.nodes[i].id) == &snap.nodes[i]);
        if (i) TEST_ASSERT(snap.changed_indices[i - 1] == i);
    }
}

static void append_large(gpui_window_t *win, void *context) {
    scene_t *scene = context;
    gpui_a11y_node_t batch[33] = {0};
    for (uint32_t i = 0; i < 33; ++i) {
        batch[i].id = gpui_id_make(9, i + 1);
        batch[i].role = GPUI_A11Y_LABEL;
    }
    scene->status = gpui_window_agent_append(win, 2, batch, 33);
}

static void clear_custom(gpui_window_t *win, void *context) {
    scene_t *scene = context;
    scene->status = gpui_window_agent_truncate(win, 1, 0);
}

static void append_spare_limit(gpui_window_t *win, gpui_debug_allocator_t *dbg) {
    /* Automatic growth during the first full frame enlarges only one bank. */
    scene_t scene = {.allocator=dbg, .first=1, .count=33};
    gpui_window_set_render_cb(win, emit_scene, &scene);
    TEST_ASSERT(present(win) && scene.status == GPUI_OK);
    gpui_window_set_render_cb(win, clear_custom, &scene);
    TEST_ASSERT(present(win) && scene.status == GPUI_OK);
    gpui_window_set_render_cb(win, append_large, &scene);
    TEST_ASSERT(present(win) && scene.status == GPUI_ERR_CAPACITY_EXCEEDED);
    TEST_ASSERT(gpui_window_agent_reserve(win, 33) == GPUI_OK);
    scene.count = 0;
    gpui_window_set_render_cb(win, emit_scene, &scene);
    TEST_ASSERT(present(win) && scene.status == GPUI_OK);
    gpui_window_set_render_cb(win, append_large, &scene);
    TEST_ASSERT(present(win) && scene.status == GPUI_OK);
    gpui_agent_snapshot_t s;
    TEST_ASSERT(gpui_window_agent_snapshot(win, &s) == GPUI_OK && s.count == 33);
}

static void snapshot_growth_recovery(void) {
    gpui_debug_allocator_t *dbg = gpui_debug_allocator_create(0);
    TEST_ASSERT(dbg);
    gpui_app_config_t cfg = gpui_app_config_default();
    cfg.allocator = gpui_debug_allocator_as_base(dbg);
    cfg.preferred_backend = GPUI_BACKEND_SOFTWARE_SIMD;
    gpui_app_t *app = gpui_app_create(&cfg);
    TEST_ASSERT(app);
    gpui_window_desc_t desc = {.title = "Agent allocation failures", .width = 80, .height = 60,
                               .target_hz = 60, .scale_factor = 1, .platform = GPUI_PLATFORM_HEADLESS};
    gpui_window_t *win = gpui_window_create(app, &desc);
    TEST_ASSERT(win);
    scene_t scene = {.allocator = dbg, .first = 1, .count = 2};
    gpui_window_set_render_cb(win, emit_scene, &scene);
    TEST_ASSERT(present(win) && scene.status == GPUI_OK);
    scene.first = 2;
    scene.count = 1;
    TEST_ASSERT(present(win) && scene.status == GPUI_OK);
    gpui_agent_snapshot_t snap;
    TEST_ASSERT(gpui_window_agent_snapshot(win, &snap) == GPUI_OK);
    const uint64_t revision = snap.revision;

    /* Both banks grow their index and payload separately. Re-read the view
     * after each attempt because successful suballocations may relocate it. */
    for (uint32_t failure = 0; failure < 4; ++failure) {
        const uint32_t target = 64U << failure;
        gpui_debug_allocator_set_fail_after(dbg, failure);
        gpui_status_t status = gpui_window_agent_reserve(win, target);
        gpui_debug_allocator_clear_fail(dbg);
        TEST_ASSERT(status == GPUI_ERR_OUT_OF_MEMORY);
        TEST_ASSERT(gpui_window_agent_snapshot(win, &snap) == GPUI_OK);
        TEST_ASSERT(snap.revision == revision && snap.previous_revision == revision - 1U);
        TEST_ASSERT(snap.count == 1 && snap.nodes[0].id == gpui_id_make(9, 2));
        TEST_ASSERT(snap.changed_count == 1 && snap.changed_indices[0] == 0);
        TEST_ASSERT(snap.removed_count == 1 && snap.removed_ids[0] == gpui_id_make(9, 1));
        TEST_ASSERT(gpui_window_agent_find(win, gpui_id_make(9, 2)) == snap.nodes);
        TEST_ASSERT(!gpui_window_agent_find(win, gpui_id_make(9, 1)));
        TEST_ASSERT(gpui_window_agent_reserve(win, target) == GPUI_OK);
    }

    scene.first = 10;
    scene.count = 600;
    scene.inject = true;
    for (scene.countdown = 0; scene.countdown < 2; ++scene.countdown) {
        TEST_ASSERT(present(win));
        TEST_ASSERT(scene.emitted == 512 && scene.status == GPUI_ERR_OUT_OF_MEMORY);
        TEST_ASSERT(scene.retry == GPUI_ERR_OUT_OF_MEMORY);
        TEST_ASSERT(gpui_window_agent_snapshot(win, &snap) == GPUI_ERR_OUT_OF_MEMORY);
        TEST_ASSERT(!snap.count && !snap.nodes && !snap.revision);
        TEST_ASSERT(!gpui_window_agent_find(win, gpui_id_make(9, 10)));
        TEST_ASSERT(!gpui_window_agent_find(win, gpui_id_make(9, 2)));
    }
    scene.inject = false;
    TEST_ASSERT(present(win) && scene.status == GPUI_OK && scene.emitted == scene.count);
    TEST_ASSERT(gpui_window_agent_snapshot(win, &snap) == GPUI_OK);
    TEST_ASSERT(snap.previous_revision == revision && snap.revision == revision + 1U);
    TEST_ASSERT(snap.removed_count == 1 && snap.removed_ids[0] == gpui_id_make(9, 2));
    TEST_ASSERT(snap.count == scene.count && snap.changed_count == scene.count);
    for (uint32_t i = 0; i < scene.count; ++i) {
        const uint64_t id = gpui_id_make(9, scene.first + i);
        TEST_ASSERT(snap.changed_indices[i] == i && snap.nodes[i].id == id);
        TEST_ASSERT(gpui_window_agent_find(win, id) == &snap.nodes[i]);
        TEST_ASSERT(snap.nodes[i].value_num == (float)i);
    }
    gpui_window_destroy(win);
    /* Grow only the published bank before forcing the spare to grow. */
    for (uint64_t failure = 0; failure < 2; ++failure) {
        win = gpui_window_create(app, &desc);
        TEST_ASSERT(win);
        scene = (scene_t){.allocator=dbg, .first=1, .count=33, .countdown=failure};
        gpui_window_set_render_cb(win, emit_scene, &scene);
        TEST_ASSERT(present(win) && scene.status == GPUI_OK);
        gpui_window_set_render_cb(win, fail_patch, &scene);
        TEST_ASSERT(present(win) && scene.status == GPUI_ERR_OUT_OF_MEMORY);
        TEST_ASSERT(scene.retry == GPUI_ERR_OUT_OF_MEMORY);
        TEST_ASSERT(gpui_window_agent_snapshot(win, &snap) == GPUI_ERR_OUT_OF_MEMORY);
        gpui_window_set_render_cb(win, emit_scene, &scene);
        TEST_ASSERT(present(win) && scene.status == GPUI_OK);
        TEST_ASSERT(gpui_window_agent_snapshot(win, &snap) == GPUI_OK);
        TEST_ASSERT(snap.revision == 1 && snap.nodes[32].value_num == 32);
        gpui_window_destroy(win);
    }
    win = gpui_window_create(app, &desc);
    TEST_ASSERT(win);
    truncate_recovery(win, dbg);
    gpui_window_destroy(win);
    win = gpui_window_create(app, &desc);
    TEST_ASSERT(win);
    range_recovery(win, dbg);
    gpui_window_destroy(win);
    win = gpui_window_create(app, &desc);
    TEST_ASSERT(win);
    append_spare_limit(win, dbg);
    gpui_window_destroy(win);
    win = gpui_window_create(app, &desc);
    TEST_ASSERT(win);
    append_recovery(win, dbg);
    gpui_window_destroy(win);
    gpui_app_destroy(app);
    TEST_ASSERT_EQ_U64(gpui_debug_allocator_stats(dbg).live_allocs, 0);
    gpui_debug_allocator_destroy(dbg);
}

int main(void) {
    RUN_TEST(snapshot_growth_recovery);
    TEST_SUMMARY();
}
