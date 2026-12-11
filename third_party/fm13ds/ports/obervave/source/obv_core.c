/* SPDX-License-Identifier: GPL-3.0-only */
/* OberVave for 3DS: the firmware (forks/obervave/firmware/src/obervave.c, unchanged) on its own host build's fake FM-1
 * (forks/obervave/tests/host.c: the screen, the storage, the keys, buttons, encoders and LEDs), as the browser simulator
 * builds it (web/sim/sim.c: OBV_HOST + OBV_WASM, platform_poll ours). No 3DS headers here (the firmware's names stay
 * its own): main.c is the 3DS side and reaches the device only through the j3_ functions below.
 *
 * As in the host build, the audio runs between the main loop's passes: app_main runs on its own thread holding the
 * device; platform_poll (once a pass, ~1 ms) lets go of it so the audio thread can render a block (app_audio) and the
 * 3DS side can swap input and the screen. */
#define OBV_HOST 1
#define OBV_WASM 1                              /* (host.c: no script player, no stdio; platform_poll is ours) */
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <stdlib.h>
/* host.c's log lines go nowhere, but one: its midi_send prints "MIDI out" -- that one goes to Wi-Fi MIDI */
#include <stdarg.h>
#include "wifimidi.h"
static void j3_printf(const char *fmt, ...)
{
    const char *m = strstr(fmt, "MIDI out");
    if (m) {
        va_list ap;
        unsigned ms, st, d1, d2;
        va_start(ap, fmt);
        ms = va_arg(ap, unsigned); st = va_arg(ap, unsigned); d1 = va_arg(ap, unsigned); d2 = va_arg(ap, unsigned);
        va_end(ap);
        (void)ms;
        wm_send_any((uint8_t)st, (uint8_t)d1, (uint8_t)d2);
    }
}
#define printf(...) j3_printf(__VA_ARGS__)

#include "../../../forks/obervave/firmware/src/obervave.c"

uint32_t j3_poll(void);                         /* main.c: the 3DS side's turn; returns the device's milliseconds */
static void platform_poll(void)                 /* (app_main's thread) and Wi-Fi MIDI in, into host.c's queue */
{
    uint8_t m[3];
    fm1_ms = j3_poll();
    while (mq_w - mq_r < 64u && wm_poll(m)) {
        if (m[0] >= 0xF8u) { MIDI_RT_HOOK(m[0]); }
        mq[mq_w % 64u][0] = m[0]; mq[mq_w % 64u][1] = m[1]; mq[mq_w % 64u][2] = m[2];
        mq_w++;
    }
}

void j3_app_main(void) { app_main(); }          /* (never returns) */
void j3_audio(int32_t *blk)                     /* one ISR block: HALF_FRAMES stereo frames, Q15 */
{
    memset(blk, 0, 2u * HALF_FRAMES * sizeof *blk);
    app_audio(blk, HALF_FRAMES);
}
uint32_t j3_half_frames(void) { return HALF_FRAMES; }

/* the panel, as web/sim/sim.c gives it to the app */
void j3_keys(uint32_t mask) { fm1_in.notes = mask & 0x7FFFFFFu; }
void j3_button(uint32_t b, int down)            /* BTN_* (platform.c): 0 OCT- 1 OCT+ 2 FX 3 SEL 4 ENV 5 LFO 6 EDIT 7 GLO
                                                 * 8 HOME 9 SAVE 10 ARP 11 SEQ 12 PLAY 13 REC */
{
    if (b >= 14u) return;
    if (down) {
        fm1_in.buttons |= 1u << b;
        host_edges |= 1u << b;
    } else {
        fm1_in.buttons &= ~(1u << b);
        if (host_edges >> b & 1u) host_rel_next |= 1u << b;   /* pressed and let go before the app saw it: a tap */
        else host_rel |= 1u << b;
    }
}
void j3_enc(uint32_t e, int32_t steps)          /* ENC_*: 0 SELECT 1 ALGORITHM 2-5 KNOB 1-4 6 PRESETS; + = clockwise */
{
    if (e < (uint32_t)HOST_NENC) { host_enc[e] += steps; host_enc_pos[e] += steps; }
}
const uint16_t *j3_fb(void) { return fb; }      /* 240 x 240 RGB565 */
uint64_t j3_leds(void) { return host_leds; }    /* bit 0..13 the buttons (BTN_*), 14 + k key k */
uint64_t j3_glow(void) { return host_glow; }

/* what survives a power-off: the settings (and the programs after them), the 8 blobs, the 8 pattern slots, kept in RAM by
 * host.c and on the SD card by main.c */
void *j3_store(uint32_t i, uint32_t *size)
{
    switch (i) {
    case 0: *size = sizeof host_store; return host_store;
    case 1: *size = sizeof host_blob; return host_blob;
    case 2: *size = sizeof host_slot; return host_slot;
    }
    *size = 0;
    return 0;
}
