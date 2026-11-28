#pragma once
#ifndef PG_WIN_OS_CLOCK_H
#define PG_WIN_OS_CLOCK_H

#include <windows.h>
#include <stdint.h>

#ifndef CLOCK_UPTIME_RAW
#define CLOCK_UPTIME_RAW 1
#endif

static inline uint64_t clock_gettime_nsec_np(int clk_id) {
    (void)clk_id;
    static LARGE_INTEGER freq = {0};
    if (freq.QuadPart == 0) QueryPerformanceFrequency(&freq);
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    return (uint64_t)((now.QuadPart * 1000000000ULL) / (uint64_t)freq.QuadPart);
}

#endif // PG_WIN_OS_CLOCK_H
