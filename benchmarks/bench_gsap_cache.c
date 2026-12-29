/* Same adapter fixture for native and freestanding WASM. No clock imports. */
#include "gpui/gpui.h"
#include "gpui/gsap.h"

enum { N = 512 };
static gpui_debug_allocator_t *allocator;
static gpui_gsap_t *host;
static gpui_gsap_binding_t slots[N];
static uint32_t frame, expected, channels;
#define CHECK(x) do { if (!(x)) return -__LINE__; } while (0)

int advance_frames(int n) {
    for (int i = 0; i < n; ++i) {
        CHECK(gpui_gsap_step(host, 1.0 / 240.0, ++frame, nullptr, nullptr) == GPUI_OK);
    }
    return 0;
}

int mount_host(int count) {
    /* Encode a dense multi-channel workload as N times its channel count. */
    channels = count == N * 4 ? 4U : count == N * 5 ? 5U : 1U;
    if (channels > 1) count = N;
    CHECK(!host && count >= -1 && count <= N);
    allocator = gpui_debug_allocator_create(0);
    CHECK(allocator);
    gpui_gsap_config_t cfg = gpui_gsap_config_default();
    host = gpui_gsap_create(&cfg, gpui_debug_allocator_as_base(allocator));
    CHECK(host);
    frame = 0;
    expected = count < 0 ? 0U : (uint32_t)count;
    for (int i = 0; i < N; ++i) {
        CHECK(gpui_gsap_bind(host, i + 1U, &slots[i]) == GPUI_OK);
        if (count >= 0 && i >= count) continue;
        gpui_gsap_prop_target_t props[5];
        for (uint32_t j = 0; j < channels; ++j) {
            props[j] = (gpui_gsap_prop_target_t){.prop = (gpui_gsap_prop_t)j, .to_value = i + 2.0 + j};
        }
        gpui_gsap_tween_opts_t opts = gpui_gsap_tween_opts_default(1000.0);
        gpui_gsap_tween_t tw;
        CHECK(gpui_gsap_to(host, slots[i], props, channels, &opts, &tw) == GPUI_OK);
        if (count < 0) CHECK(gpui_gsap_tween_cancel(host, tw) == GPUI_OK);
    }
    CHECK(advance_frames(1) == 0);
    gpui_debug_allocator_reset_frame_counters(allocator);
    return (int)gpui_debug_allocator_stats(allocator).peak_bytes;
}

double finish_host(void) {
    double sum = 0;
    CHECK(gpui_gsap_stats(host).active_tweens == expected);
    for (uint32_t i = 0; i < N; ++i) {
        for (uint32_t j = 0; j < channels; ++j) {
            double x;
            CHECK(gpui_gsap_get(host, slots[i], (gpui_gsap_prop_t)j, &x) == GPUI_OK);
            CHECK(i < expected ? (x > 0 && x < i + 2.0 + j) : x == 0);
            sum += x * (i + 1.0) * (j + 1.0);
        }
    }
    CHECK(gpui_debug_allocator_stats(allocator).frame_allocs == 0);
    gpui_gsap_destroy(host);
    host = nullptr;
    CHECK(gpui_debug_allocator_stats(allocator).live_allocs == 0);
    gpui_debug_allocator_destroy(allocator);
    return sum;
}

int lifecycle(int count) {
    for (int i = 0; i < count; ++i) {
        CHECK(mount_host(-1) > 0 && finish_host() == 0);
    }
    return 0;
}
