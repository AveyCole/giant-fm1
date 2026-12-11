/* SPDX-License-Identifier: GPL-3.0-only */
/* LOOM-8 for 3DS: fm1-base's host simulator (forks/loom/base/host/plat_host.c: the whole app, UI, engine and sound,
 * against a simulated FM-1) built as fm1-base's browser emulator builds it (PLAT_WEB: base/web/emu/emu_web.c), behind
 * the X0X port's x0_core.h, so the same 3DS frontend (main.c) drives it. Nothing of LOOM-8 or fm1-base changes. MIDI over Wi-Fi (wifimidi.c); no screen reader. The clock runs with the audio: run_ms renders the I2S halves that are
 * due and runs the UI every 16 ms, as on the FM-1. (GPL-3.0-only, as LOOM-8 as a whole: this file includes its code. LOOM-8's user samples live in fm1-base's data area, which is not kept between runs here.) */
#include <stdint.h>
static void web_audio(const int32_t *blk, uint32_t n);
static void web_said(const uint8_t *p, uint32_t n) { (void)p; (void)n; }   /* (the screen reader: nobody listens) */
#define plat_midi_send plat_midi_send_host          /* (the host's: wrapped below, to Wi-Fi MIDI too) */
#define plat_midi_out plat_midi_out_host
#include "plat_host.c"
#undef plat_midi_send
#undef plat_midi_out
#include "wifimidi.h"
void plat_midi_send(uint32_t pkt, uint32_t to)
{
    plat_midi_send_host(pkt, to);
    if (to & TO_USB) wm_send_any((uint8_t)(pkt >> 8), (uint8_t)(pkt >> 16), (uint8_t)(pkt >> 24));
}
void plat_midi_out(uint32_t pkt) { plat_midi_send(pkt, TO_USB); }
#undef __attribute__
#include "x0_core.h"

#define RING 4096u
static float ring[RING * 2];
static uint32_t ring_w, ring_r;
static void web_audio(const int32_t *blk, uint32_t n)
{
    uint32_t k;
    for (k = 0; k < n; k++) {
        uint32_t i = (ring_w++ % RING) * 2u;
        ring[i] = (float)blk[2 * k] / 8388608.0f;
        ring[i + 1] = (float)blk[2 * k + 1] / 8388608.0f;
    }
}

static uint16_t fb_seen[240 * 240];
static uint32_t fb_gen;

void x0_render(float *l, float *r, uint32_t n)
{
    uint32_t k;
        {   /* Wi-Fi MIDI in: into the host's input ring, read by the app in run_ms (this thread: one producer) */
            uint8_t wm[3];
            while (mi_w - mi_r < MQ && wm_poll(wm)) {
                uint32_t cin = wm[0] >= 0xF8u ? 0xFu : (uint32_t)(wm[0] >> 4);
                min_q[mi_w % MQ] = cin | (uint32_t)wm[0] << 8 | (uint32_t)wm[1] << 16 | (uint32_t)wm[2] << 24;
                min_port[mi_w % MQ] = PORT_USB;
                mi_w++;
            }
        }
    while (n) {
        uint32_t m = n < 1024u ? n : 1024u;
        while (ring_w - ring_r < m)
            run_ms(1);
        for (k = 0; k < m; k++) {
            uint32_t i = (ring_r++ % RING) * 2u;
            if (l) *l++ = ring[i];
            if (r) *r++ = ring[i + 1];
        }
        n -= m;
    }
    if (memcmp(fb_seen, fb, sizeof fb_seen)) {          /* (the screen itself compared: fills don't count blits) */
        memcpy(fb_seen, fb, sizeof fb_seen);
        fb_gen++;
    }
}

int x0_boot(uint32_t seed, int skip_splash) { (void)seed; (void)skip_splash; boot(); return 0; }
void x0_buttons(uint32_t held) { held_btn = held; }
void x0_keys(uint32_t held) { held_keys = held & ((1u << NKEYS) - 1u); }
void x0_encoder(enum x0_encoder role, int32_t steps) { if ((int)role >= 0 && (int)role < NE) enc_acc[role] += steps; }
void x0_master(uint32_t v) { if (v > 1023u) v = 1023u; master = v * 4u; }   /* (fm1-base's MASTER: 0..4096) */
const uint16_t *x0_screen(void) { return fb; }
uint32_t x0_screen_draws(void) { return fb_gen; }
uint32_t x0_led_buttons(void) { return lit_btn; }
uint32_t x0_led_keys(void) { return lit_keys; }

/* the saved objects packed: per object a 4-byte length (-1 none) and PLAT_STORE_MAX bytes */
static uint8_t img[X0_IMAGE_SIZE];
_Static_assert(OBJ_NOBJ * (4u + PLAT_STORE_MAX) <= X0_IMAGE_SIZE, "the app's store fits the image");
int x0_flash_restore(const uint8_t *image, size_t size)
{
    uint32_t o;
    store_ready();
    if (!image || size < OBJ_NOBJ * (4u + PLAT_STORE_MAX))
        return 1;
    for (o = 0; o < OBJ_NOBJ; o++) {
        const uint8_t *p = image + o * (4u + PLAT_STORE_MAX);
        int32_t n;
        memcpy(&n, p, 4);
        if (n < 0 || n > (int32_t)PLAT_STORE_MAX)       /* (an erased image: 0xFFFFFFFF = -1, none) */
            n = -1;
        store_len[o] = n;
        memcpy(store[o], p + 4, PLAT_STORE_MAX);
    }
    return 0;
}
const uint8_t *x0_flash(size_t *size)
{
    uint32_t o;
    store_ready();
    for (o = 0; o < OBJ_NOBJ; o++) {
        uint8_t *p = img + o * (4u + PLAT_STORE_MAX);
        int32_t n = store_len[o];
        memcpy(p, &n, 4);
        memcpy(p + 4, store[o], PLAT_STORE_MAX);
    }
    if (size) *size = sizeof img;
    return img;
}
uint32_t x0_flash_writes(void) { return store_writes; }
int x0_autosave_now(void) { return 0; }               /* (the app writes its objects itself as they change) */

/* the frontend's other hooks */
uint32_t j3_dim_buttons(void) { return dim_btn & ~lit_btn; }
uint32_t j3_dim_keys(void) { return (dim_keys | mid_keys) & ~lit_keys; }
uint32_t j3_breath_buttons(void) { return 0; }
uint32_t j3_breath_keys(void) { return 0; }
uint32_t j3_mid_keys(void) { return 0; }
uint32_t j3_track(void) { return 0; }
int j3_map_key(int lx, int ly) { (void)lx; (void)ly; return -2; }
