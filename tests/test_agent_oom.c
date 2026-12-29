#include "gpui/gpui.h"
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
    gpui_app_destroy(app);
    TEST_ASSERT_EQ_U64(gpui_debug_allocator_stats(dbg).live_allocs, 0);
    gpui_debug_allocator_destroy(dbg);
}

int main(void) {
    RUN_TEST(snapshot_growth_recovery);
    TEST_SUMMARY();
}
