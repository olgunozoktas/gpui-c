#include "gpui/text.h"
#include "gpui/collections.h"
#include "gpui/simd.h"

/* The Windows cross-build has no system FreeType. Reuse the proportional
 * Noto Sans subset packaged with the web renderer and its OFL notice. */
#if (defined(GPUI_WEB_BUILD) && GPUI_WEB_BUILD) || (defined(_WIN32) && !GPUI_HAS_FREETYPE)
#  define GPUI_UI_MASKS 1
#else
#  define GPUI_UI_MASKS 0
#endif

#include <math.h>
#include <stdio.h>
#include <string.h>

#if GPUI_HAS_FREETYPE
#  include <ft2build.h>
#  include FT_FREETYPE_H
#endif

#if GPUI_HAS_HARFBUZZ
#  include <hb.h>
#  if GPUI_HAS_FREETYPE
#    include <hb-ft.h>
#  endif
#endif

#if GPUI_HAS_FRIBIDI
#  include <fribidi.h>
#endif

#if GPUI_HAS_FONTCONFIG
#  include <fontconfig/fontconfig.h>
#endif

#define SHAPE_CACHE_BUCKETS 512U
#define LOW_GLYPH_COUNT    256U
#define GLYPH_CACHE_CAP     2048U

typedef struct shape_cache_slot {
    uint64_t key_hash;
    const char *key_text;
    float font_size_px;
    uint32_t text_len;
    bool occupied;
    gpui_shaped_run_t run;
} shape_cache_slot_t;

struct gpui_text_engine {
    uint8_t *atlas_pixels;
    uint32_t atlas_w;
    uint32_t atlas_h;
    uint32_t shelf_x;
    uint32_t shelf_y;
    uint32_t shelf_h;

    gpui_hashmap_t *glyph_map; /* key: (size_key << 32) | glyph_id -> index into glyph_entries */
    gpui_glyph_metrics_t *glyph_entries;
    uint32_t glyph_count;

    /* Low glyph IDs are common in Latin fonts. A zero size means empty. */
    struct {
        uint32_t size_key;
        uint16_t index;
    } low_glyphs[LOW_GLYPH_COUNT];

    shape_cache_slot_t *shape_cache;
    shape_cache_slot_t *last_shape;
    gpui_arena_t shape_arena;

#if GPUI_HAS_FREETYPE
    FT_Library ft_lib;
    FT_Face ft_face;
    bool ft_loaded;
#endif
#if GPUI_HAS_HARFBUZZ
    hb_font_t *hb_font;
    hb_buffer_t *hb_buf;
#endif
    float current_font_size;
    gpui_text_stats_t stats;
    gpui_allocator_t backing;
};

static uint32_t font_size_key(float px) {
    /* Sizes on opposite sides of a FreeType rounding boundary must
       never share a cached bitmap. Input is finite and strictly positive. */
    uint32_t bits;
    static_assert(sizeof(bits) == sizeof(px));
    memcpy(&bits, &px, sizeof(bits));
    return bits;
}

static bool atlas_alloc_rect(gpui_text_engine_t *te, uint16_t w, uint16_t h, uint16_t *ox, uint16_t *oy) {
    uint32_t pad_w = (uint32_t)w + 2U;
    uint32_t pad_h = (uint32_t)h + 2U;
    /* Keep the current shelf available for smaller glyphs on failure. */
    if (1U + pad_w > te->atlas_w) { return false; }
    bool wrap = te->shelf_x + pad_w > te->atlas_w;
    uint32_t y = te->shelf_y + (wrap ? te->shelf_h + 1U : 0U);
    if (y + pad_h > te->atlas_h) { return false; }
    if (wrap) {
        te->shelf_x = 1U;
        te->shelf_y = y;
        te->shelf_h = 0U;
    }
    *ox = (uint16_t)te->shelf_x;
    *oy = (uint16_t)te->shelf_y;
    te->shelf_x += pad_w;
    if (pad_h > te->shelf_h) {
        te->shelf_h = pad_h;
    }
    return true;
}

/* The text has already passed UTF-8 validation. Cluster indices stay byte-based. */
static uint32_t decode_codepoint(const char *text) {
    const uint8_t *p = (const uint8_t *)text;
    uint32_t first = p[0];
    if (first < 128U) { return first; }
    uint32_t n = first < 224U ? 2U : (first < 240U ? 3U : 4U);
    uint32_t cp = first & (127U >> n);
    for (uint32_t i = 1U; i < n; ++i) {
        cp = (cp << 6U) | (p[i] & 63U);
    }
    return cp;
}

#if GPUI_UI_MASKS
typedef struct ui_glyph {
    uint16_t offset, advance_64;
    int8_t left, top;
    uint8_t width, height;
} ui_glyph_t;

#include "ui_font.h"

static size_t ui_index(uint32_t cp) {
    if (cp >= 32U && cp <= 126U) { return cp - 32U; }
    for (size_t i = 0U; i < sizeof(ui_extra) / sizeof(ui_extra[0]); ++i) {
        if (ui_extra[i] == cp) { return 95U + i; }
    }
    return '?' - 32;
}

static uint8_t ui_sample(const ui_glyph_t *g, int x, int y) {
    if (x < 0 || y < 0 || x >= g->width || y >= g->height) { return 0U; }
    unsigned i = (unsigned)(y * g->width + x);
    unsigned pair = ui_masks[g->offset + i / 2U];
    return (uint8_t)(((pair >> (4U * (i & 1U))) & 15U) * 17U);
}

static void ui_rasterize(gpui_text_engine_t *te, gpui_glyph_metrics_t *m, float size) {
    size_t strike = 0U;
    while (strike + 1U < sizeof(ui_sizes) / sizeof(ui_sizes[0]) &&
           size > 0.5f * (float)(ui_sizes[strike] + ui_sizes[strike + 1U])) {
        ++strike;
    }
    const ui_glyph_t *g = &ui_glyphs[strike][ui_index(m->glyph_id)];
    float scale = size / (float)ui_sizes[strike];
    m->advance_x = ((float)g->advance_64 / 64.0f) * scale;
    if (g->height == 0U || g->width == 0U) { return; }

    uint16_t w = (uint16_t)lroundf((float)g->width * scale);
    uint16_t h = (uint16_t)lroundf((float)g->height * scale);
    if (!w || !h || !atlas_alloc_rect(te, w, h, &m->atlas_x, &m->atlas_y)) { return; }
    m->width = w;
    m->height = h;
    m->bearing_x = (int16_t)lroundf((float)g->left * scale);
    m->bearing_y = (int16_t)lroundf((float)g->top * scale);
    for (int y = 0; y < h; ++y) {
        uint8_t *row = te->atlas_pixels + ((size_t)m->atlas_y + (size_t)y) * te->atlas_w + m->atlas_x;
        if (scale == 1.0f) {
            for (int x = 0; x < w; ++x) { row[x] = ui_sample(g, x, y); }
            continue;
        }
        /* Interpolate only for sizes without a baked strike. */
        float v = ((float)y + 0.5f) * (float)g->height / (float)h - 0.5f;
        int iy = (int)floorf(v);
        float fy = v - (float)iy;
        for (int x = 0; x < w; ++x) {
            float u = ((float)x + 0.5f) * (float)g->width / (float)w - 0.5f;
            int ix = (int)floorf(u);
            float fx = u - (float)ix;
            float top = (1.0f - fx) * ui_sample(g, ix, iy) + fx * ui_sample(g, ix + 1, iy);
            float bottom = (1.0f - fx) * ui_sample(g, ix, iy + 1) + fx * ui_sample(g, ix + 1, iy + 1);
            row[x] = (uint8_t)lroundf((1.0f - fy) * top + fy * bottom);
        }
    }
}
#endif

static inline void remember_low_glyph(gpui_text_engine_t *te, uint32_t glyph_id,
                                      uint32_t sq, uint16_t index) {
    if (glyph_id < LOW_GLYPH_COUNT) {
        te->low_glyphs[glyph_id].size_key = sq;
        te->low_glyphs[glyph_id].index = index;
    }
}

static gpui_glyph_metrics_t lookup_or_rasterize(gpui_text_engine_t *te, uint32_t glyph_id,
                                               float font_size_px, uint32_t sq) {
    uint64_t key = ((uint64_t)sq << 32U) | (uint64_t)glyph_id;
    uint64_t found_idx = 0U;
    if (gpui_hashmap_get(te->glyph_map, key, &found_idx) && found_idx < te->glyph_count) {
        te->stats.glyph_cache_hits += 1U;
        remember_low_glyph(te, glyph_id, sq, (uint16_t)found_idx);
        return te->glyph_entries[found_idx];
    }

    te->stats.glyph_cache_misses += 1U;
    gpui_glyph_metrics_t m = {0};
    m.glyph_id = glyph_id;
    m.advance_x = font_size_px * 0.55f;

#if GPUI_HAS_FREETYPE
    if (te->ft_loaded && te->ft_face != nullptr) {
        if (te->current_font_size != font_size_px) {
            (void)FT_Set_Pixel_Sizes(te->ft_face, 0U, (FT_UInt)lroundf(font_size_px));
            te->current_font_size = font_size_px;
#if GPUI_HAS_HARFBUZZ
            if (te->hb_font != nullptr) {
                hb_ft_font_changed(te->hb_font);
            }
#endif
        }
        if (FT_Load_Glyph(te->ft_face, glyph_id, FT_LOAD_RENDER) == 0) {
            FT_GlyphSlot slot = te->ft_face->glyph;
            unsigned int bw = slot->bitmap.width;
            unsigned int bh = slot->bitmap.rows;
            m.bearing_x = (int16_t)slot->bitmap_left;
            m.bearing_y = (int16_t)slot->bitmap_top;
            m.advance_x = (float)slot->advance.x / 64.0f;

            if (bw > 0U && bh > 0U && bw <= UINT16_MAX && bh <= UINT16_MAX &&
                slot->bitmap.buffer != nullptr &&
                slot->bitmap.pixel_mode == FT_PIXEL_MODE_GRAY) {
                int pitch = slot->bitmap.pitch;
                ptrdiff_t abs_pitch = pitch >= 0 ? (ptrdiff_t)pitch : -(ptrdiff_t)pitch;
                if (abs_pitch >= (ptrdiff_t)bw) {
                    uint16_t ax = 0U, ay = 0U;
                    if (atlas_alloc_rect(te, (uint16_t)bw, (uint16_t)bh, &ax, &ay)) {
                        m.width = (uint16_t)bw;
                        m.height = (uint16_t)bh;
                        m.atlas_x = ax;
                        m.atlas_y = ay;
                        const uint8_t *base = slot->bitmap.buffer;
                        if (pitch < 0) {
                            base += (ptrdiff_t)(m.height - 1U) * abs_pitch;
                        }
                        for (uint32_t row = 0U; row < m.height; ++row) {
                            const uint8_t *src_row = base + ((ptrdiff_t)row * (ptrdiff_t)pitch);
                            uint8_t *dst_row = te->atlas_pixels + ((size_t)(ay + row) * te->atlas_w) + ax;
                            memcpy(dst_row, src_row, m.width);
                        }
                    }
                }
            }
        }
    } else
#endif
    {
#if GPUI_UI_MASKS
        ui_rasterize(te, &m, font_size_px);
#else
        /* Crisp embedded 5x7 ASCII bitmap font (32..126) for zero-dependency native builds */
        static const uint8_t kFont5x7[95][5] = {
            {0x00,0x00,0x00,0x00,0x00}, {0x00,0x00,0x5F,0x00,0x00}, {0x00,0x07,0x00,0x07,0x00}, /*  !" */
            {0x14,0x7F,0x14,0x7F,0x14}, {0x24,0x2A,0x7F,0x2A,0x12}, {0x23,0x13,0x08,0x64,0x62}, /* #$% */
            {0x36,0x49,0x55,0x22,0x50}, {0x00,0x05,0x03,0x00,0x00}, {0x00,0x1C,0x22,0x41,0x00}, /* &' ( */
            {0x00,0x41,0x22,0x1C,0x00}, {0x14,0x08,0x3E,0x08,0x14}, {0x08,0x08,0x3E,0x08,0x08}, /* )*+ */
            {0x00,0x50,0x30,0x00,0x00}, {0x08,0x08,0x08,0x08,0x08}, {0x00,0x60,0x60,0x00,0x00}, /* ,-. */
            {0x20,0x10,0x08,0x04,0x02}, {0x3E,0x51,0x49,0x45,0x3E}, {0x00,0x42,0x7F,0x40,0x00}, /* /01 */
            {0x42,0x61,0x51,0x49,0x46}, {0x21,0x41,0x45,0x4B,0x31}, {0x18,0x14,0x12,0x7F,0x10}, /* 234 */
            {0x27,0x45,0x45,0x45,0x39}, {0x3C,0x4A,0x49,0x49,0x30}, {0x01,0x71,0x09,0x05,0x03}, /* 567 */
            {0x36,0x49,0x49,0x49,0x36}, {0x06,0x49,0x49,0x29,0x1E}, {0x00,0x36,0x36,0x00,0x00}, /* 89: */
            {0x00,0x56,0x36,0x00,0x00}, {0x08,0x14,0x22,0x41,0x00}, {0x14,0x14,0x14,0x14,0x14}, /* ;<= */
            {0x00,0x41,0x22,0x14,0x08}, {0x02,0x01,0x51,0x09,0x06}, {0x32,0x49,0x79,0x41,0x3E}, /* >?@ */
            {0x7E,0x11,0x11,0x11,0x7E}, {0x7F,0x49,0x49,0x49,0x36}, {0x3E,0x41,0x41,0x41,0x22}, /* ABC */
            {0x7F,0x41,0x41,0x22,0x1C}, {0x7F,0x49,0x49,0x49,0x41}, {0x7F,0x09,0x09,0x09,0x01}, /* DEF */
            {0x3E,0x41,0x49,0x49,0x7A}, {0x7F,0x08,0x08,0x08,0x7F}, {0x00,0x41,0x7F,0x41,0x00}, /* GHI */
            {0x20,0x40,0x41,0x3F,0x01}, {0x7F,0x08,0x14,0x22,0x41}, {0x7F,0x40,0x40,0x40,0x40}, /* JKL */
            {0x7F,0x02,0x0C,0x02,0x7F}, {0x7F,0x04,0x08,0x10,0x7F}, {0x3E,0x41,0x41,0x41,0x3E}, /* MNO */
            {0x7F,0x09,0x09,0x09,0x06}, {0x3E,0x41,0x51,0x21,0x5E}, {0x7F,0x09,0x19,0x29,0x46}, /* PQR */
            {0x46,0x49,0x49,0x49,0x31}, {0x01,0x01,0x7F,0x01,0x01}, {0x3F,0x40,0x40,0x40,0x3F}, /* STU */
            {0x1F,0x20,0x40,0x20,0x1F}, {0x3F,0x40,0x38,0x40,0x3F}, {0x63,0x14,0x08,0x14,0x63}, /* VWX */
            {0x07,0x08,0x70,0x08,0x07}, {0x61,0x51,0x49,0x45,0x43}, {0x00,0x7F,0x41,0x41,0x00}, /* YZ[ */
            {0x02,0x04,0x08,0x10,0x20}, {0x00,0x41,0x41,0x7F,0x00}, {0x04,0x02,0x01,0x02,0x04}, /* \]^ */
            {0x40,0x40,0x40,0x40,0x40}, {0x00,0x01,0x02,0x04,0x00}, {0x20,0x54,0x54,0x54,0x78}, /* _`a */
            {0x7F,0x48,0x44,0x44,0x38}, {0x38,0x44,0x44,0x44,0x20}, {0x38,0x44,0x44,0x48,0x7F}, /* bcd */
            {0x38,0x54,0x54,0x54,0x18}, {0x08,0x7E,0x09,0x01,0x02}, {0x0C,0x52,0x52,0x52,0x3E}, /* efg */
            {0x7F,0x08,0x04,0x04,0x78}, {0x00,0x44,0x7D,0x40,0x00}, {0x20,0x40,0x44,0x3D,0x00}, /* hij */
            {0x7F,0x10,0x28,0x44,0x00}, {0x00,0x41,0x7F,0x40,0x00}, {0x7C,0x04,0x18,0x04,0x78}, /* klm */
            {0x7C,0x08,0x04,0x04,0x78}, {0x38,0x44,0x44,0x44,0x38}, {0x7C,0x14,0x14,0x14,0x08}, /* nop */
            {0x08,0x14,0x14,0x18,0x7C}, {0x7C,0x08,0x04,0x04,0x08}, {0x48,0x54,0x54,0x54,0x20}, /* qrs */
            {0x04,0x3F,0x44,0x40,0x20}, {0x3C,0x40,0x40,0x20,0x7C}, {0x1C,0x20,0x40,0x20,0x1C}, /* tuv */
            {0x3C,0x40,0x30,0x40,0x3C}, {0x44,0x28,0x10,0x28,0x44}, {0x0C,0x50,0x50,0x50,0x3C}, /* wxy */
            {0x44,0x64,0x54,0x4C,0x44}, {0x00,0x08,0x36,0x41,0x00}, {0x00,0x00,0x7F,0x00,0x00}, /* z{| */
            {0x00,0x41,0x36,0x08,0x00}, {0x08,0x04,0x08,0x10,0x08},                             /* }~  */
        };
        float clamped_sz = font_size_px;
        if (clamped_sz < 7.0f) { clamped_sz = 7.0f; }
        if (clamped_sz > 64.0f) { clamped_sz = 64.0f; }
        /* Smooth bilinear anti-aliased rasterizer supporting ASCII + Turkish Latin & common symbols */
        static const uint8_t kExtraGlyphs[16][5] = {
            {0x3E,0x41,0xC1,0x41,0x22}, /* 0: Ç (U+00C7) */
            {0x38,0x44,0xC4,0x44,0x20}, /* 1: ç (U+00E7) */
            {0x3C,0x43,0x4A,0x4B,0x7A}, /* 2: Ğ (U+011E) */
            {0x0C,0x53,0x52,0x53,0x3E}, /* 3: ğ (U+011F) */
            {0x00,0x44,0x7D,0x44,0x00}, /* 4: İ (U+0130) */
            {0x00,0x44,0x7C,0x40,0x00}, /* 5: ı (U+0131) */
            {0x3C,0x43,0x42,0x43,0x3C}, /* 6: Ö (U+00D6) */
            {0x38,0x45,0x44,0x45,0x38}, /* 7: ö (U+00F6) */
            {0x46,0x49,0xC9,0x49,0x31}, /* 8: Ş (U+015E) */
            {0x48,0x54,0xD4,0x54,0x20}, /* 9: ş (U+015F) */
            {0x3C,0x41,0x40,0x41,0x3C}, /* 10: Ü (U+00DC) */
            {0x3C,0x41,0x40,0x21,0x7C}, /* 11: ü (U+00FC) */
            {0x00,0x00,0x18,0x18,0x00}, /* 12: · (U+00B7) */
            {0x08,0x08,0x08,0x08,0x08}, /* 13: — (U+2014) */
            {0x00,0x22,0x14,0x08,0x14}, /* 14: × (U+00D7) */
            {0x7C,0x20,0x20,0x10,0x3C}, /* 15: µ (U+00B5) */
        };
        float scale_f = clamped_sz / 8.5f;
        uint16_t bw = (uint16_t)lroundf(5.0f * scale_f);
        uint16_t bh = (uint16_t)lroundf(8.0f * scale_f);
        if (bw < 5U) { bw = 5U; }
        if (bh < 7U) { bh = 7U; }
        m.bearing_x = 1;
        m.bearing_y = (int16_t)bh;
        m.advance_x = (float)bw + scale_f * 1.15f + 0.5f;
        if (glyph_id != 32U) {
            const uint8_t *cols = nullptr;
            if (glyph_id >= 32U && glyph_id <= 126U) {
                cols = kFont5x7[glyph_id - 32U];
            } else {
                switch (glyph_id) {
                    case 0x00C7U: cols = kExtraGlyphs[0]; break;
                    case 0x00E7U: cols = kExtraGlyphs[1]; break;
                    case 0x011EU: cols = kExtraGlyphs[2]; break;
                    case 0x011FU: cols = kExtraGlyphs[3]; break;
                    case 0x0130U: cols = kExtraGlyphs[4]; break;
                    case 0x0131U: cols = kExtraGlyphs[5]; break;
                    case 0x00D6U: cols = kExtraGlyphs[6]; break;
                    case 0x00F6U: cols = kExtraGlyphs[7]; break;
                    case 0x015EU: cols = kExtraGlyphs[8]; break;
                    case 0x015FU: cols = kExtraGlyphs[9]; break;
                    case 0x00DCU: cols = kExtraGlyphs[10]; break;
                    case 0x00FCU: cols = kExtraGlyphs[11]; break;
                    case 0x00B7U: cols = kExtraGlyphs[12]; break;
                    case 0x2013U:
                    case 0x2014U: cols = kExtraGlyphs[13]; break;
                    case 0x00D7U: cols = kExtraGlyphs[14]; break;
                    case 0x00B5U: cols = kExtraGlyphs[15]; break;
                    default:      cols = kFont5x7['?' - 32]; break;
                }
            }
            uint16_t ax = 0U, ay = 0U;
            if (atlas_alloc_rect(te, bw, bh, &ax, &ay)) {
                m.width = bw;
                m.height = bh;
                m.atlas_x = ax;
                m.atlas_y = ay;
                for (uint32_t py = 0U; py < bh; ++py) {
                    float gy = (((float)py + 0.5f) / (float)bh) * 8.0f - 0.5f;
                    int y0 = (int)floorf(gy);
                    float fy = gy - (float)y0;
                    uint8_t *dst_row = te->atlas_pixels + ((size_t)(ay + py) * te->atlas_w) + ax;
                    for (uint32_t px = 0U; px < bw; ++px) {
                        float gx = (((float)px + 0.5f) / (float)bw) * 5.0f - 0.5f;
                        int x0 = (int)floorf(gx);
                        float fx = gx - (float)x0;
                        float s00 = (x0 >= 0 && x0 < 5 && y0 >= 0 && y0 < 8 && (((uint32_t)cols[x0] >> (uint32_t)y0) & 1U)) ? 1.0f : 0.0f;
                        float s10 = (x0 + 1 >= 0 && x0 + 1 < 5 && y0 >= 0 && y0 < 8 && (((uint32_t)cols[x0 + 1] >> (uint32_t)y0) & 1U)) ? 1.0f : 0.0f;
                        float s01 = (x0 >= 0 && x0 < 5 && y0 + 1 >= 0 && y0 + 1 < 8 && (((uint32_t)cols[x0] >> (uint32_t)(y0 + 1)) & 1U)) ? 1.0f : 0.0f;
                        float s11 = (x0 + 1 >= 0 && x0 + 1 < 5 && y0 + 1 >= 0 && y0 + 1 < 8 && (((uint32_t)cols[x0 + 1] >> (uint32_t)(y0 + 1)) & 1U)) ? 1.0f : 0.0f;
                        float top = s00 + (s10 - s00) * fx;
                        float bot = s01 + (s11 - s01) * fx;
                        float cov = top + (bot - top) * fy;
                        /* Gentle contrast curve for crisp anti-aliased strokes */
                        cov = cov <= 0.15f ? 0.0f : (cov >= 0.65f ? 1.0f : (cov - 0.15f) * 2.0f);
                        dst_row[px] = (uint8_t)(cov * 255.0f + 0.5f);
                    }
                }
            }
        }
#endif
    }

    if (te->glyph_count < GLYPH_CACHE_CAP) {
        uint32_t idx = te->glyph_count++;
        te->glyph_entries[idx] = m;
        remember_low_glyph(te, glyph_id, sq, (uint16_t)idx);
        (void)gpui_hashmap_put(te->glyph_map, key, (uint64_t)idx);
        te->stats.atlas_glyph_count = te->glyph_count;
    }
    return m;
}

static inline gpui_glyph_metrics_t rasterize_or_fetch_glyph(gpui_text_engine_t *te, uint32_t glyph_id,
                                                            float font_size_px, uint32_t sq) {
    if (glyph_id < LOW_GLYPH_COUNT && te->low_glyphs[glyph_id].size_key == sq) {
        te->stats.glyph_cache_hits += 1U;
        return te->glyph_entries[te->low_glyphs[glyph_id].index];
    }
    return lookup_or_rasterize(te, glyph_id, font_size_px, sq);
}

gpui_text_engine_t *gpui_text_engine_create(
    uint32_t atlas_width,
    uint32_t atlas_height,
    gpui_allocator_t backing) {
    if (atlas_width < 64U || atlas_height < 64U || atlas_width > 65535U || atlas_height > 65535U ||
        backing.alloc == nullptr || backing.free == nullptr) {
        return nullptr;
    }
    size_t atlas_bytes = 0U;
    if (gpui_ckd_mul_size(&atlas_bytes, (size_t)atlas_width, (size_t)atlas_height)) {
        return nullptr;
    }
    gpui_text_engine_t *te = (gpui_text_engine_t *)backing.alloc(
        backing.ctx, sizeof(gpui_text_engine_t), alignof(gpui_text_engine_t));
    if (te == nullptr) {
        return nullptr;
    }
    memset(te, 0, sizeof(*te));
    te->backing = backing;
    te->atlas_w = atlas_width;
    te->atlas_h = atlas_height;
    te->shelf_x = 1U;
    te->shelf_y = 1U;
    te->shelf_h = 0U;
    te->stats.atlas_width = atlas_width;
    te->stats.atlas_height = atlas_height;

    te->atlas_pixels = (uint8_t *)backing.alloc(backing.ctx, atlas_bytes, GPUI_CACHE_LINE_SIZE);
    te->glyph_map = gpui_hashmap_create(GLYPH_CACHE_CAP * 2U, backing);
    te->glyph_entries = (gpui_glyph_metrics_t *)backing.alloc(
        backing.ctx, GLYPH_CACHE_CAP * sizeof(gpui_glyph_metrics_t), alignof(gpui_glyph_metrics_t));
    te->shape_cache = (shape_cache_slot_t *)backing.alloc(
        backing.ctx, SHAPE_CACHE_BUCKETS * sizeof(shape_cache_slot_t), alignof(shape_cache_slot_t));

    if (te->atlas_pixels == nullptr || te->glyph_map == nullptr ||
        te->glyph_entries == nullptr || te->shape_cache == nullptr ||
        gpui_arena_init(&te->shape_arena, 16U * 1024U * 1024U, 256U * 1024U) != GPUI_OK) {
        gpui_text_engine_destroy(te);
        return nullptr;
    }
    memset(te->atlas_pixels, 0, atlas_bytes);
    memset(te->shape_cache, 0, SHAPE_CACHE_BUCKETS * sizeof(shape_cache_slot_t));

#if GPUI_HAS_FREETYPE
    if (FT_Init_FreeType(&te->ft_lib) == 0) {
        te->stats.using_freetype = true;
    }
#endif
#if GPUI_HAS_HARFBUZZ
    te->hb_buf = hb_buffer_create();
    te->stats.using_harfbuzz = (te->hb_buf != nullptr);
#endif
#if GPUI_HAS_FRIBIDI
    te->stats.using_fribidi = true;
#endif
    return te;
}

void gpui_text_engine_destroy(gpui_text_engine_t *te) {
    if (te == nullptr) {
        return;
    }
#if GPUI_HAS_HARFBUZZ
    if (te->hb_font != nullptr) { hb_font_destroy(te->hb_font); }
    if (te->hb_buf != nullptr) { hb_buffer_destroy(te->hb_buf); }
#endif
#if GPUI_HAS_FREETYPE
    if (te->ft_face != nullptr) { FT_Done_Face(te->ft_face); }
    if (te->ft_lib != nullptr) { FT_Done_FreeType(te->ft_lib); }
#endif
    gpui_allocator_t b = te->backing;
    gpui_arena_destroy(&te->shape_arena);
    if (te->atlas_pixels != nullptr) { b.free(b.ctx, te->atlas_pixels, (size_t)te->atlas_w * (size_t)te->atlas_h); }
    if (te->glyph_map != nullptr) { gpui_hashmap_destroy(te->glyph_map); }
    if (te->glyph_entries != nullptr) { b.free(b.ctx, te->glyph_entries, GLYPH_CACHE_CAP * sizeof(gpui_glyph_metrics_t)); }
    if (te->shape_cache != nullptr) { b.free(b.ctx, te->shape_cache, SHAPE_CACHE_BUCKETS * sizeof(shape_cache_slot_t)); }
    b.free(b.ctx, te, sizeof(gpui_text_engine_t));
}

#if GPUI_HAS_FREETYPE
static bool discover_system_font(char *out_path, size_t cap) {
#if GPUI_HAS_FONTCONFIG
    FcConfig *cfg = FcInitLoadConfigAndFonts();
    if (cfg != nullptr) {
        FcPattern *pat = FcNameParse((const FcChar8 *)"sans-serif");
        if (pat != nullptr) {
            FcConfigSubstitute(cfg, pat, FcMatchPattern);
            FcDefaultSubstitute(pat);
            FcResult res = FcResultNoMatch;
            FcPattern *match = FcFontMatch(cfg, pat, &res);
            if (match != nullptr) {
                FcChar8 *file = nullptr;
                if (FcPatternGetString(match, FC_FILE, 0, &file) == FcResultMatch && file != nullptr) {
                    size_t len = strlen((const char *)file);
                    if (len + 1U <= cap) {
                        memcpy(out_path, file, len + 1U);
                        FcPatternDestroy(match);
                        FcPatternDestroy(pat);
                        FcConfigDestroy(cfg);
                        return true;
                    }
                }
                FcPatternDestroy(match);
            }
            FcPatternDestroy(pat);
        }
        FcConfigDestroy(cfg);
    }
#endif
    static const char *const kFallbackPaths[] = {
        "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
        "/usr/share/fonts/truetype/liberation/LiberationSans-Regular.ttf",
        "/usr/share/fonts/truetype/freefont/FreeSans.ttf",
    };
    for (size_t i = 0U; i < sizeof(kFallbackPaths) / sizeof(kFallbackPaths[0]); ++i) {
        FILE *f = fopen(kFallbackPaths[i], "rb");
        if (f != nullptr) {
            fclose(f);
            size_t len = strlen(kFallbackPaths[i]);
            if (len + 1U <= cap) {
                memcpy(out_path, kFallbackPaths[i], len + 1U);
                return true;
            }
        }
    }
    return false;
}
#endif /* GPUI_HAS_FREETYPE */

static void text_clear_caches(gpui_text_engine_t *te) {
    gpui_hashmap_clear(te->glyph_map);
    te->glyph_count = 0U;
    memset(te->low_glyphs, 0, sizeof(te->low_glyphs));
    te->shelf_x = 1U;
    te->shelf_y = 1U;
    te->shelf_h = 0U;
    memset(te->atlas_pixels, 0, (size_t)te->atlas_w * (size_t)te->atlas_h);
    memset(te->shape_cache, 0, SHAPE_CACHE_BUCKETS * sizeof(shape_cache_slot_t));
    gpui_arena_reset(&te->shape_arena);
    te->stats.atlas_glyph_count = 0U;
}

gpui_status_t gpui_text_load_font(gpui_text_engine_t *te, const char *font_path, float default_size_px) {
    if (te == nullptr || !GPUI_ISFINITE(default_size_px) || default_size_px <= 0.0f || default_size_px > 1024.0f) {
        return GPUI_ERR_INVALID_ARG;
    }
#if GPUI_HAS_FREETYPE
    if (te->ft_lib == nullptr) {
        return GPUI_ERR_BACKEND_UNAVAILABLE;
    }
    char path_buf[512];
    const char *use_path = font_path;
    if (use_path == nullptr) {
        if (!discover_system_font(path_buf, sizeof(path_buf))) {
            return GPUI_ERR_NOT_FOUND;
        }
        use_path = path_buf;
    }
    if (te->ft_face != nullptr) {
#if GPUI_HAS_HARFBUZZ
        if (te->hb_font != nullptr) {
            hb_font_destroy(te->hb_font);
            te->hb_font = nullptr;
        }
#endif
        FT_Done_Face(te->ft_face);
        te->ft_face = nullptr;
        te->ft_loaded = false;
    }
    if (FT_New_Face(te->ft_lib, use_path, 0, &te->ft_face) != 0) {
        text_clear_caches(te);
        return GPUI_ERR_IO;
    }
    (void)FT_Set_Pixel_Sizes(te->ft_face, 0U, (FT_UInt)lroundf(default_size_px));
    te->current_font_size = default_size_px;
    te->ft_loaded = true;
#if GPUI_HAS_HARFBUZZ
    te->hb_font = hb_ft_font_create_referenced(te->ft_face);
#endif
    text_clear_caches(te);
    return GPUI_OK;
#else
    (void)font_path;
    te->current_font_size = default_size_px;
    text_clear_caches(te);
    return GPUI_OK;
#endif
}

static bool detect_rtl_bidi(const char *utf8, size_t len) {
    /* Fast ASCII check: skip FriBidi completely when all bytes < 0x80 */
    bool has_non_ascii = false;
    for (size_t i = 0U; i < len; ++i) {
        if (((uint8_t)utf8[i] & 0x80U) != 0U) {
            has_non_ascii = true;
            break;
        }
    }
    if (!has_non_ascii) {
        return false;
    }
#if GPUI_HAS_FRIBIDI
    if (len == 0U || len > 1024U) {
        return false;
    }
    FriBidiChar logical[1024];
    FriBidiStrIndex u_len = fribidi_charset_to_unicode(
        FRIBIDI_CHAR_SET_UTF8, utf8, (FriBidiStrIndex)len, logical);
    if (u_len <= 0) {
        return false;
    }
    FriBidiCharType types[1024];
    fribidi_get_bidi_types(logical, u_len, types);
    FriBidiParType base_dir = fribidi_get_par_direction(types, u_len);
    return (base_dir == FRIBIDI_PAR_RTL || base_dir == FRIBIDI_PAR_WRTL);
#else
    return false;
#endif
}

gpui_status_t gpui_text_shape(
    gpui_text_engine_t *te,
    const char *utf8,
    size_t len,
    float font_size_px,
    const gpui_shaped_run_t **out_run) {
    if (te == nullptr || out_run == nullptr || (utf8 == nullptr && len > 0U) ||
        !GPUI_ISFINITE(font_size_px) || font_size_px <= 0.0f || font_size_px > 1024.0f ||
        len > (size_t)INT_MAX) {
        return GPUI_ERR_INVALID_ARG;
    }
    /* Only validated inputs populate the cache. Compare the owned copy,
       since the caller may have edited a buffer in place. */
    shape_cache_slot_t *last = te->last_shape;
    if (last != nullptr && last->occupied && last->text_len == len &&
        last->font_size_px == font_size_px &&
        (len == 0U || (last->key_text != nullptr && memcmp(last->key_text, utf8, len) == 0))) {
        te->stats.shape_cache_hits += 1U;
        *out_run = &last->run;
        return GPUI_OK;
    }

    uint32_t sq = font_size_key(font_size_px);
    uint64_t h = gpui_hash_bytes(utf8 != nullptr ? utf8 : "", len) ^ gpui_hash_u64((uint64_t)sq);
    size_t slot_idx = (size_t)(h & (SHAPE_CACHE_BUCKETS - 1U));
    shape_cache_slot_t *slot = &te->shape_cache[slot_idx];
    /* Inspect a bounded neighborhood so colliding lines on a scrolling
       page can coexist. A full neighborhood evicts its home slot. */
    for (size_t i = 0; i < 4; ++i) {
        shape_cache_slot_t *entry = &te->shape_cache[(slot_idx + i) & (SHAPE_CACHE_BUCKETS - 1U)];
        if (!entry->occupied) {
            slot = entry;
            break;
        }
        if (entry->key_hash == h && entry->text_len == (uint32_t)len &&
            entry->font_size_px == font_size_px &&
            (len == 0U || (entry->key_text != nullptr && memcmp(entry->key_text, utf8, len) == 0))) {
            te->stats.shape_cache_hits += 1U;
            te->last_shape = entry;
            *out_run = &entry->run;
            return GPUI_OK;
        }
    }

    if (!gpui_simd_get()->validate_utf8((const uint8_t *)utf8, len)) {
        return GPUI_ERR_INVALID_UTF8;
    }
    te->stats.shape_cache_misses += 1U;
    bool is_rtl = detect_rtl_bidi(utf8, len);

    if (te->shape_arena.offset > (te->shape_arena.reserved * 3U) / 4U) {
        gpui_arena_reset(&te->shape_arena);
        memset(te->shape_cache, 0, SHAPE_CACHE_BUCKETS * sizeof(shape_cache_slot_t));
        slot = &te->shape_cache[slot_idx];
    }

    gpui_shaped_run_t run = {0};
    run.is_rtl = is_rtl;
    run.ascender = font_size_px * 0.8f;
    run.descender = -font_size_px * 0.2f;
    run.line_height = font_size_px * 1.25f;

#if GPUI_HAS_HARFBUZZ && GPUI_HAS_FREETYPE
    if (te->ft_loaded && te->hb_font != nullptr && te->hb_buf != nullptr) {
        if (te->current_font_size != font_size_px) {
            (void)FT_Set_Pixel_Sizes(te->ft_face, 0U, (FT_UInt)lroundf(font_size_px));
            te->current_font_size = font_size_px;
            hb_ft_font_changed(te->hb_font);
        }
        hb_buffer_clear_contents(te->hb_buf);
        hb_buffer_add_utf8(te->hb_buf, utf8, (int)len, 0U, (int)len);
        hb_buffer_set_direction(te->hb_buf, is_rtl ? HB_DIRECTION_RTL : HB_DIRECTION_LTR);
        hb_buffer_guess_segment_properties(te->hb_buf);
        hb_shape(te->hb_font, te->hb_buf, nullptr, 0U);

        unsigned int count = 0U;
        const hb_glyph_info_t *infos = hb_buffer_get_glyph_infos(te->hb_buf, &count);
        const hb_glyph_position_t *pos = hb_buffer_get_glyph_positions(te->hb_buf, &count);

        if (count > 0U) {
            size_t gbytes = 0U;
            if (gpui_ckd_mul_size(&gbytes, (size_t)count, sizeof(gpui_shaped_glyph_t))) {
                return GPUI_ERR_OVERFLOW;
            }
            run.glyphs = (gpui_shaped_glyph_t *)gpui_arena_alloc(
                &te->shape_arena, gbytes, alignof(gpui_shaped_glyph_t));
            if (run.glyphs == nullptr) {
                return GPUI_ERR_OUT_OF_MEMORY;
            }
            run.glyph_count = count;
            float total_w = 0.0f;
            for (unsigned int i = 0U; i < count; ++i) {
                gpui_shaped_glyph_t *g = &run.glyphs[i];
                g->glyph_id = infos[i].codepoint;
                g->cluster = infos[i].cluster;
                g->x_offset = (float)pos[i].x_offset / 64.0f;
                g->y_offset = (float)pos[i].y_offset / 64.0f;
                g->x_advance = (float)pos[i].x_advance / 64.0f;
                g->atlas_entry = rasterize_or_fetch_glyph(te, g->glyph_id, font_size_px, sq);
                total_w += g->x_advance;
            }
            run.total_width = total_w;
        }
    } else
#endif
    {
        if (len > 0U) {
            size_t gbytes = 0U;
            if (gpui_ckd_mul_size(&gbytes, len, sizeof(gpui_shaped_glyph_t))) {
                return GPUI_ERR_OVERFLOW;
            }
            run.glyphs = (gpui_shaped_glyph_t *)gpui_arena_alloc(
                &te->shape_arena, gbytes, alignof(gpui_shaped_glyph_t));
            if (run.glyphs == nullptr) {
                return GPUI_ERR_OUT_OF_MEMORY;
            }
            uint32_t gcount = 0U;
            float total_w = 0.0f;
            for (size_t i = 0U; i < len; ++i) {
                uint8_t b = (uint8_t)utf8[i];
                if ((b & 0xC0U) == 0x80U) {
                    continue;
                }
                gpui_shaped_glyph_t *g = &run.glyphs[gcount++];
                g->glyph_id = decode_codepoint(utf8 + i);
#if GPUI_UI_MASKS
                if (g->glyph_id > 126U && ui_index(g->glyph_id) == '?' - 32) {
                    g->glyph_id = '?';
                }
#elif GPUI_HAS_FREETYPE
                if (te->ft_loaded) {
                    g->glyph_id = FT_Get_Char_Index(te->ft_face, g->glyph_id);
                }
#endif
                g->cluster = (uint32_t)i;
                g->x_offset = 0.0f;
                g->y_offset = 0.0f;
                g->atlas_entry = rasterize_or_fetch_glyph(te, g->glyph_id, font_size_px, sq);
                g->x_advance = g->atlas_entry.advance_x;
                total_w += g->x_advance;
            }
            run.glyph_count = gcount;
            run.total_width = total_w;
        }
    }

    char *key_copy = (len > 0U) ? gpui_arena_strdup(&te->shape_arena, utf8, len) : nullptr;
    slot->occupied = true;
    slot->key_hash = h;
    slot->key_text = key_copy;
    slot->font_size_px = font_size_px;
    slot->text_len = (uint32_t)len;
    slot->run = run;
    te->last_shape = slot;
    *out_run = &slot->run;
    return GPUI_OK;
}

gpui_status_t gpui_text_measure(
    gpui_text_engine_t *te,
    const char *utf8,
    size_t len,
    float font_size_px,
    float *out_width,
    float *out_height) {
    const gpui_shaped_run_t *run = nullptr;
    gpui_status_t st = gpui_text_shape(te, utf8, len, font_size_px, &run);
    if (st != GPUI_OK) {
        return st;
    }
    if (out_width != nullptr) { *out_width = run->total_width; }
    if (out_height != nullptr) { *out_height = run->line_height; }
    return GPUI_OK;
}

const uint8_t *gpui_text_atlas_pixels(const gpui_text_engine_t *te, uint32_t *out_w, uint32_t *out_h) {
    if (te == nullptr) {
        return nullptr;
    }
    if (out_w != nullptr) { *out_w = te->atlas_w; }
    if (out_h != nullptr) { *out_h = te->atlas_h; }
    return te->atlas_pixels;
}

gpui_text_stats_t gpui_text_stats(const gpui_text_engine_t *te) {
    gpui_text_stats_t s = {0};
    if (te != nullptr) {
        s = te->stats;
    }
    return s;
}
