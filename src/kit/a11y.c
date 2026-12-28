#include "gpui/kit.h"

#include <string.h>

gpui_status_t gpui_a11y_init(gpui_a11y_tree_t *tree, uint32_t capacity, gpui_allocator_t backing) {
    if (tree == nullptr || capacity == 0U || backing.alloc == nullptr || backing.free == nullptr) {
        return GPUI_ERR_INVALID_ARG;
    }
    size_t bytes = 0U;
    if (gpui_ckd_mul_size(&bytes, (size_t)capacity, sizeof(gpui_a11y_node_t))) {
        return GPUI_ERR_OVERFLOW;
    }
    memset(tree, 0, sizeof(*tree));
    tree->backing = backing;
    tree->nodes = (gpui_a11y_node_t *)backing.alloc(
        backing.ctx, bytes, alignof(gpui_a11y_node_t));
    if (tree->nodes == nullptr) {
        return GPUI_ERR_OUT_OF_MEMORY;
    }
    tree->capacity = capacity;
    tree->count = 0U;
    return GPUI_OK;
}

void gpui_a11y_destroy(gpui_a11y_tree_t *tree) {
    if (tree == nullptr) {
        return;
    }
    if (tree->nodes != nullptr && tree->backing.free != nullptr) {
        tree->backing.free(tree->backing.ctx, tree->nodes, (size_t)tree->capacity * sizeof(gpui_a11y_node_t));
    }
    memset(tree, 0, sizeof(*tree));
}

void gpui_a11y_begin_frame(gpui_a11y_tree_t *tree) {
    if (tree != nullptr) {
        tree->count = 0U;
    }
}

gpui_status_t gpui_a11y_push(gpui_a11y_tree_t *tree, const gpui_a11y_node_t *node) {
    if (tree == nullptr || node == nullptr) {
        return GPUI_ERR_INVALID_ARG;
    }
    if (tree->count >= tree->capacity) {
        return GPUI_ERR_CAPACITY_EXCEEDED;
    }
    gpui_a11y_node_t copy = *node;
    copy.label[sizeof(copy.label) - 1U] = '\0';
    tree->nodes[tree->count++] = copy;
    return GPUI_OK;
}

const gpui_a11y_node_t *gpui_a11y_find(const gpui_a11y_tree_t *tree, uint64_t id) {
    if (tree == nullptr) {
        return nullptr;
    }
    for (uint32_t i = 0U; i < tree->count; ++i) {
        if (tree->nodes[i].id == id) {
            return &tree->nodes[i];
        }
    }
    return nullptr;
}
