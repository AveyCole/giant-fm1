/* felucca-3ds-kit: prelude of the generated unity file (build/fel_unity.c).
 *
 * gen_unity.py writes fel_unity.c as:
 *     #include "fel_prelude.h"      <- this file
 *     <the fork's felucca.c, with lcd.c -> fel_lcd.inc, usb.c -> fel_usb.inc,
 *      and main.c -> the fork's own felucca_init() + fel_boot.inc + glue>
 *
 * Everything here must come BEFORE the firmware, because the firmware is
 * compiled with __attribute__ neutralised (see below).
 *
 * SPDX-License-Identifier: GPL-3.0-only
 */
#include <3ds.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <math.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <errno.h>
#include "fel_api.h"

#ifndef FEL_TITLE
#define FEL_TITLE "FELUCCA"
#endif
#ifndef FEL_SD_DIR
#define FEL_SD_DIR "sdmc:/felucca"     /* per-port: each fork gets its own flash.bin */
#endif

/* ISR stubs: audio.c references isr_alnk0; the TIMER5 ISR is not used. */
void isr_alnk0(void) {}
void isr_timer5(void) {}

/* The firmware's section attributes (.pool/.lowram/.noinit/.ram_text) name
 * FM-1 linker regions that do not exist on the 3DS (128 MB FCRAM): neutered,
 * exactly as the upstream host twin does (tests/hostsim.c). If a fork starts
 * using __attribute__((packed)) or ((aligned)) for layout, that fork needs
 * PORT_CFLAGS += -DFEL_KEEP_ATTRIBUTES and its own section handling. */
#ifndef FEL_KEEP_ATTRIBUTES
#define __attribute__(x)
#endif

/* Build flags: the 3DS has no OTA/update loader, no USB-device mode, no CDC
 * console, no UAC, no TRS MIDI, and runs one core. A port may override any of
 * these with -D in PORT_CFLAGS (the firmware itself uses #ifndef defaults). */
#ifndef FELUCCA_OTA
#define FELUCCA_OTA 0
#endif
#ifndef FELUCCA_OTA_DRYRUN
#define FELUCCA_OTA_DRYRUN 0
#endif
#ifndef FELUCCA_CPU1
#define FELUCCA_CPU1 0
#endif
#ifndef FELUCCA_ID
#define FELUCCA_ID "FEL3DS"
#endif
#ifndef FELUCCA_CDC
#define FELUCCA_CDC 0
#endif
#ifndef FELUCCA_UAC
#define FELUCCA_UAC 0
#endif
#ifndef FELUCCA_UART
#define FELUCCA_UART 0
#endif
#ifndef FELUCCA_FLASH
#define FELUCCA_FLASH 1
#endif
