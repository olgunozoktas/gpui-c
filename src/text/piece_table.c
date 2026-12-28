#include "gpui/text.h"

#include <string.h>

/*
 * High-Performance Piece Table Text Buffer:
 * - Immutable `orig` buffer + append-only `add` buffer.
 * - Compact piece array with cached newline count per piece for fast line seeking.
 * - Built-in undo/redo edit log.
 * - Scales cleanly to 1,000,000+ lines without reallocating the original document.
 */
typedef enum piece_buf_kind : uint8_t {
    PIECE_BUF_ORIG = 0U,
    PIECE_BUF_ADD = 1U
} piece_buf_kind_t;

typedef struct piece {
    piece_buf_kind_t buf;
    size_t start;
    size_t len;
    size_t newlines;
} piece_t;

typedef struct edit_op {
    bool is_insert;
    size_t offset;
    size_t add_start;
    size_t len;
} edit_op_t;

struct gpui_piece_table {
    char *orig;
    size_t orig_len;

    char *add;
    size_t add_len;
    size_t add_cap;

    piece_t *pieces;
    size_t piece_count;
    size_t piece_cap;

    edit_op_t *undo_stack;
    size_t undo_len;
    size_t undo_cap;

    edit_op_t *redo_stack;
    size_t redo_len;
    size_t redo_cap;

    size_t total_bytes;
    size_t total_newlines;
    gpui_allocator_t backing;
};

static size_t count_newlines(const char *s, size_t len) {
    /* Borrow-free 8-byte SWAR parallel newline counter (exact for all byte pairs incl. \n\v) */
    size_t nl = 0U;
    size_t i = 0U;
    const uint64_t nl_mask = 0x0A0A0A0A0A0A0A0AULL;
    const uint64_t low7 = 0x7F7F7F7F7F7F7F7FULL;
    for (; i + 8U <= len; i += 8U) {
        uint64_t w = 0U;
        memcpy(&w, s + i, 8U);
        uint64_t x = w ^ nl_mask;
        uint64_t t = (x & low7) + low7;
        uint64_t hits = ~(t | x | low7);
        if (hits != 0ULL) {
            nl += (size_t)__builtin_popcountll(hits);
        }
    }
    for (; i < len; ++i) {
        if (s[i] == '\n') {
            nl += 1U;
        }
    }
    return nl;
}

static const char *piece_data(const gpui_piece_table_t *pt, const piece_t *p) {
    return (p->buf == PIECE_BUF_ORIG ? pt->orig : pt->add) + p->start;
}

static gpui_status_t ensure_add_cap(gpui_piece_table_t *pt, size_t need) {
    size_t req = 0U;
    if (gpui_ckd_add_size(&req, pt->add_len, need)) {
        return GPUI_ERR_OVERFLOW;
    }
    if (req <= pt->add_cap) {
        return GPUI_OK;
    }
    size_t new_cap = pt->add_cap > 0U ? pt->add_cap * 2U : 4096U;
    while (new_cap < req) {
        if (new_cap > (SIZE_MAX >> 1U)) {
            return GPUI_ERR_OVERFLOW;
        }
        new_cap *= 2U;
    }
    char *nb = (char *)pt->backing.realloc(pt->backing.ctx, pt->add, pt->add_cap, new_cap, GPUI_CACHE_LINE_SIZE);
    if (nb == nullptr) {
        return GPUI_ERR_OUT_OF_MEMORY;
    }
    pt->add = nb;
    pt->add_cap = new_cap;
    return GPUI_OK;
}

static gpui_status_t ensure_piece_cap(gpui_piece_table_t *pt, size_t extra) {
    size_t req = 0U;
    if (gpui_ckd_add_size(&req, pt->piece_count, extra)) {
        return GPUI_ERR_OVERFLOW;
    }
    if (req <= pt->piece_cap) {
        return GPUI_OK;
    }
    size_t new_cap = pt->piece_cap > 0U ? pt->piece_cap : 64U;
    while (new_cap < req) {
        if (new_cap > (SIZE_MAX >> 1U)) {
            return GPUI_ERR_OVERFLOW;
        }
        new_cap *= 2U;
    }
    size_t new_bytes = 0U;
    if (gpui_ckd_mul_size(&new_bytes, new_cap, sizeof(piece_t))) {
        return GPUI_ERR_OVERFLOW;
    }
    piece_t *np = (piece_t *)pt->backing.realloc(
        pt->backing.ctx,
        pt->pieces,
        pt->piece_cap * sizeof(piece_t),
        new_bytes,
        GPUI_CACHE_LINE_SIZE);
    if (np == nullptr) {
        return GPUI_ERR_OUT_OF_MEMORY;
    }
    pt->pieces = np;
    pt->piece_cap = new_cap;
    return GPUI_OK;
}

static gpui_status_t push_edit_stack(
    gpui_piece_table_t *pt,
    edit_op_t **stack,
    size_t *len,
    size_t *cap,
    edit_op_t op) {
    if (*len >= *cap) {
        size_t nc = *cap > 0U ? *cap : 64U;
        if (*cap > 0U) {
            if (nc > (SIZE_MAX >> 1U)) {
                return GPUI_ERR_OVERFLOW;
            }
            nc *= 2U;
        }
        size_t nb = 0U;
        if (gpui_ckd_mul_size(&nb, nc, sizeof(edit_op_t))) {
            return GPUI_ERR_OVERFLOW;
        }
        edit_op_t *ns = (edit_op_t *)pt->backing.realloc(
            pt->backing.ctx,
            *stack,
            *cap * sizeof(edit_op_t),
            nb,
            alignof(edit_op_t));
        if (ns == nullptr) {
            return GPUI_ERR_OUT_OF_MEMORY;
        }
        *stack = ns;
        *cap = nc;
    }
    (*stack)[(*len)++] = op;
    return GPUI_OK;
}

gpui_piece_table_t *gpui_piece_table_create(
    const char *initial_utf8,
    size_t initial_len,
    gpui_allocator_t backing) {
    if (backing.alloc == nullptr || backing.realloc == nullptr || backing.free == nullptr ||
        (initial_utf8 == nullptr && initial_len > 0U)) {
        return nullptr;
    }
    gpui_piece_table_t *pt = (gpui_piece_table_t *)backing.alloc(
        backing.ctx, sizeof(gpui_piece_table_t), alignof(gpui_piece_table_t));
    if (pt == nullptr) {
        return nullptr;
    }
    memset(pt, 0, sizeof(*pt));
    pt->backing = backing;

    if (initial_len > 0U) {
        pt->orig = (char *)backing.alloc(backing.ctx, initial_len, GPUI_CACHE_LINE_SIZE);
        if (pt->orig == nullptr) {
            gpui_piece_table_destroy(pt);
            return nullptr;
        }
        memcpy(pt->orig, initial_utf8, initial_len);
        pt->orig_len = initial_len;

        if (ensure_piece_cap(pt, 1U) != GPUI_OK) {
            gpui_piece_table_destroy(pt);
            return nullptr;
        }
        size_t nl = count_newlines(pt->orig, initial_len);
        pt->pieces[0].buf = PIECE_BUF_ORIG;
        pt->pieces[0].start = 0U;
        pt->pieces[0].len = initial_len;
        pt->pieces[0].newlines = nl;
        pt->piece_count = 1U;
        pt->total_bytes = initial_len;
        pt->total_newlines = nl;
    }
    return pt;
}

void gpui_piece_table_destroy(gpui_piece_table_t *pt) {
    if (pt == nullptr) {
        return;
    }
    gpui_allocator_t b = pt->backing;
    if (pt->orig != nullptr) { b.free(b.ctx, pt->orig, pt->orig_len); }
    if (pt->add != nullptr) { b.free(b.ctx, pt->add, pt->add_cap); }
    if (pt->pieces != nullptr) { b.free(b.ctx, pt->pieces, pt->piece_cap * sizeof(piece_t)); }
    if (pt->undo_stack != nullptr) { b.free(b.ctx, pt->undo_stack, pt->undo_cap * sizeof(edit_op_t)); }
    if (pt->redo_stack != nullptr) { b.free(b.ctx, pt->redo_stack, pt->redo_cap * sizeof(edit_op_t)); }
    b.free(b.ctx, pt, sizeof(gpui_piece_table_t));
}

static gpui_status_t insert_raw_add_slice(
    gpui_piece_table_t *pt,
    size_t byte_offset,
    size_t add_start,
    size_t len) {
    if (byte_offset > pt->total_bytes) {
        return GPUI_ERR_INVALID_ARG;
    }
    if (len == 0U) {
        return GPUI_OK;
    }
    gpui_status_t st = ensure_piece_cap(pt, 2U);
    if (st != GPUI_OK) {
        return st;
    }

    size_t nl = count_newlines(pt->add + add_start, len);
    piece_t np = {
        .buf = PIECE_BUF_ADD,
        .start = add_start,
        .len = len,
        .newlines = nl,
    };

    size_t cur_off = 0U;
    size_t idx = 0U;
    while (idx < pt->piece_count && cur_off + pt->pieces[idx].len < byte_offset) {
        cur_off += pt->pieces[idx].len;
        idx += 1U;
    }

    if (idx == pt->piece_count) {
        /* Append at end; coalesce if contiguous in add buffer */
        if (idx > 0U && pt->pieces[idx - 1U].buf == PIECE_BUF_ADD &&
            pt->pieces[idx - 1U].start + pt->pieces[idx - 1U].len == add_start) {
            pt->pieces[idx - 1U].len += len;
            pt->pieces[idx - 1U].newlines += nl;
        } else {
            pt->pieces[pt->piece_count++] = np;
        }
    } else if (cur_off == byte_offset) {
        /* Insert before piece idx */
        memmove(&pt->pieces[idx + 1U], &pt->pieces[idx], (pt->piece_count - idx) * sizeof(piece_t));
        pt->pieces[idx] = np;
        pt->piece_count += 1U;
    } else if (cur_off + pt->pieces[idx].len == byte_offset) {
        /* Insert after piece idx (coalesce if contiguous in add buffer) */
        if (pt->pieces[idx].buf == PIECE_BUF_ADD &&
            pt->pieces[idx].start + pt->pieces[idx].len == add_start) {
            pt->pieces[idx].len += len;
            pt->pieces[idx].newlines += nl;
        } else {
            memmove(&pt->pieces[idx + 2U], &pt->pieces[idx + 1U], (pt->piece_count - idx - 1U) * sizeof(piece_t));
            pt->pieces[idx + 1U] = np;
            pt->piece_count += 1U;
        }
    } else {
        /* Split piece idx into left + np + right (scan shorter half only) */
        size_t split = byte_offset - cur_off;
        piece_t orig_p = pt->pieces[idx];
        const char *base = piece_data(pt, &orig_p);
        size_t right_len = orig_p.len - split;
        size_t left_nl = 0U;
        size_t right_nl = 0U;
        if (split <= right_len) {
            left_nl = count_newlines(base, split);
            right_nl = orig_p.newlines - left_nl;
        } else {
            right_nl = count_newlines(base + split, right_len);
            left_nl = orig_p.newlines - right_nl;
        }
        piece_t left = {
            .buf = orig_p.buf,
            .start = orig_p.start,
            .len = split,
            .newlines = left_nl,
        };
        piece_t right = {
            .buf = orig_p.buf,
            .start = orig_p.start + split,
            .len = right_len,
            .newlines = right_nl,
        };
        memmove(&pt->pieces[idx + 3U], &pt->pieces[idx + 1U], (pt->piece_count - idx - 1U) * sizeof(piece_t));
        pt->pieces[idx] = left;
        pt->pieces[idx + 1U] = np;
        pt->pieces[idx + 2U] = right;
        pt->piece_count += 2U;
    }

    pt->total_bytes += len;
    pt->total_newlines += nl;
    return GPUI_OK;
}

static gpui_status_t delete_raw(gpui_piece_table_t *pt, size_t byte_offset, size_t len) {
    if (byte_offset > pt->total_bytes || len > pt->total_bytes - byte_offset) {
        return GPUI_ERR_INVALID_ARG;
    }
    if (len == 0U) {
        return GPUI_OK;
    }
    gpui_status_t st = ensure_piece_cap(pt, 1U);
    if (st != GPUI_OK) {
        return st;
    }

    size_t del_start = byte_offset;
    size_t del_end = byte_offset + len;
    size_t cur_off = 0U;
    size_t read_idx = 0U;
    size_t write_idx = 0U;
    size_t removed_nl = 0U;
    bool split_inserted = false;

    while (read_idx < pt->piece_count) {
        piece_t p = pt->pieces[read_idx];
        size_t p_start = cur_off;
        size_t p_end = cur_off + p.len;
        cur_off = p_end;

        if (p_end <= del_start || p_start >= del_end) {
            pt->pieces[write_idx++] = p;
            read_idx += 1U;
            continue;
        }
        if (del_start <= p_start && del_end >= p_end) {
            /* Entire piece deleted: skip without per-iteration memmove */
            removed_nl += p.newlines;
            read_idx += 1U;
            continue;
        }
        const char *base = piece_data(pt, &p);
        if (del_start > p_start && del_end < p_end) {
            /* Delete strictly inside single piece -> split into left + right */
            size_t left_len = del_start - p_start;
            size_t mid_len = del_end - del_start;
            size_t right_len = p_end - del_end;
            size_t mid_nl = count_newlines(base + left_len, mid_len);
            size_t left_nl = 0U;
            size_t right_nl = 0U;
            if (left_len <= right_len) {
                left_nl = count_newlines(base, left_len);
                right_nl = p.newlines - left_nl - mid_nl;
            } else {
                right_nl = count_newlines(base + left_len + mid_len, right_len);
                left_nl = p.newlines - right_nl - mid_nl;
            }
            removed_nl += mid_nl;

            piece_t left = {
                .buf = p.buf,
                .start = p.start,
                .len = left_len,
                .newlines = left_nl,
            };
            piece_t right = {
                .buf = p.buf,
                .start = p.start + left_len + mid_len,
                .len = right_len,
                .newlines = right_nl,
            };
            size_t tail_count = pt->piece_count - read_idx - 1U;
            memmove(&pt->pieces[write_idx + 2U], &pt->pieces[read_idx + 1U], tail_count * sizeof(piece_t));
            pt->pieces[write_idx] = left;
            pt->pieces[write_idx + 1U] = right;
            pt->piece_count = write_idx + 2U + tail_count;
            split_inserted = true;
            break;
        }
        if (del_start <= p_start) {
            /* Trim left side of piece */
            size_t cut = del_end - p_start;
            size_t remain = p.len - cut;
            size_t cut_nl = (cut <= remain)
                                ? count_newlines(base, cut)
                                : (p.newlines - count_newlines(base + cut, remain));
            removed_nl += cut_nl;
            p.start += cut;
            p.len = remain;
            p.newlines -= cut_nl;
            pt->pieces[write_idx++] = p;
            read_idx += 1U;
            continue;
        }
        /* Trim right side of piece */
        size_t keep = del_start - p_start;
        size_t cut = p.len - keep;
        size_t cut_nl = (cut <= keep)
                            ? count_newlines(base + keep, cut)
                            : (p.newlines - count_newlines(base, keep));
        removed_nl += cut_nl;
        p.len = keep;
        p.newlines -= cut_nl;
        pt->pieces[write_idx++] = p;
        read_idx += 1U;
    }

    if (!split_inserted) {
        pt->piece_count = write_idx;
    }
    pt->total_bytes -= len;
    pt->total_newlines -= removed_nl;
    return GPUI_OK;
}

gpui_status_t gpui_piece_table_insert(gpui_piece_table_t *pt, size_t byte_offset, const char *utf8, size_t len) {
    if (pt == nullptr || (utf8 == nullptr && len > 0U) || byte_offset > pt->total_bytes) {
        return GPUI_ERR_INVALID_ARG;
    }
    if (len == 0U) {
        return GPUI_OK;
    }
    gpui_status_t st = ensure_add_cap(pt, len);
    if (st != GPUI_OK) {
        return st;
    }
    size_t add_start = pt->add_len;
    memcpy(pt->add + add_start, utf8, len);
    pt->add_len += len;

    st = insert_raw_add_slice(pt, byte_offset, add_start, len);
    if (st != GPUI_OK) {
        return st;
    }
    edit_op_t op = {.is_insert = true, .offset = byte_offset, .add_start = add_start, .len = len};
    (void)push_edit_stack(pt, &pt->undo_stack, &pt->undo_len, &pt->undo_cap, op);
    pt->redo_len = 0U;
    return GPUI_OK;
}

gpui_status_t gpui_piece_table_delete(gpui_piece_table_t *pt, size_t byte_offset, size_t len) {
    if (pt == nullptr || byte_offset > pt->total_bytes || len > pt->total_bytes - byte_offset) {
        return GPUI_ERR_INVALID_ARG;
    }
    if (len == 0U) {
        return GPUI_OK;
    }
    /* Copy deleted bytes into append-only add buffer so undo can restore them in O(1) */
    gpui_status_t st = ensure_add_cap(pt, len);
    if (st != GPUI_OK) {
        return st;
    }
    size_t saved_start = pt->add_len;
    (void)gpui_piece_table_read(pt, byte_offset, pt->add + saved_start, len);
    pt->add_len += len;

    st = delete_raw(pt, byte_offset, len);
    if (st != GPUI_OK) {
        return st;
    }
    edit_op_t op = {.is_insert = false, .offset = byte_offset, .add_start = saved_start, .len = len};
    (void)push_edit_stack(pt, &pt->undo_stack, &pt->undo_len, &pt->undo_cap, op);
    pt->redo_len = 0U;
    return GPUI_OK;
}

gpui_status_t gpui_piece_table_undo(gpui_piece_table_t *pt) {
    if (pt == nullptr || pt->undo_len == 0U) {
        return GPUI_ERR_NOT_FOUND;
    }
    edit_op_t op = pt->undo_stack[--pt->undo_len];
    gpui_status_t st = op.is_insert
                           ? delete_raw(pt, op.offset, op.len)
                           : insert_raw_add_slice(pt, op.offset, op.add_start, op.len);
    if (st == GPUI_OK) {
        (void)push_edit_stack(pt, &pt->redo_stack, &pt->redo_len, &pt->redo_cap, op);
    }
    return st;
}

gpui_status_t gpui_piece_table_redo(gpui_piece_table_t *pt) {
    if (pt == nullptr || pt->redo_len == 0U) {
        return GPUI_ERR_NOT_FOUND;
    }
    edit_op_t op = pt->redo_stack[--pt->redo_len];
    gpui_status_t st = op.is_insert
                           ? insert_raw_add_slice(pt, op.offset, op.add_start, op.len)
                           : delete_raw(pt, op.offset, op.len);
    if (st == GPUI_OK) {
        (void)push_edit_stack(pt, &pt->undo_stack, &pt->undo_len, &pt->undo_cap, op);
    }
    return st;
}

size_t gpui_piece_table_byte_len(const gpui_piece_table_t *pt) {
    return pt != nullptr ? pt->total_bytes : 0U;
}

size_t gpui_piece_table_line_count(const gpui_piece_table_t *pt) {
    return pt != nullptr ? (pt->total_newlines + 1U) : 0U;
}

size_t gpui_piece_table_piece_count(const gpui_piece_table_t *pt) {
    return pt != nullptr ? pt->piece_count : 0U;
}

size_t gpui_piece_table_read(const gpui_piece_table_t *pt, size_t byte_offset, char *dst, size_t dst_cap) {
    if (pt == nullptr || dst == nullptr || dst_cap == 0U || byte_offset >= pt->total_bytes) {
        return 0U;
    }
    size_t copied = 0U;
    size_t cur_off = 0U;
    for (size_t i = 0U; i < pt->piece_count && copied < dst_cap; ++i) {
        const piece_t *p = &pt->pieces[i];
        if (cur_off + p->len <= byte_offset) {
            cur_off += p->len;
            continue;
        }
        size_t local_start = (byte_offset > cur_off) ? (byte_offset - cur_off) : 0U;
        size_t avail = p->len - local_start;
        size_t take = avail < (dst_cap - copied) ? avail : (dst_cap - copied);
        memcpy(dst + copied, piece_data(pt, p) + local_start, take);
        copied += take;
        cur_off += p->len;
    }
    return copied;
}

size_t gpui_piece_table_get_line(const gpui_piece_table_t *pt, size_t line_idx, char *dst, size_t dst_cap) {
    if (pt == nullptr || dst == nullptr || dst_cap == 0U || line_idx > pt->total_newlines) {
        return 0U;
    }
    /* Fast skip pieces using cached newline counts */
    size_t cur_line = 0U;
    size_t p_idx = 0U;
    while (p_idx < pt->piece_count && cur_line + pt->pieces[p_idx].newlines < line_idx) {
        cur_line += pt->pieces[p_idx].newlines;
        p_idx += 1U;
    }

    size_t copied = 0U;
    bool capturing = (cur_line == line_idx);
    for (; p_idx < pt->piece_count; ++p_idx) {
        const piece_t *p = &pt->pieces[p_idx];
        const char *data = piece_data(pt, p);
        size_t pos = 0U;
        while (!capturing && pos < p->len) {
            if (data[pos++] == '\n') {
                cur_line += 1U;
                if (cur_line == line_idx) {
                    capturing = true;
                }
            }
        }
        while (capturing && pos < p->len) {
            char ch = data[pos++];
            if (ch == '\n') {
                return copied;
            }
            if (copied < dst_cap) {
                dst[copied++] = ch;
            }
        }
    }
    return copied;
}
