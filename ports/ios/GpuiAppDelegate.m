#import "GpuiIosView.h"
#import <QuartzCore/QuartzCore.h>
#include "gpui/gpui.h"
#include "animated_dashboard_scene.h"

@interface GpuiAppDelegate : UIResponder <UIApplicationDelegate>
@property (strong, nonatomic) UIWindow *window;
@property (strong, nonatomic) CADisplayLink *displayLink;
- (BOOL)activateNode:(uint64_t)nodeID;
@end

@interface GpuiDashboardElement : UIAccessibilityElement
@property (nonatomic, weak) GpuiAppDelegate *owner;
@property (nonatomic) uint64_t nodeID;
@end

@implementation GpuiDashboardElement
- (BOOL)accessibilityActivate {
    return [self.owner activateNode:self.nodeID];
}
@end

static void ios_input_cb(const gpui_event_t *event, void *ctx) {
    gpui_dash_state_t *dash = ctx;
    switch (event->kind) {
        case GPUI_EVENT_POINTER_DOWN:
            dash->ptr_down = true;
            break;
        case GPUI_EVENT_POINTER_MOVE:
            break;
        case GPUI_EVENT_POINTER_UP:
            dash->ptr_clicked = dash->ptr_down;
            dash->ptr_down = false;
            break;
        case GPUI_EVENT_POINTER_CANCEL:
            dash->ptr_down = dash->ptr_clicked = false;
            dash->ptr_x = dash->ptr_y = -1.0f;
            return;
        default:
            return;
    }
    dash->ptr_x = event->x;
    dash->ptr_y = event->y;
}

static bool actionable(const gpui_a11y_node_t *node) {
    return node->role == GPUI_A11Y_BUTTON || node->role == GPUI_A11Y_SWITCH;
}

@implementation GpuiAppDelegate {
    gpui_app_t *_app;
    gpui_window_t *_win;
    gpui_dash_state_t _dash;
    uint64_t _publishedRevision;
    BOOL _publishedExpanded;
    UIView *_surface;
    NSMutableDictionary<NSNumber *, GpuiDashboardElement *> *_elements;
}

static void ios_render_cb(gpui_window_t *win, void *ctx) {
    gpui_dash_render(win, ctx);
    ((gpui_dash_state_t *)ctx)->ptr_clicked = false;
}

static void ios_anim_cb(double dt_sec, uint64_t tok, void *ctx, bool *out_changed, bool *out_needs) {
    gpui_dash_step_anim(dt_sec, tok, ctx, out_changed, out_needs);
}

- (BOOL)activateNode:(uint64_t)nodeID {
    GpuiDashboardElement *item = _elements[@(nodeID)];
    if (!_win || !item || ![_surface.accessibilityElements containsObject:item] ||
        _dash.ptr_down || _dash.ptr_clicked) { return NO; }
    const gpui_a11y_node_t *node = gpui_window_agent_find(_win, nodeID);
    if (!node || node->disabled || !actionable(node)) { return NO; }
    gpui_rect_f_t rect = node->bounds;
    gpui_event_t tap = {.kind = GPUI_EVENT_POINTER_DOWN, .button = 1,
                        .x = rect.x + rect.w / 2, .y = rect.y + rect.h / 2};
    ios_input_cb(&tap, &_dash);
    tap.kind = GPUI_EVENT_POINTER_UP;
    ios_input_cb(&tap, &_dash);
    gpui_window_invalidate(_win);
    return YES;
}

- (void)syncAccessibility {
    gpui_agent_snapshot_t snapshot = {0};
    if (gpui_window_agent_snapshot(_win, &snapshot) != GPUI_OK) {
        _surface.accessibilityElements = @[];
        _publishedRevision = 0;
        return;
    }
    if (snapshot.revision == _publishedRevision && _publishedExpanded == _dash.sidebar_expanded) return;
    _publishedRevision = snapshot.revision;
    _publishedExpanded = _dash.sidebar_expanded;
    NSMutableArray<GpuiDashboardElement *> *visible = [NSMutableArray arrayWithCapacity:snapshot.count];
    GpuiDashboardElement *focus = nil;
    BOOL modal = NO;
    for (uint32_t i = 0; i < snapshot.count; ++i) {
        const gpui_a11y_node_t *node = &snapshot.nodes[i];
        NSNumber *key = @(node->id);
        GpuiDashboardElement *item = _elements[key];
        if (!item) {
            item = [[GpuiDashboardElement alloc] initWithAccessibilityContainer:_surface];
            item.owner = self;
            item.nodeID = node->id;
            item.accessibilityIdentifier = [NSString stringWithFormat:@"gpui.dashboard.%llu",
                                            (unsigned long long)node->id];
            _elements[key] = item;
        }
        gpui_rect_f_t r = node->bounds;
        item.accessibilityFrameInContainerSpace = CGRectMake(r.x, r.y, r.w, r.h);
        item.accessibilityLabel = [NSString stringWithUTF8String:node->label];
        UIAccessibilityTraits traits = actionable(node) ? UIAccessibilityTraitButton : UIAccessibilityTraitStaticText;
        if (node->disabled) { traits |= UIAccessibilityTraitNotEnabled; }
        if (node->role == GPUI_A11Y_DIALOG) {
            // The dashboard emits the dialog after any covered controls.
            [visible removeAllObjects];
            focus = nil;
            traits |= UIAccessibilityTraitHeader;
            modal = YES;
        }
        item.accessibilityValue = nil;
        if (node->role == GPUI_A11Y_SWITCH) {
            if (@available(iOS 17.0, *)) { traits |= UIAccessibilityTraitToggleButton; }
            item.accessibilityValue = node->checked ? @"On" : @"Off";
        } else if (node->id == 100U) {
            item.accessibilityLabel = @"Toggle Sidebar";
            item.accessibilityValue = _dash.sidebar_expanded ? @"Expanded" : @"Collapsed";
        }
        item.accessibilityTraits = traits;
        if (node->focused) { focus = item; }
        [visible addObject:item];
    }
    if (![_surface.accessibilityElements isEqualToArray:visible]) {
        _surface.accessibilityViewIsModal = modal;
        _surface.accessibilityElements = visible;
        UIAccessibilityPostNotification(UIAccessibilityLayoutChangedNotification, focus ? focus : visible.firstObject);
    }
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
    if (!_win || gpui_window_platform_kind(_win) != GPUI_PLATFORM_IOS ||
        gpui_dash_init(&_dash, gpui_allocator_system()) != GPUI_OK) {
        gpui_window_destroy(_win);
        gpui_app_destroy(_app);
        _win = nullptr;
        _app = nullptr;
        return NO;
    }
    _surface = gpui_ios_bind_view(gpui_window_platform_window(_win), ios_input_cb, &_dash);
    _surface.isAccessibilityElement = NO;
    _elements = [NSMutableDictionary dictionary];
    self.window = [[UIWindow alloc] initWithFrame:bounds];
    UIViewController *root = [[UIViewController alloc] init];
    self.window.rootViewController = root;
    root.view.backgroundColor = UIColor.systemBackgroundColor;
    [root.view addSubview:_surface];
    _surface.translatesAutoresizingMaskIntoConstraints = NO;
    UILayoutGuide *safe = root.view.safeAreaLayoutGuide;
    [NSLayoutConstraint activateConstraints:@[
        [_surface.leadingAnchor constraintEqualToAnchor:safe.leadingAnchor],
        [_surface.trailingAnchor constraintEqualToAnchor:safe.trailingAnchor],
        [_surface.topAnchor constraintEqualToAnchor:safe.topAnchor],
        [_surface.bottomAnchor constraintEqualToAnchor:safe.bottomAnchor]
    ]];
    [self.window makeKeyAndVisible];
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
    uint64_t actionCount = _dash.action_count;
    bool dark = _dash.dark_mode;
    if (gpui_window_step_frame_timed(_win, link.timestamp, 0xFF0C0E13U, &rendered, &needs) == GPUI_OK && rendered) {
        [self syncAccessibility];
        if (dark != _dash.dark_mode || actionCount != _dash.action_count) { gpui_window_invalidate(_win); }
    }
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
    _surface.accessibilityElements = nil;
    _elements = nil;
    if (_win) { gpui_dash_destroy(&_dash); }
    gpui_window_destroy(_win);
    gpui_app_destroy(_app);
    _win = nullptr;
    _app = nullptr;
}
@end
