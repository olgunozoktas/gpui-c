/* Run unchanged against each native GSAP adapter archive. */
#include "gpui/gpui.h"
#include "gpui/gsap.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(expr) do { if (!(expr)) { \
    fprintf(stderr, "gsap_boundary:%d: %s\n", __LINE__, #expr); \
    exit(EXIT_FAILURE); \
} } while (0)

static const gpui_gsap_prop_target_t targets[] = {
    {GPUI_GSAP_PROP_X, 8}, {GPUI_GSAP_PROP_Y, 16}, {GPUI_GSAP_PROP_Z, 24},
    {GPUI_GSAP_PROP_WIDTH, 32}, {GPUI_GSAP_PROP_HEIGHT, 40},
};

typedef struct {
    gpui_gsap_binding_t binding;
    gpui_gsap_tween_t tween;
    char events[16];
    size_t used;
} observer_t;

static void observe(gpui_gsap_event_kind_t kind, gpui_gsap_binding_t b,
                    gpui_gsap_tween_t tw, void *ctx) {
    observer_t *o = ctx;
    CHECK(b.slot == o->binding.slot && b.generation == o->binding.generation);
    CHECK(tw.raw_handle == o->tween.raw_handle);
    CHECK(tw.binding_slot == b.slot && tw.binding_gen == b.generation);
    CHECK(o->used + 1 < sizeof(o->events));
    CHECK(kind == GPUI_GSAP_EV_START || kind == GPUI_GSAP_EV_UPDATE ||
          kind == GPUI_GSAP_EV_COMPLETE);
    o->events[o->used++] = kind == GPUI_GSAP_EV_START ? 'S' :
                           kind == GPUI_GSAP_EV_UPDATE ? 'U' : 'C';
}

static void start(gpui_gsap_t *g, observer_t *o, const gpui_gsap_prop_target_t *props,
                  uint32_t count) {
    gpui_gsap_tween_opts_t opts = gpui_gsap_tween_opts_default(1.0);
    opts.ease = GPUI_GSAP_EASE_LINEAR;
    opts.overwrite = GPUI_GSAP_OVERWRITE_AUTO;
    opts.cb_mask = (1U << GPUI_GSAP_EV_START) | (1U << GPUI_GSAP_EV_UPDATE) |
                   (1U << GPUI_GSAP_EV_COMPLETE);
    opts.on_event = observe;
    opts.user_ctx = o;
    CHECK(gpui_gsap_to(g, o->binding, props, count, &opts, &o->tween) == GPUI_OK);
}

static void frame(gpui_gsap_t *g, gpui_gsap_binding_t b, uint32_t token,
                  uint16_t dirty, uint32_t active) {
    bool changed;
    gpui_gsap_sched_hint_t hint;
    CHECK(gpui_gsap_step(g, 0.25, token, &changed, &hint) == GPUI_OK);
    CHECK(changed == (dirty != 0));
    CHECK(hint == (active ? GPUI_GSAP_SCHED_ACTIVE : GPUI_GSAP_SCHED_IDLE));
    CHECK(gpui_gsap_stats(g).active_tweens == active);
    CHECK(gpui_gsap_consume_dirty(g, b) == dirty);
    CHECK(gpui_gsap_consume_dirty(g, b) == 0);
}

static void values(gpui_gsap_t *g, gpui_gsap_binding_t b, uint32_t n,
                   double progress, double last) {
    for (uint32_t i = 0; i < sizeof(targets) / sizeof(targets[0]); ++i) {
        double v;
        CHECK(gpui_gsap_get(g, b, targets[i].prop, &v) == GPUI_OK);
        CHECK(v == (i >= n ? 0 : i == n - 1 ? last : progress * targets[i].to_value));
    }
}

static void exercise(gpui_allocator_t alloc, uint32_t n) {
    gpui_gsap_config_t cfg = gpui_gsap_config_default();
    cfg.max_bindings = 1;
    cfg.max_tweens = 4;
    gpui_gsap_t *g = gpui_gsap_create(&cfg, alloc);
    CHECK(g);
    uint16_t mask = 0;
    for (uint32_t i = 0; i < n; ++i) mask |= 1U << targets[i].prop;
    const gpui_gsap_prop_target_t end = targets[n - 1];

    observer_t reversed = {};
    CHECK(gpui_gsap_bind(g, 1, &reversed.binding) == GPUI_OK);
    start(g, &reversed, targets, n);
    frame(g, reversed.binding, 1, mask, 1);
    frame(g, reversed.binding, 2, mask, 1);
    values(g, reversed.binding, n, 0.5, end.to_value / 2);
    CHECK(gpui_gsap_tween_reverse(g, reversed.tween) == GPUI_OK);
    frame(g, reversed.binding, 3, mask, 1);
    values(g, reversed.binding, n, 0.25, end.to_value / 4);
    CHECK(gpui_gsap_tween_cancel(g, reversed.tween) == GPUI_OK);
    frame(g, reversed.binding, 4, 0, 0);
    values(g, reversed.binding, n, 0.25, end.to_value / 4);
    CHECK(strcmp(reversed.events, "SUUU") == 0);
    CHECK(gpui_gsap_unbind(g, reversed.binding) == GPUI_OK);

    gpui_gsap_binding_t b;
    CHECK(gpui_gsap_bind(g, 2, &b) == GPUI_OK);
    CHECK(b.slot == reversed.binding.slot && b.generation != reversed.binding.generation);
    CHECK(!gpui_gsap_binding_valid(g, reversed.binding));
    values(g, b, n, 0, 0);
    observer_t original = {.binding = b}, replacement = {.binding = b};
    start(g, &original, targets, n);
    frame(g, b, 5, mask, 1);
    /* Replace only the final property, leaving the other tracks on their own clock. */
    gpui_gsap_prop_target_t next = {end.prop, end.to_value / 4 + 64};
    start(g, &replacement, &next, 1);
    for (uint32_t tick = 1; tick <= 4; ++tick) {
        frame(g, b, 5 + tick, tick == 4 ? 1U << end.prop : mask,
              (tick < 4) + (tick < 3 && n > 1));
        values(g, b, n, tick == 4 ? 1 : (tick + 1) / 4.0, end.to_value / 4 + 16 * tick);
    }
    CHECK(strcmp(original.events, n == 1 ? "SU" : "SUUUUC") == 0);
    CHECK(strcmp(replacement.events, "SUUUUC") == 0);

    observer_t pending = {.binding = b};
    start(g, &pending, targets, n);
    CHECK(gpui_gsap_reset(g) == GPUI_OK);
    gpui_gsap_binding_t fresh;
    CHECK(gpui_gsap_bind(g, 3, &fresh) == GPUI_OK);
    CHECK(!gpui_gsap_binding_valid(g, b));
    frame(g, fresh, 10, 0, 0);
    values(g, fresh, n, 0, 0);
    CHECK(pending.used == 0);
    gpui_gsap_destroy(g);
}

int main(void) {
    gpui_debug_allocator_t *dbg = gpui_debug_allocator_create(0);
    CHECK(dbg);
    gpui_allocator_t alloc = gpui_debug_allocator_as_base(dbg);
    exercise(alloc, 1);
    exercise(alloc, 4);
    exercise(alloc, 5);
    CHECK(gpui_debug_allocator_stats(dbg).live_allocs == 0);
    gpui_debug_allocator_destroy(dbg);
    puts("gsap_boundary PASS (1, 4, 5 properties)");
    return 0;
}
