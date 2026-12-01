#pragma once
#include <stdlib.h>
#define MALLOC_CAP_SPIRAM 1
#define MALLOC_CAP_DMA 2
#define MALLOC_CAP_INTERNAL 4
#define MALLOC_CAP_8BIT 8
inline void* heap_caps_malloc(size_t n, unsigned) { return malloc(n); }
inline void* heap_caps_calloc(size_t a, size_t b, unsigned) { return calloc(a, b); }
inline void heap_caps_free(void* p) { free(p); }
