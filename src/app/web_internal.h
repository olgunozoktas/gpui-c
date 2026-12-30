#ifndef GPUI_WEB_INTERNAL_H
#define GPUI_WEB_INTERNAL_H

#include "gpui/app.h"

/* Run the initial t=0 update without submitting the default gallery. */
gpui_status_t gpui_window_prime_web(gpui_window_t *win);

#endif
