#include "gpui/reactive.h"

#include <string.h>

typedef struct entity_record {
    void *data;
    size_t data_size;
    uint32_t type_id;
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
    s->live_cap = max_entities; /* Assigned BEFORE alloc so OOM unwind frees exact size */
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
    if (store == nullptr || out_entity == nullptr || data_size == 0U) {
        return GPUI_ERR_INVALID_ARG;
    }
    if (store->destroying) {
        return GPUI_ERR_INVALID_STATE;
    }
    *out_entity = GPUI_HANDLE_INVALID;
    void *payload = store->backing.alloc(store->backing.ctx, data_size, alignof(max_align_t));
    if (payload == nullptr) {
        return GPUI_ERR_OUT_OF_MEMORY;
    }
    if (initial_data != nullptr) {
        memcpy(payload, initial_data, data_size);
    } else {
        memset(payload, 0, data_size);
    }

    entity_record_t rec = {
        .data = payload,
        .data_size = data_size,
        .type_id = type_id,
        .dtor = dtor,
        .dtor_ctx = dtor_ctx,
    };
    gpui_handle_t h = GPUI_HANDLE_INVALID;
    gpui_status_t st = gpui_slot_map_insert(store->slots, &rec, &h);
    if (st != GPUI_OK) {
        store->backing.free(store->backing.ctx, payload, data_size);
        return st;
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
    return rec->data;
}

const void *gpui_entity_get(const gpui_entity_store_t *store, gpui_handle_t entity, uint32_t expected_type_id) {
    if (store == nullptr) {
        return nullptr;
    }
    const entity_record_t *rec = (const entity_record_t *)gpui_slot_map_get(store->slots, entity);
    if (rec == nullptr || (expected_type_id != 0U && rec->type_id != expected_type_id)) {
        return nullptr;
    }
    return rec->data;
}

bool gpui_entity_is_alive(const gpui_entity_store_t *store, gpui_handle_t entity) {
    return store != nullptr && gpui_slot_map_is_valid(store->slots, entity);
}

gpui_status_t gpui_entity_destroy(gpui_entity_store_t *store, gpui_handle_t entity) {
    if (store == nullptr) {
        return GPUI_ERR_INVALID_ARG;
    }
    entity_record_t *rec = (entity_record_t *)gpui_slot_map_get_mut(store->slots, entity);
    if (rec == nullptr) {
        return GPUI_ERR_INVALID_HANDLE;
    }
    entity_record_t copy = *rec;
    uint32_t idx = gpui_handle_index(entity);
    store->live_handles[idx] = GPUI_HANDLE_INVALID;
    gpui_status_t st = gpui_slot_map_remove(store->slots, entity);
    if (copy.dtor != nullptr) {
        copy.dtor(copy.data, copy.dtor_ctx);
    }
    store->backing.free(store->backing.ctx, copy.data, copy.data_size);
    return st;
}

uint32_t gpui_entity_live_count(const gpui_entity_store_t *store) {
    return store != nullptr ? gpui_slot_map_live_count(store->slots) : 0U;
}
