/* SPDX-License-Identifier: Apache-2.0
 * Zero-initialize before use. Single owner, single thread.
 * Set both optional allocator callbacks before reserve and keep them stable.
 * Positions survive growth and expire at reset or destroy. */
#ifndef GPUI_ID_MAP_H
#define GPUI_ID_MAP_H
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

enum { GPUI_MAP_MISSING = -1, GPUI_MAP_DUPLICATE = -2, GPUI_MAP_ERROR = -3,
       GPUI_MAP_MAX = 1073741824 };

typedef struct gpui_id_map {
    uint64_t *ids;
    uint32_t *slots;
    uint32_t count, capacity, mask, shift;
    void *ctx;
    void *(*alloc)(void *, size_t, size_t);
    void (*release)(void *, void *, size_t);
} gpui_id_map_t;

static inline uint64_t gpui_map_key(uint32_t scope, uint32_t local) {
    return ((uint64_t)scope << 32) | local;
}

static inline size_t gpui_id_map_bytes(const gpui_id_map_t *m) {
    return m->ids ? (size_t)m->capacity * 8 + (size_t)(m->mask + 1U) * 4 : 0;
}

static inline void gpui_id_map_destroy(gpui_id_map_t *m) {
    if (m->ids) {
        if (m->release) m->release(m->ctx, m->ids, gpui_id_map_bytes(m));
        else free(m->ids);
    }
    m->ids = NULL;
    m->slots = NULL;
    m->count = m->capacity = m->mask = m->shift = 0;
}

static inline void gpui_id_map_reset(gpui_id_map_t *m) {
    if (m->count) memset(m->slots, 0, (size_t)(m->mask + 1U) * 4);
    m->count = 0;
}

/* Entries are stored one-based so that every uint64_t is a valid key.
 * At least one slot stays empty. Suitable for application-assigned IDs. */
static inline uint32_t gpui_map_probe(const gpui_id_map_t *m, uint64_t id) {
    uint32_t p = (uint32_t)((id * UINT64_C(11400714819323198485)) >> m->shift);
    while (m->slots[p] && m->ids[m->slots[p] - 1U] != id)
        p = (p + 1U) & m->mask;
    return p;
}

static inline int gpui_id_map_find(const gpui_id_map_t *m, uint64_t id) {
    if (!m->count) return GPUI_MAP_MISSING;
    return (int)m->slots[gpui_map_probe(m, id)] - 1;
}

static inline int gpui_id_map_reserve(gpui_id_map_t *m, uint32_t n) {
    if (n <= m->capacity) return 0;
    if (n > GPUI_MAP_MAX || (!!m->alloc != !!m->release)) return GPUI_MAP_ERROR;
    uint32_t slots = 2, shift = 63;
    while (slots < n + (n + 1U) / 2U) { slots *= 2U; --shift; }
    uint64_t bytes = (uint64_t)n * 8 + (uint64_t)slots * 4;
    if (bytes > SIZE_MAX) return GPUI_MAP_ERROR;
    gpui_id_map_t next = *m;
    next.ids = (uint64_t *)(m->alloc ? m->alloc(m->ctx, (size_t)bytes, 8) : malloc((size_t)bytes));
    if (!next.ids) return GPUI_MAP_ERROR;
    next.slots = (uint32_t *)(next.ids + n);
    next.capacity = n;
    next.mask = slots - 1U;
    next.shift = shift;
    memset(next.slots, 0, (size_t)slots * 4);
    for (uint32_t i = 0; i < m->count; ++i) {
        next.ids[i] = m->ids[i];
        next.slots[gpui_map_probe(&next, next.ids[i])] = i + 1U;
    }
    gpui_id_map_destroy(m);
    *m = next;
    return 0;
}

static inline int gpui_id_map_insert(gpui_id_map_t *m, uint64_t id) {
    if (m->count == m->capacity) {
        if (gpui_id_map_find(m, id) >= 0) return GPUI_MAP_DUPLICATE;
        uint32_t n = m->count ? m->count * 2U : 16U;
        if (n > GPUI_MAP_MAX) n = GPUI_MAP_MAX;
        if (m->count == n || gpui_id_map_reserve(m, n)) return GPUI_MAP_ERROR;
    }
    uint32_t p = gpui_map_probe(m, id);
    if (m->slots[p]) return GPUI_MAP_DUPLICATE;
    m->ids[m->count] = id;
    m->slots[p] = m->count + 1U;
    return (int)m->count++;
}
#endif
