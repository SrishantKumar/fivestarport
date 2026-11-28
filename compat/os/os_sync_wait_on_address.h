#pragma once
#ifndef PG_WIN_OS_SYNC_WAIT_ON_ADDRESS_H
#define PG_WIN_OS_SYNC_WAIT_ON_ADDRESS_H

#include <windows.h>
#include <stdint.h>
#include <errno.h>

#define OS_SYNC_WAIT_ON_ADDRESS_NONE 0
#define OS_SYNC_WAKE_BY_ADDRESS_NONE 0
#define OS_CLOCK_MACH_ABSOLUTE_TIME 0

static inline int os_sync_wait_on_address(void *addr, uint64_t value, size_t size, uint32_t flags) {
    (void)flags;
    if (WaitOnAddress(addr, &value, size, INFINITE)) return 0;
    return -1;
}

static inline int os_sync_wait_on_address_with_timeout(void *addr, uint64_t value, size_t size, uint32_t flags, int clockid, uint64_t timeout_ns) {
    (void)flags; (void)clockid;
    DWORD ms = (DWORD)((timeout_ns + 999999ULL) / 1000000ULL);
    if (WaitOnAddress(addr, &value, size, ms)) return 0;
    if (GetLastError() == ERROR_TIMEOUT) { errno = ETIMEDOUT; return -1; }
    return -1;
}

static inline int os_sync_wake_by_address_any(void *addr, size_t size, uint32_t flags) {
    (void)size; (void)flags;
    WakeByAddressSingle(addr);
    return 0;
}

static inline int os_sync_wake_by_address_all(void *addr, size_t size, uint32_t flags) {
    (void)size; (void)flags;
    WakeByAddressAll(addr);
    return 0;
}

#endif // PG_WIN_OS_SYNC_WAIT_ON_ADDRESS_H
