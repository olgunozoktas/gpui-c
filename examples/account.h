#ifndef GPUI_EXAMPLE_ACCOUNT_H
#define GPUI_EXAMPLE_ACCOUNT_H
#include "gpui/gpui.h"

enum {
    ACCOUNT_EMAIL = 8301, ACCOUNT_PASSWORD, ACCOUNT_SUBMIT,
    ACCOUNT_EMAIL_ERROR, ACCOUNT_PASSWORD_ERROR, ACCOUNT_SUCCESS
};

typedef struct account {
    char email[128];
    size_t password_length; /* Offline demo only needs a count. */
    uint64_t pressed;
    bool email_error, password_error, success, dark;
    uint32_t painted_width, painted_height;
    float painted_scale;
} account_t;

void account_init(account_t *state);
bool account_replace_tail(account_t *state, uint64_t field, size_t erase,
                          const uint16_t *units, size_t length);
void account_paint(account_t *state, gpui_window_t *win);
bool account_event(account_t *state, gpui_window_t *win, const gpui_event_t *event);
#endif
