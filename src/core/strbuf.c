#include "gpui/strbuf.h"

#include <math.h>

/* Two-digit decimal lookup table for fast integer formatting (no division-by-10 per single digit) */
static const char kDigits200[200] =
    "0001020304050607080910111213141516171819"
    "2021222324252627282930313233343536373839"
    "4041424344454647484950515253545556575859"
    "6061626364656667686970717273747576777879"
    "8081828384858687888990919293949596979899";

static const char kHexLower[16] = "0123456789abcdef";
static const char kHexUpper[16] = "0123456789ABCDEF";

void gpui_sb_u32(gpui_strbuf_t *sb, uint32_t v) {
    char tmp[16];
    char *p = tmp + sizeof(tmp);
    while (v >= 100U) {
        uint32_t q = v / 100U;
        uint32_t r = (v - q * 100U) * 2U;
        v = q;
        *--p = kDigits200[r + 1U];
        *--p = kDigits200[r];
    }
    if (v >= 10U) {
        uint32_t r = v * 2U;
        *--p = kDigits200[r + 1U];
        *--p = kDigits200[r];
    } else {
        *--p = (char)('0' + v);
    }
    gpui_sb_mem(sb, p, (size_t)((tmp + sizeof(tmp)) - p));
}

void gpui_sb_u64(gpui_strbuf_t *sb, uint64_t v) {
    if (v <= UINT32_MAX) {
        gpui_sb_u32(sb, (uint32_t)v);
        return;
    }
    char tmp[24];
    char *p = tmp + sizeof(tmp);
    while (v >= 100ULL) {
        uint64_t q = v / 100ULL;
        uint32_t r = (uint32_t)((v - q * 100ULL) * 2ULL);
        v = q;
        *--p = kDigits200[r + 1U];
        *--p = kDigits200[r];
    }
    if (v >= 10ULL) {
        uint32_t r = (uint32_t)(v * 2ULL);
        *--p = kDigits200[r + 1U];
        *--p = kDigits200[r];
    } else {
        *--p = (char)('0' + v);
    }
    gpui_sb_mem(sb, p, (size_t)((tmp + sizeof(tmp)) - p));
}

void gpui_sb_i32(gpui_strbuf_t *sb, int32_t v) {
    if (v < 0) {
        gpui_sb_char(sb, '-');
        uint32_t uv = (uint32_t)(-(v + 1)) + 1U;
        gpui_sb_u32(sb, uv);
    } else {
        gpui_sb_u32(sb, (uint32_t)v);
    }
}

void gpui_sb_f32_0(gpui_strbuf_t *sb, float v) {
    if (!GPUI_ISFINITE(v)) {
        gpui_sb_char(sb, '0');
        return;
    }
    if (v < 0.0f) {
        gpui_sb_char(sb, '-');
        v = -v;
    }
    if (v > 2147483000.0f) {
        v = 2147483000.0f;
    }
    gpui_sb_u32(sb, (uint32_t)(v + 0.5f));
}

void gpui_sb_f32_1(gpui_strbuf_t *sb, float v) {
    if (!GPUI_ISFINITE(v)) {
        gpui_sb_char(sb, '0');
        return;
    }
    if (v < 0.0f) {
        gpui_sb_char(sb, '-');
        v = -v;
    }
    if (v > 200000000.0f) {
        v = 200000000.0f;
    }
    uint32_t scaled = (uint32_t)(v * 10.0f + 0.5f);
    uint32_t whole = scaled / 10U;
    uint32_t frac = scaled - whole * 10U;
    gpui_sb_u32(sb, whole);
    if (frac != 0U) {
        char tail[2] = { '.', (char)('0' + frac) };
        gpui_sb_mem(sb, tail, 2U);
    }
}

void gpui_sb_css_rgba(gpui_strbuf_t *sb, uint32_t rgba_be) {
    uint32_t r = (rgba_be >> 24U) & 0xFFU;
    uint32_t g = (rgba_be >> 16U) & 0xFFU;
    uint32_t b = (rgba_be >> 8U)  & 0xFFU;
    uint32_t a = rgba_be & 0xFFU;
    if (a == 0U) {
        gpui_sb_lit(sb, "transparent");
        return;
    }
    if (a == 255U) {
        char hex[7] = {
            '#',
            kHexLower[r >> 4U], kHexLower[r & 0xFU],
            kHexLower[g >> 4U], kHexLower[g & 0xFU],
            kHexLower[b >> 4U], kHexLower[b & 0xFU]
        };
        gpui_sb_mem(sb, hex, 7U);
        return;
    }
    gpui_sb_lit(sb, "rgba(");
    gpui_sb_u32(sb, r);
    gpui_sb_char(sb, ',');
    gpui_sb_u32(sb, g);
    gpui_sb_char(sb, ',');
    gpui_sb_u32(sb, b);
    gpui_sb_char(sb, ',');
    uint32_t pct = (a * 100U + 127U) / 255U;
    if (pct >= 100U) {
        gpui_sb_char(sb, '1');
    } else {
        char dec[4] = { '0', '.', kDigits200[pct * 2U], kDigits200[pct * 2U + 1U] };
        gpui_sb_mem(sb, dec, 4U);
    }
    gpui_sb_char(sb, ')');
}

void gpui_sb_hex_u32(gpui_strbuf_t *sb, uint32_t v) {
    char out[10];
    out[0] = '0';
    out[1] = 'x';
    for (int i = 7; i >= 0; --i) {
        out[2 + i] = kHexUpper[v & 0xFU];
        v >>= 4U;
    }
    gpui_sb_mem(sb, out, 10U);
}

void gpui_sb_html_esc(gpui_strbuf_t *sb, const char *s) {
    if (s == nullptr) {
        return;
    }
    const char *seg = s;
    for (const char *p = s; *p != '\0'; ++p) {
        const char *rep = nullptr;
        size_t rlen = 0U;
        switch (*p) {
            case '&': rep = "&amp;";  rlen = 5U; break;
            case '<': rep = "&lt;";   rlen = 4U; break;
            case '>': rep = "&gt;";   rlen = 4U; break;
            case '"': rep = "&quot;"; rlen = 6U; break;
            default: break;
        }
        if (rep != nullptr) {
            if (p > seg) {
                gpui_sb_mem(sb, seg, (size_t)(p - seg));
            }
            gpui_sb_mem(sb, rep, rlen);
            seg = p + 1;
        }
    }
    if (*seg != '\0') {
        gpui_sb_str(sb, seg);
    }
}

void gpui_sb_json_esc(gpui_strbuf_t *sb, const char *s) {
    if (s == nullptr) {
        return;
    }
    const char *seg = s;
    for (const char *p = s; *p != '\0'; ++p) {
        unsigned char c = (unsigned char)*p;
        const char *rep = nullptr;
        char uesc[6];
        size_t rlen = 0U;
        switch (c) {
            case '"':  rep = "\\\""; rlen = 2U; break;
            case '\\': rep = "\\\\"; rlen = 2U; break;
            case '\b': rep = "\\b";  rlen = 2U; break;
            case '\f': rep = "\\f";  rlen = 2U; break;
            case '\n': rep = "\\n";  rlen = 2U; break;
            case '\r': rep = "\\r";  rlen = 2U; break;
            case '\t': rep = "\\t";  rlen = 2U; break;
            default:
                if (c < 0x20U) {
                    uesc[0] = '\\';
                    uesc[1] = 'u';
                    uesc[2] = '0';
                    uesc[3] = '0';
                    uesc[4] = kHexLower[(c >> 4U) & 0xFU];
                    uesc[5] = kHexLower[c & 0xFU];
                    rep = uesc;
                    rlen = 6U;
                }
                break;
        }
        if (rep != nullptr) {
            if (p > seg) {
                gpui_sb_mem(sb, seg, (size_t)(p - seg));
            }
            gpui_sb_mem(sb, rep, rlen);
            seg = p + 1;
        }
    }
    if (*seg != '\0') {
        gpui_sb_str(sb, seg);
    }
}
