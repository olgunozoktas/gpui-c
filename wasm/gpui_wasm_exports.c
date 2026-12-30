/*
 * GPUI-C WebAssembly Public Export Bridge — Web ABI v2
 * - Multi-instance handle-based architecture (zero global singleton; supports multiple canvases)
 * - Uses GPUI_PLATFORM_WEB behind gpui_platform_vtable_t
 * - Shares examples/animated_dashboard_scene.c identically across all 6 build configurations
 * - Strict GSAP-C compile-time isolation: when GPUI_HAS_GSAP is 0, ZERO gsap exports or code exist!
 * - Zero Node.js, Zero Emscripten, single import (env.now_ms)
 */
#include "gpui/gpui.h"
#include "app/web_internal.h"
#include "animated_dashboard_scene.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define WASM_EXPORT __attribute__((visibility("default"), used))
#define GPUI_WEB_ABI_VERSION 2U
#define GPUI_WEB_MAX_INSTANCES 8U

/* Scene IDs */
#define SCENE_GALLERY      0U
#define SCENE_DASHBOARD    1U
#define SCENE_EDITOR       2U
#define SCENE_VLIST_TABLE  3U
#define SCENE_DOCK         4U
#define SCENE_DIAGNOSTICS  5U
#define SCENE_COMP_BASE    100U

/* Component demo IDs (SCENE_COMP_BASE + k) */
#define COMP_BUTTON      100U
#define COMP_CHECKBOX    101U
#define COMP_SWITCH      102U
#define COMP_SLIDER      103U
#define COMP_PROGRESS    104U
#define COMP_BADGE       105U
/* Canvas and accessible panels share the same content. */
static const char *const tab_text[4][3] = {
    {"My tasks", "Review typography", "Update color tokens"},
    {"Recent files", "Styles.json", "Cover.png"},
    {"Members", "Alex Chen", "Sam Rivera"},
    {"Activity", "Project created", "Invite accepted"},
};

#define COMP_TABS        106U
#define COMP_ACCORDION   107U
#define ACCORDION_FIRST_ID 1020ULL
static const char *const accordion_answers[] = {"Open Team and select Invite.", "Use Undo in the Edit menu."};
#define COMP_DIALOG      108U
#define DIALOG_OPENER    1030ULL
#define DIALOG_CARD      1031ULL
#define DIALOG_CANCEL    1032ULL
#define DIALOG_CONFIRM   1033ULL
static const char dialog_explanation[] = "You can restore it later.";
#define COMP_TOAST       109U
#define COMP_VLIST       110U
#define VLIST_ID          11001ULL
#define VLIST_ROW_HEIGHT  24.0
#define COMP_TABLE       111U
#define COMP_EDITOR      112U
#define COMP_DOCK        113U
#define COMP_LAYOUT      114U
#define COMP_TEXT        115U
#define COMP_REACTIVE    116U
#define COMP_THEME       117U
#define COMP_A11Y        118U
#define COMP_ANIM_LAB    119U

/* Property IDs for typed host controls */
#define PROP_DARK_MODE       1U
#define PROP_DISABLED        2U
#define PROP_CHECKED         3U
#define PROP_SWITCH_ON       4U
#define PROP_SLIDER_VAL      5U
#define PROP_SLIDER_MIN      6U
#define PROP_SLIDER_MAX      7U
#define PROP_PROGRESS_FRAC   8U
#define PROP_ACTIVE_TAB      9U
#define PROP_ACCORDION_OPEN  10U
#define PROP_DIALOG_OPEN     11U
#define PROP_BTN_VARIANT     12U
#define PROP_DOCK_RATIO      13U
#define PROP_VLIST_SCROLL    14U
#define PROP_REDUCED_MOTION  15U
#define PROP_LAYOUT_GAP      16U
#define PROP_ANIM_DURATION   17U
#define PROP_ANIM_EASE       18U
#define PROP_ANIM_REPEAT     19U
#define PROP_ANIM_YOYO       20U
#define PROP_REACTIVE_VAL    21U
#define PROP_UNDO_EXPANDED   22U
#define PROP_TABLE_SCROLL    23U

/* Actions */
#define ACT_RESET            1U
#define ACT_DASH_TOGGLE_SB   2U
#define ACT_DASH_REVERSE_SB  3U
#define ACT_DASH_BARS        4U
#define ACT_DASH_DIALOG      5U
#define ACT_DASH_SCROLL      6U
#define ACT_ANIM_PLAY        7U
#define ACT_ANIM_PAUSE       8U
#define ACT_ANIM_REVERSE     9U
#define ACT_ANIM_SEEK_HALF   10U
#define ACT_ANIM_INTERRUPT   11U
#define ACT_EDITOR_BACKSPACE 12U
#define ACT_EDITOR_SAMPLE    13U

typedef struct web_instance {
    bool in_use;
    uint32_t generation;
    gpui_debug_allocator_t *dbg;
    gpui_app_t *app;
    gpui_window_t *win;
    gpui_dash_state_t dash;

    gpui_theme_t theme_dark;
    gpui_theme_t theme_light;
    gpui_a11y_tree_t a11y;
    gpui_virtual_list_t vlist_1m;
    /* Offsets can change between paints. Keep queries aligned with the published rows. */
    double painted_list_offset;
    size_t painted_first, painted_end;
    gpui_data_table_t table;
    gpui_table_column_t table_columns[3];
    gpui_code_editor_t editor;
    gpui_dock_tree_t dock;

    uint32_t scene_id;
    bool dark_mode;
    bool disabled;
    bool checked;
    bool extra_options[2];
    uint32_t last_action;
    bool switch_on;
    bool accordion_open, undo_expanded;
    bool dialog_open;
    bool reduced_motion;
    uint32_t btn_variant;
    uint32_t active_tab;
    uint32_t click_count;
    uint32_t reactive_val;
    gpui_node_id_t quantity_node;
    uint64_t order_total;
    float slider_min;
    float slider_max;
    float slider_val;
    float progress_frac;
    float dock_ratio;
    float layout_gap;

    /* Animation Lab state */
    double anim_duration;
    uint32_t anim_ease;
    int32_t anim_repeat;
    bool anim_yoyo;
    double anim_box_x;
    double anim_box_scale;
    double anim_box_opacity;
    uint32_t anim_events_fired;
    gpui_spring_state_t anim_fallback_spring;
#if defined(GPUI_HAS_GSAP) && GPUI_HAS_GSAP
    gpui_gsap_binding_t anim_lab_binding;
    gpui_gsap_tween_t anim_lab_tween;
#endif

    float ptr_x;
    float ptr_y;
    bool ptr_down;
    bool ptr_clicked;
    float click_x, click_y;
    double last_frame_ms;
    uint64_t last_frame_allocs;
    uint32_t last_rendered_flag;
    uint32_t last_needs_next_flag;
    uint32_t idle_skips;
    uint32_t parity_idle_skips;
    uint32_t parity_steady_allocs;
    uint32_t parity_fb_hash_lo;
} web_instance_t;

static web_instance_t g_instances[GPUI_WEB_MAX_INSTANCES] = {0};

static web_instance_t *lookup_inst(uint32_t handle) {
    if (handle == 0U) { return nullptr; }
    uint32_t idx = (handle & 0xFFFFU) - 1U;
    uint32_t gen = handle >> 16U;
    if (idx >= GPUI_WEB_MAX_INSTANCES) { return nullptr; }
    web_instance_t *inst = &g_instances[idx];
    if (!inst->in_use || inst->generation != gen) { return nullptr; }
    return inst;
}

static void reset_instance_props(web_instance_t *st) {
    gpui_vlist_scroll_to(&st->vlist_1m, 0.0);
    st->dark_mode = true;
    st->disabled = false;
    st->checked = true;
    st->extra_options[0] = false;
    st->extra_options[1] = true;
    st->switch_on = true;
    st->accordion_open = true;
    st->undo_expanded = false;
    st->dialog_open = false;
    st->reduced_motion = false;
    st->btn_variant = 0U;
    st->active_tab = 0U;
    st->click_count = 0U;
    st->reactive_val = 42U;
    st->slider_min = 0.0f;
    st->slider_max = 100.0f;
    st->slider_val = 64.0f;
    st->progress_frac = 0.64f;
    st->dock_ratio = 0.34f;
    st->layout_gap = 12.0f;
    st->anim_duration = 0.65;
    st->anim_ease = 8U; /* Power3.out */
    st->anim_repeat = 0;
    st->anim_yoyo = false;
    st->anim_box_x = 32.0;
    st->anim_box_scale = 1.0;
    st->anim_box_opacity = 1.0;
    st->anim_events_fired = 0U;
    st->anim_fallback_spring = (gpui_spring_state_t){
        .position = 32.0f, .velocity = 0.0f, .target = 32.0f, .stiffness = 240.0f, .damping = 22.0f, .settled = true
    };
#if defined(GPUI_HAS_GSAP) && GPUI_HAS_GSAP
    if (st->dash.gsap != nullptr && gpui_gsap_binding_valid(st->dash.gsap, st->anim_lab_binding)) {
        (void)gpui_gsap_cancel_binding(st->dash.gsap, st->anim_lab_binding, 0xFFFFU);
        (void)gpui_gsap_set(st->dash.gsap, st->anim_lab_binding, GPUI_GSAP_PROP_X, 32.0);
        (void)gpui_gsap_set(st->dash.gsap, st->anim_lab_binding, GPUI_GSAP_PROP_SCALE_X, 1.0);
        (void)gpui_gsap_set(st->dash.gsap, st->anim_lab_binding, GPUI_GSAP_PROP_OPACITY, 1.0);
    }
#endif
    gpui_dash_set_reduced_motion(&st->dash, false);
}

#if defined(GPUI_HAS_GSAP) && GPUI_HAS_GSAP
static void anim_lab_on_event(
    gpui_gsap_event_kind_t kind,
    gpui_gsap_binding_t binding,
    gpui_gsap_tween_t tween,
    void *user_ctx) {
    (void)binding;
    (void)tween;
    web_instance_t *st = (web_instance_t *)user_ctx;
    if (st != nullptr && kind != GPUI_GSAP_EV_NONE) {
        st->anim_events_fired += 1U;
    }
}
#endif

static void trigger_anim_lab(web_instance_t *st, double target_x, double target_op) {
#if defined(GPUI_HAS_GSAP) && GPUI_HAS_GSAP
    if (st->dash.gsap != nullptr) {
        gpui_gsap_prop_target_t pts[2] = {
            {.prop = GPUI_GSAP_PROP_X, .to_value = target_x},
            {.prop = GPUI_GSAP_PROP_OPACITY, .to_value = target_op},
        };
        gpui_gsap_tween_opts_t opts = gpui_gsap_tween_opts_default(st->anim_duration);
        opts.ease = (gpui_gsap_ease_t)st->anim_ease;
        opts.repeat = st->anim_repeat;
        opts.yoyo = st->anim_yoyo;
        opts.overwrite = GPUI_GSAP_OVERWRITE_AUTO;
        opts.on_event = anim_lab_on_event;
        opts.user_ctx = st;
        opts.cb_mask = (1U << GPUI_GSAP_EV_START) | (1U << GPUI_GSAP_EV_COMPLETE);
        (void)gpui_gsap_to(st->dash.gsap, st->anim_lab_binding, pts, 2U, &opts, &st->anim_lab_tween);
    }
#else
    (void)target_op;
    if (st->reduced_motion) {
        st->anim_box_x = target_x;
        st->anim_fallback_spring.position = (float)target_x;
        st->anim_fallback_spring.target = (float)target_x;
        st->anim_fallback_spring.settled = true;
        st->anim_events_fired += 1U;
    } else {
        st->anim_fallback_spring.target = (float)target_x;
        st->anim_fallback_spring.settled = false;
    }
#endif
}

static void web_anim_cb(
    double dt_sec,
    uint64_t frame_token,
    void *user_ctx,
    bool *out_any_changed,
    bool *out_needs_next_frame) {
    web_instance_t *st = (web_instance_t *)user_ctx;
    bool changed = false;
    bool needs = false;

    gpui_dash_step_anim(dt_sec, frame_token, &st->dash, &changed, &needs);

#if defined(GPUI_HAS_GSAP) && GPUI_HAS_GSAP
    if (st->dash.gsap != nullptr && gpui_gsap_binding_valid(st->dash.gsap, st->anim_lab_binding)) {
        (void)gpui_gsap_get(st->dash.gsap, st->anim_lab_binding, GPUI_GSAP_PROP_X, &st->anim_box_x);
        (void)gpui_gsap_get(st->dash.gsap, st->anim_lab_binding, GPUI_GSAP_PROP_OPACITY, &st->anim_box_opacity);
    }
#else
    if (!st->anim_fallback_spring.settled) {
        gpui_spring_step(&st->anim_fallback_spring, (float)dt_sec);
        st->anim_box_x = (double)st->anim_fallback_spring.position;
        changed = true;
        if (st->anim_fallback_spring.settled) {
            st->anim_events_fired += 1U;
        } else {
            needs = true;
        }
    }
#endif

    if (out_any_changed != nullptr) { *out_any_changed = changed; }
    if (out_needs_next_frame != nullptr) { *out_needs_next_frame = needs; }
}

static void update_total(gpui_node_id_t node, void *user) {
    (void)node;
    web_instance_t *st = user;
    st->order_total = 2ULL * st->reactive_val;
}

static void demo_text(gpui_widget_ctx_t *ctx, float x, float y, const char *label, float px, uint32_t color) {
    (void)gpui_window_paint_text(ctx->win, x, y, label, strlen(label), px, color);
}

static void demo_rect(gpui_widget_ctx_t *ctx, gpui_rect_f_t bounds, float radius, uint32_t color) {
    gpui_quad_t q = {.bounds = bounds, .bg_rgba = color, .corner_radius = radius};
    (void)gpui_scene_push_quad(gpui_window_scene(ctx->win), &q);
}

static void demo_panel(gpui_widget_ctx_t *ctx, gpui_rect_f_t box) {
    const gpui_theme_t *th = ctx->theme;
    /* One opaque pass avoids blending an invisible full-size shadow. */
    gpui_quad_t panel = {
        .bounds = box,
        .bg_rgba = th->bg_surface,
        .border_width = 1,
        .border_rgba = th->border_subtle,
        .corner_radius = th->radius_lg,
    };
    (void)gpui_scene_push_quad(gpui_window_scene(ctx->win), &panel);
}

static void set_preview_dialog(web_instance_t *st, bool open) {
    if (st->dialog_open == open) return;
    st->dialog_open = open;
    gpui_window_set_focus(st->win, open ? DIALOG_CANCEL : DIALOG_OPENER);
}

static bool dialog_target(const web_instance_t *st, uint64_t id) {
    return st->dialog_open ? (id == DIALOG_CANCEL || id == DIALOG_CONFIRM) : id == DIALOG_OPENER;
}

/* Tallest body is 1536px. At most 65 partial/full data rows, one
 * header row, four cells per row and the table itself. */
#define WEB_A11Y_CAPACITY (1U + (65U + 1U) * 5U)

static void inventory_node(gpui_a11y_tree_t *tree, uint64_t id, uint64_t parent,
                           gpui_a11y_role_t role, float value, gpui_rect_f_t bounds,
                           const char *label) {
    gpui_a11y_node_t node = {
        .id = id, .parent_id = parent, .role = role, .value_num = value, .bounds = bounds,
    };
    size_t length = strlen(label);
    if (length >= sizeof(node.label)) length = sizeof(node.label) - 1U;
    memcpy(node.label, label, length);
    (void)gpui_a11y_push(tree, &node);
}

/* Slot zero is the header. Three low bits distinguish row and logical
 * fields. Compact State keeps the Status ID even in physical column 3. */
static void inventory_row(gpui_a11y_tree_t *tree, uint64_t root, uint32_t slot,
                          gpui_rect_f_t bounds, const gpui_data_table_t *view,
                          bool compact, const char *const labels[4]) {
    const uint64_t row = root | ((uint64_t)(slot + 1U) << 3U);
    inventory_node(tree, row, root, GPUI_A11Y_ROW, (float)slot - 1.0f, bounds,
                   slot ? labels[0] : "Column headings");
    const float right = bounds.x + bounds.w;
    for (uint32_t col = 0; col < view->col_count; ++col) {
        const uint32_t field = compact && col == 2U ? 3U : col;
        const float width = col + 1U == view->col_count ? right - bounds.x : view->columns[col].width;
        bounds.w = width;
        inventory_node(tree, row | (field + 1U), row,
                       slot ? GPUI_A11Y_CELL : GPUI_A11Y_COLUMN_HEADER, (float)col, bounds,
                       slot ? labels[field] : view->columns[col].title);
        bounds.x += width;
    }
}

static void paint_inventory(web_instance_t *st, gpui_widget_ctx_t *ctx, gpui_rect_f_t frame, float w) {
    gpui_data_table_t *table = &st->table;
    const gpui_theme_t *th = ctx->theme;
    const bool compact = st->scene_id == SCENE_VLIST_TABLE && w < 500;
    gpui_rect_f_t body = {frame.x + 1, frame.y + 31, frame.w - 2, frame.h - 32};
    gpui_table_column_t columns[] = {{.title = "Record", .width = 142},
                                     {.title = "Subsystem", .width = 160},
                                     {.title = "Algorithm", .width = 213},
                                     {.title = "Status", .width = 140}};
    table->vlist.viewport_height = body.h > 0 ? body.h : 1;
    gpui_vlist_scroll_by(&table->vlist, 0.0);
    gpui_data_table_t view = *table;
    view.columns = columns;
    view.col_count = w >= 680 ? 4U : w >= 500 ? 3U : 2U;
    if (view.col_count == 2U)
        columns[0].width = frame.w * 0.5f;
    if (compact) {
        view.col_count = 3U;
        columns[0].width = frame.w * 0.41f;
        columns[1].width = frame.w * 0.37f;
        columns[2] = (gpui_table_column_t){.title = "State", .width = frame.w * 0.22f};
    }
    gpui_table_paint_chrome(ctx, &view, frame);
    gpui_scene_t *scene = gpui_window_scene(ctx->win);
    if (gpui_scene_push_clip(scene, body) == GPUI_OK) {
        const uint64_t root = ((uint64_t)st->scene_id << 32U);
        inventory_node(ctx->a11y, root, 0, GPUI_A11Y_TABLE, (float)view.row_count, frame, "System inventory");
        inventory_row(ctx->a11y, root, 0, (gpui_rect_f_t){body.x, frame.y + 1, body.w, 30},
                      &view, compact, nullptr);
        const char *names[] = {"Layout", "Virtual list", "Editor", "Rendering", "Text", "Storage"};
        const char *algorithms[] = {"Flexbox",       "Fenwick tree", "Piece table",
                                    "Scanline fill", "Glyph atlas",  "Hash map"};
        gpui_visible_range_t vr = gpui_vlist_visible_range(&view.vlist);
        /* Preserve a partial leading row even one float step before a
         * row boundary. Round only after calculating its clipped height. */
        const double start = (double)body.y, bottom = start + (double)body.h;
        double position = start + vr.first_item_y;
        for (size_t i = vr.start_index; i < vr.end_index; ++i) {
            const double top = position < start ? start : position;
            const double end = position + 24 < bottom ? position + 24 : bottom;
            const float y = (float)position;
            if (end <= top) break; /* Exact bottom boundary, no overscan. */
            const bool review = i % 7U == 3U;
            const char *status = compact ? (review ? "Check" : "OK") : (review ? "In review" : "Verified");
            char record[24];
            snprintf(record, sizeof(record), "Row #%zu", i);
            const char *labels[] = {record, names[i % 6U], algorithms[i % 6U], status};
            inventory_row(ctx->a11y, root, (uint32_t)i + 1U,
                          (gpui_rect_f_t){body.x, (float)top, body.w, (float)(end - top)}, &view, compact, labels);
            demo_text(ctx, frame.x + 8 + columns[0].width, y + 4, labels[1], th->font_size_sm, th->text_primary);
            if (!compact && view.col_count >= 3U)
                demo_text(ctx, frame.x + 310, y + 4, labels[2], th->font_size_sm, th->text_secondary);
            if (compact || view.col_count == 4U) {
                if (compact) {
                    demo_text(ctx, frame.x + frame.w * 0.78f + 8, y + 4,
                              status, th->font_size_sm, th->text_primary);
                } else {
                    demo_rect(ctx, (gpui_rect_f_t){frame.x + 523, y + 8, 7, 7}, 3.5f,
                              review ? th->accent_warning : th->accent_success);
                    demo_text(ctx, frame.x + 539, y + 4, status,
                              th->font_size_sm, th->text_primary);
                }
            }
            position += gpui_fenwick_get(&view.vlist.heights, i);
        }
        gpui_scene_pop_clip(scene);
    }
}

static void paint_single_component(web_instance_t *st, gpui_widget_ctx_t *ctx, float w, float h) {
    const gpui_theme_t *th = ctx->theme;
    gpui_window_t *win = ctx->win;
    const float width = w > 520 ? 480 : w - 24;
    const float x = floorf((w - width) / 2) + 20, length = width - 40;
    const uint32_t ink = th->text_primary, muted = th->text_secondary;
    if (st->scene_id >= COMP_VLIST) {
        demo_panel(ctx, (gpui_rect_f_t){16, 16, w - 32, h - 32});
    } else if (st->scene_id != COMP_TOAST && st->scene_id != COMP_DIALOG) {
        demo_panel(ctx, (gpui_rect_f_t){x - 20, 38, width, 244});
    }
    switch (st->scene_id) {
        case COMP_BUTTON: {
            demo_text(ctx, x, 60, "Project actions", 18, ink);
            demo_text(ctx, x, 89, "Choose a style or try an action.", 13, muted);
            static const char *const actions[] = {"Publish", "Save draft", "Cancel", "Delete"};
            for (uint32_t i = 0; i < 4; ++i) {
                uint32_t variant = (st->btn_variant + i) % 4U;
                float col = (length - 12) * 0.5f;
                gpui_rect_f_t b = {x + (i % 2U ? col + 12 : 0), 122 + (i >= 2U ? 50 : 0), col, 38};
                if (gpui_kit_button(ctx, 1001ULL + variant, b, actions[variant], (gpui_button_variant_t)variant,
                                    st->disabled)) {
                    st->click_count++;
                    st->last_action = variant;
                }
            }
            char buf[64];
            snprintf(buf, sizeof(buf), "%s  /  %u clicks", actions[st->last_action], st->click_count);
            demo_text(ctx, x, 237,
                      st->disabled      ? "Actions disabled"
                      : st->click_count ? buf
                                        : "No action selected",
                      13, muted);
            break;
        }
        case COMP_CHECKBOX:
        case COMP_SWITCH: {
            bool toggle = st->scene_id == COMP_SWITCH;
            demo_text(ctx, x, 60, toggle ? "Editor preferences" : "Email notifications", 18, ink);
            static const char *const options[] = {"Direct mentions", "New comments", "Weekly digest"};
            static const char *const settings[] = {"Save automatically", "Show line numbers", "Wrap long lines"};
            for (unsigned i = 0; i < 3; ++i) {
                bool *state = i ? &st->extra_options[i - 1] : toggle ? &st->switch_on : &st->checked;
                float y = 100 + 54 * (float)i;
                gpui_rect_f_t b = {x, y, length, 44};
                if (i)
                    demo_rect(ctx, (gpui_rect_f_t){x, y - 5, length, 1}, 0, th->border_subtle);
                if (toggle ? gpui_kit_switch(ctx, 1003ULL + i, b, settings[i], state)
                           : gpui_kit_checkbox(ctx, 1002ULL + i, b, options[i], state))
                    st->click_count++;
            }
            break;
        }
        case COMP_SLIDER: {
            demo_text(ctx, x, 62, "Audio level", 18, ink);
            (void)gpui_kit_slider(ctx, 1004ULL, (gpui_rect_f_t){x, 187, length, 32}, st->slider_min, st->slider_max,
                                  &st->slider_val);
            float frac = (st->slider_val - st->slider_min) / (st->slider_max - st->slider_min);
            unsigned bars = (unsigned)(length / 6);
            for (unsigned i = 0; i < bars; ++i) {
                float height = 8 + (float)((i * 37U + i * i * 7U) % 54U);
                demo_rect(ctx, (gpui_rect_f_t){x + 6 * (float)i, 139 - floorf(height / 2), 3, height}, 1,
                          (float)i < frac * (float)bars ? th->border_focus : th->bg_hover);
            }
            char buf[48];
            snprintf(buf, sizeof(buf), "%.0f", (double)st->slider_val);
            gpui_kit_badge(ctx, (gpui_rect_f_t){x + length - 50, 60, 50, 26}, buf, th->bg_elevated, ink);
            demo_text(ctx, x, 234, "Quiet", 12, muted);
            demo_text(ctx, x + length - 30, 234, "Loud", 12, muted);
            break;
        }
        case COMP_PROGRESS: {
            demo_text(ctx, x, 62, "Import files", 18, ink);
            char buf[64];
            snprintf(buf, sizeof(buf), "%.0f%%", (double)st->progress_frac * 100);
            gpui_kit_badge(ctx, (gpui_rect_f_t){x + length - 60, 60, 60, 26}, buf, th->bg_elevated, ink);
            demo_text(ctx, x, 128, "Design assets.zip", 14, ink);
            gpui_kit_progress(ctx, 1006ULL, (gpui_rect_f_t){x, 162, length, 9}, st->progress_frac);
            snprintf(buf, sizeof(buf), "%.1f of 128 MB", (double)st->progress_frac * 128);
            demo_text(ctx, x, 190, buf, 13, muted);
            demo_text(ctx, x, 236, st->progress_frac >= 1 ? "Import complete" : "Importing to workspace...", 13,
                      muted);
            break;
        }
        case COMP_BADGE: {
            static const char *const names[] = {"Production", "Preview", "Staging", "Local"};
            static const char *const states[] = {"Ready", "Building", "Queued", "Failed"};
            const uint32_t tones[] = {th->accent_success, th->accent_primary, th->accent_warning, th->accent_danger};
            const uint32_t lights[] = {gpui_rgba8(112, 229, 181, 255), gpui_rgba8(187, 176, 255, 255),
                                       gpui_rgba8(255, 206, 110, 255), gpui_rgba8(255, 144, 158, 255)};
            const uint32_t darks[] = {gpui_rgba8(9, 101, 68, 255), gpui_rgba8(76, 55, 169, 255),
                                      gpui_rgba8(129, 75, 5, 255), gpui_rgba8(169, 32, 52, 255)};
            demo_text(ctx, x, 59, "Deployments", 18, ink);
            for (unsigned i = 0; i < 4; ++i) {
                float y = 100 + 42 * (float)i;
                if (i)
                    demo_rect(ctx, (gpui_rect_f_t){x, y - 8, length, 1}, 0, th->border_subtle);
                uint32_t fg = st->dark_mode ? lights[i] : darks[i];
                demo_rect(ctx, (gpui_rect_f_t){x, y + 9, 8, 8}, 4, fg);
                demo_text(ctx, x + 20, y + 4, names[i], 14, ink);
                gpui_kit_badge(ctx, (gpui_rect_f_t){x + length - 82, y, 82, 26}, states[i],
                               (tones[i] & 0xffffffU) | (st->dark_mode ? 0x38000000U : 0x1b000000U), fg);
            }
            break;
        }
        case COMP_TABS: {
            static const char *const labels[] = {"Work", "Files", "Team", "Log"};
            (void)gpui_kit_tabs(ctx, 1010ULL, (gpui_rect_f_t){x, 58, length, 38}, labels, 4U, &st->active_tab);
            unsigned k = st->active_tab % 4U;
            demo_text(ctx, x, 122, tab_text[k][0], 16, ink);
            for (unsigned i = 0; i < 2; ++i) {
                float y = 169 + 44 * (float)i;
                demo_rect(ctx, (gpui_rect_f_t){x, y, 26, 26}, 7, th->bg_elevated);
                demo_text(ctx, x + 9, y + 4, i ? "2" : "1", 13, muted);
                demo_text(ctx, x + 38, y + 4, tab_text[k][i + 1U], 14, ink);
            }
            break;
        }
        case COMP_ACCORDION: {
            demo_text(ctx, x, 60, "Workspace help", 18, ink);
            static const char *const questions[] = {"How do I invite people?", "Can I undo an edit?"};
            float y = 98;
            for (unsigned i = 0; i < 2; ++i) {
                bool *open = i ? &st->undo_expanded : &st->accordion_open;
                (void)gpui_kit_accordion_header(ctx, ACCORDION_FIRST_ID + i, (gpui_rect_f_t){x, y, length, 40}, questions[i],
                                                open);
                if (*open)
                    demo_text(ctx, x + 8, y + 49, accordion_answers[i], 13, muted);
                y += *open ? 84 : 48;
            }
            break;
        }
        case COMP_DIALOG: {
            if (!st->dialog_open) {
                demo_panel(ctx, (gpui_rect_f_t){x - 20, 58, width, 204});
                demo_text(ctx, x, 85, "Project settings", 18, ink);
                demo_text(ctx, x, 121, "Move this project to the archive.", 13, muted);
                if (gpui_kit_button(ctx, DIALOG_OPENER, (gpui_rect_f_t){x, 182, 162, 40}, "Archive project",
                                    GPUI_BTN_SECONDARY, false)) set_preview_dialog(st, true);
            } else {
                gpui_rect_f_t mb = {x - 20, 74, width, 172};
                gpui_kit_dialog_overlay(ctx, DIALOG_CARD, (gpui_rect_f_t){0, 0, w, h}, mb, "Archive project?",
                                        dialog_explanation);
                bool cancel = gpui_kit_button(ctx, DIALOG_CANCEL, (gpui_rect_f_t){x + length - 180, 190, 84, 36}, "Cancel",
                                              GPUI_BTN_SECONDARY, false);
                bool archive = gpui_kit_button(ctx, DIALOG_CONFIRM, (gpui_rect_f_t){x + length - 88, 190, 88, 36}, "Archive",
                                               GPUI_BTN_PRIMARY, false);
                for (uint32_t i = 1; i < st->a11y.count; ++i) st->a11y.nodes[i].parent_id = DIALOG_CARD;
                if (cancel || archive) set_preview_dialog(st, false);
            }
            break;
        }
        case COMP_TOAST: {
            gpui_kit_toast(ctx, (gpui_rect_f_t){x - 20, 58, width, 56}, "Changes saved", th->accent_success);
            gpui_kit_toast(ctx, (gpui_rect_f_t){x - 20, 132, width, 56}, "New version available", th->accent_primary);
            gpui_kit_toast(ctx, (gpui_rect_f_t){x - 20, 206, width, 56}, "Could not sync files", th->accent_danger);
            break;
        }
        case COMP_VLIST: {
            gpui_virtual_list_t *list = &st->vlist_1m;
            list->viewport_height = h > 104 ? h - 104 : 1;
            gpui_vlist_scroll_by(list, 0.0);
            gpui_visible_range_t vr = gpui_vlist_visible_range(list);
            demo_text(ctx, 40, 36, "Build activity", 18, th->text_primary);
            if (w >= 360)
                demo_text(ctx, w - 169, 40, "1,000,000 events", 13, th->text_secondary);
            const char *events[] = {"Compiled shaders",  "Linked application",  "Ran unit tests",
                                    "Built web package", "Published artifacts", "Updated index"};
            const char *jobs[] = {"Renderer", "Desktop", "Core", "Web", "Release", "Search"};
            gpui_scene_t *scene = gpui_window_scene(win);
            gpui_rect_f_t viewport = {36, 68, w - 84, list->viewport_height};
            if (viewport.w <= 0 || viewport.y >= h) break;
            gpui_a11y_node_t root = {
                .id = VLIST_ID, .role = GPUI_A11Y_LIST, .label = "Build activity",
                .focused = gpui_window_focused_id(win) == VLIST_ID, .bounds = viewport,
            };
            if (root.focused) {
                gpui_quad_t ring = {
                    .bounds = {34, 66, viewport.w + 4, viewport.h + 4},
                    .border_width = 2, .border_rgba = th->border_focus, .corner_radius = 5,
                };
                (void)gpui_scene_push_quad(scene, &ring);
            }
            if (gpui_scene_push_clip(scene, viewport) == GPUI_OK) {
                /* The 1600px canvas limit permits at most 64 visible rows. Even
                 * including both overscan margins this fits the 128-node tree. */
                bool publish = vr.end_index - vr.start_index + 1U <= ctx->a11y->capacity - ctx->a11y->count &&
                               gpui_a11y_push(ctx->a11y, &root) == GPUI_OK;
                st->painted_list_offset = list->scroll_offset;
                st->painted_first = st->painted_end = 0;
                for (size_t i = vr.start_index; i < vr.end_index; ++i) {
                    /* Subtract before converting to float to retain subpixel
                     * scrolling beyond the 2^24 pixel boundary. */
                    double top = (double)i * VLIST_ROW_HEIGHT - list->scroll_offset;
                    double bottom = top + VLIST_ROW_HEIGHT;
                    float y = viewport.y + (float)top;
                    const float rh = (float)VLIST_ROW_HEIGHT;
                    /* Round both endpoints in framebuffer coordinates before
                     * deciding whether the clipped row has representable height. */
                    float start = fmaxf(viewport.y, y);
                    float end = fminf(viewport.y + viewport.h, viewport.y + (float)bottom);
                    if (publish && end > start) {
                        gpui_a11y_node_t row = {
                            .id = (VLIST_ID << 32U) | (uint64_t)i, .parent_id = VLIST_ID,
                            .role = GPUI_A11Y_LIST_ITEM, .value_num = (float)i,
                            .bounds = {viewport.x, start, viewport.w, end - start},
                        };
                        snprintf(row.label, sizeof(row.label), "#%07zu %s", i + 1U,
                                 w < 360 ? jobs[i % 6U] : events[i % 6U]);
                        if (st->painted_end == 0) st->painted_first = i;
                        st->painted_end = i + 1U;
                        (void)gpui_a11y_push(ctx->a11y, &row);
                    }
                    if (i % 2U == 0U)
                        demo_rect(ctx, (gpui_rect_f_t){36, y, w - 84, rh}, 3, th->bg_elevated);
                    char label[32];
                    snprintf(label, sizeof(label), "#%07zu", i + 1U);
                    demo_text(ctx, 46, y + 5, label, 13, th->text_secondary);
                    float event_x = w < 360 ? 127 : 166;
                    demo_rect(ctx, (gpui_rect_f_t){event_x - 15, y + 9, 6, 6}, 3, th->accent_success);
                    demo_text(ctx, event_x, y + 5, w < 360 ? jobs[i % 6U] : events[i % 6U], 13, th->text_primary);
                    if (w >= 610)
                        demo_text(ctx, 410, y + 5, jobs[i % 6U], 13, th->text_secondary);
                    if (w >= 440) {
                        snprintf(label, sizeof(label), "%zu ms", 24U + i * 79U % 637U);
                        demo_text(ctx, w - 114, y + 5, label, 13, th->text_secondary);
                    }
                }
                gpui_scene_pop_clip(scene);
            }
            float fraction = (float)(list->scroll_offset / gpui_fenwick_total(&list->heights));
            demo_rect(ctx, (gpui_rect_f_t){w - 40, 68, 4, list->viewport_height}, 2, th->bg_elevated);
            demo_rect(ctx, (gpui_rect_f_t){w - 40, 68 + fraction * (list->viewport_height - 24), 4, 24}, 2,
                      th->border_focus);
            break;
        }
        case COMP_TABLE: {
            demo_text(ctx, 40, 36, "System inventory", 18, th->text_primary);
            if (w >= 380)
                demo_text(ctx, w - 153, 40, "100,000 rows", 13, th->text_secondary);
            paint_inventory(st, ctx, (gpui_rect_f_t){36, 68, w - 72, h - 102}, w);
            break;
        }
        case COMP_EDITOR: {
            demo_rect(ctx, (gpui_rect_f_t){42, 41, 8, 8}, 4, th->accent_primary);
            demo_text(ctx, 61, 37, "render.c", 16, th->text_primary);
            if (w >= 360)
                demo_text(ctx, w - 170, 39, "C23     /     UTF-8", 13, th->text_secondary);
            gpui_editor_paint(ctx, &st->editor, (gpui_rect_f_t){36, 66, w - 72, h - 136});
            char info[64];
            snprintf(info, sizeof(info),
                     w < 400 ? "%zu lines  /  Byte %zu" : "%zu lines     /     Cursor at byte %zu",
                     gpui_piece_table_line_count(st->editor.doc), st->editor.cursor_offset);
            demo_text(ctx, 42, h - 54, info, 13, th->text_secondary);
            break;
        }
        case COMP_DOCK: {
            gpui_dock_tree_t dock = st->dock;
            gpui_dock_node_t *root = &dock.nodes[dock.root];
            /* Reserve room for both pane titles and their contents. */
            float minimum = 92 / (w - 72);
            root->ratio = st->dock_ratio;
            if (root->ratio < minimum)
                root->ratio = minimum;
            if (root->ratio > 1 - minimum)
                root->ratio = 1 - minimum;
            gpui_dock_node_t *files = &dock.nodes[root->first_child];
            gpui_dock_node_t *chart = &dock.nodes[root->second_child];
            memcpy(files->title, "Reports", sizeof("Reports"));
            memcpy(chart->title, "Sessions", sizeof("Sessions"));
            gpui_dock_layout(&dock, (gpui_rect_f_t){34, 36, w - 68, h - 72});
            gpui_dock_paint(ctx, &dock);
            const char *sections[] = {"Overview", "Sources", "Devices", "Regions", "Retention"};
            gpui_rect_f_t left = files->computed_rect;
            for (unsigned i = 0; i < 5; ++i) {
                float y = left.y + 38 + 39 * (float)i;
                if (i == 0)
                    demo_rect(ctx, (gpui_rect_f_t){left.x + 6, y, left.w - 12, 32}, 5, th->bg_hover);
                demo_text(ctx, left.x + 13, y + 9, sections[i], 13, i ? th->text_secondary : th->border_focus);
            }
            gpui_rect_f_t right = chart->computed_rect;
            demo_text(ctx, right.x + 12, 87, "12,840", 18, th->text_primary);
            if (right.w > 210)
                demo_text(ctx, right.x + 92, 91, "Last 14 days", 13, th->text_secondary);
            float step = (right.w - 24) / 14;
            const float bars[] = {38, 58, 46, 71, 60, 94, 86, 78, 100, 116, 81, 93, 110, 132};
            for (unsigned i = 0; i < 14; ++i) {
                demo_rect(ctx,
                          (gpui_rect_f_t){right.x + 12 + (float)i * step, h - 60 - bars[i], step * 0.72f, bars[i]}, 2,
                          i < 7 ? th->bg_active : th->accent_primary);
            }
            break;
        }
        case COMP_LAYOUT: {
            float gap = st->layout_gap;
            bool stacked = w < 630;
            gpui_layout_engine_t *layout = gpui_window_layout(win);
            gpui_layout_clear(layout);
            gpui_layout_style_t grid = gpui_layout_style_default();
            grid.display = GPUI_DISPLAY_GRID;
            grid.grid_cols = stacked ? 2 : 4;
            grid.gap_x = gap;
            grid.gap_y = 10;
            gpui_layout_id_t root, cells[4];
            gpui_layout_style_t leaf = gpui_layout_style_default();
            if (gpui_layout_add_node(layout, GPUI_LAYOUT_INVALID, &grid, &root) != GPUI_OK)
                return;
            for (unsigned i = 0; i < 4; ++i) {
                if (gpui_layout_add_node(layout, root, &leaf, &cells[i]) != GPUI_OK)
                    return;
            }
            if (gpui_layout_compute(layout, root, w - 80, stacked ? 146 : 143) != GPUI_OK)
                return;
            float bw = gpui_layout_get_rect(layout, cells[0]).w;
            char info[48];
            snprintf(info, sizeof(info), "Column gap    %.1f px", (double)gap);
            demo_text(ctx, 40, 34, stacked ? "Two equal columns" : "Four equal columns", 18, th->text_primary);
            demo_text(ctx, stacked ? 40 : w - 204, stacked ? 59 : 38, info, 13, th->text_secondary);
            snprintf(info, sizeof(info), "%.1f px", (double)bw);
            for (uint32_t i = 0; i < 4; ++i) {
                gpui_rect_f_t cell = gpui_layout_get_rect(layout, cells[i]);
                float left = 40 + cell.x;
                float top = 88 + cell.y;
                demo_rect(ctx, (gpui_rect_f_t){left, top, bw, stacked ? 68 : 143}, 6, th->bg_elevated);
                demo_rect(ctx, (gpui_rect_f_t){left, top, bw, 4}, 2, th->accent_primary);
                char label[24];
                snprintf(label, sizeof(label), stacked ? "Item %u" : "Column %u", i + 1U);
                float pad = stacked ? 8 : 16;
                demo_text(ctx, left + pad, top + (stacked ? 12 : 27), label, 13, th->text_secondary);
                demo_text(ctx, left + pad, top + (stacked ? 37 : 86), info, stacked ? 13 : 18, th->text_primary);
            }
            demo_rect(ctx, (gpui_rect_f_t){40, 252, w - 80, 1}, 0, th->border_subtle);
            snprintf(info, sizeof(info), "Available width    %.1f px", (double)w - 80);
            demo_text(ctx, 40, 266, info, 13, th->text_secondary);
            break;
        }
        case COMP_TEXT: {
            demo_text(ctx, 40, 38, "Type specimen", 18, th->text_primary);
            if (w >= 440)
                demo_text(ctx, w - 213, 42, "Embedded UI font", 13, th->text_secondary);
            const float sizes[] = {18, 16, 14, 13, 12};
            const char *samples[] = {
                "The quick brown fox jumps over the lazy dog.", "İstanbul'da güneşli bir öğleden sonra.",
                "Nn Oo Pp Qq Rr Ss Tt Uu Vv Ww Xx Yy Zz", "0123456789     $45.90     67%     09:41 AM",
                "File / Edit / View      [Ctrl + K]      @workspace"};
            const char *short_samples[] = {"Quick brown fox", "Güneşli bir gün", "Çç Ğğ İı Öö Şş Üü", "$45.90    67%",
                                           "File / Edit / View"};
            for (unsigned i = 0; i < 5; ++i) {
                float y = 76 + 43 * (float)i;
                demo_rect(ctx, (gpui_rect_f_t){40, y, w - 80, 1}, 0, th->border_subtle);
                char size[16];
                snprintf(size, sizeof(size), "%u px", (unsigned)sizes[i]);
                demo_text(ctx, 40, y + 14, size, 13, th->text_secondary);
                demo_text(ctx, w < 590 ? 94 : 144, y + 12, w < 590 ? short_samples[i] : samples[i], sizes[i],
                          th->text_primary);
            }
            break;
        }
        case COMP_REACTIVE: {
            demo_text(ctx, 40, 40, "Order summary", 18, th->text_primary);
            bool compact = w < 590;
            gpui_rect_f_t action =
                compact ? (gpui_rect_f_t){34, 238, w - 68, 38} : (gpui_rect_f_t){w - 192, 33, 152, 36};
            if (gpui_kit_button(ctx, 1040ULL, action, "Add one item", GPUI_BTN_PRIMARY, false)) {
                if (st->reactive_val < 200U)
                    ++st->reactive_val;
            }
            if (st->order_total / 2U != st->reactive_val) {
                gpui_reactive_graph_t *graph = gpui_app_reactive(st->app);
                (void)gpui_reactive_mark_dirty(graph, st->quantity_node);
                (void)gpui_reactive_flush(graph);
            }
            const char *names[] = {"Quantity", "Unit price", "Order total"};
            char quantity[24], total[32];
            snprintf(quantity, sizeof(quantity), "%u", st->reactive_val);
            snprintf(total, sizeof(total), "$%llu.00", (unsigned long long)st->order_total);
            const char *values[] = {quantity, "$2.00", total};
            float tile = (w - 116) / 3;
            for (unsigned i = 0; i < 3; ++i) {
                if (compact) {
                    float y = 78 + (float)i * 48;
                    demo_rect(ctx, (gpui_rect_f_t){34, y, w - 68, 42}, 6, th->bg_elevated);
                    demo_text(ctx, 44, y + 14, names[i], 13, muted);
                    demo_text(ctx, 128, y + 14, values[i], 13, i == 2 ? th->border_focus : ink);
                    continue;
                }
                float left = 40 + (float)i * (tile + 18);
                demo_rect(ctx, (gpui_rect_f_t){left, 94, tile, 115}, 8, th->bg_elevated);
                demo_text(ctx, left + 18, 116, names[i], 14, th->text_secondary);
                demo_text(ctx, left + 18, 157, values[i], tile < 176 ? 16 : 18,
                          i == 2 ? th->border_focus : th->text_primary);
            }
            if (!compact)
                demo_text(ctx, 40, 244, "The total updates whenever the quantity changes.", 14, th->text_secondary);
            break;
        }
        case COMP_THEME: {
            bool compact = w < 400;
            demo_text(ctx, compact ? 30 : 40, 40, compact ? "Palette" : "Color palette", 18, th->text_primary);
            (void)gpui_kit_switch(ctx, 1050ULL, (gpui_rect_f_t){w - 162, 35, 136, 28}, "Dark mode", &st->dark_mode);
            const uint32_t colors[] = {th->accent_primary, th->accent_success, th->accent_warning, th->accent_danger,
                                       th->bg_canvas,      th->bg_elevated,    th->border_subtle,  th->text_primary};
            const char *labels[] = {"Primary", "Success",  "Warning", "Danger",
                                    "Canvas",  "Elevated", "Border",  "Text"};
            float step = (w - 64) / 4;
            for (unsigned i = 0; i < 8; ++i) {
                if (compact) {
                    float col = 30 + (float)(i % 2U) * ((w - 60) / 2);
                    float row = 83 + (float)(i / 2U) * 53;
                    demo_rect(ctx, (gpui_rect_f_t){col, row, 26, 35}, 5, colors[i]);
                    demo_text(ctx, col + 34, row + 10, labels[i], 13, ink);
                    continue;
                }
                float left = 40 + (float)(i % 4U) * step;
                float y = i < 4 ? 86 : 192;
                uint32_t color = colors[i];
                char code[16];
                snprintf(code, sizeof(code), "#%02X%02X%02X", color & 255U, (color >> 8U) & 255U,
                         (color >> 16U) & 255U);
                demo_rect(ctx, (gpui_rect_f_t){left, y, step - 16, 55}, 7, color);
                demo_text(ctx, left, y + 65, labels[i], 13, th->text_primary);
                if (step >= 162)
                    demo_text(ctx, left + 85, y + 65, code, 12, th->text_secondary);
            }
            break;
        }
        case COMP_A11Y: {
            bool compact = w < 650;
            demo_text(ctx, 38, compact ? 34 : 45, "Notification settings", 18, th->text_primary);
            (void)gpui_kit_checkbox(ctx, 1061ULL, (gpui_rect_f_t){38, compact ? 67 : 110, 200, 28}, "Weekly summary",
                                    &st->checked);
            if (gpui_kit_button(ctx, 1060ULL, (gpui_rect_f_t){38, compact ? 107 : 171, 174, 38}, "Save settings",
                                GPUI_BTN_PRIMARY, false)) {
                st->click_count += 1U;
            }
            if (compact) {
                demo_rect(ctx, (gpui_rect_f_t){30, 164, w - 60, 122}, 8, th->bg_canvas);
                demo_text(ctx, 42, 178, "Accessibility tree", 14, ink);
                for (uint32_t i = 0; i < st->a11y.count && i < 2U; ++i) {
                    const gpui_a11y_node_t *node = &st->a11y.nodes[i];
                    bool check = node->role == GPUI_A11Y_CHECKBOX;
                    const char *state =
                        check ? (node->checked ? "Checked" : "Unchecked") : (node->focused ? "Focused" : "Ready");
                    float y = 211 + 34 * (float)i;
                    demo_text(ctx, 42, y, check ? "Checkbox" : "Button", 13, muted);
                    demo_text(ctx, 143, y, state, 13, th->border_focus);
                }
                break;
            }
            char info[48];
            snprintf(info, sizeof(info), "Save actions    %u", st->click_count);
            demo_text(ctx, 44, 241, info, 13, th->text_secondary);
            demo_rect(ctx, (gpui_rect_f_t){322, 36, w - 358, h - 72}, 8, th->bg_canvas);
            demo_text(ctx, 346, 56, "Accessibility tree", 16, th->text_primary);
            for (uint32_t i = 0; i < st->a11y.count && i < 2U; ++i) {
                const gpui_a11y_node_t *node = &st->a11y.nodes[i];
                float y = 102 + 84 * (float)i;
                demo_text(ctx, 346, y, node->role == GPUI_A11Y_CHECKBOX ? "Checkbox" : "Button", 13,
                          th->text_secondary);
                demo_text(ctx, 346, y + 25, node->label, 14, th->text_primary);
                if (node->role == GPUI_A11Y_CHECKBOX)
                    demo_text(ctx, w - 154, y + 25, node->checked ? "Checked" : "Unchecked", 13, th->border_focus);
                if (node->focused)
                    demo_text(ctx, w - 154, y, "Focused", 13, th->border_focus);
            }
            break;
        }
        case COMP_ANIM_LAB: {
#if defined(GPUI_HAS_GSAP) && GPUI_HAS_GSAP
            const char *engine = "GSAP-C";
#else
            const char *engine = "Built-in spring";
#endif
            demo_text(ctx, 40, 36, "Motion preview", 18, th->text_primary);
            if (w >= 390)
                demo_text(ctx, w - 180, 40, engine, 14, th->text_secondary);
            demo_rect(ctx, (gpui_rect_f_t){40, 76, w - 80, 90}, 8, th->bg_canvas);
            float travel = w - 168;
            demo_rect(ctx, (gpui_rect_f_t){84, 120, travel, 2}, 1, th->border_subtle);
            for (unsigned i = 0; i <= 12; ++i) {
                float left = 84 + travel * (float)i / 12;
                demo_rect(ctx, (gpui_rect_f_t){left - 3, 118, 6, 6}, 3, th->text_muted);
            }
            /* Project the animation's 32..420 coordinate space onto the track. */
            float progress = (float)((st->anim_box_x - 32.0) / 388.0);
            float opacity = (float)st->anim_box_opacity;
            if (opacity < 0)
                opacity = 0;
            if (opacity > 1)
                opacity = 1;
            uint32_t color = (th->accent_primary & 0x00FFFFFFU) | ((uint32_t)(opacity * 255 + 0.5f) << 24U);
            demo_rect(ctx, (gpui_rect_f_t){61 + travel * progress, 98, 46, 46}, 12, color);
            char info[64];
            snprintf(info, sizeof(info), "Position    %.1f px", st->anim_box_x);
            demo_text(ctx, 40, w < 450 ? 182 : 195, info, 14, th->text_primary);
#if defined(GPUI_HAS_GSAP) && GPUI_HAS_GSAP
            snprintf(info, sizeof(info), "Duration    %.2f s", st->anim_duration);
            demo_text(ctx, w < 450 ? 40 : 242, w < 450 ? 211 : 195, info, 14, th->text_secondary);
            snprintf(info, sizeof(info), "Callbacks    %u", st->anim_events_fired);
            if (w >= 600)
                demo_text(ctx, w - 192, 195, info, 14, th->text_secondary);
#else
            demo_text(ctx, w < 450 ? 40 : 242, w < 450 ? 211 : 195,
                      st->anim_fallback_spring.settled ? "At rest" : "Moving", 14, th->text_secondary);
#endif
            break;
        }
        default:
            break;
    }
}

static void web_render_cb(gpui_window_t *win, void *user_ctx) {
    web_instance_t *st = (web_instance_t *)user_ctx;
    if (st->scene_id == SCENE_DASHBOARD) {
        st->dash.dark_mode = st->dark_mode;
        st->dash.ptr_x = st->ptr_clicked ? st->click_x : st->ptr_x;
        st->dash.ptr_y = st->ptr_clicked ? st->click_y : st->ptr_y;
        st->dash.ptr_down = st->ptr_down;
        st->dash.ptr_clicked = st->ptr_clicked;
        gpui_dash_render(win, &st->dash);
        st->dark_mode = st->dash.dark_mode;
        st->reduced_motion = st->dash.reduced_motion;
        return;
    }

    const gpui_theme_t *th = st->dark_mode ? &st->theme_dark : &st->theme_light;
    gpui_a11y_begin_frame(&st->a11y);

    uint32_t w = 800U, h = 500U;
    float scale = 1.0f;
    gpui_window_get_size(win, &w, &h, &scale);

    gpui_widget_ctx_t ctx = {
        .win = win,
        .theme = th,
        .a11y = &st->a11y,
        .pointer_x = st->ptr_clicked ? st->click_x : st->ptr_x,
        .pointer_y = st->ptr_clicked ? st->click_y : st->ptr_y,
        .pointer_down = st->ptr_down,
        .pointer_just_clicked = st->ptr_clicked,
    };

    if (st->scene_id >= SCENE_COMP_BASE) {
        paint_single_component(st, &ctx, (float)w, (float)h);
        return;
    }

    if (st->scene_id == SCENE_EDITOR) {
        gpui_editor_paint(&ctx, &st->editor, (gpui_rect_f_t){16.0f, 16.0f, (float)w - 32.0f, (float)h - 32.0f});
        return;
    }
    if (st->scene_id == SCENE_VLIST_TABLE) {
        paint_inventory(st, &ctx, (gpui_rect_f_t){16, 16, (float)w - 32, (float)h - 32}, (float)w);
        return;
    }
    if (st->scene_id == SCENE_DOCK) {
        st->dock.nodes[0].ratio = st->dock_ratio;
        gpui_dock_layout(&st->dock, (gpui_rect_f_t){16.0f, 16.0f, (float)w - 32.0f, (float)h - 32.0f});
        gpui_dock_paint(&ctx, &st->dock);
        return;
    }
    if (st->scene_id == SCENE_DIAGNOSTICS) {
        gpui_quad_t panel = {
            .bounds = {16.0f, 16.0f, (float)w - 32.0f, (float)h - 32.0f},
            .bg_rgba = th->bg_surface,
            .border_rgba = th->border_subtle,
            .border_width = 1.0f,
            .corner_radius = th->radius_md,
        };
        (void)gpui_scene_push_quad(gpui_window_scene(win), &panel);
        gpui_render_stats_t rs = gpui_renderer_stats(gpui_window_renderer(win));
        char l1[96], l2[96], l3[96];
        snprintf(l1, sizeof(l1), "SIMD Kernel: %s | Draw Calls: %u | Tiles: %u",
                 gpui_simd_get()->level == GPUI_SIMD_LEVEL_WASM128 ? "WASM SIMD128" : "WASM Scalar",
                 rs.last_draw_calls, rs.last_tiles_drawn);
        snprintf(l2, sizeof(l2), "Steady-State Heap Allocs/Frame: %u | Idle Skips: %u",
                 (unsigned)st->last_frame_allocs, st->idle_skips);
        snprintf(l3, sizeof(l3), "Framebuffer Hash: 0x%08x | Resolution: %ux%u",
                 (unsigned)gpui_renderer_framebuffer_hash(gpui_window_renderer(win)), w, h);
        (void)gpui_window_paint_text(win, 32.0f, 40.0f, "GPUI-C Renderer Diagnostics", 27U, th->font_size_md, th->text_primary);
        (void)gpui_window_paint_text(win, 32.0f, 84.0f, l1, strlen(l1), th->font_size_sm, th->text_secondary);
        (void)gpui_window_paint_text(win, 32.0f, 114.0f, l2, strlen(l2), th->font_size_sm, th->text_secondary);
        (void)gpui_window_paint_text(win, 32.0f, 144.0f, l3, strlen(l3), th->font_size_sm, th->text_secondary);
        return;
    }

    /* Default SCENE_GALLERY: full interactive GPUI-Kit showcase */
    gpui_dock_layout(&st->dock, (gpui_rect_f_t){12.0f, 12.0f, (float)w - 24.0f, (float)h - 24.0f});
    gpui_dock_paint(&ctx, &st->dock);

    if (gpui_kit_button(&ctx, 10ULL, (gpui_rect_f_t){26.0f, 52.0f, 196.0f, 34.0f}, "Trigger Action", GPUI_BTN_PRIMARY, false)) {
        st->click_count += 1U;
    }
    if (gpui_kit_button(&ctx, 11ULL, (gpui_rect_f_t){26.0f, 94.0f, 196.0f, 32.0f}, "Reset Counter", GPUI_BTN_SECONDARY, false)) {
        st->click_count = 0U;
    }
    (void)gpui_kit_checkbox(&ctx, 12ULL, (gpui_rect_f_t){26.0f, 138.0f, 196.0f, 26.0f}, "CSR Tile Binning", &st->checked);
    (void)gpui_kit_switch(&ctx, 13ULL, (gpui_rect_f_t){26.0f, 174.0f, 196.0f, 26.0f}, "Dark Theme", &st->dark_mode);
    (void)gpui_kit_slider(&ctx, 14ULL, (gpui_rect_f_t){26.0f, 214.0f, 196.0f, 24.0f}, 0.0f, 100.0f, &st->slider_val);
    gpui_kit_progress(&ctx, 15ULL, (gpui_rect_f_t){26.0f, 248.0f, 196.0f, 10.0f}, st->slider_val / 100.0f);

    char stat_line[64];
    snprintf(stat_line, sizeof(stat_line), "Clicks: %u | Val: %.0f%%", st->click_count, (double)st->slider_val);
    (void)gpui_window_paint_text(win, 26.0f, 272.0f, stat_line, strlen(stat_line), th->font_size_sm, th->text_secondary);

    char alloc_line[64];
    snprintf(alloc_line, sizeof(alloc_line), "Heap/frame: %u allocs", (unsigned)st->last_frame_allocs);
    gpui_kit_badge(&ctx, (gpui_rect_f_t){26.0f, 302.0f, 196.0f, 26.0f}, alloc_line, th->accent_success, th->accent_primary_fg);

    const char *simd_tag = gpui_simd_get()->level == GPUI_SIMD_LEVEL_WASM128 ? "WASM SIMD128" : "WASM Scalar";
    gpui_kit_badge(&ctx, (gpui_rect_f_t){26.0f, 338.0f, 196.0f, 26.0f}, simd_tag, th->accent_primary, th->accent_primary_fg);
    gpui_kit_toast(&ctx, (gpui_rect_f_t){26.0f, (float)h - 68.0f, 196.0f, 40.0f}, "Live ISO C23 Engine", th->accent_primary);

    float rx = 256.0f;
    float rw = (float)w - rx - 24.0f;
    static const char *const kTabs[] = {"Code Editor", "100K Table", "Architecture"};
    (void)gpui_kit_tabs(&ctx, 20ULL, (gpui_rect_f_t){rx, 50.0f, rw, 34.0f}, kTabs, 3U, &st->active_tab);

    if (st->active_tab == 0U) {
        gpui_editor_paint(&ctx, &st->editor, (gpui_rect_f_t){rx, 94.0f, rw, (float)h - 120.0f});
    } else if (st->active_tab == 1U) {
        st->table.vlist.viewport_height = h > 152U ? (float)h - 152.0f : 1.0f;
        gpui_vlist_scroll_by(&st->table.vlist, 0.0);
        gpui_table_paint_chrome(&ctx, &st->table, (gpui_rect_f_t){rx, 94.0f, rw, (float)h - 120.0f});
    } else {
        (void)gpui_kit_accordion_header(&ctx, 30ULL, (gpui_rect_f_t){rx, 96.0f, rw, 34.0f}, "Zero-Runtime WASM Pipeline", &st->accordion_open);
        if (st->accordion_open) {
            static const char *const kLines[] = {
                "1. ISO C23 Core via CMake + clang-18 --target=wasm32",
                "2. Zero Node.js, Zero Emscripten, Zero npm packages",
                "3. Double-Buffered Frame Arena (0 steady-state allocs)",
                "4. 2-Pass CSR 64x64 Tile SIMD128 Software Renderer",
                "5. Multi-Instance Web ABI v2 + Idle-Frame Sleep",
                "6. TLA+/TLC + CBMC + AnTT Polyglot Verified Kernels",
            };
            float ly = 144.0f;
            for (size_t i = 0U; i < 6U; ++i) {
                (void)gpui_window_paint_text(win, rx + 12.0f, ly, kLines[i], strlen(kLines[i]), th->font_size_sm, th->text_primary);
                ly += 26.0f;
            }
        }
    }
}

/* =========================================================================
 * Multi-Instance Web ABI v2 Exports
 * ========================================================================= */
WASM_EXPORT uint32_t gpui_web_abi_version(void);
WASM_EXPORT uint32_t gpui_web_has_simd128(void);
WASM_EXPORT uint32_t gpui_web_create(uint32_t width, uint32_t height, float dpr);
WASM_EXPORT uint32_t gpui_web_create_scene(uint32_t width, uint32_t height, float dpr, uint32_t scene_id);
WASM_EXPORT uint32_t gpui_web_frame_count(uint32_t handle);
WASM_EXPORT void gpui_web_destroy(uint32_t handle);
WASM_EXPORT int32_t gpui_web_resize(uint32_t handle, uint32_t width, uint32_t height, float dpr);
WASM_EXPORT int32_t gpui_web_select_scene(uint32_t handle, uint32_t scene_id);
WASM_EXPORT int32_t gpui_web_pointer(uint32_t handle, float x, float y, uint32_t down, uint32_t clicked);
WASM_EXPORT int32_t gpui_web_wheel(uint32_t handle, float delta_y);
WASM_EXPORT int32_t gpui_web_key_char(uint32_t handle, uint32_t codepoint);
WASM_EXPORT int32_t gpui_web_set_prop_i32(uint32_t handle, uint32_t prop_id, int32_t val);
WASM_EXPORT int32_t gpui_web_set_prop_f32(uint32_t handle, uint32_t prop_id, float val);
WASM_EXPORT int32_t gpui_web_get_prop_i32(uint32_t handle, uint32_t prop_id);
WASM_EXPORT float gpui_web_get_prop_f32(uint32_t handle, uint32_t prop_id);
WASM_EXPORT int32_t gpui_web_action(uint32_t handle, uint32_t action_id);
WASM_EXPORT int32_t gpui_web_step(uint32_t handle, double now_ms);
WASM_EXPORT uint32_t gpui_web_fb_ptr(uint32_t handle);
WASM_EXPORT uint32_t gpui_web_fb_width(uint32_t handle);
WASM_EXPORT uint32_t gpui_web_fb_height(uint32_t handle);
WASM_EXPORT uint32_t gpui_web_fb_hash_lo(uint32_t handle);
WASM_EXPORT double gpui_web_last_frame_ms(uint32_t handle);
WASM_EXPORT uint32_t gpui_web_last_frame_allocs(uint32_t handle);
WASM_EXPORT uint32_t gpui_web_idle_skips(uint32_t handle);
WASM_EXPORT uint64_t gpui_web_a11y_id(uint32_t handle, uint32_t index);
WASM_EXPORT uint64_t gpui_web_a11y_parent_id(uint32_t handle, uint32_t index);
WASM_EXPORT int32_t gpui_web_list_scroll(uint32_t handle, uint64_t id, uint32_t mode, double arg);
WASM_EXPORT double gpui_web_list_info(uint32_t handle, uint32_t field);
WASM_EXPORT int32_t gpui_web_list_focus(uint32_t handle, uint64_t id, uint32_t focused);
WASM_EXPORT float gpui_web_a11y_value(uint32_t handle, uint32_t index);
WASM_EXPORT float gpui_web_a11y_bound(uint32_t handle, uint32_t index, uint32_t axis);
WASM_EXPORT uint32_t gpui_web_dialog_description_ptr(void);
WASM_EXPORT uint32_t gpui_web_accordion_answer_ptr(uint32_t index);
WASM_EXPORT int32_t gpui_web_set_expanded(uint32_t handle, uint64_t id, uint32_t expanded);
WASM_EXPORT int32_t gpui_web_accordion_batch(uint32_t handle, uint32_t touched, uint32_t odd, uint64_t last);
WASM_EXPORT int32_t gpui_web_focus(uint32_t handle, uint32_t scene, uint64_t id);
WASM_EXPORT int32_t gpui_web_activate(uint32_t handle, uint32_t scene, uint64_t id);
WASM_EXPORT uint32_t gpui_web_a11y_count(uint32_t handle);
WASM_EXPORT uint32_t gpui_web_a11y_role(uint32_t handle, uint32_t index);
WASM_EXPORT uint32_t gpui_web_tab_text_ptr(uint32_t index, uint32_t line);
WASM_EXPORT uint32_t gpui_web_a11y_label_ptr(uint32_t handle, uint32_t index);
WASM_EXPORT uint32_t gpui_web_a11y_flags(uint32_t handle, uint32_t index);
WASM_EXPORT int32_t gpui_web_run_parity_trace(uint32_t handle);
WASM_EXPORT uint32_t gpui_web_parity_trace_len(uint32_t handle);
WASM_EXPORT double gpui_web_parity_sidebar_w(uint32_t handle, uint32_t idx);
WASM_EXPORT double gpui_web_parity_dialog_op(uint32_t handle, uint32_t idx);
WASM_EXPORT double gpui_web_parity_bar0(uint32_t handle, uint32_t idx);
WASM_EXPORT uint32_t gpui_web_parity_fb_hash_lo(uint32_t handle);
WASM_EXPORT double gpui_wasm_bench_blend_us(uint32_t pixels, uint32_t use_simd);
WASM_EXPORT double gpui_wasm_bench_layout_us(uint32_t groups, uint32_t leaves_per_group);
WASM_EXPORT double gpui_wasm_bench_vlist_us(uint32_t items);
WASM_EXPORT int32_t gpui_wasm_self_test(void);

#if defined(GPUI_HAS_GSAP) && GPUI_HAS_GSAP
/* Exported ONLY when GPUI_ENABLE_GSAP=ON so disabled builds have ZERO gsap symbols */
WASM_EXPORT uint32_t gpui_web_gsap_enabled(void);
WASM_EXPORT uint32_t gpui_web_gsap_live_bindings(uint32_t handle);
WASM_EXPORT uint32_t gpui_web_gsap_active_tweens(uint32_t handle);
WASM_EXPORT uint32_t gpui_web_gsap_recycled_bindings(uint32_t handle);
WASM_EXPORT uint32_t gpui_web_gsap_enabled(void) { return 1U; }
WASM_EXPORT uint32_t gpui_web_gsap_live_bindings(uint32_t handle) {
    web_instance_t *st = lookup_inst(handle);
    return (st != nullptr && st->dash.gsap != nullptr) ? gpui_gsap_stats(st->dash.gsap).live_bindings : 0U;
}
WASM_EXPORT uint32_t gpui_web_gsap_active_tweens(uint32_t handle) {
    web_instance_t *st = lookup_inst(handle);
    return (st != nullptr && st->dash.gsap != nullptr) ? gpui_gsap_stats(st->dash.gsap).active_tweens : 0U;
}
WASM_EXPORT uint32_t gpui_web_gsap_recycled_bindings(uint32_t handle) {
    web_instance_t *st = lookup_inst(handle);
    return (st != nullptr && st->dash.gsap != nullptr) ? gpui_gsap_stats(st->dash.gsap).recycled_bindings : 0U;
}
#endif

WASM_EXPORT uint32_t gpui_web_abi_version(void) { return GPUI_WEB_ABI_VERSION; }
WASM_EXPORT uint32_t gpui_web_has_simd128(void) {
    return gpui_simd_get()->level == GPUI_SIMD_LEVEL_WASM128 ? 1U : 0U;
}

static void destroy_inst_fields(web_instance_t *st) {
    gpui_dash_destroy(&st->dash);
    gpui_editor_destroy(&st->editor);
    /* The paint-only table borrows its columns and owns only the list. */
    gpui_vlist_destroy(&st->table.vlist);
    gpui_vlist_destroy(&st->vlist_1m);
    gpui_a11y_destroy(&st->a11y);
    if (st->win != nullptr) { gpui_window_destroy(st->win); }
    if (st->app != nullptr) { gpui_app_destroy(st->app); }
    if (st->dbg != nullptr) { gpui_debug_allocator_destroy(st->dbg); }
    uint32_t gen = st->generation;
    memset(st, 0, sizeof(*st));
    st->generation = gen;
}

static uint32_t create_instance(uint32_t width, uint32_t height, float dpr, bool explicit_scene, uint32_t scene_id) {
    if (width < 240U) { width = 800U; }
    if (height < 160U) { height = 500U; }
    if (width > 2560U) { width = 2560U; }
    if (height > 1600U) { height = 1600U; }
    if (!(dpr > 0.0f && dpr <= 4.0f)) { dpr = 1.0f; }

    uint32_t slot = GPUI_WEB_MAX_INSTANCES;
    for (uint32_t i = 0U; i < GPUI_WEB_MAX_INSTANCES; ++i) {
        if (!g_instances[i].in_use && g_instances[i].generation < UINT16_MAX) { slot = i; break; }
    }
    if (slot == GPUI_WEB_MAX_INSTANCES) { return 0U; }

    web_instance_t *st = &g_instances[slot];
    uint32_t next_gen = st->generation + 1U;
    /* Retire exhausted slots instead of issuing a stale 16-bit generation. */
    memset(st, 0, sizeof(*st));
    st->generation = next_gen;

    st->dbg = gpui_debug_allocator_create(0U);
    if (st->dbg == nullptr) { return 0U; }
    gpui_allocator_t alloc = gpui_debug_allocator_as_base(st->dbg);

    gpui_app_config_t cfg = gpui_app_config_default();
    cfg.worker_threads = 1U;
    cfg.frame_arena_reserve_bytes = 2U * 1024U * 1024U;
    cfg.max_entities = 2048U;
    cfg.max_layout_nodes = 4096U;
    cfg.preferred_backend = GPUI_BACKEND_SOFTWARE_SIMD;
    cfg.allocator = alloc;

    st->app = gpui_app_create(&cfg);
    if (st->app == nullptr) { destroy_inst_fields(st); return 0U; }

    gpui_reactive_graph_t *graph = gpui_app_reactive(st->app);
    gpui_node_id_t total;
    if (gpui_reactive_add_node(graph, nullptr, nullptr, &st->quantity_node) != GPUI_OK ||
        gpui_reactive_add_node(graph, update_total, st, &total) != GPUI_OK ||
        gpui_reactive_add_edge(graph, st->quantity_node, total) != GPUI_OK) {
        destroy_inst_fields(st);
        return 0U;
    }

    gpui_window_desc_t wd = {
        .title = "GPUI-C Web",
        .width = width,
        .height = height,
        .scale_factor = dpr,
        .target_hz = 60U,
        .platform = GPUI_PLATFORM_WEB,
    };
    st->win = gpui_window_create(st->app, &wd);
    if (st->win == nullptr) { destroy_inst_fields(st); return 0U; }

    st->theme_dark = gpui_kit_theme_dark();
    st->theme_light = gpui_kit_theme_light();
    if (gpui_a11y_init(&st->a11y, WEB_A11Y_CAPACITY, alloc) != GPUI_OK ||
        gpui_vlist_init_uniform(&st->vlist_1m, 1000000U, VLIST_ROW_HEIGHT, 260.0f, 3U, alloc) != GPUI_OK ||
        gpui_dash_init(&st->dash, alloc) != GPUI_OK) {
        destroy_inst_fields(st);
        return 0U;
    }

#if defined(GPUI_HAS_GSAP) && GPUI_HAS_GSAP
    (void)gpui_gsap_bind(st->dash.gsap, 7777ULL, &st->anim_lab_binding);
#endif

    static const gpui_table_column_t cols[3] = {
        {.title = "Subsystem", .width = 160.0f, .min_width = 80.0f},
        {.title = "Algorithm", .width = 180.0f, .min_width = 80.0f},
        {.title = "Status", .width = 120.0f, .min_width = 60.0f},
    };
    static const char kCode[] =
        "/* GPUI-C Live in WebAssembly (Zero Node.js) */\n"
        "#include \"gpui/gpui.h\"\n\n"
        "void render(gpui_window_t *win, gpui_theme_t *th) {\n"
        "    gpui_widget_ctx_t ctx = {.win = win, .theme = th};\n"
        "    gpui_kit_button(&ctx, 1, r, \"Click\", 0, false);\n"
        "}\n";
    /* These demo views paint in index order. No sort permutation or
     * variable-height tree is needed for 100,000 fixed-height rows. */
    memcpy(st->table_columns, cols, sizeof(cols));
    st->table = (gpui_data_table_t){
        .columns = st->table_columns, .col_count = 3U, .row_count = 100000U,
        .sort_col = -1, .selected_row = SIZE_MAX,
    };
    /* Painting runs synchronously under a body clip. No offscreen prefetch. */
    if (gpui_vlist_init_uniform(&st->table.vlist, st->table.row_count, 24.0, 320.0f, 0U, alloc) != GPUI_OK ||
        gpui_editor_init(&st->editor, kCode, sizeof(kCode) - 1U, alloc) != GPUI_OK) {
        destroy_inst_fields(st);
        return 0U;
    }

    gpui_dock_init(&st->dock, 1U, "GPUI-Kit Controls");
    uint32_t right_leaf = 0U;
    (void)gpui_dock_split(&st->dock, 0U, GPUI_SPLIT_HORIZONTAL, 0.32f, 2U, "Workspace", &right_leaf);

    reset_instance_props(st);
    gpui_window_set_render_cb(st->win, web_render_cb, st);
    gpui_window_set_animation_cb(st->win, web_anim_cb, st);
    st->in_use = true;

    const uint32_t handle = (next_gen << 16U) | (slot + 1U);
    if (explicit_scene && scene_id != SCENE_DIAGNOSTICS) {
        /* Preserve the animation clock and reactive epoch before selecting the scene.
         * The host's synchronous first step is the only paint on this path. */
        if (gpui_window_prime_web(st->win) != GPUI_OK) {
            destroy_inst_fields(st);
            return 0U;
        }
    } else {
        /* Legacy callers and diagnostics both read the previous gallery frame. */
        bool rendered = false, needs = false;
        (void)gpui_window_step_frame_timed(st->win, 0.0, st->theme_dark.bg_canvas, &rendered, &needs);
    }
    if (explicit_scene && gpui_web_select_scene(handle, scene_id) != 0) {
        destroy_inst_fields(st);
        return 0U;
    }
    return handle;
}

WASM_EXPORT uint32_t gpui_web_create(uint32_t width, uint32_t height, float dpr) {
    return create_instance(width, height, dpr, false, SCENE_GALLERY);
}

WASM_EXPORT uint32_t gpui_web_create_scene(uint32_t width, uint32_t height, float dpr, uint32_t scene_id) {
    return create_instance(width, height, dpr, true, scene_id);
}

WASM_EXPORT uint32_t gpui_web_frame_count(uint32_t handle) {
    web_instance_t *st = lookup_inst(handle);
    return st != nullptr ? (uint32_t)gpui_window_frame_count(st->win) : 0U;
}

WASM_EXPORT void gpui_web_destroy(uint32_t handle) {
    web_instance_t *st = lookup_inst(handle);
    if (st == nullptr) { return; }
    destroy_inst_fields(st);
}

/* Match the clipped table body even before the first paint after resize. */
static void sync_table_viewport(web_instance_t *st, uint32_t height) {
    const uint32_t trim = st->scene_id == SCENE_VLIST_TABLE ? 64U : 134U;
    st->table.vlist.viewport_height = height > trim ? (float)(height - trim) : 1.0f;
    gpui_vlist_scroll_by(&st->table.vlist, 0.0);
}

WASM_EXPORT int32_t gpui_web_resize(uint32_t handle, uint32_t width, uint32_t height, float dpr) {
    web_instance_t *st = lookup_inst(handle);
    if (st == nullptr || width == 0U || height == 0U || width > 2560U || height > 1600U) { return -1; }
    if (!(dpr > 0.0f && dpr <= 4.0f)) { dpr = 1.0f; }
    if (gpui_window_resize(st->win, width, height, dpr) != GPUI_OK) return -2;
    /* A jump can follow resize before the next paint. Clamp against the new
     * viewport while leaving inspection of the last painted bounds intact. */
    st->vlist_1m.viewport_height = height > 104U ? (float)(height - 104U) : 1.0f;
    gpui_vlist_scroll_by(&st->vlist_1m, 0.0);
    if (st->scene_id == SCENE_VLIST_TABLE || st->scene_id == COMP_TABLE)
        sync_table_viewport(st, height);
    return 0;
}

WASM_EXPORT int32_t gpui_web_select_scene(uint32_t handle, uint32_t scene_id) {
    web_instance_t *st = lookup_inst(handle);
    if (st == nullptr) { return -1; }
    if (st->scene_id != scene_id) {
        if (st->scene_id == COMP_DIALOG || scene_id == COMP_DIALOG) st->dialog_open = false;
        gpui_window_set_focus(st->win, GPUI_FOCUS_NONE);
        gpui_a11y_begin_frame(&st->a11y);
        st->ptr_clicked = false;
    }
    /* The standalone example has a fourth tab absent from the gallery. */
    if (scene_id == SCENE_GALLERY && st->active_tab >= 3U) st->active_tab = 0U;
    st->scene_id = scene_id;
    if (scene_id == SCENE_VLIST_TABLE || scene_id == COMP_TABLE) {
        uint32_t height = 0U;
        gpui_window_get_size(st->win, nullptr, &height, nullptr);
        sync_table_viewport(st, height);
    }
    gpui_window_invalidate(st->win);
    return 0;
}

/* These scenes depend only on per-control hover membership for passive
 * motion. Compare the same half-open bounds that the widgets published.
 * A missing or changed tree must take the ordinary event path. */
static bool same_control_hover(const web_instance_t *st, float x, float y) {
    gpui_a11y_role_t role;
    uint32_t count;
    switch (st->scene_id) {
        case COMP_BUTTON:   role = GPUI_A11Y_BUTTON;   count = 4; break;
        case COMP_CHECKBOX: role = GPUI_A11Y_CHECKBOX; count = 3; break;
        case COMP_SWITCH:   role = GPUI_A11Y_SWITCH;   count = 3; break;
        /* Moving a heading under a stationary pointer can fire a canvas
         * leave. Only the two headers use hover, never the answer text. */
        case COMP_ACCORDION: role = GPUI_A11Y_BUTTON; count = 2; break;
        default: return false;
    }
    if (st->a11y.count != count || gpui_window_is_dirty(st->win)) return false;
    for (uint32_t i = 0; i < count; ++i) {
        const gpui_a11y_node_t *node = &st->a11y.nodes[i];
        if (node->role != role) return false;
        if (node->disabled) continue;
        const gpui_rect_f_t b = node->bounds;
        const bool before = st->ptr_x >= b.x && st->ptr_x < b.x + b.w &&
                            st->ptr_y >= b.y && st->ptr_y < b.y + b.h;
        const bool after = x >= b.x && x < b.x + b.w && y >= b.y && y < b.y + b.h;
        if (before != after) return false;
    }
    return true;
}

WASM_EXPORT int32_t gpui_web_pointer(uint32_t handle, float x, float y, uint32_t down, uint32_t clicked) {
    web_instance_t *st = lookup_inst(handle);
    if (st == nullptr) { return -1; }
    const bool redundant = !clicked && !down && !st->ptr_clicked && !st->ptr_down &&
                           same_control_hover(st, x, y);
    st->ptr_x = x;
    st->ptr_y = y;
    st->ptr_down = (down != 0U);
    /* Even a queued move dirties the window during polling. Only these
     * closed scenes can consume the move here. Step still ticks animation. */
    if (redundant) return 0;
    /* A pointerup may arrive before the next animation frame. */
    if (clicked) {
        st->ptr_clicked = true;
        st->click_x = x;
        st->click_y = y;
    }
    gpui_event_t ev = {
        .kind = clicked ? GPUI_EVENT_POINTER_DOWN : GPUI_EVENT_POINTER_MOVE,
        .x = x,
        .y = y,
    };
    (void)gpui_platform_web_push_event(gpui_window_platform_window(st->win), &ev);
    gpui_window_invalidate(st->win);
    return 0;
}

WASM_EXPORT int32_t gpui_web_wheel(uint32_t handle, float delta_y) {
    web_instance_t *st = lookup_inst(handle);
    if (st == nullptr) { return -1; }
    if (st->scene_id == SCENE_DASHBOARD) {
        gpui_dash_scroll_rows(&st->dash, (double)delta_y);
    } else if (st->scene_id == COMP_VLIST) {
        gpui_vlist_scroll_by(&st->vlist_1m, (double)delta_y);
    } else if (st->scene_id == SCENE_VLIST_TABLE || st->scene_id == COMP_TABLE) {
        gpui_vlist_scroll_by(&st->table.vlist, (double)delta_y);
    }
    gpui_window_invalidate(st->win);
    return 0;
}

WASM_EXPORT int32_t gpui_web_key_char(uint32_t handle, uint32_t codepoint) {
    web_instance_t *st = lookup_inst(handle);
    if (st == nullptr) { return -1; }
    if (st->scene_id != COMP_EDITOR && st->scene_id != SCENE_EDITOR &&
        !(st->scene_id == SCENE_GALLERY && st->active_tab == 0)) return 0;
    if (codepoint == 8U) {
        (void)gpui_editor_backspace(&st->editor);
    } else if (codepoint >= 32U && codepoint < 127U) {
        char ch = (char)codepoint;
        (void)gpui_editor_insert_text(&st->editor, &ch, 1U);
    }
    gpui_window_invalidate(st->win);
    return 0;
}

WASM_EXPORT int32_t gpui_web_set_prop_i32(uint32_t handle, uint32_t prop_id, int32_t val) {
    web_instance_t *st = lookup_inst(handle);
    if (st == nullptr) { return -1; }
    switch (prop_id) {
        case PROP_DARK_MODE: st->dark_mode = (val != 0); break;
        case PROP_DISABLED: st->disabled = (val != 0); break;
        case PROP_CHECKED: st->checked = (val != 0); break;
        case PROP_SWITCH_ON: st->switch_on = (val != 0); break;
        case PROP_ACTIVE_TAB: {
            const int32_t last = st->scene_id == SCENE_GALLERY ? 2 : 3;
            st->active_tab = (uint32_t)(val < 0 ? 0 : val > last ? last : val);
            break;
        }
        case PROP_UNDO_EXPANDED: st->undo_expanded = (val != 0); break;
        case PROP_ACCORDION_OPEN: st->accordion_open = (val != 0); break;
        case PROP_DIALOG_OPEN:
            if (st->scene_id == COMP_DIALOG) set_preview_dialog(st, val != 0);
            else st->dialog_open = (val != 0);
            break;
        case PROP_BTN_VARIANT: st->btn_variant = (uint32_t)(val & 3); break;
        case PROP_REDUCED_MOTION:
            st->reduced_motion = (val != 0);
            gpui_dash_set_reduced_motion(&st->dash, st->reduced_motion);
            break;
        case PROP_ANIM_EASE: st->anim_ease = (uint32_t)(val < 0 ? 0 : val); break;
        case PROP_ANIM_REPEAT: st->anim_repeat = val; break;
        case PROP_ANIM_YOYO: st->anim_yoyo = (val != 0); break;
        case PROP_REACTIVE_VAL: st->reactive_val = (uint32_t)(val < 0 ? 0 : val); break;
        default: return -2;
    }
    gpui_window_invalidate(st->win);
    return 0;
}

WASM_EXPORT int32_t gpui_web_set_prop_f32(uint32_t handle, uint32_t prop_id, float val) {
    web_instance_t *st = lookup_inst(handle);
    if (st == nullptr || !isfinite(val)) { return -1; }
    switch (prop_id) {
        case PROP_SLIDER_VAL:
            if (val < st->slider_min) { val = st->slider_min; }
            if (val > st->slider_max) { val = st->slider_max; }
            st->slider_val = val;
            break;
        case PROP_SLIDER_MIN:
            if (val >= st->slider_max) return -2;
            st->slider_min = val;
            if (st->slider_val < val) st->slider_val = val;
            break;
        case PROP_SLIDER_MAX:
            if (val <= st->slider_min) return -2;
            st->slider_max = val;
            if (st->slider_val > val) st->slider_val = val;
            break;
        case PROP_PROGRESS_FRAC:
            if (val < 0.0f) { val = 0.0f; }
            if (val > 1.0f) { val = 1.0f; }
            st->progress_frac = val;
            break;
        case PROP_DOCK_RATIO:
            if (val < 0.15f) { val = 0.15f; }
            if (val > 0.85f) { val = 0.85f; }
            st->dock_ratio = val;
            break;
        case PROP_TABLE_SCROLL: {
            if (st->scene_id != SCENE_VLIST_TABLE && st->scene_id != COMP_TABLE) return -2;
            const double before = st->table.vlist.scroll_offset;
            gpui_vlist_scroll_to(&st->table.vlist, (double)val);
            if (st->table.vlist.scroll_offset == before) return 0;
            break;
        }
        case PROP_VLIST_SCROLL:
            gpui_vlist_scroll_to(&st->vlist_1m, (double)(val < 0.0f ? 0.0f : val));
            break;
        case PROP_LAYOUT_GAP:
            if (val < 0.0f) { val = 0.0f; }
            if (val > 48.0f) { val = 48.0f; }
            st->layout_gap = val;
            break;
        case PROP_ANIM_DURATION:
            if (val < 0.05f) { val = 0.05f; }
            if (val > 4.0f) { val = 4.0f; }
            st->anim_duration = (double)val;
            break;
        default: return -2;
    }
    gpui_window_invalidate(st->win);
    return 0;
}

WASM_EXPORT int32_t gpui_web_get_prop_i32(uint32_t handle, uint32_t prop_id) {
    web_instance_t *st = lookup_inst(handle);
    if (st == nullptr) { return -1; }
    switch (prop_id) {
        case PROP_DARK_MODE: return st->dark_mode ? 1 : 0;
        case PROP_DISABLED: return st->disabled ? 1 : 0;
        case PROP_CHECKED: return st->checked ? 1 : 0;
        case PROP_SWITCH_ON: return st->switch_on ? 1 : 0;
        case PROP_ACTIVE_TAB: return (int32_t)st->active_tab;
        case PROP_UNDO_EXPANDED: return st->undo_expanded ? 1 : 0;
        case PROP_ACCORDION_OPEN: return st->accordion_open ? 1 : 0;
        case PROP_DIALOG_OPEN: return st->dialog_open ? 1 : 0;
        case PROP_BTN_VARIANT: return (int32_t)st->btn_variant;
        case PROP_REDUCED_MOTION: return st->reduced_motion ? 1 : 0;
        case PROP_ANIM_EASE: return (int32_t)st->anim_ease;
        case PROP_ANIM_REPEAT: return st->anim_repeat;
        case PROP_ANIM_YOYO: return st->anim_yoyo;
        case PROP_REACTIVE_VAL: return (int32_t)st->reactive_val;
        case 100U: return (int32_t)st->click_count;
        case 101U: return (int32_t)st->anim_events_fired;
        default: return 0;
    }
}

WASM_EXPORT float gpui_web_get_prop_f32(uint32_t handle, uint32_t prop_id) {
    web_instance_t *st = lookup_inst(handle);
    if (st == nullptr) { return 0.0f; }
    switch (prop_id) {
        case PROP_TABLE_SCROLL:
            return st->scene_id == SCENE_VLIST_TABLE || st->scene_id == COMP_TABLE
                ? (float)st->table.vlist.scroll_offset : 0.0f;
        case PROP_VLIST_SCROLL: return (float)st->vlist_1m.scroll_offset;
        case PROP_SLIDER_MIN: return st->slider_min;
        case PROP_SLIDER_MAX: return st->slider_max;
        case PROP_SLIDER_VAL: return st->slider_val;
        case PROP_PROGRESS_FRAC: return st->progress_frac;
        case PROP_DOCK_RATIO: return st->dock_ratio;
        case PROP_LAYOUT_GAP: return st->layout_gap;
        case PROP_ANIM_DURATION: return (float)st->anim_duration;
        case 102U: return (float)st->anim_box_x;
        case 103U: return (float)st->dash.sidebar_w;
        default: return 0.0f;
    }
}

WASM_EXPORT int32_t gpui_web_action(uint32_t handle, uint32_t action_id) {
    web_instance_t *st = lookup_inst(handle);
    if (st == nullptr) { return -1; }
    switch (action_id) {
        case ACT_RESET:
            if (st->scene_id == COMP_DIALOG) set_preview_dialog(st, false);
            reset_instance_props(st);
            break;
        case ACT_DASH_TOGGLE_SB: gpui_dash_toggle_sidebar(&st->dash); break;
        case ACT_DASH_REVERSE_SB: gpui_dash_reverse_sidebar(&st->dash); break;
        case ACT_DASH_BARS:
            gpui_dash_trigger_bars(&st->dash, (st->click_count % 2U) == 0U);
            st->click_count += 1U;
            break;
        case ACT_DASH_DIALOG: gpui_dash_set_dialog(&st->dash, st->win, !st->dash.dialog_open); break;
        case ACT_DASH_SCROLL: gpui_dash_scroll_rows(&st->dash, 130.0); break;
        case ACT_ANIM_PLAY:
            trigger_anim_lab(st, st->anim_box_x < 220.0 ? 420.0 : 32.0, 1.0);
            break;
        case ACT_ANIM_PAUSE:
#if defined(GPUI_HAS_GSAP) && GPUI_HAS_GSAP
            (void)gpui_gsap_tween_pause(st->dash.gsap, st->anim_lab_tween);
#endif
            break;
        case ACT_ANIM_REVERSE:
#if defined(GPUI_HAS_GSAP) && GPUI_HAS_GSAP
            if (gpui_gsap_tween_reverse(st->dash.gsap, st->anim_lab_tween) != GPUI_OK) {
                trigger_anim_lab(st, 32.0, 1.0);
            }
#else
            trigger_anim_lab(st, 32.0, 1.0);
#endif
            break;
        case ACT_ANIM_SEEK_HALF:
#if defined(GPUI_HAS_GSAP) && GPUI_HAS_GSAP
            (void)gpui_gsap_tween_seek(st->dash.gsap, st->anim_lab_tween, st->anim_duration * 0.5);
#endif
            break;
        case ACT_ANIM_INTERRUPT:
            trigger_anim_lab(st, 220.0, 0.75);
            break;
        case ACT_EDITOR_BACKSPACE:
            (void)gpui_editor_backspace(&st->editor);
            break;
        case ACT_EDITOR_SAMPLE:
            (void)gpui_editor_insert_text(&st->editor, "/* C23 */ ", 10U);
            break;
        default: return -2;
    }
    gpui_window_invalidate(st->win);
    return 0;
}

/* Returns bitmask: bit 0 = rendered, bit 1 = needs_next_frame (0 = idle sleep!) */
WASM_EXPORT int32_t gpui_web_step(uint32_t handle, double now_ms) {
    web_instance_t *st = lookup_inst(handle);
    if (st == nullptr) { return -1; }
    gpui_debug_allocator_reset_frame_counters(st->dbg);
    uint64_t t0 = gpui_time_now_ns();
    bool rendered = false;
    bool needs_next = false;
    uint32_t bg = st->dark_mode ? st->theme_dark.bg_canvas : st->theme_light.bg_canvas;
    gpui_status_t rc = gpui_window_step_frame_timed(st->win, now_ms * 1e-3, bg, &rendered, &needs_next);
    uint64_t t1 = gpui_time_now_ns();

    /* Paint state changes made during the callback once, then sleep. */
    if (st->ptr_clicked && rendered) {
        st->ptr_clicked = false;
        gpui_window_invalidate(st->win);
        needs_next = true;
    }
    st->last_frame_ms = (double)(t1 - t0) / 1e6;
    st->last_frame_allocs = gpui_debug_allocator_stats(st->dbg).frame_allocs;
    /* Also schedule next rAF if render_cb itself started a new tween/spring on an in-canvas click */
#if defined(GPUI_HAS_GSAP) && GPUI_HAS_GSAP
    if (!needs_next && st->dash.gsap != nullptr && gpui_gsap_stats(st->dash.gsap).active_tweens > 0U) {
        needs_next = true;
    }
#else
    if (!needs_next && (!st->dash.fb_sidebar.settled || !st->dash.fb_dialog_op.settled || !st->anim_fallback_spring.settled)) {
        needs_next = true;
    }
#endif
    st->last_rendered_flag = rendered ? 1U : 0U;
    st->last_needs_next_flag = needs_next ? 1U : 0U;
    if (!rendered) { st->idle_skips += 1U; }
    if (rc != GPUI_OK) { return -2; }
    return (int32_t)((rendered ? 1U : 0U) | (needs_next ? 2U : 0U));
}

WASM_EXPORT uint32_t gpui_web_fb_ptr(uint32_t handle) {
    web_instance_t *st = lookup_inst(handle);
    if (st == nullptr || gpui_window_frame_count(st->win) == 0U) { return 0U; }
    uint32_t w = 0U, h = 0U;
    const uint32_t *fb = gpui_renderer_framebuffer(gpui_window_renderer(st->win), &w, &h);
    return (uint32_t)(uintptr_t)fb;
}
WASM_EXPORT uint32_t gpui_web_fb_width(uint32_t handle) {
    web_instance_t *st = lookup_inst(handle);
    if (st == nullptr || gpui_window_frame_count(st->win) == 0U) { return 0U; }
    uint32_t w = 0U, h = 0U;
    (void)gpui_renderer_framebuffer(gpui_window_renderer(st->win), &w, &h);
    return w;
}
WASM_EXPORT uint32_t gpui_web_fb_height(uint32_t handle) {
    web_instance_t *st = lookup_inst(handle);
    if (st == nullptr || gpui_window_frame_count(st->win) == 0U) { return 0U; }
    uint32_t w = 0U, h = 0U;
    (void)gpui_renderer_framebuffer(gpui_window_renderer(st->win), &w, &h);
    return h;
}
WASM_EXPORT uint32_t gpui_web_fb_hash_lo(uint32_t handle) {
    web_instance_t *st = lookup_inst(handle);
    return st != nullptr && gpui_window_frame_count(st->win) != 0U ? (uint32_t)gpui_renderer_framebuffer_hash(gpui_window_renderer(st->win)) : 0U;
}
WASM_EXPORT double gpui_web_last_frame_ms(uint32_t handle) {
    web_instance_t *st = lookup_inst(handle);
    return st != nullptr ? st->last_frame_ms : 0.0;
}
WASM_EXPORT uint32_t gpui_web_last_frame_allocs(uint32_t handle) {
    web_instance_t *st = lookup_inst(handle);
    return st != nullptr ? (uint32_t)st->last_frame_allocs : 0U;
}
WASM_EXPORT uint32_t gpui_web_idle_skips(uint32_t handle) {
    web_instance_t *st = lookup_inst(handle);
    return st != nullptr ? st->idle_skips : 0U;
}

/* A11y tree inspection for semantic DOM mirror */
static const gpui_a11y_tree_t *active_a11y(const web_instance_t *st) {
    return (st->scene_id == SCENE_DASHBOARD) ? &st->dash.a11y : &st->a11y;
}
WASM_EXPORT uint32_t gpui_web_a11y_count(uint32_t handle) {
    web_instance_t *st = lookup_inst(handle);
    return st != nullptr ? active_a11y(st)->count : 0U;
}
WASM_EXPORT uint32_t gpui_web_a11y_role(uint32_t handle, uint32_t index) {
    web_instance_t *st = lookup_inst(handle);
    if (st == nullptr) { return 0U; }
    const gpui_a11y_tree_t *t = active_a11y(st);
    return index < t->count ? (uint32_t)t->nodes[index].role : 0U;
}
WASM_EXPORT uint32_t gpui_web_tab_text_ptr(uint32_t index, uint32_t line) {
    return index < 4U && line < 3U ? (uint32_t)(uintptr_t)tab_text[index][line] : 0U;
}

WASM_EXPORT uint32_t gpui_web_a11y_label_ptr(uint32_t handle, uint32_t index) {
    web_instance_t *st = lookup_inst(handle);
    if (st == nullptr) { return 0U; }
    const gpui_a11y_tree_t *t = active_a11y(st);
    return index < t->count ? (uint32_t)(uintptr_t)t->nodes[index].label : 0U;
}
WASM_EXPORT uint32_t gpui_web_a11y_flags(uint32_t handle, uint32_t index) {
    web_instance_t *st = lookup_inst(handle);
    if (st == nullptr) { return 0U; }
    const gpui_a11y_tree_t *t = active_a11y(st);
    if (index >= t->count) { return 0U; }
    const gpui_a11y_node_t *n = &t->nodes[index];
    return (n->focused ? 1U : 0U) | (n->disabled ? 2U : 0U) | (n->checked ? 4U : 0U) | (n->expanded ? 8U : 0U);
}

WASM_EXPORT uint64_t gpui_web_a11y_id(uint32_t handle, uint32_t index) {
    web_instance_t *st = lookup_inst(handle);
    const gpui_a11y_tree_t *tree = st ? active_a11y(st) : nullptr;
    return tree && index < tree->count ? tree->nodes[index].id : 0;
}

WASM_EXPORT uint64_t gpui_web_a11y_parent_id(uint32_t handle, uint32_t index) {
    web_instance_t *st = lookup_inst(handle);
    const gpui_a11y_tree_t *tree = st ? active_a11y(st) : nullptr;
    return tree && index < tree->count ? tree->nodes[index].parent_id : 0;
}

static bool painted_list(const web_instance_t *st, uint64_t id) {
    if (!st || st->scene_id != COMP_VLIST || id != VLIST_ID || !st->a11y.count) return false;
    const gpui_a11y_node_t *root = &st->a11y.nodes[0];
    return root->id == id && root->role == GPUI_A11Y_LIST && !root->disabled;
}

WASM_EXPORT int32_t gpui_web_list_scroll(uint32_t handle, uint64_t id, uint32_t mode, double arg) {
    web_instance_t *st = lookup_inst(handle);
    if (!st || st->scene_id != COMP_VLIST) return -1;
    if (!painted_list(st, id)) return -2;
    if (!GPUI_ISFINITE(arg)) return -3;
    gpui_virtual_list_t *list = &st->vlist_1m;
    if (mode == 0U) {
        gpui_vlist_scroll_by(list, arg);
    } else if (mode == 1U) {
        if (arg < 0 || arg >= (double)list->heights.count || arg != (double)(size_t)arg) return -3;
        if (gpui_vlist_scroll_to_item(list, (size_t)arg, 0.0) != GPUI_OK) return -3;
    } else return -3;
    gpui_window_invalidate(st->win);
    return 0;
}

WASM_EXPORT int32_t gpui_web_list_focus(uint32_t handle, uint64_t id, uint32_t focused) {
    web_instance_t *st = lookup_inst(handle);
    if (!painted_list(st, id) || focused > 1U) return -1;
    gpui_window_set_focus(st->win, focused ? id : 0);
    return 0;
}

WASM_EXPORT double gpui_web_list_info(uint32_t handle, uint32_t field) {
    const web_instance_t *st = lookup_inst(handle);
    if (!painted_list(st, VLIST_ID)) return -1.0;
    const gpui_virtual_list_t *list = &st->vlist_1m;
    switch (field) {
        case 0: return st->painted_list_offset;
        case 1: return (double)list->heights.count;
        case 2: return (double)st->painted_first;
        case 3: return (double)st->painted_end;
        case 4: return gpui_fenwick_total(&list->heights) - (double)st->a11y.nodes[0].bounds.h;
        case 5: return VLIST_ROW_HEIGHT;
        case 6: return (double)list->viewport_height; /* Page step after pending resize. */
        case 7: return list->scroll_offset; /* Current property, including queued moves. */
        default: return -1.0;
    }
}

WASM_EXPORT float gpui_web_a11y_value(uint32_t handle, uint32_t index) {
    web_instance_t *st = lookup_inst(handle);
    const gpui_a11y_tree_t *tree = st ? active_a11y(st) : nullptr;
    return tree && index < tree->count ? tree->nodes[index].value_num : 0;
}

WASM_EXPORT float gpui_web_a11y_bound(uint32_t handle, uint32_t index, uint32_t axis) {
    web_instance_t *st = lookup_inst(handle);
    const gpui_a11y_tree_t *tree = st ? active_a11y(st) : nullptr;
    if (!tree || index >= tree->count) return 0;
    const gpui_rect_f_t b = tree->nodes[index].bounds;
    switch (axis) {
        case 0: return b.x;
        case 1: return b.y;
        case 2: return b.w;
        case 3: return b.h;
        default: return 0;
    }
}

static bool clickable_role(gpui_a11y_role_t role) {
    return role == GPUI_A11Y_BUTTON || role == GPUI_A11Y_TAB ||
           role == GPUI_A11Y_CHECKBOX || role == GPUI_A11Y_SWITCH;
}

WASM_EXPORT uint32_t gpui_web_dialog_description_ptr(void) {
    return (uint32_t)(uintptr_t)dialog_explanation;
}

WASM_EXPORT uint32_t gpui_web_accordion_answer_ptr(uint32_t index) {
    return index < 2U ? (uint32_t)(uintptr_t)accordion_answers[index] : 0U;
}

/* Read pending C state directly. A second action can arrive before paint,
 * when the published bounds and expansion flags still describe the old view. */
static int32_t update_accordion(web_instance_t *st, uint64_t id, bool toggle, bool expanded) {
    if (id < ACCORDION_FIRST_ID || id > ACCORDION_FIRST_ID + 1U) return -2;
    bool *open = id == ACCORDION_FIRST_ID ? &st->accordion_open : &st->undo_expanded;
    if (!toggle && *open == expanded) return 1;
    *open = toggle ? !*open : expanded;
    gpui_window_set_focus(st->win, id);
    return 0;
}

/* Scene 107 has exactly two independent booleans. Validate even the
 * targets whose toggles cancel out, then commit without a host callback. */
WASM_EXPORT int32_t gpui_web_accordion_batch(uint32_t handle, uint32_t touched, uint32_t odd, uint64_t last) {
    web_instance_t *st = lookup_inst(handle);
    if (!st || st->scene_id != COMP_ACCORDION || st->ptr_clicked || st->ptr_down) return -1;
    if (touched > 3U || (odd & ~touched) || last < ACCORDION_FIRST_ID ||
        last > ACCORDION_FIRST_ID + 1U || !(touched & (1U << (last - ACCORDION_FIRST_ID)))) return -2;
    for (uint32_t i = 0; i < 2; ++i) {
        if (!(touched & (1U << i))) continue;
        const gpui_a11y_node_t *node = gpui_a11y_find(&st->a11y, ACCORDION_FIRST_ID + i);
        if (!node || node->disabled || node->role != GPUI_A11Y_BUTTON) return -3;
    }
    if (odd & 1U) st->accordion_open = !st->accordion_open;
    if (odd & 2U) st->undo_expanded = !st->undo_expanded;
    gpui_window_set_focus(st->win, last);
    return 0;
}

WASM_EXPORT int32_t gpui_web_set_expanded(uint32_t handle, uint64_t id, uint32_t expanded) {
    web_instance_t *st = lookup_inst(handle);
    if (!st || st->scene_id != COMP_ACCORDION || expanded > 1U || st->ptr_clicked || st->ptr_down) return -1;
    const gpui_a11y_node_t *node = gpui_a11y_find(&st->a11y, id);
    if (!node || node->disabled || node->role != GPUI_A11Y_BUTTON) return -2;
    return update_accordion(st, id, false, expanded != 0U);
}

WASM_EXPORT int32_t gpui_web_focus(uint32_t handle, uint32_t scene, uint64_t id) {
    web_instance_t *st = lookup_inst(handle);
    if (!st || scene != st->scene_id || scene < SCENE_COMP_BASE) return -1;
    /* Clicking the panel can blur a tab while the pointer is still down. */
    if ((scene == COMP_TABS || scene == COMP_ACCORDION || (scene == COMP_DIALOG && !st->dialog_open)) && !id) {
        gpui_window_set_focus(st->win, GPUI_FOCUS_NONE);
        return 0;
    }
    if (st->ptr_clicked || st->ptr_down) return -1;
    const gpui_a11y_node_t *node = gpui_a11y_find(active_a11y(st), id);
    if (!node || node->disabled) return -2;
    if (scene == COMP_DIALOG && !dialog_target(st, id)) return -3;
    if (!clickable_role(node->role) && node->role != GPUI_A11Y_SLIDER && !painted_list(st, id)) return -3;
    if (gpui_window_focused_id(st->win) != id) gpui_window_set_focus(st->win, id);
    return 0;
}

/* Resolve stable IDs against the last painted tree. Use the same click path
   as a physical pointer, including modal hit testing and invalidation. */
WASM_EXPORT int32_t gpui_web_activate(uint32_t handle, uint32_t scene, uint64_t id) {
    web_instance_t *st = lookup_inst(handle);
    if (!st || scene != st->scene_id || scene < SCENE_COMP_BASE || st->ptr_clicked || st->ptr_down) return -1;
    const gpui_a11y_node_t *node = gpui_a11y_find(active_a11y(st), id);
    if (!node || node->disabled) return -2;
    if (!clickable_role(node->role)) return -3;
    if (scene == COMP_DIALOG) {
        if (!dialog_target(st, id)) return -3;
        set_preview_dialog(st, id == DIALOG_OPENER);
        return 0;
    }
    if (scene == COMP_ACCORDION) return update_accordion(st, id, true, false);
    /* Do not leave a synthetic click pending after keyboard focus leaves
     * the group. The next paint publishes both changes together. */
    if (scene == COMP_TABS && node->role == GPUI_A11Y_TAB) {
        st->active_tab = (uint32_t)node->value_num;
        gpui_window_set_focus(st->win, id);
        return 0;
    }
    gpui_rect_f_t b = node->bounds;
    return gpui_web_pointer(handle, b.x + b.w * 0.5f, b.y + b.h * 0.5f, 0, 1);
}

/* Deterministic 40-frame Native vs. WASM parity trace runner */
WASM_EXPORT int32_t gpui_web_run_parity_trace(uint32_t handle) {
    web_instance_t *st = lookup_inst(handle);
    if (st == nullptr) { return -1; }
    gpui_dash_destroy(&st->dash);
    gpui_allocator_t alloc = gpui_debug_allocator_as_base(st->dbg);
    if (gpui_dash_init(&st->dash, alloc) != GPUI_OK) { return -2; }
#if defined(GPUI_HAS_GSAP) && GPUI_HAS_GSAP
    (void)gpui_gsap_bind(st->dash.gsap, 7777ULL, &st->anim_lab_binding);
    (void)gpui_gsap_set(st->dash.gsap, st->anim_lab_binding, GPUI_GSAP_PROP_X, st->anim_box_x);
    (void)gpui_gsap_set(st->dash.gsap, st->anim_lab_binding, GPUI_GSAP_PROP_OPACITY, st->anim_box_opacity);
#endif
    st->scene_id = SCENE_DASHBOARD;
    st->dark_mode = true;
    st->ptr_x = 0.0f;
    st->ptr_y = 0.0f;
    st->ptr_down = false;
    st->ptr_clicked = false;
    gpui_window_desc_t pdesc = {
        .title = "GPUI-C Parity Trace",
        .width = 800U,
        .height = 500U,
        .scale_factor = 1.0f,
        .target_hz = 60U,
        .platform = GPUI_PLATFORM_WEB,
    };
    gpui_window_t *pwin = gpui_window_create(st->app, &pdesc);
    if (pwin == nullptr) { return -2; }
    gpui_window_set_render_cb(pwin, web_render_cb, st);
    gpui_window_set_animation_cb(pwin, web_anim_cb, st);

    double t = 0.0;
    const double dt = 1.0 / 60.0;
    st->parity_idle_skips = 0U;
    st->parity_steady_allocs = 0U;
    bool rendered = false, needs = false;

    for (uint32_t f = 0U; f < 40U; ++f) {
        if (f == 2U) {
            gpui_dash_toggle_sidebar(&st->dash);
            gpui_dash_trigger_bars(&st->dash, true);
            gpui_dash_set_dialog(&st->dash, pwin, true);
            gpui_window_invalidate(pwin);
        } else if (f == 8U) {
            gpui_dash_reverse_sidebar(&st->dash);
        } else if (f == 14U) {
            gpui_dash_scroll_rows(&st->dash, 260.0);
            gpui_window_invalidate(pwin);
        } else if (f == 35U) {
            gpui_dash_set_dialog(&st->dash, pwin, false);
        }
        if (f == 20U) { gpui_debug_allocator_reset_frame_counters(st->dbg); }
        (void)gpui_window_step_frame_timed(pwin, t, st->theme_dark.bg_canvas, &rendered, &needs);
        if (f == 1U && !rendered) { st->parity_idle_skips += 1U; }
        if (f == 20U) { st->parity_steady_allocs = (uint32_t)gpui_debug_allocator_stats(st->dbg).frame_allocs; }
        t += dt;
    }
    st->parity_fb_hash_lo = (uint32_t)gpui_renderer_framebuffer_hash(gpui_window_renderer(pwin));
    gpui_window_destroy(pwin);
    gpui_window_invalidate(st->win);
    return (st->parity_idle_skips >= 1U && st->parity_steady_allocs == 0U) ? 0 : -3;
}

WASM_EXPORT uint32_t gpui_web_parity_trace_len(uint32_t handle) {
    web_instance_t *st = lookup_inst(handle);
    return st != nullptr ? st->dash.trace_count : 0U;
}
WASM_EXPORT double gpui_web_parity_sidebar_w(uint32_t handle, uint32_t idx) {
    web_instance_t *st = lookup_inst(handle);
    return (st != nullptr && idx < st->dash.trace_count) ? st->dash.trace[idx].sidebar_w : -1.0;
}
WASM_EXPORT double gpui_web_parity_dialog_op(uint32_t handle, uint32_t idx) {
    web_instance_t *st = lookup_inst(handle);
    return (st != nullptr && idx < st->dash.trace_count) ? st->dash.trace[idx].dialog_opacity : -1.0;
}
WASM_EXPORT double gpui_web_parity_bar0(uint32_t handle, uint32_t idx) {
    web_instance_t *st = lookup_inst(handle);
    return (st != nullptr && idx < st->dash.trace_count) ? st->dash.trace[idx].bar_h0 : -1.0;
}
WASM_EXPORT uint32_t gpui_web_parity_fb_hash_lo(uint32_t handle) {
    web_instance_t *st = lookup_inst(handle);
    return st != nullptr ? st->parity_fb_hash_lo : 0U;
}

/* Microbenchmarks */
WASM_EXPORT double gpui_wasm_bench_blend_us(uint32_t pixels, uint32_t use_simd) {
    if (pixels == 0U || pixels > 2073600U) { pixels = 518400U; }
    uint32_t *buf = (uint32_t *)aligned_alloc(64U, (size_t)pixels * sizeof(uint32_t));
    if (buf == nullptr) { return -1.0; }
    memset(buf, 0x30, (size_t)pixels * sizeof(uint32_t));
    uint32_t solid = gpui_rgba8_premultiply(gpui_rgba8(59U, 130U, 246U, 140U));
    const gpui_simd_ops_t *ops = use_simd != 0U ? gpui_simd_get() : gpui_simd_get_for_level(GPUI_SIMD_LEVEL_SCALAR);
    ops->blend_solid_rgba8(buf, solid, pixels);
    uint64_t t0 = gpui_time_now_ns();
    for (uint32_t r = 0U; r < 10U; ++r) {
        ops->blend_solid_rgba8(buf, solid, pixels);
    }
    uint64_t t1 = gpui_time_now_ns();
    volatile uint32_t sink = buf[pixels - 1U];
    (void)sink;
    free(buf);
    return (double)(t1 - t0) / (10.0 * 1e3);
}

WASM_EXPORT double gpui_wasm_bench_layout_us(uint32_t groups, uint32_t leaves_per_group) {
    /* Keep public benchmark inputs bounded before allocating the tree. */
    if (groups == 0U || groups > 100000U || leaves_per_group >= 100000U / groups) {
        return -1.0;
    }
    uint32_t total = 1U + groups + groups * leaves_per_group;
    gpui_allocator_t alloc = gpui_allocator_system();
    gpui_layout_engine_t *le = gpui_layout_create(total, alloc);
    if (le == nullptr) { return -1.0; }
    gpui_layout_style_t rs = gpui_layout_style_default();
    rs.flex_dir = GPUI_FLEX_COL;
    gpui_layout_id_t root = 0U;
    (void)gpui_layout_add_node(le, GPUI_LAYOUT_INVALID, &rs, &root);
    for (uint32_t g = 0U; g < groups; ++g) {
        gpui_layout_style_t gs = gpui_layout_style_default();
        gs.height = 32.0f;
        gpui_layout_id_t grp = 0U;
        (void)gpui_layout_add_node(le, root, &gs, &grp);
        for (uint32_t i = 0U; i < leaves_per_group; ++i) {
            gpui_layout_style_t ls = gpui_layout_style_default();
            ls.width = 24.0f;
            gpui_layout_id_t leaf = 0U;
            (void)gpui_layout_add_node(le, grp, &ls, &leaf);
        }
    }
    if (gpui_layout_node_count(le) != total || gpui_layout_compute(le, root, 1280.0f, 720.0f) != GPUI_OK) {
        gpui_layout_destroy(le);
        return -1.0;
    }
    /* Batch computations above browser clock resolution. Each resize changes
       the root constraint, so an unchanged root cannot satisfy the next run. */
    uint32_t rounds = 1000000U / total;
    if (rounds > 1024U) { rounds = 1024U; }
    uint64_t t0 = gpui_time_now_ns();
    for (uint32_t i = 0U; i < rounds; ++i) {
        if (gpui_layout_compute(le, root, (i & 1U) ? 1280.0f : 1281.0f, 720.0f) != GPUI_OK) {
            gpui_layout_destroy(le);
            return -1.0;
        }
    }
    uint64_t t1 = gpui_time_now_ns();
    gpui_layout_destroy(le);
    return (double)(t1 - t0) / ((double)rounds * 1e3);
}

WASM_EXPORT double gpui_wasm_bench_vlist_us(uint32_t items) {
    if (items < 1000U || items > 1000000U) { items = 200000U; }
    gpui_virtual_list_t vl;
    if (gpui_vlist_init(&vl, items, 28.0, 900.0f, 5U, gpui_allocator_system()) != GPUI_OK) { return -1.0; }
    uint64_t t0 = gpui_time_now_ns();
    uint64_t acc = 0U;
    /* Repeat the same trace under one clock interval. Resetting r preserves
       the original offset distribution and keeps r * 19937 in uint32_t. */
    const uint32_t seeks = 4000U;
    const uint32_t passes = 64U;
    for (uint32_t pass = 0U; pass < passes; ++pass) {
        for (uint32_t r = 0U; r < seeks; ++r) {
            gpui_vlist_scroll_to(&vl, (double)((r * 19937U) % (items * 20U)));
            gpui_visible_range_t vr = gpui_vlist_visible_range(&vl);
            acc += vr.start_index + vr.end_index;
        }
    }
    uint64_t t1 = gpui_time_now_ns();
    volatile uint64_t sink = acc;
    (void)sink;
    gpui_vlist_destroy(&vl);
    if (t1 <= t0) { return -1.0; }
    return (double)(t1 - t0) / ((double)(passes * seeks) * 1e3);
}

/* Self-contained in-WASM verification test (returns 0 on full PASS) */
WASM_EXPORT int32_t gpui_wasm_self_test(void) {
    const gpui_simd_ops_t *sc = gpui_simd_get_for_level(GPUI_SIMD_LEVEL_SCALAR);
    const gpui_simd_ops_t *ac = gpui_simd_get();
    uint32_t a[37], b[37];
    for (size_t i = 0U; i < 37U; ++i) { a[i] = b[i] = 0xFF203040U + (uint32_t)i; }
    uint32_t col = gpui_rgba8_premultiply(gpui_rgba8(200U, 100U, 50U, 160U));
    sc->blend_solid_rgba8(a, col, 37U);
    ac->blend_solid_rgba8(b, col, 37U);
    if (memcmp(a, b, sizeof(a)) != 0) { return 1; }

    /* Multi-instance isolation & idle-frame skip test */
    uint32_t h1 = gpui_web_create(640U, 360U, 1.0f);
    uint32_t h2 = gpui_web_create(480U, 300U, 1.0f);
    if (h1 == 0U || h2 == 0U || h1 == h2) { return 2; }

    /* Step without input -> MUST skip frame (idle sleep = 0) */
    int32_t idle_rc = gpui_web_step(h1, 16.0);
    if (idle_rc != 0) { gpui_web_destroy(h1); gpui_web_destroy(h2); return 3; }

    /* Trigger button click -> MUST render with 0 steady-state heap allocs */
    (void)gpui_web_pointer(h1, 100.0f, 70.0f, 0U, 1U);
    int32_t click_rc = gpui_web_step(h1, 32.0);
    if ((click_rc & 1) == 0 || gpui_web_last_frame_allocs(h1) != 0U) {
        gpui_web_destroy(h1); gpui_web_destroy(h2); return 4;
    }

    /* Parity trace check */
    int32_t prc = gpui_web_run_parity_trace(h2);
    gpui_web_destroy(h1);
    gpui_web_destroy(h2);
    return prc == 0 ? 0 : 5;
}
