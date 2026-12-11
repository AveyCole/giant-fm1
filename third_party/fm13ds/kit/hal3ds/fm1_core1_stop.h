/* 3DS HAL: stopping CPU1 -- nothing to stop, the kit never starts it. */
#pragma once
#include <stdint.h>
static inline void fm1_core1_stop(void) {}
static struct { uint32_t count; } fm1_core1_fault;
#ifndef FM1_MAILBOX_CLEAR_DEFINED
#define FM1_MAILBOX_CLEAR_DEFINED
static inline void fm1_mailbox_clear(void) {}
#endif
