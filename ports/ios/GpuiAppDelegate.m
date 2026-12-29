#import <UIKit/UIKit.h>
#include "gpui/gpui.h"
#include "animated_dashboard_scene.h"

@interface GpuiAppDelegate : UIResponder <UIApplicationDelegate>
@property (strong, nonatomic) UIWindow *window;
@property (strong, nonatomic) CADisplayLink *displayLink;
@end

@implementation GpuiAppDelegate {
    gpui_app_t *_app;
    gpui_window_t *_win;
    gpui_dash_state_t _dash;
}

static void ios_render_cb(gpui_window_t *win, void *ctx) {
    gpui_dash_render(win, ctx);
}

static void ios_anim_cb(double dt_sec, uint64_t tok, void *ctx, bool *out_changed, bool *out_needs) {
    gpui_dash_step_anim(dt_sec, tok, ctx, out_changed, out_needs);
}

- (BOOL)application:(UIApplication *)application didFinishLaunchingWithOptions:(NSDictionary *)launchOptions {
    (void)application; (void)launchOptions;
    CGRect bounds = [UIScreen mainScreen].bounds;
    gpui_app_config_t cfg = gpui_app_config_default();
    _app = gpui_app_create(&cfg);
    gpui_window_desc_t wd = {
        .title = "GPUI-C iOS/iPadOS",
        .width = (uint32_t)bounds.size.width,
        .height = (uint32_t)bounds.size.height,
        .scale_factor = (float)[UIScreen mainScreen].scale,
        .target_hz = (uint32_t)[UIScreen mainScreen].maximumFramesPerSecond,
        .platform = GPUI_PLATFORM_IOS,
    };
    _win = gpui_window_create(_app, &wd);
    (void)gpui_dash_init(&_dash, gpui_allocator_system());
    if (UIAccessibilityIsReduceMotionEnabled()) {
        gpui_dash_set_reduced_motion(&_dash, true);
    }
    gpui_window_set_render_cb(_win, ios_render_cb, &_dash);
    gpui_window_set_animation_cb(_win, ios_anim_cb, &_dash);

    self.displayLink = [CADisplayLink displayLinkWithTarget:self selector:@selector(onDisplayLink:)];
    [self.displayLink addToRunLoop:[NSRunLoop mainRunLoop] forMode:NSRunLoopCommonModes];
    return YES;
}

- (void)onDisplayLink:(CADisplayLink *)link {
    if (_win == nullptr) { return; }
    bool rendered = false, needs = false;
    (void)gpui_window_step_frame_timed(_win, link.timestamp, 0xFF0C0E13U, &rendered, &needs);
}

- (void)applicationDidEnterBackground:(UIApplication *)application {
    (void)application;
    self.displayLink.paused = YES;
    if (_win != nullptr) {
        gpui_event_t ev = {.kind = GPUI_EVENT_APP_SUSPEND};
        (void)gpui_window_inject_event(_win, &ev);
    }
}

- (void)applicationWillEnterForeground:(UIApplication *)application {
    (void)application;
    if (_win != nullptr) {
        gpui_event_t ev = {.kind = GPUI_EVENT_APP_RESUME};
        (void)gpui_window_inject_event(_win, &ev);
    }
    self.displayLink.paused = NO;
}

- (void)applicationDidReceiveMemoryWarning:(UIApplication *)application {
    (void)application;
    if (_win != nullptr) {
        gpui_event_t ev = {.kind = GPUI_EVENT_MEMORY_WARNING};
        (void)gpui_window_inject_event(_win, &ev);
    }
}

- (void)applicationWillTerminate:(UIApplication *)application {
    (void)application;
    [self.displayLink invalidate];
    self.displayLink = nil;
    gpui_dash_destroy(&_dash);
    gpui_window_destroy(_win);
    gpui_app_destroy(_app);
    _win = nullptr;
    _app = nullptr;
}
@end
