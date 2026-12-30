#include "gpui/platform.h"

#if defined(__APPLE__)
#  include <TargetConditionals.h>
#endif

#if defined(__APPLE__) && TARGET_OS_IPHONE
#  import "../../ports/ios/GpuiIosView.h"
#  import <CoreGraphics/CoreGraphics.h>
#  include <string.h>

typedef struct ios_window_impl ios_window_impl_t;

@interface GpuiIosView : UIView
@property (nonatomic, assign) ios_window_impl_t *impl;
@property (nonatomic, assign) CGImageRef currentImage;
@end

struct ios_window_impl {
    GpuiIosView *view;
    uint32_t width;
    uint32_t height;
    float scale;
    gpui_ios_input_fn input;
    void *input_context;
    gpui_event_t pending_evs[128];
    uint32_t pending_head;
    uint32_t pending_tail;
    uint32_t pending_count;
    gpui_allocator_t backing;
};

UIView *gpui_ios_bind_view(gpui_platform_window_t *window, gpui_ios_input_fn input, void *context) {
    ios_window_impl_t *w = (ios_window_impl_t *)window;
    if (w == nullptr) { return nil; }
    w->input = input;
    w->input_context = context;
    return w->view;
}

static void ios_enqueue(ios_window_impl_t *w, const gpui_event_t *ev) {
    if (w == nullptr || ev == nullptr || w->pending_count >= 128U) { return; }
    w->pending_evs[w->pending_tail & 127U] = *ev;
    w->pending_tail += 1U;
    w->pending_count += 1U;
}

@implementation GpuiIosView
- (void)layoutSubviews {
    [super layoutSubviews];
    ios_window_impl_t *w = self.impl;
    if (w == nullptr) { return; }
    uint32_t width = (uint32_t)self.bounds.size.width;
    uint32_t height = (uint32_t)self.bounds.size.height;
    if (width && height && (width != w->width || height != w->height)) {
        gpui_event_t ev = {.kind = GPUI_EVENT_WINDOW_RESIZE, .width = width, .height = height};
        ios_enqueue(w, &ev);
        w->width = width;
        w->height = height;
    }
}

- (void)drawRect:(CGRect)rect {
    (void)rect;
    if (self.currentImage == NULL) { return; }
    CGContextRef ctx = UIGraphicsGetCurrentContext();
    if (ctx == NULL) { return; }
    CGRect b = self.bounds;
    CGContextSaveGState(ctx);
    CGContextTranslateCTM(ctx, 0.0, b.size.height);
    CGContextScaleCTM(ctx, 1.0, -1.0);
    CGContextDrawImage(ctx, b, self.currentImage);
    CGContextRestoreGState(ctx);
}

- (void)touchesBegan:(NSSet<UITouch *> *)touches withEvent:(UIEvent *)event {
    (void)event;
    UITouch *t = [touches anyObject];
    if (t == nil) { return; }
    CGPoint p = [t locationInView:self];
    gpui_event_t ev = {.kind = GPUI_EVENT_POINTER_DOWN, .button = 1U, .x = (float)p.x, .y = (float)p.y};
    ios_enqueue(self.impl, &ev);
}

- (void)touchesMoved:(NSSet<UITouch *> *)touches withEvent:(UIEvent *)event {
    (void)event;
    UITouch *t = [touches anyObject];
    if (t == nil) { return; }
    CGPoint p = [t locationInView:self];
    gpui_event_t ev = {.kind = GPUI_EVENT_POINTER_MOVE, .x = (float)p.x, .y = (float)p.y};
    ios_enqueue(self.impl, &ev);
}

- (void)touchesEnded:(NSSet<UITouch *> *)touches withEvent:(UIEvent *)event {
    (void)event;
    UITouch *t = [touches anyObject];
    if (t == nil) { return; }
    CGPoint p = [t locationInView:self];
    gpui_event_t ev = {.kind = GPUI_EVENT_POINTER_UP, .button = 1U, .x = (float)p.x, .y = (float)p.y};
    ios_enqueue(self.impl, &ev);
}

- (void)touchesCancelled:(NSSet<UITouch *> *)touches withEvent:(UIEvent *)event {
    (void)touches; (void)event;
    gpui_event_t ev = {.kind = GPUI_EVENT_POINTER_CANCEL};
    ios_enqueue(self.impl, &ev);
}
@end

/* app.c references both Apple backends. An iOS build excludes AppKit. */
bool gpui_platform_macos_available(void) { return false; }
const gpui_platform_vtable_t *gpui_platform_macos(void) { return gpui_platform_headless(); }

bool gpui_platform_ios_available(void) {
    return true;
}

static gpui_status_t ios_create(
    const gpui_window_desc_t *desc,
    gpui_allocator_t backing,
    gpui_platform_window_t **out_win) {
    if (desc == nullptr || out_win == nullptr || backing.alloc == nullptr || backing.free == nullptr) {
        return GPUI_ERR_INVALID_ARG;
    }
    ios_window_impl_t *w = (ios_window_impl_t *)backing.alloc(
        backing.ctx, sizeof(ios_window_impl_t), alignof(ios_window_impl_t));
    if (w == nullptr) { return GPUI_ERR_OUT_OF_MEMORY; }
    memset(w, 0, sizeof(*w));
    w->width = desc->width > 0U ? desc->width : 390U;
    w->height = desc->height > 0U ? desc->height : 844U;
    w->scale = (float)[UIScreen mainScreen].scale;
    if (w->scale <= 0.0f) { w->scale = 2.0f; }
    w->backing = backing;
    w->view = [[GpuiIosView alloc] initWithFrame:CGRectMake(0, 0, w->width, w->height)];
    if (w->view == nil) {
        backing.free(backing.ctx, w, sizeof(*w));
        return GPUI_ERR_OUT_OF_MEMORY;
    }
    w->view.impl = w;
    *out_win = (gpui_platform_window_t *)w;
    return GPUI_OK;
}

static void ios_destroy(gpui_platform_window_t *win) {
    if (win == nullptr) { return; }
    ios_window_impl_t *w = (ios_window_impl_t *)win;
    gpui_allocator_t b = w->backing;
    if (w->view != nil && w->view.currentImage != NULL) {
        CGImageRelease(w->view.currentImage);
        w->view.currentImage = NULL;
    }
    w->view.impl = nullptr;
    [w->view removeFromSuperview];
#if !__has_feature(objc_arc)
    [w->view release];
#endif
    w->view = nil;
    b.free(b.ctx, w, sizeof(ios_window_impl_t));
}

static gpui_status_t ios_poll(gpui_platform_window_t *win, gpui_event_queue_t *out_queue, uint32_t wait_timeout_ms) {
    (void)wait_timeout_ms;
    if (win == nullptr || out_queue == nullptr) { return GPUI_ERR_INVALID_ARG; }
    ios_window_impl_t *w = (ios_window_impl_t *)win;
    while (w->pending_count > 0U) {
        gpui_event_t ev = w->pending_evs[w->pending_head & 127U];
        w->pending_head += 1U;
        w->pending_count -= 1U;
        if (w->input != nullptr) { w->input(&ev, w->input_context); }
        (void)gpui_event_push(out_queue, &ev);
    }
    return GPUI_OK;
}

static gpui_status_t ios_present(gpui_platform_window_t *win, const uint32_t *pixels, uint32_t width, uint32_t height) {
    if (win == nullptr || pixels == nullptr || width == 0U || height == 0U) {
        return GPUI_ERR_INVALID_ARG;
    }
    ios_window_impl_t *w = (ios_window_impl_t *)win;
    size_t n = 0U, bytes = 0U;
    if (gpui_ckd_mul_size(&n, (size_t)width, (size_t)height) ||
        gpui_ckd_mul_size(&bytes, n, sizeof(uint32_t))) {
        return GPUI_ERR_OVERFLOW;
    }
    /* UIKit can defer drawRect past a resize. Keep immutable frame storage
       alive for as long as Core Graphics retains the image. */
    if (bytes > (size_t)LONG_MAX) { return GPUI_ERR_OVERFLOW; }
    CFDataRef data = CFDataCreate(NULL, (const UInt8 *)pixels, (CFIndex)bytes);
    if (data == NULL) { return GPUI_ERR_OUT_OF_MEMORY; }
    CGDataProviderRef prov = CGDataProviderCreateWithCFData(data);
    CFRelease(data);
    if (prov == NULL) { return GPUI_ERR_OUT_OF_MEMORY; }
    CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
    if (cs == NULL) {
        CGDataProviderRelease(prov);
        return GPUI_ERR_OUT_OF_MEMORY;
    }
    CGImageRef img = CGImageCreate(
        width, height, 8, 32, (size_t)width * 4U, cs,
        (CGBitmapInfo)(kCGBitmapByteOrder32Big | (CGBitmapInfo)kCGImageAlphaPremultipliedLast),
        prov, NULL, false, kCGRenderingIntentDefault);
    CGDataProviderRelease(prov);
    CGColorSpaceRelease(cs);
    if (img == NULL) { return GPUI_ERR_IO; }
    if (w->view.currentImage != NULL) { CGImageRelease(w->view.currentImage); }
    w->view.currentImage = img;
    [w->view setNeedsDisplay];
    return GPUI_OK;
}

static void ios_get_size(const gpui_platform_window_t *win, uint32_t *out_w, uint32_t *out_h, float *out_scale) {
    if (win == nullptr) { return; }
    const ios_window_impl_t *w = (const ios_window_impl_t *)win;
    if (out_w != nullptr) { *out_w = w->width; }
    if (out_h != nullptr) { *out_h = w->height; }
    if (out_scale != nullptr) { *out_scale = w->scale; }
}

static const gpui_platform_vtable_t kIosVtable = {
    .kind = GPUI_PLATFORM_IOS,
    .name = "iOS/iPadOS UIKit Native Platform",
    .create_window = ios_create,
    .destroy_window = ios_destroy,
    .poll_events = ios_poll,
    .present_rgba8 = ios_present,
    .get_size = ios_get_size,
};

const gpui_platform_vtable_t *gpui_platform_ios(void) {
    return &kIosVtable;
}
#endif
