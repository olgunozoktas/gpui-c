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

/* Deliberately ordered by paint position, not numeric ID. */
static const gpui_a11y_node_t rows[] = {
    {.id=UINT64_C(0x100000007), .role=GPUI_A11Y_LABEL, .label="First"},
    {.id=12, .role=GPUI_A11Y_LABEL, .label="Middle"},
    {.id=7, .role=GPUI_A11Y_LABEL, .label="Last"},
};

typedef enum patch_case {
    FULL, WITH_WIDGET, CHANGE, IDENTICAL, EMPTY, STALE, MISSING, REVERSED,
    DUPLICATE, REPARENT, RETYPE, NULL_EMIT, PATCH_DIALOG, INVALID_DIALOG, TWICE, EMIT_FIRST, EMIT_LAST, AFTER_WIDGET
} patch_case_t;

typedef struct patch_fixture {
    patch_case_t mode;
    uint64_t revision;
    gpui_status_t result;
    bool prior_visible;
} patch_fixture_t;

static void paint_patch(gpui_window_t *w, void *data) {
    patch_fixture_t *f = data;
    if (f->mode == FULL || f->mode == WITH_WIDGET) {
        for (uint32_t i = 0; i < 3; ++i) {
            f->result = gpui_window_agent_emit(w, &rows[i]);
            if (f->result != GPUI_OK) return;
        }
        if (f->mode == WITH_WIDGET) {
            gpui_theme_t theme = gpui_kit_theme_dark();
            gpui_widget_ctx_t ctx = {.win=w, .theme=&theme};
            (void)gpui_kit_button(&ctx, 99, (gpui_rect_f_t){2,2,80,26}, "Save", GPUI_BTN_PRIMARY, false);
        }
        return;
    }

    gpui_a11y_node_t changes[] = {rows[0], rows[2]};
    changes[0].value_num = 42;
    changes[1].bounds.w = 31;
    if (f->mode == REVERSED) {
        gpui_a11y_node_t temp = changes[0];
        changes[0] = changes[1];
        changes[1] = temp;
    }
    if (f->mode == DUPLICATE) changes[1] = changes[0];
    if (f->mode == REPARENT) changes[1].parent_id = rows[0].id;
    if (f->mode == RETYPE) changes[1].role = GPUI_A11Y_BUTTON;
    if (f->mode == INVALID_DIALOG) changes[1].id = 1000;
    if (f->mode == MISSING) changes[1].id = 1000;
    if (f->mode == EMIT_FIRST) TEST_ASSERT(gpui_window_agent_emit(w, &rows[1]) == GPUI_OK);
    uint64_t revision = f->mode == STALE ? f->revision - 1U : f->revision;
    f->result = f->mode == EMPTY ? gpui_window_agent_patch(w, revision, nullptr, 0) :
                                   gpui_window_agent_patch(w, revision, changes, 2);
    if (f->mode == NULL_EMIT) {
        TEST_ASSERT(f->result == GPUI_OK);
        f->result = gpui_window_agent_emit(w, nullptr);
    }
    if (f->mode == PATCH_DIALOG || f->mode == INVALID_DIALOG) {
        gpui_theme_t theme = gpui_kit_theme_dark();
        gpui_widget_ctx_t ctx = {.win=w, .theme=&theme};
        gpui_rect_f_t box = {0,0,100,80};
        gpui_kit_dialog_overlay(&ctx, 45, box, box, "Dialog", "Test");
    }
    if (f->mode == TWICE || f->mode == EMIT_LAST) {
        TEST_ASSERT(f->result == GPUI_OK);
        f->result = f->mode == TWICE ? gpui_window_agent_patch(w, revision, nullptr, 0) :
                                      gpui_window_agent_emit(w, &rows[1]);
    }
    if (f->mode == CHANGE) {
        gpui_agent_snapshot_t prior;
        const gpui_a11y_node_t *first = gpui_window_agent_find(w, rows[0].id);
        f->prior_visible = gpui_window_agent_snapshot(w, &prior) == GPUI_OK &&
            prior.revision == revision && prior.count == 3 && prior.nodes[2].bounds.w == 0 &&
            first && first->value_num == 0;
    }
}

static bool patch_frame(gpui_window_t *w, patch_fixture_t *f, patch_case_t mode, gpui_agent_snapshot_t *snap) {
    f->mode = mode;
    f->result = GPUI_ERR_INVALID_STATE;
    bool rendered = false;
    gpui_window_invalidate(w);
    if (gpui_window_step_frame(w, 0, &rendered) != GPUI_OK || !rendered) return false;
    gpui_status_t status = gpui_window_agent_snapshot(w, snap);
    if (mode == PATCH_DIALOG) return f->result == GPUI_OK && status == GPUI_ERR_INVALID_STATE;
    if (mode == INVALID_DIALOG) return f->result == GPUI_ERR_NOT_FOUND && status == f->result;
    if (mode >= STALE) {
        return f->result != GPUI_OK && status != GPUI_OK && !snap->count &&
               !gpui_window_agent_find(w, rows[0].id);
    }
    if (f->result != GPUI_OK || status != GPUI_OK) return false;
    f->revision = snap->revision;
    return true;
}

static void patch_contract(void) {
    gpui_app_t *app = gpui_app_create(nullptr);
    TEST_ASSERT(app);
    gpui_window_desc_t desc = {.title="patch", .width=120, .height=90, .scale_factor=1, .target_hz=60,
                               .platform=GPUI_PLATFORM_HEADLESS};
    gpui_window_t *w = gpui_window_create(app, &desc);
    TEST_ASSERT(w);
    patch_fixture_t f = {0};
    gpui_agent_snapshot_t snap;
    gpui_window_set_render_cb(w, paint_patch, &f);
    TEST_ASSERT(patch_frame(w, &f, FULL, &snap) && snap.count == 3);
    const uint64_t initial = snap.revision;
    TEST_ASSERT(gpui_window_agent_patch(w, initial, nullptr, 0) != GPUI_OK);
    TEST_ASSERT(patch_frame(w, &f, CHANGE, &snap) && f.prior_visible);
    TEST_ASSERT(snap.previous_revision == initial && snap.revision == initial + 1U);
    TEST_ASSERT(snap.count == 3 && snap.changed_count == 2 && snap.removed_count == 0);
    TEST_ASSERT(snap.changed_indices[0] == 0 && snap.changed_indices[1] == 2);
    TEST_ASSERT(snap.nodes[0].value_num == 42 && snap.nodes[2].bounds.w == 31);
    TEST_ASSERT(snap.nodes[1].id == 12 && !strcmp(snap.nodes[1].label, "Middle"));
    TEST_ASSERT(gpui_window_agent_find(w, 7) == &snap.nodes[2]);
    TEST_ASSERT(patch_frame(w, &f, IDENTICAL, &snap) && snap.revision == initial + 1U);
    TEST_ASSERT(patch_frame(w, &f, EMPTY, &snap) && snap.revision == initial + 1U);
    TEST_ASSERT(snap.count == 3 && snap.nodes[0].value_num == 42 && snap.nodes[2].bounds.w == 31);

    for (patch_case_t mode = STALE; mode <= AFTER_WIDGET; ++mode) {
        if (mode == AFTER_WIDGET) {
            TEST_ASSERT(patch_frame(w, &f, WITH_WIDGET, &snap) && snap.count == 4);
            TEST_ASSERT(gpui_window_agent_find(w, 99));
        }
        TEST_ASSERT(patch_frame(w, &f, mode, &snap));
        TEST_ASSERT(patch_frame(w, &f, FULL, &snap) && snap.count == 3);
        TEST_ASSERT(snap.nodes[0].value_num == 0 && snap.nodes[2].bounds.w == 0);
        TEST_ASSERT(gpui_window_agent_find(w, rows[0].id) == &snap.nodes[0]);
    }
    gpui_window_destroy(w);
    gpui_app_destroy(app);
}

int main(void) {
    RUN_TEST(index_contract);
    RUN_TEST(snapshot_contract);
    RUN_TEST(patch_contract);
    TEST_SUMMARY();
}
