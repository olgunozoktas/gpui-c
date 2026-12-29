#ifndef GPUI_MEMORY_H
#define GPUI_MEMORY_H

#include "gpui/config.h"
#include "gpui/error.h"

GPUI_EXTERN_C_BEGIN

/* Allocator telemetry & debug tracking */
typedef struct gpui_alloc_stats {
    uint64_t total_allocs;
    uint64_t total_frees;
    uint64_t live_allocs;
    uint64_t live_bytes;
    uint64_t peak_bytes;
    uint64_t failed_allocs;
    uint64_t frame_allocs;
    uint64_t frame_bytes;
} gpui_alloc_stats_t;

/* Pluggable allocator interface (explicit ownership + fault injection support) */
typedef struct gpui_allocator gpui_allocator_t;

typedef void *(*gpui_alloc_fn)(void *ctx, size_t size, size_t align);
typedef void *(*gpui_realloc_fn)(void *ctx, void *ptr, size_t old_size, size_t new_size, size_t align);
typedef void (*gpui_free_fn)(void *ctx, void *ptr, size_t size);

struct gpui_allocator {
    gpui_alloc_fn alloc;
    gpui_realloc_fn realloc;
    gpui_free_fn free;
    void *ctx;
};

/* System & debug-tracking allocators */
GPUI_API gpui_allocator_t gpui_allocator_system(void);

typedef struct gpui_debug_allocator gpui_debug_allocator_t;
GPUI_API gpui_debug_allocator_t *gpui_debug_allocator_create(size_t memory_limit_bytes);
GPUI_API void gpui_debug_allocator_destroy(gpui_debug_allocator_t *dbg);
GPUI_API gpui_allocator_t gpui_debug_allocator_as_base(gpui_debug_allocator_t *dbg);
GPUI_API gpui_alloc_stats_t gpui_debug_allocator_stats(const gpui_debug_allocator_t *dbg);
GPUI_API void gpui_debug_allocator_reset_frame_counters(gpui_debug_allocator_t *dbg);
GPUI_API void gpui_debug_allocator_set_fail_after(gpui_debug_allocator_t *dbg, uint64_t countdown);
GPUI_API void gpui_debug_allocator_clear_fail(gpui_debug_allocator_t *dbg);

/* Virtual memory reservation with lazy commitment (OS pages) */
GPUI_API void *gpui_vmem_reserve(size_t bytes);
GPUI_API bool gpui_vmem_commit(void *ptr, size_t bytes);
GPUI_API void gpui_vmem_release(void *ptr, size_t bytes);
GPUI_API size_t gpui_vmem_page_size(void);

/* Bump / Region Arena (virtual-memory-backed or allocator-backed, O(1) reset) */
typedef struct gpui_arena {
    uint8_t *base;
    size_t reserved;
    size_t committed;
    size_t offset;
    size_t peak_offset;
    bool uses_vmem;
    gpui_allocator_t backing;
} gpui_arena_t;

GPUI_API void gpui_secure_zero(void *ptr, size_t len);

GPUI_API gpui_status_t gpui_arena_init(gpui_arena_t *arena, size_t reserve_bytes, size_t initial_commit_bytes);
GPUI_API gpui_status_t gpui_arena_init_with_allocator(gpui_arena_t *arena, size_t capacity_bytes, gpui_allocator_t backing);
GPUI_API void gpui_arena_destroy(gpui_arena_t *arena);
GPUI_API void *gpui_arena_alloc(gpui_arena_t *arena, size_t size, size_t align);
GPUI_API void *gpui_arena_calloc(gpui_arena_t *arena, size_t count, size_t elem_size, size_t align);
GPUI_API char *gpui_arena_strdup(gpui_arena_t *arena, const char *str, size_t len);
GPUI_API void gpui_arena_reset(gpui_arena_t *arena);
GPUI_API size_t gpui_arena_mark(const gpui_arena_t *arena);
GPUI_API void gpui_arena_rewind(gpui_arena_t *arena, size_t mark);

/* Zero-call-overhead inline bump-pointer fast path with full checked-arithmetic
 * overflow protection and automatic slow-path fallback on page commit boundary. */
GPUI_INLINE void *gpui_arena_alloc_fast(gpui_arena_t *arena, size_t size, size_t align) {
    if (GPUI_UNLIKELY(arena == nullptr || arena->base == nullptr || align == 0U || !gpui_is_power_of_two(align))) {
        return gpui_arena_alloc(arena, size, align);
    }
    size_t req = (size == 0U) ? 1U : size;
    size_t aligned_off = arena->offset;
    size_t mask = align - 1U;
    uintptr_t cur = (uintptr_t)arena->base + aligned_off;
    /* Equal-size allocations often preserve alignment across the whole frame. */
    if (GPUI_UNLIKELY((cur & mask) != 0U)) {
        size_t pad = (size_t)((0U - cur) & mask);
        if (gpui_ckd_add_size(&aligned_off, aligned_off, pad)) {
            return nullptr;
        }
    }
    size_t next_off = 0U;
    if (GPUI_UNLIKELY(gpui_ckd_add_size(&next_off, aligned_off, req))) {
        return nullptr;
    }
    if (GPUI_UNLIKELY(next_off > arena->committed)) {
        return gpui_arena_alloc(arena, size, align);
    }
    arena->offset = next_off;
    if (next_off > arena->peak_offset) {
        arena->peak_offset = next_off;
    }
    return arena->base + aligned_off;
}

GPUI_INLINE void gpui_arena_reset_fast(gpui_arena_t *arena) {
    if (GPUI_LIKELY(arena != nullptr)) {
        arena->offset = 0U;
    }
}

/* Double-Buffered Frame Arena: zero heap allocations during steady-state render loop */
typedef struct gpui_frame_arena {
    gpui_arena_t buffers[2];
    uint32_t current_index;
    uint64_t frame_number;
} gpui_frame_arena_t;

GPUI_API gpui_status_t gpui_frame_arena_init(gpui_frame_arena_t *fa, size_t reserve_per_buffer, size_t initial_commit);
GPUI_API void gpui_frame_arena_destroy(gpui_frame_arena_t *fa);
GPUI_API gpui_arena_t *gpui_frame_arena_current(gpui_frame_arena_t *fa);
GPUI_API gpui_arena_t *gpui_frame_arena_previous(gpui_frame_arena_t *fa);
GPUI_API void gpui_frame_arena_flip(gpui_frame_arena_t *fa);

/* Fixed-Size Slab / Pool Allocator (O(1) alloc & free, zero external fragmentation) */
typedef struct gpui_slab gpui_slab_t;

GPUI_API gpui_slab_t *gpui_slab_create(size_t object_size, size_t object_align, size_t capacity, gpui_allocator_t backing);
GPUI_API void gpui_slab_destroy(gpui_slab_t *slab);
GPUI_API void *gpui_slab_alloc(gpui_slab_t *slab);
GPUI_API gpui_status_t gpui_slab_free(gpui_slab_t *slab, void *ptr);
GPUI_API size_t gpui_slab_live_count(const gpui_slab_t *slab);
GPUI_API size_t gpui_slab_capacity(const gpui_slab_t *slab);

/* String Interning Pool (O(1) pointer/ID equality, UTF-8 immutable slices) */
typedef uint32_t gpui_symbol_t;
#define GPUI_SYMBOL_INVALID 0U

typedef struct gpui_interner gpui_interner_t;

GPUI_API gpui_interner_t *gpui_interner_create(size_t initial_buckets, gpui_allocator_t backing);
GPUI_API void gpui_interner_destroy(gpui_interner_t *interner);
/* Copies len bytes plus a terminator into a 64 MiB logical pool. Resolved
 * pointers live until destroy. Existing symbols need no allocation. WASM
 * obtains stable payload blocks from backing on demand. */
GPUI_API gpui_symbol_t gpui_intern(gpui_interner_t *interner, const char *str, size_t len);
GPUI_API const char *gpui_intern_resolve(const gpui_interner_t *interner, gpui_symbol_t sym, size_t *out_len);
GPUI_API size_t gpui_interner_count(const gpui_interner_t *interner);

GPUI_EXTERN_C_END

#endif /* GPUI_MEMORY_H */
