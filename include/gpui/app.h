#ifndef GPUI_APP_H
#define GPUI_APP_H

#include "gpui/config.h"
#include "gpui/error.h"
#include "gpui/memory.h"
#include "gpui/reactive.h"
#include "gpui/layout.h"
#include "gpui/text.h"
#include "gpui/scene.h"
#include "gpui/renderer.h"
#include "gpui/event.h"
#include "gpui/scheduler.h"
#include "gpui/platform.h"

GPUI_EXTERN_C_BEGIN

/* =========================================================================
 * Animations & Springs (Compositor-Driven Clock, matches GPUI spring/easing)
 * ========================================================================= */
typedef enum gpui_easing : uint8_t {
    GPUI_EASE_LINEAR = 0U,
    GPUI_EASE_IN_OUT_CUBIC = 1U,
    GPUI_EASE_OUT_EXPO = 2U,
    GPUI_EASE_SPRING = 3U
} gpui_easing_t;

typedef struct gpui_spring_state {
    float position;
    float velocity;
    float target;
    float stiffness;
    float damping;
    bool settled;
} gpui_spring_state_t;

GPUI_API float gpui_ease_eval(gpui_easing_t easing, float t);
GPUI_API void gpui_spring_step(gpui_spring_state_t *spring, float dt_sec);

/* =========================================================================
 * Application & Window (3-Phase Element Pipeline: request_layout -> prepaint -> paint)
 * ========================================================================= */
typedef struct gpui_app gpui_app_t;
typedef struct gpui_window gpui_window_t;

typedef void (*gpui_render_callback_fn)(gpui_window_t *win, void *user_ctx);
typedef void (*gpui_anim_step_fn)(
    double dt_sec,
    uint64_t frame_token,
    void *user_ctx,
    bool *out_any_changed,
    bool *out_needs_next_frame);

typedef struct gpui_app_config {
    uint32_t worker_threads;
    size_t frame_arena_reserve_bytes;
    uint32_t max_entities;
    uint32_t max_layout_nodes;
    gpui_backend_kind_t preferred_backend;
    gpui_allocator_t allocator; /* If alloc == nullptr, uses system allocator */
} gpui_app_config_t;

GPUI_INLINE gpui_app_config_t gpui_app_config_default(void) {
    gpui_app_config_t c = {
        .worker_threads = 2U,
        .frame_arena_reserve_bytes = 16U * 1024U * 1024U,
        .max_entities = 65536U,
        .max_layout_nodes = 131072U,
        .preferred_backend = GPUI_BACKEND_AUTO,
        .allocator = {nullptr, nullptr, nullptr, nullptr},
    };
    return c;
}

GPUI_API gpui_app_t *gpui_app_create(const gpui_app_config_t *config);
GPUI_API void gpui_app_destroy(gpui_app_t *app);

GPUI_API gpui_entity_store_t *gpui_app_entities(gpui_app_t *app);
GPUI_API gpui_reactive_graph_t *gpui_app_reactive(gpui_app_t *app);
GPUI_API gpui_scheduler_t *gpui_app_scheduler(gpui_app_t *app);
GPUI_API gpui_interner_t *gpui_app_interner(gpui_app_t *app);

GPUI_API gpui_window_t *gpui_window_create(gpui_app_t *app, const gpui_window_desc_t *desc);
GPUI_API void gpui_window_destroy(gpui_window_t *win);

/* Called on the frame thread before default dispatch. Returning true skips
 * keymap dispatch only. Event storage expires on return. Do not destroy the
 * window or reenter frame processing here. Pass NULL to detach. */
typedef bool (*gpui_event_handler_fn)(gpui_window_t *, const gpui_event_t *, void *);
GPUI_API void gpui_window_set_event_handler(gpui_window_t *win, gpui_event_handler_fn handler, void *ctx);

GPUI_API void gpui_window_set_render_cb(gpui_window_t *win, gpui_render_callback_fn cb, void *user_ctx);
GPUI_API void gpui_window_set_animation_cb(gpui_window_t *win, gpui_anim_step_fn cb, void *user_ctx);
GPUI_API void gpui_window_invalidate(gpui_window_t *win);
GPUI_API bool gpui_window_is_dirty(const gpui_window_t *win);
GPUI_API gpui_status_t gpui_window_resize(gpui_window_t *win, uint32_t width, uint32_t height, float scale_factor);

/* Injects event (for headless deterministic testing & replay) */
GPUI_API gpui_status_t gpui_window_inject_event(gpui_window_t *win, const gpui_event_t *ev);

/* Executes one deterministic frame tick: drains events, flushes reactive graph, runs 3-phase render if dirty (0 heap allocs steady-state!) */
GPUI_API gpui_status_t gpui_window_step_frame(gpui_window_t *win, uint32_t clear_rgba, bool *out_rendered);

/* Executes one monotonic-clock frame tick with optional animation provider (single clock owner + idle-frame skip) */
GPUI_API gpui_status_t gpui_window_step_frame_timed(
    gpui_window_t *win,
    double now_sec,
    uint32_t clear_rgba,
    bool *out_rendered,
    bool *out_needs_next_frame);

/* Subsystems owned by Window */
GPUI_API gpui_arena_t *gpui_window_frame_arena(gpui_window_t *win);
GPUI_API gpui_layout_engine_t *gpui_window_layout(gpui_window_t *win);
GPUI_API gpui_text_engine_t *gpui_window_text(gpui_window_t *win);
GPUI_API gpui_scene_t *gpui_window_scene(gpui_window_t *win);
GPUI_API gpui_renderer_t *gpui_window_renderer(gpui_window_t *win);
GPUI_API gpui_keymap_t *gpui_window_keymap(gpui_window_t *win);
GPUI_API gpui_platform_kind_t gpui_window_platform_kind(const gpui_window_t *win);
GPUI_API gpui_platform_window_t *gpui_window_platform_window(gpui_window_t *win);
GPUI_API gpui_focus_id_t gpui_window_focused_id(const gpui_window_t *win);
GPUI_API void gpui_window_set_focus(gpui_window_t *win, gpui_focus_id_t id);
GPUI_API uint64_t gpui_window_frame_count(const gpui_window_t *win);
GPUI_API void gpui_window_get_size(const gpui_window_t *win, uint32_t *out_w, uint32_t *out_h, float *out_scale);

/* Helper to paint shaped UTF-8 text into the active window scene */
GPUI_API gpui_status_t gpui_window_paint_text(
    gpui_window_t *win,
    float x,
    float y,
    const char *utf8,
    size_t len,
    float font_size_px,
    uint32_t color_rgba);

GPUI_EXTERN_C_END

#endif /* GPUI_APP_H */
