/* felucca-3ds-kit: the 3DS shell shared by every Felucca-based port.
 *
 * This is the reference SLOOP 3DS frontend (Sloop3DS/source/frontend.inc),
 * generalised: the same display (the firmware's 240 x 240 LCD stretched over
 * the top screen, or 1:1), the same touch panel (8 knobs, 14 buttons with
 * their LEDs, HOLD, SWAP, the 27 keys), the same 3DS button map and
 * controls.ini, the same audio thread (NDSP at the firmware's FS, above the
 * UI on the same core, under the render lock) and the same quit-and-save.
 * It reaches the firmware only through fel_api.h, so one shell serves every
 * fork; per-port strings come from the Makefile:
 *   FEL_TITLE   e.g. "SLOOP 2.8.5"     FEL_SD_DIR  e.g. "sdmc:/3ds/sloop"
 *
 * SPDX-License-Identifier: GPL-3.0-only
 * Derived from the SLOOP 3DS port, GPL-3.0-only.
 */
#include <3ds.h>
#include <citro2d.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <stdbool.h>
#include <sys/stat.h>
#include "wifimidi.h"
#include "fel_api.h"

#ifndef FEL_TITLE
#define FEL_TITLE "FELUCCA"
#endif
#ifndef FEL_SD_DIR
#define FEL_SD_DIR "sdmc:/3ds/felucca-port"
#endif
#define CONFIG_PATH FEL_SD_DIR "/controls.ini"

void fel_trace(const char *msg)
{
    FILE *f = fopen(FEL_SD_DIR "/boot.log", "a");
    if (f) { fprintf(f, "%s\n", msg); fclose(f); }
}

static uint16_t swap16(uint16_t v) { return (uint16_t)((v >> 8) | (v << 8)); }

/* ================================================================ audio: the ALNK0 interrupt as a thread */
#define A_FRAMES 256
#define A_NBUF 4
static ndspWaveBuf a_wbuf[A_NBUF];
static s16 *a_mem;
static LightEvent a_event;
static volatile bool a_run = true;
static Thread a_thread;
static bool audio_ok;

static void a_callback(void *d) { (void)d; LightEvent_Signal(&a_event); }

static void a_main(void *arg)
{
    u32 fpscr;                                          /* flush-to-zero, default NaN: no slow denormals */
    (void)arg;
    __asm__ volatile("vmrs %0, fpscr" : "=r"(fpscr));
    fpscr |= (1u << 24) | (1u << 25);
    __asm__ volatile("vmsr fpscr, %0" : : "r"(fpscr));
    while (a_run) {
        int i;
        for (i = 0; i < A_NBUF; i++) {
            if (a_wbuf[i].status == NDSP_WBUF_DONE) {
                fel_render_audio(a_wbuf[i].data_pcm16, A_FRAMES);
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
    ndspChnSetInterp(0, NDSP_INTERP_LINEAR);
    ndspChnSetRate(0, (float)fel_sample_rate());
    ndspChnSetFormat(0, NDSP_FORMAT_STEREO_PCM16);
    ndspChnSetMix(0, mix);
    a_mem = (s16 *)linearAlloc(A_FRAMES * 4 * A_NBUF);
    memset(a_mem, 0, A_FRAMES * 4 * A_NBUF);
    memset(a_wbuf, 0, sizeof a_wbuf);
    for (i = 0; i < A_NBUF; i++) {
        a_wbuf[i].data_vaddr = a_mem + i * A_FRAMES * 2;
        a_wbuf[i].nsamples = A_FRAMES;
        DSP_FlushDataCache(a_wbuf[i].data_pcm16, A_FRAMES * 4);
        ndspChnWaveBufAdd(0, &a_wbuf[i]);              /* silence first: the render starts on the first callback */
    }
    LightEvent_Init(&a_event, RESET_ONESHOT);
    ndspSetCallback(a_callback, NULL);
    svcGetThreadPriority(&prio, CUR_THREAD_HANDLE);
    /* the same core as the UI, above it: the render preempts the main loop as the FM-1's audio
     * interrupt does, and the firmware's IRQ-off sections (the render lock) hold it off */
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
static const char *const B_NAME[FB_N] = {"FX", "SEL", "ENV", "LFO", "EDIT", "GLO", "HOME", "SAVE",
                                         "ARP", "SEQ", "PLAY", "REC", "OCT-", "OCT+"};
static const char *const KNOB_NAME[FK_N] = {"SELECT", "ALGO", "PRESETS", "KNOB 1", "KNOB 2", "KNOB 3", "KNOB 4", "MASTER"};
static const int KNOB_ROLE[FK_N] = {FE_SELECT, FE_ALGO, FE_PRESET, FE_K1, FE_K2, FE_K3, FE_K4, -1};
static const int PANEL_ROW1[7] = {FB_FX, FB_SEL, FB_ENV, FB_LFO, FB_EDIT, FB_GLO, FB_HOME};
static const int PANEL_ROW2[7] = {FB_SAVE, FB_ARP, FB_SEQ, FB_PLAY, FB_REC, FB_OCTDN, FB_OCTUP};

static uint32_t in_touch_btn, in_phys_btn, in_latched;   /* by label (bit = FB_*) */
static uint32_t in_touch_notes, in_notes_down;
static bool in_hold_mode;                                /* HOLD: a tapped function button stays down */
static int in_knob_drag = -1, in_knob_acc, in_focus = FK_K1;
static int in_touch_key = -1, in_touch_btn_id = -1;
static int in_last_y;
static float knob_angle[FK_N];
static bool swapped;                                     /* SELECT: display on the bottom, panel on top */
static bool wifi_midi = true;                           /* WIFI_MIDI = ON (the default) / OFF */
static bool display_fit;                               /* DISPLAY = FIT: 1:1 pixels; STRETCH (default): fill the screen */
static int32_t port_master = 820;                        /* the MASTER pot, 0..1023 */

static void master_apply(void)
{
    fel_set_master((uint16_t)(((uint32_t)port_master * (uint32_t)port_master) >> 8));   /* as main.c reads the pot */
}

static void knob_turn(int k, int steps)
{
    if (k < 0 || k >= FK_N || !steps)
        return;
    if (k == FK_MASTER) {
        port_master += steps * 16;
        port_master = port_master < 0 ? 0 : port_master > 1023 ? 1023 : port_master;
        master_apply();
        return;
    }
    fel_enc_add(fel_enc_role(KNOB_ROLE[k]), steps * fel_enc_dir(KNOB_ROLE[k]));
    knob_angle[k] += (float)steps * 0.35f;
}

/* ---- config: <FEL_SD_DIR>/controls.ini (3DS control = FM-1 control) */
enum { T_NONE, T_BTN, T_KNOB_UP, T_KNOB_DN, T_SWAP };
typedef struct { uint32_t key; const char *name; uint8_t type, arg; } binding_t;
static binding_t binds[] = {
    {KEY_A, "A", T_BTN, FB_PLAY},        {KEY_B, "B", T_BTN, FB_REC},
    {KEY_X, "X", T_BTN, FB_HOME},        {KEY_Y, "Y", T_BTN, FB_SAVE},
    {KEY_L, "L", T_BTN, FB_SEQ},         {KEY_R, "R", T_BTN, FB_FX},
    {KEY_ZL, "ZL", T_BTN, FB_EDIT},      {KEY_ZR, "ZR", T_BTN, FB_GLO},
    {KEY_DLEFT, "DLEFT", T_BTN, FB_OCTDN}, {KEY_DRIGHT, "DRIGHT", T_BTN, FB_OCTUP},
    {KEY_DUP, "DUP", T_KNOB_UP, FK_SELECT}, {KEY_DDOWN, "DDOWN", T_KNOB_DN, FK_SELECT},
    {KEY_START, "START", T_BTN, FB_ARP}, {KEY_SELECT, "SELECT", T_SWAP, 0},
};
#define NBIND (sizeof binds / sizeof binds[0])
/* analog: which knob each axis turns (-1 none, FK_N = the focused knob: the last one touched) */
static int ax_cpad_x = FK_N, ax_cpad_y = -1, ax_cstick_x = FK_ALGO, ax_cstick_y = FK_PRESETS;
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
    static const char *const K[FK_N] = {"SELECT", "ALGO", "PRESETS", "K1", "K2", "K3", "K4", "MASTER"};
    int k;
    if (str_ieq(s, "FOCUS"))
        return FK_N;
    if (str_ieq(s, "ALGORITHM"))
        return FK_ALGO;
    for (k = 0; k < FK_N; k++)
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
    for (b = 0; b < FB_N; b++)
        if (str_ieq(v, B_NAME[b]) || (b == FB_SEL && str_ieq(v, "SCL"))) { *type = T_BTN; *arg = (uint8_t)b; return; }
    if (n > 1 && n < sizeof kn && (v[n - 1] == '+' || v[n - 1] == '-')) {
        int k;
        memcpy(kn, v, n - 1);
        kn[n - 1] = 0;
        k = knob_by_name(kn);
        if (k >= 0 && k < FK_N) { *type = v[n - 1] == '+' ? T_KNOB_UP : T_KNOB_DN; *arg = (uint8_t)k; }
    }
}
static void config_write_default(void)
{
    FILE *f = fopen(CONFIG_PATH, "w");
    uint32_t i;
    if (!f)
        return;
    fputs("# " FEL_TITLE " for 3DS: physical controls. Edit and restart.\n"
          "# A 3DS button = an FM-1 button (held while you hold it):\n"
          "#   FX SEL ENV LFO EDIT GLO HOME SAVE ARP SEQ PLAY REC OCT- OCT+\n"
          "# or a knob click: SELECT+ SELECT- ALGO+ ALGO- PRESETS+ PRESETS- K1+ .. K4- MASTER+ MASTER-\n"
          "# or SWAP (display <-> panel), or NONE.\n", f);
    for (i = 0; i < NBIND; i++) {
        const binding_t *b = &binds[i];
        if (b->type == T_BTN)
            fprintf(f, "%s = %s\n", b->name, B_NAME[b->arg]);
        else if (b->type == T_KNOB_UP || b->type == T_KNOB_DN)
            fprintf(f, "%s = %s%c\n", b->name, b->arg == FK_SELECT ? "SELECT" : "K1", b->type == T_KNOB_UP ? '+' : '-');
        else if (b->type == T_SWAP)
            fprintf(f, "%s = SWAP\n", b->name);
        else
            fprintf(f, "%s = NONE\n", b->name);
    }
    fputs("# Analog axes turn a knob: SELECT ALGO PRESETS K1..K4 MASTER, FOCUS (the last knob you touched), NONE\n"
          "CPAD_X = FOCUS\nCPAD_Y = NONE\nCSTICK_X = ALGO\nCSTICK_Y = PRESETS\n"
          "# The display: STRETCH fills the screen, FIT shows the FM-1's 240 x 240 pixels 1:1\n"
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
        *hold = py < BT_Y + BT_H ? 1 : 2;               /* HOLD / SWAP */
        return -1;
    }
    c = px / BT_W;
    r = (py - BT_Y) / (BT_H + 1);
    return r ? PANEL_ROW2[c] : PANEL_ROW1[c];
}

/* ---- the display as a touch screen (swapped): what the firmware shows works the control it belongs to */
static int dz_kind = FEL_DZ_NONE, dz_arg;

static void lcd_point(int px, int py, int *lx, int *ly)    /* bottom-screen touch -> LCD pixel */
{
    *lx = display_fit ? px - 40 : px * 240 / 320;
    *ly = py;
}

static void display_touch(u32 kDown, touchPosition tp)
{
    int lx, ly;
    lcd_point(tp.px, tp.py, &lx, &ly);
    if (kDown & KEY_TOUCH) {
        dz_kind = fel_display_zone(lx, ly, &dz_arg);
        in_last_y = tp.py - tp.px;
        in_knob_acc = 0;
        if (dz_kind == FEL_DZ_KNOB) {
            in_knob_drag = dz_arg;
            if (dz_arg >= FK_K1 && dz_arg <= FK_K4)
                in_focus = dz_arg;
        } else if (dz_kind == FEL_DZ_TRACK && dz_arg >= 0) {
            knob_turn(FK_ALGO, dz_arg - fel_sel_track());   /* ALGORITHM picks the track */
        }
    }
    switch (dz_kind) {
    case FEL_DZ_KNOB: {                                 /* drag up / right = clockwise */
        int pos = tp.py - tp.px, d = in_last_y - pos;
        in_last_y = pos;
        in_knob_acc += d;
        while (in_knob_acc >= 7) { knob_turn(dz_arg, 1); in_knob_acc -= 7; }
        while (in_knob_acc <= -7) { knob_turn(dz_arg, -1); in_knob_acc += 7; }
        break;
    }
    case FEL_DZ_KEY: {                                  /* held while touched; slide from tile to tile */
        int k = fel_display_key(lx, ly);
        in_touch_notes = k >= 0 ? 1u << k : 0u;
        break;
    }
    case FEL_DZ_BTN:
        in_touch_btn = 1u << dz_arg;                    /* a tap: down now, up when the finger lifts */
        break;
    default:
        break;
    }
}

static void input_touch(u32 kDown, u32 kHeld, u32 kUp)
{
    touchPosition tp;
    if (kUp & KEY_TOUCH) {
        dz_kind = FEL_DZ_NONE;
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
    if (swapped) {
        display_touch(kDown, tp);
        return;
    }
    if (kDown & KEY_TOUCH) {
        int hold;
        if (tp.py < BT_Y - 2) {                         /* a knob: drag up / right to turn it clockwise */
            in_knob_drag = tp.px / KN_W;
            if (in_knob_drag >= FK_N)
                in_knob_drag = FK_N - 1;
            if (in_knob_drag != FK_MASTER)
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
            if (in_hold_mode && b != FB_PLAY && b != FB_REC) {
                in_latched ^= 1u << b;                  /* HOLD: stays down until tapped again */
                return;
            }
            in_touch_btn_id = b;
            in_touch_btn = 1u << b;
            return;
        }
    }
    if (in_knob_drag >= 0) {                            /* turning */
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
        int k = panel_key_at(tp.px, tp.py);             /* the keys: slide from key to key */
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
            int k = axk[a] == FK_N ? in_focus : axk[a], v = axv[a], m = v < 0 ? -v : v;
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

/* everything held, by label -> the matrix bits the firmware reads */
static void input_commit(void)
{
    uint32_t labels = in_touch_btn | in_phys_btn | in_latched, buttons = 0, b;
    for (b = 0; b < FB_N; b++)
        if (labels & (1u << b)) {
            int id = fel_panel_btn((int)b);
            if (id >= 0 && id < 32) buttons |= 1u << id;
        }
    in_notes_down = in_touch_notes;
    fel_set_input(buttons, in_touch_notes);
}

/* ================================================================ drawing */
static C2D_TextBuf tbuf;
static C3D_Tex lcd_tex;
static C2D_Image lcd_img;
static Tex3DS_SubTexture lcd_sub;
static u16 *lcd_lin;
static float zc;
#define CLR(r, g, b) C2D_Color32(r, g, b, 0xFF)
static u32 COL_BG, COL_PANEL, COL_KEYW, COL_KEYB, COL_BTN, COL_TXT, COL_DIM, COL_LIT;
static u32 COL_TRK[4];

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
    const uint16_t *fb = fel_display_fb();
    uint32_t x, y;
    if (!fel_display_take_dirty())
        return;
    for (y = 0; y < 240u; y++)
        for (x = 0; x < 240u; x++)
            lcd_lin[y * 256u + x] = swap16(fb[y * 240u + x]);   /* wire order -> RGB565 */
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
    bool active = in_knob_drag == k || (k == in_focus && k != FK_MASTER);
    C2D_DrawCircleSolid(cx, cy, zn(), r + 2, active ? COL_TXT : CLR(0x3A, 0x3C, 0x42));
    C2D_DrawCircleSolid(cx, cy, zn(), r, CLR(0x16, 0x17, 0x1A));
    if (k == FK_MASTER) {                               /* a pot: its travel */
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
    u32 trk = COL_TRK[fel_track_color() & 3];
    rect(ox, oy, 320, 240, COL_PANEL);
    for (k = 0; k < FK_N; k++) {                        /* knobs */
        float cx = ox + k * KN_W + KN_W / 2.0f;
        u32 col = k >= FK_K1 && k <= FK_K4 ? COL_TRK[k - FK_K1] : COL_TXT;
        draw_knob(cx, oy + KN_Y + 22, k, col);
        label(cx, oy + KN_Y + 41, 0.3f, k == in_focus ? COL_TXT : COL_DIM, KNOB_NAME[k]);
    }
    for (i = 0; i < 14; i++) {                          /* buttons, with their LEDs */
        int r = i / 7, c = i % 7, b = r ? PANEL_ROW2[c] : PANEL_ROW1[c];
        float x = ox + c * BT_W + 1, y = oy + BT_Y + r * (BT_H + 1);
        uint32_t held = ((in_touch_btn | in_phys_btn | in_latched) >> b) & 1u;
        int led = fel_led(fel_panel_btn(b));
        u32 face = held ? CLR(0x5A, 0x5E, 0x68) : COL_BTN;
        rect(x, y, BT_W - 2, BT_H, face);
        if (b == FB_REC)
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
    for (i = 0; i < 16; i++) {                          /* the 27 keys: white F3..G5, then black */
        int n = WHITE_NOTE[i], led = fel_led(14 + n);
        bool down = (in_notes_down >> n) & 1u;
        u32 c = down ? CLR(0xB8, 0xBC, 0xC4) : led == 2 ? CLR(0xFF, 0xF1, 0xC8) : led ? CLR(0xE4, 0xE6, 0xEA) : COL_KEYW;
        rect(ox + i * WK_W + 1, oy + KB_Y, WK_W - 2, KB_H, c);
        if (led == 2)
            rect(ox + i * WK_W + 4, oy + KB_Y + KB_H - 9, WK_W - 8, 5, trk);
    }
    for (i = 0; i < 11; i++) {
        int n = BLACK_NOTE[i], led = fel_led(14 + n);
        bool down = (in_notes_down >> n) & 1u;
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
    u64 swap_t = 0;
    int quit_hold = 0;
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
    ptmuInit();

    COL_BG = CLR(0x1E, 0x1F, 0x22);
    COL_PANEL = CLR(0x24, 0x25, 0x29);
    COL_KEYW = CLR(0xF4, 0xF4, 0xF2);
    COL_KEYB = CLR(0x1A, 0x1B, 0x1E);
    COL_BTN = CLR(0x34, 0x36, 0x3C);
    COL_TXT = CLR(0xE8, 0xEA, 0xEE);
    COL_DIM = CLR(0x8A, 0x8E, 0x96);
    COL_LIT = CLR(0xFF, 0xFF, 0xFF);
    COL_TRK[0] = CLR(0x2F, 0x7B, 0xFF);                /* SLOOP's track colours: blue, green, yellow, orange */
    COL_TRK[1] = CLR(0x22, 0xC5, 0x5E);
    COL_TRK[2] = CLR(0xFF, 0xC4, 0x1F);
    COL_TRK[3] = CLR(0xFF, 0x5E, 0x1A);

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

    fel_init();                                        /* the fork's power-on (its fm1_main order) */
    config_load();
    master_apply();
    audio_ok = audio_start();
    if (wifi_midi)
        wm_start(FEL_TITLE " 3DS");

    while (aptMainLoop() && !fel_quit_req) {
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

        if (now >= swap_t) {                            /* (after the logo) */
            input_touch(kDown, kHeld, kUp);
            input_phys(kDown, kHeld, kRep);
            input_commit();
            {
                u8 lvl = 0;
                if (R_SUCCEEDED(PTMU_GetBatteryLevel(&lvl)))
                    fel_set_batt(lvl >= 4 ? 600 : lvl == 3 ? 575 : lvl == 2 ? 545 : 520);
            }
            fel_frame();
            fel_flash_sync();
        } else if (!swap_t) {
            swap_t = now + 900;                         /* the logo stays a moment (main.c) */
        }
        if (swap_t && now >= swap_t && swap_t != 1) {
            fel_splash_done();
            swap_t = 1;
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
        if (wifi_midi && !swapped) {                    /* Wi-Fi MIDI: its state, in the display's margin */
            char s[80];
            if (wm_state() == WM_CONNECTED) snprintf(s, sizeof s, "MIDI: %s", wm_peer());
            else if (wm_ip()[0]) snprintf(s, sizeof s, "MIDI %s", wm_ip());
            else snprintf(s, sizeof s, "MIDI %s", wm_state_text());
            label(200, 229, 0.3f, wm_state() == WM_CONNECTED ? COL_LIT : COL_DIM, s);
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

    fel_save_now();
    fel_flash_sync();
    wm_stop();
    if (audio_ok)
        audio_stop();
    irrstExit();
    ptmuExit();
    C2D_TextBufDelete(tbuf);
    C3D_TexDelete(&lcd_tex);
    linearFree(lcd_lin);
    C2D_Fini();
    C3D_Fini();
    gfxExit();
    return 0;
}
