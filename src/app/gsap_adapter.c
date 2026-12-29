#include "gpui/gsap.h"
#include "gsap.h"

#include <math.h>
#include <string.h>

/* Formally verified arithmetic & generation kernels from src/core/gpui_verified.c (AnTT Polyglot + CBMC) */
extern uint32_t gpui_verified_binding_next_gen(uint32_t gen);
extern uint32_t gpui_verified_binding_matches(uint32_t slot, uint32_t max_slots, uint32_t gen, uint32_t live_gen, uint32_t active);

#define GPUI_GSAP_FREE_NONE UINT32_MAX
#define GPUI_GSAP_DEFER_CAP 512U

typedef struct gpui_gsap_slot {
    uint64_t owner_id;
    uint32_t generation;
    uint32_t gsap_target_id;
    uint32_t next_free;
    bool has_gsap_target;
    bool active;
    bool pending_unbind;
    uint16_t dirty_mask;
    double values[GPUI_GSAP_PROP_COUNT];
} gpui_gsap_slot_t;

typedef struct gpui_gsap_cb_slot {
    gsap_handle_t raw_handle;
    gpui_gsap_binding_t binding;
    gpui_gsap_event_cb_fn cb;
    void *user_ctx;
    uint32_t cb_mask;
    bool active;
} gpui_gsap_cb_slot_t;

typedef enum gpui_gsap_defer_kind : uint8_t {
    GPUI_GSAP_DEFER_UNBIND = 1U,
    GPUI_GSAP_DEFER_RESET = 2U
} gpui_gsap_defer_kind_t;

typedef struct gpui_gsap_defer_op {
    gpui_gsap_defer_kind_t kind;
    gpui_gsap_binding_t binding;
} gpui_gsap_defer_op_t;

struct gpui_gsap {
    gpui_allocator_t backing;
    gpui_gsap_config_t cfg;
    void *engine_mem;
    size_t engine_bytes;
    gsap_engine_t *engine;

    gpui_gsap_slot_t *slots;
    uint32_t *target_to_slot;
    gpui_gsap_cb_slot_t *cb_slots;
    gsap_event_t *ev_scratch; /* Preallocated max_events buffer -> zero truncation & zero steady-state allocs */
    uint32_t free_head;
    uint32_t allocated_slots;

    gpui_gsap_trace_entry_t *trace;
    uint32_t trace_count;

    gpui_gsap_defer_op_t defer_q[GPUI_GSAP_DEFER_CAP];
    uint32_t defer_count;
    bool in_dispatch;
    bool reduced_motion;

    uint64_t last_frame_token;
    bool last_step_changed;
    gpui_gsap_stats_t stats;
};

static uint32_t next_gen(uint32_t g) {
    if (g >= 1U && g <= 1000000U) {
        return gpui_verified_binding_next_gen(g);
    }
    uint32_t ng = g + 1U;
    return ng == 0U ? 1U : ng;
}

static void record_trace(
    gpui_gsap_t *g,
    uint64_t frame_token,
    uint32_t slot,
    uint32_t gen,
    uint16_t dirty_mask,
    uint8_t ev_kind,
    uint8_t prop_id,
    double value) {
    if (g->trace == nullptr || g->trace_count >= g->cfg.trace_capacity) {
        return;
    }
    gpui_gsap_trace_entry_t *e = &g->trace[g->trace_count++];
    e->frame_token = frame_token;
    e->binding_slot = slot;
    e->binding_gen = gen;
    e->dirty_mask = dirty_mask;
    e->event_kind = ev_kind;
    e->prop_id = prop_id;
    e->value = value;
}

static bool slot_is_valid(const gpui_gsap_t *g, gpui_gsap_binding_t b) {
    if (g == nullptr || b.slot >= g->cfg.max_bindings) {
        return false;
    }
    const gpui_gsap_slot_t *s = &g->slots[b.slot];
    uint32_t act = (s->active && !s->pending_unbind) ? 1U : 0U;
    if (b.generation <= 1000000U && s->generation <= 1000000U) {
        return gpui_verified_binding_matches(b.slot, g->cfg.max_bindings, b.generation, s->generation, act) == 1U;
    }
    return act != 0U && b.generation != 0U && s->generation == b.generation;
}

static void clear_cb_for_binding(gpui_gsap_t *g, gpui_gsap_binding_t b) {
    for (uint32_t i = 0U; i < g->cfg.max_tweens; ++i) {
        if (g->cb_slots[i].active &&
            g->cb_slots[i].binding.slot == b.slot &&
            g->cb_slots[i].binding.generation == b.generation) {
            g->cb_slots[i].active = false;
        }
    }
}

static void execute_unbind_immediate(gpui_gsap_t *g, gpui_gsap_binding_t b) {
    if (b.slot >= g->cfg.max_bindings || b.generation == 0U) {
        return;
    }
    gpui_gsap_slot_t *s = &g->slots[b.slot];
    if (!s->active || s->generation != b.generation) {
        return;
    }
    if (s->has_gsap_target) {
        gsap_kill_tweens_of(g->engine, s->gsap_target_id, 0xFFFFU);
    }
    clear_cb_for_binding(g, b);
    s->active = false;
    s->pending_unbind = false;
    s->dirty_mask = 0U;
    s->owner_id = 0U;
    s->generation = next_gen(s->generation);
    s->next_free = g->free_head;
    g->free_head = b.slot;
    if (g->stats.live_bindings > 0U) {
        g->stats.live_bindings -= 1U;
    }
}

static void execute_reset_immediate(gpui_gsap_t *g) {
    gsap_engine_reset(g->engine);
    gsap_set_track_dirty(g->engine, 1U);
    for (uint32_t i = 0U; i < g->cfg.max_bindings; ++i) {
        g->slots[i].generation = next_gen(g->slots[i].generation);
        g->slots[i].active = false;
        g->slots[i].pending_unbind = false;
        g->slots[i].has_gsap_target = false;
        g->slots[i].gsap_target_id = 0U;
        g->slots[i].dirty_mask = 0U;
        g->slots[i].owner_id = 0U;
        g->slots[i].next_free = GPUI_GSAP_FREE_NONE;
        memset(g->slots[i].values, 0, sizeof(g->slots[i].values));
        g->target_to_slot[i] = GPUI_GSAP_FREE_NONE;
    }
    for (uint32_t i = 0U; i < g->cfg.max_tweens; ++i) {
        g->cb_slots[i].active = false;
    }
    g->free_head = GPUI_GSAP_FREE_NONE;
    g->allocated_slots = 0U;
    g->stats.live_bindings = 0U;
    g->last_frame_token = 0U;
    g->last_step_changed = false;
}

static void flush_deferred_ops(gpui_gsap_t *g) {
    for (uint32_t i = 0U; i < g->defer_count; ++i) {
        gpui_gsap_defer_op_t op = g->defer_q[i];
        if (op.kind == GPUI_GSAP_DEFER_UNBIND) {
            execute_unbind_immediate(g, op.binding);
        } else if (op.kind == GPUI_GSAP_DEFER_RESET) {
            execute_reset_immediate(g);
        }
    }
    g->defer_count = 0U;
}

gpui_gsap_t *gpui_gsap_create(const gpui_gsap_config_t *cfg, gpui_allocator_t backing) {
    gpui_gsap_config_t c = (cfg != nullptr) ? *cfg : gpui_gsap_config_default();
    gpui_allocator_t a = (backing.alloc != nullptr) ? backing : gpui_allocator_system();
    if (c.max_bindings == 0U || c.max_bindings > 65536U) { c.max_bindings = 1024U; }
    if (c.max_tweens == 0U || c.max_tweens > 131072U) { c.max_tweens = 2048U; }
    if (c.max_timelines == 0U || c.max_timelines > 4096U) { c.max_timelines = 128U; }
    if (c.max_events == 0U || c.max_events > 65536U) { c.max_events = 2048U; }

    size_t req = gsap_engine_required_bytes(c.max_bindings, c.max_tweens, c.max_timelines, c.max_events);
    if (req == 0U) {
        return nullptr;
    }

    gpui_gsap_t *g = (gpui_gsap_t *)a.alloc(a.ctx, sizeof(gpui_gsap_t), alignof(gpui_gsap_t));
    if (g == nullptr) {
        return nullptr;
    }
    memset(g, 0, sizeof(*g));
    g->backing = a;
    g->cfg = c;
    g->engine_bytes = req;
    g->free_head = GPUI_GSAP_FREE_NONE;

    g->engine_mem = a.alloc(a.ctx, req, 64U);
    g->slots = (gpui_gsap_slot_t *)a.alloc(a.ctx, (size_t)c.max_bindings * sizeof(gpui_gsap_slot_t), alignof(gpui_gsap_slot_t));
    g->target_to_slot = (uint32_t *)a.alloc(a.ctx, (size_t)c.max_bindings * sizeof(uint32_t), alignof(uint32_t));
    g->cb_slots = (gpui_gsap_cb_slot_t *)a.alloc(a.ctx, (size_t)c.max_tweens * sizeof(gpui_gsap_cb_slot_t), alignof(gpui_gsap_cb_slot_t));
    g->ev_scratch = (gsap_event_t *)a.alloc(a.ctx, (size_t)c.max_events * sizeof(gsap_event_t), alignof(gsap_event_t));
    if (c.trace_capacity > 0U) {
        g->trace = (gpui_gsap_trace_entry_t *)a.alloc(
            a.ctx, (size_t)c.trace_capacity * sizeof(gpui_gsap_trace_entry_t), alignof(gpui_gsap_trace_entry_t));
    }

    if (g->engine_mem == nullptr || g->slots == nullptr || g->target_to_slot == nullptr ||
        g->cb_slots == nullptr || g->ev_scratch == nullptr || (c.trace_capacity > 0U && g->trace == nullptr)) {
        gpui_gsap_destroy(g);
        return nullptr;
    }

    g->engine = gsap_engine_init(g->engine_mem, req, c.max_bindings, c.max_tweens, c.max_timelines, c.max_events);
    if (g->engine == nullptr) {
        gpui_gsap_destroy(g);
        return nullptr;
    }
    gsap_set_track_dirty(g->engine, 1U);

    memset(g->slots, 0, (size_t)c.max_bindings * sizeof(gpui_gsap_slot_t));
    memset(g->cb_slots, 0, (size_t)c.max_tweens * sizeof(gpui_gsap_cb_slot_t));
    for (uint32_t i = 0U; i < c.max_bindings; ++i) {
        g->slots[i].generation = 1U;
        g->slots[i].next_free = GPUI_GSAP_FREE_NONE;
        g->target_to_slot[i] = GPUI_GSAP_FREE_NONE;
    }
    g->stats.engine_bytes = req;
    return g;
}

void gpui_gsap_destroy(gpui_gsap_t *g) {
    if (g == nullptr) {
        return;
    }
    gpui_allocator_t a = g->backing;
    if (g->trace != nullptr) {
        a.free(a.ctx, g->trace, (size_t)g->cfg.trace_capacity * sizeof(gpui_gsap_trace_entry_t));
    }
    if (g->ev_scratch != nullptr) {
        a.free(a.ctx, g->ev_scratch, (size_t)g->cfg.max_events * sizeof(gsap_event_t));
    }
    if (g->cb_slots != nullptr) {
        a.free(a.ctx, g->cb_slots, (size_t)g->cfg.max_tweens * sizeof(gpui_gsap_cb_slot_t));
    }
    if (g->target_to_slot != nullptr) {
        a.free(a.ctx, g->target_to_slot, (size_t)g->cfg.max_bindings * sizeof(uint32_t));
    }
    if (g->slots != nullptr) {
        a.free(a.ctx, g->slots, (size_t)g->cfg.max_bindings * sizeof(gpui_gsap_slot_t));
    }
    if (g->engine_mem != nullptr) {
        a.free(a.ctx, g->engine_mem, g->engine_bytes);
    }
    a.free(a.ctx, g, sizeof(gpui_gsap_t));
}

gpui_status_t gpui_gsap_reset(gpui_gsap_t *g) {
    if (g == nullptr) {
        return GPUI_ERR_INVALID_ARG;
    }
    if (g->in_dispatch) {
        if (g->defer_count >= GPUI_GSAP_DEFER_CAP) {
            return GPUI_ERR_CAPACITY_EXCEEDED;
        }
        g->defer_q[g->defer_count++] = (gpui_gsap_defer_op_t){
            .kind = GPUI_GSAP_DEFER_RESET,
            .binding = GPUI_GSAP_BINDING_INVALID,
        };
        g->stats.deferred_mutations += 1U;
        return GPUI_OK;
    }
    execute_reset_immediate(g);
    return GPUI_OK;
}

gpui_status_t gpui_gsap_bind(gpui_gsap_t *g, uint64_t owner_id, gpui_gsap_binding_t *out_binding) {
    if (g == nullptr || out_binding == nullptr) {
        return GPUI_ERR_INVALID_ARG;
    }
    if (g->in_dispatch) {
        return GPUI_ERR_INVALID_STATE;
    }
    uint32_t slot_idx = GPUI_GSAP_FREE_NONE;
    bool recycled = false;
    if (g->free_head != GPUI_GSAP_FREE_NONE) {
        slot_idx = g->free_head;
        g->free_head = g->slots[slot_idx].next_free;
        g->slots[slot_idx].next_free = GPUI_GSAP_FREE_NONE;
        recycled = true;
    } else if (g->allocated_slots < g->cfg.max_bindings) {
        slot_idx = g->allocated_slots++;
    } else {
        return GPUI_ERR_CAPACITY_EXCEEDED;
    }

    gpui_gsap_slot_t *s = &g->slots[slot_idx];
    if (!s->has_gsap_target) {
        uint32_t tid = gsap_target_create(g->engine);
        if (tid == UINT32_MAX || tid >= g->cfg.max_bindings) {
            return GPUI_ERR_CAPACITY_EXCEEDED;
        }
        s->gsap_target_id = tid;
        s->has_gsap_target = true;
        g->target_to_slot[tid] = slot_idx;
    } else {
        gsap_kill_tweens_of(g->engine, s->gsap_target_id, 0xFFFFU);
    }

    s->owner_id = owner_id;
    s->active = true;
    s->pending_unbind = false;
    s->dirty_mask = 0U;

    /* Pause dirty tracking during initial channel default seeding so idle bind() never triggers spurious dirty wakeups */
    gsap_set_track_dirty(g->engine, 0U);
    for (uint32_t p = 0U; p < GPUI_GSAP_PROP_COUNT; ++p) {
        double def_v = (p == GPUI_GSAP_PROP_SCALE_X || p == GPUI_GSAP_PROP_SCALE_Y || p == GPUI_GSAP_PROP_OPACITY)
                           ? 1.0
                           : 0.0;
        s->values[p] = def_v;
        gsap_target_set(g->engine, s->gsap_target_id, p, def_v);
    }
    gsap_set_track_dirty(g->engine, 1U);

    g->stats.live_bindings += 1U;
    if (g->stats.live_bindings > g->stats.peak_bindings) {
        g->stats.peak_bindings = g->stats.live_bindings;
    }
    if (recycled) {
        g->stats.recycled_bindings += 1U;
    }
    *out_binding = (gpui_gsap_binding_t){.slot = slot_idx, .generation = s->generation};
    return GPUI_OK;
}

gpui_status_t gpui_gsap_unbind(gpui_gsap_t *g, gpui_gsap_binding_t binding) {
    if (!slot_is_valid(g, binding)) {
        return GPUI_ERR_INVALID_HANDLE;
    }
    if (g->in_dispatch) {
        if (g->defer_count >= GPUI_GSAP_DEFER_CAP) {
            return GPUI_ERR_CAPACITY_EXCEEDED;
        }
        g->slots[binding.slot].pending_unbind = true;
        g->defer_q[g->defer_count++] = (gpui_gsap_defer_op_t){
            .kind = GPUI_GSAP_DEFER_UNBIND,
            .binding = binding,
        };
        g->stats.deferred_mutations += 1U;
        return GPUI_OK;
    }
    execute_unbind_immediate(g, binding);
    return GPUI_OK;
}

bool gpui_gsap_binding_valid(const gpui_gsap_t *g, gpui_gsap_binding_t binding) {
    return slot_is_valid(g, binding);
}

gpui_status_t gpui_gsap_set(gpui_gsap_t *g, gpui_gsap_binding_t binding, gpui_gsap_prop_t prop, double value) {
    if (!slot_is_valid(g, binding) || (uint32_t)prop >= GPUI_GSAP_PROP_COUNT || !GPUI_ISFINITE(value)) {
        return GPUI_ERR_INVALID_ARG;
    }
    gpui_gsap_slot_t *s = &g->slots[binding.slot];
    s->values[prop] = value;
    s->dirty_mask |= (uint16_t)(1U << (uint32_t)prop);
    gsap_set_track_dirty(g->engine, 0U);
    gsap_target_set(g->engine, s->gsap_target_id, (uint32_t)prop, value);
    gsap_set_track_dirty(g->engine, 1U);
    return GPUI_OK;
}

gpui_status_t gpui_gsap_get(const gpui_gsap_t *g, gpui_gsap_binding_t binding, gpui_gsap_prop_t prop, double *out_value) {
    if (!slot_is_valid(g, binding) || (uint32_t)prop >= GPUI_GSAP_PROP_COUNT || out_value == nullptr) {
        return GPUI_ERR_INVALID_ARG;
    }
    *out_value = g->slots[binding.slot].values[prop];
    return GPUI_OK;
}

uint16_t gpui_gsap_consume_dirty(gpui_gsap_t *g, gpui_gsap_binding_t binding) {
    if (!slot_is_valid(g, binding)) {
        return 0U;
    }
    uint16_t m = g->slots[binding.slot].dirty_mask;
    g->slots[binding.slot].dirty_mask = 0U;
    return m;
}

static uint32_t map_cb_mask_to_gsap(uint32_t cb_mask) {
    uint32_t flags = 0U;
    if ((cb_mask & (1U << GPUI_GSAP_EV_START)) != 0U) { flags |= GSAP_CB_START; }
    if ((cb_mask & (1U << GPUI_GSAP_EV_UPDATE)) != 0U) { flags |= GSAP_CB_UPDATE; }
    if ((cb_mask & (1U << GPUI_GSAP_EV_REPEAT)) != 0U) { flags |= GSAP_CB_REPEAT; }
    if ((cb_mask & (1U << GPUI_GSAP_EV_COMPLETE)) != 0U) { flags |= GSAP_CB_COMPLETE; }
    return flags;
}

static bool valid_ease(gpui_gsap_ease_t e) {
    switch (e) {
        case GPUI_GSAP_EASE_LINEAR:
        case GPUI_GSAP_EASE_POWER1_OUT:
        case GPUI_GSAP_EASE_POWER2_IN:
        case GPUI_GSAP_EASE_POWER2_OUT:
        case GPUI_GSAP_EASE_POWER2_INOUT:
        case GPUI_GSAP_EASE_POWER3_OUT:
        case GPUI_GSAP_EASE_POWER3_INOUT:
        case GPUI_GSAP_EASE_EXPO_OUT:
        case GPUI_GSAP_EASE_BACK_OUT:
        case GPUI_GSAP_EASE_ELASTIC_OUT:
        case GPUI_GSAP_EASE_BOUNCE_OUT:
            return true;
        default:
            return false;
    }
}

gpui_status_t gpui_gsap_to(
    gpui_gsap_t *g,
    gpui_gsap_binding_t binding,
    const gpui_gsap_prop_target_t *props,
    uint32_t prop_count,
    const gpui_gsap_tween_opts_t *opts,
    gpui_gsap_tween_t *out_tween) {
    if (!slot_is_valid(g, binding) || props == nullptr || prop_count == 0U || prop_count > GPUI_GSAP_PROP_COUNT) {
        return GPUI_ERR_INVALID_ARG;
    }
    gpui_gsap_tween_opts_t o = (opts != nullptr) ? *opts : gpui_gsap_tween_opts_default(0.3);
    if (o.duration_sec < 0.0 || !GPUI_ISFINITE(o.duration_sec) ||
        o.delay_sec < 0.0 || !GPUI_ISFINITE(o.delay_sec) ||
        o.repeat_delay_sec < 0.0 || !GPUI_ISFINITE(o.repeat_delay_sec) ||
        o.repeat < -1 || !valid_ease(o.ease) || o.overwrite > GPUI_GSAP_OVERWRITE_AUTO) {
        return GPUI_ERR_INVALID_ARG;
    }

    double dur = g->reduced_motion ? 0.0 : o.duration_sec;
    double delay = g->reduced_motion ? 0.0 : o.delay_sec;
    int32_t repeat = g->reduced_motion ? 0 : o.repeat;

    uint32_t gsap_cb_flags = map_cb_mask_to_gsap(o.cb_mask);
    if (g->trace != nullptr) {
        gsap_cb_flags |= (GSAP_CB_START | GSAP_CB_COMPLETE);
    }

    gpui_gsap_slot_t *s = &g->slots[binding.slot];
    /* Exact upstream flag: GSAP_TW_FLAG_START_PAUSED = (1u << 14), NOT (1u << 3) (which is FROM!) */
    uint32_t mode_flags = o.start_paused ? GSAP_TW_FLAG_START_PAUSED : 0U;

    gsap_handle_t h = gsap_tween_begin(
        g->engine,
        s->gsap_target_id,
        GSAP_INVALID_HANDLE,
        dur,
        delay,
        (uint32_t)o.ease,
        0.0,
        0.0,
        repeat,
        o.repeat_delay_sec,
        o.yoyo ? 1U : 0U,
        (uint32_t)o.overwrite,
        gsap_cb_flags,
        mode_flags);
    if (h == GSAP_INVALID_HANDLE) {
        return GPUI_ERR_CAPACITY_EXCEEDED;
    }

    for (uint32_t i = 0U; i < prop_count; ++i) {
        if ((uint32_t)props[i].prop >= GPUI_GSAP_PROP_COUNT || !GPUI_ISFINITE(props[i].to_value)) {
            gsap_tween_kill(g->engine, h);
            return GPUI_ERR_INVALID_ARG;
        }
        double from_v = s->values[props[i].prop];
        if (gsap_tween_add_prop(g->engine, h, (uint32_t)props[i].prop, from_v, props[i].to_value) == 0) {
            gsap_tween_kill(g->engine, h);
            return GPUI_ERR_CAPACITY_EXCEEDED;
        }
    }
    gsap_tween_commit(g->engine, h, 0.0, 0);

    uint32_t tw_slot = h & GSAP_SLOT_MASK;
    if (tw_slot < g->cfg.max_tweens) {
        g->cb_slots[tw_slot] = (gpui_gsap_cb_slot_t){
            .raw_handle = h,
            .binding = binding,
            .cb = o.on_event,
            .user_ctx = o.user_ctx,
            .cb_mask = o.cb_mask,
            .active = (o.on_event != nullptr || g->trace != nullptr),
        };
    }

    if (out_tween != nullptr) {
        *out_tween = (gpui_gsap_tween_t){
            .raw_handle = h,
            .binding_slot = binding.slot,
            .binding_gen = binding.generation,
        };
    }
    return GPUI_OK;
}

static bool tween_is_valid(const gpui_gsap_t *g, gpui_gsap_tween_t tw) {
    if (g == nullptr || tw.raw_handle == GSAP_INVALID_HANDLE) {
        return false;
    }
    gpui_gsap_binding_t b = {.slot = tw.binding_slot, .generation = tw.binding_gen};
    return slot_is_valid(g, b) && (gsap_tween_is_valid(g->engine, tw.raw_handle) != 0);
}

gpui_status_t gpui_gsap_tween_pause(gpui_gsap_t *g, gpui_gsap_tween_t tw) {
    if (!tween_is_valid(g, tw)) { return GPUI_ERR_INVALID_HANDLE; }
    gsap_tween_pause(g->engine, tw.raw_handle);
    return GPUI_OK;
}

gpui_status_t gpui_gsap_tween_resume(gpui_gsap_t *g, gpui_gsap_tween_t tw) {
    if (!tween_is_valid(g, tw)) { return GPUI_ERR_INVALID_HANDLE; }
    gsap_tween_resume(g->engine, tw.raw_handle);
    return GPUI_OK;
}

gpui_status_t gpui_gsap_tween_reverse(gpui_gsap_t *g, gpui_gsap_tween_t tw) {
    if (!tween_is_valid(g, tw)) { return GPUI_ERR_INVALID_HANDLE; }
    gsap_tween_reverse(g->engine, tw.raw_handle);
    return GPUI_OK;
}

gpui_status_t gpui_gsap_tween_seek(gpui_gsap_t *g, gpui_gsap_tween_t tw, double time_sec) {
    if (!tween_is_valid(g, tw)) { return GPUI_ERR_INVALID_HANDLE; }
    if (!GPUI_ISFINITE(time_sec) || time_sec < 0.0) { return GPUI_ERR_INVALID_ARG; }
    gsap_tween_seek(g->engine, tw.raw_handle, time_sec);
    /* Synchronize sought values immediately into persistent binding snapshot */
    gpui_gsap_slot_t *s = &g->slots[tw.binding_slot];
    for (uint32_t p = 0U; p < GPUI_GSAP_PROP_COUNT; ++p) {
        double v = gsap_target_get(g->engine, s->gsap_target_id, p);
        if (v != s->values[p]) {
            s->values[p] = v;
            s->dirty_mask |= (uint16_t)(1U << p);
        }
    }
    return GPUI_OK;
}

gpui_status_t gpui_gsap_tween_cancel(gpui_gsap_t *g, gpui_gsap_tween_t tw) {
    if (!tween_is_valid(g, tw)) { return GPUI_ERR_INVALID_HANDLE; }
    uint32_t tw_slot = tw.raw_handle & GSAP_SLOT_MASK;
    if (tw_slot < g->cfg.max_tweens && g->cb_slots[tw_slot].raw_handle == tw.raw_handle) {
        g->cb_slots[tw_slot].active = false;
    }
    gsap_tween_kill(g->engine, tw.raw_handle);
    return GPUI_OK;
}

gpui_status_t gpui_gsap_cancel_binding(gpui_gsap_t *g, gpui_gsap_binding_t binding, uint16_t prop_mask) {
    if (!slot_is_valid(g, binding)) {
        return GPUI_ERR_INVALID_HANDLE;
    }
    if (prop_mask == 0U) {
        prop_mask = 0xFFFFU;
    }
    gsap_kill_tweens_of(g->engine, g->slots[binding.slot].gsap_target_id, prop_mask);
    /* Clear callbacks for any tweens on this binding that are no longer valid */
    for (uint32_t i = 0U; i < g->cfg.max_tweens; ++i) {
        if (g->cb_slots[i].active &&
            g->cb_slots[i].binding.slot == binding.slot &&
            g->cb_slots[i].binding.generation == binding.generation &&
            gsap_tween_is_valid(g->engine, g->cb_slots[i].raw_handle) == 0) {
            g->cb_slots[i].active = false;
        }
    }
    return GPUI_OK;
}

void gpui_gsap_set_reduced_motion(gpui_gsap_t *g, bool enabled) {
    if (g != nullptr) {
        g->reduced_motion = enabled;
    }
}

bool gpui_gsap_is_reduced_motion(const gpui_gsap_t *g) {
    return g != nullptr && g->reduced_motion;
}

static bool drain_dirty_into_slots(gpui_gsap_t *g, uint64_t frame_token) {
    uint32_t dirty_n = gsap_dirty_count(g->engine);
    const uint32_t *dirty_ids = gsap_dirty_list_ptr(g->engine);
    const uint16_t *dirty_masks = gsap_dirty_mask_ptr(g->engine);

    bool any_changed = false;
    for (uint32_t i = 0U; i < dirty_n; ++i) {
        uint32_t tid = dirty_ids[i];
        if (tid >= g->cfg.max_bindings) { continue; }
        uint32_t slot_idx = g->target_to_slot[tid];
        if (slot_idx == GPUI_GSAP_FREE_NONE || slot_idx >= g->cfg.max_bindings) { continue; }
        gpui_gsap_slot_t *s = &g->slots[slot_idx];
        if (!s->active || s->pending_unbind) { continue; }

        uint16_t mask = dirty_masks[tid];
        if (mask == 0U) { continue; }
        s->dirty_mask |= mask;
        any_changed = true;
        for (uint32_t p = 0U; p < GPUI_GSAP_PROP_COUNT; ++p) {
            if ((mask & (uint16_t)(1U << p)) != 0U) {
                double val = gsap_target_get(g->engine, tid, p);
                s->values[p] = val;
                record_trace(g, frame_token, slot_idx, s->generation, mask, GPUI_GSAP_EV_NONE, (uint8_t)p, val);
            }
        }
    }
    return any_changed;
}

gpui_status_t gpui_gsap_step(
    gpui_gsap_t *g,
    double dt_sec,
    uint64_t frame_token,
    bool *out_any_changed,
    gpui_gsap_sched_hint_t *out_hint) {
    if (g == nullptr || !GPUI_ISFINITE(dt_sec) || dt_sec < 0.0) {
        return GPUI_ERR_INVALID_ARG;
    }
    if (g->in_dispatch) {
        return GPUI_ERR_INVALID_STATE;
    }
    if (out_any_changed != nullptr) { *out_any_changed = false; }
    if (out_hint != nullptr) { *out_hint = GPUI_GSAP_SCHED_IDLE; }

    /* One owner of time: monotonic frame_token guard (<= prevents alternating multi-window double ticks!) */
    if (frame_token != 0U && frame_token <= g->last_frame_token) {
        g->stats.duplicate_frame_skips += 1U;
        uint32_t act = gsap_active_total_count(g->engine);
        if (out_any_changed != nullptr) {
            *out_any_changed = (frame_token == g->last_frame_token) && g->last_step_changed;
        }
        if (out_hint != nullptr) {
            *out_hint = act > 0U ? GPUI_GSAP_SCHED_ACTIVE : GPUI_GSAP_SCHED_IDLE;
        }
        return GPUI_OK;
    }
    if (frame_token != 0U) {
        g->last_frame_token = frame_token;
    }
    g->stats.total_steps += 1U;

    uint32_t active_before = gsap_active_total_count(g->engine);
    uint32_t pre_dirty = gsap_dirty_count(g->engine);
    uint32_t pre_events = gsap_event_count(g->engine);
    if (active_before == 0U && pre_dirty == 0U && pre_events == 0U) {
        g->stats.active_tweens = 0U;
        g->last_step_changed = false;
        return GPUI_OK;
    }

    bool any_changed = false;
    uint32_t dispatch_n = 0U;

    /* Preserve any pre-tick 0-duration / reduced-motion dirty targets & events BEFORE gsap_tick clears frame buffers! */
    if (pre_dirty > 0U) {
        any_changed |= drain_dirty_into_slots(g, frame_token);
    }
    if (pre_events > 0U) {
        const gsap_event_t *pevs = gsap_events_ptr(g->engine);
        uint32_t copy_n = pre_events <= g->cfg.max_events ? pre_events : g->cfg.max_events;
        if (pevs != nullptr && copy_n > 0U) {
            memcpy(g->ev_scratch, pevs, (size_t)copy_n * sizeof(gsap_event_t));
            dispatch_n = copy_n;
        }
    }

    if (active_before > 0U) {
        (void)gsap_tick(g->engine, dt_sec);
        any_changed |= drain_dirty_into_slots(g, frame_token);
        uint32_t post_events = gsap_event_count(g->engine);
        const gsap_event_t *evs = gsap_events_ptr(g->engine);
        if (evs != nullptr && post_events > 0U && dispatch_n < g->cfg.max_events) {
            uint32_t avail = g->cfg.max_events - dispatch_n;
            uint32_t copy_n = post_events <= avail ? post_events : avail;
            memcpy(g->ev_scratch + dispatch_n, evs, (size_t)copy_n * sizeof(gsap_event_t));
            dispatch_n += copy_n;
        }
    }
    gsap_clear_frame_buffers(g->engine);

    /* Dispatch ALL snapshotted events safely with deferred structural mutation guard */
    g->in_dispatch = true;
    for (uint32_t i = 0U; i < dispatch_n; ++i) {
        gsap_handle_t h = g->ev_scratch[i].handle;
        uint32_t tw_slot = h & GSAP_SLOT_MASK;
        if (tw_slot >= g->cfg.max_tweens) { continue; }
        gpui_gsap_cb_slot_t *cb = &g->cb_slots[tw_slot];
        if (!cb->active || cb->raw_handle != h) { continue; }
        if (!slot_is_valid(g, cb->binding)) { continue; }

        gpui_gsap_event_kind_t kind = GPUI_GSAP_EV_NONE;
        switch (g->ev_scratch[i].type) {
            case GSAP_EV_START: kind = GPUI_GSAP_EV_START; break;
            case GSAP_EV_UPDATE: kind = GPUI_GSAP_EV_UPDATE; break;
            case GSAP_EV_REPEAT: kind = GPUI_GSAP_EV_REPEAT; break;
            case GSAP_EV_COMPLETE: kind = GPUI_GSAP_EV_COMPLETE; break;
            default: break;
        }
        if (kind == GPUI_GSAP_EV_NONE) { continue; }

        record_trace(g, frame_token, cb->binding.slot, cb->binding.generation, 0U, (uint8_t)kind, 0U, 0.0);

        gpui_gsap_event_cb_fn fn = cb->cb;
        void *uctx = cb->user_ctx;
        uint32_t mask = cb->cb_mask;
        gpui_gsap_binding_t b = cb->binding;
        if (kind == GPUI_GSAP_EV_COMPLETE && cb->raw_handle == h) {
            /* Clear BEFORE invoking user callback so any nested tween reusing tw_slot survives intact! */
            cb->active = false;
        }
        if (fn != nullptr && (mask & (1U << (uint32_t)kind)) != 0U) {
            gpui_gsap_tween_t tw = {
                .raw_handle = h,
                .binding_slot = b.slot,
                .binding_gen = b.generation,
            };
            fn(kind, b, tw, uctx);
        }
    }
    g->in_dispatch = false;
    flush_deferred_ops(g);

    uint32_t active_after = gsap_active_total_count(g->engine);
    g->stats.active_tweens = active_after;
    g->last_step_changed = any_changed;
    if (out_any_changed != nullptr) {
        *out_any_changed = any_changed;
    }
    if (out_hint != nullptr) {
        /* Matches TLA+ IdleSchedulesNoFrame: when 0 active tweens remain, schedule IDLE! */
        *out_hint = (active_after > 0U || gsap_dirty_count(g->engine) > 0U || gsap_event_count(g->engine) > 0U)
                        ? GPUI_GSAP_SCHED_ACTIVE
                        : GPUI_GSAP_SCHED_IDLE;
    }
    return GPUI_OK;
}

gpui_gsap_stats_t gpui_gsap_stats(const gpui_gsap_t *g) {
    gpui_gsap_stats_t z = {0};
    return g != nullptr ? g->stats : z;
}

uint32_t gpui_gsap_trace_count(const gpui_gsap_t *g) {
    return g != nullptr ? g->trace_count : 0U;
}

const gpui_gsap_trace_entry_t *gpui_gsap_trace_entries(const gpui_gsap_t *g) {
    return g != nullptr ? g->trace : nullptr;
}

void gpui_gsap_trace_clear(gpui_gsap_t *g) {
    if (g != nullptr) {
        g->trace_count = 0U;
    }
}
