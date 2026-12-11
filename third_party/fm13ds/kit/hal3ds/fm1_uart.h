/* 3DS HAL: TRS MIDI UART. There is no MIDI into a 3DS: the SLOOP-era builds
 * leave midi_uart.c out (FELUCCA_UART=0); forks that always include it
 * (Tonitor) get a UART that never receives a byte. */
#pragma once
#include <stdint.h>
static inline void fm1_uart1_midi_init(volatile uint8_t *ring, uint32_t len) { (void)ring; (void)len; }
static inline uint32_t fm1_uart1_rx_take(void) { return 0; }