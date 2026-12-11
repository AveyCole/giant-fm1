/* 3DS HAL: the FM-1's supply setup (stock V15 rails before CPU1). The 3DS has
 * no such rails; power_ready stays 0, which also keeps CPU1 off. */
#pragma once
#include <stdint.h>
#include "fm1_sys.h"
#include "fm1_time.h"
static uint8_t fm1_power_ready;
static uint32_t fm1_p33_timeouts;
static inline void fm1_power_settle(void) {}
static inline int fm1_power_init(void) { return 0; }