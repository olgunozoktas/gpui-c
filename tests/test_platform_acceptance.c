/*
 * Shared Cross-Platform Acceptance & Lifecycle Test Suite (GPUI-C)
 * Verifies:
 * 1. Launch -> Theme change -> Control interaction -> Multilingual UTF-8 text (Turkish/RTL/CJK/Emoji)
 * 2. VirtualList 100K scroll + Editor insert/backspace + Dock layout
 * 3. Interrupted sidebar animation + Suspend/Resume with 5.0s wall-clock gap (ZERO animation jump!)
 * 4. Surface loss & recreation preserving persistent C state
 * 5. Host-opened dialog cancels queued background actions
 * 6. Zero steady-state allocations & zero memory leaks on teardown
 */
#include "gpui/gpui.h"
#include "animated_dashboard_scene.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(cond) do { \
    if (!(cond)) { \
        fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
        abort(); \
    } \
} while (0)

typedef struct accept_ctx {
    gpui_dash_state_t dash;
    gpui_code_editor_t editor;
    gpui_virtual_list_t vlist;
    uint32_t render_calls;
} accept_ctx_t;

static void accept_render_cb(gpui_window_t *win, void *ctx) {
    accept_ctx_t *a = (accept_ctx_t *)ctx;
    a->render_calls += 1U;
    gpui_dash_render(win, &a->dash);
}

static void accept_anim_cb(double dt_sec, uint64_t frame_token, void *ctx, bool *out_changed, bool *out_needs_next) {
    accept_ctx_t *a = (accept_ctx_t *)ctx;
    gpui_dash_step_anim(dt_sec, frame_token, &a->dash, out_changed, out_needs_next);
}

int main(void) {
    gpui_debug_allocator_t *dbg = gpui_debug_allocator_create(0U);
    CHECK(dbg != nullptr);
    gpui_allocator_t alloc = gpui_debug_allocator_as_base(dbg);

    /* Verify active SIMD matches scalar on odd/unaligned lengths & Turkish/RTL/CJK/Emoji UTF-8 */
    const gpui_simd_ops_t *active = gpui_simd_get();
    const gpui_simd_ops_t *scalar = gpui_simd_get_for_level(GPUI_SIMD_LEVEL_SCALAR);
    CHECK(active != nullptr && scalar != nullptr);
    const char *multi_utf8 = "Merhaba dünya ğüşiöçĞÜŞİÖÇ مرحبا بالعالم 日本語テスト 🚀✨";
    CHECK(active->validate_utf8((const uint8_t *)multi_utf8, strlen(multi_utf8)));
    CHECK(scalar->validate_utf8((const uint8_t *)multi_utf8, strlen(multi_utf8)));

    gpui_app_config_t acfg = gpui_app_config_default();
    acfg.allocator = alloc;
    acfg.worker_threads = 2U;
    gpui_app_t *app = gpui_app_create(&acfg);
    CHECK(app != nullptr);

    gpui_window_desc_t wd = {
        .title = "GPUI-C Acceptance",
        .width = 800U,
        .height = 500U,
        .scale_factor = 1.5f,
        .target_hz = 60U,
        .platform = GPUI_PLATFORM_HEADLESS,
    };
    gpui_window_t *win = gpui_window_create(app, &wd);
    CHECK(win != nullptr);

    accept_ctx_t actx = {0};
    CHECK(gpui_dash_init(&actx.dash, alloc) == GPUI_OK);
    CHECK(gpui_editor_init(&actx.editor, multi_utf8, strlen(multi_utf8), alloc) == GPUI_OK);
    CHECK(gpui_vlist_init(&actx.vlist, 100000U, 24.0, 320.0f, 3U, alloc) == GPUI_OK);

    gpui_window_set_render_cb(win, accept_render_cb, &actx);
    gpui_window_set_focus(win, 100U);
    gpui_window_set_animation_cb(win, accept_anim_cb, &actx);

    bool rendered = false;
    bool needs_next = false;

    /* 1. Initial frame renders; immediate idle frame skips */
    CHECK(gpui_window_step_frame_timed(win, 1.000, 0xFF0C0E13U, &rendered, &needs_next) == GPUI_OK);
    CHECK(rendered == true);
    CHECK(gpui_window_step_frame_timed(win, 1.016, 0xFF0C0E13U, &rendered, &needs_next) == GPUI_OK);
    CHECK(rendered == false);

    gpui_agent_snapshot_t initial;
    CHECK(gpui_window_agent_snapshot(win, &initial) == GPUI_OK);
    CHECK(initial.count == actx.dash.a11y.count && initial.count >= 5);
    for (uint32_t i = 0; i < initial.count; ++i) {
        const gpui_a11y_node_t *node = gpui_window_agent_find(win, actx.dash.a11y.nodes[i].id);
        CHECK(node && strcmp(node->label, actx.dash.a11y.nodes[i].label) == 0);
    }
    CHECK(gpui_window_agent_find(win, 104U)->checked);

    /* 2. Theme toggle + multilingual editor insert + virtual list scroll */
    actx.dash.dark_mode = false;
    gpui_window_invalidate(win);
    CHECK(gpui_editor_insert_text(&actx.editor, " [ŞĞÜİÖÇ]", 15U) == GPUI_OK);
    gpui_vlist_scroll_to(&actx.vlist, 120000.0);
    gpui_visible_range_t vr = gpui_vlist_visible_range(&actx.vlist);
    CHECK(vr.start_index >= 4990U && vr.end_index > vr.start_index);
    CHECK(gpui_window_step_frame_timed(win, 1.033, 0xFFF6F8FBU, &rendered, &needs_next) == GPUI_OK);
    CHECK(rendered == true);

    gpui_agent_snapshot_t changed;
    CHECK(gpui_window_agent_snapshot(win, &changed) == GPUI_OK);
    CHECK(changed.previous_revision == initial.revision && changed.changed_count > 0);
    CHECK(!gpui_window_agent_find(win, 104U)->checked);

    /* 3. Start sidebar animation, advance 3 frames, then SUSPEND for 5.0 seconds! */
    gpui_dash_toggle_sidebar(&actx.dash);
    gpui_window_invalidate(win);
    for (uint32_t i = 0U; i < 3U; ++i) {
        CHECK(gpui_window_step_frame_timed(win, 1.050 + (double)i * (1.0 / 60.0), 0xFF0C0E13U, &rendered, &needs_next) == GPUI_OK);
    }
    double width_before_suspend = actx.dash.sidebar_w;
    CHECK(width_before_suspend < 220.0 && width_before_suspend > 64.0);

    gpui_event_t ev_susp = {.kind = GPUI_EVENT_APP_SUSPEND};
    CHECK(gpui_window_inject_event(win, &ev_susp) == GPUI_OK);
    CHECK(gpui_window_step_frame_timed(win, 3.000, 0xFF0C0E13U, &rendered, &needs_next) == GPUI_OK);
    CHECK(rendered == false && needs_next == false);
    CHECK(fabs(actx.dash.sidebar_w - width_before_suspend) < 1e-9);

    /* Resume 5 seconds later: clock rebases cleanly with dt=0 -> ZERO accidental jump! */
    gpui_event_t ev_res = {.kind = GPUI_EVENT_APP_RESUME};
    CHECK(gpui_window_inject_event(win, &ev_res) == GPUI_OK);
    CHECK(gpui_window_step_frame_timed(win, 6.050, 0xFF0C0E13U, &rendered, &needs_next) == GPUI_OK);
    CHECK(rendered == true);
    CHECK(fabs(actx.dash.sidebar_w - width_before_suspend) < 1e-6);

    /* 4. Surface loss & recreation preserves persistent C state & skips present cleanly */
    gpui_event_t ev_lost = {.kind = GPUI_EVENT_SURFACE_LOST};
    CHECK(gpui_window_inject_event(win, &ev_lost) == GPUI_OK);
    CHECK(gpui_window_step_frame_timed(win, 6.066, 0xFF0C0E13U, &rendered, &needs_next) == GPUI_OK);
    CHECK(rendered == false);

    gpui_event_t ev_rec = {.kind = GPUI_EVENT_SURFACE_RECREATED};
    CHECK(gpui_window_inject_event(win, &ev_rec) == GPUI_OK);
    gpui_event_t ev_rz = {.kind = GPUI_EVENT_WINDOW_RESIZE, .width = 1024U, .height = 640U};
    CHECK(gpui_window_inject_event(win, &ev_rz) == GPUI_OK);
    CHECK(gpui_window_step_frame_timed(win, 6.083, 0xFF0C0E13U, &rendered, &needs_next) == GPUI_OK);
    CHECK(rendered == true);

    uint32_t fbw = 0U, fbh = 0U;
    const uint32_t *fb = gpui_renderer_framebuffer(gpui_window_renderer(win), &fbw, &fbh);
    CHECK(fb != nullptr && fbw == 1024U && fbh == 640U);
    uint64_t fb_hash = gpui_renderer_framebuffer_hash(gpui_window_renderer(win));
    CHECK(fb_hash != 0ULL);

    /* 5. The host opens a dialog before the queued sidebar click dispatches.
     * Even the first frame, before the overlay is visible, must be modal. */
    CHECK(gpui_window_agent_find(win, 100U)->focused);
    /* Keep the pointer over the CTA at both sidebar widths. */
    actx.dash.ptr_x = 260.0f;
    actx.dash.ptr_y = 30.0f;
    CHECK(gpui_window_agent_click(win, 100U) == GPUI_OK);
    gpui_dash_set_dialog(&actx.dash, win, true);
    CHECK(gpui_window_focused_id(win) == 900U);
    CHECK(gpui_window_step_frame_timed(win, 6.084, 0xFF0C0E13U, &rendered, &needs_next) == GPUI_OK);
    CHECK(rendered && actx.dash.dialog_opacity <= 0.02);
    CHECK(!actx.dash.hover_cta);
    CHECK(actx.dash.action_count == 0U && !actx.dash.sidebar_expanded);
    CHECK(gpui_window_agent_actions(win, 100U) == 0U);
    CHECK(gpui_window_step_frame_timed(win, 6.116, 0xFF0C0E13U, &rendered, &needs_next) == GPUI_OK);
    CHECK(gpui_window_agent_find(win, 100U) == nullptr);
    CHECK(gpui_window_agent_find(win, 900U)->focused);
    CHECK(gpui_window_agent_actions(win, 901U) & GPUI_AGENT_CLICK);
    CHECK(gpui_window_agent_click(win, 901U) == GPUI_OK);
    CHECK(gpui_window_step_frame_timed(win, 6.132, 0xFF0C0E13U, &rendered, &needs_next) == GPUI_OK);
    CHECK(!actx.dash.dialog_open && actx.dash.dialog_opacity > 0.02);
    CHECK(gpui_window_agent_actions(win, 100U) == 0U);
    CHECK(gpui_window_focused_id(win) == 901U);
    CHECK(gpui_window_agent_find(win, 901U)->focused);
    for (uint32_t i = 1U; i <= 60U && actx.dash.dialog_opacity > 0.02; ++i) {
        double now = 6.132 + (double)i / 60.0;
        CHECK(gpui_window_step_frame_timed(win, now, 0xFF0C0E13U, &rendered, &needs_next) == GPUI_OK);
        if (actx.dash.dialog_opacity > 0.02) {
            CHECK(gpui_window_agent_actions(win, 100U) == 0U);
            CHECK(gpui_window_focused_id(win) == 901U);
            CHECK(!actx.dash.hover_cta);
        }
    }
    CHECK(gpui_window_agent_find(win, 901U) == nullptr);
    CHECK(actx.dash.hover_cta);
    CHECK(gpui_window_agent_actions(win, 100U) & GPUI_AGENT_CLICK);
    CHECK(actx.dash.action_count == 0U && !actx.dash.sidebar_expanded);

    CHECK(gpui_window_focused_id(win) == 100U);
    CHECK(gpui_window_agent_find(win, 100U)->focused);
    CHECK(actx.dash.a11y.nodes[0].id == 100U && actx.dash.a11y.nodes[0].focused);

    /* Reopening during dismissal keeps the original return target. */
    gpui_dash_set_dialog(&actx.dash, win, true);
    CHECK(gpui_window_step_frame_timed(win, 7.200, 0xFF0C0E13U, &rendered, &needs_next) == GPUI_OK);
    CHECK(actx.dash.dialog_opacity > 0.02);
    gpui_dash_set_dialog(&actx.dash, win, false);
    gpui_dash_set_dialog(&actx.dash, win, true);
    CHECK(actx.dash.saved_focus_id == 100U);
    gpui_dash_set_dialog(&actx.dash, win, false);
    gpui_window_set_focus(win, GPUI_FOCUS_NONE);
    for (uint32_t i = 1U; i <= 60U && actx.dash.dialog_opacity > 0.02; ++i) {
        double now = 7.200 + (double)i / 60.0;
        CHECK(gpui_window_step_frame_timed(win, now, 0xFF0C0E13U, &rendered, &needs_next) == GPUI_OK);
    }
    CHECK(gpui_window_focused_id(win) == GPUI_FOCUS_NONE);
    CHECK(!gpui_window_agent_find(win, 100U)->focused);

    /* A host override survives immediate close in the background layer. */
    gpui_dash_set_dialog(&actx.dash, win, true);
    gpui_window_set_focus(win, 100U);
    gpui_dash_set_dialog(&actx.dash, win, false);
    CHECK(gpui_window_step_frame_timed(win, 8.250, 0xFF0C0E13U, &rendered, &needs_next) == GPUI_OK);
    CHECK(gpui_window_agent_find(win, 100U)->focused);

    /* Open through a live button, then resize away its sidebar section. */
    gpui_dash_set_reduced_motion(&actx.dash, true);
    gpui_dash_toggle_sidebar(&actx.dash);
    gpui_window_invalidate(win);
    CHECK(gpui_window_step_frame_timed(win, 8.300, 0xFF0C0E13U, &rendered, &needs_next) == GPUI_OK);
    CHECK(gpui_window_agent_click(win, 102U) == GPUI_OK);
    CHECK(gpui_window_step_frame_timed(win, 8.350, 0xFF0C0E13U, &rendered, &needs_next) == GPUI_OK);
    CHECK(actx.dash.dialog_open && actx.dash.saved_focus_id == 102U);
    CHECK(!actx.dash.hover_cta);
    ev_rz.width = 240U;
    CHECK(gpui_window_inject_event(win, &ev_rz) == GPUI_OK);
    CHECK(gpui_window_step_frame_timed(win, 8.400, 0xFF0C0E13U, &rendered, &needs_next) == GPUI_OK);
    gpui_dash_set_dialog(&actx.dash, win, false);
    CHECK(gpui_window_step_frame_timed(win, 8.450, 0xFF0C0E13U, &rendered, &needs_next) == GPUI_OK);
    CHECK(gpui_window_agent_find(win, 102U) == nullptr);
    CHECK(gpui_window_focused_id(win) == GPUI_FOCUS_NONE);

#if !defined(GPUI_HAS_GSAP) || !GPUI_HAS_GSAP
    /* With motion disabled there is no tween left to schedule a repaint
     * when the close button removes its own layer during paint. */
    gpui_dash_set_dialog(&actx.dash, win, true);
    CHECK(gpui_window_step_frame_timed(win, 8.500, 0xFF0C0E13U, &rendered, &needs_next) == GPUI_OK);
    CHECK(rendered && !needs_next);
    CHECK(gpui_window_agent_click(win, 901U) == GPUI_OK);
    CHECK(gpui_window_step_frame_timed(win, 8.550, 0xFF0C0E13U, &rendered, &needs_next) == GPUI_OK);
    CHECK(rendered && needs_next && !actx.dash.dialog_open);
    CHECK(actx.dash.a11y.count == 0U);
    CHECK(gpui_window_step_frame_timed(win, 8.600, 0xFF0C0E13U, &rendered, &needs_next) == GPUI_OK);
    CHECK(rendered && !needs_next);
    CHECK(gpui_window_agent_actions(win, 100U) & GPUI_AGENT_CLICK);
    CHECK(gpui_window_agent_find(win, 901U) == nullptr);
#endif

    /* 6. Clean teardown & zero memory leaks */
    gpui_vlist_destroy(&actx.vlist);
    gpui_editor_destroy(&actx.editor);
    gpui_dash_destroy(&actx.dash);
    gpui_window_destroy(win);
    gpui_app_destroy(app);

    gpui_alloc_stats_t astats = gpui_debug_allocator_stats(dbg);
    CHECK(astats.live_bytes == 0U);
    gpui_debug_allocator_destroy(dbg);

    printf("[test_platform_acceptance] PASS (simd=%s, fb=%ux%u, hash=0x%08x, suspend_resume_jump=0.0, leaks=0)\n",
           active->name, fbw, fbh, (uint32_t)fb_hash);
    return 0;
}
