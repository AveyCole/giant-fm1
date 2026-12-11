/* 3DS HAL: interrupts. The FM-1 firmware guards state it shares with the
 * audio interrupt by masking it. Here the render runs in a higher-priority
 * thread on the same core (shell), and holds this lock for every buffer; the
 * firmware's irq_save / fm1_irq_off take it too, so they keep the render off
 * exactly where the FM-1 would. (As the reference SLOOP 3DS port, port.h.) */
#pragma once
#include <stdint.h>
#include <3ds.h>
static RecursiveLock fel_irq;
static inline void fel_lock(void) { RecursiveLock_Lock(&fel_irq); }
static inline void fel_unlock(void) { RecursiveLock_Unlock(&fel_irq); }
#define FM1_CRASH_MAGIC 0x43525348u
typedef struct {
    uint32_t magic, count, vec, pc, rets, emu, dbg, sp, psr, icfg, uptime_ms;
    uint32_t etm[4];
    uint32_t early;
} fm1_crash_t;
fm1_crash_t fm1_crash;
static void fm1_fault(const fm1_crash_t *c);
static inline void fm1_irq_off(void) { fel_lock(); }
static inline void fm1_irq_on(void) { fel_unlock(); }
static inline uint32_t irq_save(void) { fel_lock(); return 0; }
static inline void irq_restore(uint32_t f) { (void)f; fel_unlock(); }
static inline void fm1_irq_init(void) {}
static inline void fm1_irq_attach(uint32_t n, void (*h)(void), uint32_t prio) { (void)n; (void)h; (void)prio; }
static inline void fm1_irq_mask(uint32_t n) { (void)n; }
static inline void fm1_irq_enable_all(void) {}
