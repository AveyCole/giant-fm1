/* 3DS HAL: CPU1 bar (BIGORNA/Melodee-lineage forks such as Tonitor). The kit
 * runs one core: CPU1 always counts as barred, so the firmware takes its own
 * one-core path ("1 CORE"), the same fallback it uses on a faulty FM-1. */
#pragma once
#include <stdint.h>
#define FM1_CORE1_BAR_MAGIC 0x52414231u
typedef struct { uint32_t magic, barred; } fm1_core1_bar_t;
static fm1_core1_bar_t fm1_core1_bar = { FM1_CORE1_BAR_MAGIC, 1u };
static inline int fm1_core1_barred(void) { return 1; }
static inline void fm1_core1_bar_set(void) {}
static inline int fm1_core1_boot_allowed(uint32_t power_ready, uint32_t boot_failed)
{ (void)power_ready; (void)boot_failed; return 0; }