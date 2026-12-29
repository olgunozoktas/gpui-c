#ifndef GPUI_GSAP_H
#define GPUI_GSAP_H

/*
 * Optional GPUI-C <-> GSAP-C C23 Animation Engine Adapter.
 * Linked ONLY when built with -DGPUI_ENABLE_GSAP=ON.
 * Keeps all GSAP-C internal structs private so the GPUI-C public ABI stays
 * decoupled from upstream GSAP-C layout changes.
 */

#include "gpui/config.h"
#include "gpui/error.h"
#include "gpui/memory.h"

GPUI_EXTERN_C_BEGIN

typedef struct gpui_gsap gpui_gsap_t;

/* Generation-checked binding handle (prevents stale tween writes after unbind/recycle) */
typedef struct gpui_gsap_binding {
    uint32_t slot;
    uint32_t generation;
} gpui_gsap_binding_t;

#define GPUI_GSAP_BINDING_INVALID ((gpui_gsap_binding_t){0U, 0U})

/* Generation-checked tween handle */
typedef struct gpui_gsap_tween {
    uint32_t raw_handle;
    uint32_t binding_slot;
    uint32_t binding_gen;
} gpui_gsap_tween_t;

#define GPUI_GSAP_TWEEN_INVALID ((gpui_gsap_tween_t){0U, 0U, 0U})

/* Typed animation channels mapped directly onto GSAP-C's 16 SoA f64 channels */
typedef enum gpui_gsap_prop : uint8_t {
    GPUI_GSAP_PROP_X = 0U,
    GPUI_GSAP_PROP_Y = 1U,
    GPUI_GSAP_PROP_Z = 2U,
    GPUI_GSAP_PROP_SCALE_X = 3U,
    GPUI_GSAP_PROP_SCALE_Y = 4U,
    GPUI_GSAP_PROP_ROTATION = 5U,
    GPUI_GSAP_PROP_ROTATION_X = 6U,
    GPUI_GSAP_PROP_ROTATION_Y = 7U,
    GPUI_GSAP_PROP_SKEW_X = 8U,
    GPUI_GSAP_PROP_SKEW_Y = 9U,
    GPUI_GSAP_PROP_OPACITY = 10U,
    GPUI_GSAP_PROP_WIDTH = 11U,
    GPUI_GSAP_PROP_HEIGHT = 12U,
    GPUI_GSAP_PROP_COLOR_R = 13U,
    GPUI_GSAP_PROP_COLOR_G = 14U,
    GPUI_GSAP_PROP_COLOR_B = 15U,
    GPUI_GSAP_PROP_COUNT = 16U
} gpui_gsap_prop_t;

/* Documented easing curves supported by pinned GSAP-C (f234a8d2daaf) */
typedef enum gpui_gsap_ease : uint8_t {
    GPUI_GSAP_EASE_LINEAR = 0U,
    GPUI_GSAP_EASE_POWER1_OUT = 2U,
    GPUI_GSAP_EASE_POWER2_IN = 4U,
    GPUI_GSAP_EASE_POWER2_OUT = 5U,
    GPUI_GSAP_EASE_POWER2_INOUT = 6U,
    GPUI_GSAP_EASE_POWER3_OUT = 8U,
    GPUI_GSAP_EASE_POWER3_INOUT = 9U,
    GPUI_GSAP_EASE_EXPO_OUT = 17U,
    GPUI_GSAP_EASE_BACK_OUT = 23U,
    GPUI_GSAP_EASE_ELASTIC_OUT = 26U,
    GPUI_GSAP_EASE_BOUNCE_OUT = 29U
} gpui_gsap_ease_t;

typedef enum gpui_gsap_overwrite : uint8_t {
    GPUI_GSAP_OVERWRITE_NONE = 0U,
    GPUI_GSAP_OVERWRITE_ALL = 1U,
    GPUI_GSAP_OVERWRITE_AUTO = 2U
} gpui_gsap_overwrite_t;

typedef enum gpui_gsap_sched_hint : uint8_t {
    GPUI_GSAP_SCHED_IDLE = 0U,
    GPUI_GSAP_SCHED_ACTIVE = 1U
} gpui_gsap_sched_hint_t;

typedef enum gpui_gsap_event_kind : uint8_t {
    GPUI_GSAP_EV_NONE = 0U,
    GPUI_GSAP_EV_START = 1U,
    GPUI_GSAP_EV_UPDATE = 2U,
    GPUI_GSAP_EV_REPEAT = 3U,
    GPUI_GSAP_EV_COMPLETE = 4U
} gpui_gsap_event_kind_t;

typedef void (*gpui_gsap_event_cb_fn)(
    gpui_gsap_event_kind_t kind,
    gpui_gsap_binding_t binding,
    gpui_gsap_tween_t tween,
    void *user_ctx);

typedef struct gpui_gsap_prop_target {
    gpui_gsap_prop_t prop;
    double to_value;
} gpui_gsap_prop_target_t;

typedef struct gpui_gsap_tween_opts {
    double duration_sec;
    double delay_sec;
    gpui_gsap_ease_t ease;
    int32_t repeat; /* 0 = play once, -1 = infinite */
    double repeat_delay_sec;
    bool yoyo;
    gpui_gsap_overwrite_t overwrite;
    bool start_paused;
    gpui_gsap_event_cb_fn on_event;
    void *user_ctx;
    uint32_t cb_mask; /* Bitmask of (1u << GPUI_GSAP_EV_*) */
} gpui_gsap_tween_opts_t;

typedef struct gpui_gsap_config {
    uint32_t max_bindings;
    uint32_t max_tweens;
    uint32_t max_timelines;
    uint32_t max_events;
    uint32_t trace_capacity; /* 0 = tracing disabled */
} gpui_gsap_config_t;

typedef struct gpui_gsap_trace_entry {
    uint64_t frame_token;
    uint32_t binding_slot;
    uint32_t binding_gen;
    uint16_t dirty_mask;
    uint8_t event_kind;
    uint8_t prop_id;
    double value;
} gpui_gsap_trace_entry_t;

typedef struct gpui_gsap_stats {
    uint32_t live_bindings;
    uint32_t peak_bindings;
    uint32_t recycled_bindings;
    uint32_t active_tweens;
    uint64_t total_steps;
    uint64_t duplicate_frame_skips;
    uint64_t deferred_mutations;
    size_t engine_bytes;
} gpui_gsap_stats_t;

GPUI_INLINE gpui_gsap_config_t gpui_gsap_config_default(void) {
    gpui_gsap_config_t c = {
        .max_bindings = 1024U,
        .max_tweens = 2048U,
        .max_timelines = 128U,
        .max_events = 2048U,
        .trace_capacity = 0U,
    };
    return c;
}

GPUI_INLINE gpui_gsap_tween_opts_t gpui_gsap_tween_opts_default(double duration_sec) {
    gpui_gsap_tween_opts_t o = {
        .duration_sec = duration_sec,
        .delay_sec = 0.0,
        .ease = GPUI_GSAP_EASE_POWER2_OUT,
        .repeat = 0,
        .repeat_delay_sec = 0.0,
        .yoyo = false,
        .overwrite = GPUI_GSAP_OVERWRITE_AUTO,
        .start_paused = false,
        .on_event = nullptr,
        .user_ctx = nullptr,
        .cb_mask = 0U,
    };
    return o;
}

/* Lifecycle */
GPUI_API gpui_gsap_t *gpui_gsap_create(const gpui_gsap_config_t *cfg, gpui_allocator_t backing);
GPUI_API void gpui_gsap_destroy(gpui_gsap_t *g);
GPUI_API gpui_status_t gpui_gsap_reset(gpui_gsap_t *g);

/* Generation-checked binding management with safe bounded recycling */
GPUI_API gpui_status_t gpui_gsap_bind(gpui_gsap_t *g, uint64_t owner_id, gpui_gsap_binding_t *out_binding);
GPUI_API gpui_status_t gpui_gsap_unbind(gpui_gsap_t *g, gpui_gsap_binding_t binding);
GPUI_API bool gpui_gsap_binding_valid(const gpui_gsap_t *g, gpui_gsap_binding_t binding);

/* Property access */
GPUI_API gpui_status_t gpui_gsap_set(gpui_gsap_t *g, gpui_gsap_binding_t binding, gpui_gsap_prop_t prop, double value);
GPUI_API gpui_status_t gpui_gsap_get(const gpui_gsap_t *g, gpui_gsap_binding_t binding, gpui_gsap_prop_t prop, double *out_value);
GPUI_API uint16_t gpui_gsap_consume_dirty(gpui_gsap_t *g, gpui_gsap_binding_t binding);

/* Tween creation & playback control */
GPUI_API gpui_status_t gpui_gsap_to(
    gpui_gsap_t *g,
    gpui_gsap_binding_t binding,
    const gpui_gsap_prop_target_t *props,
    uint32_t prop_count,
    const gpui_gsap_tween_opts_t *opts,
    gpui_gsap_tween_t *out_tween);

GPUI_API gpui_status_t gpui_gsap_tween_pause(gpui_gsap_t *g, gpui_gsap_tween_t tw);
GPUI_API gpui_status_t gpui_gsap_tween_resume(gpui_gsap_t *g, gpui_gsap_tween_t tw);
GPUI_API gpui_status_t gpui_gsap_tween_reverse(gpui_gsap_t *g, gpui_gsap_tween_t tw);
GPUI_API gpui_status_t gpui_gsap_tween_seek(gpui_gsap_t *g, gpui_gsap_tween_t tw, double time_sec);
GPUI_API gpui_status_t gpui_gsap_tween_cancel(gpui_gsap_t *g, gpui_gsap_tween_t tw);
GPUI_API gpui_status_t gpui_gsap_cancel_binding(gpui_gsap_t *g, gpui_gsap_binding_t binding, uint16_t prop_mask);

/* Reduced motion & single-clock frame advancement */
GPUI_API void gpui_gsap_set_reduced_motion(gpui_gsap_t *g, bool enabled);
GPUI_API bool gpui_gsap_is_reduced_motion(const gpui_gsap_t *g);

GPUI_API gpui_status_t gpui_gsap_step(
    gpui_gsap_t *g,
    double dt_sec,
    uint64_t frame_token,
    bool *out_any_changed,
    gpui_gsap_sched_hint_t *out_hint);

/* Diagnostics & deterministic trace recording */
GPUI_API gpui_gsap_stats_t gpui_gsap_stats(const gpui_gsap_t *g);
GPUI_API uint32_t gpui_gsap_trace_count(const gpui_gsap_t *g);
GPUI_API const gpui_gsap_trace_entry_t *gpui_gsap_trace_entries(const gpui_gsap_t *g);
GPUI_API void gpui_gsap_trace_clear(gpui_gsap_t *g);

GPUI_EXTERN_C_END

#endif /* GPUI_GSAP_H */
