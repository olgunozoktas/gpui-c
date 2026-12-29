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

/* These IDs all hash to the last slot for tables through 4096 slots. */
static const gpui_a11y_node_t chain[] = {
    {.id=9349, .role=GPUI_A11Y_LABEL}, {.id=2584, .role=GPUI_A11Y_LABEL},
    {.id=13530, .role=GPUI_A11Y_LABEL}, {.id=6765, .role=GPUI_A11Y_LABEL, .disabled=true, .bounds={3,7,20,10}, .label="Last"},
};

typedef enum tail_case {
    BUILD, PATCH_ROW, TRIM, BAD_COUNT, OLD_REVISION, TRIM_TWICE,
    BEFORE_PATCH, AFTER_PATCH, BEFORE_EMIT, AFTER_EMIT, BEFORE_MODAL,
    BUILD_WIDGET, BUILD_MODAL, BUILD_DUPLICATE, REORDER, PATCH_NEW, BUILD_32, APPEND_ONE,
    FILTER_FULL, REMOVE, REMOVE_STALE, REMOVE_TWICE, REMOVE_PATCH, REMOVE_APPEND,
    REMOVE_TRIM, REMOVE_EMIT, REMOVE_MODAL, PATCH_REMOVE, APPEND_REMOVE, TRIM_REMOVE, EMIT_REMOVE,
    APPEND, APPEND_ZERO, APPEND_NULL, APPEND_OVERFLOW, APPEND_STALE,
    APPEND_OLD_ID, APPEND_DUPLICATE, APPEND_TWICE, APPEND_THEN_TRIM,
    APPEND_THEN_PATCH, APPEND_THEN_EMIT, EMIT_THEN_APPEND, APPEND_THEN_MODAL
} tail_case_t;

typedef struct tail_fixture {
    tail_case_t mode;
    uint64_t revision;
    uint32_t keep, first;
    gpui_window_t *reference;
    gpui_status_t result;
} tail_fixture_t;

static void paint_append(gpui_window_t *w, tail_fixture_t *f) {
    gpui_agent_snapshot_t prior;
    bool visible = gpui_window_agent_snapshot(w, &prior) == GPUI_OK;
    uint32_t changed[5];
    uint64_t removed[5];
    if (visible) {
        TEST_ASSERT(prior.changed_count <= 5 && prior.removed_count <= 5);
        for (uint32_t i = 0; i < prior.changed_count; ++i) changed[i] = prior.changed_indices[i];
        for (uint32_t i = 0; i < prior.removed_count; ++i) removed[i] = prior.removed_ids[i];
    }
    gpui_a11y_node_t batch[] = {chain[2], chain[3]};
    if (f->mode == APPEND_OLD_ID) batch[1] = chain[0];
    if (f->mode == APPEND_DUPLICATE) batch[1] = batch[0];
    if (f->mode == EMIT_THEN_APPEND) TEST_ASSERT(gpui_window_agent_emit(w, &rows[0]) == GPUI_OK);
    uint64_t revision = f->mode == APPEND_STALE ? f->revision - 1U : f->revision;
    uint32_t count = f->mode == APPEND_ZERO ? 0 : f->mode == APPEND_OVERFLOW ? UINT32_MAX : 2;
    const gpui_a11y_node_t *nodes = f->mode == APPEND_NULL || !count ? nullptr : batch;
    f->result = gpui_window_agent_append(w, revision, nodes, count);
    batch[0].value_num = 99; /* The caller owns the input after the call. */
    if (f->result != GPUI_OK) return;

    gpui_agent_snapshot_t during;
    TEST_ASSERT(visible && gpui_window_agent_snapshot(w, &during) == GPUI_OK);
    TEST_ASSERT(during.nodes == prior.nodes && during.count == prior.count);
    TEST_ASSERT(during.revision == prior.revision && during.previous_revision == prior.previous_revision);
    TEST_ASSERT(during.changed_count == prior.changed_count && during.removed_count == prior.removed_count);
    for (uint32_t i = 0; i < prior.changed_count; ++i) TEST_ASSERT(during.changed_indices[i] == changed[i]);
    for (uint32_t i = 0; i < prior.removed_count; ++i) TEST_ASSERT(during.removed_ids[i] == removed[i]);
    for (uint32_t i = 0; i < prior.count; ++i)
        TEST_ASSERT(gpui_window_agent_find(w, prior.nodes[i].id) == &prior.nodes[i]);
    if (count) TEST_ASSERT(!gpui_window_agent_find(w, chain[2].id) && !gpui_window_agent_find(w, chain[3].id));
    if (f->mode == APPEND_TWICE) f->result = gpui_window_agent_append(w, revision, nullptr, 0);
    if (f->mode == APPEND_THEN_TRIM) f->result = gpui_window_agent_truncate(w, revision, 0);
    if (f->mode == APPEND_THEN_PATCH) f->result = gpui_window_agent_patch(w, revision, nullptr, 0);
    if (f->mode == APPEND_THEN_EMIT) f->result = gpui_window_agent_emit(w, &rows[0]);
}

/* Compare against an independent full-emission window, including during paint. */
static void compare_range(gpui_window_t *w, gpui_window_t *reference) {
    gpui_agent_snapshot_t got, full;
    TEST_ASSERT(gpui_window_agent_snapshot(w, &got) == GPUI_OK);
    TEST_ASSERT(gpui_window_agent_snapshot(reference, &full) == GPUI_OK);
    TEST_ASSERT(got.revision == full.revision && got.previous_revision == full.previous_revision);
    TEST_ASSERT(got.count == full.count && got.changed_count == full.changed_count);
    TEST_ASSERT(got.removed_count == full.removed_count);
    for (uint32_t i = 0; i < got.changed_count; ++i)
        TEST_ASSERT(got.changed_indices[i] == full.changed_indices[i]);
    for (uint32_t i = 0; i < got.removed_count; ++i) {
        TEST_ASSERT(got.removed_ids[i] == full.removed_ids[i]);
        TEST_ASSERT(!gpui_window_agent_find(w, got.removed_ids[i]));
    }
    for (uint32_t i = 0; i < got.count; ++i) {
        const gpui_a11y_node_t *a = &got.nodes[i], *b = &full.nodes[i];
        TEST_ASSERT(a->id == b->id && a->parent_id == b->parent_id && a->role == b->role);
        TEST_ASSERT(a->focused == b->focused && a->disabled == b->disabled);
        TEST_ASSERT(a->checked == b->checked && a->expanded == b->expanded);
        TEST_ASSERT(a->value_num == b->value_num && !strcmp(a->label, b->label));
        TEST_ASSERT(a->bounds.x == b->bounds.x && a->bounds.y == b->bounds.y);
        TEST_ASSERT(a->bounds.w == b->bounds.w && a->bounds.h == b->bounds.h);
        TEST_ASSERT(gpui_window_agent_find(w, b->id) == a && !gpui_window_agent_actions(w, b->id));
    }
}

static void paint_range(gpui_window_t *w, tail_fixture_t *f) {
    uint64_t rev = f->revision;
    if (f->mode == FILTER_FULL) {
        for (uint32_t i = 0; i < 4; ++i)
            if (i < f->first || i >= f->first + f->keep)
                TEST_ASSERT(gpui_window_agent_emit(w, &chain[i]) == GPUI_OK);
        return;
    }
    if (f->mode == PATCH_REMOVE) TEST_ASSERT(gpui_window_agent_patch(w, rev, nullptr, 0) == GPUI_OK);
    if (f->mode == APPEND_REMOVE) TEST_ASSERT(gpui_window_agent_append(w, rev, rows, 1) == GPUI_OK);
    if (f->mode == TRIM_REMOVE) TEST_ASSERT(gpui_window_agent_truncate(w, rev, 2) == GPUI_OK);
    if (f->mode == EMIT_REMOVE) TEST_ASSERT(gpui_window_agent_emit(w, rows) == GPUI_OK);
    if (f->mode == REMOVE_STALE) --rev;
    f->result = gpui_window_agent_remove_range(w, rev, f->first, f->keep);
    if (f->result != GPUI_OK) return;
    if (f->reference) compare_range(w, f->reference);
    if (f->mode == REMOVE_TWICE) f->result = gpui_window_agent_remove_range(w, rev, 0, 0);
    if (f->mode == REMOVE_PATCH) f->result = gpui_window_agent_patch(w, rev, nullptr, 0);
    if (f->mode == REMOVE_APPEND) f->result = gpui_window_agent_append(w, rev, rows, 1);
    if (f->mode == REMOVE_TRIM) f->result = gpui_window_agent_truncate(w, rev, 0);
    if (f->mode == REMOVE_EMIT) f->result = gpui_window_agent_emit(w, rows);
}

static void paint_tail(gpui_window_t *w, void *data) {
    tail_fixture_t *f = data;
    gpui_theme_t theme = gpui_kit_theme_dark();
    gpui_widget_ctx_t ctx = {.win=w, .theme=&theme};
    gpui_rect_f_t box = {0,0,100,80};
    f->result = GPUI_OK;
    if (f->mode >= FILTER_FULL && f->mode <= EMIT_REMOVE) {
        paint_range(w, f);
        if (f->mode == REMOVE_MODAL) gpui_kit_dialog_overlay(&ctx, 45, box, box, "Dialog", "Test");
        return;
    }
    if (f->mode == BUILD_32) {
        for (uint32_t i = 0; i < 32; ++i) {
            gpui_a11y_node_t row = {.id=100+i, .role=GPUI_A11Y_LABEL};
            TEST_ASSERT(gpui_window_agent_emit(w, &row) == GPUI_OK);
        }
        return;
    }
    if (f->mode == APPEND_ONE) {
        f->result = gpui_window_agent_append(w, f->revision, &rows[f->keep], 1);
        return;
    }
    if (f->mode >= APPEND) {
        paint_append(w, f);
        if (f->mode == APPEND_THEN_MODAL) gpui_kit_dialog_overlay(&ctx, 45, box, box, "Dialog", "Test");
        return;
    }
    if (f->mode == REORDER) {
        for (uint32_t i = 0; i < 4; ++i)
            TEST_ASSERT(gpui_window_agent_emit(w, &chain[3-i]) == GPUI_OK);
        return;
    }
    if (f->mode == BUILD || (f->mode >= BUILD_WIDGET && f->mode <= BUILD_DUPLICATE)) {
        for (uint32_t i = 0; i < 4; ++i)
            TEST_ASSERT(gpui_window_agent_emit(w, &chain[i]) == GPUI_OK);
        if (f->mode == BUILD_DUPLICATE) f->result = gpui_window_agent_emit(w, &chain[3]);
        if (f->mode == BUILD_WIDGET)
            (void)gpui_kit_button(&ctx, 99, box, "Save", GPUI_BTN_PRIMARY, false);
        if (f->mode == BUILD_MODAL) gpui_kit_dialog_overlay(&ctx, 45, box, box, "Dialog", "Test");
        return;
    }
    if (f->mode == PATCH_ROW || f->mode == AFTER_PATCH || f->mode == PATCH_NEW) {
        gpui_a11y_node_t row = chain[f->mode == PATCH_NEW ? 3 : 1];
        row.value_num = 42;
        TEST_ASSERT(gpui_window_agent_patch(w, f->revision, &row, 1) == GPUI_OK);
        if (f->mode != AFTER_PATCH) return;
    }
    if (f->mode == AFTER_EMIT) TEST_ASSERT(gpui_window_agent_emit(w, &chain[0]) == GPUI_OK);
    gpui_agent_snapshot_t prior;
    bool visible = gpui_window_agent_snapshot(w, &prior) == GPUI_OK;
    uint64_t removed[4];
    if (visible) {
        TEST_ASSERT(prior.removed_count <= 4);
        for (uint32_t i = 0; i < prior.removed_count; ++i) removed[i] = prior.removed_ids[i];
    }
    uint64_t revision = f->mode == OLD_REVISION ? f->revision - 1U : f->revision;
    f->result = gpui_window_agent_truncate(w, revision, f->keep);
    if (f->result != GPUI_OK) return;

    gpui_agent_snapshot_t during;
    TEST_ASSERT(visible && gpui_window_agent_snapshot(w, &during) == GPUI_OK);
    TEST_ASSERT(prior.count <= 4 && during.revision == prior.revision && during.count == prior.count);
    TEST_ASSERT(during.removed_count == prior.removed_count && during.changed_count == prior.changed_count);
    for (uint32_t i = 0; i < prior.removed_count; ++i) TEST_ASSERT(during.removed_ids[i] == removed[i]);
    for (uint32_t i = 0; i < prior.count; ++i)
        TEST_ASSERT(gpui_window_agent_find(w, prior.nodes[i].id) == &during.nodes[i]);
    if (f->mode == TRIM_TWICE) f->result = gpui_window_agent_truncate(w, f->revision, 0);
    if (f->mode == BEFORE_PATCH) f->result = gpui_window_agent_patch(w, f->revision, nullptr, 0);
    if (f->mode == BEFORE_EMIT) f->result = gpui_window_agent_emit(w, &chain[0]);
    if (f->mode == BEFORE_MODAL) gpui_kit_dialog_overlay(&ctx, 45, box, box, "Dialog", "Test");
}

static void tail_frame(gpui_window_t *w, tail_fixture_t *f, tail_case_t mode, uint32_t keep,
                       gpui_status_t expected, gpui_agent_snapshot_t *snap) {
    f->mode = mode;
    f->keep = keep;
    bool rendered = false;
    gpui_window_invalidate(w);
    TEST_ASSERT(gpui_window_step_frame(w, 0, &rendered) == GPUI_OK && rendered);
    TEST_ASSERT(f->result == (mode == BEFORE_MODAL || mode == APPEND_THEN_MODAL || mode == REMOVE_MODAL ? GPUI_OK : expected));
    TEST_ASSERT(gpui_window_agent_snapshot(w, snap) == expected);
    if (expected == GPUI_OK) f->revision = snap->revision;
    else TEST_ASSERT(!snap->count && !gpui_window_agent_find(w, chain[0].id));
}

static void truncate_contract(void) {
    gpui_app_t *app = gpui_app_create(nullptr);
    TEST_ASSERT(app);
    gpui_window_desc_t desc = {.title="truncate", .width=120, .height=90, .scale_factor=1, .target_hz=60,
                               .platform=GPUI_PLATFORM_HEADLESS};
    gpui_window_t *w = gpui_window_create(app, &desc);
    TEST_ASSERT(w);
    tail_fixture_t f = {0};
    gpui_agent_snapshot_t snap = {0};
    gpui_window_set_render_cb(w, paint_tail, &f);
    TEST_ASSERT(gpui_window_agent_truncate(nullptr, 1, 0) == GPUI_ERR_INVALID_ARG);
    tail_frame(w, &f, TRIM, 0, GPUI_ERR_INVALID_STATE, &snap);
    tail_frame(w, &f, BUILD, 0, GPUI_OK, &snap);
    TEST_ASSERT(gpui_window_agent_truncate(w, f.revision, 2) == GPUI_ERR_INVALID_STATE);
    tail_frame(w, &f, PATCH_ROW, 0, GPUI_OK, &snap);
    uint64_t revision = snap.revision;
    tail_frame(w, &f, TRIM, 2, GPUI_OK, &snap);
    TEST_ASSERT(snap.previous_revision == revision && snap.revision == revision + 1U);
    TEST_ASSERT(snap.count == 2 && !snap.changed_count && snap.removed_count == 2);
    /* Growth must rehash only the retained prefix and move the delta. */
    TEST_ASSERT(gpui_window_agent_reserve(w, 1024) == GPUI_OK);
    TEST_ASSERT(gpui_window_agent_snapshot(w, &snap) == GPUI_OK);
    TEST_ASSERT(snap.revision == revision + 1U && snap.count == 2 && snap.removed_count == 2);
    TEST_ASSERT(snap.nodes[1].value_num == 42);
    for (uint32_t i = 0; i < 2; ++i) {
        TEST_ASSERT(gpui_window_agent_find(w, chain[i].id) == &snap.nodes[i]);
        TEST_ASSERT(snap.removed_ids[i] == chain[i+2].id && !gpui_window_agent_find(w, chain[i+2].id));
    }
    tail_frame(w, &f, TRIM, 2, GPUI_OK, &snap);
    TEST_ASSERT(snap.revision == revision + 1U && snap.removed_count == 2);
    tail_frame(w, &f, BUILD, 0, GPUI_OK, &snap);
    TEST_ASSERT(snap.count == 4 && snap.changed_count == 3 && !snap.removed_count);
    TEST_ASSERT(snap.changed_indices[0] == 1 && snap.changed_indices[1] == 2 && snap.changed_indices[2] == 3);
    tail_frame(w, &f, TRIM, 2, GPUI_OK, &snap);
    tail_frame(w, &f, PATCH_ROW, 0, GPUI_OK, &snap);
    TEST_ASSERT(snap.count == 2 && snap.changed_count == 1 && snap.changed_indices[0] == 1 && !snap.removed_count);
    tail_frame(w, &f, TRIM, 0, GPUI_OK, &snap);
    TEST_ASSERT(!snap.count && !snap.changed_count && snap.removed_count == 2);
    TEST_ASSERT(snap.removed_ids[0] == chain[0].id && snap.removed_ids[1] == chain[1].id);
    revision = snap.revision;
    tail_frame(w, &f, TRIM, 0, GPUI_OK, &snap);
    TEST_ASSERT(!snap.count && snap.revision == revision);
    tail_frame(w, &f, BUILD, 0, GPUI_OK, &snap);
    TEST_ASSERT(snap.count == 4 && snap.changed_count == 4);

    for (tail_case_t mode = BAD_COUNT; mode <= BUILD_DUPLICATE; ++mode) {
        if (mode == BUILD_WIDGET || mode == BUILD_MODAL) {
            tail_frame(w, &f, mode, 0, GPUI_OK, &snap);
            TEST_ASSERT(gpui_window_agent_find(w, mode == BUILD_WIDGET ? 99 : 45));
        }
        revision = snap.revision;
        gpui_status_t error = mode == BAD_COUNT ? GPUI_ERR_INVALID_ARG :
                              mode == BUILD_DUPLICATE ? GPUI_ERR_ALREADY_EXISTS : GPUI_ERR_INVALID_STATE;
        tail_frame(w, &f, mode == BUILD_WIDGET || mode == BUILD_MODAL ? TRIM : mode,
                   mode == BAD_COUNT ? 5 : 1, error, &snap);
        tail_frame(w, &f, TRIM, 0, GPUI_ERR_INVALID_STATE, &snap);
        tail_frame(w, &f, BUILD, 0, GPUI_OK, &snap);
        TEST_ASSERT(snap.count == 4 && snap.nodes[1].value_num == 0);
        if (mode != BUILD_WIDGET && mode != BUILD_MODAL) TEST_ASSERT(snap.revision == revision);
        for (uint32_t i = 0; i < 4; ++i) TEST_ASSERT(gpui_window_agent_find(w, chain[i].id) == &snap.nodes[i]);
    }
    gpui_window_destroy(w);
    gpui_app_destroy(app);
}

static void append_contract(void) {
    gpui_app_t *app = gpui_app_create(nullptr);
    TEST_ASSERT(app);
    gpui_window_desc_t desc = {.title="append", .width=120, .height=90, .scale_factor=1, .target_hz=60,
                               .platform=GPUI_PLATFORM_HEADLESS};
    gpui_window_t *w = gpui_window_create(app, &desc);
    TEST_ASSERT(w);
    tail_fixture_t f = {0};
    gpui_agent_snapshot_t snap = {0};
    gpui_window_set_render_cb(w, paint_tail, &f);
    TEST_ASSERT(gpui_window_agent_append(nullptr, 1, chain, 1) == GPUI_ERR_INVALID_ARG);
    tail_frame(w, &f, APPEND, 0, GPUI_ERR_INVALID_STATE, &snap);
    tail_frame(w, &f, BUILD, 0, GPUI_OK, &snap);
    TEST_ASSERT(gpui_window_agent_append(w, f.revision, chain, 1) == GPUI_ERR_INVALID_STATE);
    tail_frame(w, &f, TRIM, 2, GPUI_OK, &snap);
    uint64_t revision = snap.revision;
    tail_frame(w, &f, APPEND, 0, GPUI_OK, &snap);
    TEST_ASSERT(snap.previous_revision == revision && snap.revision == revision + 1U);
    TEST_ASSERT(snap.count == 4 && snap.changed_count == 2 && !snap.removed_count);
    TEST_ASSERT(snap.changed_indices[0] == 2 && snap.changed_indices[1] == 3);
    TEST_ASSERT(snap.nodes[2].value_num == 0);
    for (uint32_t i = 0; i < 4; ++i) {
        TEST_ASSERT(gpui_window_agent_find(w, chain[i].id) == &snap.nodes[i]);
        TEST_ASSERT(!gpui_window_agent_actions(w, chain[i].id));
    }
    tail_frame(w, &f, APPEND_ZERO, 0, GPUI_OK, &snap);
    TEST_ASSERT(snap.previous_revision == revision && snap.revision == revision + 1U);
    TEST_ASSERT(snap.count == 4 && snap.changed_count == 2 && !snap.removed_count);
    TEST_ASSERT(snap.changed_indices[0] == 2 && snap.changed_indices[1] == 3);
    tail_frame(w, &f, TRIM, 2, GPUI_OK, &snap);
    tail_frame(w, &f, PATCH_ROW, 0, GPUI_OK, &snap);
    tail_frame(w, &f, APPEND, 0, GPUI_OK, &snap);
    TEST_ASSERT(snap.count == 4 && snap.nodes[1].value_num == 42);
    tail_frame(w, &f, REORDER, 0, GPUI_OK, &snap);
    TEST_ASSERT(snap.count == 4 && snap.changed_count == 4 && !snap.removed_count);
    for (uint32_t i = 0; i < 4; ++i)
        TEST_ASSERT(gpui_window_agent_find(w, chain[i].id) == &snap.nodes[3-i]);
    tail_frame(w, &f, TRIM, 0, GPUI_OK, &snap);
    tail_frame(w, &f, APPEND, 0, GPUI_OK, &snap);
    TEST_ASSERT(snap.count == 2 && snap.changed_count == 2 && !snap.removed_count);
    TEST_ASSERT(snap.changed_indices[0] == 0 && snap.changed_indices[1] == 1);
    TEST_ASSERT(gpui_window_agent_find(w, chain[3].id) == &snap.nodes[1]);
    tail_frame(w, &f, PATCH_NEW, 0, GPUI_OK, &snap);
    TEST_ASSERT(snap.count == 2 && snap.changed_count == 1 && !snap.removed_count);
    TEST_ASSERT(snap.changed_indices[0] == 1 && snap.nodes[1].value_num == 42);

    for (tail_case_t mode = APPEND_NULL; mode <= APPEND_THEN_MODAL; ++mode) {
        tail_frame(w, &f, BUILD, 0, GPUI_OK, &snap);
        tail_frame(w, &f, TRIM, 2, GPUI_OK, &snap);
        gpui_status_t error = GPUI_ERR_INVALID_STATE;
        if (mode == APPEND_NULL) error = GPUI_ERR_INVALID_ARG;
        if (mode == APPEND_OVERFLOW) error = GPUI_ERR_CAPACITY_EXCEEDED;
        if (mode == APPEND_OLD_ID || mode == APPEND_DUPLICATE) error = GPUI_ERR_ALREADY_EXISTS;
        tail_frame(w, &f, mode, 0, error, &snap);
        tail_frame(w, &f, APPEND, 0, GPUI_ERR_INVALID_STATE, &snap);
    }
    for (tail_case_t mode = BUILD_WIDGET; mode <= BUILD_MODAL; ++mode) {
        tail_frame(w, &f, mode, 0, GPUI_OK, &snap);
        tail_frame(w, &f, APPEND, 0, GPUI_ERR_INVALID_STATE, &snap);
    }
    TEST_ASSERT(gpui_window_agent_reserve(w, 33) == GPUI_OK);
    tail_frame(w, &f, BUILD_32, 0, GPUI_OK, &snap);
    tail_frame(w, &f, APPEND_ONE, 0, GPUI_OK, &snap);
    TEST_ASSERT(snap.count == 33 && snap.changed_count == 1 && snap.changed_indices[0] == 32);
    TEST_ASSERT(gpui_window_agent_find(w, rows[0].id) == &snap.nodes[32]);
    TEST_ASSERT(!strcmp(snap.nodes[32].label, "First"));
    tail_frame(w, &f, APPEND_ONE, 1, GPUI_ERR_CAPACITY_EXCEEDED, &snap);
    TEST_ASSERT(gpui_window_agent_reserve(w, 34) == GPUI_OK);
    tail_frame(w, &f, BUILD_32, 0, GPUI_OK, &snap);
    tail_frame(w, &f, APPEND_ONE, 0, GPUI_OK, &snap);
    tail_frame(w, &f, APPEND_ONE, 1, GPUI_OK, &snap);
    TEST_ASSERT(snap.count == 34 && gpui_window_agent_find(w, rows[1].id) == &snap.nodes[33]);
    gpui_window_destroy(w);
    gpui_app_destroy(app);
}

static void remove_range_contract(void) {
    gpui_app_t *app = gpui_app_create(nullptr);
    TEST_ASSERT(app);
    gpui_window_desc_t desc = {.title="range", .width=120, .height=90, .scale_factor=1, .target_hz=60,
                               .platform=GPUI_PLATFORM_HEADLESS};
    gpui_window_t *w = gpui_window_create(app, &desc);
    gpui_window_t *reference = gpui_window_create(app, &desc);
    TEST_ASSERT(w && reference);
    tail_fixture_t f = {.reference=reference}, full = {0};
    gpui_agent_snapshot_t snap, expected;
    gpui_window_set_render_cb(w, paint_tail, &f);
    gpui_window_set_render_cb(reference, paint_tail, &full);
    TEST_ASSERT(gpui_window_agent_remove_range(nullptr, 1, 0, 0) == GPUI_ERR_INVALID_ARG);
    tail_frame(w, &f, REMOVE, 0, GPUI_ERR_INVALID_STATE, &snap);
    for (uint32_t first = 0; first <= 4; ++first) {
        for (uint32_t count = 0; count <= 4 - first; ++count) {
            f.first = full.first = first;
            tail_frame(w, &f, BUILD, 0, GPUI_OK, &snap);
            tail_frame(reference, &full, BUILD, 0, GPUI_OK, &expected);
            tail_frame(w, &f, REMOVE, count, GPUI_OK, &snap);
            tail_frame(reference, &full, FILTER_FULL, count, GPUI_OK, &expected);
            compare_range(w, reference);
            /* A no-op must preserve both arrays of the preceding delta. */
            f.first = snap.count;
            tail_frame(w, &f, REMOVE, 0, GPUI_OK, &snap);
            tail_frame(reference, &full, FILTER_FULL, count, GPUI_OK, &expected);
            compare_range(w, reference);
        }
    }
    f.reference = nullptr;
    gpui_window_destroy(reference);
    TEST_ASSERT(gpui_window_agent_remove_range(w, f.revision, 0, 1) == GPUI_ERR_INVALID_STATE);

    /* Exercise a dense map before enlarging the reservation. */
    tail_frame(w, &f, BUILD_32, 0, GPUI_OK, &snap);
    f.first = 8;
    tail_frame(w, &f, REMOVE, 5, GPUI_OK, &snap);
    TEST_ASSERT(snap.count == 27 && snap.changed_count == 19 && snap.removed_count == 5);
    for (uint32_t i = 0; i < 27; ++i) {
        uint64_t id = i < 8 ? 100 + i : 105 + i;
        TEST_ASSERT(snap.nodes[i].id == id && gpui_window_agent_find(w, id) == &snap.nodes[i]);
        if (i >= 8) TEST_ASSERT(snap.changed_indices[i-8] == i);
    }
    for (uint32_t i = 0; i < 5; ++i)
        TEST_ASSERT(snap.removed_ids[i] == 108 + i && !gpui_window_agent_find(w, 108 + i));

    tail_frame(w, &f, BUILD, 0, GPUI_OK, &snap);
    f.first = 1;
    tail_frame(w, &f, REMOVE, 1, GPUI_OK, &snap);
    TEST_ASSERT(snap.changed_count == 2 && snap.changed_indices[0] == 1 && snap.changed_indices[1] == 2);
    TEST_ASSERT(gpui_window_agent_reserve(w, 1024) == GPUI_OK);
    TEST_ASSERT(gpui_window_agent_snapshot(w, &snap) == GPUI_OK && snap.count == 3);
    TEST_ASSERT(snap.removed_count == 1 && snap.removed_ids[0] == chain[1].id);
    TEST_ASSERT(snap.changed_count == 2 && snap.changed_indices[0] == 1 && snap.changed_indices[1] == 2);
    tail_frame(w, &f, PATCH_NEW, 0, GPUI_OK, &snap);
    TEST_ASSERT(snap.changed_count == 1 && snap.changed_indices[0] == 2 && snap.nodes[2].value_num == 42);
    tail_frame(w, &f, REMOVE, 1, GPUI_OK, &snap);
    TEST_ASSERT(snap.count == 2 && snap.nodes[1].value_num == 42 && snap.removed_count == 1);
    TEST_ASSERT(snap.removed_ids[0] == chain[2].id && !gpui_window_agent_find(w, chain[2].id));
    tail_frame(w, &f, TRIM, 1, GPUI_OK, &snap);
    TEST_ASSERT(snap.count == 1 && snap.removed_count == 1 && snap.removed_ids[0] == chain[3].id);
    TEST_ASSERT(gpui_window_agent_find(w, chain[0].id) == snap.nodes && !gpui_window_agent_find(w, chain[3].id));
    tail_frame(w, &f, APPEND, 0, GPUI_OK, &snap);
    TEST_ASSERT(snap.count == 3 && gpui_window_agent_find(w, chain[2].id) == &snap.nodes[1]);
    TEST_ASSERT(gpui_window_agent_find(w, chain[3].id) == &snap.nodes[2]);
    TEST_ASSERT(!gpui_window_agent_find(w, chain[1].id));

    const uint32_t invalid[][2] = {{5,0}, {4,1}, {2,3}, {1,UINT32_MAX}, {UINT32_MAX,2}};
    for (size_t i = 0; i < sizeof invalid / sizeof invalid[0]; ++i) {
        tail_frame(w, &f, BUILD, 0, GPUI_OK, &snap);
        f.first = invalid[i][0];
        tail_frame(w, &f, REMOVE, invalid[i][1], GPUI_ERR_INVALID_ARG, &snap);
        f.first = 0;
        tail_frame(w, &f, REMOVE, 0, GPUI_ERR_INVALID_STATE, &snap);
    }
    tail_frame(w, &f, BUILD, 0, GPUI_OK, &snap);
    uint64_t revision = snap.revision;
    for (tail_case_t mode = REMOVE_STALE; mode <= EMIT_REMOVE; ++mode) {
        tail_frame(w, &f, mode, 1, GPUI_ERR_INVALID_STATE, &snap);
        tail_frame(w, &f, REMOVE, 1, GPUI_ERR_INVALID_STATE, &snap);
        tail_frame(w, &f, BUILD, 0, GPUI_OK, &snap);
        TEST_ASSERT(snap.revision == revision && snap.count == 4);
    }
    for (tail_case_t mode = BUILD_WIDGET; mode <= BUILD_DUPLICATE; ++mode) {
        tail_frame(w, &f, mode, 0, mode == BUILD_DUPLICATE ? GPUI_ERR_ALREADY_EXISTS : GPUI_OK, &snap);
        tail_frame(w, &f, REMOVE, 0, GPUI_ERR_INVALID_STATE, &snap);
        tail_frame(w, &f, BUILD, 0, GPUI_OK, &snap);
        tail_frame(w, &f, REMOVE, 1, GPUI_OK, &snap);
        TEST_ASSERT(snap.count == 3 && gpui_window_agent_find(w, chain[1].id) == snap.nodes);
    }
    gpui_window_destroy(w);
    gpui_app_destroy(app);
}

int main(void) {
    RUN_TEST(index_contract);
    RUN_TEST(snapshot_contract);
    RUN_TEST(patch_contract);
    RUN_TEST(truncate_contract);
    RUN_TEST(append_contract);
    RUN_TEST(remove_range_contract);
    TEST_SUMMARY();
}
