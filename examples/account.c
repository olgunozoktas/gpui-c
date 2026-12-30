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

static bool same_view(const account_t *a, uint32_t w, uint32_t h, float scale) {
    return a->painted_width == w && a->painted_height == h && a->painted_scale == scale;
}

static uint64_t hit(const account_t *a, gpui_window_t *win, const gpui_event_t *ev) {
    uint32_t w, h;
    float scale;
    gpui_window_get_size(win, &w, &h, &scale);
    /* Events drain before paint. The previous agent bounds may be stale. */
    if (!same_view(a, w, h, scale)) return 0;
    for (uint64_t id = ACCOUNT_EMAIL; id <= ACCOUNT_SUBMIT; ++id) {
        const gpui_a11y_node_t *node = gpui_window_agent_find(win, id);
        if (!node || node->disabled) continue;
        gpui_rect_f_t b = node->bounds;
        if (ev->x >= b.x && ev->x < b.x + b.w && ev->y >= b.y && ev->y < b.y + b.h) return id;
    }
    return 0;
}

static bool portable_scalar(unsigned cp) {
    if (cp < 128) return cp >= 32 && cp <= 126;
    const size_t extras = sizeof(ui_extra) / sizeof(ui_extra[0]);
    for (size_t k = 0; k < extras; ++k) if (ui_extra[k] == cp) return true;
    return false;
}

/* The portable repertoire is entirely BMP. Validate the complete update
 * before mutating either field. Password edits only change the count. */
bool account_replace_tail(account_t *a, uint64_t field, size_t erase,
                          const uint16_t *units, size_t length) {
    if ((field != ACCOUNT_EMAIL && field != ACCOUNT_PASSWORD) ||
        length >= sizeof(a->email) || erase >= sizeof(a->email) || (length && !units)) return false;
    bool email = field == ACCOUNT_EMAIL;
    size_t n = email ? strlen(a->email) : a->password_length;
    if (!length && (!erase || !n)) return true;
    while (erase && n) {
        --erase;
        --n;
        if (email) while (n && ((unsigned char)a->email[n] & 0xc0U) == 0x80U) --n;
    }
    size_t end = n;
    for (size_t i = 0; i < length; ++i) {
        unsigned cp = units[i];
        if (!portable_scalar(cp)) return false;
        end += !email || cp < 128 ? 1U : cp < 2048 ? 2U : 3U;
        if (end >= sizeof(a->email)) return false;
    }
    if (email) {
        for (size_t i = 0; i < length; ++i) {
            unsigned cp = units[i];
            if (cp < 128) a->email[n++] = (char)cp;
            else {
                if (cp < 2048) a->email[n++] = (char)(0xc0U | (cp >> 6));
                else {
                    a->email[n++] = (char)(0xe0U | (cp >> 12));
                    a->email[n++] = (char)(0x80U | ((cp >> 6) & 63U));
                }
                a->email[n++] = (char)(0x80U | (cp & 63U));
            }
        }
        memset(a->email + n, 0, sizeof(a->email) - n);
        a->email_error = false;
    } else {
        a->password_length = end;
        a->password_error = false;
    }
    a->success = false;
    return true;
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
        if (!portable_scalar(cp)) return 0;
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
        a->pressed = ev->button <= 1 ? hit(a, win, ev) : 0;
        if (a->pressed) gpui_window_set_focus(win, a->pressed);
        return a->pressed != 0;
    case GPUI_EVENT_POINTER_UP:
        if (ev->button <= 1 && a->pressed == ACCOUNT_SUBMIT && hit(a, win, ev) == ACCOUNT_SUBMIT)
            validate(a, win);
        a->pressed = 0;
        return true;
    case GPUI_EVENT_WINDOW_RESIZE:
        a->painted_width = 0;
        a->pressed = 0;
        return false;
    case GPUI_EVENT_POINTER_CANCEL:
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

static void logo(gpui_window_t *win, const gpui_theme_t *t, float x, float y, float size) {
    float unit = size / 32;
    box(win, (gpui_rect_f_t){x,y,size,size}, 9*unit, t->accent_primary, 0);
    for (int i = 0; i < 3; ++i) {
        float bar = (i == 1 ? 18 : 10)*unit;
        box(win, (gpui_rect_f_t){x+(8+6*(float)i)*unit,y+16*unit-bar/2,4*unit,bar},
            2*unit, t->accent_primary_fg, 0);
    }
}

typedef struct account_layout {
    gpui_rect_f_t card, submit, fields[2], feedback[2], status;
    bool tall, wide, inline_errors, header;
} account_layout_t;

/* Reserve all feedback slots up front. Validation never moves a target. */
static account_layout_t layout(float width, float height, float s) {
    account_layout_t l = {0};
    l.tall = height >= 480*s;
    l.wide = !l.tall && width/560 >= s;
    l.inline_errors = !l.tall && !l.wide && height < 320*s;
    l.header = !l.wide || height >= 216*s;
    float card = fminf((l.wide ? 784 : 432)*s, width - 24*s);
    float ch = l.tall ? 448*s : fminf((l.wide ? 248 : 368)*s, height - 12*s);
    float x = roundf((width-card)/2), y = roundf((height-ch)/2);
    float pad = (l.wide ? 20 : card < 360*s ? 18 : 32)*s;
    float left = x + pad, span = card - 2*pad;
    l.card = (gpui_rect_f_t){x,y,card,ch};
    float first, step;
    if (l.tall) {
        first = y + 156*s;
        step = 94*s;
        l.submit = (gpui_rect_f_t){left,y+348*s,span,46*s};
        l.status = (gpui_rect_f_t){left,y+405*s,span,20*s};
    } else if (l.wide) {
        float spare = ch - (l.header ? 204 : 148)*s;
        first = y + (l.header ? 62 : 7)*s + spare*0.3f;
        step = 0;
        float bottom = y + ch - 50*s - spare*0.3f;
        l.submit = (gpui_rect_f_t){left+span-160*s,bottom,160*s,44*s};
        l.status = (gpui_rect_f_t){left,bottom+14*s,span-176*s,18*s};
    } else {
        float spare = ch - (l.inline_errors ? 228 : 308)*s;
        first = y + (l.inline_errors ? 34 : 50)*s + spare*0.3f;
        step = (l.inline_errors ? 68 : 96)*s + spare*0.2f;
        l.submit = (gpui_rect_f_t){left,y+ch-(l.inline_errors ? 52 : 60)*s-spare*0.2f,span,44*s};
        l.status = (gpui_rect_f_t){left+108*s,y+(l.inline_errors ? 11 : 19)*s,span-108*s,18*s};
    }
    float fw = l.wide ? (span-20*s)/2 : span;
    for (int i = 0; i < 2; ++i) {
        float fx = left + (l.wide && i ? fw+20*s : 0);
        float top = first + (float)i*step;
        float label = (l.inline_errors ? 20 : l.wide ? 19 : 23)*s;
        l.fields[i] = (gpui_rect_f_t){fx,top+label,fw,44*s};
        l.feedback[i] = l.inline_errors
            ? (gpui_rect_f_t){fx+112*s,top+1*s,fw-112*s,18*s}
            : (gpui_rect_f_t){fx,top+(l.wide ? 69 : 72)*s,fw,18*s};
    }
    return l;
}

void account_paint(account_t *a, gpui_window_t *win) {
    uint32_t w, h;
    float scale;
    gpui_window_get_size(win, &w, &h, &scale);
    if (!same_view(a, w, h, scale)) a->pressed = 0;
    a->painted_width = w;
    a->painted_height = h;
    a->painted_scale = scale;
    float width = (float)w, height = (float)h;
    float stacked = fminf(width/320, height/240);
    float landscape = fminf(width/560, height/160);
    float s = fminf(fmaxf(1, scale), fmaxf(stacked, landscape));
    if (s <= 0) return;
    account_layout_t l = layout(width, height, s);
    gpui_theme_t t = a->dark ? gpui_kit_theme_dark() : gpui_kit_theme_light();
    t.font_size_md *= s;
    t.font_size_sm *= s;
    t.font_size_lg *= s;
    t.radius_md *= s;
    float left = l.fields[0].x, y = l.card.y;
    box(win, (gpui_rect_f_t){0,0,width,height}, 0, t.bg_canvas, 0);
    box(win, l.card, t.radius_lg*s, t.bg_surface, t.border_subtle);
    if (l.tall) {
        logo(win, &t, left, y+28*s, 32*s);
        text(win,left+44*s,y+35*s,14*s,t.text_secondary,"GPUI-C   /   Account");
        text(win,left,y+78*s,26*s,t.text_primary,"Sign in");
        text(win,left,y+116*s,13*s,t.text_secondary,"Offline demo. Use sample data.");
    } else if (l.header) {
        float size = (l.inline_errors ? 20 : 28)*s;
        float top = y + (l.inline_errors ? 7 : 13)*s;
        logo(win, &t, left, top, size);
        text(win,left+size+8*s,top+(l.inline_errors ? 1 : 5)*s,16*s,t.text_primary,"Sign in");
    }
    if (!gpui_window_focused_id(win)) gpui_window_set_focus(win, ACCOUNT_EMAIL);
    gpui_widget_ctx_t ctx = {.win=win,.theme=&t,.pointer_x=-1,.pointer_y=-1};
    if (a->pressed == ACCOUNT_SUBMIT) {
        ctx.pointer_x = l.submit.x;
        ctx.pointer_y = l.submit.y;
        ctx.pointer_down = true;
    }
    if (gpui_kit_button(&ctx, ACCOUNT_SUBMIT, l.submit, "Sign in", GPUI_BTN_PRIMARY, false))
        validate(a, win);
    char mask[sizeof(a->email)];
    memset(mask, '*', a->password_length);
    mask[a->password_length] = 0;
    for (unsigned i = 0; i < 2; ++i) {
        gpui_rect_f_t field = l.fields[i];
        uint64_t id = i ? ACCOUNT_PASSWORD : ACCOUNT_EMAIL;
        const char *label = i ? "Password" : "Email address";
        bool invalid = i ? a->password_error : a->email_error;
        text(win,field.x,field.y-(l.inline_errors ? 20 : l.wide ? 19 : 23)*s,14*s,t.text_primary,label);
        gpui_kit_field(&ctx,id,field,label,i ? mask : a->email,
                       i ? "At least 8 characters" : "you@example.com",invalid);
        if (invalid) {
            uint32_t danger = a->dark ? gpui_rgba8(255,145,157,255) : t.accent_danger;
            const char *error = i ? "Use at least 8 characters." : "Enter a valid email address.";
            if (l.inline_errors) error = i ? "Min. 8 characters" : "Invalid address";
            message(win,i ? ACCOUNT_PASSWORD_ERROR : ACCOUNT_EMAIL_ERROR,id,
                    l.feedback[i],12*s,danger,error);
        }
    }
    if (a->success)
        message(win,ACCOUNT_SUCCESS,0,l.status,l.tall ? 13*s : 12*s,t.text_primary,
                l.tall || l.wide ? "Valid input. Nothing was sent." : "Valid. Nothing sent.");
    else if (!l.tall)
        text(win,l.status.x,l.status.y,12*s,t.text_secondary,
             l.wide ? "Offline demo. Use sample data." : "Offline demo");
}
