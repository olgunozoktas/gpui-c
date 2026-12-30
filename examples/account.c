#include "account.h"
#include "../src/text/ui_codepoints.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

void account_init(account_t *a) {
    *a = (account_t){.dark = true};
}

/* Minimal demo syntax, with no address lookup or authentication. */
static bool address_valid(const char *email) {
    const char *at = strchr(email, '@');
    if (!at || at == email || strchr(at + 1, '@') || strchr(email, ' ')) return false;
    const char *dot = strrchr(at + 1, '.');
    return dot && dot > at + 1 && dot[1] && at[1] != '.' && at[-1] != '.' &&
           email[0] != '.' && !strstr(email, "..");
}

static void validate(account_t *a, gpui_window_t *win) {
    a->email_error = !address_valid(a->email);
    a->password_error = a->password_length < 8;
    a->success = !a->email_error && !a->password_error;
    if (a->success) a->password_length = 0;
    gpui_window_set_focus(win, a->email_error ? ACCOUNT_EMAIL :
                              a->password_error ? ACCOUNT_PASSWORD : ACCOUNT_SUBMIT);
}

static uint64_t hit(gpui_window_t *win, const gpui_event_t *ev) {
    for (uint64_t id = ACCOUNT_EMAIL; id <= ACCOUNT_SUBMIT; ++id) {
        const gpui_a11y_node_t *node = gpui_window_agent_find(win, id);
        if (!node || node->disabled) continue;
        gpui_rect_f_t b = node->bounds;
        if (ev->x >= b.x && ev->x < b.x + b.w && ev->y >= b.y && ev->y < b.y + b.h) return id;
    }
    return 0;
}

/* The offline form accepts only scalars we can display on every host.
 * Check the complete event before touching either field or its errors.
 * Every non-ASCII entry in the portable subset fits in two or three bytes. */
static size_t portable_count(const gpui_event_t *ev) {
    const unsigned char *bytes = (const unsigned char *)ev->text;
    size_t len = ev->text_len, count = 0;
    if (len > sizeof(ev->text)) return 0;
    for (size_t i = 0; i < len; ++count) {
        unsigned lead = bytes[i++];
        if (lead >= 32 && lead <= 126) continue;
        if (lead < 0xc2 || lead > 0xef) return 0;
        unsigned tail = lead < 0xe0 ? 1U : 2U;
        if (len - i < tail) return 0;
        unsigned cp = lead & (tail == 1 ? 31U : 15U);
        for (unsigned j = 0; j < tail; ++j) {
            unsigned byte = bytes[i++];
            if ((byte & 0xc0U) != 0x80U) return 0;
            cp = (cp << 6U) | (byte & 63U);
        }
        if (tail == 2 && cp < 0x800) return 0;
        const size_t extras = sizeof(ui_extra) / sizeof(ui_extra[0]);
        size_t k = 0;
        while (k < extras && ui_extra[k] < cp) ++k;
        if (k == extras || ui_extra[k] != cp) return 0;
    }
    return count;
}

static bool edit(account_t *a, uint64_t id, const gpui_event_t *ev, bool erase) {
    if (id != ACCOUNT_EMAIL && id != ACCOUNT_PASSWORD) return false;
    bool email = id == ACCOUNT_EMAIL;
    size_t n = email ? strlen(a->email) : a->password_length;
    if (erase) {
        if (!n) return true;
        --n;
        if (email) {
            while (n && ((unsigned char)a->email[n] & 0xc0U) == 0x80U) --n;
        }
    } else {
        size_t count = portable_count(ev);
        size_t added = email ? ev->text_len : count;
        if (!count || added >= sizeof(a->email) - n) return false;
        if (email) memcpy(a->email + n, ev->text, added);
        n += added;
    }
    if (id == ACCOUNT_EMAIL) {
        a->email[n] = 0;
        a->email_error = false;
    } else {
        a->password_length = n;
        a->password_error = false;
    }
    a->success = false;
    return true;
}

bool account_event(account_t *a, gpui_window_t *win, const gpui_event_t *ev) {
    uint64_t id = gpui_window_focused_id(win);
    if (!id) id = ACCOUNT_EMAIL;
    switch (ev->kind) {
    case GPUI_EVENT_POINTER_DOWN:
        a->pressed = ev->button <= 1 ? hit(win, ev) : 0;
        if (a->pressed) gpui_window_set_focus(win, a->pressed);
        return a->pressed != 0;
    case GPUI_EVENT_POINTER_UP:
        if (ev->button <= 1 && a->pressed == ACCOUNT_SUBMIT && hit(win, ev) == ACCOUNT_SUBMIT)
            validate(a, win);
        a->pressed = 0;
        return true;
    case GPUI_EVENT_POINTER_CANCEL:
    case GPUI_EVENT_WINDOW_RESIZE:
    case GPUI_EVENT_FOCUS_CHANGE:
    case GPUI_EVENT_APP_SUSPEND:
        a->pressed = 0;
        return false;
    case GPUI_EVENT_TEXT_INPUT:
        if (id == ACCOUNT_SUBMIT && ev->text_len == 1 && ev->text[0] == ' ') {
            validate(a, win);
            return true;
        }
        return edit(a, id, ev, false);
    case GPUI_EVENT_KEY_DOWN: {
        if (ev->modifiers & (GPUI_MOD_CTRL | GPUI_MOD_ALT | GPUI_MOD_SUPER)) return false;
        uint32_t key = ev->text_len == 1 ? (uint8_t)ev->text[0] :
                       gpui_window_platform_kind(win) == GPUI_PLATFORM_HEADLESS ? ev->key_code : 0;
        if (key == '\t') {
            bool back = (ev->modifiers & GPUI_MOD_SHIFT) != 0;
            gpui_window_set_focus(win, back ? (id == ACCOUNT_EMAIL ? ACCOUNT_SUBMIT : id - 1)
                                            : (id == ACCOUNT_SUBMIT ? ACCOUNT_EMAIL : id + 1));
            return true;
        }
        if (key == '\r' || key == '\n') {
            validate(a, win);
            return true;
        }
        return key == '\b' && edit(a, id, ev, true);
    }
    default: return false;
    }
}

static void box(gpui_window_t *win, gpui_rect_f_t b, float radius, uint32_t fill, uint32_t border) {
    gpui_quad_t q = {.bounds=b, .bg_rgba=fill, .corner_radius=radius,
                     .border_width=border ? 1 : 0, .border_rgba=border};
    (void)gpui_scene_push_quad(gpui_window_scene(win), &q);
}

static void text(gpui_window_t *win, float x, float y, float size, uint32_t color, const char *s) {
    (void)gpui_window_paint_text(win, x, y, s, strlen(s), size, color);
}

static void message(gpui_window_t *win, uint64_t id, uint64_t parent, gpui_rect_f_t b,
                    float size, uint32_t color, const char *s) {
    gpui_a11y_node_t node = {.id=id, .parent_id=parent, .role=GPUI_A11Y_LABEL, .bounds=b};
    snprintf(node.label, sizeof(node.label), "%s", s);
    (void)gpui_window_agent_emit(win, &node);
    text(win, b.x, b.y, size, color, s);
}

void account_paint(account_t *a, gpui_window_t *win) {
    uint32_t w, h;
    float scale;
    gpui_window_get_size(win, &w, &h, &scale);
    float width = (float)w, height = (float)h;
    float s = fminf(fmaxf(1, scale), fminf(width / 320, height / 480));
    if (s <= 0) return;
    gpui_theme_t t = a->dark ? gpui_kit_theme_dark() : gpui_kit_theme_light();
    t.font_size_md *= s;
    t.font_size_sm *= s;
    t.font_size_lg *= s;
    t.radius_md *= s;
    float card = fminf(432*s, width - 24*s);
    float x = roundf((width-card)/2), y = roundf((height-448*s)/2);
    float pad = card < 360*s ? 18*s : 32*s;
    float left = x + pad, span = card - 2*pad;
    box(win, (gpui_rect_f_t){0,0,width,height}, 0, t.bg_canvas, 0);
    box(win, (gpui_rect_f_t){x,y,card,448*s}, t.radius_lg*s, t.bg_surface, t.border_subtle);
    box(win, (gpui_rect_f_t){left,y+28*s,32*s,32*s}, 9*s, t.accent_primary, 0);
    for (int i=0; i<3; ++i) {
        float bar = (i == 1 ? 18 : 10)*s;
        box(win, (gpui_rect_f_t){left+(8+6*(float)i)*s,y+44*s-bar/2,4*s,bar},
            2*s, t.accent_primary_fg, 0);
    }
    text(win,left+44*s,y+35*s,14*s,t.text_secondary,"GPUI-C   /   Account");
    text(win,left,y+78*s,26*s,t.text_primary,"Sign in");
    text(win,left,y+116*s,13*s,t.text_secondary,"Offline demo. Use sample data.");
    if (!gpui_window_focused_id(win)) gpui_window_set_focus(win, ACCOUNT_EMAIL);
    gpui_widget_ctx_t ctx = {.win=win,.theme=&t,.pointer_x=-1,.pointer_y=-1};
    gpui_rect_f_t submit = {left,y+348*s,span,46*s};
    if (a->pressed == ACCOUNT_SUBMIT) {
        ctx.pointer_x = left;
        ctx.pointer_y = submit.y;
        ctx.pointer_down = true;
    }
    /* Process an agent submission before emitting validation results. */
    if (gpui_kit_button(&ctx, ACCOUNT_SUBMIT, submit, "Sign in", GPUI_BTN_PRIMARY, false))
        validate(a, win);
    char mask[sizeof(a->email)];
    memset(mask, '*', a->password_length);
    mask[a->password_length] = 0;
    for (unsigned i = 0; i < 2; ++i) {
        float top = y + (156 + 94*(float)i)*s;
        uint64_t id = i ? ACCOUNT_PASSWORD : ACCOUNT_EMAIL;
        const char *label = i ? "Password" : "Email address";
        bool invalid = i ? a->password_error : a->email_error;
        text(win,left,top,14*s,t.text_primary,label);
        gpui_kit_field(&ctx,id,(gpui_rect_f_t){left,top+23*s,span,44*s},label,
                       i ? mask : a->email, i ? "At least 8 characters" : "you@example.com",invalid);
        if (invalid) {
            uint32_t danger = a->dark ? gpui_rgba8(255,145,157,255) : t.accent_danger;
            message(win,i ? ACCOUNT_PASSWORD_ERROR : ACCOUNT_EMAIL_ERROR,id,
                    (gpui_rect_f_t){left,top+72*s,span,18*s},12*s,danger,
                    i ? "Use at least 8 characters." : "Enter a valid email address.");
        }
    }
    if (a->success)
        message(win,ACCOUNT_SUCCESS,0,(gpui_rect_f_t){left,y+405*s,span,20*s},
                13*s,t.text_primary,"Valid input. Nothing was sent.");
}
