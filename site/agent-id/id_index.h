/* SPDX-License-Identifier: Apache-2.0
 * Standalone C99 / C++11 numeric ID index. No GPUI runtime required.
 * Zero-initialize before use or call gpui_id_index_reset(). One writer.
 * Values are zero-based insertion positions, valid until the next reset.
 * Designed for small UI snapshots with application-assigned IDs. */
#ifndef GPUI_ID_INDEX_H
#define GPUI_ID_INDEX_H
#include <stdint.h>
#include <string.h>

enum { GPUI_ID_LIMIT = 512, GPUI_ID_SLOTS = 1024, GPUI_ID_MISSING = -1,
       GPUI_ID_DUPLICATE = -2, GPUI_ID_FULL = -3 };
typedef struct gpui_id_index {
    uint64_t ids[GPUI_ID_LIMIT];
    uint16_t slots[GPUI_ID_SLOTS];
    uint16_t count;
} gpui_id_index_t;

static inline uint64_t gpui_id_make(uint32_t domain, uint32_t local) {
    return ((uint64_t)domain << 32U) | local;
}

static inline void gpui_id_index_reset(gpui_id_index_t *index) {
    memset(index->slots, 0, sizeof(index->slots));
    index->count = 0;
}

/* At most half full. Empty uses slot zero, never a reserved ID. */
static inline uint32_t gpui_id_index_slot(const gpui_id_index_t *index, uint64_t id) {
    uint32_t slot = (uint32_t)((id * UINT64_C(11400714819323198485)) >> 54U);
    while (index->slots[slot] && index->ids[index->slots[slot] - 1U] != id) {
        slot = (slot + 1U) & (GPUI_ID_SLOTS - 1U);
    }
    return slot;
}

static inline int gpui_id_index_find(const gpui_id_index_t *index, uint64_t id) {
    return (int)index->slots[gpui_id_index_slot(index, id)] - 1;
}

static inline int gpui_id_index_insert(gpui_id_index_t *index, uint64_t id) {
    const uint32_t slot = gpui_id_index_slot(index, id);
    if (index->slots[slot]) return GPUI_ID_DUPLICATE;
    if (index->count >= GPUI_ID_LIMIT) return GPUI_ID_FULL;
    const int pos = index->count;
    index->ids[pos] = id;
    index->slots[slot] = ++index->count;
    return pos;
}
#endif
