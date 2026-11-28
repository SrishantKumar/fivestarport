#pragma once
#ifndef PG_WIN_UNISTD_H
#define PG_WIN_UNISTD_H

#include <windows.h>
#include <io.h>
#include <direct.h>
#include <process.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#ifndef F_OK
#define F_OK 0
#define W_OK 2
#define R_OK 4
#endif

static inline int usleep(unsigned int usec) {
    DWORD ms = (usec + 999) / 1000;
    if (ms == 0 && usec > 0) ms = 1;
    Sleep(ms);
    return 0;
}

static inline unsigned int sleep(unsigned int seconds) {
    Sleep(seconds * 1000);
    return 0;
}

#ifndef mkdir
static inline int pg_mkdir(const char *path, int mode) {
    (void)mode;
    return _mkdir(path);
}
#define mkdir(p, m) pg_mkdir(p, m)
#endif

#define ftruncate _chsize_s

static inline int fsync(int fd) {
    return _commit(fd);
}

static inline int64_t pread(int fd, void *buf, size_t count, int64_t offset) {
    HANDLE h = (HANDLE)_get_osfhandle(fd);
    if (h == INVALID_HANDLE_VALUE) return -1;
    OVERLAPPED ov = {0};
    ov.Offset = (DWORD)(offset & 0xFFFFFFFFULL);
    ov.OffsetHigh = (DWORD)((uint64_t)offset >> 32);
    DWORD got = 0;
    if (!ReadFile(h, buf, (DWORD)count, &got, &ov)) return -1;
    return (int64_t)got;
}

static inline int64_t pwrite(int fd, const void *buf, size_t count, int64_t offset) {
    HANDLE h = (HANDLE)_get_osfhandle(fd);
    if (h == INVALID_HANDLE_VALUE) return -1;
    OVERLAPPED ov = {0};
    ov.Offset = (DWORD)(offset & 0xFFFFFFFFULL);
    ov.OffsetHigh = (DWORD)((uint64_t)offset >> 32);
    DWORD written = 0;
    if (!WriteFile(h, buf, (DWORD)count, &written, &ov)) return -1;
    return (int64_t)written;
}

#ifdef __cplusplus
}
#endif
#endif // PG_WIN_UNISTD_H
