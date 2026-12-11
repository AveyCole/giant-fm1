/* CoralFlower 3DS port: USB stub (as Hortator's). CoralFlower's usb.c keeps more MIDI-in state
 * than the SLOOP-era driver (a timestamp and a source per event, an overflow
 * flag) and seq.c / midi_out.c read it. There is no MIDI into a 3DS, so the
 * rings stay empty forever; they only have to exist.
 * SPDX-License-Identifier: GPL-3.0-only */
#include "fel_usb.inc"
static uint32_t midi_in_ms[MQ];
static uint8_t midi_in_source[MQ];          /* 1 USB, 2 TRS (never written here) */
static volatile uint8_t midi_in_overflow;
