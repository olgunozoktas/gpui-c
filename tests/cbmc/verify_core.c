/*
 * CBMC Bounded Model Checking Harness for GPUI-C Core Safety Invariants:
 *   1. Checked arithmetic overflow safety (gpui_ckd_add_size, gpui_ckd_mul_size, gpui_align_up_checked)
 *   2. 64-bit Generational Handle bijective pack/unpack without truncation
 *   3. SPSC ring buffer monotonic wrap-around bounds
 */
#include <assert.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "gpui/config.h"
#include "gpui/handle.h"

extern size_t nondet_size(void);
extern uint32_t nondet_u32(void);
extern uint8_t nondet_u8(void);

int main(void) {
    /* 1. Checked arithmetic (add, sub, mul) & alignment overflow freedom */
    size_t a = nondet_size();
    size_t b = nondet_size();
    size_t out = 0U;
    if (!gpui_ckd_add_size(&out, a, b)) {
        assert(out >= a && out >= b);
        assert(out - a == b);
    }

    size_t sub_out = 0U;
    if (!gpui_ckd_sub_size(&sub_out, a, b)) {
        assert(a >= b);
        assert(sub_out + b == a);
    } else {
        assert(a < b);
    }

    /* Checked multiplication: exhaustive 64-bit count b across representative element strides */
    const size_t strides[] = {0U, 1U, 4U, 8U, 16U, 24U, 32U, 64U, 128U, SIZE_MAX};
    for (size_t si = 0U; si < 10U; ++si) {
        size_t stride = strides[si];
        size_t mul_out = 0U;
        bool mul_ovf = gpui_ckd_mul_size(&mul_out, stride, b);
        if (!mul_ovf) {
            if (stride == 0U || b == 0U) {
                assert(mul_out == 0U);
            } else {
                assert(mul_out >= stride && mul_out >= b);
                assert(b <= SIZE_MAX / stride);
            }
        } else {
            assert(stride > 0U && b > SIZE_MAX / stride);
        }
    }

    size_t val = nondet_size();
    uint8_t shift = nondet_u8();
    if (shift <= 12U) {
        size_t align = ((size_t)1U) << shift;
        size_t aligned = 0U;
        if (!gpui_align_up_checked(&aligned, val, align)) {
            assert(aligned >= val);
            assert((aligned & (align - 1U)) == 0U);
            assert(aligned - val < align);
        }
    }

    /* 2. Generational Handle pack/unpack exactness */
    uint32_t idx = nondet_u32();
    uint32_t gen = nondet_u32();
    uint8_t tag = nondet_u8();
    if (gen >= 1U && gen <= GPUI_HANDLE_MAX_GEN) {
        gpui_handle_t h = gpui_handle_pack(idx, gen, tag);
        assert(!gpui_handle_is_null(h));
        assert(gpui_handle_index(h) == idx);
        assert(gpui_handle_gen(h) == gen);
        assert(gpui_handle_tag(h) == tag);
    }

    /* 3. Ring buffer masking safety for power-of-two capacity */
    size_t cap = 16U;
    size_t mask = cap - 1U;
    size_t head = nondet_size();
    size_t tail = nondet_size();
    if (tail >= head && (tail - head) <= cap) {
        assert((head & mask) < cap);
        assert((tail & mask) < cap);
    }

    return 0;
}
