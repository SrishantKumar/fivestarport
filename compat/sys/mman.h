#pragma once
#ifndef PG_WIN_SYS_MMAN_H
#define PG_WIN_SYS_MMAN_H

#include <windows.h>
#include <stddef.h>

#define PROT_NONE  0x0
#define PROT_READ  0x1
#define PROT_WRITE 0x2
#define PROT_EXEC  0x4

#define MAP_PRIVATE   0x02
#define MAP_ANONYMOUS 0x20
#define MAP_ANON      MAP_ANONYMOUS
#define MAP_FAILED    ((void *)-1)

#define MADV_NORMAL        0
#define MADV_FREE_REUSABLE 7
#define MADV_FREE_REUSE    8
#define MINCORE_INCORE     0x1
#define MINCORE_PAGED_OUT  0x20

static inline int madvise(void *addr, size_t len, int advice) {
    (void)addr; (void)len; (void)advice;
    return 0;
}

static inline int mincore(const void *addr, size_t len, char *vec) {
    (void)addr; (void)len; (void)vec;
    return -1;
}

static inline void *mmap(void *addr, size_t len, int prot, int flags, int fd, long long offset) {
    (void)addr; (void)flags; (void)fd; (void)offset;
    DWORD p = (prot & PROT_WRITE) ? PAGE_READWRITE : (prot & PROT_READ) ? PAGE_READONLY : PAGE_NOACCESS;
    void *res = VirtualAlloc(NULL, len, MEM_RESERVE | MEM_COMMIT, p);
    return res ? res : MAP_FAILED;
}

static inline int munmap(void *addr, size_t len) {
    (void)len;
    return VirtualFree(addr, 0, MEM_RELEASE) ? 0 : -1;
}

static inline int mprotect(void *addr, size_t len, int prot) {
    DWORD p = (prot & PROT_WRITE) ? PAGE_READWRITE : (prot & PROT_READ) ? PAGE_READONLY : PAGE_NOACCESS;
    DWORD old;
    return VirtualProtect(addr, len, p, &old) ? 0 : -1;
}

#endif // PG_WIN_SYS_MMAN_H
