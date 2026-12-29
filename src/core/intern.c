#include "gpui/memory.h"
#include "gpui/collections.h"

#include <string.h>

typedef struct intern_entry {
    const char *ptr;
    size_t len;
    uint64_t hash;
} intern_entry_t;

#define INTERN_STRING_LIMIT (64U * 1024U * 1024U)

/* WASM linear memory has no reserve-only mapping. Keep published addresses
 * stable by appending blocks, never reallocating their payloads. */
#if defined(__wasm__) || defined(GPUI_INTERN_CHUNKED)
#define INTERN_BLOCK_BYTES (16U * 1024U)
typedef struct intern_block {
    struct intern_block *next;
    size_t bytes;
    char data[];
} intern_block_t;
#endif

struct gpui_interner {
#if defined(__wasm__) || defined(GPUI_INTERN_CHUNKED)
    intern_block_t *blocks;
    char *cursor;
    size_t remaining;
    size_t stored;
#else
    gpui_arena_t str_arena;
#endif
    intern_entry_t *entries; /* 1-based indexing (0 unused = GPUI_SYMBOL_INVALID) */
    uint32_t *buckets;       /* open-addressing symbol ID table */
    size_t bucket_cap;       /* power of 2 */
    size_t entry_count;
    size_t entry_cap;
    gpui_allocator_t backing;
};

static bool intern_pow2_checked(size_t n, size_t *out_cap) {
    if (n > (1ULL << 30U)) {
        return false;
    }
    size_t c = 64U;
    while (c < n) {
        c <<= 1U;
    }
    *out_cap = c;
    return true;
}

gpui_interner_t *gpui_interner_create(size_t initial_buckets, gpui_allocator_t backing) {
    if (backing.alloc == nullptr || backing.realloc == nullptr || backing.free == nullptr) {
        return nullptr;
    }
    size_t bcap = 0U;
    if (!intern_pow2_checked(initial_buckets, &bcap)) {
        return nullptr;
    }
    size_t ecap = bcap / 2U;
    size_t b_bytes = 0U;
    size_t e_bytes = 0U;
    if (gpui_ckd_mul_size(&b_bytes, bcap, sizeof(uint32_t)) ||
        gpui_ckd_mul_size(&e_bytes, ecap, sizeof(intern_entry_t))) {
        return nullptr;
    }

    gpui_interner_t *in = (gpui_interner_t *)backing.alloc(
        backing.ctx, sizeof(gpui_interner_t), alignof(gpui_interner_t));
    if (in == nullptr) {
        return nullptr;
    }
    memset(in, 0, sizeof(*in));
    in->backing = backing;
    in->bucket_cap = bcap;
    in->entry_cap = ecap;

#if !defined(__wasm__) && !defined(GPUI_INTERN_CHUNKED)
    if (gpui_arena_init(&in->str_arena, INTERN_STRING_LIMIT, 64U * 1024U) != GPUI_OK) {
        backing.free(backing.ctx, in, sizeof(gpui_interner_t));
        return nullptr;
    }
#endif
    in->buckets = (uint32_t *)backing.alloc(backing.ctx, b_bytes, alignof(uint32_t));
    in->entries = (intern_entry_t *)backing.alloc(backing.ctx, e_bytes, alignof(intern_entry_t));
    if (in->buckets == nullptr || in->entries == nullptr) {
        gpui_interner_destroy(in);
        return nullptr;
    }
    memset(in->buckets, 0, b_bytes);
    memset(in->entries, 0, sizeof(intern_entry_t));
    in->entry_count = 0U;
    return in;
}

void gpui_interner_destroy(gpui_interner_t *interner) {
    if (interner == nullptr) {
        return;
    }
    gpui_allocator_t b = interner->backing;
#if defined(__wasm__) || defined(GPUI_INTERN_CHUNKED)
    while (interner->blocks != nullptr) {
        intern_block_t *block = interner->blocks;
        interner->blocks = block->next;
        b.free(b.ctx, block, block->bytes);
    }
#else
    gpui_arena_destroy(&interner->str_arena);
#endif
    if (interner->buckets != nullptr) {
        b.free(b.ctx, interner->buckets, interner->bucket_cap * sizeof(uint32_t));
    }
    if (interner->entries != nullptr) {
        b.free(b.ctx, interner->entries, interner->entry_cap * sizeof(intern_entry_t));
    }
    b.free(b.ctx, interner, sizeof(gpui_interner_t));
}

static bool intern_rehash(gpui_interner_t *in, size_t new_bucket_cap) {
    size_t nb_bytes = 0U;
    if (gpui_ckd_mul_size(&nb_bytes, new_bucket_cap, sizeof(uint32_t))) {
        return false;
    }
    uint32_t *nb = (uint32_t *)in->backing.alloc(in->backing.ctx, nb_bytes, alignof(uint32_t));
    if (nb == nullptr) {
        return false;
    }
    memset(nb, 0, nb_bytes);
    size_t mask = new_bucket_cap - 1U;
    for (size_t i = 1U; i <= in->entry_count; ++i) {
        size_t pos = (size_t)in->entries[i].hash & mask;
        while (nb[pos] != 0U) {
            pos = (pos + 1U) & mask;
        }
        nb[pos] = (uint32_t)i;
    }
    in->backing.free(in->backing.ctx, in->buckets, in->bucket_cap * sizeof(uint32_t));
    in->buckets = nb;
    in->bucket_cap = new_bucket_cap;
    return true;
}

static char *intern_copy(gpui_interner_t *in, const char *str, size_t len) {
#if defined(__wasm__) || defined(GPUI_INTERN_CHUNKED)
    /* len < INTERN_STRING_LIMIT. Count terminators, not block slack. */
    size_t need = len + 1U;
    if (need > INTERN_STRING_LIMIT - in->stored) {
        return nullptr;
    }
    char *dst;
    if (need <= in->remaining) {
        dst = in->cursor;
        in->cursor += need;
        in->remaining -= need;
    } else {
        size_t capacity = need > INTERN_BLOCK_BYTES ? need : INTERN_BLOCK_BYTES;
        size_t bytes = sizeof(intern_block_t) + capacity;
        intern_block_t *block = in->backing.alloc(in->backing.ctx, bytes, alignof(intern_block_t));
        if (block == nullptr) {
            return nullptr;
        }
        block->next = in->blocks;
        block->bytes = bytes;
        in->blocks = block;
        dst = block->data;
        /* Dedicated long strings must not evict the short-string tail. */
        if (capacity - need > in->remaining) {
            in->cursor = dst + need;
            in->remaining = capacity - need;
        }
    }
    if (len != 0U) {
        memcpy(dst, str, len);
    }
    dst[len] = '\0';
    in->stored += need;
    return dst;
#else
    return gpui_arena_strdup(&in->str_arena, str, len);
#endif
}

gpui_symbol_t gpui_intern(gpui_interner_t *interner, const char *str, size_t len) {
    if (interner == nullptr || (str == nullptr && len > 0U)) {
        return GPUI_SYMBOL_INVALID;
    }
    if (len >= INTERN_STRING_LIMIT) {
        return GPUI_SYMBOL_INVALID;
    }
    /* Existing symbols remain available even if the next growth fails. */
    uint64_t h = gpui_hash_bytes(str != nullptr ? str : "", len);
    size_t mask = interner->bucket_cap - 1U;
    size_t pos = (size_t)h & mask;
    while (interner->buckets[pos] != 0U) {
        uint32_t sym = interner->buckets[pos];
        const intern_entry_t *e = &interner->entries[sym];
        if (e->hash == h && e->len == len && (len == 0U || memcmp(e->ptr, str, len) == 0)) {
            return sym;
        }
        pos = (pos + 1U) & mask;
    }

    if (interner->entry_count >= (size_t)(UINT32_MAX - 2U)) {
        return GPUI_SYMBOL_INVALID;
    }
    if ((interner->entry_count + 2ULL) * 10ULL >= interner->bucket_cap * 7ULL) {
        size_t nc = 0U;
        if (gpui_ckd_mul_size(&nc, interner->bucket_cap, 2U) || !intern_rehash(interner, nc)) {
            return GPUI_SYMBOL_INVALID;
        }
        mask = nc - 1U;
        pos = (size_t)h & mask;
        while (interner->buckets[pos] != 0U) {
            pos = (pos + 1U) & mask;
        }
    }
    if (interner->entry_count + 2U >= interner->entry_cap) {
        size_t new_cap = 0U;
        size_t new_bytes = 0U;
        if (gpui_ckd_mul_size(&new_cap, interner->entry_cap, 2U) ||
            gpui_ckd_mul_size(&new_bytes, new_cap, sizeof(intern_entry_t))) {
            return GPUI_SYMBOL_INVALID;
        }
        intern_entry_t *ne = (intern_entry_t *)interner->backing.realloc(
            interner->backing.ctx,
            interner->entries,
            interner->entry_cap * sizeof(intern_entry_t),
            new_bytes,
            alignof(intern_entry_t));
        if (ne == nullptr) {
            return GPUI_SYMBOL_INVALID;
        }
        interner->entries = ne;
        interner->entry_cap = new_cap;
    }

    char *copy = intern_copy(interner, str, len);
    if (copy == nullptr) {
        return GPUI_SYMBOL_INVALID;
    }
    uint32_t new_sym = (uint32_t)(++interner->entry_count);
    interner->entries[new_sym].ptr = copy;
    interner->entries[new_sym].len = len;
    interner->entries[new_sym].hash = h;
    interner->buckets[pos] = new_sym;
    return new_sym;
}

const char *gpui_intern_resolve(const gpui_interner_t *interner, gpui_symbol_t sym, size_t *out_len) {
    if (interner == nullptr || sym == GPUI_SYMBOL_INVALID || (size_t)sym > interner->entry_count) {
        if (out_len != nullptr) {
            *out_len = 0U;
        }
        return nullptr;
    }
    const intern_entry_t *e = &interner->entries[sym];
    if (out_len != nullptr) {
        *out_len = e->len;
    }
    return e->ptr;
}

size_t gpui_interner_count(const gpui_interner_t *interner) {
    return interner != nullptr ? interner->entry_count : 0U;
}
