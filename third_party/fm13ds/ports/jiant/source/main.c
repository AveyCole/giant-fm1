/* SPDX-License-Identifier: GPL-3.0-only */
/* JIANT for 3DS: the 3DS side. JIANT runs whole inside jiant_render (its core: the engines, the sequencer, the UI and
 * its 240 x 240 screen, the flash), on the audio thread. This side gives it the panel (touch screen + 3DS buttons),
 * shows its screen, and keeps its flash on the SD card. */
#include <3ds.h>
void j3_midi_pump(void);
#include "wifimidi.h"
#include <citro2d.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <sys/stat.h>
#include "../../../forks/jiant/ports/core/jiant_core.h"

uint32_t j3_dim_buttons(void), j3_dim_keys(void), j3_breath_buttons(void), j3_breath_keys(void), j3_mid_keys(void);
uint32_t j3_track(void);

/* #define J3_LOADLOG 1     (debug: the load, underruns and 5 s of the output to sd:/3ds/jiant) */
#define SD_DIR      "sdmc:/3ds/jiant"
#define FLASH_PATH  SD_DIR "/flash.bin"
#define CONFIG_PATH SD_DIR "/controls.ini"
#define FLASH_SIZE  0x100000u
#define FLASH_SECT  0x1000u

/* ================================================================ shared with the audio thread */
static volatile uint32_t sh_buttons, sh_keys, sh_master = 700;
static volatile int32_t sh_enc[JIANT_NENCODERS];
static volatile uint32_t sh_led_btn, sh_led_keys, sh_dim_btn, sh_dim_keys, sh_br_btn, sh_br_keys, sh_track;
static LightLock scr_lock;                       /* the screen copy */
static uint16_t scr_copy[240 * 240];
static volatile uint32_t scr_seq;
static LightLock core_lock;                      /* the core: the audio thread, and the main thread at the edges */

/* ================================================================ flash image <-> SD */
static FILE *flash_file;
static uint8_t *flash_shadow;                     /* what the SD card holds */
static uint32_t flash_synced;                     /* jiant_flash_writes() when the SD card was last brought up to date */

static void flash_load(void)
{
    uint8_t *img = (uint8_t *)malloc(FLASH_SIZE);
    flash_shadow = (uint8_t *)malloc(FLASH_SIZE);
    memset(img, 0xFF, FLASH_SIZE);
    mkdir("sdmc:/3ds", 0777);
    mkdir(SD_DIR, 0777);
    flash_file = fopen(FLASH_PATH, "r+b");
    if (flash_file) {
        size_t n = fread(img, 1, FLASH_SIZE, flash_file);
        if (n != FLASH_SIZE)
            memset(img + n, 0xFF, FLASH_SIZE - n);
        jiant_flash_restore(img, FLASH_SIZE);         /* it boots from it, as the FM-1 from its flash */
    } else if ((flash_file = fopen(FLASH_PATH, "w+b")) != NULL) {
        fwrite(img, 1, FLASH_SIZE, flash_file);      /* full size, so sectors can be rewritten in place */
        fflush(flash_file);
    }
    memcpy(flash_shadow, img, FLASH_SIZE);
    free(img);
}

/* the changed 4 KiB sectors to the SD card. The firmware writes the flash on the audio thread: the image is copied
 * whole between two renders (one lock, ~1 ms), then compared and written out with the core running on */
static void flash_sync(bool locked)
{
    static uint8_t *snap;
    uint32_t w, s, wrote = 0;
    size_t size;
    const uint8_t *img = jiant_flash(&size);
    if (jiant_flash_writes() == flash_synced || !flash_file)
        return;
    if (!snap && !(snap = (uint8_t *)malloc(FLASH_SIZE)))
        return;
    if (!locked) LightLock_Lock(&core_lock);
    memcpy(snap, img, FLASH_SIZE);
    w = jiant_flash_writes();
    if (!locked) LightLock_Unlock(&core_lock);
    for (s = 0; s < FLASH_SIZE / FLASH_SECT; s++) {
        if (!memcmp(snap + s * FLASH_SECT, flash_shadow + s * FLASH_SECT, FLASH_SECT))
            continue;
        memcpy(flash_shadow + s * FLASH_SECT, snap + s * FLASH_SECT, FLASH_SECT);
        fseek(flash_file, (long)(s * FLASH_SECT), SEEK_SET);
        fwrite(snap + s * FLASH_SECT, 1, FLASH_SECT, flash_file);
        wrote++;
    }
    if (wrote)
        fflush(flash_file);
    flash_synced = w;
}

/* ================================================================ audio: the core on its own thread */
#define A_FRAMES 256
#define A_NBUF 5
static ndspWaveBuf a_wbuf[A_NBUF];
static s16 *a_mem;
static LightEvent a_event;
static volatile bool a_run = true;
static Thread a_thread;
static bool audio_ok;
static uint32_t a_draws_seen;

#ifdef J3_LOADLOG
#define DBG_WAV_FRAMES (44100 * 5)
static s16 *dbg_wav;
static volatile uint32_t dbg_wav_n = DBG_WAV_FRAMES, dbg_underruns;
static volatile float dbg_peak;
static int dbg_wav_saved;
#endif
static void a_callback(void *d) { (void)d; LightEvent_Signal(&a_event); }

static void core_feed(void)                       /* the panel as the main thread left it, into the core */
{
    int e;
    jiant_buttons(sh_buttons);
    jiant_keys(sh_keys);
    jiant_master(sh_master);
    for (e = 0; e < JIANT_NENCODERS; e++) {
        int32_t n = __atomic_exchange_n(&sh_enc[e], 0, __ATOMIC_ACQ_REL);
        if (n)
            jiant_encoder((enum jiant_encoder)e, n);
    }
}

static void core_out(void)                        /* what the main thread draws, out of the core */
{
    uint32_t d = jiant_screen_draws();
    sh_led_btn = jiant_led_buttons();
    sh_led_keys = jiant_led_keys();
    sh_dim_btn = j3_dim_buttons();
    sh_dim_keys = j3_dim_keys();
    sh_br_btn = j3_breath_buttons();
    sh_br_keys = j3_breath_keys();
    sh_track = j3_track();
    if (d != a_draws_seen) {
        a_draws_seen = d;
        LightLock_Lock(&scr_lock);
        memcpy(scr_copy, jiant_screen(), sizeof scr_copy);
        scr_seq++;
        LightLock_Unlock(&scr_lock);
    }
}

/* JIANT renders at 44.1 kHz; the DSP plays at its own rate (DSP_RATE). Resampled here with a band-limited filter
 * (16-tap windowed sinc, 256 phases, cut at 14.5 kHz), so the DSP plays it as it is: no interpolation of its own */
#define DSP_RATE 32728.498f
#define RS_TAPS 16
#define RS_PH 256
#define RS_IN 2048
static float rs_h[RS_PH + 1][RS_TAPS];
static float rs_l[RS_IN], rs_r[RS_IN];
static int rs_n;                                   /* input frames held */
static double rs_pos = 7.0;                        /* the next output's place in the input (frames) */

static void rs_init(void)
{
    const double fc = 14500.0 / 44100.0;           /* cutoff, cycles per input sample */
    int p, k;
    for (p = 0; p <= RS_PH; p++) {
        double frac = (double)p / RS_PH, sum = 0.0;
        for (k = 0; k < RS_TAPS; k++) {
            double t = (double)(k - 7) - frac, x = 2.0 * fc * t, s, w;
            s = fabs(t) < 1e-9 ? 2.0 * fc : sin(M_PI * x) / (M_PI * t);
            w = 0.42 + 0.5 * cos(M_PI * t / 8.5) + 0.08 * cos(2.0 * M_PI * t / 8.5);   /* Blackman over +-8.5 */
            rs_h[p][k] = (float)(s * w);
            sum += s * w;
        }
        for (k = 0; k < RS_TAPS; k++)
            rs_h[p][k] = (float)(rs_h[p][k] / sum);
    }
    memset(rs_l, 0, sizeof rs_l);
    memset(rs_r, 0, sizeof rs_r);
    rs_n = 8;                                      /* (silence before the first frame) */
}

static void a_render(s16 *out, int frames)
{
    const double step = 44100.0 / (double)DSP_RATE;
    int i, k, need = (int)(rs_pos + frames * step) + RS_TAPS;
    if (need > rs_n) {                             /* the input this block needs, from the core */
        int n = need - rs_n;
        LightLock_Lock(&core_lock);
        core_feed();
        j3_midi_pump();                                /* Wi-Fi MIDI out and in (jiant_core_3ds.c) */
        jiant_render(rs_l + rs_n, rs_r + rs_n, (uint32_t)n);
        core_out();
        LightLock_Unlock(&core_lock);
        rs_n += n;
    }
    for (i = 0; i < frames; i++) {
        int ip = (int)rs_pos, ph = (int)((rs_pos - ip) * RS_PH + 0.5);
        const float *h = rs_h[ph], *xl = rs_l + ip - 7, *xr = rs_r + ip - 7;
        float a = 0.0f, b = 0.0f;
        for (k = 0; k < RS_TAPS; k++) {
            a += xl[k] * h[k];
            b += xr[k] * h[k];
        }
        rs_pos += step;
        a *= 32767.0f;
        b *= 32767.0f;
        out[2 * i] = (s16)(a > 32767.0f ? 32767 : a < -32768.0f ? -32768 : (int)a);
        out[2 * i + 1] = (s16)(b > 32767.0f ? 32767 : b < -32768.0f ? -32768 : (int)b);
#ifdef J3_LOADLOG
        if (fabsf(a) / 32767.0f > dbg_peak) dbg_peak = fabsf(a) / 32767.0f;
        if ((dbg_wav_n || (sh_keys && fabsf(a) > 60.0f)) && dbg_wav_n < DBG_WAV_FRAMES) {
            dbg_wav[2 * dbg_wav_n] = out[2 * i];
            dbg_wav[2 * dbg_wav_n + 1] = out[2 * i + 1];
            dbg_wav_n++;
        }
#endif
    }
    {                                              /* drop the input no output needs any more */
        int drop = (int)rs_pos - 7;
        if (drop > 0) {
            memmove(rs_l, rs_l + drop, (size_t)(rs_n - drop) * sizeof *rs_l);
            memmove(rs_r, rs_r + drop, (size_t)(rs_n - drop) * sizeof *rs_r);
            rs_n -= drop;
            rs_pos -= drop;
        }
    }
}

static void a_main(void *arg)
{
    (void)arg;
    u32 fpscr;                                     /* flush-to-zero, default NaN: no slow denormals */
    __asm__ volatile("vmrs %0, fpscr" : "=r"(fpscr));
    fpscr |= (1u << 24) | (1u << 25);
    __asm__ volatile("vmsr fpscr, %0" : : "r"(fpscr));
    while (a_run) {
        int i;
#ifdef J3_LOADLOG
        {
            int done = 0;
            for (i = 0; i < A_NBUF; i++)
                done += a_wbuf[i].status == NDSP_WBUF_DONE;
            if (done == A_NBUF)
                dbg_underruns++;
        }
#endif
        for (i = 0; i < A_NBUF; i++) {
            if (a_wbuf[i].status == NDSP_WBUF_DONE) {
                a_render(a_wbuf[i].data_pcm16, A_FRAMES);
                DSP_FlushDataCache(a_wbuf[i].data_pcm16, A_FRAMES * 4);
                ndspChnWaveBufAdd(0, &a_wbuf[i]);
            }
        }
        LightEvent_Wait(&a_event);
    }
}

static bool audio_start(void)
{
    int i;
    s32 prio = 0x30;
    float mix[12] = {1.0f, 1.0f};
    if (R_FAILED(ndspInit()))
        return false;
    ndspSetOutputMode(NDSP_OUTPUT_STEREO);
    ndspChnReset(0);
    ndspChnSetInterp(0, NDSP_INTERP_NONE);         /* already at the DSP's rate (a_render): played as it is */
    ndspChnSetRate(0, DSP_RATE);
    rs_init();
    ndspChnSetFormat(0, NDSP_FORMAT_STEREO_PCM16);
    ndspChnSetMix(0, mix);
    a_mem = (s16 *)linearAlloc(A_FRAMES * 4 * A_NBUF);
    memset(a_mem, 0, A_FRAMES * 4 * A_NBUF);
    memset(a_wbuf, 0, sizeof a_wbuf);
    for (i = 0; i < A_NBUF; i++) {
        a_wbuf[i].data_vaddr = a_mem + i * A_FRAMES * 2;
        a_wbuf[i].nsamples = A_FRAMES;
        DSP_FlushDataCache(a_wbuf[i].data_pcm16, A_FRAMES * 4);
        ndspChnWaveBufAdd(0, &a_wbuf[i]);          /* silence first: the render starts on the first callback */
    }
    LightEvent_Init(&a_event, RESET_ONESHOT);
    ndspSetCallback(a_callback, NULL);
    svcGetThreadPriority(&prio, CUR_THREAD_HANDLE);
    /* New 3DS: the core alone on core 2, the UI on core 0. Old 3DS: core 0, above the UI (it preempts the main loop) */
    a_thread = threadCreate(a_main, NULL, 64 * 1024, prio - 1, 2, false);
    if (!a_thread)
        a_thread = threadCreate(a_main, NULL, 64 * 1024, prio - 1, -2, false);
    return a_thread != NULL;
}

static void audio_stop(void)
{
    a_run = false;
    LightEvent_Signal(&a_event);
    if (a_thread) {
        threadJoin(a_thread, U64_MAX);
        threadFree(a_thread);
    }
    ndspChnWaveBufClear(0);
    ndspExit();
    if (a_mem)
        linearFree(a_mem);
}

/* ================================================================ controls: touch panel + buttons + config */
static const char *const B_NAME[JIANT_NBUTTONS] = {"FX", "SCL", "ENV", "LFO", "EDIT", "GLO", "HOME", "SAVE",
                                                   "ARP", "SEQ", "PLAY", "REC", "OCT-", "OCT+"};
enum { K_SELECT, K_ALGO, K_PRESETS, K_K1, K_K2, K_K3, K_K4, K_MASTER, NKNOB };
static const char *const KNOB_NAME[NKNOB] = {"SELECT", "ALGO", "PRESETS", "KNOB 1", "KNOB 2", "KNOB 3", "KNOB 4", "MASTER"};
static const int KNOB_ROLE[NKNOB] = {JIANT_E_SELECT, JIANT_E_ALGO, JIANT_E_PRESET, JIANT_E_K1, JIANT_E_K2, JIANT_E_K3,
                                     JIANT_E_K4, -1};
static const int PANEL_ROW1[7] = {JIANT_B_FX, JIANT_B_SCL, JIANT_B_ENV, JIANT_B_LFO, JIANT_B_EDIT, JIANT_B_GLO, JIANT_B_HOME};
static const int PANEL_ROW2[7] = {JIANT_B_SAVE, JIANT_B_ARP, JIANT_B_SEQ, JIANT_B_PLAY, JIANT_B_REC, JIANT_B_OCTDN, JIANT_B_OCTUP};

static uint32_t in_touch_btn, in_phys_btn, in_latched;   /* by label (bit = JIANT_B_*) */
static uint32_t in_touch_notes;
static bool in_hold_mode;                                /* HOLD: a tapped function button stays down */
static int in_knob_drag = -1, in_knob_acc, in_focus = K_K1;
static int in_touch_key = -1, in_touch_btn_id = -1;
static int in_last_y;
static int port_master = 700;
static float knob_angle[NKNOB];
static bool swapped;                                     /* SELECT: display on the bottom, panel on top */
static bool wifi_midi = true;                           /* WIFI_MIDI = ON (the default) / OFF */
static bool display_fit;                                 /* DISPLAY = FIT: 1:1 pixels; STRETCH (default): fill the screen */

static void knob_turn(int k, int steps)
{
    if (k < 0 || k >= NKNOB || !steps)
        return;
    if (k == K_MASTER) {
        port_master += steps * 16;
        port_master = port_master < 0 ? 0 : port_master > 1023 ? 1023 : port_master;
        sh_master = (uint32_t)port_master;
        return;
    }
    __atomic_fetch_add(&sh_enc[KNOB_ROLE[k]], steps, __ATOMIC_ACQ_REL);
    knob_angle[k] += (float)steps * 0.35f;
}

/* ---- config: sd:/3ds/jiant/controls.ini (3DS control = FM-1 control) */
enum { T_NONE, T_BTN, T_KNOB_UP, T_KNOB_DN, T_SWAP };
typedef struct { uint32_t key; const char *name; uint8_t type, arg; } binding_t;
static binding_t binds[] = {
    {KEY_A, "A", T_BTN, JIANT_B_PLAY},        {KEY_B, "B", T_BTN, JIANT_B_REC},
    {KEY_X, "X", T_BTN, JIANT_B_HOME},        {KEY_Y, "Y", T_BTN, JIANT_B_SAVE},
    {KEY_L, "L", T_BTN, JIANT_B_SEQ},         {KEY_R, "R", T_BTN, JIANT_B_FX},
    {KEY_ZL, "ZL", T_BTN, JIANT_B_EDIT},      {KEY_ZR, "ZR", T_BTN, JIANT_B_GLO},
    {KEY_DLEFT, "DLEFT", T_BTN, JIANT_B_OCTDN}, {KEY_DRIGHT, "DRIGHT", T_BTN, JIANT_B_OCTUP},
    {KEY_DUP, "DUP", T_KNOB_UP, K_SELECT},    {KEY_DDOWN, "DDOWN", T_KNOB_DN, K_SELECT},
    {KEY_START, "START", T_BTN, JIANT_B_ARP}, {KEY_SELECT, "SELECT", T_SWAP, 0},
};
#define NBIND (sizeof binds / sizeof binds[0])
/* analog: which knob each axis turns (-1 none, NKNOB = the focused knob: the last one touched) */
static int ax_cpad_x = NKNOB, ax_cpad_y = -1, ax_cstick_x = K_ALGO, ax_cstick_y = K_PRESETS;
static float ax_acc[4];

static int str_ieq(const char *a, const char *b)
{
    for (; *a && *b; a++, b++) {
        char x = *a >= 'a' && *a <= 'z' ? *a - 32 : *a, y = *b >= 'a' && *b <= 'z' ? *b - 32 : *b;
        if (x != y)
            return 0;
    }
    return *a == *b;
}
static int knob_by_name(const char *s)
{
    static const char *const K[NKNOB] = {"SELECT", "ALGO", "PRESETS", "K1", "K2", "K3", "K4", "MASTER"};
    int k;
    if (str_ieq(s, "FOCUS"))
        return NKNOB;
    if (str_ieq(s, "ALGORITHM"))
        return K_ALGO;
    for (k = 0; k < NKNOB; k++)
        if (str_ieq(s, K[k]))
            return k;
    return -1;
}
static void parse_target(const char *v, uint8_t *type, uint8_t *arg)
{
    int b;
    char kn[16];
    size_t n = strlen(v);
    if (str_ieq(v, "NONE")) { *type = T_NONE; return; }
    if (str_ieq(v, "SWAP")) { *type = T_SWAP; return; }
    for (b = 0; b < JIANT_NBUTTONS; b++)
        if (str_ieq(v, B_NAME[b])) { *type = T_BTN; *arg = (uint8_t)b; return; }
    if (n > 1 && n < sizeof kn && (v[n - 1] == '+' || v[n - 1] == '-')) {
        int k;
        memcpy(kn, v, n - 1);
        kn[n - 1] = 0;
        k = knob_by_name(kn);
        if (k >= 0 && k < NKNOB) { *type = v[n - 1] == '+' ? T_KNOB_UP : T_KNOB_DN; *arg = (uint8_t)k; }
    }
}
static void config_write_default(void)
{
    static const char *const K[NKNOB] = {"SELECT", "ALGO", "PRESETS", "K1", "K2", "K3", "K4", "MASTER"};
    FILE *f = fopen(CONFIG_PATH, "w");
    uint32_t i;
    if (!f)
        return;
    fputs("# JIANT for 3DS: physical controls. Edit and restart JIANT.\n"
          "# A 3DS button = an FM-1 button (held while you hold it):\n"
          "#   FX SCL ENV LFO EDIT GLO HOME SAVE ARP SEQ PLAY REC OCT- OCT+\n"
          "# or a knob click: SELECT+ SELECT- ALGO+ ALGO- PRESETS+ PRESETS- K1+ .. K4- MASTER+ MASTER-\n"
          "# or SWAP (display <-> panel), or NONE.\n", f);
    for (i = 0; i < NBIND; i++) {
        const binding_t *b = &binds[i];
        if (b->type == T_BTN)
            fprintf(f, "%s = %s\n", b->name, B_NAME[b->arg]);
        else if (b->type == T_KNOB_UP || b->type == T_KNOB_DN)
            fprintf(f, "%s = %s%c\n", b->name, K[b->arg], b->type == T_KNOB_UP ? '+' : '-');
        else if (b->type == T_SWAP)
            fprintf(f, "%s = SWAP\n", b->name);
        else
            fprintf(f, "%s = NONE\n", b->name);
    }
    fputs("# Analog axes turn a knob: SELECT ALGO PRESETS K1..K4 MASTER, FOCUS (the last knob you touched), NONE\n"
          "CPAD_X = FOCUS\nCPAD_Y = NONE\nCSTICK_X = ALGO\nCSTICK_Y = PRESETS\n"
          "# The JIANT display: STRETCH fills the screen, FIT shows the FM-1's 240 x 240 pixels 1:1\n"
          "DISPLAY = STRETCH\n"
          "# Wi-Fi MIDI (RTP-MIDI): ON shows this 3DS in rtpMIDI / Audio MIDI Setup for MIDI in and out; OFF saves battery\n"
          "WIFI_MIDI = ON\n", f);
    fclose(f);
}
static void config_load(void)
{
    char line[96];
    FILE *f = fopen(CONFIG_PATH, "r");
    if (!f) {
        config_write_default();
        return;
    }
    while (fgets(line, sizeof line, f)) {
        char *eq = strchr(line, '='), *k = line, *v, *e;
        uint32_t i;
        if (line[0] == '#' || !eq)
            continue;
        *eq = 0;
        v = eq + 1;
        while (*k == ' ' || *k == '\t') k++;
        for (e = eq - 1; e >= k && (*e == ' ' || *e == '\t'); e--) *e = 0;
        while (*v == ' ' || *v == '\t') v++;
        for (e = v + strlen(v) - 1; e >= v && (*e == ' ' || *e == '\t' || *e == '\r' || *e == '\n'); e--) *e = 0;
        if (str_ieq(k, "DISPLAY")) { display_fit = str_ieq(v, "FIT"); continue; }
        if (str_ieq(k, "WIFI_MIDI")) { wifi_midi = !str_ieq(v, "OFF"); continue; }
        if (str_ieq(k, "CPAD_X")) { ax_cpad_x = knob_by_name(v); continue; }
        if (str_ieq(k, "CPAD_Y")) { ax_cpad_y = knob_by_name(v); continue; }
        if (str_ieq(k, "CSTICK_X")) { ax_cstick_x = knob_by_name(v); continue; }
        if (str_ieq(k, "CSTICK_Y")) { ax_cstick_y = knob_by_name(v); continue; }
        for (i = 0; i < NBIND; i++)
            if (str_ieq(k, binds[i].name))
                parse_target(v, &binds[i].type, &binds[i].arg);
    }
    fclose(f);
}

/* ---- panel geometry (320 x 240) */
#define KN_Y 2
#define KN_W 40
#define BT_Y 62
#define BT_W 40
#define BT_H 37
#define KB_Y 141
#define KB_H 99
#define WK_W 20

static const int BLACK_AFTER[11] = {0, 1, 2, 4, 5, 7, 8, 9, 11, 12, 14};   /* white key index each black follows */
static const uint8_t WHITE_NOTE[16] = {0, 2, 4, 6, 7, 9, 11, 12, 14, 16, 18, 19, 21, 23, 24, 26}; /* F3..G5 */
static const uint8_t BLACK_NOTE[11] = {1, 3, 5, 8, 10, 13, 15, 17, 20, 22, 25};

static int panel_key_at(int px, int py)
{
    int i, w;
    if (py < KB_Y)
        return -1;
    if (py < KB_Y + 58)
        for (i = 0; i < 11; i++) {
            int cx = (BLACK_AFTER[i] + 1) * WK_W;
            if (px >= cx - 7 && px < cx + 7)
                return BLACK_NOTE[i];
        }
    w = px / WK_W;
    w = w < 0 ? 0 : w > 15 ? 15 : w;
    return WHITE_NOTE[w];
}
static int panel_btn_at(int px, int py, int *hold)
{
    int c, r;
    *hold = 0;
    if (py < BT_Y || py >= BT_Y + 2 * BT_H + 1)
        return -1;
    if (px >= 7 * BT_W) {
        *hold = py < BT_Y + BT_H ? 1 : 2;              /* HOLD / SWAP */
        return -1;
    }
    c = px / BT_W;
    r = (py - BT_Y) / (BT_H + 1);
    return r ? PANEL_ROW2[c] : PANEL_ROW1[c];
}

/* ---- the JIANT display on the touch screen (swapped). What a touch works, by what JIANT shows (240 x 240):
 *   a held layer's MAP (the keyboard it draws): its keys, held while touched, slide from key to key
 *   elsewhere: the header (0..20) SELECT (left) / ALGORITHM (right), the footer (225..240) SELECT, the rest the four
 *   columns, KNOB 1..4 (the cards and the graph under them); drag up / right to turn */
int j3_map_key(int lx, int ly);
static bool dz_keys;                                   /* this touch plays the map's keys */

static int map_key_at(int lx, int ly)
{
    int k;
    LightLock_Lock(&core_lock);                        /* (the UI's state, as the audio thread leaves it) */
    k = j3_map_key(lx, ly);
    LightLock_Unlock(&core_lock);
    return k;
}

static void display_touch(u32 kDown, touchPosition tp)
{
    int lx = display_fit ? tp.px - 40 : tp.px * 240 / 320, ly = tp.py;
    int col = lx < 0 ? 0 : lx >= 240 ? 3 : lx / 60;
    if (kDown & KEY_TOUCH) {
        int k = map_key_at(lx, ly);
        dz_keys = k >= -1;
        in_knob_drag = -1;
        if (dz_keys) {
            in_touch_notes = k >= 0 ? 1u << k : 0u;
            return;
        }
        in_knob_drag = ly < 20 ? (lx < 120 ? K_SELECT : K_ALGO) : ly >= 225 ? K_SELECT : K_K1 + col;
        if (in_knob_drag >= K_K1)
            in_focus = in_knob_drag;
        in_knob_acc = 0;
        in_last_y = tp.py - tp.px;
    }
    if (dz_keys) {
        int k = map_key_at(lx, ly);
        in_touch_notes = k >= 0 ? 1u << k : 0u;
        return;
    }
    if (in_knob_drag >= 0) {
        int pos = tp.py - tp.px, d = in_last_y - pos;
        in_last_y = pos;
        in_knob_acc += d;
        while (in_knob_acc >= 7) { knob_turn(in_knob_drag, 1); in_knob_acc -= 7; }
        while (in_knob_acc <= -7) { knob_turn(in_knob_drag, -1); in_knob_acc += 7; }
    }
}

static void input_touch(u32 kDown, u32 kHeld, u32 kUp)
{
    touchPosition tp;
    if (kUp & KEY_TOUCH) {
        in_touch_btn = 0;
        in_touch_notes = 0;
        in_knob_drag = -1;
        in_touch_key = -1;
        in_touch_btn_id = -1;
        return;
    }
    if (!(kHeld & KEY_TOUCH))
        return;
    hidTouchRead(&tp);
    if (swapped) {                                     /* the display is on the touch screen */
        display_touch(kDown, tp);
        return;
    }
    if (kDown & KEY_TOUCH) {
        int hold;
        if (tp.py < BT_Y - 2) {                        /* a knob: drag up / right to turn it clockwise */
            in_knob_drag = tp.px / KN_W;
            if (in_knob_drag >= NKNOB)
                in_knob_drag = NKNOB - 1;
            if (in_knob_drag != K_MASTER)
                in_focus = in_knob_drag;
            in_knob_acc = 0;
            in_last_y = tp.py - tp.px;
            return;
        }
        if (tp.py < KB_Y - 2) {
            int b = panel_btn_at(tp.px, tp.py, &hold);
            if (hold == 1) { in_hold_mode = !in_hold_mode; if (!in_hold_mode) in_latched = 0; return; }
            if (hold == 2) { swapped = !swapped; return; }
            if (b < 0)
                return;
            if (in_hold_mode && b != JIANT_B_PLAY && b != JIANT_B_REC) {
                in_latched ^= 1u << b;                 /* HOLD: stays down until tapped again */
                return;
            }
            in_touch_btn_id = b;
            in_touch_btn = 1u << b;
            return;
        }
    }
    if (in_knob_drag >= 0) {                           /* turning */
        int pos = tp.py - tp.px, d = in_last_y - pos;
        in_last_y = pos;
        in_knob_acc += d;
        while (in_knob_acc >= 7) { knob_turn(in_knob_drag, 1); in_knob_acc -= 7; }
        while (in_knob_acc <= -7) { knob_turn(in_knob_drag, -1); in_knob_acc += 7; }
        return;
    }
    if (in_touch_btn_id >= 0)
        return;
    {
        int k = panel_key_at(tp.px, tp.py);            /* the keys: slide from key to key */
        in_touch_notes = k >= 0 ? 1u << k : 0u;
        in_touch_key = k;
    }
}

static void input_phys(u32 kDown, u32 kHeld, u32 kRep)
{
    uint32_t i;
    circlePosition cp, cs;
    in_phys_btn = 0;
    for (i = 0; i < NBIND; i++) {
        const binding_t *b = &binds[i];
        if (b->type == T_BTN && (kHeld & b->key))
            in_phys_btn |= 1u << b->arg;
        else if ((b->type == T_KNOB_UP || b->type == T_KNOB_DN) && (kRep & b->key))
            knob_turn(b->arg, b->type == T_KNOB_UP ? 1 : -1);
        else if (b->type == T_SWAP && (kDown & b->key))
            swapped = !swapped;
    }
    hidCircleRead(&cp);
    hidCstickRead(&cs);
    {
        const int axv[4] = {cp.dx, cp.dy, cs.dx, cs.dy};
        const int axk[4] = {ax_cpad_x, ax_cpad_y, ax_cstick_x, ax_cstick_y};
        int a;
        for (a = 0; a < 4; a++) {
            int k = axk[a] == NKNOB ? in_focus : axk[a], v = axv[a], m = v < 0 ? -v : v;
            if (k < 0 || m < 40) {
                ax_acc[a] = 0;
                continue;
            }
            ax_acc[a] += (float)(m - 40) / 116.0f * 0.45f * (v < 0 ? -1.0f : 1.0f);   /* up to ~27 clicks / s */
            while (ax_acc[a] >= 1.0f) { knob_turn(k, 1); ax_acc[a] -= 1.0f; }
            while (ax_acc[a] <= -1.0f) { knob_turn(k, -1); ax_acc[a] += 1.0f; }
        }
    }
}

static void input_commit(void)
{
    sh_buttons = in_touch_btn | in_phys_btn | in_latched;
    sh_keys = in_touch_notes;
}

/* LED: 2 lit, 1 glow, 0 off */
static int led_btn(int b)
{
    if ((sh_led_btn >> b) & 1u) return 2;
    if (((sh_dim_btn | sh_br_btn) >> b) & 1u) return 1;
    return 0;
}
static int led_key(int k)
{
    if ((sh_led_keys >> k) & 1u) return 2;
    if (((sh_dim_keys | sh_br_keys) >> k) & 1u) return 1;
    return 0;
}

/* ================================================================ drawing */
static C2D_TextBuf tbuf;
static C3D_Tex lcd_tex;
static C2D_Image lcd_img;
static Tex3DS_SubTexture lcd_sub;
static u16 *lcd_lin;
static float zc;
static uint32_t lcd_seq_seen = ~0u;
#define CLR(r, g, b) C2D_Color32(r, g, b, 0xFF)
static u32 COL_BG, COL_PANEL, COL_KEYW, COL_KEYB, COL_BTN, COL_TXT, COL_DIM, COL_LIT;
static u32 COL_TRK[6];

static float zn(void) { zc += 0.0005f; return zc; }
static void rect(float x, float y, float w, float h, u32 c) { C2D_DrawRectSolid(x, y, zn(), w, h, c); }
static void label(float x, float y, float s, u32 c, const char *str)
{
    C2D_Text t;
    C2D_TextParse(&t, tbuf, str);
    C2D_TextOptimize(&t);
    C2D_DrawText(&t, C2D_WithColor | C2D_AlignCenter, x, y, zn(), s, s, c);
}

static void lcd_upload(void)
{
    uint32_t x, y;
    if (scr_seq == lcd_seq_seen)
        return;
    LightLock_Lock(&scr_lock);
    lcd_seq_seen = scr_seq;
    for (y = 0; y < 240u; y++)
        for (x = 0; x < 240u; x++) {
            uint16_t c = scr_copy[y * 240u + x];
            lcd_lin[y * 256u + x] = (u16)((c >> 8) | (c << 8));   /* the panel's byte order -> RGB565 */
        }
    LightLock_Unlock(&scr_lock);
    GSPGPU_FlushDataCache(lcd_lin, 256 * 256 * 2);
    C3D_SyncDisplayTransfer((u32 *)lcd_lin, GX_BUFFER_DIM(256, 256), (u32 *)lcd_tex.data, GX_BUFFER_DIM(256, 256),
        GX_TRANSFER_FLIP_VERT(0) | GX_TRANSFER_OUT_TILED(1) | GX_TRANSFER_RAW_COPY(0) |
        GX_TRANSFER_IN_FORMAT(GX_TRANSFER_FMT_RGB565) | GX_TRANSFER_OUT_FORMAT(GX_TRANSFER_FMT_RGB565) |
        GX_TRANSFER_SCALING(GX_TRANSFER_SCALE_NO));
}

static void draw_display(float screen_w)                 /* the 240 x 240 LCD on a screen screen_w wide */
{
    if (display_fit) {
        float ox = (screen_w - 240.0f) / 2.0f;
        rect(ox - 2, 0, 2, 240, CLR(0x2A, 0x2C, 0x30));
        rect(ox + 240, 0, 2, 240, CLR(0x2A, 0x2C, 0x30));
        C2D_DrawImageAt(lcd_img, ox, 0, zn(), NULL, 1.0f, 1.0f);
    } else
        C2D_DrawImageAt(lcd_img, 0, 0, zn(), NULL, screen_w / 240.0f, 1.0f);
}

static void draw_knob(float cx, float cy, int k, u32 col)
{
    float a, r = 14.0f;
    int i;
    bool active = in_knob_drag == k || (k == in_focus && k != K_MASTER);
    C2D_DrawCircleSolid(cx, cy, zn(), r + 2, active ? COL_TXT : CLR(0x3A, 0x3C, 0x42));
    C2D_DrawCircleSolid(cx, cy, zn(), r, CLR(0x16, 0x17, 0x1A));
    if (k == K_MASTER) {                               /* a pot: its travel */
        for (i = 0; i <= 20; i++) {
            float t = -2.36f + 4.71f * i / 20.0f;
            u32 c = i * 1023 / 20 <= port_master ? col : CLR(0x3A, 0x3C, 0x42);
            C2D_DrawCircleSolid(cx + sinf(t) * (r - 3), cy - cosf(t) * (r - 3), zn(), 1.4f, c);
        }
        a = -2.36f + 4.71f * port_master / 1023.0f;
    } else {
        for (i = 0; i < 12; i++) {
            float t = i * 0.5236f;
            C2D_DrawCircleSolid(cx + sinf(t) * (r - 3), cy - cosf(t) * (r - 3), zn(), 0.9f, CLR(0x55, 0x58, 0x60));
        }
        a = knob_angle[k];
    }
    C2D_DrawLine(cx, cy, col, cx + sinf(a) * (r - 4), cy - cosf(a) * (r - 4), col, 2.5f, zn());
}

static void draw_panel(float ox, float oy)
{
    int k, i;
    u32 trk = COL_TRK[sh_track % 6u];
    rect(ox, oy, 320, 240, COL_PANEL);
    for (k = 0; k < NKNOB; k++) {                      /* knobs */
        float cx = ox + k * KN_W + KN_W / 2.0f;
        u32 col = k >= K_K1 && k <= K_K4 ? trk : COL_TXT;
        draw_knob(cx, oy + KN_Y + 22, k, col);
        label(cx, oy + KN_Y + 41, 0.3f, k == in_focus ? COL_TXT : COL_DIM, KNOB_NAME[k]);
    }
    for (i = 0; i < 14; i++) {                         /* buttons, with their LEDs */
        int r = i / 7, c = i % 7, b = r ? PANEL_ROW2[c] : PANEL_ROW1[c];
        float x = ox + c * BT_W + 1, y = oy + BT_Y + r * (BT_H + 1);
        uint32_t held = ((in_touch_btn | in_phys_btn | in_latched) >> b) & 1u;
        int led = led_btn(b);
        u32 face = held ? CLR(0x5A, 0x5E, 0x68) : COL_BTN;
        rect(x, y, BT_W - 2, BT_H, face);
        if (b == JIANT_B_REC)
            rect(x + 13, y + 5, 12, 4, led == 2 ? CLR(0xFF, 0x3B, 0x30) : led ? CLR(0x70, 0x22, 0x20) : CLR(0x30, 0x22, 0x22));
        else if (b == JIANT_B_PLAY && ((sh_led_btn >> 14) & 1u))
            rect(x + 13, y + 5, 12, 4, CLR(0x30, 0xE0, 0x60));          /* PLAY's green */
        else
            rect(x + 13, y + 5, 12, 4, led == 2 ? COL_LIT : led ? CLR(0x7A, 0x7C, 0x80) : CLR(0x2C, 0x2E, 0x34));
        if ((in_latched >> b) & 1u)
            rect(x + 2, y + BT_H - 5, BT_W - 6, 3, CLR(0xFF, 0x8A, 0x1C));
        label(x + (BT_W - 2) / 2.0f, y + 15, 0.42f, held ? CLR(0xFF, 0xFF, 0xFF) : COL_TXT, B_NAME[b]);
    }
    rect(ox + 7 * BT_W + 1, oy + BT_Y, 320 - 7 * BT_W - 2, BT_H, in_hold_mode ? CLR(0xFF, 0x8A, 0x1C) : COL_BTN);
    label(ox + 7 * BT_W + 20, oy + BT_Y + 13, 0.38f, in_hold_mode ? CLR(0x10, 0x10, 0x10) : COL_TXT, "HOLD");
    rect(ox + 7 * BT_W + 1, oy + BT_Y + BT_H + 1, 320 - 7 * BT_W - 2, BT_H, COL_BTN);
    label(ox + 7 * BT_W + 20, oy + BT_Y + BT_H + 14, 0.38f, COL_TXT, "SWAP");
    for (i = 0; i < 16; i++) {                         /* the 27 keys: white F3..G5, then black */
        int n = WHITE_NOTE[i], led = led_key(n);
        bool down = (in_touch_notes >> n) & 1u;
        u32 c = down ? CLR(0xB8, 0xBC, 0xC4) : led == 2 ? CLR(0xFF, 0xF1, 0xC8) : led ? CLR(0xE4, 0xE6, 0xEA) : COL_KEYW;
        rect(ox + i * WK_W + 1, oy + KB_Y, WK_W - 2, KB_H, c);
        if (led == 2)
            rect(ox + i * WK_W + 4, oy + KB_Y + KB_H - 9, WK_W - 8, 5, trk);
    }
    for (i = 0; i < 11; i++) {
        int n = BLACK_NOTE[i], led = led_key(n);
        bool down = (in_touch_notes >> n) & 1u;
        float cx = ox + (BLACK_AFTER[i] + 1) * WK_W;
        u32 c = down ? CLR(0x60, 0x64, 0x6C) : led == 2 ? CLR(0x8A, 0x74, 0x40) : COL_KEYB;
        rect(cx - 7, oy + KB_Y, 14, 58, c);
        if (led == 2)
            rect(cx - 4, oy + KB_Y + 49, 8, 4, trk);
        else if (led)
            rect(cx - 4, oy + KB_Y + 49, 8, 4, CLR(0x55, 0x58, 0x60));
    }
}

/* ================================================================ main */
int main(int argc, char **argv)
{
    C3D_RenderTarget *top, *bot;
    int quit_hold = 0;
    u64 last_sync = 0;
    (void)argc;
    (void)argv;

    osSetSpeedupEnable(true);
    gfxInitDefault();
    C3D_Init(C3D_DEFAULT_CMDBUF_SIZE);
    C2D_Init(4096);
    C2D_Prepare();
    top = C2D_CreateScreenTarget(GFX_TOP, GFX_LEFT);
    bot = C2D_CreateScreenTarget(GFX_BOTTOM, GFX_LEFT);
    tbuf = C2D_TextBufNew(2048);
    hidSetRepeatParameters(18, 4);
    irrstInit();                                       /* the C-stick (New 3DS / 2DS XL) */

    COL_BG = CLR(0x1E, 0x1F, 0x22);
    COL_PANEL = CLR(0x24, 0x25, 0x29);
    COL_KEYW = CLR(0xF4, 0xF4, 0xF2);
    COL_KEYB = CLR(0x1A, 0x1B, 0x1E);
    COL_BTN = CLR(0x34, 0x36, 0x3C);
    COL_TXT = CLR(0xE8, 0xEA, 0xEE);
    COL_DIM = CLR(0x8A, 0x8E, 0x96);
    COL_LIT = CLR(0xFF, 0xFF, 0xFF);
    COL_TRK[0] = CLR(0x2F, 0x7B, 0xFF);
    COL_TRK[1] = CLR(0x22, 0xC5, 0x5E);
    COL_TRK[2] = CLR(0xFF, 0xC4, 0x1F);
    COL_TRK[3] = CLR(0xFF, 0x5E, 0x1A);
    COL_TRK[4] = CLR(0xC0, 0x5C, 0xFF);
    COL_TRK[5] = CLR(0x1F, 0xD6, 0xD6);

    C3D_TexInit(&lcd_tex, 256, 256, GPU_RGB565);
    C3D_TexSetFilter(&lcd_tex, GPU_NEAREST, GPU_NEAREST);
    lcd_sub.width = 240;
    lcd_sub.height = 240;
    lcd_sub.left = 0.0f;
    lcd_sub.top = 1.0f;
    lcd_sub.right = 240.0f / 256.0f;
    lcd_sub.bottom = 1.0f - 240.0f / 256.0f;
    lcd_img.tex = &lcd_tex;
    lcd_img.subtex = &lcd_sub;
    lcd_lin = (u16 *)linearAlloc(256 * 256 * 2);
    memset(lcd_lin, 0, 256 * 256 * 2);

    LightLock_Init(&scr_lock);
    LightLock_Init(&core_lock);
    flash_load();
    config_load();
    flash_synced = ~0u;                                /* (the first sync compares the image with the SD card's) */
    jiant_boot((uint32_t)osGetTime() | 1u, 0);          /* the splash plays in the first seconds of audio */
    audio_ok = audio_start();
    if (wifi_midi)
        wm_start("JIANT 3DS");

    while (aptMainLoop()) {
        u32 kDown, kHeld, kUp, kRep;
        u64 now;
        hidScanInput();
        kDown = hidKeysDown();
        kHeld = hidKeysHeld();
        kUp = hidKeysUp();
        kRep = hidKeysDownRepeat();
        now = osGetTime();

        if ((kHeld & KEY_SELECT) && (kHeld & KEY_START)) {   /* SELECT + START held 1 s: quit (saved first) */
            if (++quit_hold > 60)
                break;
        } else
            quit_hold = 0;

        input_touch(kDown, kHeld, kUp);
        input_phys(kDown, kHeld, kRep);
        input_commit();
        if (!audio_ok) {                                /* no DSP: the device still runs, silently, from here */
            static float l[735], r[735];
            LightLock_Lock(&core_lock);
            core_feed();
            jiant_render(l, r, 735);                    /* 1/60 s */
            core_out();
            LightLock_Unlock(&core_lock);
        }
        if (now - last_sync >= 1000) {                  /* the flash to the SD card, once a second at most */
            last_sync = now;
            flash_sync(false);
#ifdef J3_LOADLOG
            {
                FILE *lf = fopen(SD_DIR "/load.txt", "a");
                if (lf) {
                    fprintf(lf, "cpu %lu%% peak %lu%% shed %lu gov %d play %d underruns %lu peakL %.3f\n",
                            (unsigned long)jiant_cpu_percent(), (unsigned long)jiant_cpu_peak_percent(),
                            (unsigned long)jiant_voices_shed(), jiant_load_governed(), jiant_playing(),
                            (unsigned long)dbg_underruns, (double)dbg_peak);
                    fclose(lf);
                }
                if (!dbg_wav) {                          /* (armed once: the first 5 s of playing) */
                    dbg_wav = (s16 *)malloc(DBG_WAV_FRAMES * 4);
                    if (dbg_wav) dbg_wav_n = 0;
                }
                if (dbg_wav && dbg_wav_n >= DBG_WAV_FRAMES && !dbg_wav_saved) {
                    FILE *wf = fopen(SD_DIR "/out.raw", "wb");
                    dbg_wav_saved = 1;
                    if (wf) { fwrite(dbg_wav, 4, DBG_WAV_FRAMES, wf); fclose(wf); }
                }
            }
#endif
        }

        lcd_upload();
        C2D_TextBufClear(tbuf);
        C3D_FrameBegin(C3D_FRAME_SYNCDRAW);
        zc = 0.0f;
        C2D_TargetClear(top, COL_BG);
        C2D_SceneBegin(top);
        if (swapped)
            draw_panel(40, 0);
        else
            draw_display(400.0f);
        if (!audio_ok) {
            rect(80, 100, 240, 40, CLR(0x60, 0x10, 0x10));
            label(200, 104, 0.45f, COL_TXT, "No sound: dump the DSP firmware");
            label(200, 120, 0.4f, COL_TXT, "with DSP1 (sd:/3ds/dspfirm.cdc)");
        }
        if (wifi_midi && !swapped) {                    /* Wi-Fi MIDI: its state */
            char ws[80];
            if (wm_state() == WM_CONNECTED) snprintf(ws, sizeof ws, "MIDI: %s", wm_peer());
            else if (wm_ip()[0]) snprintf(ws, sizeof ws, "MIDI %s", wm_ip());
            else snprintf(ws, sizeof ws, "MIDI %s", wm_state_text());
            label(200, 229, 0.3f, wm_state() == WM_CONNECTED ? COL_LIT : COL_DIM, ws);
        }
        zc = 0.0f;
        C2D_TargetClear(bot, COL_BG);
        C2D_SceneBegin(bot);
        if (swapped)
            draw_display(320.0f);
        else
            draw_panel(0, 0);
        C3D_FrameEnd(0);
    }

    if (audio_ok)
        audio_stop();
    jiant_autosave_now();                              /* the music as it is now, then the flash to the SD card */
    flash_sync(true);
    if (flash_file)
        fclose(flash_file);
    irrstExit();
    C2D_TextBufDelete(tbuf);
    C3D_TexDelete(&lcd_tex);
    linearFree(lcd_lin);
    C2D_Fini();
    C3D_Fini();
    wm_stop();
    gfxExit();
    return 0;
}
