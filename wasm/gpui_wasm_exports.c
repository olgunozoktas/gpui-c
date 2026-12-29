/*
 * GPUI-C WebAssembly Public Export Bridge — Web ABI v2
 * - Multi-instance handle-based architecture (zero global singleton; supports multiple canvases)
 * - Uses GPUI_PLATFORM_WEB behind gpui_platform_vtable_t
 * - Shares examples/animated_dashboard_scene.c identically across all 6 build configurations
 * - Strict GSAP-C compile-time isolation: when GPUI_HAS_GSAP is 0, ZERO gsap exports or code exist!
 * - Zero Node.js, Zero Emscripten, single import (env.now_ms)
 */
#include "gpui/gpui.h"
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
#define COMP_TABS        106U
#define COMP_ACCORDION   107U
#define COMP_DIALOG      108U
#define COMP_TOAST       109U
#define COMP_VLIST       110U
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
    gpui_data_table_t table;
    gpui_code_editor_t editor;
    gpui_dock_tree_t dock;

    uint32_t scene_id;
    bool dark_mode;
    bool disabled;
    bool checked;
    bool switch_on;
    bool accordion_open;
    bool dialog_open;
    bool reduced_motion;
    uint32_t btn_variant;
    uint32_t active_tab;
    uint32_t click_count;
    uint32_t reactive_val;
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
    st->dark_mode = true;
    st->disabled = false;
    st->checked = true;
    st->switch_on = true;
    st->accordion_open = true;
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

static void paint_single_component(web_instance_t *st, gpui_widget_ctx_t *ctx, float w, float h) {
    const gpui_theme_t *th = ctx->theme;
    gpui_window_t *win = ctx->win;
    gpui_quad_t card = {
        .bounds = {16.0f, 16.0f, w - 32.0f, h - 32.0f},
        .bg_rgba = th->bg_surface,
        .border_rgba = th->border_subtle,
        .border_width = 1.0f,
        .corner_radius = th->radius_lg,
    };
    (void)gpui_scene_push_quad(gpui_window_scene(win), &card);

    switch (st->scene_id) {
        case COMP_BUTTON: {
            (void)gpui_window_paint_text(win, 36.0f, 34.0f, "GPUI-Kit Button (Live ISO C23 WASM)", 35U, th->font_size_md, th->text_primary);
            if (gpui_kit_button(ctx, 1001ULL, (gpui_rect_f_t){36.0f, 76.0f, 220.0f, 40.0f},
                                "Click GPUI Button", (gpui_button_variant_t)(st->btn_variant % 4U), st->disabled)) {
                st->click_count += 1U;
            }
            char buf[64];
            snprintf(buf, sizeof(buf), "Clicks: %u | Variant: %u | Disabled: %u", st->click_count, st->btn_variant, st->disabled ? 1U : 0U);
            (void)gpui_window_paint_text(win, 36.0f, 134.0f, buf, strlen(buf), th->font_size_sm, th->text_secondary);
            break;
        }
        case COMP_CHECKBOX: {
            (void)gpui_window_paint_text(win, 36.0f, 34.0f, "GPUI-Kit Checkbox", 17U, th->font_size_md, th->text_primary);
            if (gpui_kit_checkbox(ctx, 1002ULL, (gpui_rect_f_t){36.0f, 78.0f, 260.0f, 32.0f}, "Enable Tile CSR Binning", &st->checked)) {
                st->click_count += 1U;
            }
            char buf[64];
            snprintf(buf, sizeof(buf), "checked=%s | toggles=%u", st->checked ? "true" : "false", st->click_count);
            (void)gpui_window_paint_text(win, 36.0f, 128.0f, buf, strlen(buf), th->font_size_sm, th->text_secondary);
            break;
        }
        case COMP_SWITCH: {
            (void)gpui_window_paint_text(win, 36.0f, 34.0f, "GPUI-Kit Switch", 15U, th->font_size_md, th->text_primary);
            if (gpui_kit_switch(ctx, 1003ULL, (gpui_rect_f_t){36.0f, 78.0f, 260.0f, 32.0f}, "Zero-Copy Present", &st->switch_on)) {
                st->click_count += 1U;
            }
            char buf[64];
            snprintf(buf, sizeof(buf), "on=%s | toggles=%u", st->switch_on ? "true" : "false", st->click_count);
            (void)gpui_window_paint_text(win, 36.0f, 128.0f, buf, strlen(buf), th->font_size_sm, th->text_secondary);
            break;
        }
        case COMP_SLIDER: {
            (void)gpui_window_paint_text(win, 36.0f, 34.0f, "GPUI-Kit Slider (Drag or Use Controls)", 38U, th->font_size_md, th->text_primary);
            (void)gpui_kit_slider(ctx, 1004ULL, (gpui_rect_f_t){36.0f, 84.0f, w - 72.0f, 28.0f}, st->slider_min, st->slider_max, &st->slider_val);
            float frac = (st->slider_max > st->slider_min) ? (st->slider_val - st->slider_min) / (st->slider_max - st->slider_min) : 0.0f;
            gpui_kit_progress(ctx, 1005ULL, (gpui_rect_f_t){36.0f, 126.0f, w - 72.0f, 10.0f}, frac);
            char buf[64];
            snprintf(buf, sizeof(buf), "value=%.1f (range %.0f..%.0f)", (double)st->slider_val, (double)st->slider_min, (double)st->slider_max);
            (void)gpui_window_paint_text(win, 36.0f, 152.0f, buf, strlen(buf), th->font_size_sm, th->text_secondary);
            break;
        }
        case COMP_PROGRESS: {
            (void)gpui_window_paint_text(win, 36.0f, 34.0f, "GPUI-Kit Progress Bar", 21U, th->font_size_md, th->text_primary);
            gpui_kit_progress(ctx, 1006ULL, (gpui_rect_f_t){36.0f, 84.0f, w - 72.0f, 16.0f}, st->progress_frac);
            char buf[64];
            snprintf(buf, sizeof(buf), "Completion: %.0f%%", (double)(st->progress_frac * 100.0f));
            (void)gpui_window_paint_text(win, 36.0f, 118.0f, buf, strlen(buf), th->font_size_sm, th->text_secondary);
            break;
        }
        case COMP_BADGE: {
            (void)gpui_window_paint_text(win, 36.0f, 34.0f, "GPUI-Kit Semantic Badges", 24U, th->font_size_md, th->text_primary);
            gpui_kit_badge(ctx, (gpui_rect_f_t){36.0f, 80.0f, 140.0f, 28.0f}, "ISO C23 Core", th->accent_primary, th->accent_primary_fg);
            gpui_kit_badge(ctx, (gpui_rect_f_t){188.0f, 80.0f, 140.0f, 28.0f}, "0 Heap/Frame", th->accent_success, th->accent_primary_fg);
            gpui_kit_badge(ctx, (gpui_rect_f_t){340.0f, 80.0f, 140.0f, 28.0f}, "Bounded OOM", th->accent_warning, th->accent_primary_fg);
            gpui_kit_badge(ctx, (gpui_rect_f_t){492.0f, 80.0f, 120.0f, 28.0f}, "Alert Badge", th->accent_danger, th->accent_primary_fg);
            break;
        }
        case COMP_TABS: {
            static const char *const kTabLabels[] = {"Overview", "Benchmarks", "Formal Proof", "ABI"};
            (void)gpui_window_paint_text(win, 36.0f, 34.0f, "GPUI-Kit Tabs", 13U, th->font_size_md, th->text_primary);
            (void)gpui_kit_tabs(ctx, 1010ULL, (gpui_rect_f_t){36.0f, 74.0f, w - 72.0f, 36.0f}, kTabLabels, 4U, &st->active_tab);
            char buf[64];
            snprintf(buf, sizeof(buf), "Active Tab #%u: %s", st->active_tab, kTabLabels[st->active_tab % 4U]);
            (void)gpui_window_paint_text(win, 36.0f, 134.0f, buf, strlen(buf), th->font_size_sm, th->text_secondary);
            break;
        }
        case COMP_ACCORDION: {
            (void)gpui_window_paint_text(win, 36.0f, 34.0f, "GPUI-Kit Accordion", 18U, th->font_size_md, th->text_primary);
            (void)gpui_kit_accordion_header(ctx, 1020ULL, (gpui_rect_f_t){36.0f, 74.0f, w - 72.0f, 36.0f}, "Frame Arena Details", &st->accordion_open);
            if (st->accordion_open) {
                (void)gpui_window_paint_text(win, 48.0f, 124.0f, "Double-buffered arena flips per frame with 0 heap allocations.", 62U, th->font_size_sm, th->text_secondary);
            }
            break;
        }
        case COMP_DIALOG: {
            (void)gpui_window_paint_text(win, 36.0f, 34.0f, "GPUI-Kit Dialog Overlay", 23U, th->font_size_md, th->text_primary);
            if (gpui_kit_button(ctx, 1030ULL, (gpui_rect_f_t){36.0f, 76.0f, 180.0f, 34.0f},
                                st->dialog_open ? "Close Dialog" : "Open Dialog", GPUI_BTN_PRIMARY, false)) {
                st->dialog_open = !st->dialog_open;
                st->click_count += 1U;
            }
            if (st->dialog_open) {
                gpui_rect_f_t mb = {w * 0.5f - 165.0f, h * 0.5f - 65.0f, 330.0f, 130.0f};
                gpui_kit_dialog_overlay(ctx, 1031ULL, (gpui_rect_f_t){0.0f, 0.0f, w, h}, mb, "Confirm Build", "Offline verified WASM build ready.");
                if (gpui_kit_button(ctx, 1032ULL, (gpui_rect_f_t){mb.x + mb.w - 96.0f, mb.y + mb.h - 38.0f, 80.0f, 26.0f}, "Dismiss", GPUI_BTN_PRIMARY, false)) {
                    st->dialog_open = false;
                }
            }
            break;
        }
        case COMP_TOAST: {
            (void)gpui_window_paint_text(win, 36.0f, 34.0f, "GPUI-Kit Toast Notification", 27U, th->font_size_md, th->text_primary);
            gpui_kit_toast(ctx, (gpui_rect_f_t){36.0f, 80.0f, 320.0f, 44.0f}, "SHA-256 Verified Offline Package", th->accent_success);
            gpui_kit_toast(ctx, (gpui_rect_f_t){36.0f, 138.0f, 320.0f, 44.0f}, "Idle-frame sleep active (0 wakeups)", th->accent_primary);
            break;
        }
        case COMP_VLIST: {
            gpui_visible_range_t vr = gpui_vlist_visible_range(&st->vlist_1m);
            char hdr[96];
            snprintf(hdr, sizeof(hdr), "VirtualList: 1,000,000 logical rows | visible [%zu..%zu]", vr.start_index, vr.end_index);
            (void)gpui_window_paint_text(win, 30.0f, 28.0f, hdr, strlen(hdr), th->font_size_sm, th->text_primary);
            float y = 56.0f;
            for (size_t idx = vr.start_index; idx < vr.end_index && y + 24.0f < h - 22.0f; ++idx) {
                gpui_quad_t r = {
                    .bounds = {30.0f, y, w - 60.0f, 22.0f},
                    .bg_rgba = (idx % 2U == 0U) ? th->bg_elevated : th->bg_canvas,
                    .border_rgba = th->border_subtle,
                    .border_width = 1.0f,
                    .corner_radius = 3.0f,
                };
                (void)gpui_scene_push_quad(gpui_window_scene(win), &r);
                char row_t[64];
                snprintf(row_t, sizeof(row_t), "Item #%zu  (O(log N) Fenwick prefix offset)", idx);
                (void)gpui_window_paint_text(win, 40.0f, y + 5.0f, row_t, strlen(row_t), th->font_size_sm, th->text_secondary);
                y += 24.0f;
            }
            break;
        }
        case COMP_TABLE: {
            gpui_table_paint_chrome(ctx, &st->table, (gpui_rect_f_t){28.0f, 28.0f, w - 56.0f, h - 56.0f});
            break;
        }
        case COMP_EDITOR: {
            gpui_editor_paint(ctx, &st->editor, (gpui_rect_f_t){28.0f, 28.0f, w - 56.0f, h - 56.0f});
            break;
        }
        case COMP_DOCK: {
            st->dock.nodes[0].ratio = st->dock_ratio;
            gpui_dock_layout(&st->dock, (gpui_rect_f_t){24.0f, 24.0f, w - 48.0f, h - 48.0f});
            gpui_dock_paint(ctx, &st->dock);
            break;
        }
        case COMP_LAYOUT: {
            (void)gpui_window_paint_text(win, 36.0f, 30.0f, "SoA Flexbox Layout Engine (Live Gap & Constraints)", 50U, th->font_size_sm, th->text_primary);
            float gap = st->layout_gap;
            float bx = 36.0f;
            float bw = (w - 72.0f - gap * 3.0f) / 4.0f;
            for (uint32_t i = 0U; i < 4U; ++i) {
                gpui_quad_t q = {
                    .bounds = {bx + (float)i * (bw + gap), 68.0f, bw, h - 110.0f},
                    .bg_rgba = (i % 2U == 0U) ? th->accent_primary : th->bg_elevated,
                    .border_rgba = th->border_focus,
                    .border_width = 1.0f,
                    .corner_radius = 6.0f,
                };
                (void)gpui_scene_push_quad(gpui_window_scene(win), &q);
                char btxt[32];
                snprintf(btxt, sizeof(btxt), "Flex #%u", i + 1U);
                (void)gpui_window_paint_text(win, bx + (float)i * (bw + gap) + 10.0f, 82.0f, btxt, strlen(btxt), th->font_size_sm, th->text_primary);
            }
            break;
        }
        case COMP_TEXT: {
            (void)gpui_window_paint_text(win, 36.0f, 34.0f, "Deterministic Glyph Atlas & Text Shaping", 40U, th->font_size_md, th->text_primary);
            (void)gpui_window_paint_text(win, 36.0f, 76.0f, "ASCII 0x20..0x7E embedded 5x7 crisp bitmap atlas (0 network fonts)", 66U, th->font_size_sm, th->text_secondary);
            (void)gpui_window_paint_text(win, 36.0f, 108.0f, "Native profile adds FreeType2 + HarfBuzz + FriBidi RTL/Unicode.", 63U, th->font_size_sm, th->text_secondary);
            break;
        }
        case COMP_REACTIVE: {
            (void)gpui_window_paint_text(win, 36.0f, 34.0f, "Reactive Entity DAG & Fine-Grained Epoch Flush", 46U, th->font_size_sm, th->text_primary);
            if (gpui_kit_button(ctx, 1040ULL, (gpui_rect_f_t){36.0f, 72.0f, 180.0f, 34.0f}, "Notify Entity (+1)", GPUI_BTN_PRIMARY, false)) {
                st->reactive_val += 1U;
            }
            char rbuf[96];
            snprintf(rbuf, sizeof(rbuf), "Entity Value: %u | Derived (x2): %u | Idle skips: %u", st->reactive_val, st->reactive_val * 2U, st->idle_skips);
            (void)gpui_window_paint_text(win, 36.0f, 126.0f, rbuf, strlen(rbuf), th->font_size_sm, th->text_secondary);
            break;
        }
        case COMP_THEME: {
            (void)gpui_window_paint_text(win, 36.0f, 34.0f, "Semantic Design Tokens (Dark / Light)", 37U, th->font_size_md, th->text_primary);
            (void)gpui_kit_switch(ctx, 1050ULL, (gpui_rect_f_t){36.0f, 72.0f, 220.0f, 28.0f}, "Dark Mode Token Set", &st->dark_mode);
            uint32_t swatches[5] = {th->accent_primary, th->accent_success, th->accent_warning, th->accent_danger, th->bg_elevated};
            for (uint32_t i = 0U; i < 5U; ++i) {
                gpui_quad_t sw = {
                    .bounds = {36.0f + (float)i * 76.0f, 118.0f, 64.0f, 44.0f},
                    .bg_rgba = swatches[i],
                    .border_rgba = th->border_subtle,
                    .border_width = 1.0f,
                    .corner_radius = 6.0f,
                };
                (void)gpui_scene_push_quad(gpui_window_scene(win), &sw);
            }
            break;
        }
        case COMP_A11Y: {
            (void)gpui_window_paint_text(win, 36.0f, 34.0f, "Accessibility Tree (Mirrored to Semantic DOM)", 45U, th->font_size_sm, th->text_primary);
            if (gpui_kit_button(ctx, 1060ULL, (gpui_rect_f_t){36.0f, 74.0f, 190.0f, 34.0f}, "Accessible Action", GPUI_BTN_PRIMARY, false)) {
                st->click_count += 1U;
            }
            (void)gpui_kit_checkbox(ctx, 1061ULL, (gpui_rect_f_t){240.0f, 78.0f, 200.0f, 28.0f}, "Screen Reader Live", &st->checked);
            char abuf[64];
            snprintf(abuf, sizeof(abuf), "A11y nodes pushed this frame: %u", st->a11y.count);
            (void)gpui_window_paint_text(win, 36.0f, 130.0f, abuf, strlen(abuf), th->font_size_sm, th->text_secondary);
            break;
        }
        case COMP_ANIM_LAB: {
#if defined(GPUI_HAS_GSAP) && GPUI_HAS_GSAP
            const char *lab_title = "GSAP-C Animation Lab (Single Monotonic Clock)";
#else
            const char *lab_title = "Built-in Animation Lab (Single Monotonic Clock)";
#endif
            (void)gpui_window_paint_text(win, 36.0f, 30.0f, lab_title, strlen(lab_title), th->font_size_sm, th->text_primary);
            gpui_quad_t track = {
                .bounds = {32.0f, 74.0f, w - 64.0f, 62.0f},
                .bg_rgba = th->bg_canvas,
                .border_rgba = th->border_subtle,
                .border_width = 1.0f,
                .corner_radius = 8.0f,
            };
            (void)gpui_scene_push_quad(gpui_window_scene(win), &track);
            double cl_op = st->anim_box_opacity;
            if (cl_op < 0.0) { cl_op = 0.0; }
            if (cl_op > 1.0) { cl_op = 1.0; }
            uint8_t a8 = (uint8_t)(cl_op * 255.0 + 0.5);
            uint32_t col = (th->accent_primary & 0x00FFFFFFU) | ((uint32_t)a8 << 24U);
            gpui_quad_t box = {
                .bounds = {(float)st->anim_box_x, 84.0f, 52.0f, 42.0f},
                .bg_rgba = col,
                .border_rgba = th->accent_success,
                .border_width = 2.0f,
                .corner_radius = 6.0f,
            };
            (void)gpui_scene_push_quad(gpui_window_scene(win), &box);
            char abuf[96];
            snprintf(abuf, sizeof(abuf), "x=%.1f | dur=%.2fs | ease=%u | callbacks=%u", st->anim_box_x, st->anim_duration, st->anim_ease, st->anim_events_fired);
            (void)gpui_window_paint_text(win, 36.0f, 152.0f, abuf, strlen(abuf), th->font_size_sm, th->text_secondary);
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
        st->dash.ptr_x = st->ptr_x;
        st->dash.ptr_y = st->ptr_y;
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
        .pointer_x = st->ptr_x,
        .pointer_y = st->ptr_y,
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
        gpui_table_paint_chrome(&ctx, &st->table, (gpui_rect_f_t){16.0f, 16.0f, (float)w - 32.0f, (float)h - 32.0f});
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
WASM_EXPORT uint32_t gpui_web_a11y_count(uint32_t handle);
WASM_EXPORT uint32_t gpui_web_a11y_role(uint32_t handle, uint32_t index);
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
    gpui_table_destroy(&st->table);
    gpui_vlist_destroy(&st->vlist_1m);
    gpui_a11y_destroy(&st->a11y);
    if (st->win != nullptr) { gpui_window_destroy(st->win); }
    if (st->app != nullptr) { gpui_app_destroy(st->app); }
    if (st->dbg != nullptr) { gpui_debug_allocator_destroy(st->dbg); }
    uint32_t gen = st->generation;
    memset(st, 0, sizeof(*st));
    st->generation = gen;
}

WASM_EXPORT uint32_t gpui_web_create(uint32_t width, uint32_t height, float dpr) {
    if (width < 240U) { width = 800U; }
    if (height < 160U) { height = 500U; }
    if (width > 2560U) { width = 2560U; }
    if (height > 1600U) { height = 1600U; }
    if (!(dpr > 0.0f && dpr <= 4.0f)) { dpr = 1.0f; }

    uint32_t slot = GPUI_WEB_MAX_INSTANCES;
    for (uint32_t i = 0U; i < GPUI_WEB_MAX_INSTANCES; ++i) {
        if (!g_instances[i].in_use) { slot = i; break; }
    }
    if (slot == GPUI_WEB_MAX_INSTANCES) { return 0U; }

    web_instance_t *st = &g_instances[slot];
    uint32_t next_gen = st->generation + 1U;
    if (next_gen == 0U) { next_gen = 1U; }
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
    if (gpui_a11y_init(&st->a11y, 128U, alloc) != GPUI_OK ||
        gpui_vlist_init(&st->vlist_1m, 1000000U, 24.0, 260.0f, 3U, alloc) != GPUI_OK ||
        gpui_dash_init(&st->dash, alloc) != GPUI_OK) {
        destroy_inst_fields(st);
        return 0U;
    }

#if defined(GPUI_HAS_GSAP) && GPUI_HAS_GSAP
    (void)gpui_gsap_bind(st->dash.gsap, 7777ULL, &st->anim_lab_binding);
#endif

    gpui_table_column_t cols[3] = {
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
    if (gpui_table_init(&st->table, cols, 3U, 100000U, 24.0f, 320.0f, alloc) != GPUI_OK ||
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

    /* Initial frame */
    bool rendered = false, needs = false;
    (void)gpui_window_step_frame_timed(st->win, 0.0, st->theme_dark.bg_canvas, &rendered, &needs);
    return (next_gen << 16U) | (slot + 1U);
}

WASM_EXPORT void gpui_web_destroy(uint32_t handle) {
    web_instance_t *st = lookup_inst(handle);
    if (st == nullptr) { return; }
    destroy_inst_fields(st);
}

WASM_EXPORT int32_t gpui_web_resize(uint32_t handle, uint32_t width, uint32_t height, float dpr) {
    web_instance_t *st = lookup_inst(handle);
    if (st == nullptr || width == 0U || height == 0U || width > 2560U || height > 1600U) { return -1; }
    if (!(dpr > 0.0f && dpr <= 4.0f)) { dpr = 1.0f; }
    return gpui_window_resize(st->win, width, height, dpr) == GPUI_OK ? 0 : -2;
}

WASM_EXPORT int32_t gpui_web_select_scene(uint32_t handle, uint32_t scene_id) {
    web_instance_t *st = lookup_inst(handle);
    if (st == nullptr) { return -1; }
    st->scene_id = scene_id;
    gpui_window_invalidate(st->win);
    return 0;
}

WASM_EXPORT int32_t gpui_web_pointer(uint32_t handle, float x, float y, uint32_t down, uint32_t clicked) {
    web_instance_t *st = lookup_inst(handle);
    if (st == nullptr) { return -1; }
    st->ptr_x = x;
    st->ptr_y = y;
    st->ptr_down = (down != 0U);
    st->ptr_clicked = (clicked != 0U);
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
        case PROP_ACTIVE_TAB: st->active_tab = (uint32_t)(val < 0 ? 0 : val); break;
        case PROP_ACCORDION_OPEN: st->accordion_open = (val != 0); break;
        case PROP_DIALOG_OPEN: st->dialog_open = (val != 0); break;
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
        case PROP_SLIDER_MIN: st->slider_min = val; break;
        case PROP_SLIDER_MAX: st->slider_max = val > st->slider_min ? val : st->slider_min + 1.0f; break;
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
        case PROP_ACCORDION_OPEN: return st->accordion_open ? 1 : 0;
        case PROP_DIALOG_OPEN: return st->dialog_open ? 1 : 0;
        case PROP_BTN_VARIANT: return (int32_t)st->btn_variant;
        case PROP_REDUCED_MOTION: return st->reduced_motion ? 1 : 0;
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
        case ACT_RESET: reset_instance_props(st); break;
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

    st->ptr_clicked = false;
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
    if (st == nullptr) { return 0U; }
    uint32_t w = 0U, h = 0U;
    const uint32_t *fb = gpui_renderer_framebuffer(gpui_window_renderer(st->win), &w, &h);
    return (uint32_t)(uintptr_t)fb;
}
WASM_EXPORT uint32_t gpui_web_fb_width(uint32_t handle) {
    web_instance_t *st = lookup_inst(handle);
    if (st == nullptr) { return 0U; }
    uint32_t w = 0U, h = 0U;
    (void)gpui_renderer_framebuffer(gpui_window_renderer(st->win), &w, &h);
    return w;
}
WASM_EXPORT uint32_t gpui_web_fb_height(uint32_t handle) {
    web_instance_t *st = lookup_inst(handle);
    if (st == nullptr) { return 0U; }
    uint32_t w = 0U, h = 0U;
    (void)gpui_renderer_framebuffer(gpui_window_renderer(st->win), &w, &h);
    return h;
}
WASM_EXPORT uint32_t gpui_web_fb_hash_lo(uint32_t handle) {
    web_instance_t *st = lookup_inst(handle);
    return st != nullptr ? (uint32_t)gpui_renderer_framebuffer_hash(gpui_window_renderer(st->win)) : 0U;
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
    const uint32_t rounds = 4000U;
    for (uint32_t r = 0U; r < rounds; ++r) {
        gpui_vlist_scroll_to(&vl, (double)((r * 19937U) % (items * 20U)));
        gpui_visible_range_t vr = gpui_vlist_visible_range(&vl);
        acc += vr.start_index + vr.end_index;
    }
    uint64_t t1 = gpui_time_now_ns();
    volatile uint64_t sink = acc;
    (void)sink;
    gpui_vlist_destroy(&vl);
    return (double)(t1 - t0) / ((double)rounds * 1e3);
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
