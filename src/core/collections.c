#include "gpui/collections.h"
#include "fenwick_internal.h"

#include <math.h>
#include <stdatomic.h>
#include <string.h>

#if defined(__x86_64__) || defined(_M_X64)
#  include <immintrin.h>
#  define GPUI_CPU_PAUSE() _mm_pause()
#else
#  define GPUI_CPU_PAUSE() ((void)0)
#endif

/* =========================================================================
 * Fast 8-Byte Word-at-a-Time Hash Helper (10-20x faster than byte FNV-1a)
 * ========================================================================= */
uint64_t gpui_hash_bytes(const void *data, size_t len) {
    uint64_t h = 0x9e3779b97f4a7c15ULL ^ (uint64_t)len;
    if (data == nullptr || len == 0U) {
        return gpui_hash_u64(h);
    }
    const uint8_t *p = (const uint8_t *)data;
    size_t i = 0U;
    for (; i + 8U <= len; i += 8U) {
        uint64_t word = 0U;
        memcpy(&word, p + i, 8U);
        h ^= gpui_hash_u64(word);
        h = (h << 27U) | (h >> 37U);
        h = h * 0x94d049bb133111ebULL + 0x52dce729ULL;
    }
    uint64_t tail = 0U;
    for (size_t k = 0U; i + k < len; ++k) {
        tail |= ((uint64_t)p[i + k]) << (k * 8U);
    }
    h ^= gpui_hash_u64(tail ^ (uint64_t)len);
    return gpui_hash_u64(h);
}

/* =========================================================================
 * 1. Swiss-Table Inspired Flat Hash Map (Control Bytes + Open Addressing)
 * ========================================================================= */
#define SWISS_CTRL_EMPTY   ((uint8_t)0x80U)
#define SWISS_CTRL_DELETED ((uint8_t)0xFEU)
#define SWISS_CTRL_H2_MASK ((uint8_t)0x7FU)

typedef struct swiss_slot {
    uint64_t key;
    uint64_t value;
} swiss_slot_t;

struct gpui_hashmap {
    uint8_t *ctrl;
    swiss_slot_t *slots;
    size_t capacity;     /* always power of 2 */
    size_t len;
    size_t tombstones;
    gpui_allocator_t backing;
};

static size_t next_pow2_min16(size_t n) {
    size_t cap = 16U;
    while (cap < n && cap <= (SIZE_MAX >> 1U)) {
        cap <<= 1U;
    }
    return cap;
}

static gpui_status_t swiss_alloc_tables(
    gpui_allocator_t backing,
    size_t cap,
    uint8_t **out_ctrl,
    swiss_slot_t **out_slots) {
    size_t slots_bytes = 0U;
    if (gpui_ckd_mul_size(&slots_bytes, cap, sizeof(swiss_slot_t))) {
        return GPUI_ERR_OVERFLOW;
    }
    uint8_t *ctrl = (uint8_t *)backing.alloc(backing.ctx, cap, GPUI_CACHE_LINE_SIZE);
    swiss_slot_t *slots = (swiss_slot_t *)backing.alloc(backing.ctx, slots_bytes, GPUI_CACHE_LINE_SIZE);
    if (ctrl == nullptr || slots == nullptr) {
        if (ctrl != nullptr) {
            backing.free(backing.ctx, ctrl, cap);
        }
        if (slots != nullptr) {
            backing.free(backing.ctx, slots, slots_bytes);
        }
        return GPUI_ERR_OUT_OF_MEMORY;
    }
    memset(ctrl, SWISS_CTRL_EMPTY, cap);
    *out_ctrl = ctrl;
    *out_slots = slots;
    return GPUI_OK;
}

gpui_hashmap_t *gpui_hashmap_create(size_t initial_capacity, gpui_allocator_t backing) {
    if (backing.alloc == nullptr || backing.free == nullptr) {
        return nullptr;
    }
    size_t cap = next_pow2_min16(initial_capacity);
    gpui_hashmap_t *m = (gpui_hashmap_t *)backing.alloc(backing.ctx, sizeof(gpui_hashmap_t), alignof(gpui_hashmap_t));
    if (m == nullptr) {
        return nullptr;
    }
    memset(m, 0, sizeof(*m));
    m->backing = backing;
    if (swiss_alloc_tables(backing, cap, &m->ctrl, &m->slots) != GPUI_OK) {
        backing.free(backing.ctx, m, sizeof(gpui_hashmap_t));
        return nullptr;
    }
    m->capacity = cap;
    return m;
}

void gpui_hashmap_destroy(gpui_hashmap_t *map) {
    if (map == nullptr) {
        return;
    }
    gpui_allocator_t b = map->backing;
    if (map->ctrl != nullptr) {
        b.free(b.ctx, map->ctrl, map->capacity);
    }
    if (map->slots != nullptr) {
        b.free(b.ctx, map->slots, map->capacity * sizeof(swiss_slot_t));
    }
    b.free(b.ctx, map, sizeof(gpui_hashmap_t));
}

static gpui_status_t swiss_rehash(gpui_hashmap_t *map, size_t new_cap) {
    uint8_t *new_ctrl = nullptr;
    swiss_slot_t *new_slots = nullptr;
    gpui_status_t st = swiss_alloc_tables(map->backing, new_cap, &new_ctrl, &new_slots);
    if (st != GPUI_OK) {
        return st;
    }

    size_t mask = new_cap - 1U;
    for (size_t i = 0U; i < map->capacity; ++i) {
        if ((map->ctrl[i] & 0x80U) == 0U) {
            uint64_t k = map->slots[i].key;
            uint64_t v = map->slots[i].value;
            uint64_t h = gpui_hash_u64(k);
            uint8_t h2 = (uint8_t)(h & SWISS_CTRL_H2_MASK);
            size_t pos = (size_t)(h >> 7U) & mask;
            while (new_ctrl[pos] != SWISS_CTRL_EMPTY) {
                pos = (pos + 1U) & mask;
            }
            new_ctrl[pos] = h2;
            new_slots[pos].key = k;
            new_slots[pos].value = v;
        }
    }

    map->backing.free(map->backing.ctx, map->ctrl, map->capacity);
    map->backing.free(map->backing.ctx, map->slots, map->capacity * sizeof(swiss_slot_t));
    map->ctrl = new_ctrl;
    map->slots = new_slots;
    map->capacity = new_cap;
    map->tombstones = 0U;
    return GPUI_OK;
}

gpui_status_t gpui_hashmap_put(gpui_hashmap_t *map, uint64_t key, uint64_t value) {
    if (map == nullptr) {
        return GPUI_ERR_INVALID_ARG;
    }
    /* Grow when (len + tombstones + 1) > 7/8 of capacity */
    if ((map->len + map->tombstones + 1U) * 8U > map->capacity * 7U) {
        size_t new_cap = (map->len * 2U >= map->capacity) ? (map->capacity * 2U) : map->capacity;
        if (new_cap < map->capacity) {
            return GPUI_ERR_OVERFLOW;
        }
        gpui_status_t st = swiss_rehash(map, new_cap);
        if (st != GPUI_OK) {
            return st;
        }
    }

    uint64_t h = gpui_hash_u64(key);
    uint8_t h2 = (uint8_t)(h & SWISS_CTRL_H2_MASK);
    size_t mask = map->capacity - 1U;
    size_t pos = (size_t)(h >> 7U) & mask;
    size_t first_deleted = SIZE_MAX;

    for (size_t step = 0U; step < map->capacity; ++step) {
        uint8_t c = map->ctrl[pos];
        if (c == SWISS_CTRL_EMPTY) {
            size_t target = (first_deleted != SIZE_MAX) ? first_deleted : pos;
            if (first_deleted != SIZE_MAX) {
                map->tombstones -= 1U;
            }
            map->ctrl[target] = h2;
            map->slots[target].key = key;
            map->slots[target].value = value;
            map->len += 1U;
            return GPUI_OK;
        }
        if (c == SWISS_CTRL_DELETED) {
            if (first_deleted == SIZE_MAX) {
                first_deleted = pos;
            }
        } else if (c == h2 && map->slots[pos].key == key) {
            map->slots[pos].value = value;
            return GPUI_OK;
        }
        pos = (pos + 1U) & mask;
    }
    return GPUI_ERR_CAPACITY_EXCEEDED;
}

bool gpui_hashmap_get(const gpui_hashmap_t *map, uint64_t key, uint64_t *out_value) {
    if (map == nullptr || map->len == 0U) {
        return false;
    }
    uint64_t h = gpui_hash_u64(key);
    uint8_t h2 = (uint8_t)(h & SWISS_CTRL_H2_MASK);
    size_t mask = map->capacity - 1U;
    size_t pos = (size_t)(h >> 7U) & mask;

    for (size_t step = 0U; step < map->capacity; ++step) {
        uint8_t c = map->ctrl[pos];
        if (c == SWISS_CTRL_EMPTY) {
            return false;
        }
        if (c == h2 && map->slots[pos].key == key) {
            if (out_value != nullptr) {
                *out_value = map->slots[pos].value;
            }
            return true;
        }
        pos = (pos + 1U) & mask;
    }
    return false;
}

bool gpui_hashmap_remove(gpui_hashmap_t *map, uint64_t key, uint64_t *out_old_value) {
    if (map == nullptr || map->len == 0U) {
        return false;
    }
    uint64_t h = gpui_hash_u64(key);
    uint8_t h2 = (uint8_t)(h & SWISS_CTRL_H2_MASK);
    size_t mask = map->capacity - 1U;
    size_t pos = (size_t)(h >> 7U) & mask;

    for (size_t step = 0U; step < map->capacity; ++step) {
        uint8_t c = map->ctrl[pos];
        if (c == SWISS_CTRL_EMPTY) {
            return false;
        }
        if (c == h2 && map->slots[pos].key == key) {
            if (out_old_value != nullptr) {
                *out_old_value = map->slots[pos].value;
            }
            map->ctrl[pos] = SWISS_CTRL_DELETED;
            map->len -= 1U;
            map->tombstones += 1U;
            return true;
        }
        pos = (pos + 1U) & mask;
    }
    return false;
}

void gpui_hashmap_clear(gpui_hashmap_t *map) {
    if (map == nullptr) {
        return;
    }
    memset(map->ctrl, SWISS_CTRL_EMPTY, map->capacity);
    map->len = 0U;
    map->tombstones = 0U;
}

size_t gpui_hashmap_len(const gpui_hashmap_t *map) {
    return map != nullptr ? map->len : 0U;
}

size_t gpui_hashmap_capacity(const gpui_hashmap_t *map) {
    return map != nullptr ? map->capacity : 0U;
}

/* =========================================================================
 * 2. Sparse Set
 * ========================================================================= */
gpui_status_t gpui_sparse_set_init(gpui_sparse_set_t *s, uint32_t max_id, gpui_allocator_t backing) {
    if (s == nullptr || max_id == 0U || backing.alloc == nullptr || backing.free == nullptr) {
        return GPUI_ERR_INVALID_ARG;
    }
    size_t bytes = 0U;
    if (gpui_ckd_mul_size(&bytes, (size_t)max_id, sizeof(uint32_t))) {
        return GPUI_ERR_OVERFLOW;
    }
    memset(s, 0, sizeof(*s));
    s->backing = backing;
    s->capacity = max_id; /* Assigned BEFORE alloc so OOM unwind frees exact byte size */
    s->sparse = (uint32_t *)backing.alloc(backing.ctx, bytes, alignof(uint32_t));
    s->dense = (uint32_t *)backing.alloc(backing.ctx, bytes, alignof(uint32_t));
    if (s->sparse == nullptr || s->dense == nullptr) {
        gpui_sparse_set_destroy(s);
        return GPUI_ERR_OUT_OF_MEMORY;
    }
    s->count = 0U;
    memset(s->sparse, 0xFF, bytes);
    return GPUI_OK;
}

void gpui_sparse_set_destroy(gpui_sparse_set_t *s) {
    if (s == nullptr) {
        return;
    }
    size_t bytes = (size_t)s->capacity * sizeof(uint32_t);
    if (s->sparse != nullptr && s->backing.free != nullptr) {
        s->backing.free(s->backing.ctx, s->sparse, bytes);
    }
    if (s->dense != nullptr && s->backing.free != nullptr) {
        s->backing.free(s->backing.ctx, s->dense, bytes);
    }
    memset(s, 0, sizeof(*s));
}

bool gpui_sparse_set_contains(const gpui_sparse_set_t *s, uint32_t id) {
    if (s == nullptr || id >= s->capacity) {
        return false;
    }
    uint32_t d = s->sparse[id];
    return d < s->count && s->dense[d] == id;
}

gpui_status_t gpui_sparse_set_insert(gpui_sparse_set_t *s, uint32_t id) {
    if (s == nullptr || id >= s->capacity) {
        return GPUI_ERR_INVALID_ARG;
    }
    if (gpui_sparse_set_contains(s, id)) {
        return GPUI_OK;
    }
    uint32_t idx = s->count++;
    s->dense[idx] = id;
    s->sparse[id] = idx;
    return GPUI_OK;
}

bool gpui_sparse_set_remove(gpui_sparse_set_t *s, uint32_t id) {
    if (!gpui_sparse_set_contains(s, id)) {
        return false;
    }
    uint32_t pos = s->sparse[id];
    uint32_t last_id = s->dense[--s->count];
    s->dense[pos] = last_id;
    s->sparse[last_id] = pos;
    s->sparse[id] = UINT32_MAX;
    return true;
}

void gpui_sparse_set_clear(gpui_sparse_set_t *s) {
    if (s != nullptr) {
        s->count = 0U;
    }
}

/* =========================================================================
 * 3. Fenwick Tree (Binary Indexed Tree)
 * ========================================================================= */
gpui_status_t gpui_fenwick_init(gpui_fenwick_t *ft, size_t count, double default_val, gpui_allocator_t backing) {
    if (ft == nullptr || backing.alloc == nullptr || backing.free == nullptr ||
        !GPUI_ISFINITE(default_val) || default_val < 0.0) {
        return GPUI_ERR_INVALID_ARG;
    }
    memset(ft, 0, sizeof(*ft));
    ft->backing = backing;
    ft->count = count;
    if (count == 0U) {
        return GPUI_OK;
    }
    size_t tree_len = 0U;
    size_t tree_bytes = 0U;
    size_t val_bytes = 0U;
    if (gpui_ckd_add_size(&tree_len, count, 1U) ||
        gpui_ckd_mul_size(&tree_bytes, tree_len, sizeof(double)) ||
        gpui_ckd_mul_size(&val_bytes, count, sizeof(double))) {
        return GPUI_ERR_OVERFLOW;
    }
    ft->tree = (double *)backing.alloc(backing.ctx, tree_bytes, GPUI_CACHE_LINE_SIZE);
    ft->values = (double *)backing.alloc(backing.ctx, val_bytes, GPUI_CACHE_LINE_SIZE);
    if (ft->tree == nullptr || ft->values == nullptr) {
        gpui_fenwick_destroy(ft);
        return GPUI_ERR_OUT_OF_MEMORY;
    }
    ft->tree[0] = 0.0;
    /* Each cell spans lowbit(i) rows. For heights on a 1/16 px grid
       below this bound even the full sum fits in 52 significand bits.
       Keep the original addition order for arbitrary floating values. */
    if (count <= UINT32_MAX && default_val <= 65536.0 &&
        (double)(uint32_t)(default_val * 16.0) == default_val * 16.0) {
        for (size_t i = 1U; i <= count; ++i) {
            uint32_t pos = (uint32_t)i;
            ft->tree[i] = default_val * (double)(pos & (0U - pos));
            ft->values[i - 1U] = default_val;
        }
    } else {
        for (size_t i = 0U; i < count; ++i) {
            ft->values[i] = default_val;
            ft->tree[i + 1U] = default_val;
        }
        for (size_t i = 1U; i <= count; ++i) {
            size_t parent = i + (i & (~i + 1U));
            if (parent <= count) {
                ft->tree[parent] += ft->tree[i];
            }
        }
    }
    ft->total_sum = default_val * (double)count;
    return GPUI_OK;
}

void gpui_fenwick_destroy(gpui_fenwick_t *ft) {
    if (ft == nullptr) {
        return;
    }
    if (ft->tree != nullptr && ft->backing.free != nullptr) {
        ft->backing.free(ft->backing.ctx, ft->tree, (ft->count + 1U) * sizeof(double));
    }
    if (ft->values != nullptr && ft->backing.free != nullptr) {
        ft->backing.free(ft->backing.ctx, ft->values, ft->count * sizeof(double));
    }
    memset(ft, 0, sizeof(*ft));
}

gpui_status_t gpui_fenwick_set(gpui_fenwick_t *ft, size_t index, double new_val) {
    if (ft == nullptr || index >= ft->count || !GPUI_ISFINITE(new_val) || new_val < 0.0) {
        return GPUI_ERR_INVALID_ARG;
    }
    if (!ft->tree) {
        const double uniform = fenwick_uniform_height(ft);
        if (new_val == uniform) return GPUI_OK;
        /* Keep the implicit list readable and retryable if either allocation
         * fails. The eager initializer cleans up its own partial storage. */
        gpui_fenwick_t expanded;
        gpui_status_t status = gpui_fenwick_init(&expanded, ft->count, uniform, ft->backing);
        if (status != GPUI_OK) return status;
        *ft = expanded;
    }
    const double old = ft->values[index];
    double delta = new_val - old;
    /* Slot zero of this 1-based tree caches the uniform list height. */
    if (delta != 0.0) { ft->tree[0] = 0.0; }
    ft->values[index] = new_val;
    /* For a singleton aggregate, a very large decrease can round the delta
     * to -old. Assign the replacement directly instead of losing it. */
    ft->total_sum = ft->total_sum == old ? new_val : ft->total_sum + delta;
    for (size_t i = index + 1U; i <= ft->count; i += (i & (~i + 1U))) {
        ft->tree[i] = ft->tree[i] == old ? new_val : ft->tree[i] + delta;
    }
    return GPUI_OK;
}

double gpui_fenwick_get(const gpui_fenwick_t *ft, size_t index) {
    if (ft == nullptr || index >= ft->count) {
        return 0.0;
    }
    return ft->values ? ft->values[index] : fenwick_uniform_height(ft);
}

double gpui_fenwick_prefix_sum(const gpui_fenwick_t *ft, size_t count_before) {
    if (ft == nullptr || ft->count == 0U || count_before == 0U) {
        return 0.0;
    }
    if (count_before > ft->count) {
        count_before = ft->count;
    }
    if (!ft->tree) return (double)count_before * fenwick_uniform_height(ft);
    double sum = 0.0;
    /* Match the addition order of offset lookup. Otherwise a prefix
       returned for fractional rows can land one ULP before that row. */
    size_t index = 0;
    while (count_before != 0U) {
        size_t bit = fenwick_top_bit(count_before);
        index += bit;
        sum += ft->tree[index];
        count_before -= bit;
    }
    return sum;
}

double gpui_fenwick_total(const gpui_fenwick_t *ft) {
    return ft != nullptr ? ft->total_sum : 0.0;
}

size_t gpui_fenwick_find_offset(const gpui_fenwick_t *ft, double target_offset) {
    if (ft == nullptr || ft->count == 0U || !GPUI_ISFINITE(target_offset) || target_offset <= 0.0) {
        return 0U;
    }
    if (target_offset >= ft->total_sum) {
        return ft->count - 1U;
    }
    if (!ft->tree) return uniform_index(target_offset, fenwick_uniform_height(ft));
    return fenwick_descend(ft, target_offset, 0U, 0.0, fenwick_top_bit(ft->count), nullptr);
}

/* =========================================================================
 * 4. Lock-Free Bounded SPSC Ring Buffer (Shadow Cursors + Acquire/Release)
 * ========================================================================= */
struct gpui_spsc_queue {
    GPUI_ALIGNAS(GPUI_CACHE_LINE_SIZE) _Atomic size_t head;
    size_t cached_tail; /* Consumer-local shadow of tail */
    GPUI_ALIGNAS(GPUI_CACHE_LINE_SIZE) _Atomic size_t tail;
    size_t cached_head; /* Producer-local shadow of head */
    GPUI_ALIGNAS(GPUI_CACHE_LINE_SIZE) uintptr_t *buffer;
    size_t mask;
    size_t capacity;
    gpui_allocator_t backing;
};

gpui_spsc_queue_t *gpui_spsc_create(size_t capacity_pow2, gpui_allocator_t backing) {
    if (!gpui_is_power_of_two(capacity_pow2) || capacity_pow2 < 2U ||
        backing.alloc == nullptr || backing.free == nullptr) {
        return nullptr;
    }
    size_t buf_bytes = 0U;
    if (gpui_ckd_mul_size(&buf_bytes, capacity_pow2, sizeof(uintptr_t))) {
        return nullptr;
    }
    gpui_spsc_queue_t *q = (gpui_spsc_queue_t *)backing.alloc(
        backing.ctx, sizeof(gpui_spsc_queue_t), GPUI_CACHE_LINE_SIZE);
    if (q == nullptr) {
        return nullptr;
    }
    memset(q, 0, sizeof(*q));
    q->buffer = (uintptr_t *)backing.alloc(backing.ctx, buf_bytes, GPUI_CACHE_LINE_SIZE);
    if (q->buffer == nullptr) {
        backing.free(backing.ctx, q, sizeof(gpui_spsc_queue_t));
        return nullptr;
    }
    q->capacity = capacity_pow2;
    q->mask = capacity_pow2 - 1U;
    q->backing = backing;
    atomic_init(&q->head, 0U);
    atomic_init(&q->tail, 0U);
    return q;
}

void gpui_spsc_destroy(gpui_spsc_queue_t *q) {
    if (q == nullptr) {
        return;
    }
    gpui_allocator_t b = q->backing;
    b.free(b.ctx, q->buffer, q->capacity * sizeof(uintptr_t));
    b.free(b.ctx, q, sizeof(gpui_spsc_queue_t));
}

bool gpui_spsc_push(gpui_spsc_queue_t *q, uintptr_t item) {
    if (q == nullptr) {
        return false;
    }
    size_t tail = atomic_load_explicit(&q->tail, memory_order_relaxed);
    if ((tail - q->cached_head) >= q->capacity) {
        q->cached_head = atomic_load_explicit(&q->head, memory_order_acquire);
        if ((tail - q->cached_head) >= q->capacity) {
            return false;
        }
    }
    q->buffer[tail & q->mask] = item;
    atomic_store_explicit(&q->tail, tail + 1U, memory_order_release);
    return true;
}

bool gpui_spsc_pop(gpui_spsc_queue_t *q, uintptr_t *out_item) {
    if (q == nullptr || out_item == nullptr) {
        return false;
    }
    size_t head = atomic_load_explicit(&q->head, memory_order_relaxed);
    if (head == q->cached_tail) {
        q->cached_tail = atomic_load_explicit(&q->tail, memory_order_acquire);
        if (head == q->cached_tail) {
            return false;
        }
    }
    *out_item = q->buffer[head & q->mask];
    atomic_store_explicit(&q->head, head + 1U, memory_order_release);
    return true;
}

size_t gpui_spsc_approx_len(const gpui_spsc_queue_t *q) {
    if (q == nullptr) {
        return 0U;
    }
    /* Load head BEFORE tail to prevent concurrent push+pop underflow */
    size_t head = atomic_load_explicit(&q->head, memory_order_acquire);
    size_t tail = atomic_load_explicit(&q->tail, memory_order_acquire);
    size_t diff = tail - head;
    return (diff <= q->capacity) ? diff : 0U;
}

size_t gpui_spsc_capacity(const gpui_spsc_queue_t *q) {
    return q != nullptr ? q->capacity : 0U;
}

/* =========================================================================
 * 5. Lock-Free Bounded MPSC Queue (Cache-Line Padded Vyukov Ring Buffer)
 * ========================================================================= */
typedef struct mpsc_cell {
    GPUI_ALIGNAS(GPUI_CACHE_LINE_SIZE) _Atomic size_t seq;
    uintptr_t data;
} mpsc_cell_t;

struct gpui_mpsc_queue {
    GPUI_ALIGNAS(GPUI_CACHE_LINE_SIZE) _Atomic size_t enqueue_pos;
    GPUI_ALIGNAS(GPUI_CACHE_LINE_SIZE) size_t dequeue_pos;
    GPUI_ALIGNAS(GPUI_CACHE_LINE_SIZE) mpsc_cell_t *cells;
    size_t mask;
    size_t capacity;
    gpui_allocator_t backing;
};

gpui_mpsc_queue_t *gpui_mpsc_create(size_t capacity_pow2, gpui_allocator_t backing) {
    if (!gpui_is_power_of_two(capacity_pow2) || capacity_pow2 < 2U ||
        backing.alloc == nullptr || backing.free == nullptr) {
        return nullptr;
    }
    size_t bytes = 0U;
    if (gpui_ckd_mul_size(&bytes, capacity_pow2, sizeof(mpsc_cell_t))) {
        return nullptr;
    }
    gpui_mpsc_queue_t *q = (gpui_mpsc_queue_t *)backing.alloc(
        backing.ctx, sizeof(gpui_mpsc_queue_t), GPUI_CACHE_LINE_SIZE);
    if (q == nullptr) {
        return nullptr;
    }
    memset(q, 0, sizeof(*q));
    q->cells = (mpsc_cell_t *)backing.alloc(backing.ctx, bytes, GPUI_CACHE_LINE_SIZE);
    if (q->cells == nullptr) {
        backing.free(backing.ctx, q, sizeof(gpui_mpsc_queue_t));
        return nullptr;
    }
    for (size_t i = 0U; i < capacity_pow2; ++i) {
        atomic_init(&q->cells[i].seq, i);
        q->cells[i].data = 0U;
    }
    atomic_init(&q->enqueue_pos, 0U);
    q->dequeue_pos = 0U;
    q->mask = capacity_pow2 - 1U;
    q->capacity = capacity_pow2;
    q->backing = backing;
    return q;
}

void gpui_mpsc_destroy(gpui_mpsc_queue_t *q) {
    if (q == nullptr) {
        return;
    }
    gpui_allocator_t b = q->backing;
    b.free(b.ctx, q->cells, q->capacity * sizeof(mpsc_cell_t));
    b.free(b.ctx, q, sizeof(gpui_mpsc_queue_t));
}

bool gpui_mpsc_push(gpui_mpsc_queue_t *q, uintptr_t item) {
    if (q == nullptr) {
        return false;
    }
    size_t pos = atomic_load_explicit(&q->enqueue_pos, memory_order_relaxed);
    while (true) {
        mpsc_cell_t *cell = &q->cells[pos & q->mask];
        size_t seq = atomic_load_explicit(&cell->seq, memory_order_acquire);
        ptrdiff_t diff = (ptrdiff_t)(seq - pos);
        if (diff == 0) {
            if (atomic_compare_exchange_weak_explicit(
                    &q->enqueue_pos, &pos, pos + 1U,
                    memory_order_relaxed, memory_order_relaxed)) {
                cell->data = item;
                atomic_store_explicit(&cell->seq, pos + 1U, memory_order_release);
                return true;
            }
        } else if (diff < 0) {
            return false; /* Full */
        } else {
            GPUI_CPU_PAUSE();
            pos = atomic_load_explicit(&q->enqueue_pos, memory_order_relaxed);
        }
    }
}

bool gpui_mpsc_pop(gpui_mpsc_queue_t *q, uintptr_t *out_item) {
    if (q == nullptr || out_item == nullptr) {
        return false;
    }
    size_t pos = q->dequeue_pos;
    mpsc_cell_t *cell = &q->cells[pos & q->mask];
    size_t seq = atomic_load_explicit(&cell->seq, memory_order_acquire);
    ptrdiff_t diff = (ptrdiff_t)(seq - (pos + 1U));
    if (diff != 0) {
        return false; /* Empty or in-flight producer */
    }
    *out_item = cell->data;
    q->dequeue_pos = pos + 1U;
    atomic_store_explicit(&cell->seq, pos + q->capacity, memory_order_release);
    return true;
}
