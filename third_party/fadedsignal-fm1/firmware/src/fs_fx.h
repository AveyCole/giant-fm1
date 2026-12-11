/* SPDX-License-Identifier: GPL-3.0-only */
/* Faded Signal for FM-1: the drop-in performance FX (the 3DS app's fx.c) in integers, on the master bus:
 *   buffer   STUTTER, TAPE STOP, REVERSE: from a capture of the mix (0.74 s, mono here: the FM-1's RAM)
 *   inserts  LOW PASS, HIGH PASS, RADIO, LO-FI, WARP, VINYL, GATE
 *   throws   DUB DELAY (its own line, 0.37 s), WASH (into the master's reverb: its tail and size): they ring on
 * Each has two values (x, y: 0..127). The main loop sets fx_on (bit i: held or latched) and fx_x / fx_y; the ISR fades
 * each in and out over 6 ms. Signals Q16. */
#pragma once

enum { FX_STUTTER, FX_TAPESTOP, FX_REVERSE, FX_LPF, FX_HPF, FX_RADIO, FX_LOFI, FX_WARP, FX_VINYL, FX_GATE, FX_DUB,
       FX_WASH, FX_N };
static const char *const FX_NAME[FX_N] = {"STUTTER", "TAPESTOP", "REVERSE", "LOWPASS", "HIGHPASS", "RADIO",
                                          "LO-FI", "WARP", "VINYL", "GATE", "DUB", "WASH"};
static const char *const FX_XL[FX_N] = {"DIV", "TIME", "LENGTH", "CUTOFF", "CUTOFF", "TUNE", "RATE", "DEPTH", "DUST",
                                        "RATE", "TIME", "TONE"};
static const char *const FX_YL[FX_N] = {"GATE", "FLOOR", "SPEED", "RESO", "RESO", "DRIVE", "BITS", "SPEED", "TONE",
                                        "DEPTH", "FEEDBK", "SIZE"};
static volatile uint16_t fx_on;                 /* bit i: FX i engaged */
static volatile uint8_t fx_x[FX_N] = {64, 51, 51, 44, 64, 64, 64, 64, 64, 64, 51, 64};
static volatile uint8_t fx_y[FX_N] = {127, 0, 64, 64, 51, 64, 64, 51, 51, 64, 76, 89};
static int32_t fx_mix[FX_N];                    /* Q16, faded */
static uint32_t fx_was;
static int32_t fx_wash, fx_wash_fb = 55706, fx_wash_damp = 22938;   /* WASH, read by the master's reverb */

#define CAP_N 32768u
#define DUB_N 16384u
#define WARP_N 2048u
static int16_t fx_cap[CAP_N] __attribute__((section(".pool")));   /* Q14 mono */
static int16_t fx_dub[DUB_N] __attribute__((section(".pool")));
static int16_t fx_wl[WARP_N] __attribute__((section(".pool")));
static int16_t fx_wr[WARP_N] __attribute__((section(".pool")));
static uint32_t cap_w, dub_w, wp_w;

static uint32_t beat_smp = 30068;
static uint32_t st_start, st_len = 4000, st_pos, st_gate_end;
static uint32_t ts_pos, ts_dec;
static int32_t ts_rate, ts_floor;
static uint32_t rv_start, rv_pos, rv_len = 16000, rv_speed;
typedef struct { int32_t ic1, ic2; } fx_svf_t;
typedef struct { int32_t a1, a2, a3, k; } fx_svfc_t;
static fx_svf_t lp_l, lp_r, hp_l, hp_r, bp_l, bp_r;
static fx_svfc_t c_lp, c_hp, c_bp;
static int32_t radio_drive, radio_g;
static int32_t lf_hl, lf_hr;
static uint32_t lf_cnt, lf_n, lf_sh;
static uint32_t wp_ph, wp_inc;
static int32_t wp_depth;
static int32_t vn_l, vn_r, vn_a, vn_crk, vn_amp;
static uint32_t vn_p, gt_ph, gt_inc;
static int32_t gt_env = ONE, gt_floor;
static uint32_t dub_t = 8000;
static int32_t dub_fb, dub_lp;

static fx_svfc_t fx_svfc(int32_t note_q8, int32_t k)   /* a note (Q8 semitones) -> the filter's coefficients */
{
    fx_svfc_t c;
    int32_t g, f;
    if (note_q8 < (15 << 8) + 128) note_q8 = (15 << 8) + 128;
    if (note_q8 > (139 << 8)) note_q8 = 139 << 8;
    f = note_q8 & 255;
    g = FS_SVF_G[note_q8 >> 8] + (((FS_SVF_G[(note_q8 >> 8) + 1] - FS_SVF_G[note_q8 >> 8]) * f) >> 8);
    c.k = k;
    c.a1 = (int32_t)((0x80000000u / (uint32_t)(ONE + mul16(g, g + k))) << 1);
    c.a2 = mul16(g, c.a1);
    c.a3 = mul16(g, c.a2);
    return c;
}
static void fx_svf(fx_svf_t *s, const fx_svfc_t *c, int32_t x, int32_t *lp, int32_t *bp)
{
    int32_t v3 = x - s->ic2, v1 = mul16(c->a1, s->ic1) + mul16(c->a2, v3);
    int32_t v2 = s->ic2 + mul16(c->a2, s->ic1) + mul16(c->a3, v3);
    s->ic1 = v1 + v1 - s->ic1;
    s->ic2 = v2 + v2 - s->ic2;
    *lp = v2; *bp = v1;
}
static uint32_t fx_isqrt(uint32_t v)
{
    uint32_t r = 0, b = 1u << 30;
    while (b > v) b >>= 2;
    while (b) { if (v >= r + b) { v -= r + b; r = (r >> 1) + b; } else r >>= 1; b >>= 2; }
    return r;
}
static uint32_t fx_pick(uint32_t v, uint32_t n) { uint32_t i = v * n / 128u; return i >= n ? n - 1u : i; }

static void fx_engage(uint32_t i)
{
    if (i == FX_STUTTER) { st_start = (cap_w - st_len) & (CAP_N - 1u); st_pos = 0; }
    else if (i == FX_TAPESTOP) { ts_pos = ((cap_w - 16u) & (CAP_N - 1u)) << 16; ts_rate = ONE; }
    else if (i == FX_REVERSE) { rv_start = cap_w; rv_pos = 0; }
    else if (i == FX_GATE) gt_ph = 0;
    else if (i == FX_WARP) wp_ph = 0;
}

/* once a block: the values into coefficients, the edges engaged */
static void fx_begin(uint32_t bpm)
{
    static const uint8_t STUT16[5] = {16, 8, 4, 2, 1}, REV16[4] = {8, 16, 32, 64}, DUB16[5] = {4, 8, 12, 16, 24};
    static const uint8_t GATE_C[4] = {1, 2, 4, 8};
    uint32_t i, on = fx_on, len;
    if (bpm < 30u) bpm = 30u;
    beat_smp = 2646000u / bpm;
    for (i = 0; i < FX_N; i++)
        if ((on >> i & 1u) && !(fx_was >> i & 1u)) fx_engage(i);
    fx_was = on;
    len = beat_smp * STUT16[fx_pick(fx_x[FX_STUTTER], 5)] / 16u;
    if (len > CAP_N - 64u) len = CAP_N - 64u;
    if (len < 64u) len = 64u;
    if (len != st_len) { st_len = len; st_pos %= st_len; }
    st_gate_end = (uint32_t)(((uint64_t)st_len * (uint32_t)(9830 + fx_y[FX_STUTTER] * 438)) >> 16);
    ts_dec = 65536u / (6615u + fx_x[FX_TAPESTOP] * 694u);
    ts_floor = fx_y[FX_TAPESTOP] * 258;
    rv_len = beat_smp * REV16[fx_pick(fx_x[FX_REVERSE], 4)] / 16u;
    if (rv_len > CAP_N - 4096u) rv_len = CAP_N - 4096u;
    if (rv_len < 256u) rv_len = 256u;
    rv_speed = 32768u + fx_y[FX_REVERSE] * 516u;
    c_lp = fx_svfc(8832 + fx_x[FX_LPF] * 194, 131072 - fx_y[FX_LPF] * 921);
    c_hp = fx_svfc(3968 + fx_x[FX_HPF] * 230, 131072 - fx_y[FX_HPF] * 921);
    c_bp = fx_svfc(15155 + fx_x[FX_RADIO] * 104, 61146);
    radio_drive = ONE + fx_y[FX_RADIO] * 4128;
    radio_g = (int32_t)((104858u * 256u) / (fx_isqrt((uint32_t)radio_drive << 8) >> 4));   /* 1.6 / sqrt(drive) */
    lf_n = fx_x[FX_LOFI] * 11u / 127u;
    lf_sh = 1u + fx_y[FX_LOFI] * 12u / 127u;
    wp_depth = (22 << 16) + fx_x[FX_WARP] * 273092;
    wp_inc = 29217u + fx_y[FX_WARP] * 5368u;
    vn_a = FS_VINYL_LP[fx_y[FX_VINYL]];
    vn_p = fx_x[FX_VINYL] * fx_x[FX_VINYL] * 90u / 16129u + 2u;
    vn_amp = 9830 + fx_x[FX_VINYL] * 180;
    gt_inc = (0xFFFFFFFFu / beat_smp) * GATE_C[fx_pick(fx_x[FX_GATE], 4)];   /* (32-bit: no 64-bit division here) */
    gt_floor = ONE - fx_y[FX_GATE] * 516;
    dub_t = beat_smp * DUB16[fx_pick(fx_x[FX_DUB], 5)] / 16u;
    if (dub_t > DUB_N - 2u) dub_t = DUB_N - 2u;
    if (dub_t < 64u) dub_t = 64u;
    dub_fb = 19661 + fx_y[FX_DUB] * 335;
    fx_wash_fb = 53740 + fx_y[FX_WASH] * 80;
    fx_wash_damp = 42598 - fx_x[FX_WASH] * 284;
}

/* a sample through them (after the tape's wow, before the clip) */
static void fx_tick(int32_t *pl, int32_t *pr)
{
    int32_t l = *pl, r = *pr, m, lp, bp;
    uint32_t i, on = fx_on, any = on;
    uint32_t st_freeze = (on >> FX_STUTTER & 1u) || fx_mix[FX_STUTTER] > 0;   /* (3.5.3) while STUTTER holds, freeze the capture: the live mix would overwrite the slice it is repeating */
    if (!st_freeze) fx_cap[cap_w] = sat16(((l + r) >> 1) >> 2);
    for (i = 0; i < FX_N; i++) {               /* the fades (6 ms) */
        if (on >> i & 1u) { if (fx_mix[i] < ONE) { fx_mix[i] += 248; if (fx_mix[i] > ONE) fx_mix[i] = ONE; } }
        else if (fx_mix[i] > 0) { fx_mix[i] -= 248; if (fx_mix[i] < 0) fx_mix[i] = 0; }
        if (fx_mix[i]) any |= 1u << i;
    }
    if ((m = fx_mix[FX_TAPESTOP]) > 0) {
        int32_t s, amp;
        ts_rate -= (int32_t)ts_dec;
        if (ts_rate < ts_floor) ts_rate = ts_floor;
        ts_pos += (uint32_t)ts_rate;
        s = (int32_t)fx_cap[(ts_pos >> 16) & (CAP_N - 1u)] << 2;
        amp = ts_rate < 16384 ? ts_rate * 4 : ONE;
        s = mul16(s, amp);
        l += mul16(s - l, m); r += mul16(s - r, m);
    }
    if ((m = fx_mix[FX_REVERSE]) > 0) {
        uint32_t p = rv_pos >> 16;
        int32_t s = (int32_t)fx_cap[(rv_start + 2u * CAP_N - 1u - p) & (CAP_N - 1u)] << 2, env = ONE;
        if (p < 132u) env = (int32_t)(p * 496u);
        if (rv_len - p < 132u) env = (int32_t)((rv_len - p) * 496u);
        s = mul16(s, env);
        l += mul16(s - l, m); r += mul16(s - r, m);
        rv_pos += rv_speed;
        if ((rv_pos >> 16) >= rv_len) rv_pos -= rv_len << 16;
    }
    if ((m = fx_mix[FX_STUTTER]) > 0) {
        int32_t s = (int32_t)fx_cap[(st_start + st_pos) & (CAP_N - 1u)] << 2, env = ONE;
        if (st_pos < 66u) env = (int32_t)(st_pos * 993u);
        if (st_pos + 88u > st_gate_end) env = st_pos >= st_gate_end ? 0 : mul16(env, (int32_t)((st_gate_end - st_pos) * 745u));
        if (st_len - st_pos < 66u) env = mul16(env, (int32_t)((st_len - st_pos) * 993u));
        s = mul16(s, env);
        l += mul16(s - l, m); r += mul16(s - r, m);
        if (++st_pos >= st_len) st_pos = 0;
    }
    fx_wl[wp_w] = sat16(l >> 2); fx_wr[wp_w] = sat16(r >> 2);
    if ((m = fx_mix[FX_WARP]) > 0) {
        uint32_t d, pos, k;
        int32_t f, wl, wr;
        wp_ph += wp_inc;
        d = (33u << 16) + (uint32_t)mul16(wp_depth, 32768 + fs_sin(wp_ph));
        pos = ((wp_w + WARP_N) << 16) - d;
        k = pos >> 16; f = (int32_t)(pos & 0xFFFFu);
        wl = ((int32_t)fx_wl[k & (WARP_N - 1u)] << 2) + mul16(((int32_t)fx_wl[(k + 1u) & (WARP_N - 1u)] - fx_wl[k & (WARP_N - 1u)]) << 2, f);
        wr = ((int32_t)fx_wr[k & (WARP_N - 1u)] << 2) + mul16(((int32_t)fx_wr[(k + 1u) & (WARP_N - 1u)] - fx_wr[k & (WARP_N - 1u)]) << 2, f);
        l += mul16(wl - l, m); r += mul16(wr - r, m);
    }
    wp_w = (wp_w + 1u) & (WARP_N - 1u);
    if ((m = fx_mix[FX_LPF]) > 0) {
        fx_svf(&lp_l, &c_lp, l, &lp, &bp); l += mul16(lp - l, m);
        fx_svf(&lp_r, &c_lp, r, &lp, &bp); r += mul16(lp - r, m);
    }
    if ((m = fx_mix[FX_HPF]) > 0) {
        int32_t hp;
        fx_svf(&hp_l, &c_hp, l, &lp, &bp); hp = l - mul16(c_hp.k, bp) - lp; l += mul16(hp - l, m);
        fx_svf(&hp_r, &c_hp, r, &lp, &bp); hp = r - mul16(c_hp.k, bp) - lp; r += mul16(hp - r, m);
    }
    if ((m = fx_mix[FX_RADIO]) > 0) {
        int32_t mono = (l + r) >> 1, bl, br;
        fx_svf(&bp_l, &c_bp, mul16(mono, 52429) + mul16(l, 13107), &lp, &bl);
        fx_svf(&bp_r, &c_bp, mul16(mono, 52429) + mul16(r, 13107), &lp, &br);
        l += mul16(mul16(fs_softclip(mul16(bl, radio_drive)), radio_g) - l, m);
        r += mul16(mul16(fs_softclip(mul16(br, radio_drive)), radio_g) - r, m);
    }
    if ((m = fx_mix[FX_LOFI]) > 0) {
        int32_t h = 1 << (lf_sh - 1u), mask = ~((1 << lf_sh) - 1);
        if (lf_cnt++ >= lf_n) { lf_cnt = 0; lf_hl = l; lf_hr = r; }
        l += mul16(((lf_hl + h) & mask) - l, m); r += mul16(((lf_hr + h) & mask) - r, m);
    }
    if ((m = fx_mix[FX_VINYL]) > 0) {
        int32_t hiss = mul16(fs_noise(), 262);
        vn_l += mul16(l - vn_l, vn_a); vn_r += mul16(r - vn_r, vn_a);
        if ((fs_xr() & 0xFFFFu) < vn_p) vn_crk = mul16(fs_noise(), vn_amp);
        l += mul16(vn_l + vn_crk + hiss - l, m); r += mul16(vn_r + vn_crk + hiss - r, m);
        vn_crk = mul16(vn_crk, 39623);
    }
    if ((m = fx_mix[FX_GATE]) > 0) {
        int32_t g;
        gt_ph += gt_inc;
        gt_env += mul16((gt_ph < 0x80000000u ? ONE : gt_floor) - gt_env, 1435);
        g = ONE + mul16(gt_env - ONE, m);
        l = mul16(l, g); r = mul16(r, g);
    }
    {   /* DUB: the send follows the key, the tail rings on */
        int32_t send = fx_mix[FX_DUB], rd = (int32_t)fx_dub[(dub_w - dub_t) & (DUB_N - 1u)] << 2;
        if (send || rd) {
            dub_lp += mul16(rd - dub_lp, 14942);
            fx_dub[dub_w] = sat16((mul16((l + r) >> 1, send) + fs_softclip(mul16(mul16(dub_lp, dub_fb), 68813))) >> 2);
            l += mul16(rd, 52429); r += mul16(rd, 52429);
        } else
            fx_dub[dub_w] = 0;
        dub_w = (dub_w + 1u) & (DUB_N - 1u);
    }
    fx_wash = fx_mix[FX_WASH];                  /* WASH: the master's reverb takes it (fs_audio) */
    if (fx_wash) { int32_t duck = ONE - mul16(fx_wash, 22938); l = mul16(l, duck); r = mul16(r, duck); }
    if (!st_freeze) cap_w = (cap_w + 1u) & (CAP_N - 1u);
    (void)any;
    *pl = l; *pr = r;
}
