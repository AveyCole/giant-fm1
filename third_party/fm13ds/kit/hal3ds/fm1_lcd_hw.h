/* 3DS HAL: LCD hardware. The firmware's lcd.c is replaced by lcd3ds.inc,
 * which draws into a 240x240 RGB565 RAM buffer; no SPI panel exists. */
#pragma once
#include <stdint.h>
static inline void fm1_lcd_hw_init(void) {}
static inline void fm1_lcd_wait(void) {}
static inline void fm1_lcd_deselect(void) {}
static inline void fm1_lcd_send_cmd(uint8_t c) { (void)c; }
static inline void fm1_lcd_send_data(const void *p, uint32_t n) { (void)p; (void)n; }
static inline void fm1_lcd_baud(uint32_t b) { (void)b; }
static inline void fm1_lcd_backlight_on(void) {}
