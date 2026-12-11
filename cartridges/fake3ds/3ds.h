/* Giant FM-1: the little of libctru the FM13DS kit's firmware side uses, on Android: the system tick (at the
 * 3DS's ARM11 clock), sleeping, a recursive lock. The 3DS shell itself is not built; the VR world is the shell. */
#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <time.h>
#include <pthread.h>
typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32; typedef uint64_t u64;
typedef int8_t s8; typedef int16_t s16; typedef int32_t s32; typedef int64_t s64;
typedef s32 Result;
#define SYSCLOCK_ARM11 268111856ULL
static inline u64 svcGetSystemTick(void)
{
	struct timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	return (u64)t.tv_sec * SYSCLOCK_ARM11 + (u64)t.tv_nsec * SYSCLOCK_ARM11 / 1000000000ULL;
}
static inline void svcSleepThread(s64 ns) { struct timespec t = { (time_t)(ns / 1000000000LL), (long)(ns % 1000000000LL) }; nanosleep(&t, NULL); }
typedef struct { pthread_mutex_t m; int init; } RecursiveLock;
static inline void RecursiveLock_Init(RecursiveLock *l)
{
	pthread_mutexattr_t a;
	pthread_mutexattr_init(&a);
	pthread_mutexattr_settype(&a, PTHREAD_MUTEX_RECURSIVE);
	pthread_mutex_init(&l->m, &a);
	l->init = 1;
}
static inline void RecursiveLock_Lock(RecursiveLock *l) { if (!l->init) RecursiveLock_Init(l); pthread_mutex_lock(&l->m); }
static inline void RecursiveLock_Unlock(RecursiveLock *l) { pthread_mutex_unlock(&l->m); }
