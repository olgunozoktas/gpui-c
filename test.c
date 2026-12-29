#include "id_map.h"
#include <assert.h>
static void *allocate(void *ctx, size_t bytes, size_t align) {
    assert(align == 8);
    return *(int *)ctx ? NULL : malloc(bytes);
}
static void release(void *ctx, void *p, size_t bytes) {
    (void)ctx;
    assert(bytes);
    free(p);
}
int main(void) {
#ifdef __cplusplus
    gpui_id_map_t m = {};
#else
    gpui_id_map_t m = {0};
#endif
    int fail = 0;
    m.ctx = &fail;
    m.alloc = allocate;
    m.release = release;
    assert(!gpui_id_map_reserve(&m, 1));
    assert(gpui_id_map_insert(&m, UINT64_MAX) == 0);
    fail = 1;
    assert(gpui_id_map_insert(&m, UINT64_MAX) == GPUI_MAP_DUPLICATE);
    assert(gpui_id_map_insert(&m, 0) == GPUI_MAP_ERROR);
    assert(!gpui_id_map_find(&m, UINT64_MAX));
    assert(gpui_id_map_reserve(&m, UINT32_MAX) == GPUI_MAP_ERROR);
    fail = 0;
    assert(gpui_id_map_insert(&m, 0) == 1);
    gpui_id_map_reset(&m);
    assert(gpui_id_map_find(&m, 0) == GPUI_MAP_MISSING);
    for (int i=0;i<1000000;i++)
        assert(gpui_id_map_insert(&m, gpui_map_key((uint32_t)i,7)) == i);
    for (int i=0;i<1000000;i++) {
        int j=(int)(((uint64_t)i * 7919U) % 1000000U);
        assert(gpui_id_map_find(&m, gpui_map_key((uint32_t)j,7)) == j);
    }
    gpui_id_map_destroy(&m);
    assert(!gpui_id_map_bytes(&m));
    gpui_id_map_destroy(&m);
    return 0;
}
