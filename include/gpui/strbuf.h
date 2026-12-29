#ifndef GPUI_STRBUF_H
#define GPUI_STRBUF_H

#include "gpui/config.h"

#include <stddef.h>
#include <stdint.h>
#include <string.h>

GPUI_EXTERN_C_BEGIN

/* =========================================================================
 * GPUI-C Zero-Format-Overhead Fast Buffer Writer (gpui_strbuf_t)
 * - Outperforms glibc snprintf & Rust fmt::Write on structured HTML/SVG/JSON/C export
 * - Bounds-checked, always NUL-terminated when cap > 0, 100% freestanding WASM-safe
 * ========================================================================= */
typedef struct gpui_strbuf {
    char  *buf;
    size_t len;
    size_t cap;
    bool   truncated;
} gpui_strbuf_t;

GPUI_INLINE void gpui_sb_init(gpui_strbuf_t *sb, char *buf, size_t cap) {
    sb->buf = buf;
    sb->len = 0U;
    sb->cap = cap;
    sb->truncated = false;
    if (buf != nullptr && cap > 0U) {
        buf[0] = '\0';
    }
}

GPUI_INLINE void gpui_sb_char(gpui_strbuf_t *sb, char c) {
    if (sb->len + 1U < sb->cap) {
        sb->buf[sb->len++] = c;
        sb->buf[sb->len] = '\0';
    } else {
        sb->truncated = true;
    }
}

GPUI_INLINE void gpui_sb_mem(gpui_strbuf_t *sb, const char *data, size_t n) {
    if (n == 0U || data == nullptr) {
        return;
    }
    if (sb->cap == 0U || sb->len + 1U >= sb->cap) {
        sb->truncated = true;
        return;
    }
    size_t avail = sb->cap - sb->len - 1U;
    if (n > avail) {
        n = avail;
        sb->truncated = true;
    }
    memcpy(sb->buf + sb->len, data, n);
    sb->len += n;
    sb->buf[sb->len] = '\0';
}

GPUI_INLINE void gpui_sb_str(gpui_strbuf_t *sb, const char *s) {
    if (s != nullptr) {
        gpui_sb_mem(sb, s, strlen(s));
    }
}

#define gpui_sb_lit(sb, lit) gpui_sb_mem((sb), ("" lit), sizeof("" lit) - 1U)

GPUI_API void gpui_sb_u32(gpui_strbuf_t *sb, uint32_t v);
GPUI_API void gpui_sb_u64(gpui_strbuf_t *sb, uint64_t v);
GPUI_API void gpui_sb_i32(gpui_strbuf_t *sb, int32_t v);
/* Fast fixed-point float writers (0 or 1 decimal place, no printf overhead) */
GPUI_API void gpui_sb_f32_0(gpui_strbuf_t *sb, float v);
GPUI_API void gpui_sb_f32_1(gpui_strbuf_t *sb, float v);
/* Hex RGBA formatters: #rrggbb or rgba(r,g,b,a) or 0xRRGGBBAA */
GPUI_API void gpui_sb_css_rgba(gpui_strbuf_t *sb, uint32_t rgba_be);
GPUI_API void gpui_sb_hex_u32(gpui_strbuf_t *sb, uint32_t v);
/* Escaped writers for HTML/SVG and JSON */
GPUI_API void gpui_sb_html_esc(gpui_strbuf_t *sb, const char *s);
GPUI_API void gpui_sb_json_esc(gpui_strbuf_t *sb, const char *s);

GPUI_EXTERN_C_END

#endif /* GPUI_STRBUF_H */
