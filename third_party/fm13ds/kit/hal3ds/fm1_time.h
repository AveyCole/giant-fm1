/* 3DS HAL: time base. The 3DS system tick runs at 268111856 Hz; the firmware
 * expects FM1_TICKS_PER_US ticks per microsecond, so 268 here keeps every
 * us/ms computation in the firmware correct. fm1_ms is maintained by the
 * 3DS shell (fel_boot.inc fel_frame) from the same tick. */
#pragma once
#include <stdint.h>
#include <3ds.h>
#define FM1_TICKS_PER_US 268u
static inline void fm1_time_init(void) {}
static inline uint32_t fm1_ticks(void) { return (uint32_t)svcGetSystemTick(); }
static inline uint32_t fm1_micros(void) { return fm1_ticks() / FM1_TICKS_PER_US; }
static inline void fm1_delay_us(uint32_t us) { svcSleepThread((int64_t)us * 1000); }
static inline void fm1_delay_ms(uint32_t ms) { svcSleepThread((int64_t)ms * 1000000); }
