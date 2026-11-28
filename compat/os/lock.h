#pragma once
#ifndef PG_WIN_OS_LOCK_H
#define PG_WIN_OS_LOCK_H

#include <windows.h>

typedef SRWLOCK os_unfair_lock;
#define OS_UNFAIR_LOCK_INIT SRWLOCK_INIT

static inline void os_unfair_lock_lock(os_unfair_lock *lock) {
    AcquireSRWLockExclusive(lock);
}
static inline void os_unfair_lock_unlock(os_unfair_lock *lock) {
    ReleaseSRWLockExclusive(lock);
}

#endif // PG_WIN_OS_LOCK_H
