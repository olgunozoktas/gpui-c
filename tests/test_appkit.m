/* Opt-in on a logged-in macOS desktop. Only target this process's test view. */
#import <Cocoa/Cocoa.h>
#include "gpui/platform.h"
#include <stdio.h>

#define CHECK(expr) do { if (!(expr)) { fprintf(stderr, "AppKit check failed at line %d\n", __LINE__); goto done; } } while (0)

int main(void) {
    @autoreleasepool {
        const gpui_platform_vtable_t *api = gpui_platform_macos();
        gpui_window_desc_t desc = {.title="GPUI-C AppKit fixture", .width=390, .height=640,
                                   .scale_factor=1, .platform=GPUI_PLATFORM_MACOS};
        gpui_platform_window_t *win = nullptr;
        gpui_allocator_t a = gpui_allocator_system();
        gpui_event_queue_t *queue = gpui_event_queue_create(32, a);
        NSWindow *host = nil;
        gpui_event_t ev;
        bool tab = false, text = false, resize = false;
        unsigned closes = 0;
        int result = 1;
        CHECK(queue && api->kind == GPUI_PLATFORM_MACOS);
        CHECK(api->create_window(&desc, a, &win) == GPUI_OK);
        CHECK(api->poll_events(win, queue, 0) == GPUI_OK);
        while (gpui_event_pop(queue, &ev)) {}
        for (NSWindow *candidate in [NSApp windows]) {
            if ([candidate.title isEqualToString:@"GPUI-C AppKit fixture"]) host = candidate;
        }
        CHECK(host && host.firstResponder == host.contentView);
        [host.contentView keyDown:[NSEvent keyEventWithType:NSEventTypeKeyDown
            location:NSZeroPoint modifierFlags:NSEventModifierFlagShift timestamp:0
            windowNumber:host.windowNumber context:nil characters:@"\x19"
            charactersIgnoringModifiers:@"\t" isARepeat:NO keyCode:0x30]];
        [host.contentView keyDown:[NSEvent keyEventWithType:NSEventTypeKeyDown
            location:NSZeroPoint modifierFlags:0 timestamp:0 windowNumber:host.windowNumber
            context:nil characters:@"ş" charactersIgnoringModifiers:@"ş" isARepeat:NO keyCode:0x29]];
        [host setContentSize:NSMakeSize(390, 240)];
        uint32_t pixels[4] = {0};
        CHECK(api->present_rgba8(win, pixels, 1, 1) == GPUI_OK);
        CHECK(api->present_rgba8(win, pixels, 2, 2) == GPUI_OK);
        [host displayIfNeeded];
        [host performClose:nil];
        for (unsigned i = 0; i < 3; ++i) {
            CHECK(api->poll_events(win, queue, 0) == GPUI_OK);
            while (gpui_event_pop(queue, &ev)) {
                if (ev.kind == GPUI_EVENT_KEY_DOWN && ev.key_code == 0x30)
                    tab = ev.text_len == 1 && ev.text[0] == '\t' && (ev.modifiers & GPUI_MOD_SHIFT);
                if (ev.kind == GPUI_EVENT_TEXT_INPUT) {
                    CHECK(!text && ev.text_len == 2 && (uint8_t)ev.text[0] == 0xc5 && (uint8_t)ev.text[1] == 0x9f);
                    text = true;
                }
                if (ev.kind == GPUI_EVENT_WINDOW_RESIZE) resize = ev.width == 390 && ev.height == 240;
                if (ev.kind == GPUI_EVENT_WINDOW_CLOSE) ++closes;
            }
        }
        CHECK(tab && text && resize && closes == 1);
        result = 0;
    done:
        if (win) api->destroy_window(win);
        if (queue) gpui_event_queue_destroy(queue);
        return result;
    }
}
