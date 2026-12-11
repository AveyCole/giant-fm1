/* Skiff 3DS port: USB stub. Skiff's usb.c also holds its MIDI OUT queue (2.2: events timed to the audio they belong
 * to) and the MIDI menu's settings the ISRs read (MSET). There is no MIDI to or from a 3DS: the input rings stay empty,
 * and MIDI OUT is accepted and dropped as on an FM-1 with no host (Skiff's own mo_put: "as sent, nobody hears it").
 * Definitions as Skiff's usb.c (GPL-3.0-only), without the hardware.
 * SPDX-License-Identifier: GPL-3.0-only */
#include "fel_usb.inc"
static uint32_t midi_in_ms[MQ];
static uint8_t midi_in_source[MQ];          /* 1 USB, 2 TRS (never written here) */
static volatile uint8_t midi_in_overflow;

#define MQO MQ
static struct {
    uint32_t due[MQO];
    uint32_t tick, now;          /* the block being rendered plays at; TIMER5's tick */
    uint32_t drops, flushes;
    uint8_t wait;
} mo;
/* (2.2) MENU > MIDI's settings, in the unit's settings: declared here (usb.c comes first in felucca.c) and defined
 * in ui.c, as on the FM-1 */
static const uint8_t *const mset_io;
#define MSET(r, b) (mset_io ? mset_io[32u * (r) + (b)] : 0u)
enum { NO_ALL, NO_KEYS, NO_OFF };
#define MO_CLOCK_OFF 4u
#define MO_CC_ON 8u
#define MO_THRU_ON 16u
static uint32_t mset_ch(uint32_t v) { return v >= 1u && v <= 16u ? v : 0u; }
static int mo_put(uint32_t pkt, uint32_t due) { (void)pkt; (void)due; return 1; }   /* no host: as sent */
