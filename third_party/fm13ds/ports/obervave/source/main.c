/* SPDX-License-Identifier: GPL-3.0-only */
/* OberVave for 3DS: the 3DS side. Three threads:
 *   the app      OberVave's own main loop (obv_core.c: app_main), holding the device; in each platform_poll (j3_poll
 *                here, ~1 ms) it takes the panel's input, hands out the screen and the LEDs, and lets the device go
 *   the audio    an ISR block (app_audio) whenever the app lets go and the DSP wants more, resampled to the DSP's rate
 *   the UI       this file's main: the touch panel, the 3DS buttons, both screens, the SD card at the end */
#include <3ds.h>
#include "wifimidi.h"
#include <citro2d.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <sys/stat.h>

/* obv_core.c */
void j3_app_main(void);
void j3_audio(int32_t *blk);
uint32_t j3_half_frames(void);
void j3_keys(uint32_t mask);
void j3_button(uint32_t b, int down);
void j3_enc(uint32_t e, int32_t steps);
const uint16_t *j3_fb(void);
uint64_t j3_leds(void), j3_glow(void);
void *j3_store(uint32_t i, uint32_t *size);

#define SD_DIR      "sdmc:/3ds/obervave"
#define STORE_PATH  SD_DIR "/store.bin"
#define CONFIG_PATH SD_DIR "/controls.ini"
#define FS_IN 44100.0

/* the FM-1's buttons, by platform.c's BTN_* numbers */
enum { B_OCTDN, B_OCTUP, B_FX, B_SEL, B_ENV, B_LFO, B_EDIT, B_GLO, B_HOME, B_SAVE, B_ARP, B_SEQ, B_PLAY, B_REC, NB };
static const char *const B_NAME[NB] = {"OCT-", "OCT+", "FX", "SEL", "ENV", "LFO", "EDIT", "GLO", "HOME", "SAVE", "ARP",
                                       "SEQ", "PLAY", "REC"};
/* the encoders, by ENC_*: 0 SELECT 1 ALGORITHM 2-5 KNOB 1-4 6 PRESETS */
enum { K_SELECT, K_ALGO, K_PRESETS, K_K1, K_K2, K_K3, K_K4, K_MASTER, NKNOB };
static const int KNOB_ENC[NKNOB] = {0, 1, 6, 2, 3, 4, 5, -1};

/* ================================================================ between the threads */
static LightLock app_lock;                       /* the device: the app thread holds it but in j3_poll */
static LightLock scr_lock;
static uint16_t scr_copy[240 * 240];
static volatile uint32_t scr_seq;
static volatile uint64_t sh_leds, sh_glow;
static volatile uint32_t ui_keys, ui_btn_down, ui_btn_up;   /* the panel: keys held; button edges (bits BTN_*) */
static volatile int32_t ui_enc[7];
static volatile int32_t ui_master = 1023;          /* MASTER, 0..1023 (the device's curve: (k * k) >> 8, 1024 = unity) */
static volatile bool quit_req, app_parked;
static u64 t0;

/* ================================================================ the store on the SD card */
static uint32_t store_hash_now(void)
{
    uint32_t h = 2166136261u, i, k, n;
    for (k = 0; k < 3u; k++) {
        const uint8_t *p = (const uint8_t *)j3_store(k, &n);
        for (i = 0; i < n; i++) h = (h ^ p[i]) * 16777619u;
    }
    return h;
}
static uint32_t store_hash;

static void store_load(void)
{
    FILE *f;
    uint32_t k, n;
    mkdir("sdmc:/3ds", 0777);
    mkdir(SD_DIR, 0777);
    if ((f = fopen(STORE_PATH, "rb")) != NULL) {
        for (k = 0; k < 3u; k++) {
            void *p = j3_store(k, &n);
            if (fread(p, 1, n, f) != n) { memset(p, 0, n); }
        }
        fclose(f);
    }
    store_hash = store_hash_now();
}
static void store_save(void)                     /* (the app's own saves landed in host.c's RAM: to the SD card if changed) */
{
    FILE *f;
    uint32_t k, n, h = store_hash_now();
    if (h == store_hash || !(f = fopen(STORE_PATH, "wb")))
        return;
    for (k = 0; k < 3u; k++) {
        const void *p = j3_store(k, &n);
        fwrite(p, 1, n, f);
    }
    fclose(f);
    store_hash = h;
}

/* ================================================================ the app thread's turn (platform_poll) */
uint32_t j3_poll(void)
{
    static u64 last_scr, last_store;
    u64 now = osGetTime();
    uint32_t d = __atomic_exchange_n(&ui_btn_down, 0, __ATOMIC_ACQ_REL), u, b;
    int e;
    u = __atomic_exchange_n(&ui_btn_up, 0, __ATOMIC_ACQ_REL);
    for (b = 0; b < NB; b++) {                     /* (down first: a tap within one pass is still a tap) */
        if (d >> b & 1u) j3_button(b, 1);
        if (u >> b & 1u) j3_button(b, 0);
    }
    j3_keys(ui_keys);
    for (e = 0; e < 7; e++) {
        int32_t n = __atomic_exchange_n(&ui_enc[e], 0, __ATOMIC_ACQ_REL);
        if (n) j3_enc((uint32_t)e, n);
    }
    if (now - last_scr >= 16) {                    /* the screen and the LEDs for the UI thread, ~60 times a second */
        last_scr = now;
        LightLock_Lock(&scr_lock);
        memcpy(scr_copy, j3_fb(), sizeof scr_copy);
        scr_seq++;
        LightLock_Unlock(&scr_lock);
        sh_leds = j3_leds();
        sh_glow = j3_glow();
    }
    if (now - last_store >= 1000) {                /* what the app saved, to the SD card */
        last_store = now;
        store_save();
    }
    LightLock_Unlock(&app_lock);                    /* the audio's turn */
    if (quit_req) {                                 /* parked for good: the UI thread saves and exits */
        app_parked = true;
        threadExit(0);                              /* (ends: the UI thread joins and frees it, so the hub can start it again) */
    }
    svcSleepThread(1000000LL);
    LightLock_Lock(&app_lock);
    return (uint32_t)(osGetTime() - t0);
}

static void app_thread(void *arg)
{
    (void)arg;
    LightLock_Lock(&app_lock);
    j3_app_main();
}

/* ================================================================ audio: ISR blocks, resampled to the DSP's rate */
#define A_FRAMES 256
#define A_NBUF 5
#define DSP_RATE 32728.498f
#define RS_TAPS 16
#define RS_PH 256
#define RS_IN 2048
static ndspWaveBuf a_wbuf[A_NBUF];
static s16 *a_mem;
static LightEvent a_event;
static volatile bool a_run = true;
static Thread a_thread;
static bool audio_ok;
static float rs_h[RS_PH + 1][RS_TAPS];
static float rs_l[RS_IN], rs_r[RS_IN];
static int rs_n;
static double rs_pos = 7.0;

static void rs_init(void)                        /* 16-tap windowed sinc, 256 phases, cut at 14.5 kHz */
{
    const double fc = 14500.0 / FS_IN;
    int p, k;
    for (p = 0; p <= RS_PH; p++) {
        double frac = (double)p / RS_PH, sum = 0.0;
        for (k = 0; k < RS_TAPS; k++) {
            double t = (double)(k - 7) - frac, x = 2.0 * fc * t, s, w;
            s = fabs(t) < 1e-9 ? 2.0 * fc : sin(M_PI * x) / (M_PI * t);
            w = 0.42 + 0.5 * cos(M_PI * t / 8.5) + 0.08 * cos(2.0 * M_PI * t / 8.5);
            rs_h[p][k] = (float)(s * w);
            sum += s * w;
        }
        for (k = 0; k < RS_TAPS; k++)
            rs_h[p][k] = (float)(rs_h[p][k] / sum);
    }
    rs_n = 8;
}

static void a_input(int need)                    /* ISR blocks until the resampler has `need` input frames */
{
    static int32_t blk[2 * 256];
    uint32_t hf = j3_half_frames(), i;
    while (rs_n < need && rs_n + (int)hf <= RS_IN) {
        int32_t m = ui_master > 1023 ? 1024 : ui_master, g = (m * m) >> 8;   /* (platform.c's MASTER curve, Q12) */
        LightLock_Lock(&app_lock);
        j3_audio(blk);
        LightLock_Unlock(&app_lock);
        for (i = 0; i < hf; i++) {
            int32_t l = (blk[2 * i] * g) >> 12, r = (blk[2 * i + 1] * g) >> 12;
            l = l > 32767 ? 32767 : l < -32767 ? -32767 : l;
            r = r > 32767 ? 32767 : r < -32767 ? -32767 : r;
            rs_l[rs_n] = (float)l;
            rs_r[rs_n] = (float)r;
            rs_n++;
        }
    }
}

static void a_render(s16 *out, int frames)
{
    const double step = FS_IN / (double)DSP_RATE;
    int i, k;
    a_input((int)(rs_pos + frames * step) + RS_TAPS);
    for (i = 0; i < frames; i++) {
        int ip = (int)rs_pos, ph = (int)((rs_pos - ip) * RS_PH + 0.5);
        const float *h = rs_h[ph], *xl = rs_l + ip - 7, *xr = rs_r + ip - 7;
        float a = 0.0f, b = 0.0f;
        for (k = 0; k < RS_TAPS; k++) {
            a += xl[k] * h[k];
            b += xr[k] * h[k];
        }
        rs_pos += step;
        out[2 * i] = (s16)(a > 32767.0f ? 32767 : a < -32768.0f ? -32768 : (int)a);
        out[2 * i + 1] = (s16)(b > 32767.0f ? 32767 : b < -32768.0f ? -32768 : (int)b);
    }
    {
        int drop = (int)rs_pos - 7;
        if (drop > 0) {
            memmove(rs_l, rs_l + drop, (size_t)(rs_n - drop) * sizeof *rs_l);
            memmove(rs_r, rs_r + drop, (size_t)(rs_n - drop) * sizeof *rs_r);
            rs_n -= drop;
            rs_pos -= drop;
        }
    }
}

static void a_callback(void *d) { (void)d; LightEvent_Signal(&a_event); }

static void a_main(void *arg)
{
    (void)arg;
    while (a_run) {
        int i;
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

static bool audio_start(s32 prio)
{
    int i;
    float mix[12] = {1.0f, 1.0f};
    if (R_FAILED(ndspInit()))
        return false;
    rs_init();
    ndspSetOutputMode(NDSP_OUTPUT_STEREO);
    ndspChnReset(0);
    ndspChnSetInterp(0, NDSP_INTERP_NONE);         /* already at the DSP's rate: played as it is */
    ndspChnSetRate(0, DSP_RATE);
    ndspChnSetFormat(0, NDSP_FORMAT_STEREO_PCM16);
    ndspChnSetMix(0, mix);
    a_mem = (s16 *)linearAlloc(A_FRAMES * 4 * A_NBUF);
    memset(a_mem, 0, A_FRAMES * 4 * A_NBUF);
    memset(a_wbuf, 0, sizeof a_wbuf);
    for (i = 0; i < A_NBUF; i++) {
        a_wbuf[i].data_vaddr = a_mem + i * A_FRAMES * 2;
        a_wbuf[i].nsamples = A_FRAMES;
        DSP_FlushDataCache(a_wbuf[i].data_pcm16, A_FRAMES * 4);
        ndspChnWaveBufAdd(0, &a_wbuf[i]);
    }
    LightEvent_Init(&a_event, RESET_ONESHOT);
    ndspSetCallback(a_callback, NULL);
    a_thread = threadCreate(a_main, NULL, 32 * 1024, prio - 2, 2, false);   /* New 3DS: core 2 */
    if (!a_thread)
        a_thread = threadCreate(a_main, NULL, 32 * 1024, prio - 2, -2, false);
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
static const char *const KNOB_NAME[NKNOB] = {"SELECT", "ALGO", "PRESETS", "KNOB 1", "KNOB 2", "KNOB 3", "KNOB 4", "MASTER"};
static const int PANEL_ROW1[7] = {B_FX, B_SEL, B_ENV, B_LFO, B_EDIT, B_GLO, B_HOME};
static const int PANEL_ROW2[7] = {B_SAVE, B_ARP, B_SEQ, B_PLAY, B_REC, B_OCTDN, B_OCTUP};

static uint32_t in_touch_btn, in_phys_btn, in_latched, in_held_prev;   /* by BTN_* */
static uint32_t in_touch_notes;
static bool in_hold_mode;
static int in_knob_drag = -1, in_knob_acc, in_focus = K_K1;
static int in_touch_btn_id = -1;
static int in_last_y;
static float knob_angle[NKNOB];
static bool swapped, display_fit;
static bool wifi_midi = true;                           /* WIFI_MIDI = ON (the default) / OFF */

static void knob_turn(int k, int steps)
{
    if (k < 0 || k >= NKNOB || !steps)
        return;
    if (k == K_MASTER) {
        int m = ui_master + steps * 16;
        ui_master = m < 0 ? 0 : m > 1023 ? 1023 : m;
        return;
    }
    __atomic_fetch_add(&ui_enc[KNOB_ENC[k]], steps, __ATOMIC_ACQ_REL);
    knob_angle[k] += (float)steps * 0.35f;
}

enum { T_NONE, T_BTN, T_KNOB_UP, T_KNOB_DN, T_SWAP };
typedef struct { uint32_t key; const char *name; uint8_t type, arg; } binding_t;
static binding_t binds[] = {
    {KEY_A, "A", T_BTN, B_PLAY},        {KEY_B, "B", T_BTN, B_REC},
    {KEY_X, "X", T_BTN, B_HOME},        {KEY_Y, "Y", T_BTN, B_SAVE},
    {KEY_L, "L", T_BTN, B_SEQ},         {KEY_R, "R", T_BTN, B_FX},
    {KEY_ZL, "ZL", T_BTN, B_EDIT},      {KEY_ZR, "ZR", T_BTN, B_GLO},
    {KEY_DLEFT, "DLEFT", T_BTN, B_OCTDN}, {KEY_DRIGHT, "DRIGHT", T_BTN, B_OCTUP},
    {KEY_DUP, "DUP", T_KNOB_UP, K_SELECT}, {KEY_DDOWN, "DDOWN", T_KNOB_DN, K_SELECT},
    {KEY_START, "START", T_BTN, B_ARP}, {KEY_SELECT, "SELECT", T_SWAP, 0},
};
#define NBIND (sizeof binds / sizeof binds[0])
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
static const char *const KCFG[NKNOB] = {"SELECT", "ALGO", "PRESETS", "K1", "K2", "K3", "K4", "MASTER"};
static int knob_by_name(const char *s)
{
    int k;
    if (str_ieq(s, "FOCUS")) return NKNOB;
    if (str_ieq(s, "ALGORITHM")) return K_ALGO;
    for (k = 0; k < NKNOB; k++)
        if (str_ieq(s, KCFG[k])) return k;
    return -1;
}
static void parse_target(const char *v, uint8_t *type, uint8_t *arg)
{
    int b;
    char kn[16];
    size_t n = strlen(v);
    if (str_ieq(v, "NONE")) { *type = T_NONE; return; }
    if (str_ieq(v, "SWAP")) { *type = T_SWAP; return; }
    for (b = 0; b < NB; b++)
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
    FILE *f = fopen(CONFIG_PATH, "w");
    uint32_t i;
    if (!f) return;
    fputs("# OberVave for 3DS: physical controls. Edit and restart OberVave.\n"
          "# A 3DS button = an FM-1 button (held while you hold it):\n"
          "#   FX SEL ENV LFO EDIT GLO HOME SAVE ARP SEQ PLAY REC OCT- OCT+\n"
          "# or a knob click: SELECT+ SELECT- ALGO+ ALGO- PRESETS+ PRESETS- K1+ .. K4- MASTER+ MASTER-\n"
          "# or SWAP (display <-> panel), or NONE.\n", f);
    for (i = 0; i < NBIND; i++) {
        const binding_t *b = &binds[i];
        if (b->type == T_BTN) fprintf(f, "%s = %s\n", b->name, B_NAME[b->arg]);
        else if (b->type == T_KNOB_UP || b->type == T_KNOB_DN) fprintf(f, "%s = %s%c\n", b->name, KCFG[b->arg], b->type == T_KNOB_UP ? '+' : '-');
        else if (b->type == T_SWAP) fprintf(f, "%s = SWAP\n", b->name);
        else fprintf(f, "%s = NONE\n", b->name);
    }
    fputs("# Analog axes turn a knob: SELECT ALGO PRESETS K1..K4 MASTER, FOCUS (the last knob you touched), NONE\n"
          "CPAD_X = FOCUS\nCPAD_Y = NONE\nCSTICK_X = ALGO\nCSTICK_Y = PRESETS\n"
          "# The OberVave display: STRETCH fills the screen, FIT shows the FM-1's 240 x 240 pixels 1:1\n"
          "DISPLAY = STRETCH\n"
          "# Wi-Fi MIDI (RTP-MIDI): ON shows this 3DS in rtpMIDI / Audio MIDI Setup for MIDI in and out; OFF saves battery\n"
          "WIFI_MIDI = ON\n", f);
    fclose(f);
}
static void config_load(void)
{
    char line[96];
    FILE *f = fopen(CONFIG_PATH, "r");
    if (!f) { config_write_default(); return; }
    while (fgets(line, sizeof line, f)) {
        char *eq = strchr(line, '='), *k = line, *v, *e;
        uint32_t i;
        if (line[0] == '#' || !eq) continue;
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
            if (str_ieq(k, binds[i].name)) parse_target(v, &binds[i].type, &binds[i].arg);
    }
    fclose(f);
}

#define KN_Y 2
#define KN_W 40
#define BT_Y 62
#define BT_W 40
#define BT_H 37
#define KB_Y 141
#define KB_H 99
#define WK_W 20
static const int BLACK_AFTER[11] = {0, 1, 2, 4, 5, 7, 8, 9, 11, 12, 14};
static const uint8_t WHITE_NOTE[16] = {0, 2, 4, 6, 7, 9, 11, 12, 14, 16, 18, 19, 21, 23, 24, 26};
static const uint8_t BLACK_NOTE[11] = {1, 3, 5, 8, 10, 13, 15, 17, 20, 22, 25};

static int panel_key_at(int px, int py)
{
    int i, w;
    if (py < KB_Y) return -1;
    if (py < KB_Y + 58)
        for (i = 0; i < 11; i++) {
            int cx = (BLACK_AFTER[i] + 1) * WK_W;
            if (px >= cx - 7 && px < cx + 7) return BLACK_NOTE[i];
        }
    w = px / WK_W;
    w = w < 0 ? 0 : w > 15 ? 15 : w;
    return WHITE_NOTE[w];
}
static int panel_btn_at(int px, int py, int *hold)
{
    int c, r;
    *hold = 0;
    if (py < BT_Y || py >= BT_Y + 2 * BT_H + 1) return -1;
    if (px >= 7 * BT_W) { *hold = py < BT_Y + BT_H ? 1 : 2; return -1; }
    c = px / BT_W;
    r = (py - BT_Y) / (BT_H + 1);
    return r ? PANEL_ROW2[c] : PANEL_ROW1[c];
}

static void drag_turn(touchPosition tp)
{
    int pos = tp.py - tp.px, d = in_last_y - pos;
    in_last_y = pos;
    in_knob_acc += d;
    while (in_knob_acc >= 7) { knob_turn(in_knob_drag, 1); in_knob_acc -= 7; }
    while (in_knob_acc <= -7) { knob_turn(in_knob_drag, -1); in_knob_acc += 7; }
}

/* the display on the touch screen (swapped): the title band SELECT (left) / ALGORITHM (right), the four columns KNOB 1-4 */
static void display_touch(u32 kDown, touchPosition tp)
{
    int lx = display_fit ? tp.px - 40 : tp.px * 240 / 320, ly = tp.py;
    int col = lx < 0 ? 0 : lx >= 240 ? 3 : lx / 60;
    if (kDown & KEY_TOUCH) {
        in_knob_drag = ly < 20 ? (lx < 120 ? K_SELECT : K_ALGO) : K_K1 + col;
        if (in_knob_drag >= K_K1) in_focus = in_knob_drag;
        in_knob_acc = 0;
        in_last_y = tp.py - tp.px;
    }
    if (in_knob_drag >= 0) drag_turn(tp);
}

static void input_touch(u32 kDown, u32 kHeld, u32 kUp)
{
    touchPosition tp;
    if (kUp & KEY_TOUCH) {
        in_touch_btn = 0;
        in_touch_notes = 0;
        in_knob_drag = -1;
        in_touch_btn_id = -1;
        return;
    }
    if (!(kHeld & KEY_TOUCH)) return;
    hidTouchRead(&tp);
    if (swapped) { display_touch(kDown, tp); return; }
    if (kDown & KEY_TOUCH) {
        int hold;
        if (tp.py < BT_Y - 2) {
            in_knob_drag = tp.px / KN_W;
            if (in_knob_drag >= NKNOB) in_knob_drag = NKNOB - 1;
            if (in_knob_drag != K_MASTER) in_focus = in_knob_drag;
            in_knob_acc = 0;
            in_last_y = tp.py - tp.px;
            return;
        }
        if (tp.py < KB_Y - 2) {
            int b = panel_btn_at(tp.px, tp.py, &hold);
            if (hold == 1) { in_hold_mode = !in_hold_mode; if (!in_hold_mode) in_latched = 0; return; }
            if (hold == 2) { swapped = !swapped; return; }
            if (b < 0) return;
            if (in_hold_mode && b != B_PLAY && b != B_REC) { in_latched ^= 1u << b; return; }
            in_touch_btn_id = b;
            in_touch_btn = 1u << b;
            return;
        }
    }
    if (in_knob_drag >= 0) { drag_turn(tp); return; }
    if (in_touch_btn_id >= 0) return;
    {
        int k = panel_key_at(tp.px, tp.py);
        in_touch_notes = k >= 0 ? 1u << k : 0u;
    }
}

static void input_phys(u32 kDown, u32 kHeld, u32 kRep)
{
    uint32_t i;
    circlePosition cp, cs;
    in_phys_btn = 0;
    for (i = 0; i < NBIND; i++) {
        const binding_t *b = &binds[i];
        if (b->type == T_BTN && (kHeld & b->key)) in_phys_btn |= 1u << b->arg;
        else if ((b->type == T_KNOB_UP || b->type == T_KNOB_DN) && (kRep & b->key)) knob_turn(b->arg, b->type == T_KNOB_UP ? 1 : -1);
        else if (b->type == T_SWAP && (kDown & b->key)) swapped = !swapped;
    }
    hidCircleRead(&cp);
    hidCstickRead(&cs);
    {
        const int axv[4] = {cp.dx, cp.dy, cs.dx, cs.dy};
        const int axk[4] = {ax_cpad_x, ax_cpad_y, ax_cstick_x, ax_cstick_y};
        int a;
        for (a = 0; a < 4; a++) {
            int k = axk[a] == NKNOB ? in_focus : axk[a], v = axv[a], m = v < 0 ? -v : v;
            if (k < 0 || m < 40) { ax_acc[a] = 0; continue; }
            ax_acc[a] += (float)(m - 40) / 116.0f * 0.45f * (v < 0 ? -1.0f : 1.0f);
            while (ax_acc[a] >= 1.0f) { knob_turn(k, 1); ax_acc[a] -= 1.0f; }
            while (ax_acc[a] <= -1.0f) { knob_turn(k, -1); ax_acc[a] += 1.0f; }
        }
    }
}

static void input_commit(void)                   /* held buttons -> edges for the app thread */
{
    uint32_t held = in_touch_btn | in_phys_btn | in_latched, chg = held ^ in_held_prev;
    if (chg & held) __atomic_fetch_or(&ui_btn_down, chg & held, __ATOMIC_ACQ_REL);
    if (chg & ~held) __atomic_fetch_or(&ui_btn_up, chg & ~held, __ATOMIC_ACQ_REL);
    in_held_prev = held;
    ui_keys = in_touch_notes;
}

static int led_btn(int b)
{
    if ((sh_leds >> b) & 1u) return 2;
    if ((sh_glow >> b) & 1u) return 1;
    return 0;
}
static int led_key(int k)
{
    if ((sh_leds >> (14 + k)) & 1u) return 2;
    if ((sh_glow >> (14 + k)) & 1u) return 1;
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
static u32 COL_BG, COL_PANEL, COL_KEYW, COL_KEYB, COL_BTN, COL_TXT, COL_DIM, COL_LIT, COL_ACC;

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
    uint32_t y;
    if (scr_seq == lcd_seq_seen) return;
    LightLock_Lock(&scr_lock);
    lcd_seq_seen = scr_seq;
    for (y = 0; y < 240u; y++)
        memcpy(lcd_lin + y * 256u, scr_copy + y * 240u, 240 * 2);
    LightLock_Unlock(&scr_lock);
    GSPGPU_FlushDataCache(lcd_lin, 256 * 256 * 2);
    C3D_SyncDisplayTransfer((u32 *)lcd_lin, GX_BUFFER_DIM(256, 256), (u32 *)lcd_tex.data, GX_BUFFER_DIM(256, 256),
        GX_TRANSFER_FLIP_VERT(0) | GX_TRANSFER_OUT_TILED(1) | GX_TRANSFER_RAW_COPY(0) |
        GX_TRANSFER_IN_FORMAT(GX_TRANSFER_FMT_RGB565) | GX_TRANSFER_OUT_FORMAT(GX_TRANSFER_FMT_RGB565) |
        GX_TRANSFER_SCALING(GX_TRANSFER_SCALE_NO));
}

static void draw_display(float screen_w)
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
    if (k == K_MASTER) {
        for (i = 0; i <= 20; i++) {
            float t = -2.36f + 4.71f * i / 20.0f;
            u32 c = i * 1023 / 20 <= ui_master ? col : CLR(0x3A, 0x3C, 0x42);
            C2D_DrawCircleSolid(cx + sinf(t) * (r - 3), cy - cosf(t) * (r - 3), zn(), 1.4f, c);
        }
        a = -2.36f + 4.71f * ui_master / 1023.0f;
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
    rect(ox, oy, 320, 240, COL_PANEL);
    for (k = 0; k < NKNOB; k++) {
        float cx = ox + k * KN_W + KN_W / 2.0f;
        draw_knob(cx, oy + KN_Y + 22, k, k >= K_K1 && k <= K_K4 ? COL_ACC : COL_TXT);
        label(cx, oy + KN_Y + 41, 0.3f, k == in_focus ? COL_TXT : COL_DIM, KNOB_NAME[k]);
    }
    for (i = 0; i < 14; i++) {
        int r = i / 7, c = i % 7, b = r ? PANEL_ROW2[c] : PANEL_ROW1[c];
        float x = ox + c * BT_W + 1, y = oy + BT_Y + r * (BT_H + 1);
        uint32_t held = ((in_touch_btn | in_phys_btn | in_latched) >> b) & 1u;
        int led = led_btn(b);
        rect(x, y, BT_W - 2, BT_H, held ? CLR(0x5A, 0x5E, 0x68) : COL_BTN);
        if (b == B_REC)
            rect(x + 13, y + 5, 12, 4, led == 2 ? CLR(0xFF, 0x3B, 0x30) : led ? CLR(0x70, 0x22, 0x20) : CLR(0x30, 0x22, 0x22));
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
    for (i = 0; i < 16; i++) {
        int n = WHITE_NOTE[i], led = led_key(n);
        bool down = (in_touch_notes >> n) & 1u;
        u32 c = down ? CLR(0xB8, 0xBC, 0xC4) : led == 2 ? CLR(0xFF, 0xF1, 0xC8) : led ? CLR(0xE4, 0xE6, 0xEA) : COL_KEYW;
        rect(ox + i * WK_W + 1, oy + KB_Y, WK_W - 2, KB_H, c);
        if (led == 2) rect(ox + i * WK_W + 4, oy + KB_Y + KB_H - 9, WK_W - 8, 5, COL_ACC);
    }
    for (i = 0; i < 11; i++) {
        int n = BLACK_NOTE[i], led = led_key(n);
        bool down = (in_touch_notes >> n) & 1u;
        float cx = ox + (BLACK_AFTER[i] + 1) * WK_W;
        rect(cx - 7, oy + KB_Y, 14, 58, down ? CLR(0x60, 0x64, 0x6C) : led == 2 ? CLR(0x8A, 0x74, 0x40) : COL_KEYB);
        if (led == 2) rect(cx - 4, oy + KB_Y + 49, 8, 4, COL_ACC);
        else if (led) rect(cx - 4, oy + KB_Y + 49, 8, 4, CLR(0x55, 0x58, 0x60));
    }
}

/* ================================================================ main: the UI thread */
int main(int argc, char **argv)
{
    C3D_RenderTarget *top, *bot;
    int quit_hold = 0;
    s32 prio = 0x30;
    Thread app;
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
    irrstInit();

    COL_BG = CLR(0x12, 0x16, 0x22);                /* OberVave's blue-black */
    COL_PANEL = CLR(0x1C, 0x22, 0x30);
    COL_KEYW = CLR(0xF4, 0xF4, 0xF2);
    COL_KEYB = CLR(0x1A, 0x1B, 0x1E);
    COL_BTN = CLR(0x2C, 0x34, 0x46);
    COL_TXT = CLR(0xE8, 0xEC, 0xF4);
    COL_DIM = CLR(0x8A, 0x94, 0xA8);
    COL_LIT = CLR(0xFF, 0xFF, 0xFF);
    COL_ACC = CLR(0x5A, 0xA8, 0xFF);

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

    LightLock_Init(&app_lock);
    LightLock_Init(&scr_lock);
    store_load();
    config_load();
    t0 = osGetTime();
    svcGetThreadPriority(&prio, CUR_THREAD_HANDLE);
    /* the app below the UI (which mostly waits for the screen), the audio above both */
    app = threadCreate(app_thread, NULL, 256 * 1024, prio + 1, -2, false);
    audio_ok = audio_start(prio);
    if (wifi_midi)
        wm_start("OberVave 3DS");

    while (aptMainLoop()) {
        u32 kDown, kHeld, kUp, kRep;
        hidScanInput();
        kDown = hidKeysDown();
        kHeld = hidKeysHeld();
        kUp = hidKeysUp();
        kRep = hidKeysDownRepeat();
        if ((kHeld & KEY_SELECT) && (kHeld & KEY_START)) {   /* SELECT + START held 1 s: quit (saved first) */
            if (++quit_hold > 60) break;
        } else
            quit_hold = 0;
        input_touch(kDown, kHeld, kUp);
        input_phys(kDown, kHeld, kRep);
        input_commit();

        lcd_upload();
        C2D_TextBufClear(tbuf);
        C3D_FrameBegin(C3D_FRAME_SYNCDRAW);
        zc = 0.0f;
        C2D_TargetClear(top, COL_BG);
        C2D_SceneBegin(top);
        if (swapped) draw_panel(40, 0);
        else draw_display(400.0f);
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
        if (swapped) draw_display(320.0f);
        else draw_panel(0, 0);
        C3D_FrameEnd(0);
    }

    quit_req = true;                               /* the app parks at its next poll, without the device */
    while (app && !app_parked) svcSleepThread(1000000LL);
    if (app) { threadJoin(app, U64_MAX); threadFree(app); app = NULL; }
    if (audio_ok) audio_stop();
    store_save();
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
