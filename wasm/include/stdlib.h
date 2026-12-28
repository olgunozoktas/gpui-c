#ifndef GPUI_WASM_STDLIB_H
#define GPUI_WASM_STDLIB_H

#include <stddef.h>
#include <stdint.h>

void *malloc(size_t size);
void *calloc(size_t nmemb, size_t size);
void *realloc(void *ptr, size_t size);
void *aligned_alloc(size_t alignment, size_t size);
void free(void *ptr);
const char *getenv(const char *name);

#endif
