#include "gpui/reactive.h"

#include <string.h>

/* Zero-copy Small-Buffer Optimization (SBO): entities <= 64 bytes live inline
 * directly inside the dense generational slot_map with ZERO heap allocations
 * and ZERO intermediate copies. Larger entities spill transparently to backing.
 * Destroyed payloads are securely wiped with 64-bit gpui_secure_zero(). */
#define GPUI_ENTITY_INLINE_CAP 64U

typedef struct entity_record {
    alignas(max_align_t) uint8_t inline_buf[GPUI_ENTITY_INLINE_CAP];
    void *heap_data;
    size_t data_size;
    uint32_t type_id;
    bool is_inline;
    gpui_entity_dtor_fn dtor;
    void *dtor_ctx;
} entity_record_t;

struct gpui_entity_store {
    gpui_slot_map_t *slots;
    gpui_handle_t *live_handles; /* Tracked for deterministic cleanup on store destroy */
    uint32_t live_cap;
    bool destroying;
    gpui_allocator_t backing;
};

gpui_entity_store_t *gpui_entity_store_create(uint32_t max_entities, gpui_allocator_t backing) {
    if (max_entities == 0U || backing.alloc == nullptr || backing.free == nullptr) {
        return nullptr;
    }
    size_t lh_bytes = 0U;
    if (gpui_ckd_mul_size(&lh_bytes, (size_t)max_entities, sizeof(gpui_handle_t))) {
        return nullptr;
    }
    gpui_entity_store_t *s = (gpui_entity_store_t *)backing.alloc(
        backing.ctx, sizeof(gpui_entity_store_t), alignof(gpui_entity_store_t));
    if (s == nullptr) {
        return nullptr;
    }
    memset(s, 0, sizeof(*s));
    s->backing = backing;
    s->live_cap = max_entities;
    s->slots = gpui_slot_map_create(max_entities, sizeof(entity_record_t), GPUI_TAG_ENTITY, backing);
    s->live_handles = (gpui_handle_t *)backing.alloc(backing.ctx, lh_bytes, alignof(gpui_handle_t));
    if (s->slots == nullptr || s->live_handles == nullptr) {
        gpui_entity_store_destroy(s);
        return nullptr;
    }
    memset(s->live_handles, 0, lh_bytes);
    return s;
}

void gpui_entity_store_destroy(gpui_entity_store_t *store) {
    if (store == nullptr) {
        return;
    }
    store->destroying = true;
    if (store->slots != nullptr && store->live_handles != nullptr) {
        for (uint32_t i = 0U; i < store->live_cap; ++i) {
            gpui_handle_t h = store->live_handles[i];
            if (h != GPUI_HANDLE_INVALID && gpui_slot_map_is_valid(store->slots, h)) {
                (void)gpui_entity_destroy(store, h);
            }
        }
    }
    gpui_allocator_t b = store->backing;
    if (store->slots != nullptr) {
        gpui_slot_map_destroy(store->slots);
    }
    if (store->live_handles != nullptr) {
        b.free(b.ctx, store->live_handles, (size_t)store->live_cap * sizeof(gpui_handle_t));
    }
    b.free(b.ctx, store, sizeof(gpui_entity_store_t));
}

gpui_status_t gpui_entity_create(
    gpui_entity_store_t *store,
    uint32_t type_id,
    size_t data_size,
    const void *initial_data,
    gpui_entity_dtor_fn dtor,
    void *dtor_ctx,
    gpui_handle_t *out_entity) {
    if (GPUI_UNLIKELY(store == nullptr || out_entity == nullptr || data_size == 0U)) {
        return GPUI_ERR_INVALID_ARG;
    }
    if (GPUI_UNLIKELY(store->destroying)) {
        return GPUI_ERR_INVALID_STATE;
    }
    *out_entity = GPUI_HANDLE_INVALID;

    void *slot_mem = nullptr;
    gpui_handle_t h = GPUI_HANDLE_INVALID;
    gpui_status_t st = gpui_slot_map_alloc_slot(store->slots, &slot_mem, &h);
    if (GPUI_UNLIKELY(st != GPUI_OK)) {
        return st;
    }

    entity_record_t *rec = (entity_record_t *)slot_mem;
    rec->data_size = data_size;
    rec->type_id = type_id;
    rec->dtor = dtor;
    rec->dtor_ctx = dtor_ctx;

    if (GPUI_LIKELY(data_size <= GPUI_ENTITY_INLINE_CAP)) {
        rec->is_inline = true;
        rec->heap_data = nullptr;
        if (initial_data != nullptr) {
            memcpy(rec->inline_buf, initial_data, data_size);
        } else {
            memset(rec->inline_buf, 0, data_size);
        }
    } else {
        void *payload = store->backing.alloc(store->backing.ctx, data_size, alignof(max_align_t));
        if (payload == nullptr) {
            (void)gpui_slot_map_remove(store->slots, h);
            return GPUI_ERR_OUT_OF_MEMORY;
        }
        if (initial_data != nullptr) {
            memcpy(payload, initial_data, data_size);
        } else {
            memset(payload, 0, data_size);
        }
        rec->is_inline = false;
        rec->heap_data = payload;
    }

    store->live_handles[gpui_handle_index(h)] = h;
    *out_entity = h;
    return GPUI_OK;
}

void *gpui_entity_get_mut(gpui_entity_store_t *store, gpui_handle_t entity, uint32_t expected_type_id) {
    if (store == nullptr) {
        return nullptr;
    }
    entity_record_t *rec = (entity_record_t *)gpui_slot_map_get_mut(store->slots, entity);
    if (rec == nullptr || (expected_type_id != 0U && rec->type_id != expected_type_id)) {
        return nullptr;
    }
    return rec->is_inline ? (void *)rec->inline_buf : rec->heap_data;
}

const void *gpui_entity_get(const gpui_entity_store_t *store, gpui_handle_t entity, uint32_t expected_type_id) {
    if (store == nullptr) {
        return nullptr;
    }
    const entity_record_t *rec = (const entity_record_t *)gpui_slot_map_get(store->slots, entity);
    if (rec == nullptr || (expected_type_id != 0U && rec->type_id != expected_type_id)) {
        return nullptr;
    }
    return rec->is_inline ? (const void *)rec->inline_buf : rec->heap_data;
}

bool gpui_entity_is_alive(const gpui_entity_store_t *store, gpui_handle_t entity) {
    return store != nullptr && gpui_slot_map_is_valid(store->slots, entity);
}

gpui_status_t gpui_entity_destroy(gpui_entity_store_t *store, gpui_handle_t entity) {
    if (GPUI_UNLIKELY(store == nullptr)) {
        return GPUI_ERR_INVALID_ARG;
    }
    entity_record_t *rec = (entity_record_t *)gpui_slot_map_get_mut(store->slots, entity);
    if (GPUI_UNLIKELY(rec == nullptr)) {
        return GPUI_ERR_INVALID_HANDLE;
    }

    bool is_inline = rec->is_inline;
    size_t sz = rec->data_size;
    gpui_entity_dtor_fn dtor = rec->dtor;
    void *dtor_ctx = rec->dtor_ctx;
    void *heap_data = rec->heap_data;
    uint32_t idx = gpui_handle_index(entity);

    if (GPUI_LIKELY(is_inline)) {
        if (GPUI_UNLIKELY(dtor != nullptr)) {
            dtor(rec->inline_buf, dtor_ctx);
        }
        gpui_secure_zero(rec->inline_buf, sz);
        store->live_handles[idx] = GPUI_HANDLE_INVALID;
        return gpui_slot_map_remove(store->slots, entity);
    }

    store->live_handles[idx] = GPUI_HANDLE_INVALID;
    gpui_status_t st = gpui_slot_map_remove(store->slots, entity);
    if (dtor != nullptr) {
        dtor(heap_data, dtor_ctx);
    }
    if (heap_data != nullptr) {
        gpui_secure_zero(heap_data, sz);
        store->backing.free(store->backing.ctx, heap_data, sz);
    }
    return st;
}

uint32_t gpui_entity_live_count(const gpui_entity_store_t *store) {
    return store != nullptr ? gpui_slot_map_live_count(store->slots) : 0U;
}
