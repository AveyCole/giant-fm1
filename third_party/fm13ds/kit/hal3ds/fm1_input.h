/* 3DS HAL: key/button/encoder matrix and LEDs, fed by the shell.
 *
 * As the reference SLOOP 3DS port: the shell commits what is held each frame
 * (fel_set_input -> fm1_3ds_feed) straight into fm1_in with its edges -- no
 * matrix scan, no debounce (a touch screen does not bounce). Knob detents
 * arrive through fm1_3ds_enc_add. LEDs: fm1_led_key() writes the real FM-1
 * LED matrix (fm1_led[], column x row bit), which is what the shell reads;
 * forks that write fm1_led[] directly (Hortator) light the same LEDs. */
#pragma once
#include <stdint.h>
#define FM1_NKEY 41u              /* ids: 0..13 buttons, 14..40 note keys */
#define FM1_NENC 7u
#define FM1_NCOL 11u
enum { FM1_BTN_OCT_DOWN = 0, FM1_BTN_OCT_UP = 1 };
/* key id at (row bit, column); rows 1..4 are the keys, as on the FM-1 */
static const int8_t FM1_KEYMAP[6][FM1_NCOL] = {
    {-1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1},
    { 5, 11,  4, 10,  3,  9,  2,  8, -1, -1, -1},
    {34, 35, 36, 37, 38, 40, 39, 13,  7,  6, 12},
    {23, 24, 25, 26, 27, 28, 29, 30, 31, 32, 33},
    { 0,  1, 15, 14, 17, 16, 19, 18, 20, 21, 22},
    {-1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1},
};
/* Upstream Felucca 1.x HAL names (Hortator and other 1.x forks use them). No
 * matrix scan here: raw[] stays 0, the encoder pin table is data only, the LED
 * column scan is a no-op. A fork that decodes its knobs from raw[] needs a
 * port patch to read fm1_enc_take() (see ports/hortator/port_patches.txt). */
static const uint8_t FM1_ENC[FM1_NENC][4] = {
    {0, 0, 1, 0}, {2, 0, 3, 0}, {8, 1, 9, 1}, {8, 0, 9, 0}, {6, 0, 7, 0}, {4, 0, 5, 0}, {0, 5, 1, 5},
};
#define FM1_DEB_PRESS 1u
#define FM1_DEB_RELEASE 1u
#define FM1_REST_FRAMES 900u
#define FM1_INPUT_LAT 0
static uint8_t fm1__tick_col;
static inline void fm1__led_lines(uint32_t rowmask) { (void)rowmask; }

static volatile struct {
    uint32_t notes;              /* bit n = note key n (0 = F3 .. 26 = G5) */
    uint32_t buttons;            /* bit i = matrix button i (0..13) */
    uint32_t pressed, released;  /* button edges since the last fm1_input_edges() */
    uint32_t notes_pressed;      /* note-key press edges since the last fm1_input_note_edges() */
    uint32_t virt, vtap, vack;   /* Felucca 2.2+ (Skiff): buttons held from MIDI REMOTE (virt), a tap toggles vtap */
    uint32_t vbtn, vkey, vktap, vkack;   /* (2.7) the web editor's panel: buttons / keys held, a key's tap */
    uint8_t raw[FM1_NCOL];       /* 1.x HAL: last scan frame; always 0 here */
    uint8_t enc_rest[FM1_NENC];  /* the detent state (always at rest here: the shell sends whole detents) */
    uint8_t cnt[FM1_NKEY];
    int16_t enc_steps[FM1_NENC];
    uint32_t note_t0[27];        /* Felucca 1.2+: the first scan that saw a key (latency stats; 0 here) */
    uint32_t btn_t0[14];         /* (ChoralRoot / CoralFlower) fm1_ticks() when button i went down */
    int8_t enc_dir[FM1_NENC];    /* Felucca 1.2+: the last detent's direction and its frame */
    uint32_t enc_dfr[FM1_NENC];
    uint32_t frames;
} fm1_in;
/* Felucca 1.2+: input / LED timing statistics (the console's `inp`); nothing measures them here */
#define FM1_GAP_BINS 8u
static struct {
    uint32_t last, gap_max, gap_hist[FM1_GAP_BINS];
    uint32_t on[FM1_NCOL], on_max[FM1_NCOL];
    uint32_t cost_sum, cost_max, ticks;
    uint32_t enc_moves[FM1_NENC], enc_lost[FM1_NENC];
    uint32_t press_n, press_sum, press_max;
    uint32_t kb_n, kb_sum, kb_max, dac_sum, dac_max;
    uint32_t dim_n, dim_sum;
} fm1_in_stat;
static volatile uint32_t fm1_remote_btn;
static uint8_t fm1_led[FM1_NCOL], fm1_led_dim[FM1_NCOL], fm1_led_bg[FM1_NCOL];
static volatile uint16_t fm1_led_bg_ns;
/* Felucca 1.1+/1.2: breathing and mid-level LEDs, the power-on sweep and the idle animation. The shell shows
 * fm1_led (lit) and fm1_led_dim (dim); breath and mid show as dim (fel_core.inc fel_led reads them with the dim ones). The
 * animations never run here: the UI owns the LEDs from the first frame. */
static uint8_t fm1_led_breath[FM1_NCOL], fm1_led_mid[FM1_NCOL];
/* (ChoralRoot / CoralFlower 0.17) two more levels, faint < dim < dim2 < lit: shown as dim as well */
static uint8_t fm1_led_faint[FM1_NCOL], fm1_led_dim2[FM1_NCOL];
static inline void fm1_led_dim_level(uint32_t lo) { (void)lo; }
static inline int fm1_led_anim_on(void) { return 0; }
static inline int fm1_led_idle_on(void) { return 0; }
static inline void fm1_led_idle_start(uint32_t glow) { (void)glow; }
static inline void fm1_led_anim_stop(void) {}

/* the shell's commit: what is held now, by matrix id; edges accumulate until the UI reads them */
static inline void fm1_3ds_feed(uint32_t buttons, uint32_t notes)
{
    uint32_t ob = fm1_in.buttons, on = fm1_in.notes, tap, ktap;
    buttons |= fm1_remote_btn | fm1_in.virt | fm1_in.vbtn;   /* (2.2+) MIDI REMOTE's and the editor's held buttons */
    notes |= fm1_in.vkey;
    tap = (fm1_in.vtap ^ fm1_in.vack) & ~buttons;           /* a tap shorter than a frame still lands: one press */
    fm1_in.vack = fm1_in.vtap;
    ktap = (fm1_in.vktap ^ fm1_in.vkack) & ~notes;
    fm1_in.vkack = fm1_in.vktap;
    {
        uint32_t i, down = (buttons & ~ob) | tap;
        for (i = 0; i < 14u; i++)
            if (down >> i & 1u) fm1_in.btn_t0[i] = fm1_ticks();
    }
    fm1_in.buttons = buttons;
    fm1_in.notes = notes;
    fm1_in.pressed |= (buttons & ~ob) | tap;
    fm1_in.released |= (ob & ~buttons) | tap;
    fm1_in.notes_pressed |= (notes & ~on) | ktap;
}
static inline void fm1_3ds_enc_add(uint32_t e, int32_t steps)
{
    if (e < FM1_NENC && steps) {
        fm1_in.enc_steps[e] += (int16_t)steps;
        fm1_in.enc_dir[e] = (int8_t)(steps > 0 ? 1 : -1);
        fm1_in.enc_dfr[e] = fm1_in.frames;
    }
}
static inline void fm1_input_init(void)
{
    uint32_t i;
    fm1_in.notes = fm1_in.buttons = 0;
    fm1_in.pressed = fm1_in.released = fm1_in.notes_pressed = 0;
    for (i = 0; i < FM1_NENC; i++) fm1_in.enc_steps[i] = 0;
    fm1_in.frames = 0;
}
static inline void fm1_input_tick(void) { fm1_in.frames++; }   /* (the shell commits input itself) */
static inline void fm1_input_scan(void) {}
static inline int32_t fm1_enc_take(uint32_t e)
{
    int32_t s = 0;
    if (e < FM1_NENC) { s = fm1_in.enc_steps[e]; fm1_in.enc_steps[e] = 0; }
    return s;
}
static inline uint32_t fm1_input_edges(uint32_t *released)
{
    uint32_t p = fm1_in.pressed;
    if (released) *released = fm1_in.released;
    fm1_in.pressed = fm1_in.released = 0;
    return p;
}
static inline uint32_t fm1_input_note_edges(void)
{
    uint32_t p = fm1_in.notes_pressed;
    fm1_in.notes_pressed = 0;
    return p;
}
static inline void fm1_led_key(uint32_t id, int on)
{
    uint32_t p, r;
    for (p = 0; p < FM1_NCOL; p++)
        for (r = 1; r < 5u; r++)
            if (FM1_KEYMAP[r][p] == (int8_t)id) {
                if (on) fm1_led[p] |= (uint8_t)(1u << r);
                else fm1_led[p] &= (uint8_t)~(1u << r);
            }
}
