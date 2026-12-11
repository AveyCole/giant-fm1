/* SPDX-License-Identifier: GPL-3.0-only
 * Melodee: Copyright (C) 2026 Kerem Kilic (Ellic Studio)
 * Portions Copyright (C) 2026 Leo Kuroshita (@kurogedelic), Hügelton Instruments */
/* Melodee for 3DS: the firmware's sources on Melodee's own host stubs, as its browser emulator builds them
 * (web/emu/melodee_web.c: hostsim.c's engines, voices, mixer and sequencer, then the whole UI on stub hardware), with
 * the flash on: mel_host.inc is tests/ui_test.c's stub section with MELODEE_FLASH 1 over a RAM NOR and storage.c,
 * so settings, projects, user presets and the template are kept (main.c writes the image to the SD card). Nothing of
 * the firmware changes. No Bluetooth, no USB host, no MIDI: a 3DS has none of them (the emulator's defaults). The
 * clock runs with the audio: ui_input every millisecond, a UI frame (ui_input, ui_leds, ui_draw, then the main loop's
 * storage polls) every 15 ms, mix_block every CTL frames. */
#include <stdint.h>
#include <unistd.h>
#include <sys/wait.h>
#define fork() (-1)                                       /* (hostsim.c's test renders fork: never called here) */
#define pipe(fd) (-1)
#define waitpid(p, s, o) (-1)
#define main melodee_hostsim_main
#include "mel_host.inc"
#undef main
#undef __attribute__
#include "mel_core.h"

/* the key matrix (hal/fm1_input.h; web/emu/melodee_web.c's copy) */
static const int8_t MEL_KEYMAP[6][FM1_NCOL] = {
    {-1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1},
    { 5, 11,  4, 10,  3,  9,  2,  8, -1, -1, -1},
    {34, 35, 36, 37, 38, 40, 39, 13,  7,  6, 12},
    {23, 24, 25, 26, 27, 28, 29, 30, 31, 32, 33},
    { 0,  1, 15, 14, 17, 16, 19, 18, 20, 21, 22},
    {-1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1},
};

static uint32_t now_ms, fb_gen;
static uint16_t fb_seen[240 * 240];

static int mel_booted, mel_restored;

/* main.c melodee_init: the parts with their default sounds (TRK_DEF); the sequencers empty */
static void mel_init_parts(void)
{
    uint32_t i;
    trk_voices_bind();
    midi_insert_init();
    punch_reset();
    chain_defaults(&chain_config);
    pattern_init();
    for (i = 0; i < G_COUNT; i++)
        song.g[i] = GP[i].def;
    undo_depth++;
    fm6_init();
    cz_init();
    for (i = 0; i < NTRK; i++) {
        track_t *t = &trk[i];
        track_defaults(t);
        set_engine_of(t, trk_def_engine(i));
        apply_preset_to(t, trk_def_preset(i));
        t->engine = t->eng_req;
        track_defaults_steps(t);
        pat_sig[i] = steps_sig(t);
        pat_last[i] = 0;
    }
    undo_depth--;
    song.sel = 0;
    ui.home = 1;
    ui.force = 1;
}

/* main.c fm1_main's power-on, in its order, without the hardware: the settings, the flash (persist_boot), the panel,
 * the parts, the kept GLO values, then the BOOT project or the template */
int mel_boot(uint32_t master)
{
    if (!mel_restored)
        memset(nor, 0xFF, sizeof nor);                  /* no image given back: an erased part, as a new FM-1's */
    settings_init();
    persist_boot();
    settings_init();
    panel_init();
    mel_init_parts();
    glo_restore();
    project_boot();
    mel_master(master);
    palette_set(settings.palette);
    ui.force = 1;
    screen_clear();
    mel_booted = 1;
    return 0;
}

/* the panel: by label -> the matrix ids (panel.btn), as the scan would have them */
void mel_buttons(uint32_t held)
{
    uint32_t m = 0, b;
    for (b = 0; b < NB; b++)
        if ((held >> b) & 1u)
            m |= 1u << panel.btn[b];
    host_pressed |= m & ~fm1_in.buttons;
    fm1_in.buttons = m;
}
void mel_keys(uint32_t held)
{
    held &= (1u << 27) - 1u;
    host_notes |= held & ~fm1_in.notes;
    fm1_in.notes = held;
}
void mel_encoder(enum mel_encoder role, int32_t steps)
{
    if ((uint32_t)role < NE)
        host_enc[panel.enc[role] % 7u] += steps * panel.dir[role];
}
void mel_master(uint32_t v)
{
    if (v > 1023u) v = 1023u;
    song.master_q12 = (v * v) >> 8;
}

/* the LEDs by id (0..13 buttons by matrix id, 14..40 keys) */
static uint32_t led_of(const uint8_t *plane, uint32_t id)
{
    uint32_t c, r;
    for (c = 0; c < FM1_NCOL; c++)
        for (r = 1; r < 5u; r++)
            if (MEL_KEYMAP[r][c] == (int8_t)id)
                return (plane[c] >> r) & 1u;
    return 0;
}
static uint32_t dim_of(uint32_t id)
{
    uint32_t p;
    for (p = 0; p < 3u; p++)
        if (led_of(fm1_led_dim[p], id)) return 1;
    return 0;
}
uint32_t mel_led_buttons(void) { uint32_t b, m = 0; for (b = 0; b < NB; b++) m |= led_of(fm1_led, panel.btn[b]) << b; return m; }
uint32_t mel_led_keys(void) { uint32_t k, m = 0; for (k = 0; k < 27u; k++) m |= led_of(fm1_led, 14u + k) << k; return m; }
uint32_t mel_dim_buttons(void) { uint32_t b, m = 0; for (b = 0; b < NB; b++) m |= dim_of(panel.btn[b]) << b; return m; }
uint32_t mel_dim_keys(void) { uint32_t k, m = 0; for (k = 0; k < 27u; k++) m |= dim_of(14u + k) << k; return m; }
uint32_t mel_track(void) { return song.sel; }

/* the flash image: given back before mel_boot (it boots from it, as the FM-1 from its flash); the writes counted */
int mel_flash_restore(const uint8_t *image, size_t size)
{
    if (mel_booted || !image || size != sizeof nor)
        return 1;
    memcpy(nor, image, sizeof nor);
    mel_restored = 1;
    return 0;
}
const uint8_t *mel_flash(size_t *size) { if (size) *size = sizeof nor; return nor; }
uint32_t mel_flash_writes(void) { return nor_writes; }
int mel_autosave_now(void)                              /* about to quit: a queued settings save written now */
{
    uint32_t w = nor_writes;
    if (song.playing)
        transport_req = 2;                              /* (stop: settings_poll writes only while stopped) */
    settings_poll();
    return nor_writes != w;
}
int j3_map_key(int lx, int ly) { (void)lx; (void)ly; return -2; }   /* (no touchable key map yet) */
const uint16_t *mel_screen(void) { return host_screen; }
uint32_t mel_screen_draws(void) { return fb_gen; }

/* the clock and the sound */
#define RING 4096u
static float ring[RING * 2u];
static uint32_t ring_w, ring_r, owed;

static void tick(void)
{
    now_ms++;
    fm1_ms++;
    host_ticks += 1000u;                                /* (ui_test.c: FM1_TICKS_PER_US 1) */
    ui_input();
    if (now_ms % 15u == 0u) {
        pattern_poll();                                 /* (main.c's loop: what it keeps, when it may write) */
        fm6_service();
        glo_poll();
        settings_poll();
        ui_leds();
        ui_draw();
        if (memcmp(fb_seen, host_screen, sizeof fb_seen)) {
            memcpy(fb_seen, host_screen, sizeof fb_seen);
            fb_gen++;
        }
    }
    owed += FS;
    while (owed >= 1000u * CTL) {
        int32_t o[2 * CTL];
        uint32_t i;
        owed -= 1000u * CTL;
        mix_block(o, CTL);
        for (i = 0; i < CTL; i++) {
            uint32_t r = (ring_w++ % RING) * 2u;
            ring[r] = (float)o[2u * i] / 65536.0f;        /* Q15, 6 dB down as audio.c sends it to the codec */
            ring[r + 1u] = (float)o[2u * i + 1u] / 65536.0f;
        }
    }
}

/* Wi-Fi MIDI (wifimidi.c), on the render thread (the one the firmware's ISR and main loop run on): usb.c sends MIDI out
 * while it thinks a computer is there, so "configured" follows the Wi-Fi session; what it queued goes out, and what came
 * in goes into its input ring */
#include "wifimidi.h"
static void mel_midi_pump(void)
{
    uint8_t m[3];
    usb.config = wm_state() == WM_CONNECTED;
    while (mo_r != mo_w) {
        uint32_t pkt = midi_out_q[mo_r % MQ];
        mo_r++;
        wm_send_any((uint8_t)(pkt >> 8), (uint8_t)(pkt >> 16), (uint8_t)(pkt >> 24));
    }
    while (mi_w - mi_r < MQ && wm_poll(m)) {
        uint32_t cin = m[0] >= 0xF8u ? 0xFu : (uint32_t)(m[0] >> 4);
        midi_in_q[mi_w % MQ] = cin | (uint32_t)m[0] << 8 | (uint32_t)m[1] << 16 | (uint32_t)m[2] << 24;
        mi_w++;
    }
}
void mel_render(float *l, float *r, uint32_t n)
{
    uint32_t k;
    mel_midi_pump();    while (n) {
        uint32_t m = n < 1024u ? n : 1024u;
        while (ring_w - ring_r < m)
            tick();
        for (k = 0; k < m; k++) {
            uint32_t i = (ring_r++ % RING) * 2u;
            if (l) *l++ = ring[i];
            if (r) *r++ = ring[i + 1u];
        }
        n -= m;
    }
}
