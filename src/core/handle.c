#include "gpui/handle.h"

#include <string.h>

typedef enum slot_state : uint8_t {
    SLOT_FREE = 0U,
    SLOT_OCCUPIED = 1U,
    SLOT_RETIRED = 2U
} slot_state_t;

struct gpui_slot_map {
    uint8_t *payload;
    uint32_t *generations;
    uint8_t *states;
    uint32_t *free_stack;
    uint32_t capacity;
    uint32_t free_top;
    uint32_t live_count;
    uint32_t retired_count;
    uint32_t max_gen;
    size_t elem_size;
    size_t payload_bytes;
    uint8_t tag;
    gpui_allocator_t backing;
};

gpui_slot_map_t *gpui_slot_map_create(
    uint32_t max_slots,
    size_t elem_size,
    uint8_t tag,
    gpui_allocator_t backing) {
    if (max_slots == 0U || elem_size == 0U || backing.alloc == nullptr || backing.free == nullptr) {
        return nullptr;
    }
    size_t payload_bytes = 0U;
    size_t gen_bytes = 0U;
    size_t stack_bytes = 0U;
    if (gpui_ckd_mul_size(&payload_bytes, (size_t)max_slots, elem_size) ||
        gpui_ckd_mul_size(&gen_bytes, (size_t)max_slots, sizeof(uint32_t)) ||
        gpui_ckd_mul_size(&stack_bytes, (size_t)max_slots, sizeof(uint32_t))) {
        return nullptr;
    }

    gpui_slot_map_t *m = (gpui_slot_map_t *)backing.alloc(backing.ctx, sizeof(gpui_slot_map_t), alignof(gpui_slot_map_t));
    if (m == nullptr) {
        return nullptr;
    }
    memset(m, 0, sizeof(*m));
    m->backing = backing;
    m->capacity = max_slots;
    m->elem_size = elem_size;
    m->payload_bytes = payload_bytes;
    m->tag = tag;
    m->max_gen = GPUI_HANDLE_MAX_GEN;

    m->payload = (uint8_t *)backing.alloc(backing.ctx, payload_bytes, alignof(max_align_t));
    m->generations = (uint32_t *)backing.alloc(backing.ctx, gen_bytes, alignof(uint32_t));
    m->states = (uint8_t *)backing.alloc(backing.ctx, (size_t)max_slots, 1U);
    m->free_stack = (uint32_t *)backing.alloc(backing.ctx, stack_bytes, alignof(uint32_t));
    if (m->payload == nullptr || m->generations == nullptr || m->states == nullptr || m->free_stack == nullptr) {
        gpui_slot_map_destroy(m);
        return nullptr;
    }

    memset(m->payload, 0, payload_bytes);
    memset(m->states, SLOT_FREE, (size_t)max_slots);
    for (uint32_t i = 0U; i < max_slots; ++i) {
        m->generations[i] = 1U;
        m->free_stack[i] = max_slots - 1U - i;
    }
    m->free_top = max_slots;
    return m;
}

void gpui_slot_map_destroy(gpui_slot_map_t *map) {
    if (map == nullptr) {
        return;
    }
    gpui_allocator_t b = map->backing;
    if (map->payload != nullptr) {
        b.free(b.ctx, map->payload, map->payload_bytes);
    }
    if (map->generations != nullptr) {
        b.free(b.ctx, map->generations, (size_t)map->capacity * sizeof(uint32_t));
    }
    if (map->states != nullptr) {
        b.free(b.ctx, map->states, (size_t)map->capacity);
    }
    if (map->free_stack != nullptr) {
        b.free(b.ctx, map->free_stack, (size_t)map->capacity * sizeof(uint32_t));
    }
    b.free(b.ctx, map, sizeof(gpui_slot_map_t));
}

gpui_status_t gpui_slot_map_insert(
    gpui_slot_map_t *map,
    const void *elem_data,
    gpui_handle_t *out_handle) {
    if (map == nullptr || out_handle == nullptr) {
        return GPUI_ERR_INVALID_ARG;
    }
    *out_handle = GPUI_HANDLE_INVALID;
    if (map->free_top == 0U) {
        return GPUI_ERR_CAPACITY_EXCEEDED;
    }
    uint32_t idx = map->free_stack[--map->free_top];
    map->states[idx] = SLOT_OCCUPIED;
    uint8_t *slot_ptr = map->payload + ((size_t)idx * map->elem_size);
    if (elem_data != nullptr) {
        memcpy(slot_ptr, elem_data, map->elem_size);
    } else {
        memset(slot_ptr, 0, map->elem_size);
    }
    map->live_count += 1U;
    *out_handle = gpui_handle_pack(idx, map->generations[idx], map->tag);
    return GPUI_OK;
}

gpui_status_t gpui_slot_map_alloc_slot(
    gpui_slot_map_t *map,
    void **out_slot_ptr,
    gpui_handle_t *out_handle) {
    if (map == nullptr || out_slot_ptr == nullptr || out_handle == nullptr) {
        return GPUI_ERR_INVALID_ARG;
    }
    *out_slot_ptr = nullptr;
    *out_handle = GPUI_HANDLE_INVALID;
    if (map->free_top == 0U) {
        return GPUI_ERR_CAPACITY_EXCEEDED;
    }
    uint32_t idx = map->free_stack[--map->free_top];
    map->states[idx] = SLOT_OCCUPIED;
    map->live_count += 1U;
    *out_slot_ptr = map->payload + ((size_t)idx * map->elem_size);
    *out_handle = gpui_handle_pack(idx, map->generations[idx], map->tag);
    return GPUI_OK;
}

bool gpui_slot_map_is_valid(const gpui_slot_map_t *map, gpui_handle_t handle) {
    if (map == nullptr || gpui_handle_is_null(handle)) {
        return false;
    }
    if (gpui_handle_tag(handle) != map->tag) {
        return false;
    }
    uint32_t idx = gpui_handle_index(handle);
    if (idx >= map->capacity) {
        return false;
    }
    return map->states[idx] == SLOT_OCCUPIED && map->generations[idx] == gpui_handle_gen(handle);
}

void *gpui_slot_map_get_mut(gpui_slot_map_t *map, gpui_handle_t handle) {
    if (!gpui_slot_map_is_valid(map, handle)) {
        return nullptr;
    }
    uint32_t idx = gpui_handle_index(handle);
    return map->payload + ((size_t)idx * map->elem_size);
}

const void *gpui_slot_map_get(const gpui_slot_map_t *map, gpui_handle_t handle) {
    if (!gpui_slot_map_is_valid(map, handle)) {
        return nullptr;
    }
    uint32_t idx = gpui_handle_index(handle);
    return map->payload + ((size_t)idx * map->elem_size);
}

gpui_status_t gpui_slot_map_remove(gpui_slot_map_t *map, gpui_handle_t handle) {
    if (map == nullptr) {
        return GPUI_ERR_INVALID_ARG;
    }
    if (!gpui_slot_map_is_valid(map, handle)) {
        return GPUI_ERR_INVALID_HANDLE;
    }
    uint32_t idx = gpui_handle_index(handle);
    map->live_count -= 1U;
    if (map->generations[idx] < map->max_gen) {
        map->generations[idx] += 1U;
        map->states[idx] = SLOT_FREE;
        map->free_stack[map->free_top++] = idx;
    } else {
        /* Saturating generation retires slot permanently (prevents ABA; verified in GenerationalHandle.tla) */
        map->states[idx] = SLOT_RETIRED;
        map->retired_count += 1U;
    }
    return GPUI_OK;
}

uint32_t gpui_slot_map_live_count(const gpui_slot_map_t *map) {
    return map != nullptr ? map->live_count : 0U;
}

uint32_t gpui_slot_map_retired_count(const gpui_slot_map_t *map) {
    return map != nullptr ? map->retired_count : 0U;
}

uint32_t gpui_slot_map_capacity(const gpui_slot_map_t *map) {
    return map != nullptr ? map->capacity : 0U;
}

void gpui_slot_map_set_max_gen_for_test(gpui_slot_map_t *map, uint32_t max_gen) {
    if (map != nullptr && max_gen >= 1U && max_gen <= GPUI_HANDLE_MAX_GEN) {
        map->max_gen = max_gen;
    }
}
