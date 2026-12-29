#ifndef GPUI_ANIMATED_DASHBOARD_SCENE_H
#define GPUI_ANIMATED_DASHBOARD_SCENE_H

/*
 * Shared C23 Animated Dashboard Scene — compiles identically without source edits on:
 *   1. Native Release (GPUI_ENABLE_GSAP=OFF)
 *   2. Native Release (GPUI_ENABLE_GSAP=ON)
 *   3. WebAssembly Scalar (GPUI_ENABLE_GSAP=OFF)
 *   4. WebAssembly Scalar (GPUI_ENABLE_GSAP=ON)
 *   5. WebAssembly SIMD128 (GPUI_ENABLE_GSAP=OFF)
 *   6. WebAssembly SIMD128 (GPUI_ENABLE_GSAP=ON)
 */

#include "gpui/gpui.h"
#if defined(GPUI_HAS_GSAP) && GPUI_HAS_GSAP
#include "gpui/gsap.h"
#endif

#define GPUI_DASH_BAR_COUNT 6U
#define GPUI_DASH_VISIBLE_ROWS 8U

typedef struct gpui_dash_trace_point {
    uint64_t frame_token;
    double sidebar_w;
    double dialog_opacity;
    double bar_h0;
    double hover_r;
    uint32_t active_tweens;
    bool reduced_motion;
    bool dialog_open;
} gpui_dash_trace_point_t;

typedef struct gpui_dash_state {
    gpui_allocator_t alloc;
    gpui_theme_t theme_dark;
    gpui_theme_t theme_light;
    gpui_a11y_tree_t a11y;
    gpui_virtual_list_t vlist;

    bool dark_mode;
    bool sidebar_expanded;
    bool dialog_open;
    bool reduced_motion;
    bool hover_cta;
#if !defined(GPUI_WEB_BUILD) && !defined(__wasm__)
    bool dialog_focus_active;
#endif
    gpui_focus_id_t saved_focus_id;

    /* Live animated channels (driven by GSAP-C when enabled, or built-in gpui_spring_step fallback when OFF) */
    double sidebar_w;
    double dialog_opacity;
    double dialog_y;
    double bar_heights[GPUI_DASH_BAR_COUNT];
    double cta_color_r;
    double cta_color_g;
    double cta_color_b;

    /* Built-in fallback springs when GPUI_HAS_GSAP is disabled */
    gpui_spring_state_t fb_sidebar;
    gpui_spring_state_t fb_dialog_op;
    gpui_spring_state_t fb_bars[GPUI_DASH_BAR_COUNT];

#if defined(GPUI_HAS_GSAP) && GPUI_HAS_GSAP
    gpui_gsap_t *gsap;
    gpui_gsap_binding_t b_sidebar;
    gpui_gsap_binding_t b_dialog;
    gpui_gsap_binding_t b_cta;
    gpui_gsap_binding_t b_bars[GPUI_DASH_BAR_COUNT];
    gpui_gsap_binding_t b_rows[GPUI_DASH_VISIBLE_ROWS];
    gpui_gsap_tween_t tw_sidebar;
    gpui_gsap_tween_t tw_dialog;
    gpui_gsap_tween_t tw_bars[GPUI_DASH_BAR_COUNT];
    size_t bound_row_indices[GPUI_DASH_VISIBLE_ROWS];
#endif

    float ptr_x;
    float ptr_y;
    bool ptr_down;
    bool ptr_clicked;
    uint32_t action_count;
    uint32_t row_recycles;

    /* Deterministic trace buffer for Native vs. WASM parity comparison */
    gpui_dash_trace_point_t trace[256];
    uint32_t trace_count;
} gpui_dash_state_t;

gpui_status_t gpui_dash_init(gpui_dash_state_t *st, gpui_allocator_t alloc);
void gpui_dash_destroy(gpui_dash_state_t *st);

void gpui_dash_toggle_sidebar(gpui_dash_state_t *st);
void gpui_dash_reverse_sidebar(gpui_dash_state_t *st);
void gpui_dash_set_dialog(gpui_dash_state_t *st, gpui_window_t *win, bool open);
void gpui_dash_trigger_bars(gpui_dash_state_t *st, bool high);
void gpui_dash_set_reduced_motion(gpui_dash_state_t *st, bool enabled);
void gpui_dash_scroll_rows(gpui_dash_state_t *st, double delta_y);

void gpui_dash_step_anim(
    double dt_sec,
    uint64_t frame_token,
    void *user_ctx,
    bool *out_any_changed,
    bool *out_needs_next_frame);

void gpui_dash_render(gpui_window_t *win, void *user_ctx);

#endif /* GPUI_ANIMATED_DASHBOARD_SCENE_H */
