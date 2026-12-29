#pragma once
#import <UIKit/UIKit.h>
#include "gpui/platform.h"

/* Main thread only. The platform window owns the returned view. The callback
 * receives touch events as they drain in poll_events, until window destruction. */
typedef void (*gpui_ios_input_fn)(const gpui_event_t *event, void *context);
GPUI_API UIView *gpui_ios_bind_view(gpui_platform_window_t *window, gpui_ios_input_fn input, void *context);
