/* 3DS HAL: XIP reads become reads of the RAM mirror (see fm1_flash.h). */
#pragma once
#include <stdint.h>
extern uint8_t fel_flash_mirror[0x100000];
static inline const uint8_t *fm1_xip_ptr(uint32_t off)
{
    if (off >= 0x100000u) return &fel_flash_mirror[0];
    return &fel_flash_mirror[off];
}
