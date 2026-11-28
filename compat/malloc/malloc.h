#pragma once
#include <malloc.h>
#include <stddef.h>
static inline size_t malloc_size(const void *ptr) {
    return ptr ? _msize((void *)ptr) : 0;
}
