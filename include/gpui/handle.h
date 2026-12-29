#ifndef GPUI_HANDLE_H
#define GPUI_HANDLE_H

#include "gpui/config.h"
#include "gpui/error.h"
#include "gpui/memory.h"

GPUI_EXTERN_C_BEGIN

/*
 * 64-bit Generational Handle Layout (matches specs/tla/GenerationalHandle.tla):
 *   Bits  0..31 : 32-bit slot index
 *   Bits 32..55 : 24-bit generation counter (1..0xFFFFFF; 0 reserved for invalid)
 *   Bits 56..63 :  8-bit resource type tag
 *
 * When a slot's generation reaches GPUI_HANDLE_MAX_GEN (0xFFFFFF), the slot is
 * permanently retired to eliminate ABA aliasing.
 */
typedef uint64_t gpui_handle_t;

#define GPUI_HANDLE_INVALID   ((gpui_handle_t)0ULL)
#define GPUI_HANDLE_MAX_GEN   ((uint32_t)0x00FFFFFFU)

typedef enum gpui_handle_tag : uint8_t {
    GPUI_TAG_NONE     = 0U,
    GPUI_TAG_ENTITY   = 1U,
    GPUI_TAG_LAYOUT   = 2U,
    GPUI_TAG_TEXTURE  = 3U,
    GPUI_TAG_FONT     = 4U,
    GPUI_TAG_WINDOW   = 5U,
    GPUI_TAG_TIMER    = 6U,
    GPUI_TAG_WIDGET   = 7U,
    GPUI_TAG_GENERIC  = 8U
} gpui_handle_tag_t;

GPUI_INLINE gpui_handle_t gpui_handle_pack(uint32_t index, uint32_t gen, uint8_t tag) {
    return ((uint64_t)tag << 56U) | (((uint64_t)(gen & GPUI_HANDLE_MAX_GEN)) << 32U) | (uint64_t)index;
}

GPUI_INLINE uint32_t gpui_handle_index(gpui_handle_t h) {
    return (uint32_t)(h & 0xFFFFFFFFULL);
}

GPUI_INLINE uint32_t gpui_handle_gen(gpui_handle_t h) {
    return (uint32_t)((h >> 32U) & 0x00FFFFFFULL);
}

GPUI_INLINE uint8_t gpui_handle_tag(gpui_handle_t h) {
    return (uint8_t)(h >> 56U);
}

GPUI_INLINE bool gpui_handle_is_null(gpui_handle_t h) {
    return h == GPUI_HANDLE_INVALID || gpui_handle_gen(h) == 0U;
}

/* Generational SlotMap with dense-storage payload support */
typedef struct gpui_slot_map gpui_slot_map_t;

GPUI_API gpui_slot_map_t *gpui_slot_map_create(
    uint32_t max_slots,
    size_t elem_size,
    uint8_t tag,
    gpui_allocator_t backing);
GPUI_API void gpui_slot_map_destroy(gpui_slot_map_t *map);

GPUI_API gpui_status_t gpui_slot_map_insert(
    gpui_slot_map_t *map,
    const void *elem_data,
    gpui_handle_t *out_handle);
GPUI_API gpui_status_t gpui_slot_map_alloc_slot(
    gpui_slot_map_t *map,
    void **out_slot_ptr,
    gpui_handle_t *out_handle);
GPUI_API void *gpui_slot_map_get_mut(gpui_slot_map_t *map, gpui_handle_t handle);
GPUI_API const void *gpui_slot_map_get(const gpui_slot_map_t *map, gpui_handle_t handle);
GPUI_API bool gpui_slot_map_is_valid(const gpui_slot_map_t *map, gpui_handle_t handle);
GPUI_API gpui_status_t gpui_slot_map_remove(gpui_slot_map_t *map, gpui_handle_t handle);

GPUI_API uint32_t gpui_slot_map_live_count(const gpui_slot_map_t *map);
GPUI_API uint32_t gpui_slot_map_retired_count(const gpui_slot_map_t *map);
GPUI_API uint32_t gpui_slot_map_capacity(const gpui_slot_map_t *map);

/* For TLA+ conformance testing: allow configuring a bounded max generation */
GPUI_API void gpui_slot_map_set_max_gen_for_test(gpui_slot_map_t *map, uint32_t max_gen);

GPUI_EXTERN_C_END

#endif /* GPUI_HANDLE_H */
