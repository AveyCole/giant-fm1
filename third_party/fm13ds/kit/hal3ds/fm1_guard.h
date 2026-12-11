/* 3DS HAL: guards / watchdog. No hardware guards on 3DS: all no-ops. */
#pragma once
#include <stdint.h>
#define FM1_GUARD_STACK 1u
#define FM1_GUARD_WRITE 2u
#define FM1_GUARD_BUS 4u
#define FM1_GUARD_PC 8u
static inline void fm1_guard_enable(uint32_t g) { (void)g; }
static inline void fm1_guard_lock_top(void) {}
static inline void fm1_guard_pc_open(void) {}
static inline uint32_t fm1_sp(void) { return 0; }
static inline uint32_t fm1_ssp(void) { return 0; }
static inline uint32_t fm1_usp(void) { return 0; }
