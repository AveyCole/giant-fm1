/* 3DS HAL: timers. No 10 kHz TIMER5 ISR: the shell calls fm1_input_tick()
 * once per UI frame (60 Hz) instead; fm1_ms is maintained from the system tick. */
#pragma once
#include <stdint.h>
static inline void fm1_timer5_start(void (*isr)(void), uint32_t prio) { (void)isr; (void)prio; }
static inline void fm1_timer5_ack(void) {}
