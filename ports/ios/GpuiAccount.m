// Standalone, offline UIKit sample. Link examples/account.c and GPUI-C.
#import "GpuiIosView.h"
#import <QuartzCore/QuartzCore.h>
#include "ios_account.h"
#include <string.h>
#include <TargetConditionals.h>

@class GpuiAccountInput;
@interface GpuiAccount : UIResponder <UIApplicationDelegate>
@property (nonatomic, strong) UIWindow *window;
- (BOOL)activate:(uint64_t)node;
- (BOOL)hasText:(uint64_t)field;
- (void)edit:(uint64_t)field text:(NSString *)text;
@end

// Distinct first responders keep delayed delivery bound to the original field.
@interface GpuiAccountInput : UIView <UIKeyInput>
@property (nonatomic, weak) GpuiAccount *owner;
@property (nonatomic) uint64_t field;
@end

@implementation GpuiAccountInput
- (BOOL)canBecomeFirstResponder { return YES; }
- (BOOL)hasText { return [self.owner hasText:self.field]; }
- (void)insertText:(NSString *)text {
    if (self.isFirstResponder && text.length) [self.owner edit:self.field text:text];
}
- (void)deleteBackward {
    if (self.isFirstResponder) [self.owner edit:self.field text:nil];
}
- (BOOL)isSecureTextEntry { return self.field == ACCOUNT_PASSWORD; }
- (UIKeyboardType)keyboardType {
    return self.field == ACCOUNT_EMAIL ? UIKeyboardTypeEmailAddress : UIKeyboardTypeASCIICapable;
}
- (UIReturnKeyType)returnKeyType {
    return self.field == ACCOUNT_EMAIL ? UIReturnKeyNext : UIReturnKeyDone;
}
- (UITextAutocorrectionType)autocorrectionType { return UITextAutocorrectionTypeNo; }
- (UITextAutocapitalizationType)autocapitalizationType { return UITextAutocapitalizationTypeNone; }
- (UITextSpellCheckingType)spellCheckingType { return UITextSpellCheckingTypeNo; }
@end

@interface GpuiAccountElement : UIAccessibilityElement
@property (nonatomic, weak) GpuiAccount *owner;
@property (nonatomic) uint64_t node;
@end

@implementation GpuiAccountElement
- (BOOL)accessibilityActivate { return [self.owner activate:self.node]; }
@end

@implementation GpuiAccount {
    gpui_app_t *_app;
    gpui_window_t *_win;
    ios_account_t _host;
    UIView *_surface;
    CADisplayLink *_clock;
    GpuiAccountInput *_email, *_password;
    NSMutableDictionary<NSNumber *, GpuiAccountElement *> *_elements;
    uint64_t _revision, _lastFocus;
    BOOL _editing;
}

static bool accountInput(gpui_window_t *win, const gpui_event_t *ev, void *ctx) {
    GpuiAccount *owner = (__bridge GpuiAccount *)ctx;
    ios_account_t *host = &owner->_host;
    uint64_t down = host->form.pressed;
    bool handled = ios_account_send(host, win, ev);
    if (handled && ev->kind == GPUI_EVENT_POINTER_UP && down)
        owner->_editing = gpui_window_focused_id(win) != ACCOUNT_SUBMIT;
    return handled;
}

- (BOOL)current {
    if (!_win || !_host.ready || _clock.paused) return NO;
    CGSize size = _surface.bounds.size;
    return _host.form.painted_width == (uint32_t)size.width &&
           _host.form.painted_height == (uint32_t)size.height;
}

- (BOOL)activate:(uint64_t)node {
    if (![self current] || ![_surface.accessibilityElements containsObject:_elements[@(node)]] ||
        !ios_account_click(&_host, _win, node)) return NO;
    _editing = gpui_window_focused_id(_win) != ACCOUNT_SUBMIT;
    return YES;
}

- (BOOL)hasText:(uint64_t)field {
    if (![self current] || gpui_window_focused_id(_win) != field) return NO;
    return field == ACCOUNT_PASSWORD ? _host.form.password_length != 0 : _host.form.email[0] != 0;
}

- (void)edit:(uint64_t)field text:(NSString *)text {
    if (![self current]) return;
    if (!text) {
        ios_account_delete(&_host, _win, field);
    } else if ([text isEqualToString:@"\n"] || [text isEqualToString:@"\r"]) {
        if (ios_account_return(&_host, _win, field)) _editing = gpui_window_focused_id(_win) != ACCOUNT_SUBMIT;
    } else if (text.length < sizeof(_host.form.email)) {
        uint16_t units[sizeof(_host.form.email)];
        [text getCharacters:units range:NSMakeRange(0, text.length)];
        ios_account_insert(&_host, _win, field, units, text.length);
        for (NSUInteger i = 0; i < text.length; i++) ((volatile uint16_t *)units)[i] = 0;
    }
}

- (void)syncKeyboard {
    // A keyboard resize between down and up would cancel the pending press.
    if (_host.form.pressed) return;
    uint64_t focus = gpui_window_focused_id(_win);
    if (_editing && (focus == ACCOUNT_EMAIL || focus == ACCOUNT_PASSWORD)) {
        GpuiAccountInput *next = focus == ACCOUNT_EMAIL ? _email : _password;
        if (!next.isFirstResponder) [next becomeFirstResponder];
    } else {
        [_email resignFirstResponder];
        [_password resignFirstResponder];
    }
}

- (void)syncAccessibility {
    gpui_agent_snapshot_t snapshot = {0};
    if (gpui_window_agent_snapshot(_win, &snapshot) != GPUI_OK) {
        _surface.accessibilityElements = @[];
        _revision = 0;
        return;
    }
    if (_revision == snapshot.revision) return;
    _revision = snapshot.revision;
    NSMutableArray *visible = [NSMutableArray arrayWithCapacity:snapshot.count];
    GpuiAccountElement *focus = nil;
    for (uint32_t i = 0; i < snapshot.count; i++) {
        const gpui_a11y_node_t *node = &snapshot.nodes[i];
        NSNumber *key = @(node->id);
        GpuiAccountElement *item = _elements[key];
        if (!item) {
            item = [[GpuiAccountElement alloc] initWithAccessibilityContainer:_surface];
            item.owner = self;
            item.node = node->id;
            item.accessibilityIdentifier = [@"gpui.account." stringByAppendingString:key.stringValue];
            _elements[key] = item;
        }
        gpui_rect_f_t r = node->bounds;
        item.accessibilityFrameInContainerSpace = CGRectMake(r.x, r.y, r.w, r.h);
        item.accessibilityLabel = [NSString stringWithUTF8String:node->label];
        item.accessibilityValue = nil;
        item.accessibilityHint = node->role == GPUI_A11Y_TEXT_INPUT ?
            (node->id == ACCOUNT_PASSWORD ? @"Edit secure field" : @"Edit email field") : nil;
        item.accessibilityTraits = node->role == GPUI_A11Y_LABEL ?
            UIAccessibilityTraitStaticText : UIAccessibilityTraitButton;
        if (node->disabled) item.accessibilityTraits |= UIAccessibilityTraitNotEnabled;
        if (node->focused) focus = item;
        [visible addObject:item];
    }
    if (_lastFocus != focus.node || ![_surface.accessibilityElements isEqualToArray:visible]) {
        _lastFocus = focus.node;
        _surface.accessibilityElements = visible;
        UIAccessibilityPostNotification(UIAccessibilityLayoutChangedNotification, focus);
    }
}

#if GPUI_ACCOUNT_SMOKE && TARGET_OS_SIMULATOR
// Synthetic data only. Exercise the UIKit responders and exported elements,
// then require a new committed frame before reporting success to simctl.
- (void)smoke {
    static unsigned stage;
    // A leak on any published frame permanently fails this smoke run.
    if (stage > 4) return;
    for (GpuiAccountElement *item in _surface.accessibilityElements) {
        NSString *metadata = [NSString stringWithFormat:@"%@ %@ %@",
            item.accessibilityLabel, item.accessibilityHint, item.accessibilityIdentifier];
        if (item.accessibilityValue || [metadata containsString:@"sample@example.test"] ||
            [metadata containsString:@"00000000"]) {
            stage = 5;
            return;
        }
    }
    if (stage == 0) {
        if (![_elements[@(ACCOUNT_SUBMIT)] accessibilityActivate]) return;
    } else if (stage == 1) {
        if (!_email.isFirstResponder || !_host.form.email_error || !_host.form.password_error) return;
        [_email insertText:@"ş"];
        if (strcmp(_host.form.email, "ş") != 0) return;
        [_email deleteBackward];
        if (_host.form.email[0]) return;
        [_email insertText:@"sample@example.test"];
        [_email insertText:@"\n"];
    } else if (stage == 2) {
        if (!_password.isFirstResponder || !_password.isSecureTextEntry ||
            strcmp(_host.form.email, "sample@example.test") != 0) return;
        [_password insertText:@"00000000"];
    } else if (stage == 3) {
        if (!_password.isFirstResponder || _host.form.password_length != 8 ||
            ![_surface.accessibilityElements containsObject:_elements[@(ACCOUNT_PASSWORD)]]) return;
        [_password insertText:@"\n"];
    } else if (stage == 4) {
        if (!_host.form.success || _host.form.password_length != 0 ||
            ![_surface.accessibilityElements containsObject:_elements[@(ACCOUNT_SUCCESS)]]) return;
        NSString *token = NSProcessInfo.processInfo.environment[@"GPUI_SMOKE_TOKEN"];
        NSString *path = [NSTemporaryDirectory() stringByAppendingPathComponent:@"account-smoke"];
        [token writeToFile:path atomically:YES encoding:NSUTF8StringEncoding error:nil];
    } else return;
    stage++;
}
#endif

#if GPUI_ACCOUNT_CAPTURE && TARGET_OS_SIMULATOR
// Only the empty app view at its native framebuffer resolution. No screen,
// keyboard, status bar or other windows are included in this fixture.
- (void)capture {
    if (_host.form.email[0] || _host.form.password_length || _editing ||
        _host.form.dark != (GPUI_ACCOUNT_CAPTURE == 2)) return;
    NSString *token = NSProcessInfo.processInfo.environment[@"GPUI_SMOKE_TOKEN"];
    if (!token.length) return;
    [_surface.layer displayIfNeeded];
    UIGraphicsImageRendererFormat *format = [UIGraphicsImageRendererFormat defaultFormat];
    format.scale = 1;
    format.opaque = YES;
    UIGraphicsImageRenderer *renderer = [[UIGraphicsImageRenderer alloc]
        initWithSize:_surface.bounds.size format:format];
    NSData *png = [renderer PNGDataWithActions:^(UIGraphicsImageRendererContext *ctx) {
        [self->_surface.layer renderInContext:ctx.CGContext];
    }];
    NSString *dir = NSTemporaryDirectory();
    if (![png writeToFile:[dir stringByAppendingPathComponent:@"account.png"] atomically:YES]) return;
    [token writeToFile:[dir stringByAppendingPathComponent:@"account-smoke"]
            atomically:YES encoding:NSUTF8StringEncoding error:nil];
    _clock.paused = YES;
}
#endif

- (void)frame:(CADisplayLink *)link {
    bool rendered = false;
    if (!_win) return;
    BOOL dark = _surface.traitCollection.userInterfaceStyle == UIUserInterfaceStyleDark;
    if (_host.form.dark != (bool)dark) {
        _host.form.dark = dark;
        gpui_window_invalidate(_win);
    }
    if (gpui_window_step_frame(_win, 0, &rendered) != GPUI_OK ||
        (rendered && !ios_account_publish(&_host, _win))) {
        ios_account_reset(&_host);
        _surface.accessibilityElements = @[];
        _revision = 0;
        gpui_window_invalidate(_win);
        return;
    }
    if (!rendered || ![self current]) return;
    _surface.hidden = NO;
    [self syncAccessibility];
    [self syncKeyboard];
#if GPUI_ACCOUNT_SMOKE && TARGET_OS_SIMULATOR
    [self smoke];
#elif GPUI_ACCOUNT_CAPTURE && TARGET_OS_SIMULATOR
    [self capture];
#endif
}

- (GpuiAccountInput *)input:(uint64_t)field {
    GpuiAccountInput *view = [[GpuiAccountInput alloc] initWithFrame:CGRectZero];
    view.field = field;
    view.owner = self;
    view.isAccessibilityElement = NO;
    [_surface addSubview:view];
    return view;
}

- (BOOL)application:(UIApplication *)application didFinishLaunchingWithOptions:(NSDictionary *)options {
    CGRect bounds = UIScreen.mainScreen.bounds;
    _app = gpui_app_create(nullptr);
    if (!_app) return NO;
    // The view, pointer events and accessibility bounds use logical points.
    gpui_window_desc_t desc = {.title="GPUI Account", .platform=GPUI_PLATFORM_IOS,
        .width=(uint32_t)bounds.size.width, .height=(uint32_t)bounds.size.height,
        .scale_factor=1, .target_hz=60};
    _win = gpui_window_create(_app, &desc);
    if (_win && gpui_window_platform_kind(_win) == GPUI_PLATFORM_IOS)
        _surface = gpui_ios_bind_view(gpui_window_platform_window(_win), nullptr, nullptr);
    if (!_surface) {
        gpui_window_destroy(_win);
        gpui_app_destroy(_app);
        _win = nullptr;
        _app = nullptr;
        return NO;
    }
    account_init(&_host.form);
    gpui_window_set_render_cb(_win, ios_account_paint, &_host);
    gpui_window_set_event_handler(_win, accountInput, (__bridge void *)self);
    _elements = [NSMutableDictionary dictionary];
    _email = [self input:ACCOUNT_EMAIL];
    _password = [self input:ACCOUNT_PASSWORD];
    self.window = [[UIWindow alloc] initWithFrame:bounds];
    UIViewController *root = [[UIViewController alloc] init];
    self.window.rootViewController = root;
#if GPUI_ACCOUNT_CAPTURE && TARGET_OS_SIMULATOR
    self.window.overrideUserInterfaceStyle = GPUI_ACCOUNT_CAPTURE == 2 ?
        UIUserInterfaceStyleDark : UIUserInterfaceStyleLight;
    _surface.userInteractionEnabled = NO;
#endif
    root.view.backgroundColor = UIColor.systemBackgroundColor;
    [root.view addSubview:_surface];
    _surface.translatesAutoresizingMaskIntoConstraints = NO;
    UILayoutGuide *safe = root.view.safeAreaLayoutGuide;
    [NSLayoutConstraint activateConstraints:@[
        [_surface.leadingAnchor constraintEqualToAnchor:safe.leadingAnchor],
        [_surface.trailingAnchor constraintEqualToAnchor:safe.trailingAnchor],
        [_surface.topAnchor constraintEqualToAnchor:safe.topAnchor],
        [_surface.bottomAnchor constraintEqualToAnchor:root.view.keyboardLayoutGuide.topAnchor]
    ]];
    [self.window makeKeyAndVisible];
    _clock = [CADisplayLink displayLinkWithTarget:self selector:@selector(frame:)];
    [_clock addToRunLoop:NSRunLoop.mainRunLoop forMode:NSRunLoopCommonModes];
    return YES;
}

- (void)applicationWillResignActive:(UIApplication *)application {
    if (!_win) return;
    _clock.paused = YES;
    _surface.hidden = YES;
    ios_account_reset(&_host);
    _editing = NO;
    [self syncKeyboard];
    _surface.accessibilityElements = @[];
    _revision = 0;
}

- (void)applicationDidBecomeActive:(UIApplication *)application {
    if (!_win) return;
    gpui_window_invalidate(_win);
    _clock.paused = NO;
}

- (void)applicationWillTerminate:(UIApplication *)application {
    [_clock invalidate];
    _clock = nil;
    gpui_window_destroy(_win);
    gpui_app_destroy(_app);
    _win = nullptr;
    _app = nullptr;
}
@end

int main(int argc, char **argv) {
    @autoreleasepool {
        return UIApplicationMain(argc, argv, nil, NSStringFromClass(GpuiAccount.class));
    }
}
