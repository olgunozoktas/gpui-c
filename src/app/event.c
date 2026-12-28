#include "gpui/event.h"

#include <string.h>

struct gpui_event_queue {
    gpui_event_t *ring;
    size_t capacity;
    size_t head;
    size_t count;
    uint64_t coalesced;
    gpui_allocator_t backing;
};

gpui_event_queue_t *gpui_event_queue_create(size_t capacity, gpui_allocator_t backing) {
    if (capacity == 0U || backing.alloc == nullptr || backing.free == nullptr) {
        return nullptr;
    }
    gpui_event_queue_t *eq = (gpui_event_queue_t *)backing.alloc(
        backing.ctx, sizeof(gpui_event_queue_t), alignof(gpui_event_queue_t));
    if (eq == nullptr) {
        return nullptr;
    }
    memset(eq, 0, sizeof(*eq));
    eq->backing = backing;
    eq->capacity = capacity;
    eq->ring = (gpui_event_t *)backing.alloc(backing.ctx, capacity * sizeof(gpui_event_t), alignof(gpui_event_t));
    if (eq->ring == nullptr) {
        backing.free(backing.ctx, eq, sizeof(gpui_event_queue_t));
        return nullptr;
    }
    return eq;
}

void gpui_event_queue_destroy(gpui_event_queue_t *eq) {
    if (eq == nullptr) {
        return;
    }
    gpui_allocator_t b = eq->backing;
    b.free(b.ctx, eq->ring, eq->capacity * sizeof(gpui_event_t));
    b.free(b.ctx, eq, sizeof(gpui_event_queue_t));
}

gpui_status_t gpui_event_push(gpui_event_queue_t *eq, const gpui_event_t *ev) {
    if (eq == nullptr || ev == nullptr) {
        return GPUI_ERR_INVALID_ARG;
    }
    /* Event Coalescing: merge consecutive POINTER_MOVE or SCROLL or WINDOW_RESIZE events */
    if (eq->count > 0U) {
        size_t tail_idx = (eq->head + eq->count - 1U) % eq->capacity;
        gpui_event_t *prev = &eq->ring[tail_idx];
        if (ev->kind == GPUI_EVENT_POINTER_MOVE && prev->kind == GPUI_EVENT_POINTER_MOVE) {
            prev->x = ev->x;
            prev->y = ev->y;
            prev->timestamp_ns = ev->timestamp_ns;
            eq->coalesced += 1U;
            return GPUI_OK;
        }
        if (ev->kind == GPUI_EVENT_SCROLL && prev->kind == GPUI_EVENT_SCROLL) {
            prev->delta_x += ev->delta_x;
            prev->delta_y += ev->delta_y;
            prev->timestamp_ns = ev->timestamp_ns;
            eq->coalesced += 1U;
            return GPUI_OK;
        }
        if (ev->kind == GPUI_EVENT_WINDOW_RESIZE && prev->kind == GPUI_EVENT_WINDOW_RESIZE) {
            prev->width = ev->width;
            prev->height = ev->height;
            prev->timestamp_ns = ev->timestamp_ns;
            eq->coalesced += 1U;
            return GPUI_OK;
        }
    }
    if (eq->count >= eq->capacity) {
        return GPUI_ERR_CAPACITY_EXCEEDED;
    }
    size_t write_idx = (eq->head + eq->count) % eq->capacity;
    eq->ring[write_idx] = *ev;
    eq->count += 1U;
    return GPUI_OK;
}

bool gpui_event_pop(gpui_event_queue_t *eq, gpui_event_t *out_ev) {
    if (eq == nullptr || out_ev == nullptr || eq->count == 0U) {
        return false;
    }
    *out_ev = eq->ring[eq->head];
    eq->head = (eq->head + 1U) % eq->capacity;
    eq->count -= 1U;
    return true;
}

size_t gpui_event_pending_count(const gpui_event_queue_t *eq) {
    return eq != nullptr ? eq->count : 0U;
}

uint64_t gpui_event_coalesced_count(const gpui_event_queue_t *eq) {
    return eq != nullptr ? eq->coalesced : 0U;
}

/* Keymap */
typedef struct key_binding {
    uint32_t key_code;
    uint8_t modifiers;
    gpui_action_id_t action;
    gpui_action_handler_fn handler;
    void *user_ctx;
} key_binding_t;

struct gpui_keymap {
    key_binding_t *bindings;
    size_t count;
    size_t capacity;
    gpui_allocator_t backing;
};

gpui_keymap_t *gpui_keymap_create(size_t max_bindings, gpui_allocator_t backing) {
    if (max_bindings == 0U || backing.alloc == nullptr || backing.free == nullptr) {
        return nullptr;
    }
    gpui_keymap_t *km = (gpui_keymap_t *)backing.alloc(backing.ctx, sizeof(gpui_keymap_t), alignof(gpui_keymap_t));
    if (km == nullptr) {
        return nullptr;
    }
    memset(km, 0, sizeof(*km));
    km->backing = backing;
    km->capacity = max_bindings;
    km->bindings = (key_binding_t *)backing.alloc(backing.ctx, max_bindings * sizeof(key_binding_t), alignof(key_binding_t));
    if (km->bindings == nullptr) {
        backing.free(backing.ctx, km, sizeof(gpui_keymap_t));
        return nullptr;
    }
    return km;
}

void gpui_keymap_destroy(gpui_keymap_t *km) {
    if (km == nullptr) {
        return;
    }
    gpui_allocator_t b = km->backing;
    b.free(b.ctx, km->bindings, km->capacity * sizeof(key_binding_t));
    b.free(b.ctx, km, sizeof(gpui_keymap_t));
}

gpui_status_t gpui_keymap_bind(
    gpui_keymap_t *km,
    uint32_t key_code,
    uint8_t modifiers,
    gpui_action_id_t action,
    gpui_action_handler_fn handler,
    void *user_ctx) {
    if (km == nullptr || handler == nullptr) {
        return GPUI_ERR_INVALID_ARG;
    }
    if (km->count >= km->capacity) {
        return GPUI_ERR_CAPACITY_EXCEEDED;
    }
    km->bindings[km->count++] = (key_binding_t){
        .key_code = key_code,
        .modifiers = modifiers,
        .action = action,
        .handler = handler,
        .user_ctx = user_ctx,
    };
    return GPUI_OK;
}

bool gpui_keymap_dispatch(const gpui_keymap_t *km, uint32_t key_code, uint8_t modifiers) {
    if (km == nullptr) {
        return false;
    }
    for (size_t i = km->count; i > 0U; --i) {
        const key_binding_t *b = &km->bindings[i - 1U];
        if (b->key_code == key_code && b->modifiers == modifiers) {
            b->handler(b->action, b->user_ctx);
            return true;
        }
    }
    return false;
}
