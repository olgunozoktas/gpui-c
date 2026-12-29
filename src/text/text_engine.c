#include "gpui/text.h"
#include "gpui/collections.h"
#include "gpui/simd.h"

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

    gpui_hashmap_t *glyph_map; /* key: (size_q << 32) | glyph_id -> index into glyph_entries */
    gpui_glyph_metrics_t *glyph_entries;
    uint32_t glyph_count;

    shape_cache_slot_t *shape_cache;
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

static uint32_t quantize_size(float px) {
    if (!GPUI_ISFINITE(px) || px < 4.0f) { px = 4.0f; }
    if (px > 256.0f) { px = 256.0f; }
    return (uint32_t)lroundf(px * 4.0f);
}

static bool atlas_alloc_rect(gpui_text_engine_t *te, uint16_t w, uint16_t h, uint16_t *ox, uint16_t *oy) {
    uint32_t pad_w = (uint32_t)w + 2U;
    uint32_t pad_h = (uint32_t)h + 2U;
    if (te->shelf_x + pad_w > te->atlas_w) {
        te->shelf_x = 1U;
        te->shelf_y += te->shelf_h + 1U;
        te->shelf_h = 0U;
    }
    if (te->shelf_y + pad_h > te->atlas_h || pad_w > te->atlas_w) {
        return false;
    }
    *ox = (uint16_t)te->shelf_x;
    *oy = (uint16_t)te->shelf_y;
    te->shelf_x += pad_w;
    if (pad_h > te->shelf_h) {
        te->shelf_h = pad_h;
    }
    return true;
}

static gpui_glyph_metrics_t rasterize_or_fetch_glyph(gpui_text_engine_t *te, uint32_t glyph_id, float font_size_px) {
    uint32_t sq = quantize_size(font_size_px);
    uint64_t key = ((uint64_t)sq << 32U) | (uint64_t)glyph_id;
    uint64_t found_idx = 0U;
    if (gpui_hashmap_get(te->glyph_map, key, &found_idx) && found_idx < te->glyph_count) {
        te->stats.glyph_cache_hits += 1U;
        return te->glyph_entries[found_idx];
    }

    te->stats.glyph_cache_misses += 1U;
    gpui_glyph_metrics_t m = {0};
    m.glyph_id = glyph_id;
    m.advance_x = font_size_px * 0.55f;

#if GPUI_HAS_FREETYPE
    if (te->ft_loaded && te->ft_face != nullptr) {
        if (fabsf(te->current_font_size - font_size_px) > 0.05f) {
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
            if (bw <= UINT16_MAX && bh <= UINT16_MAX) {
                m.width = (uint16_t)bw;
                m.height = (uint16_t)bh;
            }
            m.bearing_x = (int16_t)slot->bitmap_left;
            m.bearing_y = (int16_t)slot->bitmap_top;
            m.advance_x = (float)slot->advance.x / 64.0f;

            if (m.width > 0U && m.height > 0U && slot->bitmap.buffer != nullptr &&
                slot->bitmap.pixel_mode == FT_PIXEL_MODE_GRAY) {
                int pitch = slot->bitmap.pitch;
                ptrdiff_t abs_pitch = pitch >= 0 ? (ptrdiff_t)pitch : -(ptrdiff_t)pitch;
                if (abs_pitch >= (ptrdiff_t)m.width) {
                    uint16_t ax = 0U, ay = 0U;
                    if (atlas_alloc_rect(te, m.width, m.height, &ax, &ay)) {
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
        /* Crisp embedded 5x7 ASCII bitmap font (32..126) for zero-dependency / WebAssembly builds */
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
        if (clamped_sz < 6.0f) { clamped_sz = 6.0f; }
        if (clamped_sz > 64.0f) { clamped_sz = 64.0f; }
        uint16_t scale = (uint16_t)(clamped_sz / 7.5f);
        if (scale < 1U) { scale = 1U; }
        uint16_t bw = (uint16_t)(5U * scale);
        uint16_t bh = (uint16_t)(7U * scale);
        m.bearing_x = 1;
        m.bearing_y = (int16_t)bh;
        m.advance_x = (float)(bw + scale + 1U);
        if (glyph_id == 32U) {
            m.width = 0U;
            m.height = 0U;
        } else {
            m.width = bw;
            m.height = bh;
            uint32_t g_idx = (glyph_id >= 32U && glyph_id <= 126U) ? (glyph_id - 32U) : (uint32_t)('?' - 32);
            uint16_t ax = 0U, ay = 0U;
            if (atlas_alloc_rect(te, bw, bh, &ax, &ay)) {
                m.atlas_x = ax;
                m.atlas_y = ay;
                const uint8_t *cols = kFont5x7[g_idx];
                for (uint32_t col = 0U; col < 5U; ++col) {
                    uint8_t bits = cols[col];
                    for (uint32_t row = 0U; row < 7U; ++row) {
                        uint8_t alpha = (((uint32_t)bits >> row) & 1U) != 0U ? 255U : 0U;
                        for (uint32_t sy = 0U; sy < scale; ++sy) {
                            uint8_t *dst = te->atlas_pixels + ((size_t)(ay + row * scale + sy) * te->atlas_w) + ax + col * scale;
                            for (uint32_t sx = 0U; sx < scale; ++sx) {
                                dst[sx] = alpha;
                            }
                        }
                    }
                }
            }
        }
    }

    if (te->glyph_count < GLYPH_CACHE_CAP) {
        uint32_t idx = te->glyph_count++;
        te->glyph_entries[idx] = m;
        (void)gpui_hashmap_put(te->glyph_map, key, (uint64_t)idx);
        te->stats.atlas_glyph_count = te->glyph_count;
    }
    return m;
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
    if (!gpui_simd_get()->validate_utf8((const uint8_t *)utf8, len)) {
        return GPUI_ERR_INVALID_UTF8;
    }

    uint32_t sq = quantize_size(font_size_px);
    uint64_t h = gpui_hash_bytes(utf8 != nullptr ? utf8 : "", len) ^ gpui_hash_u64((uint64_t)sq);
    size_t slot_idx = (size_t)(h & (SHAPE_CACHE_BUCKETS - 1U));
    shape_cache_slot_t *slot = &te->shape_cache[slot_idx];
    if (slot->occupied && slot->key_hash == h && slot->text_len == (uint32_t)len &&
        fabsf(slot->font_size_px - font_size_px) < 0.05f &&
        (len == 0U || (slot->key_text != nullptr && memcmp(slot->key_text, utf8, len) == 0))) {
        te->stats.shape_cache_hits += 1U;
        *out_run = &slot->run;
        return GPUI_OK;
    }

    te->stats.shape_cache_misses += 1U;
    bool is_rtl = detect_rtl_bidi(utf8, len);

    if (te->shape_arena.offset > (te->shape_arena.reserved * 3U) / 4U) {
        gpui_arena_reset(&te->shape_arena);
        memset(te->shape_cache, 0, SHAPE_CACHE_BUCKETS * sizeof(shape_cache_slot_t));
    }

    gpui_shaped_run_t run = {0};
    run.is_rtl = is_rtl;
    run.ascender = font_size_px * 0.8f;
    run.descender = -font_size_px * 0.2f;
    run.line_height = font_size_px * 1.25f;

#if GPUI_HAS_HARFBUZZ && GPUI_HAS_FREETYPE
    if (te->ft_loaded && te->hb_font != nullptr && te->hb_buf != nullptr) {
        if (fabsf(te->current_font_size - font_size_px) > 0.05f) {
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
                g->atlas_entry = rasterize_or_fetch_glyph(te, g->glyph_id, font_size_px);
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
                g->glyph_id = (uint32_t)b;
                g->cluster = (uint32_t)i;
                g->x_offset = 0.0f;
                g->y_offset = 0.0f;
                g->atlas_entry = rasterize_or_fetch_glyph(te, g->glyph_id, font_size_px);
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
