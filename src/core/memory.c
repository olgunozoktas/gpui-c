#define _POSIX_C_SOURCE 200809L
#define _DEFAULT_SOURCE

#include "gpui/memory.h"

#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>

#if defined(_WIN32)
#  ifndef WIN32_LEAN_AND_MEAN
#    define WIN32_LEAN_AND_MEAN
#  endif
#  include <malloc.h>
#  include <windows.h>
#  define GPUI_PLATFORM_POSIX 0
#  define GPUI_PLATFORM_WIN32 1
#elif defined(__unix__) || defined(__APPLE__)
#  include <sys/mman.h>
#  include <unistd.h>
#  define GPUI_PLATFORM_POSIX 1
#  define GPUI_PLATFORM_WIN32 0
#else
#  define GPUI_PLATFORM_POSIX 0
#  define GPUI_PLATFORM_WIN32 0
#endif

/* =========================================================================
 * System Allocator (aligned_alloc / posix_memalign / _aligned_malloc wrapper)
 * ========================================================================= */
static void *sys_alloc(void *ctx, size_t size, size_t align) {
    (void)ctx;
    if (size == 0U) {
        size = 1U;
    }
    if (align < sizeof(void *)) {
        align = sizeof(void *);
    }
    if (!gpui_is_power_of_two(align)) {
        return nullptr;
    }
    size_t rounded = 0U;
    if (gpui_align_up_checked(&rounded, size, align)) {
        return nullptr;
    }
#if GPUI_PLATFORM_WIN32
    return _aligned_malloc(rounded, align);
#elif GPUI_PLATFORM_POSIX
    void *ptr = nullptr;
    if (posix_memalign(&ptr, align, rounded) != 0) {
        return nullptr;
    }
    return ptr;
#else
    return aligned_alloc(align, rounded);
#endif
}

static void *sys_realloc(void *ctx, void *ptr, size_t old_size, size_t new_size, size_t align) {
    if (ptr == nullptr) {
        return sys_alloc(ctx, new_size, align);
    }
    if (new_size == 0U) {
#if GPUI_PLATFORM_WIN32
        _aligned_free(ptr);
#else
        free(ptr);
#endif
        return nullptr;
    }
#if GPUI_PLATFORM_WIN32
    (void)old_size;
    size_t eff_align = align < sizeof(void *) ? sizeof(void *) : align;
    if (!gpui_is_power_of_two(eff_align)) {
        return nullptr;
    }
    return _aligned_realloc(ptr, new_size, eff_align);
#else
    if (align <= alignof(max_align_t)) {
        return realloc(ptr, new_size);
    }
    void *fresh = sys_alloc(ctx, new_size, align);
    if (fresh == nullptr) {
        return nullptr;
    }
    size_t copy_bytes = old_size < new_size ? old_size : new_size;
    if (copy_bytes > 0U) {
        memcpy(fresh, ptr, copy_bytes);
    }
    free(ptr);
    return fresh;
#endif
}

static void sys_free(void *ctx, void *ptr, size_t size) {
    (void)ctx;
    (void)size;
#if GPUI_PLATFORM_WIN32
    _aligned_free(ptr);
#else
    free(ptr);
#endif
}

gpui_allocator_t gpui_allocator_system(void) {
    gpui_allocator_t a = {
        .alloc = sys_alloc,
        .realloc = sys_realloc,
        .free = sys_free,
        .ctx = nullptr,
    };
    return a;
}

/* =========================================================================
 * Debug & Telemetry Allocator (leak detection, limit, fault injection)
 * ========================================================================= */
struct gpui_debug_allocator {
    size_t limit_bytes;
    _Atomic uint64_t total_allocs;
    _Atomic uint64_t total_frees;
    _Atomic uint64_t live_allocs;
    _Atomic uint64_t live_bytes;
    _Atomic uint64_t peak_bytes;
    _Atomic uint64_t failed_allocs;
    _Atomic uint64_t frame_allocs;
    _Atomic uint64_t frame_bytes;
    _Atomic bool fail_enabled;
    _Atomic uint64_t fail_countdown;
};

static bool dbg_should_fail(gpui_debug_allocator_t *dbg, size_t size) {
    if (atomic_load_explicit(&dbg->fail_enabled, memory_order_acquire)) {
        uint64_t cur = atomic_load_explicit(&dbg->fail_countdown, memory_order_relaxed);
        while (true) {
            if (cur == 0U) {
                atomic_fetch_add_explicit(&dbg->failed_allocs, 1U, memory_order_relaxed);
                return true;
            }
            if (atomic_compare_exchange_weak_explicit(
                    &dbg->fail_countdown, &cur, cur - 1U,
                    memory_order_acq_rel, memory_order_relaxed)) {
                break;
            }
        }
    }
    if (dbg->limit_bytes > 0U) {
        uint64_t live = atomic_load_explicit(&dbg->live_bytes, memory_order_relaxed);
        if (size > dbg->limit_bytes || live > dbg->limit_bytes - size) {
            atomic_fetch_add_explicit(&dbg->failed_allocs, 1U, memory_order_relaxed);
            return true;
        }
    }
    return false;
}

static void dbg_record_alloc(gpui_debug_allocator_t *dbg, size_t size) {
    atomic_fetch_add_explicit(&dbg->total_allocs, 1U, memory_order_relaxed);
    atomic_fetch_add_explicit(&dbg->live_allocs, 1U, memory_order_relaxed);
    atomic_fetch_add_explicit(&dbg->frame_allocs, 1U, memory_order_relaxed);
    atomic_fetch_add_explicit(&dbg->frame_bytes, (uint64_t)size, memory_order_relaxed);
    uint64_t now = atomic_fetch_add_explicit(&dbg->live_bytes, (uint64_t)size, memory_order_relaxed) + (uint64_t)size;
    uint64_t peak = atomic_load_explicit(&dbg->peak_bytes, memory_order_relaxed);
    while (now > peak && !atomic_compare_exchange_weak_explicit(
                             &dbg->peak_bytes, &peak, now,
                             memory_order_relaxed, memory_order_relaxed)) {
    }
}

static void *dbg_alloc_fn(void *ctx, size_t size, size_t align) {
    gpui_debug_allocator_t *dbg = (gpui_debug_allocator_t *)ctx;
    if (dbg == nullptr || dbg_should_fail(dbg, size)) {
        return nullptr;
    }
    void *ptr = sys_alloc(nullptr, size, align);
    if (ptr == nullptr) {
        atomic_fetch_add_explicit(&dbg->failed_allocs, 1U, memory_order_relaxed);
        return nullptr;
    }
    dbg_record_alloc(dbg, size);
    return ptr;
}

static void dbg_free_fn(void *ctx, void *ptr, size_t size) {
    if (ptr == nullptr) {
        return;
    }
    gpui_debug_allocator_t *dbg = (gpui_debug_allocator_t *)ctx;
    if (dbg != nullptr) {
        atomic_fetch_add_explicit(&dbg->total_frees, 1U, memory_order_relaxed);
        atomic_fetch_sub_explicit(&dbg->live_allocs, 1U, memory_order_relaxed);
        atomic_fetch_sub_explicit(&dbg->live_bytes, (uint64_t)size, memory_order_relaxed);
    }
    free(ptr);
}

static void *dbg_realloc_fn(void *ctx, void *ptr, size_t old_size, size_t new_size, size_t align) {
    if (ptr == nullptr) {
        return dbg_alloc_fn(ctx, new_size, align);
    }
    if (new_size == 0U) {
        dbg_free_fn(ctx, ptr, old_size);
        return nullptr;
    }
    void *fresh = dbg_alloc_fn(ctx, new_size, align);
    if (fresh == nullptr) {
        return nullptr;
    }
    size_t copy_bytes = old_size < new_size ? old_size : new_size;
    if (copy_bytes > 0U) {
        memcpy(fresh, ptr, copy_bytes);
    }
    dbg_free_fn(ctx, ptr, old_size);
    return fresh;
}

gpui_debug_allocator_t *gpui_debug_allocator_create(size_t memory_limit_bytes) {
    gpui_debug_allocator_t *dbg = (gpui_debug_allocator_t *)calloc(1U, sizeof(gpui_debug_allocator_t));
    if (dbg == nullptr) {
        return nullptr;
    }
    dbg->limit_bytes = memory_limit_bytes;
    return dbg;
}

void gpui_debug_allocator_destroy(gpui_debug_allocator_t *dbg) {
    free(dbg);
}

gpui_allocator_t gpui_debug_allocator_as_base(gpui_debug_allocator_t *dbg) {
    gpui_allocator_t a = {
        .alloc = dbg_alloc_fn,
        .realloc = dbg_realloc_fn,
        .free = dbg_free_fn,
        .ctx = dbg,
    };
    return a;
}

gpui_alloc_stats_t gpui_debug_allocator_stats(const gpui_debug_allocator_t *dbg) {
    gpui_alloc_stats_t s = {0};
    if (dbg == nullptr) {
        return s;
    }
    s.total_allocs = atomic_load_explicit(&dbg->total_allocs, memory_order_relaxed);
    s.total_frees = atomic_load_explicit(&dbg->total_frees, memory_order_relaxed);
    s.live_allocs = atomic_load_explicit(&dbg->live_allocs, memory_order_relaxed);
    s.live_bytes = atomic_load_explicit(&dbg->live_bytes, memory_order_relaxed);
    s.peak_bytes = atomic_load_explicit(&dbg->peak_bytes, memory_order_relaxed);
    s.failed_allocs = atomic_load_explicit(&dbg->failed_allocs, memory_order_relaxed);
    s.frame_allocs = atomic_load_explicit(&dbg->frame_allocs, memory_order_relaxed);
    s.frame_bytes = atomic_load_explicit(&dbg->frame_bytes, memory_order_relaxed);
    return s;
}

void gpui_debug_allocator_reset_frame_counters(gpui_debug_allocator_t *dbg) {
    if (dbg == nullptr) {
        return;
    }
    atomic_store_explicit(&dbg->frame_allocs, 0U, memory_order_relaxed);
    atomic_store_explicit(&dbg->frame_bytes, 0U, memory_order_relaxed);
}

void gpui_debug_allocator_set_fail_after(gpui_debug_allocator_t *dbg, uint64_t countdown) {
    if (dbg == nullptr) {
        return;
    }
    atomic_store_explicit(&dbg->fail_countdown, countdown, memory_order_relaxed);
    atomic_store_explicit(&dbg->fail_enabled, true, memory_order_release);
}

void gpui_debug_allocator_clear_fail(gpui_debug_allocator_t *dbg) {
    if (dbg == nullptr) {
        return;
    }
    atomic_store_explicit(&dbg->fail_enabled, false, memory_order_release);
}

/* =========================================================================
 * Virtual Memory Reservation & Lazy Commitment
 * ========================================================================= */
size_t gpui_vmem_page_size(void) {
#if GPUI_PLATFORM_WIN32
    SYSTEM_INFO si;
    GetSystemInfo(&si);
    return si.dwPageSize > 0U ? (size_t)si.dwPageSize : 4096U;
#elif GPUI_PLATFORM_POSIX
    long ps = sysconf(_SC_PAGESIZE);
    return (ps > 0L) ? (size_t)ps : 4096U;
#else
    return 4096U;
#endif
}

void *gpui_vmem_reserve(size_t bytes) {
    if (bytes == 0U) {
        return nullptr;
    }
    size_t aligned = 0U;
    if (gpui_align_up_checked(&aligned, bytes, gpui_vmem_page_size())) {
        return nullptr;
    }
#if GPUI_PLATFORM_WIN32
    return VirtualAlloc(nullptr, aligned, MEM_RESERVE, PAGE_NOACCESS);
#elif GPUI_PLATFORM_POSIX
    void *p = mmap(nullptr, aligned, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (p == MAP_FAILED) {
        return nullptr;
    }
    return p;
#else
    return sys_alloc(nullptr, aligned, 4096U);
#endif
}

bool gpui_vmem_commit(void *ptr, size_t bytes) {
    if (ptr == nullptr || bytes == 0U) {
        return false;
    }
    size_t aligned = 0U;
    if (gpui_align_up_checked(&aligned, bytes, gpui_vmem_page_size())) {
        return false;
    }
#if GPUI_PLATFORM_WIN32
    return VirtualAlloc(ptr, aligned, MEM_COMMIT, PAGE_READWRITE) != nullptr;
#elif GPUI_PLATFORM_POSIX
    return mprotect(ptr, aligned, PROT_READ | PROT_WRITE) == 0;
#else
    return true;
#endif
}

void gpui_vmem_release(void *ptr, size_t bytes) {
    if (ptr == nullptr || bytes == 0U) {
        return;
    }
    size_t aligned = 0U;
    if (gpui_align_up_checked(&aligned, bytes, gpui_vmem_page_size())) {
        return;
    }
#if GPUI_PLATFORM_WIN32
    (void)VirtualFree(ptr, 0U, MEM_RELEASE);
#elif GPUI_PLATFORM_POSIX
    (void)munmap(ptr, aligned);
#else
    free(ptr);
#endif
}

void gpui_secure_zero(void *ptr, size_t len) {
    if (ptr == nullptr || len == 0U) {
        return;
    }
    volatile uint8_t *p = (volatile uint8_t *)ptr;
    size_t i = 0U;
    if ((((uintptr_t)ptr) & 7U) == 0U) {
        volatile uint64_t *w = (volatile uint64_t *)ptr;
        size_t words = len >> 3U;
        for (size_t k = 0U; k < words; ++k) {
            w[k] = 0ULL;
        }
        i = words << 3U;
    }
    for (; i < len; ++i) {
        p[i] = 0U;
    }
#if defined(__GNUC__) || defined(__clang__)
    __asm__ __volatile__("" : : "r"(ptr) : "memory");
#endif
}

/* =========================================================================
 * Bump / Region Arena (Virtual Memory or Custom Allocator Backed)
 * ========================================================================= */
gpui_status_t gpui_arena_init(gpui_arena_t *arena, size_t reserve_bytes, size_t initial_commit_bytes) {
    if (arena == nullptr || reserve_bytes == 0U) {
        return GPUI_ERR_INVALID_ARG;
    }
    memset(arena, 0, sizeof(*arena));
    size_t ps = gpui_vmem_page_size();
    size_t res = 0U;
    if (gpui_align_up_checked(&res, reserve_bytes, ps)) {
        return GPUI_ERR_OVERFLOW;
    }
    size_t commit = initial_commit_bytes > 0U ? initial_commit_bytes : ps;
    if (gpui_align_up_checked(&commit, commit, ps)) {
        return GPUI_ERR_OVERFLOW;
    }
    if (commit > res) {
        commit = res;
    }

    void *base = gpui_vmem_reserve(res);
    if (base == nullptr) {
        return GPUI_ERR_OUT_OF_MEMORY;
    }
    if (!gpui_vmem_commit(base, commit)) {
        gpui_vmem_release(base, res);
        return GPUI_ERR_OUT_OF_MEMORY;
    }

    arena->base = (uint8_t *)base;
    arena->reserved = res;
    arena->committed = commit;
    arena->offset = 0U;
    arena->peak_offset = 0U;
    arena->uses_vmem = true;
    return GPUI_OK;
}

gpui_status_t gpui_arena_init_with_allocator(gpui_arena_t *arena, size_t capacity_bytes, gpui_allocator_t backing) {
    if (arena == nullptr || capacity_bytes == 0U || backing.alloc == nullptr || backing.free == nullptr) {
        return GPUI_ERR_INVALID_ARG;
    }
    memset(arena, 0, sizeof(*arena));
    uint8_t *buf = (uint8_t *)backing.alloc(backing.ctx, capacity_bytes, GPUI_CACHE_LINE_SIZE);
    if (buf == nullptr) {
        return GPUI_ERR_OUT_OF_MEMORY;
    }
    arena->base = buf;
    arena->reserved = capacity_bytes;
    arena->committed = capacity_bytes;
    arena->offset = 0U;
    arena->peak_offset = 0U;
    arena->uses_vmem = false;
    arena->backing = backing;
    return GPUI_OK;
}

void gpui_arena_destroy(gpui_arena_t *arena) {
    if (arena == nullptr || arena->base == nullptr) {
        return;
    }
    if (arena->uses_vmem) {
        gpui_vmem_release(arena->base, arena->reserved);
    } else if (arena->backing.free != nullptr) {
        arena->backing.free(arena->backing.ctx, arena->base, arena->reserved);
    }
    memset(arena, 0, sizeof(*arena));
}

/* Keep OS calls and page rounding out of the steady-state allocation path. */
static GPUI_NOINLINE void *arena_alloc_commit(gpui_arena_t *arena, size_t aligned_off, size_t next_off) {
    if (!arena->uses_vmem) {
        return nullptr;
    }
    size_t chunk = 64U * 1024U;
    size_t ps = gpui_vmem_page_size();
    if (chunk < ps) {
        chunk = ps;
    }
    size_t target = 0U;
    if (gpui_align_up_checked(&target, next_off, chunk)) {
        target = arena->reserved;
    }
    if (target > arena->reserved) {
        target = arena->reserved;
    }
    size_t delta = target - arena->committed;
    if (!gpui_vmem_commit(arena->base + arena->committed, delta)) {
        return nullptr;
    }
    arena->committed = target;
    arena->offset = next_off;
    /* The previous peak was within the old commitment. */
    arena->peak_offset = next_off;
    return arena->base + aligned_off;
}

void *gpui_arena_alloc(gpui_arena_t *arena, size_t size, size_t align) {
    if (arena == nullptr || arena->base == nullptr) {
        return nullptr;
    }
    if (size == 0U) {
        size = 1U;
    }
    if (align == 0U) {
        align = alignof(max_align_t);
    }
    if (!gpui_is_power_of_two(align)) {
        return nullptr;
    }

    uintptr_t cur_addr = (uintptr_t)arena->base + arena->offset;
    size_t align_mask = align - 1U;
    size_t pad = (size_t)((0U - cur_addr) & align_mask);
    size_t aligned_off = 0U;
    if (gpui_ckd_add_size(&aligned_off, arena->offset, pad)) {
        return nullptr;
    }
    size_t next_off = 0U;
    if (gpui_ckd_add_size(&next_off, aligned_off, size)) {
        return nullptr;
    }
    if (GPUI_UNLIKELY(next_off > arena->reserved)) {
        return nullptr;
    }
    if (GPUI_UNLIKELY(next_off > arena->committed)) {
        return arena_alloc_commit(arena, aligned_off, next_off);
    }

    void *ptr = arena->base + aligned_off;
    arena->offset = next_off;
    if (next_off > arena->peak_offset) {
        arena->peak_offset = next_off;
    }
    return ptr;
}

void *gpui_arena_calloc(gpui_arena_t *arena, size_t count, size_t elem_size, size_t align) {
    size_t total = 0U;
    if (gpui_ckd_mul_size(&total, count, elem_size)) {
        return nullptr;
    }
    void *ptr = gpui_arena_alloc(arena, total, align);
    if (ptr != nullptr && total > 0U) {
        memset(ptr, 0, total);
    }
    return ptr;
}

char *gpui_arena_strdup(gpui_arena_t *arena, const char *str, size_t len) {
    if (arena == nullptr || (str == nullptr && len > 0U)) {
        return nullptr;
    }
    size_t alloc_size = 0U;
    if (gpui_ckd_add_size(&alloc_size, len, 1U)) {
        return nullptr;
    }
    char *dst = (char *)gpui_arena_alloc(arena, alloc_size, 1U);
    if (dst == nullptr) {
        return nullptr;
    }
    if (len > 0U) {
        memcpy(dst, str, len);
    }
    dst[len] = '\0';
    return dst;
}

void gpui_arena_reset(gpui_arena_t *arena) {
    if (arena != nullptr) {
        arena->offset = 0U;
    }
}

size_t gpui_arena_mark(const gpui_arena_t *arena) {
    return arena != nullptr ? arena->offset : 0U;
}

void gpui_arena_rewind(gpui_arena_t *arena, size_t mark) {
    if (arena != nullptr && mark <= arena->offset) {
        arena->offset = mark;
    }
}

/* =========================================================================
 * Double-Buffered Frame Arena
 * ========================================================================= */
gpui_status_t gpui_frame_arena_init(gpui_frame_arena_t *fa, size_t reserve_per_buffer, size_t initial_commit) {
    if (fa == nullptr) {
        return GPUI_ERR_INVALID_ARG;
    }
    memset(fa, 0, sizeof(*fa));
    gpui_status_t st = gpui_arena_init(&fa->buffers[0], reserve_per_buffer, initial_commit);
    if (st != GPUI_OK) {
        return st;
    }
    st = gpui_arena_init(&fa->buffers[1], reserve_per_buffer, initial_commit);
    if (st != GPUI_OK) {
        gpui_arena_destroy(&fa->buffers[0]);
        return st;
    }
    fa->current_index = 0U;
    fa->frame_number = 0U;
    return GPUI_OK;
}

void gpui_frame_arena_destroy(gpui_frame_arena_t *fa) {
    if (fa == nullptr) {
        return;
    }
    gpui_arena_destroy(&fa->buffers[0]);
    gpui_arena_destroy(&fa->buffers[1]);
    memset(fa, 0, sizeof(*fa));
}

gpui_arena_t *gpui_frame_arena_current(gpui_frame_arena_t *fa) {
    return (fa != nullptr) ? &fa->buffers[fa->current_index & 1U] : nullptr;
}

gpui_arena_t *gpui_frame_arena_previous(gpui_frame_arena_t *fa) {
    return (fa != nullptr) ? &fa->buffers[(fa->current_index ^ 1U) & 1U] : nullptr;
}

void gpui_frame_arena_flip(gpui_frame_arena_t *fa) {
    if (fa == nullptr) {
        return;
    }
    fa->current_index ^= 1U;
    fa->frame_number += 1U;
    gpui_arena_reset(&fa->buffers[fa->current_index]);
}

/* =========================================================================
 * Fixed-Size Slab / Pool Allocator (O(1) free-list + bitmap double-free guard)
 * Power-of-two strides use bit-shift indexing to eliminate 64-bit divq!
 * ========================================================================= */
struct gpui_slab {
    uint8_t *storage;
    uint64_t *occupied_bits;
    uint32_t *free_stack;
    size_t stride;
    uint32_t stride_shift;
    bool stride_is_pow2;
    size_t capacity;
    size_t free_top;
    size_t live_count;
    size_t storage_bytes;
    size_t bitmap_words;
    gpui_allocator_t backing;
};

gpui_slab_t *gpui_slab_create(size_t object_size, size_t object_align, size_t capacity, gpui_allocator_t backing) {
    if (object_size == 0U || capacity == 0U || capacity > UINT32_MAX ||
        backing.alloc == nullptr || backing.free == nullptr) {
        return nullptr;
    }
    if (object_align == 0U) {
        object_align = alignof(max_align_t);
    }
    if (!gpui_is_power_of_two(object_align)) {
        return nullptr;
    }
    size_t stride = 0U;
    if (gpui_align_up_checked(&stride, object_size, object_align)) {
        return nullptr;
    }
    size_t storage_bytes = 0U;
    if (gpui_ckd_mul_size(&storage_bytes, stride, capacity)) {
        return nullptr;
    }

    size_t cap_plus = 0U;
    if (gpui_ckd_add_size(&cap_plus, capacity, 63U)) {
        return nullptr;
    }
    size_t bitmap_words = cap_plus / 64U;
    size_t bitmap_bytes = 0U;
    size_t stack_bytes = 0U;
    if (gpui_ckd_mul_size(&bitmap_bytes, bitmap_words, sizeof(uint64_t)) ||
        gpui_ckd_mul_size(&stack_bytes, capacity, sizeof(uint32_t))) {
        return nullptr;
    }

    gpui_slab_t *slab = (gpui_slab_t *)backing.alloc(backing.ctx, sizeof(gpui_slab_t), alignof(gpui_slab_t));
    if (slab == nullptr) {
        return nullptr;
    }
    memset(slab, 0, sizeof(*slab));
    slab->backing = backing;
    slab->stride = stride;
    slab->stride_is_pow2 = gpui_is_power_of_two(stride);
    if (slab->stride_is_pow2) {
        uint32_t sh = 0U;
        size_t tmp = stride;
        while (tmp > 1U) {
            tmp >>= 1U;
            sh += 1U;
        }
        slab->stride_shift = sh;
    }
    slab->capacity = capacity;
    slab->storage_bytes = storage_bytes;
    slab->bitmap_words = bitmap_words;

    slab->storage = (uint8_t *)backing.alloc(backing.ctx, storage_bytes, object_align);
    slab->occupied_bits = (uint64_t *)backing.alloc(backing.ctx, bitmap_bytes, alignof(uint64_t));
    slab->free_stack = (uint32_t *)backing.alloc(backing.ctx, stack_bytes, alignof(uint32_t));
    if (slab->storage == nullptr || slab->occupied_bits == nullptr || slab->free_stack == nullptr) {
        gpui_slab_destroy(slab);
        return nullptr;
    }

    memset(slab->occupied_bits, 0, bitmap_bytes);
    for (size_t i = 0U; i < capacity; ++i) {
        slab->free_stack[i] = (uint32_t)(capacity - 1U - i);
    }
    slab->free_top = capacity;
    slab->live_count = 0U;
    return slab;
}

void gpui_slab_destroy(gpui_slab_t *slab) {
    if (slab == nullptr) {
        return;
    }
    gpui_allocator_t b = slab->backing;
    if (slab->storage != nullptr) {
        b.free(b.ctx, slab->storage, slab->storage_bytes);
    }
    if (slab->occupied_bits != nullptr) {
        b.free(b.ctx, slab->occupied_bits, slab->bitmap_words * sizeof(uint64_t));
    }
    if (slab->free_stack != nullptr) {
        b.free(b.ctx, slab->free_stack, slab->capacity * sizeof(uint32_t));
    }
    b.free(b.ctx, slab, sizeof(gpui_slab_t));
}

void *gpui_slab_alloc(gpui_slab_t *slab) {
    if (slab == nullptr || slab->free_top == 0U) {
        return nullptr;
    }
    uint32_t idx = slab->free_stack[--slab->free_top];
    slab->occupied_bits[idx >> 6U] |= (1ULL << (idx & 63U));
    slab->live_count += 1U;
    return slab->storage + ((size_t)idx * slab->stride);
}

gpui_status_t gpui_slab_free(gpui_slab_t *slab, void *ptr) {
    if (slab == nullptr || ptr == nullptr) {
        return GPUI_ERR_INVALID_ARG;
    }
    uintptr_t base_addr = (uintptr_t)slab->storage;
    uintptr_t p_addr = (uintptr_t)ptr;
    uintptr_t end_addr = base_addr + slab->storage_bytes;
    if (p_addr < base_addr || p_addr >= end_addr) {
        return GPUI_ERR_INVALID_ARG;
    }
    size_t diff = (size_t)(p_addr - base_addr);
    uint32_t idx = 0U;
    if (GPUI_LIKELY(slab->stride_is_pow2)) {
        if ((diff & (slab->stride - 1U)) != 0U) {
            return GPUI_ERR_INVALID_ARG;
        }
        idx = (uint32_t)(diff >> slab->stride_shift);
    } else {
        if ((diff % slab->stride) != 0U) {
            return GPUI_ERR_INVALID_ARG;
        }
        idx = (uint32_t)(diff / slab->stride);
    }
    uint64_t mask = 1ULL << (idx & 63U);
    if ((slab->occupied_bits[idx >> 6U] & mask) == 0U) {
        return GPUI_ERR_INVALID_STATE; /* Double-free caught deterministically */
    }
    slab->occupied_bits[idx >> 6U] &= ~mask;
    slab->free_stack[slab->free_top++] = idx;
    slab->live_count -= 1U;
    return GPUI_OK;
}

size_t gpui_slab_live_count(const gpui_slab_t *slab) {
    return slab != nullptr ? slab->live_count : 0U;
}

size_t gpui_slab_capacity(const gpui_slab_t *slab) {
    return slab != nullptr ? slab->capacity : 0U;
}
