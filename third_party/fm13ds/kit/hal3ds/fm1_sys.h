/* 3DS HAL: system. No watchdog, no UBOOT, no supply rails, no P33 serial.
 * fm1_reboot() asks the shell to quit to the Homebrew Launcher. */
#pragma once
#include <stdint.h>
extern volatile uint32_t fel_quit_req;
static inline void fm1_wdt_arm(uint32_t v) { (void)v; }
static inline void fm1_wdt_feed(void) {}
static inline void fm1_reboot(void) { fel_quit_req = 1; }
static inline void fm1_enter_uboot(void) { fel_quit_req = 1; }
static inline void fm1_enter_update(const uint8_t *p) { (void)p; fel_quit_req = 1; }
static inline void fm1_supplies_stock(void) {}
static inline uint32_t fm1_sysvdd(void) { return 0; }
static inline uint32_t fm1_vdc14(void) { return 0; }
static inline void fm1_reset_reason(void) {}
static inline void fm1_time_init_dummy(void) {}
struct fm1_boot_s { uint8_t p3_rst, rst_src, wdt_con; };
static struct fm1_boot_s fm1_boot;
static inline uint32_t fm1_p33_read(uint32_t a) { (void)a; return 0; }
static inline void fm1_p33_write(uint32_t a, uint32_t v) { (void)a; (void)v; }
static inline void fm1_p33_or(uint32_t a, uint32_t v) { (void)a; (void)v; }
