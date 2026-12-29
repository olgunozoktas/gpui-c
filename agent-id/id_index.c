/* A standalone C99 or C++11 example. Only id_index.h is needed. */
#include "id_index.h"
#include <stdio.h>

int main(void) {
    gpui_id_index_t index;
    const char *names[] = {"Save", "Cancel"};
    const uint64_t save = gpui_id_make(7, 42);
    gpui_id_index_reset(&index);
    if (gpui_id_index_insert(&index, save) != 0) return 1;
    if (gpui_id_index_insert(&index, gpui_id_make(7, 43)) != 1) return 2;
    if (gpui_id_index_insert(&index, save) != GPUI_ID_DUPLICATE) return 3;
    if (gpui_id_index_find(&index, gpui_id_make(8, 42)) != GPUI_ID_MISSING) return 4;
    int pos = gpui_id_index_find(&index, save);
    if (pos != 0) return 5;
    puts(names[pos]);
    return 0;
}
