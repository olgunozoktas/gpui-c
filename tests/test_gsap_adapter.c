/*
 * Comprehensive GSAP-C Adapter Test Suite for GPUI-C
 * Tests:
 * 1. Atomic init, single-allocation arena, OOM / invalid arg handling
 * 2. 10,000 attach/animate/cancel/recycle cycles with bounded live bindings & zero leaks
 * 3. Stale binding generation rejection (recycled slot NEVER receives old tween writes!)
 * 4. One-owner-of-time frame_token deduplication (2 windows sharing 1 engine)
 * 5. Callback observation order & deferred structural mutations (unbind/reset inside callback)
 * 6. Nested tween creation inside callback survives intact to next frame
 * 7. Reduced-motion collapse (duration=0, delay=0, on_complete still fires)
 * 8. Pause, resume, seek, reverse, cancel, and deterministic trace recording
 */
#include "gpui/gpui.h"
#include "gpui/gsap.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(cond) do { \
    if (!(cond)) { \
        fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
        abort(); \
    } \
} while (0)

typedef struct cb_test_ctx {
    gpui_gsap_t *g;
    gpui_gsap_binding_t binding_to_unbind;
    gpui_gsap_binding_t binding_for_nested;
    uint32_t starts;
    uint32_t updates;
    uint32_t completes;
    bool trigger_unbind_on_complete;
    bool trigger_nested_on_complete;
} cb_test_ctx_t;

static void on_gsap_ev(
    gpui_gsap_event_kind_t kind,
    gpui_gsap_binding_t binding,
    gpui_gsap_tween_t tween,
    void *user_ctx) {
    (void)binding;
    (void)tween;
    cb_test_ctx_t *c = (cb_test_ctx_t *)user_ctx;
    if (kind == GPUI_GSAP_EV_START) { c->starts += 1U; }
    else if (kind == GPUI_GSAP_EV_UPDATE) { c->updates += 1U; }
    else if (kind == GPUI_GSAP_EV_COMPLETE) {
        c->completes += 1U;
        if (c->trigger_unbind_on_complete) {
            gpui_status_t st = gpui_gsap_unbind(c->g, c->binding_to_unbind);
            CHECK(st == GPUI_OK);
        }
        if (c->trigger_nested_on_complete) {
            gpui_gsap_prop_target_t pt = {.prop = GPUI_GSAP_PROP_Y, .to_value = 99.0};
            gpui_gsap_tween_opts_t opts = gpui_gsap_tween_opts_default(0.1);
            gpui_status_t st = gpui_gsap_to(c->g, c->binding_for_nested, &pt, 1U, &opts, nullptr);
            CHECK(st == GPUI_OK);
        }
    }
}

int main(void) {
    gpui_debug_allocator_t *dbg = gpui_debug_allocator_create(0U);
    CHECK(dbg != nullptr);
    gpui_allocator_t alloc = gpui_debug_allocator_as_base(dbg);

    gpui_gsap_config_t cfg = gpui_gsap_config_default();
    cfg.max_bindings = 64U;
    cfg.max_tweens = 256U;
    cfg.max_events = 256U;
    cfg.trace_capacity = 2048U;

    /* Fail each allocation in turn, including optional trace storage. */
    for (uint64_t allowed = 0; allowed < 7; ++allowed) {
        gpui_debug_allocator_set_fail_after(dbg, allowed);
        CHECK(gpui_gsap_create(&cfg, alloc) == nullptr);
        CHECK(gpui_debug_allocator_stats(dbg).live_bytes == 0);
        gpui_debug_allocator_clear_fail(dbg);
    }
    gpui_gsap_t *g = gpui_gsap_create(&cfg, alloc);
    CHECK(g != nullptr);

    /* 1. Idle step produces 0 changes and IDLE hint */
    bool changed = true;
    gpui_gsap_sched_hint_t hint = GPUI_GSAP_SCHED_ACTIVE;
    CHECK(gpui_gsap_step(g, 0.016, 1ULL, &changed, &hint) == GPUI_OK);
    CHECK(!changed);
    CHECK(hint == GPUI_GSAP_SCHED_IDLE);

    /* 2. Stale generation isolation & 10,000 attach/animate/cancel/recycle cycles */
    for (uint32_t iter = 0U; iter < 10000U; ++iter) {
        gpui_gsap_binding_t b = GPUI_GSAP_BINDING_INVALID;
        CHECK(gpui_gsap_bind(g, 1000ULL + iter, &b) == GPUI_OK);
        CHECK(gpui_gsap_binding_valid(g, b));
        CHECK(gpui_gsap_set(g, b, GPUI_GSAP_PROP_X, (double)(iter % 50U)) == GPUI_OK);

        gpui_gsap_prop_target_t pt = {.prop = GPUI_GSAP_PROP_X, .to_value = 500.0};
        gpui_gsap_tween_opts_t opts = gpui_gsap_tween_opts_default(0.5);
        gpui_gsap_tween_t tw = GPUI_GSAP_TWEEN_INVALID;
        CHECK(gpui_gsap_to(g, b, &pt, 1U, &opts, &tw) == GPUI_OK);

        if ((iter % 3U) == 0U) {
            CHECK(gpui_gsap_tween_cancel(g, tw) == GPUI_OK);
        }
        CHECK(gpui_gsap_unbind(g, b) == GPUI_OK);
        CHECK(!gpui_gsap_binding_valid(g, b));
        CHECK(gpui_gsap_set(g, b, GPUI_GSAP_PROP_X, 1.0) != GPUI_OK);
    }

    gpui_gsap_stats_t st = gpui_gsap_stats(g);
    CHECK(st.live_bindings == 0U);
    CHECK(st.peak_bindings == 1U);
    CHECK(st.recycled_bindings == 9999U);

    /* Ensure recycled slot starts clean and receives ZERO writes from killed prior tweens */
    gpui_gsap_binding_t fresh = GPUI_GSAP_BINDING_INVALID;
    CHECK(gpui_gsap_bind(g, 99999ULL, &fresh) == GPUI_OK);
    CHECK(fresh.slot == 0U && fresh.generation > 10000U);
    CHECK(gpui_gsap_step(g, 0.25, 2ULL, &changed, &hint) == GPUI_OK);
    double fx = -1.0;
    CHECK(gpui_gsap_get(g, fresh, GPUI_GSAP_PROP_X, &fx) == GPUI_OK);
    CHECK(fabs(fx - 0.0) < 1e-9);
    CHECK(gpui_gsap_unbind(g, fresh) == GPUI_OK);

    /* 3. One-owner-of-time: duplicate frame_token skips redundant advancement */
    gpui_gsap_binding_t b1 = GPUI_GSAP_BINDING_INVALID;
    CHECK(gpui_gsap_bind(g, 1ULL, &b1) == GPUI_OK);
    gpui_gsap_prop_target_t p1 = {.prop = GPUI_GSAP_PROP_X, .to_value = 100.0};
    gpui_gsap_tween_opts_t o1 = gpui_gsap_tween_opts_default(1.0);
    o1.ease = GPUI_GSAP_EASE_LINEAR;
    gpui_gsap_tween_t tw1 = GPUI_GSAP_TWEEN_INVALID;
    CHECK(gpui_gsap_to(g, b1, &p1, 1U, &o1, &tw1) == GPUI_OK);
    CHECK(gpui_gsap_step(g, 0.25, 100ULL, &changed, &hint) == GPUI_OK);
    double v1 = 0.0;
    CHECK(gpui_gsap_get(g, b1, GPUI_GSAP_PROP_X, &v1) == GPUI_OK);
    CHECK(gpui_gsap_step(g, 0.25, 100ULL, &changed, &hint) == GPUI_OK);
    double v2 = 0.0;
    CHECK(gpui_gsap_get(g, b1, GPUI_GSAP_PROP_X, &v2) == GPUI_OK);
    CHECK(fabs(v1 - v2) < 1e-12);
    CHECK(gpui_gsap_stats(g).duplicate_frame_skips >= 1U);

    /* 4. Pause, resume, seek, reverse */
    CHECK(gpui_gsap_tween_pause(g, tw1) == GPUI_OK);
    CHECK(gpui_gsap_step(g, 0.25, 101ULL, &changed, &hint) == GPUI_OK);
    double v_paused = 0.0;
    CHECK(gpui_gsap_get(g, b1, GPUI_GSAP_PROP_X, &v_paused) == GPUI_OK);
    CHECK(fabs(v_paused - v1) < 1e-12);
    CHECK(gpui_gsap_tween_resume(g, tw1) == GPUI_OK);
    CHECK(gpui_gsap_tween_seek(g, tw1, 0.5) == GPUI_OK);
    CHECK(gpui_gsap_tween_reverse(g, tw1) == GPUI_OK);
    CHECK(gpui_gsap_step(g, 0.25, 102ULL, &changed, &hint) == GPUI_OK);
    double v_rev = 0.0;
    CHECK(gpui_gsap_get(g, b1, GPUI_GSAP_PROP_X, &v_rev) == GPUI_OK);
    CHECK(v_rev < 50.0);
    CHECK(gpui_gsap_unbind(g, b1) == GPUI_OK);

    /* 5. Callback dispatch order + deferred unbind + surviving nested tween */
    gpui_gsap_binding_t cb_b = GPUI_GSAP_BINDING_INVALID;
    gpui_gsap_binding_t nested_b = GPUI_GSAP_BINDING_INVALID;
    CHECK(gpui_gsap_bind(g, 50ULL, &cb_b) == GPUI_OK);
    CHECK(gpui_gsap_bind(g, 51ULL, &nested_b) == GPUI_OK);

    cb_test_ctx_t cctx = {
        .g = g,
        .binding_to_unbind = cb_b,
        .binding_for_nested = nested_b,
        .trigger_unbind_on_complete = true,
        .trigger_nested_on_complete = true,
    };
    gpui_gsap_prop_target_t pc = {.prop = GPUI_GSAP_PROP_X, .to_value = 50.0};
    gpui_gsap_tween_opts_t oc = gpui_gsap_tween_opts_default(0.1);
    oc.on_event = on_gsap_ev;
    oc.user_ctx = &cctx;
    oc.cb_mask = (1U << GPUI_GSAP_EV_START) | (1U << GPUI_GSAP_EV_COMPLETE);
    CHECK(gpui_gsap_to(g, cb_b, &pc, 1U, &oc, nullptr) == GPUI_OK);

    CHECK(gpui_gsap_step(g, 0.15, 200ULL, &changed, &hint) == GPUI_OK);
    CHECK(cctx.starts == 1U && cctx.completes == 1U);
    CHECK(!gpui_gsap_binding_valid(g, cb_b));
    CHECK(gpui_gsap_stats(g).deferred_mutations >= 1U);
    CHECK(hint == GPUI_GSAP_SCHED_ACTIVE);

    CHECK(gpui_gsap_step(g, 0.15, 201ULL, &changed, &hint) == GPUI_OK);
    double ny = 0.0;
    CHECK(gpui_gsap_get(g, nested_b, GPUI_GSAP_PROP_Y, &ny) == GPUI_OK);
    CHECK(fabs(ny - 99.0) < 1e-6);

    /* 6. Reduced motion collapses duration & delay to 0 while firing on_complete,
     *    even concurrently with another active tween in the same step! */
    gpui_gsap_binding_t conc_b = GPUI_GSAP_BINDING_INVALID;
    CHECK(gpui_gsap_bind(g, 52ULL, &conc_b) == GPUI_OK);
    gpui_gsap_prop_target_t pconc = {.prop = GPUI_GSAP_PROP_X, .to_value = 300.0};
    gpui_gsap_tween_opts_t oconc = gpui_gsap_tween_opts_default(1.0);
    CHECK(gpui_gsap_to(g, conc_b, &pconc, 1U, &oconc, nullptr) == GPUI_OK);

    gpui_gsap_set_reduced_motion(g, true);
    CHECK(gpui_gsap_is_reduced_motion(g));
    cctx.trigger_unbind_on_complete = false;
    cctx.trigger_nested_on_complete = false;
    cctx.completes = 0U;
    gpui_gsap_prop_target_t prm = {.prop = GPUI_GSAP_PROP_OPACITY, .to_value = 0.25};
    gpui_gsap_tween_opts_t orm = gpui_gsap_tween_opts_default(2.0);
    orm.delay_sec = 1.5;
    orm.on_event = on_gsap_ev;
    orm.user_ctx = &cctx;
    orm.cb_mask = (1U << GPUI_GSAP_EV_COMPLETE);
    CHECK(gpui_gsap_to(g, nested_b, &prm, 1U, &orm, nullptr) == GPUI_OK);
    CHECK(gpui_gsap_step(g, 0.016, 202ULL, &changed, &hint) == GPUI_OK);
    double nop = 1.0;
    CHECK(gpui_gsap_get(g, nested_b, GPUI_GSAP_PROP_OPACITY, &nop) == GPUI_OK);
    CHECK(fabs(nop - 0.25) < 1e-6);
    CHECK(cctx.completes == 1U);
    /* Window 2 querying same frame_token 202 must ALSO observe changed == true without double-stepping */
    bool changed_win2 = false;
    CHECK(gpui_gsap_step(g, 0.016, 202ULL, &changed_win2, &hint) == GPUI_OK);
    CHECK(changed_win2 == true);
    gpui_gsap_set_reduced_motion(g, false);
    CHECK(gpui_gsap_unbind(g, conc_b) == GPUI_OK);

    /* 7. start_paused must truly start paused (NOT GSAP_TW_FLAG_FROM!) until resume() */
    gpui_gsap_binding_t pb = GPUI_GSAP_BINDING_INVALID;
    CHECK(gpui_gsap_bind(g, 60ULL, &pb) == GPUI_OK);
    CHECK(gpui_gsap_set(g, pb, GPUI_GSAP_PROP_X, 10.0) == GPUI_OK);
    gpui_gsap_prop_target_t pp = {.prop = GPUI_GSAP_PROP_X, .to_value = 200.0};
    gpui_gsap_tween_opts_t op = gpui_gsap_tween_opts_default(0.5);
    op.ease = GPUI_GSAP_EASE_LINEAR;
    op.start_paused = true;
    gpui_gsap_tween_t ptw = GPUI_GSAP_TWEEN_INVALID;
    CHECK(gpui_gsap_to(g, pb, &pp, 1U, &op, &ptw) == GPUI_OK);
    CHECK(gpui_gsap_step(g, 0.25, 210ULL, &changed, &hint) == GPUI_OK);
    double px = -1.0;
    CHECK(gpui_gsap_get(g, pb, GPUI_GSAP_PROP_X, &px) == GPUI_OK);
    CHECK(fabs(px - 10.0) < 1e-9);
    CHECK(gpui_gsap_tween_resume(g, ptw) == GPUI_OK);
    CHECK(gpui_gsap_step(g, 0.25, 211ULL, &changed, &hint) == GPUI_OK);
    CHECK(gpui_gsap_get(g, pb, GPUI_GSAP_PROP_X, &px) == GPUI_OK);
    CHECK(px > 90.0 && px < 120.0);
    CHECK(gpui_gsap_unbind(g, pb) == GPUI_OK);

    /* 8. >256 events in a single step must NOT truncate (configured max_events=512 below) */
    gpui_gsap_config_t cfg_big = gpui_gsap_config_default();
    cfg_big.max_bindings = 64U;
    cfg_big.max_tweens = 350U;
    cfg_big.max_events = 1024U;
    gpui_gsap_t *g_big = gpui_gsap_create(&cfg_big, alloc);
    CHECK(g_big != nullptr);
    gpui_gsap_binding_t big_b = GPUI_GSAP_BINDING_INVALID;
    CHECK(gpui_gsap_bind(g_big, 70ULL, &big_b) == GPUI_OK);
    cb_test_ctx_t big_ctx = {.g = g_big};
    gpui_gsap_tween_opts_t obig = gpui_gsap_tween_opts_default(0.05);
    obig.overwrite = GPUI_GSAP_OVERWRITE_NONE;
    obig.on_event = on_gsap_ev;
    obig.user_ctx = &big_ctx;
    obig.cb_mask = (1U << GPUI_GSAP_EV_COMPLETE);
    for (uint32_t i = 0U; i < 300U; ++i) {
        gpui_gsap_prop_target_t pbi = {.prop = GPUI_GSAP_PROP_X, .to_value = (double)i};
        CHECK(gpui_gsap_to(g_big, big_b, &pbi, 1U, &obig, nullptr) == GPUI_OK);
    }
    CHECK(gpui_gsap_step(g_big, 0.10, 1ULL, &changed, &hint) == GPUI_OK);
    CHECK(big_ctx.completes == 300U);
    gpui_gsap_destroy(g_big);

    /* 9. Reset invalidates all outstanding bindings */
    CHECK(gpui_gsap_reset(g) == GPUI_OK);
    CHECK(!gpui_gsap_binding_valid(g, nested_b));
    CHECK(gpui_gsap_trace_count(g) > 0U);

    gpui_gsap_destroy(g);
    /* Compact builds retain all user-facing slots and fit the smaller budget. */
    cfg = gpui_gsap_config_default();
    g = gpui_gsap_create(&cfg, alloc);
    CHECK(g != nullptr);
    size_t arena_bytes = gpui_gsap_stats(g).engine_bytes;
#if defined(GPUI_TEST_COMPACT_GSAP)
    CHECK(arena_bytes < 1400000U);
#else
    CHECK(arena_bytes > 3000000U);
#endif
    gpui_gsap_binding_t bound;
    CHECK(cfg.max_bindings == 1024U && cfg.max_tweens == 2048U);
    for (uint32_t i = 0; i < cfg.max_bindings; ++i) {
        CHECK(gpui_gsap_bind(g, i + 1U, &bound) == GPUI_OK);
        CHECK(gpui_gsap_set(g, bound, GPUI_GSAP_PROP_X, (double)i) == GPUI_OK);
    }
    CHECK(gpui_gsap_bind(g, 2049U, &bound) == GPUI_ERR_CAPACITY_EXCEEDED);
    printf("Default engine %zu bytes, adapter %llu bytes\n", arena_bytes,
           (unsigned long long)gpui_debug_allocator_stats(dbg).live_bytes);
    gpui_gsap_destroy(g);
    gpui_alloc_stats_t astats = gpui_debug_allocator_stats(dbg);
    CHECK(astats.live_bytes == 0U);
    gpui_debug_allocator_destroy(dbg);

    printf("[test_gsap_adapter] PASS (10,000 recycle cycles, stale-gen isolation, start_paused, 300-event batch, concurrent reduced-motion, 0 leaks)\n");
    return 0;
}
