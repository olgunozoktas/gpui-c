#include "animated_dashboard_scene.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

static uint8_t clamp_u8(double v) {
    if (v <= 0.0) { return 0U; }
    if (v >= 255.0) { return 255U; }
    return (uint8_t)(v + 0.5);
}

static void record_dash_trace(gpui_dash_state_t *st, uint64_t token, uint32_t active_tweens) {
    if (st->trace_count >= 256U) {
        return;
    }
    st->trace[st->trace_count++] = (gpui_dash_trace_point_t){
        .frame_token = token,
        .sidebar_w = st->sidebar_w,
        .dialog_opacity = st->dialog_opacity,
        .bar_h0 = st->bar_heights[0],
        .hover_r = st->cta_color_r,
        .active_tweens = active_tweens,
        .reduced_motion = st->reduced_motion,
        .dialog_open = st->dialog_open,
    };
}

gpui_status_t gpui_dash_init(gpui_dash_state_t *st, gpui_allocator_t alloc) {
    if (st == nullptr) { return GPUI_ERR_INVALID_ARG; }
    memset(st, 0, sizeof(*st));
    st->alloc = alloc;
    st->theme_dark = gpui_kit_theme_dark();
    st->theme_light = gpui_kit_theme_light();
    st->dark_mode = true;
    st->sidebar_expanded = true;
    st->sidebar_w = 220.0;
    st->dialog_opacity = 0.0;
    st->dialog_y = 40.0;
    st->cta_color_r = 59.0;
    st->cta_color_g = 130.0;
    st->cta_color_b = 246.0;

    static const double kInitBars[GPUI_DASH_BAR_COUNT] = {48.0, 92.0, 128.0, 76.0, 144.0, 108.0};
    for (uint32_t i = 0U; i < GPUI_DASH_BAR_COUNT; ++i) {
        st->bar_heights[i] = kInitBars[i];
        st->fb_bars[i] = (gpui_spring_state_t){
            .position = (float)kInitBars[i],
            .velocity = 0.0f,
            .target = (float)kInitBars[i],
            .stiffness = 260.0f,
            .damping = 24.0f,
            .settled = true,
        };
    }
    st->fb_sidebar = (gpui_spring_state_t){
        .position = 220.0f, .velocity = 0.0f, .target = 220.0f, .stiffness = 280.0f, .damping = 26.0f, .settled = true
    };
    st->fb_dialog_op = (gpui_spring_state_t){
        .position = 0.0f, .velocity = 0.0f, .target = 0.0f, .stiffness = 300.0f, .damping = 28.0f, .settled = true
    };

    gpui_status_t rc = gpui_a11y_init(&st->a11y, 128U, alloc);
    if (rc != GPUI_OK) { return rc; }
    rc = gpui_vlist_init(&st->vlist, 100000U, 26.0, 190.0f, 2U, alloc);
    if (rc != GPUI_OK) {
        gpui_a11y_destroy(&st->a11y);
        return rc;
    }

#if defined(GPUI_HAS_GSAP) && GPUI_HAS_GSAP
    gpui_gsap_config_t gcfg = gpui_gsap_config_default();
    gcfg.max_bindings = 128U;
    gcfg.max_tweens = 256U;
    gcfg.max_events = 256U;
    gcfg.trace_capacity = 512U;
    st->gsap = gpui_gsap_create(&gcfg, alloc);
    if (st->gsap == nullptr) {
        gpui_vlist_destroy(&st->vlist);
        gpui_a11y_destroy(&st->a11y);
        return GPUI_ERR_OUT_OF_MEMORY;
    }
    (void)gpui_gsap_bind(st->gsap, 1ULL, &st->b_sidebar);
    (void)gpui_gsap_set(st->gsap, st->b_sidebar, GPUI_GSAP_PROP_WIDTH, st->sidebar_w);
    (void)gpui_gsap_bind(st->gsap, 2ULL, &st->b_dialog);
    (void)gpui_gsap_set(st->gsap, st->b_dialog, GPUI_GSAP_PROP_OPACITY, 0.0);
    (void)gpui_gsap_set(st->gsap, st->b_dialog, GPUI_GSAP_PROP_Y, 40.0);
    (void)gpui_gsap_bind(st->gsap, 3ULL, &st->b_cta);
    (void)gpui_gsap_set(st->gsap, st->b_cta, GPUI_GSAP_PROP_COLOR_R, st->cta_color_r);
    (void)gpui_gsap_set(st->gsap, st->b_cta, GPUI_GSAP_PROP_COLOR_G, st->cta_color_g);
    (void)gpui_gsap_set(st->gsap, st->b_cta, GPUI_GSAP_PROP_COLOR_B, st->cta_color_b);
    for (uint32_t i = 0U; i < GPUI_DASH_BAR_COUNT; ++i) {
        (void)gpui_gsap_bind(st->gsap, 100ULL + i, &st->b_bars[i]);
        (void)gpui_gsap_set(st->gsap, st->b_bars[i], GPUI_GSAP_PROP_HEIGHT, st->bar_heights[i]);
    }
    for (uint32_t i = 0U; i < GPUI_DASH_VISIBLE_ROWS; ++i) {
        (void)gpui_gsap_bind(st->gsap, 200ULL + i, &st->b_rows[i]);
        (void)gpui_gsap_set(st->gsap, st->b_rows[i], GPUI_GSAP_PROP_OPACITY, 1.0);
        st->bound_row_indices[i] = i;
    }
#endif
    return GPUI_OK;
}

void gpui_dash_destroy(gpui_dash_state_t *st) {
    if (st == nullptr) { return; }
#if defined(GPUI_HAS_GSAP) && GPUI_HAS_GSAP
    if (st->gsap != nullptr) {
        gpui_gsap_destroy(st->gsap);
        st->gsap = nullptr;
    }
#endif
    gpui_vlist_destroy(&st->vlist);
    gpui_a11y_destroy(&st->a11y);
}

void gpui_dash_toggle_sidebar(gpui_dash_state_t *st) {
    if (st == nullptr) { return; }
    st->sidebar_expanded = !st->sidebar_expanded;
    double target_w = st->sidebar_expanded ? 220.0 : 68.0;
#if defined(GPUI_HAS_GSAP) && GPUI_HAS_GSAP
    gpui_gsap_prop_target_t pt = {.prop = GPUI_GSAP_PROP_WIDTH, .to_value = target_w};
    gpui_gsap_tween_opts_t opts = gpui_gsap_tween_opts_default(0.32);
    opts.ease = GPUI_GSAP_EASE_POWER3_OUT;
    opts.overwrite = GPUI_GSAP_OVERWRITE_AUTO;
    (void)gpui_gsap_to(st->gsap, st->b_sidebar, &pt, 1U, &opts, &st->tw_sidebar);
#else
    if (st->reduced_motion) {
        st->sidebar_w = target_w;
        st->fb_sidebar.position = (float)target_w;
        st->fb_sidebar.target = (float)target_w;
        st->fb_sidebar.settled = true;
    } else {
        st->fb_sidebar.target = (float)target_w;
        st->fb_sidebar.settled = false;
    }
#endif
}

void gpui_dash_reverse_sidebar(gpui_dash_state_t *st) {
    if (st == nullptr) { return; }
#if defined(GPUI_HAS_GSAP) && GPUI_HAS_GSAP
    if (gpui_gsap_tween_reverse(st->gsap, st->tw_sidebar) != GPUI_OK) {
        gpui_dash_toggle_sidebar(st);
    } else {
        st->sidebar_expanded = !st->sidebar_expanded;
    }
#else
    gpui_dash_toggle_sidebar(st);
#endif
}

#define SIDEBAR_DETAILS_THRESHOLD 120.0f

#if !defined(GPUI_WEB_BUILD) && !defined(__wasm__)
static bool can_restore_focus(const gpui_dash_state_t *st, gpui_window_t *win, gpui_focus_id_t id) {
    /* Toggle is always enabled. Other controls require the expanded layout
     * after applying the same window-width cap used in paint. */
    if (id == 100ULL) return true;
    if (id < 101ULL || id > 104ULL) return false;
    uint32_t w = 0;
    gpui_window_get_size(win, &w, nullptr, nullptr);
    return (float)st->sidebar_w > SIDEBAR_DETAILS_THRESHOLD && (float)w * 0.45f > SIDEBAR_DETAILS_THRESHOLD;
}
#endif

/* Block background input immediately on open and through the visible fade-out. */
static bool dialog_blocks_input(const gpui_dash_state_t *st) {
    return st->dialog_open || st->dialog_opacity > 0.02;
}

static bool sync_dialog_input(gpui_dash_state_t *st, gpui_window_t *win) {
    bool modal = dialog_blocks_input(st);
#if !defined(GPUI_WEB_BUILD) && !defined(__wasm__)
    if (!win) return modal;
    gpui_focus_id_t current = gpui_window_focused_id(win);
    gpui_window_agent_set_modal(win, modal ? 900ULL : 0ULL);
    if (modal && !st->dialog_focus_active) {
        st->saved_focus_id = current;
        st->dialog_focus_active = true;
        gpui_window_set_focus(win, 900ULL);
    } else if (!modal && st->dialog_focus_active) {
        /* A host focus change (including blur) supersedes restoration.
         * Reapply it in the background layer once the fade has finished. */
        gpui_focus_id_t target = current;
        if (current == 900ULL || current == 901ULL) {
            target = can_restore_focus(st, win, st->saved_focus_id) ? st->saved_focus_id : GPUI_FOCUS_NONE;
        }
        st->dialog_focus_active = false;
        st->saved_focus_id = GPUI_FOCUS_NONE;
        gpui_window_set_focus(win, target);
    }
#else
    (void)win;
#endif
    return modal;
}

void gpui_dash_set_dialog(gpui_dash_state_t *st, gpui_window_t *win, bool open) {
    if (st == nullptr) { return; }
#if defined(GPUI_WEB_BUILD) || defined(__wasm__)
    if (open && !st->dialog_open && win != nullptr) {
        st->saved_focus_id = gpui_window_focused_id(win);
        gpui_window_set_focus(win, 900ULL);
    } else if (!open && st->dialog_open && win != nullptr) {
        gpui_window_set_focus(win, st->saved_focus_id);
    }
#endif
    st->dialog_open = open;
    double op = open ? 1.0 : 0.0;
    double dy = open ? 0.0 : 28.0;
#if defined(GPUI_HAS_GSAP) && GPUI_HAS_GSAP
    gpui_gsap_prop_target_t pts[2] = {
        {.prop = GPUI_GSAP_PROP_OPACITY, .to_value = op},
        {.prop = GPUI_GSAP_PROP_Y, .to_value = dy},
    };
    gpui_gsap_tween_opts_t opts = gpui_gsap_tween_opts_default(0.24);
    opts.ease = GPUI_GSAP_EASE_POWER2_OUT;
    (void)gpui_gsap_to(st->gsap, st->b_dialog, pts, 2U, &opts, &st->tw_dialog);
#else
    if (st->reduced_motion) {
        st->dialog_opacity = op;
        st->dialog_y = dy;
        st->fb_dialog_op.position = (float)op;
        st->fb_dialog_op.target = (float)op;
        st->fb_dialog_op.settled = true;
    } else {
        st->fb_dialog_op.target = (float)op;
        st->fb_dialog_op.settled = false;
    }
#endif
    (void)sync_dialog_input(st, win);
}

void gpui_dash_trigger_bars(gpui_dash_state_t *st, bool high) {
    if (st == nullptr) { return; }
    static const double kHigh[GPUI_DASH_BAR_COUNT] = {152.0, 124.0, 168.0, 138.0, 174.0, 148.0};
    static const double kLow[GPUI_DASH_BAR_COUNT] = {44.0, 82.0, 62.0, 96.0, 54.0, 74.0};
    const double *tgt = high ? kHigh : kLow;
    for (uint32_t i = 0U; i < GPUI_DASH_BAR_COUNT; ++i) {
#if defined(GPUI_HAS_GSAP) && GPUI_HAS_GSAP
        gpui_gsap_prop_target_t pt = {.prop = GPUI_GSAP_PROP_HEIGHT, .to_value = tgt[i]};
        gpui_gsap_tween_opts_t opts = gpui_gsap_tween_opts_default(0.36);
        opts.delay_sec = 0.04 * (double)i;
        opts.ease = GPUI_GSAP_EASE_EXPO_OUT;
        (void)gpui_gsap_to(st->gsap, st->b_bars[i], &pt, 1U, &opts, &st->tw_bars[i]);
#else
        if (st->reduced_motion) {
            st->bar_heights[i] = tgt[i];
            st->fb_bars[i].position = (float)tgt[i];
            st->fb_bars[i].target = (float)tgt[i];
            st->fb_bars[i].settled = true;
        } else {
            st->fb_bars[i].target = (float)tgt[i];
            st->fb_bars[i].settled = false;
        }
#endif
    }
}

void gpui_dash_set_reduced_motion(gpui_dash_state_t *st, bool enabled) {
    if (st == nullptr) { return; }
    st->reduced_motion = enabled;
#if defined(GPUI_HAS_GSAP) && GPUI_HAS_GSAP
    gpui_gsap_set_reduced_motion(st->gsap, enabled);
#endif
}

void gpui_dash_scroll_rows(gpui_dash_state_t *st, double delta_y) {
    if (st == nullptr) { return; }
    gpui_vlist_scroll_by(&st->vlist, delta_y);
    gpui_visible_range_t vr = gpui_vlist_visible_range(&st->vlist);
#if defined(GPUI_HAS_GSAP) && GPUI_HAS_GSAP
    for (uint32_t i = 0U; i < GPUI_DASH_VISIBLE_ROWS; ++i) {
        size_t logical_row = vr.start_index + i;
        if (st->bound_row_indices[i] != logical_row) {
            /* Safe row recycling: unbind old generation & rebind fresh generation! */
            (void)gpui_gsap_unbind(st->gsap, st->b_rows[i]);
            (void)gpui_gsap_bind(st->gsap, 1000ULL + (uint64_t)logical_row, &st->b_rows[i]);
            (void)gpui_gsap_set(st->gsap, st->b_rows[i], GPUI_GSAP_PROP_OPACITY, 0.35);
            gpui_gsap_prop_target_t pt = {.prop = GPUI_GSAP_PROP_OPACITY, .to_value = 1.0};
            gpui_gsap_tween_opts_t opts = gpui_gsap_tween_opts_default(0.18);
            (void)gpui_gsap_to(st->gsap, st->b_rows[i], &pt, 1U, &opts, nullptr);
            st->bound_row_indices[i] = logical_row;
            st->row_recycles += 1U;
        }
    }
#else
    (void)vr;
    st->row_recycles += 1U;
#endif
}

void gpui_dash_step_anim(
    double dt_sec,
    uint64_t frame_token,
    void *user_ctx,
    bool *out_any_changed,
    bool *out_needs_next_frame) {
    gpui_dash_state_t *st = (gpui_dash_state_t *)user_ctx;
    bool changed = false;
    bool needs_next = false;
    uint32_t active_tw = 0U;

#if defined(GPUI_HAS_GSAP) && GPUI_HAS_GSAP
    gpui_gsap_sched_hint_t hint = GPUI_GSAP_SCHED_IDLE;
    (void)gpui_gsap_step(st->gsap, dt_sec, frame_token, &changed, &hint);
    /* The web dashboard seeds these mirrors at init and writes them only
     * through tweens. Native callers can also set bindings synchronously.
     * Keep the animation lab separate: seek may write without a dirty tick. */
#if defined(GPUI_WEB_BUILD) || defined(__wasm__)
    const bool refresh = changed;
#else
    const bool refresh = true;
#endif
    if (refresh) {
        (void)gpui_gsap_get(st->gsap, st->b_sidebar, GPUI_GSAP_PROP_WIDTH, &st->sidebar_w);
        (void)gpui_gsap_get(st->gsap, st->b_dialog, GPUI_GSAP_PROP_OPACITY, &st->dialog_opacity);
        (void)gpui_gsap_get(st->gsap, st->b_dialog, GPUI_GSAP_PROP_Y, &st->dialog_y);
        (void)gpui_gsap_get(st->gsap, st->b_cta, GPUI_GSAP_PROP_COLOR_R, &st->cta_color_r);
        (void)gpui_gsap_get(st->gsap, st->b_cta, GPUI_GSAP_PROP_COLOR_G, &st->cta_color_g);
        (void)gpui_gsap_get(st->gsap, st->b_cta, GPUI_GSAP_PROP_COLOR_B, &st->cta_color_b);
        for (uint32_t i = 0U; i < GPUI_DASH_BAR_COUNT; ++i) {
            (void)gpui_gsap_get(st->gsap, st->b_bars[i], GPUI_GSAP_PROP_HEIGHT, &st->bar_heights[i]);
        }
    }
    active_tw = gpui_gsap_stats(st->gsap).active_tweens;
    needs_next = (hint == GPUI_GSAP_SCHED_ACTIVE);
#else
    float dt = (float)dt_sec;
    if (!st->fb_sidebar.settled) {
        gpui_spring_step(&st->fb_sidebar, dt);
        st->sidebar_w = (double)st->fb_sidebar.position;
        changed = true;
        if (!st->fb_sidebar.settled) { needs_next = true; active_tw += 1U; }
    }
    if (!st->fb_dialog_op.settled) {
        gpui_spring_step(&st->fb_dialog_op, dt);
        st->dialog_opacity = (double)st->fb_dialog_op.position;
        st->dialog_y = (1.0 - st->dialog_opacity) * 28.0;
        changed = true;
        if (!st->fb_dialog_op.settled) { needs_next = true; active_tw += 1U; }
    }
    for (uint32_t i = 0U; i < GPUI_DASH_BAR_COUNT; ++i) {
        if (!st->fb_bars[i].settled) {
            gpui_spring_step(&st->fb_bars[i], dt);
            st->bar_heights[i] = (double)st->fb_bars[i].position;
            changed = true;
            if (!st->fb_bars[i].settled) { needs_next = true; active_tw += 1U; }
        }
    }
#endif

    record_dash_trace(st, frame_token, active_tw);
    if (out_any_changed != nullptr) { *out_any_changed = changed; }
    if (out_needs_next_frame != nullptr) { *out_needs_next_frame = needs_next; }
}

void gpui_dash_render(gpui_window_t *win, void *user_ctx) {
    gpui_dash_state_t *st = (gpui_dash_state_t *)user_ctx;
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

    gpui_widget_ctx_t modal_ctx = ctx;
    if (sync_dialog_input(st, win)) {
        ctx.pointer_x = ctx.pointer_y = -1.0f;
        ctx.pointer_down = ctx.pointer_just_clicked = false;
    }
    float sw = (float)st->sidebar_w;
    if (sw < 64.0f) { sw = 64.0f; }
    if (sw > (float)w * 0.45f) { sw = (float)w * 0.45f; }

    /* Animated Sidebar surface */
    gpui_quad_t sb = {
        .bounds = {12.0f, 12.0f, sw, (float)h - 24.0f},
        .bg_rgba = th->bg_surface,
        .border_rgba = th->border_subtle,
        .border_width = 1.0f,
        .corner_radius = th->radius_md,
    };
    (void)gpui_scene_push_quad(gpui_window_scene(win), &sb);

    if (gpui_kit_button(&ctx, 100ULL, (gpui_rect_f_t){22.0f, 24.0f, sw - 20.0f, 32.0f},
                        sw > SIDEBAR_DETAILS_THRESHOLD ? "Toggle Sidebar" : ">>", GPUI_BTN_PRIMARY, false)) {
        gpui_dash_toggle_sidebar(st);
        st->action_count += 1U;
    }

    if (sw > SIDEBAR_DETAILS_THRESHOLD) {
        if (gpui_kit_button(&ctx, 101ULL, (gpui_rect_f_t){22.0f, 64.0f, sw - 20.0f, 30.0f}, "Animate Bars", GPUI_BTN_SECONDARY, false)) {
            gpui_dash_trigger_bars(st, (st->action_count % 2U) == 0U);
            st->action_count += 1U;
        }
        if (gpui_kit_button(&ctx, 102ULL, (gpui_rect_f_t){22.0f, 102.0f, sw - 20.0f, 30.0f}, "Open Dialog", GPUI_BTN_SECONDARY, false)) {
            gpui_dash_set_dialog(st, win, !st->dialog_open);
#if !defined(GPUI_WEB_BUILD) && !defined(__wasm__)
            if (st->dialog_open) gpui_a11y_begin_frame(&st->a11y);
#endif
            st->action_count += 1U;
        }
        bool rm_before = st->reduced_motion;
        (void)gpui_kit_switch(&ctx, 103ULL, (gpui_rect_f_t){22.0f, 144.0f, sw - 20.0f, 26.0f}, "Reduced Motion", &st->reduced_motion);
        if (st->reduced_motion != rm_before) {
            gpui_dash_set_reduced_motion(st, st->reduced_motion);
        }
        (void)gpui_kit_switch(&ctx, 104ULL, (gpui_rect_f_t){22.0f, 178.0f, sw - 20.0f, 26.0f}, "Dark Theme", &st->dark_mode);

#if defined(GPUI_HAS_GSAP) && GPUI_HAS_GSAP
        const char *eng_lbl = "Engine: GSAP-C";
        uint32_t eng_col = th->accent_success;
#else
        const char *eng_lbl = "Engine: Built-in";
        uint32_t eng_col = th->accent_warning;
#endif
        gpui_kit_badge(&ctx, (gpui_rect_f_t){22.0f, 218.0f, sw - 20.0f, 26.0f}, eng_lbl, eng_col, th->accent_primary_fg);
    }

    /* Main content area */
    float mx = 24.0f + sw;
    float mw = (float)w - mx - 12.0f;
    gpui_quad_t main_bg = {
        .bounds = {mx, 12.0f, mw, (float)h - 24.0f},
        .bg_rgba = th->bg_surface,
        .border_rgba = th->border_subtle,
        .border_width = 1.0f,
        .corner_radius = th->radius_md,
    };
    (void)gpui_scene_push_quad(gpui_window_scene(win), &main_bg);

    /* Hoverable animated-color CTA badge */
    gpui_rect_f_t cta_r = {mx + 14.0f, 24.0f, 180.0f, 32.0f};
    bool now_hover = (st->ptr_x >= cta_r.x && st->ptr_x <= cta_r.x + cta_r.w &&
                      st->ptr_y >= cta_r.y && st->ptr_y <= cta_r.y + cta_r.h);
#if !defined(GPUI_WEB_BUILD) && !defined(__wasm__)
    /* The opener above may have changed modality during this paint. */
    if (dialog_blocks_input(st)) now_hover = false;
#endif
    if (now_hover != st->hover_cta) {
        st->hover_cta = now_hover;
#if defined(GPUI_HAS_GSAP) && GPUI_HAS_GSAP
        gpui_gsap_prop_target_t cols[3] = {
            {.prop = GPUI_GSAP_PROP_COLOR_R, .to_value = now_hover ? 16.0 : 59.0},
            {.prop = GPUI_GSAP_PROP_COLOR_G, .to_value = now_hover ? 185.0 : 130.0},
            {.prop = GPUI_GSAP_PROP_COLOR_B, .to_value = now_hover ? 129.0 : 246.0},
        };
        gpui_gsap_tween_opts_t opts = gpui_gsap_tween_opts_default(0.22);
        (void)gpui_gsap_to(st->gsap, st->b_cta, cols, 3U, &opts, nullptr);
#else
        st->cta_color_r = now_hover ? 16.0 : 59.0;
        st->cta_color_g = now_hover ? 185.0 : 130.0;
        st->cta_color_b = now_hover ? 129.0 : 246.0;
#endif
    }
    uint32_t cta_rgba = gpui_rgba8(clamp_u8(st->cta_color_r), clamp_u8(st->cta_color_g), clamp_u8(st->cta_color_b), 255U);
    gpui_kit_badge(&ctx, cta_r, "Animated Dashboard", cta_rgba, th->accent_primary_fg);

    /* Staggered animated bar chart */
    float chart_y = 70.0f;
    float chart_h = 190.0f;
    float bar_gap = 12.0f;
    float bar_w = (mw - 28.0f - bar_gap * (float)(GPUI_DASH_BAR_COUNT - 1U)) / (float)GPUI_DASH_BAR_COUNT;
    if (bar_w < 16.0f) { bar_w = 16.0f; }
    for (uint32_t i = 0U; i < GPUI_DASH_BAR_COUNT; ++i) {
        float bh = (float)st->bar_heights[i];
        if (bh < 4.0f) { bh = 4.0f; }
        if (bh > chart_h) { bh = chart_h; }
        gpui_quad_t bar = {
            .bounds = {mx + 14.0f + (float)i * (bar_w + bar_gap), chart_y + (chart_h - bh), bar_w, bh},
            .bg_rgba = (i % 2U == 0U) ? th->accent_primary : th->accent_success,
            .border_rgba = th->border_subtle,
            .border_width = 1.0f,
            .corner_radius = 4.0f,
        };
        (void)gpui_scene_push_quad(gpui_window_scene(win), &bar);
    }

    /* Recycled 100K VirtualList rows */
    float list_y = chart_y + chart_h + 18.0f;
    gpui_visible_range_t vr = gpui_vlist_visible_range(&st->vlist);
    for (uint32_t i = 0U; i < GPUI_DASH_VISIBLE_ROWS; ++i) {
        size_t ridx = vr.start_index + i;
        float ry = list_y + (float)i * 26.0f;
        if (ry + 24.0f > (float)h - 18.0f) { break; }
        double row_op = 1.0;
#if defined(GPUI_HAS_GSAP) && GPUI_HAS_GSAP
        (void)gpui_gsap_get(st->gsap, st->b_rows[i], GPUI_GSAP_PROP_OPACITY, &row_op);
#endif
        uint8_t alpha = clamp_u8(row_op * 255.0);
        uint32_t row_bg = (ridx % 2U == 0U) ? th->bg_elevated : th->bg_canvas;
        row_bg = (row_bg & 0x00FFFFFFU) | ((uint32_t)alpha << 24U);
        gpui_quad_t rq = {
            .bounds = {mx + 14.0f, ry, mw - 28.0f, 22.0f},
            .bg_rgba = row_bg,
            .border_rgba = th->border_subtle,
            .border_width = 1.0f,
            .corner_radius = 3.0f,
        };
        (void)gpui_scene_push_quad(gpui_window_scene(win), &rq);
        char rbuf[64];
        snprintf(rbuf, sizeof(rbuf), "Row #%zu / 100000 (recycled=%u)", ridx, st->row_recycles);
        (void)gpui_window_paint_text(win, mx + 22.0f, ry + 5.0f, rbuf, strlen(rbuf), th->font_size_sm, th->text_primary);
    }

    /* Focus-restoring animated Dialog */
    if (st->dialog_opacity > 0.02) {
        gpui_rect_f_t vp = {0.0f, 0.0f, (float)w, (float)h};
        gpui_rect_f_t mb = {(float)w * 0.5f - 170.0f, (float)h * 0.5f - 75.0f + (float)st->dialog_y, 340.0f, 150.0f};
        gpui_kit_dialog_overlay(&modal_ctx, 900ULL, vp, mb, "Animated Modal", "Focus restores to prior control on dismiss.");
        if (gpui_kit_button(&modal_ctx, 901ULL, (gpui_rect_f_t){mb.x + mb.w - 104.0f, mb.y + mb.h - 42.0f, 88.0f, 28.0f}, "Close", GPUI_BTN_PRIMARY, false)) {
            gpui_dash_set_dialog(st, win, false);
#if !defined(GPUI_WEB_BUILD) && !defined(__wasm__)
            if (!dialog_blocks_input(st)) gpui_a11y_begin_frame(&st->a11y);
#endif
        }
    }
}
