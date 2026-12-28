#ifndef GPUI_WASM_STDIO_H
#define GPUI_WASM_STDIO_H

#include <stddef.h>

typedef struct wasm_file FILE;

int snprintf(char *restrict buf, size_t size, const char *restrict fmt, ...);
FILE *fopen(const char *path, const char *mode);
int fclose(FILE *fp);
size_t fwrite(const void *ptr, size_t size, size_t nmemb, FILE *fp);
int fprintf(FILE *fp, const char *fmt, ...);

#endif
