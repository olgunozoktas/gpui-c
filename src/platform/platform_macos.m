#include "gpui/platform.h"

#if defined(__APPLE__)
#  include <TargetConditionals.h>
#endif

#if defined(__APPLE__) && !TARGET_OS_IPHONE
#  import <Cocoa/Cocoa.h>
#  import <CoreGraphics/CoreGraphics.h>
#  include <string.h>

typedef struct macos_window_impl macos_window_impl_t;

@interface GpuiMacView : NSView
@property (nonatomic, assign) macos_window_impl_t *impl;
@property (nonatomic, assign) CGImageRef currentImage;
@end

struct macos_window_impl {
    NSWindow *window;
    GpuiMacView *view;
    uint32_t width;
    uint32_t height;
    float scale;
    uint32_t *rgba_copy;
    size_t rgba_cap_pixels;
    gpui_event_t pending_evs[128];
    uint32_t pending_head;
    uint32_t pending_tail;
    uint32_t pending_count;
    gpui_allocator_t backing;
};

static void mac_enqueue(macos_window_impl_t *w, const gpui_event_t *ev) {
    if (w == nullptr || ev == nullptr || w->pending_count >= 128U) {
        return;
    }
    w->pending_evs[w->pending_tail & 127U] = *ev;
    w->pending_tail += 1U;
    w->pending_count += 1U;
}

@implementation GpuiMacView
- (BOOL)isFlipped { return YES; }
- (BOOL)acceptsFirstResponder { return YES; }

- (void)drawRect:(NSRect)dirtyRect {
    (void)dirtyRect;
    if (self.currentImage == NULL) { return; }
    CGContextRef ctx = [[NSGraphicsContext currentContext] CGContext];
    if (ctx == NULL) { return; }
    CGRect bounds = NSRectToCGRect(self.bounds);
    CGContextSaveGState(ctx);
    CGContextTranslateCTM(ctx, 0.0, bounds.size.height);
    CGContextScaleCTM(ctx, 1.0, -1.0);
    CGContextDrawImage(ctx, bounds, self.currentImage);
    CGContextRestoreGState(ctx);
}

- (void)mouseDown:(NSEvent *)event {
    NSPoint p = [self convertPoint:event.locationInWindow fromView:nil];
    gpui_event_t ev = {.kind = GPUI_EVENT_POINTER_DOWN, .button = 1U, .x = (float)p.x, .y = (float)p.y};
    mac_enqueue(self.impl, &ev);
}

- (void)mouseUp:(NSEvent *)event {
    NSPoint p = [self convertPoint:event.locationInWindow fromView:nil];
    gpui_event_t ev = {.kind = GPUI_EVENT_POINTER_UP, .button = 1U, .x = (float)p.x, .y = (float)p.y};
    mac_enqueue(self.impl, &ev);
}

- (void)mouseMoved:(NSEvent *)event {
    NSPoint p = [self convertPoint:event.locationInWindow fromView:nil];
    gpui_event_t ev = {.kind = GPUI_EVENT_POINTER_MOVE, .x = (float)p.x, .y = (float)p.y};
    mac_enqueue(self.impl, &ev);
}

- (void)mouseDragged:(NSEvent *)event {
    [self mouseMoved:event];
}

- (void)scrollWheel:(NSEvent *)event {
    gpui_event_t ev = {
        .kind = GPUI_EVENT_SCROLL,
        .delta_x = (float)event.scrollingDeltaX,
        .delta_y = (float)-event.scrollingDeltaY,
    };
    mac_enqueue(self.impl, &ev);
}

- (void)keyDown:(NSEvent *)event {
    gpui_event_t kev = {.kind = GPUI_EVENT_KEY_DOWN, .key_code = (uint32_t)event.keyCode};
    mac_enqueue(self.impl, &kev);
    NSString *chars = event.characters;
    if (chars != nil && chars.length > 0) {
        const char *utf8 = [chars UTF8String];
        if (utf8 != NULL) {
            size_t len = strlen(utf8);
            if (len > 0U && len <= sizeof(kev.text)) {
                gpui_event_t tev = {.kind = GPUI_EVENT_TEXT_INPUT, .text_len = (uint8_t)len};
                memcpy(tev.text, utf8, len);
                mac_enqueue(self.impl, &tev);
            }
        }
    }
}

- (void)keyUp:(NSEvent *)event {
    gpui_event_t kev = {.kind = GPUI_EVENT_KEY_UP, .key_code = (uint32_t)event.keyCode};
    mac_enqueue(self.impl, &kev);
}

- (void)viewDidEndLiveResize {
    if (self.impl != nullptr) {
        self.impl->width = (uint32_t)self.bounds.size.width;
        self.impl->height = (uint32_t)self.bounds.size.height;
        self.impl->scale = (float)self.window.backingScaleFactor;
        gpui_event_t ev = {
            .kind = GPUI_EVENT_WINDOW_RESIZE,
            .width = self.impl->width,
            .height = self.impl->height,
        };
        mac_enqueue(self.impl, &ev);
    }
}
@end

/* Both Apple selectors exist in app.c, only one backend ships per SDK. */
bool gpui_platform_ios_available(void) { return false; }
const gpui_platform_vtable_t *gpui_platform_ios(void) { return gpui_platform_headless(); }

bool gpui_platform_macos_available(void) {
    return true;
}

static gpui_status_t mac_create(
    const gpui_window_desc_t *desc,
    gpui_allocator_t backing,
    gpui_platform_window_t **out_win) {
    if (desc == nullptr || out_win == nullptr || backing.alloc == nullptr || backing.free == nullptr) {
        return GPUI_ERR_INVALID_ARG;
    }
    @autoreleasepool {
        [NSApplication sharedApplication];
        [NSApp setActivationPolicy:NSApplicationActivationPolicyRegular];
        macos_window_impl_t *w = (macos_window_impl_t *)backing.alloc(
            backing.ctx, sizeof(macos_window_impl_t), alignof(macos_window_impl_t));
        if (w == nullptr) { return GPUI_ERR_OUT_OF_MEMORY; }
        memset(w, 0, sizeof(*w));
        w->width = desc->width > 0U ? desc->width : 800U;
        w->height = desc->height > 0U ? desc->height : 600U;
        w->backing = backing;

        NSRect frame = NSMakeRect(120, 120, w->width, w->height);
        NSWindowStyleMask style = NSWindowStyleMaskTitled | NSWindowStyleMaskClosable |
                                  NSWindowStyleMaskMiniaturizable | NSWindowStyleMaskResizable;
        w->window = [[NSWindow alloc] initWithContentRect:frame
                                                styleMask:style
                                                  backing:NSBackingStoreBuffered
                                                    defer:NO];
        if (w->window == nil) {
            backing.free(backing.ctx, w, sizeof(macos_window_impl_t));
            return GPUI_ERR_BACKEND_UNAVAILABLE;
        }
        NSString *title = desc->title != nullptr
            ? [NSString stringWithUTF8String:desc->title]
            : @"GPUI-C";
        [w->window setTitle:title];
        [w->window setAcceptsMouseMovedEvents:YES];

        w->view = [[GpuiMacView alloc] initWithFrame:NSMakeRect(0, 0, w->width, w->height)];
        w->view.impl = w;
        [w->window setContentView:w->view];
        [w->window makeFirstResponder:w->view];
        [w->window makeKeyAndOrderFront:nil];
        [NSApp activateIgnoringOtherApps:YES];
        w->scale = (float)[w->window backingScaleFactor];
        if (w->scale <= 0.0f) { w->scale = 1.0f; }

        *out_win = (gpui_platform_window_t *)w;
        return GPUI_OK;
    }
}

static void mac_destroy(gpui_platform_window_t *win) {
    if (win == nullptr) { return; }
    @autoreleasepool {
        macos_window_impl_t *w = (macos_window_impl_t *)win;
        gpui_allocator_t b = w->backing;
        if (w->view != nil && w->view.currentImage != NULL) {
            CGImageRelease(w->view.currentImage);
            w->view.currentImage = NULL;
        }
        if (w->window != nil) {
            [w->window close];
            w->window = nil;
        }
        w->view = nil;
        if (w->rgba_copy != nullptr) {
            b.free(b.ctx, w->rgba_copy, w->rgba_cap_pixels * sizeof(uint32_t));
        }
        b.free(b.ctx, w, sizeof(macos_window_impl_t));
    }
}

static gpui_status_t mac_poll(gpui_platform_window_t *win, gpui_event_queue_t *out_queue, uint32_t wait_timeout_ms) {
    if (win == nullptr || out_queue == nullptr) { return GPUI_ERR_INVALID_ARG; }
    macos_window_impl_t *w = (macos_window_impl_t *)win;
    @autoreleasepool {
        NSDate *until = (wait_timeout_ms > 0U && w->pending_count == 0U)
            ? [NSDate dateWithTimeIntervalSinceNow:(double)wait_timeout_ms / 1000.0]
            : [NSDate distantPast];
        NSEvent *ev = nil;
        while ((ev = [NSApp nextEventMatchingMask:NSEventMaskAny
                                        untilDate:until
                                           inMode:NSDefaultRunLoopMode
                                          dequeue:YES]) != nil) {
            [NSApp sendEvent:ev];
            until = [NSDate distantPast];
        }
        [NSApp updateWindows];
    }
    while (w->pending_count > 0U) {
        gpui_event_t gev = w->pending_evs[w->pending_head & 127U];
        w->pending_head += 1U;
        w->pending_count -= 1U;
        (void)gpui_event_push(out_queue, &gev);
    }
    return GPUI_OK;
}

static gpui_status_t mac_present(gpui_platform_window_t *win, const uint32_t *pixels, uint32_t width, uint32_t height) {
    if (win == nullptr || pixels == nullptr || width == 0U || height == 0U) {
        return GPUI_ERR_INVALID_ARG;
    }
    macos_window_impl_t *w = (macos_window_impl_t *)win;
    size_t n = 0U, bytes = 0U;
    if (gpui_ckd_mul_size(&n, (size_t)width, (size_t)height) ||
        gpui_ckd_mul_size(&bytes, n, sizeof(uint32_t))) {
        return GPUI_ERR_OVERFLOW;
    }
    if (n > w->rgba_cap_pixels) {
        uint32_t *fresh = (uint32_t *)w->backing.alloc(w->backing.ctx, bytes, GPUI_CACHE_LINE_SIZE);
        if (fresh == nullptr) { return GPUI_ERR_OUT_OF_MEMORY; }
        if (w->rgba_copy != nullptr) {
            w->backing.free(w->backing.ctx, w->rgba_copy, w->rgba_cap_pixels * sizeof(uint32_t));
        }
        w->rgba_copy = fresh;
        w->rgba_cap_pixels = n;
    }
    memcpy(w->rgba_copy, pixels, bytes);

    @autoreleasepool {
        CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
        CGDataProviderRef prov = CGDataProviderCreateWithData(NULL, w->rgba_copy, bytes, NULL);
        CGImageRef img = CGImageCreate(
            width, height, 8, 32, (size_t)width * 4U, cs,
            (CGBitmapInfo)(kCGBitmapByteOrder32Big | kCGImageAlphaPremultipliedLast),
            prov, NULL, false, kCGRenderingIntentDefault);
        CGDataProviderRelease(prov);
        CGColorSpaceRelease(cs);
        if (img == NULL) { return GPUI_ERR_IO; }
        if (w->view.currentImage != NULL) {
            CGImageRelease(w->view.currentImage);
        }
        w->view.currentImage = img;
        [w->view setNeedsDisplay:YES];
    }
    return GPUI_OK;
}

static void mac_get_size(const gpui_platform_window_t *win, uint32_t *out_w, uint32_t *out_h, float *out_scale) {
    if (win == nullptr) { return; }
    const macos_window_impl_t *w = (const macos_window_impl_t *)win;
    if (out_w != nullptr) { *out_w = w->width; }
    if (out_h != nullptr) { *out_h = w->height; }
    if (out_scale != nullptr) { *out_scale = w->scale; }
}

static const gpui_platform_vtable_t kMacosVtable = {
    .kind = GPUI_PLATFORM_MACOS,
    .name = "macOS AppKit Native Platform",
    .create_window = mac_create,
    .destroy_window = mac_destroy,
    .poll_events = mac_poll,
    .present_rgba8 = mac_present,
    .get_size = mac_get_size,
};

const gpui_platform_vtable_t *gpui_platform_macos(void) {
    return &kMacosVtable;
}
#endif
