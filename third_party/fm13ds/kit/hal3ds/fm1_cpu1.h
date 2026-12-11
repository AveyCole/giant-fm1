/* 3DS HAL: second core. Single-core build (FELUCCA_CPU1=0): cpu1.c's #else
 * branch inlines every job at the wait, exactly like the host twin's
 * CORES=1 mode. No core-1 hardware is touched. */
#pragma once
#include <stdint.h>
#define fm1_c1_on 0
static inline int fm1_cpu1_start(void) { return -1; }
static inline int fm1_cpu1_run(void *fn, uint32_t arg) { (void)fn; (void)arg; return 0; }
static inline int fm1_cpu1_wait(void) { return 0; }
static inline void fm1_cpu1_hold(void) {}
static inline void fm1_cpu1_halt(void) {}
static inline void fm1_cpu1_bar(void) {}
#ifndef FM1_MAILBOX_CLEAR_DEFINED
#define FM1_MAILBOX_CLEAR_DEFINED
static inline void fm1_mailbox_clear(void) {}
#endif
struct fm1_c1_mb_s { uint32_t bad; };
static struct fm1_c1_mb_s fm1_c1_mb;
