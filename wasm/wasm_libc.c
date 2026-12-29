/*
 * Zero-Dependency Freestanding C23 Runtime for GPUI-C WebAssembly (wasm32)
 * Compiles with clang --target=wasm32 -nostdlib (NO Node.js, NO Emscripten, NO external libs)
 */
#include <stdarg.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "math.h"
#include "stdio.h"
#include "stdlib.h"
#include "string.h"

extern unsigned char __heap_base;

/* =========================================================================
 * Free-List + Bump Linear-Memory Allocator (supports arbitrary power-of-2 align)
 * ========================================================================= */
typedef struct wasm_block_hdr {
    size_t size;
    struct wasm_block_hdr *next;
    uint32_t magic;
    uint32_t pad; /* Allocated: bytes before header. Free: zero. */
} wasm_block_hdr_t;

static_assert(sizeof(wasm_block_hdr_t) == 16U);

#define WASM_ALLOC_MAGIC 0x47505549U
#define WASM_FREED_MAGIC 0xDEAD4652U

static uintptr_t g_heap_cur = 0U;
static uintptr_t g_heap_end = 0U;
static wasm_block_hdr_t *g_free_list = nullptr;

static void heap_init(void) {
    if (g_heap_cur == 0U) {
        g_heap_cur = ((uintptr_t)&__heap_base + 63U) & ~(uintptr_t)63U;
        g_heap_end = (uintptr_t)__builtin_wasm_memory_size(0) * 65536U;
    }
}

static bool heap_ensure(uintptr_t need_end) {
    if (need_end <= g_heap_end) {
        return true;
    }
    uintptr_t delta = need_end - g_heap_end;
    if (delta > UINTPTR_MAX - 65535U) {
        return false;
    }
    size_t pages = (size_t)((delta + 65535U) / 65536U);
    /* Amortize growth, but do not reject a fitting allocation near the cap. */
    size_t prev = __builtin_wasm_memory_grow(0, pages < 16U ? 16U : pages);
    if (prev == (size_t)-1 && (pages >= 16U || __builtin_wasm_memory_grow(0, pages) == (size_t)-1)) {
        return false;
    }
    g_heap_end = (uintptr_t)__builtin_wasm_memory_size(0) * 65536U;
    return need_end <= g_heap_end;
}

void *aligned_alloc(size_t alignment, size_t size) {
    heap_init();
    if (alignment < 16U) {
        alignment = 16U;
    }
    if ((alignment & (alignment - 1U)) != 0U || alignment > 65536U) {
        return nullptr;
    }
    if (size == 0U) {
        size = 16U;
    }
    if (size > SIZE_MAX - 15U) {
        return nullptr;
    }
    /* Round size up to multiple of 16 */
    size_t req = (size + 15U) & ~(size_t)15U;

    /* Free extents are address ordered. Align inside a hole, retaining the
     * prefix with the allocation so free can recover every byte. Payloads
     * never move. All extents are multiples of 16 within the wasm32 cap. */
    for (wasm_block_hdr_t **link = &g_free_list; *link; link = &(*link)->next) {
        wasm_block_hdr_t *hole = *link;
        uintptr_t start = (uintptr_t)(hole + 1);
        size_t pad = (0U - start) & (alignment - 1U);
        if (hole->size < req || hole->size - req < pad) continue;
        size_t rest = hole->size - req - pad;
        wasm_block_hdr_t *next = hole->next;
        uintptr_t payload = start + pad;
        if (rest >= sizeof(*hole) + 16U) {
            wasm_block_hdr_t *tail = (wasm_block_hdr_t *)(payload + req);
            *tail = (wasm_block_hdr_t){.size = rest - sizeof(*tail), .next = next,
                                       .magic = WASM_FREED_MAGIC};
            next = tail;
        } else {
            req += rest;
        }
        *link = next;
        wasm_block_hdr_t *hdr = (wasm_block_hdr_t *)(payload - sizeof(*hdr));
        *hdr = (wasm_block_hdr_t){.size = req, .magic = WASM_ALLOC_MAGIC, .pad = pad};
        return (void *)payload;
    }

    /* Bump allocate with checked overflow guards */
    if (g_heap_cur > UINTPTR_MAX - sizeof(wasm_block_hdr_t)) {
        return nullptr;
    }
    uintptr_t raw = g_heap_cur + sizeof(wasm_block_hdr_t);
    if (raw > UINTPTR_MAX - (alignment - 1U)) {
        return nullptr;
    }
    uintptr_t aligned = (raw + (alignment - 1U)) & ~(uintptr_t)(alignment - 1U);
    if (aligned < raw || req > UINTPTR_MAX - aligned) {
        return nullptr;
    }
    uintptr_t next_cur = aligned + req;
    if (!heap_ensure(next_cur)) {
        return nullptr;
    }
    wasm_block_hdr_t *hdr = (wasm_block_hdr_t *)(aligned - sizeof(wasm_block_hdr_t));
    hdr->size = req;
    hdr->next = nullptr;
    hdr->magic = WASM_ALLOC_MAGIC;
    hdr->pad = aligned - raw;
    g_heap_cur = next_cur;
    return (void *)aligned;
}

void *malloc(size_t size) {
    return aligned_alloc(16U, size);
}

void *calloc(size_t nmemb, size_t size) {
    if (nmemb != 0U && size > SIZE_MAX / nmemb) {
        return nullptr;
    }
    size_t total = nmemb * size;
    void *p = malloc(total);
    if (p != nullptr) {
        memset(p, 0, total);
    }
    return p;
}

void free(void *ptr) {
    if (ptr == nullptr) {
        return;
    }
    wasm_block_hdr_t *hdr = ((wasm_block_hdr_t *)ptr) - 1;
    if (hdr->magic != WASM_ALLOC_MAGIC) {
        return; /* Rejects double-free and invalid pointers without cycling g_free_list */
    }
    uintptr_t begin = (uintptr_t)hdr - hdr->pad;
    uintptr_t end = (uintptr_t)ptr + hdr->size;
    hdr->magic = WASM_FREED_MAGIC;

    /* Only the immediate neighbors can be contiguous. A released suffix
     * returns to the bump range without shrinking the JS memory buffer. */
    wasm_block_hdr_t **link = &g_free_list;
    while (*link && (uintptr_t)(*link + 1) + (*link)->size < begin)
        link = &(*link)->next;
    wasm_block_hdr_t *next = *link;
    if (next && (uintptr_t)next < begin) {
        begin = (uintptr_t)next;
        next = next->next;
    }
    if (next && (uintptr_t)next == end) {
        end += sizeof(*next) + next->size;
        next = next->next;
    }
    if (end == g_heap_cur) {
        g_heap_cur = begin;
        *link = next;
    } else {
        wasm_block_hdr_t *hole = (wasm_block_hdr_t *)begin;
        *hole = (wasm_block_hdr_t){.size = end - begin - sizeof(*hole),
                                   .next = next, .magic = WASM_FREED_MAGIC};
        *link = hole;
    }
}

void *realloc(void *ptr, size_t size) {
    if (ptr == nullptr) {
        return malloc(size);
    }
    if (size == 0U) {
        free(ptr);
        return nullptr;
    }
    wasm_block_hdr_t *hdr = ((wasm_block_hdr_t *)ptr) - 1;
    if (hdr->magic != WASM_ALLOC_MAGIC) {
        return nullptr;
    }
    if (hdr->size >= size) {
        return ptr;
    }
    void *fresh = malloc(size);
    if (fresh == nullptr) {
        return nullptr;
    }
    memcpy(fresh, ptr, hdr->size);
    free(ptr);
    return fresh;
}

const char *getenv(const char *name) {
    (void)name;
    return nullptr;
}

/* =========================================================================
 * String & Memory Primitives
 * ========================================================================= */
void *memcpy(void *restrict dst, const void *restrict src, size_t n) {
#ifdef __wasm_bulk_memory__
    return __builtin_memcpy(dst, src, n);
#else
    uint8_t *d = (uint8_t *)dst;
    const uint8_t *s = (const uint8_t *)src;
    for (size_t i = 0U; i < n; ++i) {
        d[i] = s[i];
    }
    return dst;
#endif
}

void *memmove(void *dst, const void *src, size_t n) {
#ifdef __wasm_bulk_memory__
    return __builtin_memmove(dst, src, n);
#else
    uint8_t *d = (uint8_t *)dst;
    const uint8_t *s = (const uint8_t *)src;
    if (d == s || n == 0U) {
        return dst;
    }
    if (d < s) {
        for (size_t i = 0U; i < n; ++i) {
            d[i] = s[i];
        }
    } else {
        for (size_t i = n; i > 0U; --i) {
            d[i - 1U] = s[i - 1U];
        }
    }
    return dst;
#endif
}

void *memset(void *dst, int c, size_t n) {
#ifdef __wasm_bulk_memory__
    return __builtin_memset(dst, c, n);
#else
    uint8_t *d = (uint8_t *)dst;
    uint8_t v = (uint8_t)c;
    for (size_t i = 0U; i < n; ++i) {
        d[i] = v;
    }
    return dst;
#endif
}

int memcmp(const void *a, const void *b, size_t n) {
    const uint8_t *pa = (const uint8_t *)a;
    const uint8_t *pb = (const uint8_t *)b;
    for (size_t i = 0U; i < n; ++i) {
        if (pa[i] != pb[i]) {
            return (int)pa[i] - (int)pb[i];
        }
    }
    return 0;
}

void *memchr(const void *s, int c, size_t n) {
    const uint8_t *p = (const uint8_t *)s;
    uint8_t target = (uint8_t)c;
    for (size_t i = 0U; i < n; ++i) {
        if (p[i] == target) {
            return (void *)(uintptr_t)(p + i);
        }
    }
    return nullptr;
}

size_t strlen(const char *s) {
    size_t len = 0U;
    while (s[len] != '\0') {
        len += 1U;
    }
    return len;
}

int strcmp(const char *a, const char *b) {
    while (*a != '\0' && *a == *b) {
        a++;
        b++;
    }
    return (int)(uint8_t)*a - (int)(uint8_t)*b;
}

int strncmp(const char *a, const char *b, size_t n) {
    for (size_t i = 0U; i < n; ++i) {
        if (a[i] != b[i] || a[i] == '\0') {
            return (int)(uint8_t)a[i] - (int)(uint8_t)b[i];
        }
    }
    return 0;
}

/* =========================================================================
 * Minimal powf for exponential easing (GPUI_EASE_OUT_EXPO)
 * ========================================================================= */
float exp2f(float p) {
    if (p < -126.0f) { return 0.0f; }
    if (p > 127.0f) { return 3.4e38f; }
    int32_t ip = (int32_t)floorf(p);
    float fp = p - (float)ip;
    float f = 1.0f + fp * (0.69314718f + fp * (0.24022651f + fp * (0.05550411f + fp * 0.00961813f)));
    uint32_t scale_bits = (uint32_t)(ip + 127) << 23U;
    float scale = 1.0f;
    memcpy(&scale, &scale_bits, sizeof(scale));
    return scale * f;
}

float powf(float base, float exp) {
    if (exp == 0.0f) { return 1.0f; }
    if (base <= 0.0f) { return 0.0f; }
    uint32_t bits = 0U;
    memcpy(&bits, &base, sizeof(bits));
    int32_t e = (int32_t)((bits >> 23U) & 0xFFU) - 127;
    uint32_t mbits = (bits & 0x007FFFFFU) | 0x3F800000U;
    float m = 1.0f;
    memcpy(&m, &mbits, sizeof(m));
    float y = (m - 1.0f) / (m + 1.0f);
    float y2 = y * y;
    float ln_m = 2.0f * y * (1.0f + y2 * (0.33333334f + y2 * (0.2f + y2 * 0.14285715f)));
    float log2_base = (float)e + ln_m * 1.44269504f;
    return exp2f(exp * log2_base);
}

/* =========================================================================
 * Compact Bounds-Checked snprintf (%s, %d, %u, %zu, %llu, %03zu, %.1f, %.2f)
 * ========================================================================= */
static void put_ch(char *buf, size_t size, size_t *pos, char c) {
    if (*pos + 1U < size) {
        buf[*pos] = c;
    }
    *pos += 1U;
}

static void put_u64(char *buf, size_t size, size_t *pos, uint64_t v, int width, char pad) {
    char tmp[24];
    int n = 0;
    do {
        tmp[n++] = (char)('0' + (v % 10U));
        v /= 10U;
    } while (v > 0U);
    while (n < width) {
        put_ch(buf, size, pos, pad);
        width -= 1;
    }
    while (n > 0) {
        put_ch(buf, size, pos, tmp[--n]);
    }
}

int snprintf(char *restrict buf, size_t size, const char *restrict fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    size_t pos = 0U;
    for (const char *p = fmt; *p != '\0'; ++p) {
        if (*p != '%') {
            put_ch(buf, size, &pos, *p);
            continue;
        }
        ++p;
        if (*p == '\0') {
            break;
        }
        if (*p == '%') {
            put_ch(buf, size, &pos, '%');
            continue;
        }
        char pad = ' ';
        int width = 0;
        int prec = -1;
        if (*p == '0') {
            pad = '0';
            ++p;
        }
        while (*p >= '0' && *p <= '9') {
            width = width * 10 + (*p - '0');
            ++p;
        }
        if (*p == '.') {
            ++p;
            prec = 0;
            while (*p >= '0' && *p <= '9') {
                prec = prec * 10 + (*p - '0');
                ++p;
            }
        }
        bool is_z = false;
        int lcount = 0;
        if (*p == 'z') {
            is_z = true;
            ++p;
        } else {
            while (*p == 'l') {
                lcount += 1;
                ++p;
            }
        }
        if (*p == 's') {
            const char *s = va_arg(ap, const char *);
            if (s == nullptr) { s = "(null)"; }
            while (*s != '\0') {
                put_ch(buf, size, &pos, *s++);
            }
        } else if (*p == 'u') {
            uint64_t v = is_z ? (uint64_t)va_arg(ap, size_t)
                              : (lcount >= 2 ? va_arg(ap, unsigned long long)
                                             : (lcount == 1 ? (uint64_t)va_arg(ap, unsigned long)
                                                            : (uint64_t)va_arg(ap, unsigned int)));
            put_u64(buf, size, &pos, v, width, pad);
        } else if (*p == 'd' || *p == 'i') {
            int64_t v = lcount >= 2 ? va_arg(ap, long long)
                                    : (lcount == 1 ? (int64_t)va_arg(ap, long)
                                                   : (int64_t)va_arg(ap, int));
            if (v < 0) {
                put_ch(buf, size, &pos, '-');
                put_u64(buf, size, &pos, (uint64_t)(-(v + 1)) + 1ULL, width > 0 ? width - 1 : 0, pad);
            } else {
                put_u64(buf, size, &pos, (uint64_t)v, width, pad);
            }
        } else if (*p == 'x' || *p == 'X') {
            uint64_t v = is_z ? (uint64_t)va_arg(ap, size_t)
                              : (lcount >= 2 ? va_arg(ap, unsigned long long)
                                             : (lcount == 1 ? (uint64_t)va_arg(ap, unsigned long)
                                                            : (uint64_t)va_arg(ap, unsigned int)));
            const char *hex = (*p == 'X') ? "0123456789ABCDEF" : "0123456789abcdef";
            char tmp[20];
            int n = 0;
            do {
                tmp[n++] = hex[v & 0xFU];
                v >>= 4U;
            } while (v > 0U);
            while (n < width) {
                put_ch(buf, size, &pos, pad);
                width -= 1;
            }
            while (n > 0) {
                put_ch(buf, size, &pos, tmp[--n]);
            }
        } else if (*p == 'f') {
            double v = va_arg(ap, double);
            if (!isfinite(v)) {
                const char *ns = "NaN";
                while (*ns != '\0') { put_ch(buf, size, &pos, *ns++); }
            } else {
                if (v < 0.0) {
                    put_ch(buf, size, &pos, '-');
                    v = -v;
                }
                int dp = prec >= 0 ? prec : 2;
                if (dp > 4) { dp = 4; }
                uint64_t mult = 1U;
                for (int i = 0; i < dp; ++i) { mult *= 10U; }
                uint64_t scaled = (uint64_t)(v * (double)mult + 0.5);
                put_u64(buf, size, &pos, scaled / mult, 0, ' ');
                if (dp > 0) {
                    put_ch(buf, size, &pos, '.');
                    put_u64(buf, size, &pos, scaled % mult, dp, '0');
                }
            }
        }
    }
    if (size > 0U) {
        buf[pos < size ? pos : size - 1U] = '\0';
    }
    va_end(ap);
    return (int)pos;
}

FILE *fopen(const char *path, const char *mode) {
    (void)path;
    (void)mode;
    return nullptr;
}

int fclose(FILE *fp) {
    (void)fp;
    return 0;
}

size_t fwrite(const void *ptr, size_t size, size_t nmemb, FILE *fp) {
    (void)ptr;
    (void)size;
    (void)nmemb;
    (void)fp;
    return 0U;
}

int fprintf(FILE *fp, const char *fmt, ...) {
    (void)fp;
    (void)fmt;
    return 0;
}
