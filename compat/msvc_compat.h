#pragma once
#ifndef PG_MSVC_COMPAT_H
#define PG_MSVC_COMPAT_H

#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <winsock2.h>
#include <windows.h>
#include <bcrypt.h>
#include <intrin.h>
#include <io.h>
#include <direct.h>
#include <process.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <time.h>
#include <sys/stat.h>

#ifdef _MSC_VER
#ifndef __clang__
#define __attribute__(x)
#ifndef _Thread_local
#define _Thread_local __declspec(thread)
#endif
#endif
#define __builtin_expect(x, v) (x)
#ifndef __cplusplus
#ifndef inline
#define inline __inline
#endif
#endif
static __inline int __pg_ctz(unsigned int x) { unsigned long r = 0; return _BitScanForward(&r, x) ? (int)r : 32; }
static __inline int __pg_clz(unsigned int x) { unsigned long r = 0; return _BitScanReverse(&r, x) ? (int)(31 - r) : 32; }
static __inline int __pg_ctzll(unsigned long long x) { unsigned long r = 0; return _BitScanForward64(&r, x) ? (int)r : 64; }
static __inline int __pg_clzll(unsigned long long x) { unsigned long r = 0; return _BitScanReverse64(&r, x) ? (int)(63 - r) : 64; }
#ifndef __clang__
#define __builtin_ctz(x) __pg_ctz(x)
#define __builtin_clz(x) __pg_clz(x)
#define __builtin_ctzll(x) __pg_ctzll(x)
#define __builtin_clzll(x) __pg_clzll(x)
#define __builtin_popcount(x) ((int)__popcnt(x))
#define __builtin_popcountll(x) ((int)__popcnt64(x))
#endif
#endif

#ifndef PATH_MAX
#define PATH_MAX 4096
#endif

#ifndef strcasecmp
#define strcasecmp _stricmp
#endif
#ifndef strncasecmp
#define strncasecmp _strnicmp
#endif
#ifndef strtok_r
#define strtok_r strtok_s
#endif

#ifndef S_ISDIR
#define S_ISDIR(m) (((m) & _S_IFMT) == _S_IFDIR)
#endif
#ifndef S_ISREG
#define S_ISREG(m) (((m) & _S_IFMT) == _S_IFREG)
#endif

#ifndef CLOCK_REALTIME
#define CLOCK_REALTIME 0
#endif
#ifndef CLOCK_MONOTONIC
#define CLOCK_MONOTONIC 1
#endif
#ifndef CLOCK_UPTIME_RAW
#define CLOCK_UPTIME_RAW 1
#endif

static __inline int pg_clock_gettime(int clk_id, struct timespec *tp) {
    (void)clk_id;
    if (!tp) return -1;
    if (clk_id == CLOCK_MONOTONIC) {
        static LARGE_INTEGER freq = {0};
        if (freq.QuadPart == 0) QueryPerformanceFrequency(&freq);
        LARGE_INTEGER now;
        QueryPerformanceCounter(&now);
        tp->tv_sec = (time_t)(now.QuadPart / freq.QuadPart);
        tp->tv_nsec = (long)(((now.QuadPart % freq.QuadPart) * 1000000000LL) / freq.QuadPart);
    } else {
        timespec_get(tp, TIME_UTC);
    }
    return 0;
}
#define clock_gettime pg_clock_gettime

static __inline void arc4random_buf(void *buf, size_t nbytes) {
    if (buf && nbytes > 0) {
        BCryptGenRandom(NULL, (PUCHAR)buf, (ULONG)nbytes, BCRYPT_USE_SYSTEM_PREFERRED_RNG);
    }
}

static __inline int setenv(const char *name, const char *value, int overwrite) {
    if (!overwrite && getenv(name) != NULL) return 0;
    return _putenv_s(name, value ? value : "") == 0 ? 0 : -1;
}

#ifndef O_CLOEXEC
#define O_CLOEXEC 0
#endif
#ifndef O_NONBLOCK
#define O_NONBLOCK 0
#endif
#ifndef O_DIRECTORY
#define O_DIRECTORY 0
#endif
#ifndef O_NOFOLLOW
#define O_NOFOLLOW 0
#endif

#endif // PG_MSVC_COMPAT_H
