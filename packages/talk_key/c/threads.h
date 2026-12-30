// Threads, locks and a clock, which Windows calls by other names. ear/ear.c uses them too.
#pragma once
#include <stdbool.h>
#include <stdint.h>

#ifdef _WIN32

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

typedef SRWLOCK Lock;
typedef CONDITION_VARIABLE Bell;
#define LOCK_OPEN SRWLOCK_INIT
#define BELL_STILL CONDITION_VARIABLE_INIT

static inline void lock(Lock *of) { AcquireSRWLockExclusive(of); }
static inline void unlock(Lock *of) { ReleaseSRWLockExclusive(of); }
static inline void await(Bell *bell, Lock *of) { SleepConditionVariableSRW(bell, of, INFINITE, 0); }
static inline void ring(Bell *bell) { WakeConditionVariable(bell); }
static inline void rest_ms(uint32_t ms) { Sleep(ms); }

// It goes on while the computer sleeps, so that nothing outlives a sleep.
static inline int64_t now_ns(void) { return (int64_t)GetTickCount64() * 1000000; }

static inline DWORD WINAPI thread_begins(void *run) {
    ((void (*)(void))(uintptr_t)run)();
    return 0;
}

// Runs by itself until it returns. False when there is no room for another.
static inline bool apart(void (*run)(void)) {
    HANDLE thread = CreateThread(NULL, 0, thread_begins, (void *)(uintptr_t)run, 0, NULL);
    if (thread) CloseHandle(thread);
    return thread != NULL;
}

#else

#include <pthread.h>
#include <time.h>

typedef pthread_mutex_t Lock;
typedef pthread_cond_t Bell;
#define LOCK_OPEN PTHREAD_MUTEX_INITIALIZER
#define BELL_STILL PTHREAD_COND_INITIALIZER

static inline void lock(Lock *of) { pthread_mutex_lock(of); }
static inline void unlock(Lock *of) { pthread_mutex_unlock(of); }
static inline void await(Bell *bell, Lock *of) { pthread_cond_wait(bell, of); }
static inline void ring(Bell *bell) { pthread_cond_signal(bell); }
static inline void rest_ms(uint32_t ms) { nanosleep(&(struct timespec){ms / 1000, (long)(ms % 1000) * 1000000}, NULL); }

// It goes on while the computer sleeps, so that nothing outlives a sleep. On Linux only this one does.
static inline int64_t now_ns(void) {
    struct timespec t;
#ifdef __linux__
    clock_gettime(CLOCK_BOOTTIME, &t);
#else
    clock_gettime(CLOCK_MONOTONIC_RAW, &t);
#endif
    return (int64_t)t.tv_sec * 1000000000 + t.tv_nsec;
}

static inline void *thread_begins(void *run) {
    ((void (*)(void))(uintptr_t)run)();
    return NULL;
}

// Runs by itself until it returns. False when there is no room for another.
static inline bool apart(void (*run)(void)) {
    pthread_t thread;
    if (pthread_create(&thread, NULL, thread_begins, (void *)(uintptr_t)run)) return false;
    pthread_detach(thread);
    return true;
}

#endif
