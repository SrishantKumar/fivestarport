#pragma once
#ifndef PG_WIN_SYS_STATVFS_H
#define PG_WIN_SYS_STATVFS_H

#include <windows.h>
#include <stdint.h>

struct statvfs {
    unsigned long f_bsize;
    unsigned long f_frsize;
    uint64_t f_blocks;
    uint64_t f_bfree;
    uint64_t f_bavail;
    uint64_t f_files;
    uint64_t f_ffree;
    uint64_t f_favail;
    unsigned long f_fsid;
    unsigned long f_flag;
    unsigned long f_namemax;
};

static inline int statvfs(const char *path, struct statvfs *buf) {
    if (!buf) return -1;
    ULARGE_INTEGER avail, total, freeBytes;
    if (!GetDiskFreeSpaceExA(path, &avail, &total, &freeBytes)) return -1;
    buf->f_bsize = 4096;
    buf->f_frsize = 4096;
    buf->f_blocks = total.QuadPart / 4096;
    buf->f_bfree = freeBytes.QuadPart / 4096;
    buf->f_bavail = avail.QuadPart / 4096;
    buf->f_files = 0;
    buf->f_ffree = 0;
    buf->f_favail = 0;
    buf->f_fsid = 0;
    buf->f_flag = 0;
    buf->f_namemax = 255;
    return 0;
}

#endif // PG_WIN_SYS_STATVFS_H
