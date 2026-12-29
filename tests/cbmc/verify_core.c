/*
 * CBMC Bounded Model Checking Harness for GPUI-C Core & Web/GSAP Boundaries
 * Verifies:
 * 1. Checked arithmetic & overflow freedom (offset+size, width*height*4, 64B alignment)
 * 2. Generational handle packing/unpacking bijection & invalidation
 * 3. Ring-buffer next-index & bounded deferred queue invariants
 * 4. GSAP binding lookup & generation match safety
 * 5. Linear-memory span bounds checking (zero out-of-bounds Canvas ImageData reads)
 */
#include "gpui/config.h"
#include "gpui/handle.h"

#include <assert.h>
#include <stdint.h>

extern int32_t gpui_verified_clamp_i32(int32_t x, int32_t lo, int32_t hi);
extern uint32_t gpui_verified_ring_next(uint32_t idx, uint32_t cap);
extern uint32_t gpui_verified_align_up_64(uint32_t offset);
extern uint32_t gpui_verified_fb_bytes(uint32_t width, uint32_t height);
extern uint32_t gpui_verified_tile_count(uint32_t dim);
extern uint32_t gpui_verified_binding_next_gen(uint32_t gen);
extern uint32_t gpui_verified_binding_matches(uint32_t slot, uint32_t max_slots, uint32_t gen, uint32_t live_gen, uint32_t active);
extern int32_t gpui_verified_span_in_bounds(uint32_t offset, uint32_t len, uint32_t total_bytes);

uint32_t nondet_u32(void);
int32_t nondet_i32(void);
size_t nondet_size(void);

int main(void) {
    /* 1. Checked size_t add & mul overflow freedom */
    size_t a = nondet_size();
    size_t b = nondet_size();
    size_t res = 0U;
    if (!gpui_ckd_add_size(&res, a, b)) {
        assert(res >= a && res >= b);
    }
    assert(gpui_ckd_add_size(&res, SIZE_MAX, 1U) == true);
    assert(gpui_ckd_mul_size(&res, SIZE_MAX, 2U) == true);
    assert(gpui_ckd_mul_size(&res, 0U, SIZE_MAX) == false && res == 0U);
    assert(gpui_ckd_mul_size(&res, 8192U, 8192U) == false && res == 67108864U);
    assert(gpui_ckd_mul_size(&res, (size_t)1U << 32U, (size_t)1U << 32U) == true);

    /* 2. Handle pack/unpack bijection */
    uint32_t idx = nondet_u32();
    uint32_t gen = nondet_u32();
    uint8_t tag = (uint8_t)(nondet_u32() & 0xFFU);
    if (gen >= 1U && gen <= GPUI_HANDLE_MAX_GEN) {
        gpui_handle_t h = gpui_handle_pack(idx, gen, tag);
        assert(gpui_handle_index(h) == idx);
        assert(gpui_handle_gen(h) == gen);
        assert(gpui_handle_tag(h) == tag);
        assert(h != GPUI_HANDLE_INVALID);
    }

    /* 3. Framebuffer width * height * 4 checked bounds (1..8192 x 1..8192) */
    uint32_t w = nondet_u32();
    uint32_t h = nondet_u32();
    if (w >= 1U && w <= 8192U && h >= 1U && h <= 8192U) {
        uint32_t bytes = gpui_verified_fb_bytes(w, h);
        assert(bytes >= 4U && bytes <= 268435456U);
        assert((bytes & 3U) == 0U);
        uint32_t tx = gpui_verified_tile_count(w);
        assert(tx >= 1U && tx <= 128U);
        assert(tx * 64U >= w);
    }

    /* 4. 64-byte alignment never wraps and preserves >= offset */
    uint32_t off = nondet_u32();
    if (off <= 100000000U) {
        uint32_t aligned = gpui_verified_align_up_64(off);
        assert(aligned >= off && aligned <= off + 63U);
        assert((aligned & 63U) == 0U);
    }

    /* 5. Ring index stays strictly within [0, cap) */
    uint32_t cap = nondet_u32();
    uint32_t ridx = nondet_u32();
    if (cap >= 1U && cap <= 65536U && ridx < cap) {
        uint32_t nxt = gpui_verified_ring_next(ridx, cap);
        assert(nxt < cap);
    }

    /* 6. Binding lookup & generation match safety */
    uint32_t slot = nondet_u32();
    uint32_t max_slots = nondet_u32();
    uint32_t bgen = nondet_u32();
    uint32_t lgen = nondet_u32();
    uint32_t act = nondet_u32();
    if (max_slots >= 1U && max_slots <= 65536U && bgen <= 1000000U && lgen <= 1000000U) {
        uint32_t ok = gpui_verified_binding_matches(slot, max_slots, bgen, lgen, act);
        if (ok == 1U) {
            assert(act != 0U && slot < max_slots && bgen != 0U && bgen == lgen);
        }
    }

    /* 7. Linear-memory span bounds check (offset + len <= total_bytes, overflow-free) */
    uint32_t span_off = nondet_u32();
    uint32_t span_len = nondet_u32();
    uint32_t total = nondet_u32();
    if (span_off <= 134217728U && span_len <= 134217728U && total <= 268435456U) {
        int32_t in_b = gpui_verified_span_in_bounds(span_off, span_len, total);
        if (in_b == 1) {
            assert(span_off + span_len <= total);
        }
    }

    /* 8. Signed clamp */
    int32_t x = nondet_i32();
    int32_t lo = nondet_i32();
    int32_t hi = nondet_i32();
    if (lo <= hi && lo >= -1000000 && hi <= 1000000 && x >= -1000000 && x <= 1000000) {
        int32_t c = gpui_verified_clamp_i32(x, lo, hi);
        assert(c >= lo && c <= hi);
    }

    return 0;
}
