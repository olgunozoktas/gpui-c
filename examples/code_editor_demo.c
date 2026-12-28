#include "gpui/gpui.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main(void) {
    /* 1,000,000-line code editor smoke & timing demo */
    const size_t LINES = 1000000U;
    const char *tpl = "const uint32_t frame_id = 0;\n";
    size_t tpl_len = strlen(tpl);
    char *buf = (char *)malloc(LINES * tpl_len);
    if (buf == nullptr) {
        return 1;
    }
    for (size_t i = 0U; i < LINES; ++i) {
        memcpy(buf + i * tpl_len, tpl, tpl_len);
    }

    uint64_t t0 = gpui_time_now_ns();
    gpui_code_editor_t ed;
    (void)gpui_editor_init(&ed, buf, LINES * tpl_len, gpui_allocator_system());
    free(buf);
    uint64_t t1 = gpui_time_now_ns();

    ed.cursor_offset = (LINES / 2U) * tpl_len;
    (void)gpui_editor_insert_text(&ed, "// Inserted at line 500,000!\n", 29U);
    uint64_t t2 = gpui_time_now_ns();

    char line_out[128] = {0};
    size_t n = gpui_piece_table_get_line(ed.doc, LINES / 2U, line_out, sizeof(line_out) - 1U);
    line_out[n] = '\0';
    printf("1M-line PieceTable load: %.2f ms | mid-file insert: %.4f ms | lines=%zu | line[500000]='%s'\n",
           (double)(t1 - t0) / 1e6, (double)(t2 - t1) / 1e6,
           gpui_piece_table_line_count(ed.doc), line_out);

    gpui_editor_destroy(&ed);
    return 0;
}
