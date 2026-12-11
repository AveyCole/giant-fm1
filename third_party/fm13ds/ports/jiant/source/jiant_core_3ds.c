/* SPDX-License-Identifier: GPL-3.0-only */
/* JIANT for 3DS: JIANT's own portable core (forks/jiant/ports/core/jiant_core.c), compiled for the 3DS.
 * Nothing of the firmware changes. The FM-1's personality (FELUCCA_HOST_POWER 0: the 8 voices shared by all parts,
 * EXPLORE kept light), because the 3DS's CPU is closer to the FM-1's than to a computer's, and the load measured on
 * the 3DS's own clock (JIANT_REAL_LOAD), so the firmware's governor and overload guard act as on the FM-1. */
#define FELUCCA_HOST_POWER 0
#define JIANT_NO_EDITOR 1                     /* (no USB, so no web editor) */
/* the load's clock (jiant_core.c jiant_host_us: clock_gettime): the ARM11's own tick, 268 MHz, so a 2.9 ms half is
 * timed to the microsecond (newlib's clock here may step coarser, and the governor would see loads that aren't there) */
#include <time.h>
#include <stdint.h>
extern uint64_t svcGetSystemTick(void);
int j3_clock_gettime(int id, struct timespec *ts)
{
    uint64_t us = svcGetSystemTick() / 268u;          /* SYSCLOCK_ARM11 = 268111856 Hz */
    (void)id;
    ts->tv_sec = (time_t)(us / 1000000u);
    ts->tv_nsec = (long)(us % 1000000u) * 1000;
    return 0;
}
#define clock_gettime j3_clock_gettime
#include "../../../forks/jiant/ports/core/jiant_core.c"

/* the parts of the device the 3DS frontend draws that jiant_core.h doesn't give: the LEDs' dim glow and breath
 * (web/emu/felucca_web.c), the load */
uint32_t j3_dim_buttons(void) { return web_dim_buttons(); }
uint32_t j3_dim_keys(void) { return web_dim_keys(); }
uint32_t j3_breath_buttons(void) { return web_breath_buttons(); }
uint32_t j3_breath_keys(void) { return web_breath_keys(); }
uint32_t j3_mid_keys(void) { return web_mid_keys(); }
uint32_t j3_track(void) { return song.sel; }

/* the display as a touch screen: a held layer's MAP is a keyboard (ui_layer.c ly_piano: 16 white keys across 4 .. 236 of
 * the graph, 11 black keys 10 wide and 54 tall over them). lx, ly: a point of the 240 x 240 screen. -2: no map shown;
 * -1: the map, but no key there; else the key (bit k of jiant_keys) */
int j3_map_key(int lx, int ly)
{
    static const uint8_t WN[16] = {0, 2, 4, 6, 7, 9, 11, 12, 14, 16, 18, 19, 21, 23, 24, 26};
    static const uint8_t BN[11] = {1, 3, 5, 8, 10, 13, 15, 17, 20, 22, 25};
    int32_t y0, h, i, w;
    if (ui.uboot || ui.menu || dlg_on() || name_on() || seq_counting() || !ui.layer || ui.lylv % 3u)
        return -2;
    y0 = (int32_t)graph_y() + 3;
    h = (int32_t)graph_h() - 6;
    if (ly < y0 || ly >= y0 + h || lx < 4 || lx >= 236)
        return -1;
    if (ly < y0 + 54)
        for (i = 0; i < 11; i++) {
            int32_t x0 = 4 + PK_BLK[i] * 232 / 16 - 5;
            if (lx >= x0 - 1 && lx < x0 + 11)
                return BN[i];
        }
    w = (lx - 4) * 16 / 232;
    return WN[w < 0 ? 0 : w > 15 ? 15 : w];
}

/* Wi-Fi MIDI (wifimidi.c), from the render thread just before each jiant_render: what usb.c queued for MIDI OUT
 * (jiant_core sets usb.config, so it queues) goes out, and what came in goes to JIANT's own entry (jiant_midi) */
#include "wifimidi.h"
void j3_midi_pump(void)
{
    uint8_t m[3];
    uint32_t k;
    while (mo_r != mo_w) {
        uint32_t pkt = midi_out_q[mo_r % MQ];
        mo_r++;
        wm_send_any((uint8_t)(pkt >> 8), (uint8_t)(pkt >> 16), (uint8_t)(pkt >> 24));
    }
    for (k = 0; k < 32u && wm_poll(m); k++)
        jiant_midi(m[0], m[1], m[2]);
}