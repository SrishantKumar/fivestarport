#pragma once
#ifndef PG_WIN_PTHREAD_H
#define PG_WIN_PTHREAD_H

#include <windows.h>
#include <process.h>
#include <errno.h>
#include <stdint.h>
#include <stdlib.h>
#include <time.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    HANDLE handle;
    DWORD tid;
} pthread_t;

typedef struct {
    size_t stack_size;
    int qos_class;
} pthread_attr_t;

typedef struct {
    SRWLOCK srw;
} pthread_mutex_t;

typedef int pthread_mutexattr_t;

typedef struct {
    CONDITION_VARIABLE cv;
} pthread_cond_t;

typedef int pthread_condattr_t;

#define PTHREAD_MUTEX_INITIALIZER { SRWLOCK_INIT }
#define PTHREAD_COND_INITIALIZER { CONDITION_VARIABLE_INIT }

typedef INIT_ONCE pthread_once_t;
#define PTHREAD_ONCE_INIT INIT_ONCE_STATIC_INIT

static inline BOOL CALLBACK pg_pthread_once_cb(PINIT_ONCE once, PVOID param, PVOID *ctx) {
    (void)once; (void)ctx;
    void (*fn)(void) = (void (*)(void))param;
    if (fn) fn();
    return TRUE;
}

static inline int pthread_once(pthread_once_t *once_control, void (*init_routine)(void)) {
    InitOnceExecuteOnce(once_control, pg_pthread_once_cb, (PVOID)init_routine, NULL);
    return 0;
}

#define QOS_CLASS_USER_INTERACTIVE 0x21
#define QOS_CLASS_USER_INITIATED   0x19
#define QOS_CLASS_UTILITY          0x11
typedef int qos_class_t;

typedef struct {
    void *(*start_routine)(void *);
    void *arg;
} pg_pthread_trampoline_t;

static unsigned __stdcall pg_pthread_entry(void *raw) {
    pg_pthread_trampoline_t *t = (pg_pthread_trampoline_t *)raw;
    void *(*fn)(void *) = t->start_routine;
    void *arg = t->arg;
    free(t);
    fn(arg);
    return 0;
}

static inline int pthread_attr_init(pthread_attr_t *attr) {
    if (!attr) return EINVAL;
    attr->stack_size = 0;
    attr->qos_class = 0;
    return 0;
}
static inline int pthread_attr_destroy(pthread_attr_t *attr) { (void)attr; return 0; }
static inline int pthread_attr_setstacksize(pthread_attr_t *attr, size_t stacksize) {
    if (!attr) return EINVAL;
    attr->stack_size = stacksize;
    return 0;
}
static inline int pthread_attr_set_qos_class_np(pthread_attr_t *attr, qos_class_t qos, int rel) {
    (void)rel;
    if (attr) attr->qos_class = qos;
    return 0;
}
static inline int pthread_set_qos_class_self_np(qos_class_t qos, int rel) {
    (void)rel;
    int prio = THREAD_PRIORITY_NORMAL;
    if (qos == QOS_CLASS_USER_INTERACTIVE) prio = THREAD_PRIORITY_ABOVE_NORMAL;
    else if (qos == QOS_CLASS_UTILITY) prio = THREAD_PRIORITY_BELOW_NORMAL;
    SetThreadPriority(GetCurrentThread(), prio);
    return 0;
}

static inline int pthread_create(pthread_t *thread, const pthread_attr_t *attr, void *(*start_routine)(void *), void *arg) {
    pg_pthread_trampoline_t *t = (pg_pthread_trampoline_t *)malloc(sizeof(pg_pthread_trampoline_t));
    if (!t) return EAGAIN;
    t->start_routine = start_routine;
    t->arg = arg;
    unsigned stack = (attr && attr->stack_size > 0) ? (unsigned)attr->stack_size : 0;
    unsigned tid = 0;
    uintptr_t h = _beginthreadex(NULL, stack, pg_pthread_entry, t, 0, &tid);
    if (!h) { free(t); return EAGAIN; }
    if (attr && attr->qos_class == QOS_CLASS_USER_INTERACTIVE) {
        SetThreadPriority((HANDLE)h, THREAD_PRIORITY_ABOVE_NORMAL);
    }
    if (thread) {
        thread->handle = (HANDLE)h;
        thread->tid = (DWORD)tid;
    } else {
        CloseHandle((HANDLE)h);
    }
    return 0;
}

static inline int pthread_join(pthread_t thread, void **retval) {
    (void)retval;
    if (thread.handle) {
        WaitForSingleObject(thread.handle, INFINITE);
        CloseHandle(thread.handle);
    }
    return 0;
}

static inline int pthread_detach(pthread_t thread) {
    if (thread.handle) CloseHandle(thread.handle);
    return 0;
}

static inline pthread_t pthread_self(void) {
    pthread_t t;
    t.handle = GetCurrentThread();
    t.tid = GetCurrentThreadId();
    return t;
}

static inline int pthread_setname_np(const char *name) {
    (void)name;
    return 0;
}

static inline void pthread_exit(void *retval) {
    (void)retval;
    _endthreadex(0);
}

#define pthread_cleanup_push(routine, arg) do { void (*_pg_cu_fn)(void *) = (routine); void *_pg_cu_arg = (arg);
#define pthread_cleanup_pop(execute) if (execute) { _pg_cu_fn(_pg_cu_arg); } } while (0)

static inline int pthread_mutex_init(pthread_mutex_t *mutex, const pthread_mutexattr_t *attr) {
    (void)attr;
    InitializeSRWLock(&mutex->srw);
    return 0;
}
static inline int pthread_mutex_destroy(pthread_mutex_t *mutex) { (void)mutex; return 0; }
static inline int pthread_mutex_lock(pthread_mutex_t *mutex) { AcquireSRWLockExclusive(&mutex->srw); return 0; }
static inline int pthread_mutex_unlock(pthread_mutex_t *mutex) { ReleaseSRWLockExclusive(&mutex->srw); return 0; }

static inline int pthread_cond_init(pthread_cond_t *cond, const pthread_condattr_t *attr) {
    (void)attr;
    InitializeConditionVariable(&cond->cv);
    return 0;
}
static inline int pthread_cond_destroy(pthread_cond_t *cond) { (void)cond; return 0; }
static inline int pthread_cond_signal(pthread_cond_t *cond) { WakeConditionVariable(&cond->cv); return 0; }
static inline int pthread_cond_broadcast(pthread_cond_t *cond) { WakeAllConditionVariable(&cond->cv); return 0; }
static inline int pthread_cond_wait(pthread_cond_t *cond, pthread_mutex_t *mutex) {
    return SleepConditionVariableSRW(&cond->cv, &mutex->srw, INFINITE, 0) ? 0 : EINVAL;
}
static inline int pthread_cond_timedwait_relative_np(pthread_cond_t *cond, pthread_mutex_t *mutex, const struct timespec *reltime) {
    DWORD ms = INFINITE;
    if (reltime) {
        int64_t total_ms = (int64_t)reltime->tv_sec * 1000LL + (reltime->tv_nsec + 999999LL) / 1000000LL;
        ms = total_ms <= 0 ? 0 : (DWORD)total_ms;
    }
    if (SleepConditionVariableSRW(&cond->cv, &mutex->srw, ms, 0)) return 0;
    return GetLastError() == ERROR_TIMEOUT ? ETIMEDOUT : EINVAL;
}

#ifdef __cplusplus
}
#endif
#endif // PG_WIN_PTHREAD_H
