#include "gpui/gpui.h"
#include "test_framework.h"

static void index_contract(void) {
    gpui_id_index_t ix;
    gpui_id_index_reset(&ix);
    TEST_ASSERT(gpui_id_make(1U, 7U) == UINT64_C(0x100000007));
    TEST_ASSERT(gpui_id_index_insert(&ix, UINT64_MAX) == 0);
    TEST_ASSERT(gpui_id_index_insert(&ix, UINT64_MAX) == GPUI_ID_DUPLICATE);
    TEST_ASSERT(gpui_id_index_insert(&ix, 0U) == 1);
    TEST_ASSERT(gpui_id_index_find(&ix, UINT64_MAX) == 0);
    gpui_id_index_reset(&ix);
    TEST_ASSERT(gpui_id_index_find(&ix, UINT64_MAX) == GPUI_ID_MISSING);
    /* Exercise a wraparound collision chain. */
    uint64_t ids[GPUI_ID_LIMIT];
    for (uint64_t n = 0; ix.count < GPUI_ID_LIMIT; n++) {
        if ((n * UINT64_C(11400714819323198485) >> 54U) != GPUI_ID_SLOTS - 1U) continue;
        const int i = ix.count;
        ids[i] = n;
        TEST_ASSERT(gpui_id_index_insert(&ix, n) == i);
    }
    TEST_ASSERT(gpui_id_index_insert(&ix, UINT64_MAX) == GPUI_ID_FULL);
    for (int i = 0; i < GPUI_ID_LIMIT; ++i) TEST_ASSERT(gpui_id_index_find(&ix, ids[i]) == i);
}

static void paint(gpui_window_t *w, void *data) {
    int step = *(int *)data;
    gpui_theme_t theme = gpui_kit_theme_dark();
    gpui_widget_ctx_t ctx = {.win=w, .theme=&theme};
    gpui_rect_f_t bounds = {1,1,100,30};
    bool checked = step > 0;
    (void)gpui_kit_checkbox(&ctx, 1U, bounds, "Sync", &checked);
    if (!step) (void)gpui_kit_button(&ctx, UINT64_C(0x100000001), bounds, "Save", GPUI_BTN_PRIMARY, true);
    if (step == 2) gpui_kit_dialog_overlay(&ctx, 10008U, bounds, bounds, "Modal", "Details");
    if (step == 3) (void)gpui_kit_button(&ctx, 1U, bounds, "Duplicate", GPUI_BTN_PRIMARY, false);
    if (step == 4) {
        for (uint32_t i=0; i<4096; ++i) {
            gpui_a11y_node_t n = {.id=i+2U};
            (void)gpui_window_agent_emit(w, &n);
        }
    }
}

static void snapshot_contract(void) {
    gpui_app_t *app = gpui_app_create(nullptr);
    TEST_ASSERT(app);
    gpui_window_desc_t desc = {.title="agent", .width=120, .height=90, .scale_factor=1, .target_hz=60,
                               .platform=GPUI_PLATFORM_HEADLESS};
    gpui_window_t *w = gpui_window_create(app, &desc);
    TEST_ASSERT(w);
    gpui_agent_snapshot_t snap;
    TEST_ASSERT(gpui_window_agent_snapshot(w, &snap) == GPUI_ERR_INVALID_STATE);
    gpui_a11y_node_t n = {.id=23U};
    TEST_ASSERT(gpui_window_agent_emit(w, &n) == GPUI_ERR_INVALID_STATE);
    int step = 0;
    gpui_window_set_render_cb(w, paint, &step);
    for (int frame = 0; frame < 7; ++frame) {
        step = frame < 2 ? 0 : frame == 6 ? 1 : frame-1;
        bool rendered = false;
        gpui_window_invalidate(w);
        TEST_ASSERT(gpui_window_step_frame(w, 0, &rendered) == GPUI_OK && rendered);
        gpui_status_t result = gpui_window_agent_snapshot(w, &snap);
        if (step == 4) {
            TEST_ASSERT(result == GPUI_OK && snap.count == 4097 && gpui_window_agent_find(w,4097));
            TEST_ASSERT(gpui_window_agent_reserve(w, 9000) == GPUI_OK);
            TEST_ASSERT(gpui_window_agent_snapshot(w,&snap) == GPUI_OK && snap.nodes[4096].id == 4097);
            TEST_ASSERT(snap.removed_count == 1 && snap.removed_ids[0] == 10008);
            continue;
        }
        if (step == 3) {
            TEST_ASSERT(result == GPUI_ERR_ALREADY_EXISTS);
            TEST_ASSERT(snap.count == 0 && !gpui_window_agent_find(w, 1));
            continue;
        }
        TEST_ASSERT(result == GPUI_OK);
        if (step == 0) {
            TEST_ASSERT(snap.revision == 1 && snap.count == 2 && snap.changed_count == 2);
            const gpui_a11y_node_t *save = gpui_window_agent_find(w, gpui_id_make(1,1));
            TEST_ASSERT(save && save->disabled && strcmp(save->label,"Save") == 0);
        } else if (frame == 6) {
            TEST_ASSERT(snap.count == 1 && snap.removed_count == 4096 && !snap.changed_count);
            TEST_ASSERT(snap.removed_ids[4095] == 4097);
        } else if (step == 1) {
            TEST_ASSERT(snap.changed_count == 1 && snap.changed_indices[0] == 0 && snap.nodes[0].checked);
            TEST_ASSERT(snap.count == 1 && snap.removed_count == 1);
            TEST_ASSERT(snap.removed_ids[0] == gpui_id_make(1,1));
            TEST_ASSERT(snap.revision == snap.previous_revision+1U);
        } else {
            TEST_ASSERT(snap.count == 1 && snap.nodes[0].role == GPUI_A11Y_DIALOG);
            TEST_ASSERT(!gpui_window_agent_find(w, 1));
        }
    }
    gpui_window_destroy(w);
    gpui_app_destroy(app);
}

int main(void) {
    RUN_TEST(index_contract);
    RUN_TEST(snapshot_contract);
    TEST_SUMMARY();
}
