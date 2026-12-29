/* Private 24-bit Xvfb display only. All pixel reads are outside timed bursts. */
#include "gpui/gpui.h"
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include "x11_calls.h"

enum { FRAMES = 64, PATTERNS = 5 };

#define CHECK(expr) do { if (!(expr)) { fprintf(stderr, "failed: %s\n", #expr); exit(1); } } while (0)

static void verify(Display *observer, const uint32_t *src, unsigned w, unsigned h) {
    XWindowAttributes a;
    CHECK(XGetWindowAttributes(observer, target, &a) && a.map_state == IsViewable &&
          a.width == (int)w && a.height == (int)h && a.depth == 24);
    XImage *im = XGetImage(observer, target, 0, 0, w, h, AllPlanes, ZPixmap);
    CHECK(im && im->red_mask == 0xff0000 && im->green_mask == 0xff00 && im->blue_mask == 0xff);
    for (unsigned y = 0; y < h; ++y) {
        for (unsigned x = 0; x < w; ++x) {
            uint32_t p = src[y * w + x];
            unsigned long rgb = ((p & 255U) << 16) | (p & 0xff00U) | ((p >> 16) & 255U);
            CHECK((XGetPixel(im, (int)x, (int)y) & 0xffffffUL) == rgb);
        }
    }
    XDestroyImage(im);
}

static void burst(Display *observer, unsigned w, unsigned h) {
    const gpui_platform_vtable_t *api = gpui_platform_x11();
    gpui_window_desc_t desc = {.width=w, .height=h, .scale_factor=1, .platform=GPUI_PLATFORM_LINUX_X11,
                               .title="Continuous X11 presentation"};
    gpui_platform_window_t *win = nullptr;
    CHECK(api && api->kind == desc.platform);
    CHECK(api->create_window(&desc, gpui_allocator_system(), &win) == GPUI_OK);
    const size_t count = (size_t)w * h;
    uint32_t *images = malloc(PATTERNS * count * sizeof(*images));
    CHECK(images);
    for (unsigned k = 0; k < PATTERNS; ++k) {
        uint32_t *src = images + k * count;
        for (size_t i = 0; i < count; ++i) {
            /* Distinct RGB at every pixel on each transition. */
            src[i] = 0xff000000U | (((uint32_t)i * 0x137abU + k * 0x172351U) & 0xffffffU);
        }
        CHECK(api->present_rgba8(win, src, w, h) == GPUI_OK && sender);
        XSync(sender, False);
        verify(observer, src, w, h);
    }
    for (unsigned i = 0; i < 8; ++i)
        CHECK(api->present_rgba8(win, images + (i % 4) * count, w, h) == GPUI_OK);
    XSync(sender, False);

    struct sample { uint64_t prepare, xlib, present, cpu; } times[FRAMES];
    const uint64_t begin = gpui_time_now_ns();
    for (unsigned i = 0; i < FRAMES; ++i) {
        const unsigned pattern = i == FRAMES - 1 ? PATTERNS - 1 : i % 4;
        upload_ns = upload_bytes = 0;
        const uint64_t cpu = thread_ns();
        const uint64_t start = gpui_time_now_ns();
        gpui_status_t status = api->present_rgba8(win, images + pattern * count, w, h);
        const uint64_t finish = gpui_time_now_ns();
        const uint64_t elapsed_cpu = thread_ns() - cpu;
        CHECK(status == GPUI_OK && upload_bytes == count * 4 && first_put_ns >= start);
        times[i] = (struct sample){first_put_ns - start, upload_ns, finish - start, elapsed_cpu};
    }
    const uint64_t submitted = gpui_time_now_ns();
    XSync(sender, False);
    const uint64_t drained = gpui_time_now_ns();
    verify(observer, images + (PATTERNS - 1) * count, w, h);
    const uint64_t verified = gpui_time_now_ns();
    printf("burst %u %u %" PRIu64 " %" PRIu64 " %" PRIu64 "\n",
           w, h, submitted - begin, drained - submitted, verified - drained);
    for (unsigned i = 0; i < FRAMES; ++i)
        printf("frame %" PRIu64 " %" PRIu64 " %" PRIu64 " %" PRIu64 "\n",
               times[i].prepare, times[i].xlib, times[i].present, times[i].cpu);
    free(images);
    api->destroy_window(win);
    sender = nullptr;
}

int main(void) {
    Display *observer = XOpenDisplay(nullptr);
    CHECK(observer);
    burst(observer, 180, 240);
    burst(observer, 800, 450);
    XCloseDisplay(observer);
    return 0;
}
