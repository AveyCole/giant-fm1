/* 3DS HAL: the second core's audio worker (BIGORNA/Melodee-lineage forks such
 * as Tonitor). The worker stays offline: audio_worker_submit() refuses every
 * job and the firmware renders it inline on CPU0 -- its own one-core mode.
 * (A later kit version could run the worker on a second ARM11 core: New 3DS
 * apps may use core 1 via APT_SetAppCpuTimeLimit.) */
#pragma once
#include <stdint.h>
#include "fm1_core1_bar.h"
#include "fm1_core1_stop.h"
#define AW_WORD volatile uint32_t
#define AW_LOAD(p) (*(p))
#define AW_STORE(p, v) (*(p) = (v))
#define AW_RAM_LOOP static       /* the worker loop: never entered (no CPU1) */
#define AW_TICKS() fm1_ticks()
#define AW_TIMEOUT_TICKS (10000u * FM1_TICKS_PER_US)
#include "audio_worker.h"
#undef AW_RAM_LOOP
#undef AW_WORD
#undef AW_LOAD
#undef AW_STORE
#undef AW_TIMEOUT_TICKS
#undef AW_TICKS
static int fm1_multicore_start(void) { audio_worker_online = 0; return 0; }