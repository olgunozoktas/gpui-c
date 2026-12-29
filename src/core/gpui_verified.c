/*
 * Formally Verified Core Arithmetic & Boundary Kernels for GPUI-C
 * Verified with AnTT Polyglot v2.0.0 (@antt contracts, zero-axiom kernel proofs)
 * and CBMC bounded model checking.
 */
#include <stdint.h>

int32_t gpui_verified_clamp_i32(int32_t x, int32_t lo, int32_t hi);
uint32_t gpui_verified_ring_next(uint32_t idx, uint32_t cap);
uint32_t gpui_verified_align_up_64(uint32_t offset);
uint32_t gpui_verified_fb_bytes(uint32_t width, uint32_t height);
uint32_t gpui_verified_tile_count(uint32_t dim);
uint32_t gpui_verified_binding_next_gen(uint32_t gen);
uint32_t gpui_verified_binding_matches(uint32_t slot, uint32_t max_slots, uint32_t gen, uint32_t live_gen, uint32_t active);
int32_t gpui_verified_span_in_bounds(uint32_t offset, uint32_t len, uint32_t total_bytes);

/* @antt requires: lo <= hi && lo >= -1000000 && hi <= 1000000 && x >= -1000000 && x <= 1000000 */
/* @antt ensures: result >= lo && result <= hi */
int32_t gpui_verified_clamp_i32(int32_t x, int32_t lo, int32_t hi) {
    if (x < lo) {
        return lo;
    }
    if (x > hi) {
        return hi;
    }
    return x;
}

/* @antt requires: cap >= 1 && cap <= 65536 && idx < cap */
/* @antt ensures: result < cap */
uint32_t gpui_verified_ring_next(uint32_t idx, uint32_t cap) {
    if (idx + 1 >= cap) {
        return 0;
    }
    return idx + 1;
}

/* @antt requires: offset <= 100000000 */
/* @antt ensures: result >= offset && result <= offset + 63 */
uint32_t gpui_verified_align_up_64(uint32_t offset) {
    if ((offset % 64) == 0) {
        return offset;
    }
    return offset + (64 - (offset % 64));
}

/* @antt requires: width >= 1 && width <= 8192 && height >= 1 && height <= 8192 */
/* @antt ensures: result >= 4 && result <= 268435456 */
uint32_t gpui_verified_fb_bytes(uint32_t width, uint32_t height) {
    return width * height * 4;
}

/* @antt requires: dim >= 1 && dim <= 8192 */
/* @antt ensures: result >= 1 && result <= 128 */
uint32_t gpui_verified_tile_count(uint32_t dim) {
    return (dim + 63) / 64;
}

/* @antt requires: gen >= 1 && gen <= 1000000 */
/* @antt ensures: result >= 2 && result <= 1000001 */
uint32_t gpui_verified_binding_next_gen(uint32_t gen) {
    return gen + 1;
}

/* @antt requires: max_slots >= 1 && max_slots <= 65536 && gen <= 1000000 && live_gen <= 1000000 && active <= 1 */
/* @antt ensures: result <= 1 */
uint32_t gpui_verified_binding_matches(uint32_t slot, uint32_t max_slots, uint32_t gen, uint32_t live_gen, uint32_t active) {
    if (active == 0) {
        return 0;
    }
    if (slot >= max_slots) {
        return 0;
    }
    if (gen == 0) {
        return 0;
    }
    if (gen != live_gen) {
        return 0;
    }
    return 1;
}

/* @antt requires: offset <= 134217728 && len <= 134217728 && total_bytes <= 268435456 */
/* @antt ensures: result >= 0 && result <= 1 */
int32_t gpui_verified_span_in_bounds(uint32_t offset, uint32_t len, uint32_t total_bytes) {
    if (offset > total_bytes) {
        return 0;
    }
    if (len > total_bytes - offset) {
        return 0;
    }
    return 1;
}
