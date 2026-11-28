#pragma once
#ifndef PG_WIN_EXECINFO_H
#define PG_WIN_EXECINFO_H

#include <windows.h>
#include <stdlib.h>

static inline int backtrace(void **buffer, int size) {
    return (int)CaptureStackBackTrace(0, (ULONG)size, buffer, NULL);
}

static inline char **backtrace_symbols(void *const *buffer, int size) {
    (void)buffer; (void)size;
    return NULL;
}

#endif // PG_WIN_EXECINFO_H
