/* 3DS HAL: the core clock (Skiff and other forks that show it or offer MENU > CPU CLOCK). The FM-1's clock
 * registers do not exist here: the clock reads as the FM-1's stock 360 MHz, and the 320 MHz switch reports
 * that it did not take (as on a unit whose PLL check fails), so nothing changes.
 * SPDX-License-Identifier: GPL-3.0-only */
#pragma once
#include <stdint.h>
static inline uint32_t fm1_clk_mhz(void) { return 360u; }
static inline uint32_t fm1_sfc_baud(void) { return 0u; }
static inline int fm1_clk320_go(uint32_t *t) { if (t) *t = 0; return -1; }
