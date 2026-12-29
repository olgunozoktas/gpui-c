#ifndef GPUI_COLLECTIONS_H
#define GPUI_COLLECTIONS_H

#include "gpui/config.h"
#include "gpui/error.h"
#include "gpui/memory.h"

GPUI_EXTERN_C_BEGIN

/* =========================================================================
 * 1. Swiss-Table Inspired Open-Addressing Flat Hash Map (uint64_t -> uint64_t)
 *    Control byte array (1 byte/slot: 0x80 empty, 0xFE deleted, 0x00..0x7F H2 tag)
 *    eliminates pointer chasing and achieves ~87.5% max load factor.
 * ========================================================================= */
typedef struct gpui_hashmap gpui_hashmap_t;

GPUI_API gpui_hashmap_t *gpui_hashmap_create(size_t initial_capacity, gpui_allocator_t backing);
GPUI_API void gpui_hashmap_destroy(gpui_hashmap_t *map);
GPUI_API gpui_status_t gpui_hashmap_put(gpui_hashmap_t *map, uint64_t key, uint64_t value);
GPUI_API bool gpui_hashmap_get(const gpui_hashmap_t *map, uint64_t key, uint64_t *out_value);
GPUI_API bool gpui_hashmap_remove(gpui_hashmap_t *map, uint64_t key, uint64_t *out_old_value);
GPUI_API void gpui_hashmap_clear(gpui_hashmap_t *map);
GPUI_API size_t gpui_hashmap_len(const gpui_hashmap_t *map);
GPUI_API size_t gpui_hashmap_capacity(const gpui_hashmap_t *map);

/* Fast 64-bit FNV/Wyhash-style mixer */
GPUI_INLINE uint64_t gpui_hash_u64(uint64_t x) {
    x ^= x >> 30U;
    x *= 0xbf58476d1ce4e5b9ULL;
    x ^= x >> 27U;
    x *= 0x94d049bb133111ebULL;
    x ^= x >> 31U;
    return x;
}

GPUI_API uint64_t gpui_hash_bytes(const void *data, size_t len);

/* =========================================================================
 * 2. Sparse Set (O(1) insert/remove/lookup + O(N) cache-linear dense iteration)
 * ========================================================================= */
typedef struct gpui_sparse_set {
    uint32_t *sparse;
    uint32_t *dense;
    uint32_t count;
    uint32_t capacity;
    gpui_allocator_t backing;
} gpui_sparse_set_t;

GPUI_API gpui_status_t gpui_sparse_set_init(gpui_sparse_set_t *s, uint32_t max_id, gpui_allocator_t backing);
GPUI_API void gpui_sparse_set_destroy(gpui_sparse_set_t *s);
GPUI_API bool gpui_sparse_set_contains(const gpui_sparse_set_t *s, uint32_t id);
GPUI_API gpui_status_t gpui_sparse_set_insert(gpui_sparse_set_t *s, uint32_t id);
GPUI_API bool gpui_sparse_set_remove(gpui_sparse_set_t *s, uint32_t id);
GPUI_API void gpui_sparse_set_clear(gpui_sparse_set_t *s);

/* =========================================================================
 * 3. Fenwick Tree (Binary Indexed Tree) for O(log N) Variable-Height Virtualization
 *    Supports 1,000,000+ variable-height rows with O(log N) height updates,
 *    O(log N) prefix-sum offset queries, and O(log N) binary-lifting scroll lookup.
 * ========================================================================= */
/* Use accessors for a list initialized by gpui_vlist_init_uniform.
 * Its nonempty implicit representation has no arrays until a differing set. */
typedef struct gpui_fenwick {
    double *tree;
    double *values;
    size_t count;
    double total_sum;
    gpui_allocator_t backing;
} gpui_fenwick_t;

GPUI_API gpui_status_t gpui_fenwick_init(gpui_fenwick_t *ft, size_t count, double default_val, gpui_allocator_t backing);
GPUI_API void gpui_fenwick_destroy(gpui_fenwick_t *ft);
GPUI_API gpui_status_t gpui_fenwick_set(gpui_fenwick_t *ft, size_t index, double new_val);
GPUI_API double gpui_fenwick_get(const gpui_fenwick_t *ft, size_t index);
GPUI_API double gpui_fenwick_prefix_sum(const gpui_fenwick_t *ft, size_t count_before);
GPUI_API double gpui_fenwick_total(const gpui_fenwick_t *ft);
/* Returns first item index whose cumulative bottom > target_offset (binary lifting, O(log N)) */
GPUI_API size_t gpui_fenwick_find_offset(const gpui_fenwick_t *ft, double target_offset);

/* =========================================================================
 * 4. Lock-Free Bounded SPSC Ring Buffer (matches specs/tla/SpscMpscQueue.tla)
 *    Cache-line padded head & tail to prevent false sharing across CPU cores.
 * ========================================================================= */
typedef struct gpui_spsc_queue gpui_spsc_queue_t;

GPUI_API gpui_spsc_queue_t *gpui_spsc_create(size_t capacity_pow2, gpui_allocator_t backing);
GPUI_API void gpui_spsc_destroy(gpui_spsc_queue_t *q);
GPUI_API bool gpui_spsc_push(gpui_spsc_queue_t *q, uintptr_t item);
GPUI_API bool gpui_spsc_pop(gpui_spsc_queue_t *q, uintptr_t *out_item);
GPUI_API size_t gpui_spsc_approx_len(const gpui_spsc_queue_t *q);
GPUI_API size_t gpui_spsc_capacity(const gpui_spsc_queue_t *q);

/* =========================================================================
 * 5. Lock-Free Bounded MPSC Queue (Vyukov sequence-numbered ring buffer)
 * ========================================================================= */
typedef struct gpui_mpsc_queue gpui_mpsc_queue_t;

GPUI_API gpui_mpsc_queue_t *gpui_mpsc_create(size_t capacity_pow2, gpui_allocator_t backing);
GPUI_API void gpui_mpsc_destroy(gpui_mpsc_queue_t *q);
GPUI_API bool gpui_mpsc_push(gpui_mpsc_queue_t *q, uintptr_t item);
GPUI_API bool gpui_mpsc_pop(gpui_mpsc_queue_t *q, uintptr_t *out_item);

GPUI_EXTERN_C_END

#endif /* GPUI_COLLECTIONS_H */
