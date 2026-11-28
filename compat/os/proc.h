#pragma once
#include <windows.h>
#include <stdint.h>

static inline size_t os_proc_available_memory(void) {
    MEMORYSTATUSEX ms;
    ms.dwLength = sizeof(ms);
    if (GlobalMemoryStatusEx(&ms)) {
        return (size_t)ms.ullAvailPhys;
    }
    return (size_t)(4ULL << 30);
}
