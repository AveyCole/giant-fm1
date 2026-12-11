/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Leo Kuroshita (@kurogedelic), Hügelton Instruments */
/* Felucca memory map.
 * Code + constants execute in place from XIP (app.bin offset 0 = 0x02000120).
 * 0x01C00000..0x01C0BC00 holds .ram_text (code that must run while the flash
 * is busy: the flash driver) and, inside it, .app_ram (Niagara Drift: the audio's
 * hot loops, in RAM for speed; fm1-base's layout; 42 KiB since the strings' job and the engines' went in, 46 since the block's tail, 2026-11-30, 47 since the delay's helpers, 2026-12-10).
 * RAM  : .data/.bss (97 KiB)
 * POOL : big zero-initialised buffers (FX lines, canvases), section .pool
 * STACKS with 256-byte guard bands; NOINIT survives resets and UBOOT entry.
 * SPARE: NOINIT's room past the reset-kept records, zeroed at boot as .bss, for a buffer that need not survive a reset
 * (Charles Vestal's PLAT_SPARE, fm1-base 30397702; ours OM_SPARE in plat.h: the saved banks' copies).
 * Niagara Drift: the stacks sized from their static worst (tools/stack_depth.py, fm1-base's; tools/build.py
 * checks it every build): main 6 KiB, interrupts 4.5 KiB (Felucca's were 23.75 and 7.75, the main stack's
 * deepest 4.0 KiB, the interrupts' nested 2.8 in November 2026); the 21.5 KiB freed went to RAM (16) and POOL.
 * 0x01C7FD50.. is reserved: boot_info, boot-state mailbox, vector table. */
MEMORY
{
    XIP    (rx)  : ORIGIN = 0x02000120, LENGTH = 0x8DFBC
    RAMTEXT (rwx): ORIGIN = 0x01C00000, LENGTH = 0xBC00
    RAM    (rwx) : ORIGIN = 0x01C0BC00, LENGTH = 97K
    POOL   (rw)  : ORIGIN = 0x01C24000, LENGTH = 0x55400
    NOINIT (rw)  : ORIGIN = 0x01C7C000, LENGTH = 0x3D50
}
SECTIONS
{
    .text : { KEEP(*(.text.crt0)) *(.text*) *(.rodata*) . = ALIGN(4); _etext = .; } > XIP
    /* .c1_text: the second core's loop (fm1_cpu1.h), copied with the rest; the build lets it call its job */
    .ram_text : { _rt_start = .; KEEP(*(.ram_text*)) . = ALIGN(4); _ar_start = .; *(.app_ram*) . = ALIGN(4); _ar_end = .;
                  . = ALIGN(4); _c1_start = .; KEEP(*(.c1_text*)) . = ALIGN(4); _c1_end = .; _rt_end = .; } > RAMTEXT AT > XIP
    _rt_load = LOADADDR(.ram_text);
    .data : { . = ALIGN(4); _data_start = .; *(.data*) *(.sdata*) . = ALIGN(4); _data_end = .; } > RAM AT > XIP
    _data_load = LOADADDR(.data);
    .bss (NOLOAD) : { _bss_start = .; *(.bss*) *(.sbss*) *(COMMON) . = ALIGN(4); _bss_end = .; } > RAM
    .pool (NOLOAD) : { _pool_start = .; *(.pool*) . = ALIGN(4); _pool_end = .; } > POOL
    .noinit (NOLOAD) : { *(.noinit*) } > NOINIT
    /* NOINIT's room past the reset-kept records: zeroed by the boot as .bss (plat.h OM_SPARE); the records stay first,
     * where they were; the linker refuses what doesn't fit (fm1-base's PLAT_SPARE) */
    .spare (NOLOAD) : { . = ALIGN(4); _spare_start = .; *(.spare .spare.*) . = ALIGN(4); _spare_end = .; } > NOINIT
    _guard0 = 0x01C79400; _ustack_lo = 0x01C79500; _ustack_top = 0x01C7AD00;
    _guard1 = 0x01C7AD00; _sstack_lo = 0x01C7AE00; _sstack_top = 0x01C7C000;   /* interrupts 4.5 KiB since 0.4.2's USB
                                                                                 * recording before the speaker's cut
                                                                                 * (its deepest 3,416 B wanted 4,440 with
                                                                                 * the margin; 4.25 since 0.4's FX LFO),
                                                                                 * from the pool */
    ASSERT(ORIGIN(POOL) + LENGTH(POOL) == _guard0, "POOL must end at the stacks' first band")
    ASSERT(ORIGIN(RAM) + LENGTH(RAM) == ORIGIN(POOL), "RAM must end where POOL starts")
    /DISCARD/ : { *(.comment) *(.note*) }
}
