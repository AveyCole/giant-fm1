/* 3DS HAL: SPI NOR flash. The 1 MiB NOR image is a RAM mirror
 * (fel_flash_mirror) backed by <FEL_SD_DIR>/flash.bin. Programs and erases
 * mark their 4 KiB sectors dirty; the shell writes the dirty sectors back once
 * a frame and on quit (fel_flash_sync), never from the audio thread. A/B, CRC
 * and torn-write handling in storage.c are untouched, so the image stays
 * byte-identical to the FM-1's NOR layout. */
#pragma once
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "fm1_flash_id.h"
#define FL_FAR(f) (f)
#define FL_STORE_OK(off, n) ((uint32_t)(off) + (uint32_t)(n) <= 0x100000u)
#define FL_IN(off, n, lo, hi) ((uint32_t)(off) >= (uint32_t)(lo) && (uint32_t)(off) + (uint32_t)(n) <= (uint32_t)(hi))
extern uint8_t fel_flash_mirror[0x100000];
extern void fel_flash_mark(uint32_t off, uint32_t n);
static inline int fl_read_ram(uint32_t off, void *dst, uint32_t n)
{
    if (off + n > 0x100000u) return -1;
    memcpy(dst, &fel_flash_mirror[off], n);
    return 0;
}
static inline int fl_erase4k_ram(uint32_t off, uint32_t *took)
{
    off &= ~0xFFFu;
    if (off + 0x1000u > 0x100000u) return -1;
    memset(&fel_flash_mirror[off], 0xFF, 0x1000u);
    fel_flash_mark(off, 0x1000u);
    if (took) *took = 0;
    return 0;
}
static inline int fl_write(uint32_t off, const void *src, uint32_t n)
{
    uint32_t i;
    const uint8_t *s = (const uint8_t *)src;
    if (!n) return 0;
    if (off + n > 0x100000u) return -1;
    for (i = 0; i < n; i++)
        fel_flash_mirror[off + i] &= s[i];   /* NOR: a program only clears bits */
    fel_flash_mark(off, n);
    return 0;
}
static inline uint32_t fl_jedec_ram(void) { return FL_JEDEC_PUYA; }   /* answers as the Puya P25Q80 the FM-1 shipped with */
static inline void fl_plain_window_init(void) {}
