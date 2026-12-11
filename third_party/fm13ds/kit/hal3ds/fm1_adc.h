/* 3DS HAL: ADC. No battery/MASTER ADC: reads return -1 (the firmware's main
 * loop skips them when negative). MASTER is driven by the shell (Circle Pad
 * Y / touch fader via fel_set_master); battery is read by the shell via PTMU. */
#pragma once
#include <stdint.h>
#define FM1_ADC_BATT 0u
#define FM1_ADC_MASTER 1u
static inline void fm1_adc_init(void) {}
static inline int32_t fm1_adc_read(uint32_t ch) { (void)ch; return -1; }
