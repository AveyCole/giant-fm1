/* SPDX-License-Identifier: GPL-3.0-only */
/* Faded Signal for FM-1: the sound. Faded Signal's synth (the 3DS app's synth.c) in integers, for a chip with no FPU:
 *
 *   voices   2 detuned saw/pulse oscillators (polyBLEP, WAVE morphs saw -> pulse, slow PWM), a triangle sub an octave
 *            down, analog slop and drift, a resonant state-variable lowpass (key tracked, its own envelope), an
 *            attack / decay / sustain / release envelope; 8 of them (the 3DS has 16)
 *   groove   the 3DS app's groovebox under PLAY (fs_groove.h): 4 drum machines and 6 kits, HEX and CHORD on the voices
 *   master   Juno-ish chorus, ping-pong tape echo on the tempo, a small Freeverb, AGE (sample hold, crush, cassette
 *            rolloff, hiss, crackle), tape wow and flutter (WOBBLE), the soft clip
 *
 * The same constants as the 3DS app, rescaled from its 32 kHz to 44.1 kHz. Signals are Q16 (65536 = 1.0) in int32,
 * products in int64 (multiplies only: no 64-bit division on this chip). Coefficients once per FS_CTL frames.
 * Runs in the audio ISR (fs_audio): no flash, no screen. The main loop talks to it through fs_on / fs_off (a ring)
 * and the fs_p parameters (one writer each side). */
#pragma once
#include "fs_tables.h"

#ifndef FS_NV
#define FS_NV 16u                               /* voices (8 until v2.8: the keys and HEX / CHORD / FM ran out); half on each core */
#endif
#define FS_NV_MIN 4u
#ifdef DINGHY_HOST
static uint32_t fs_steals;
#endif
static volatile uint32_t fs_vmax = FS_NV;       /* how many may sound now: the load's governor (app_audio) lowers it */
static volatile uint32_t fs_render_raw;         /* the last block's raw render %, for the note-on gate (app_audio sets it) */
static volatile uint8_t fs_load;                /* the render's load level: 0 light, 1 warm (>=79%), 2 hot (>88%) */
#define FS_CTL 16u                              /* frames per coefficient update */
#define ONE 65536                               /* Q16 */

/* the sound's parameters, 0..127 each (the 3DS app's 0..1, x127) */
enum { P_WAVE, P_DETUNE, P_CUTOFF, P_RESO, P_ENVAMT, P_ATTACK, P_RELEASE, P_WOBBLE, P_AGE, P_SPACE,
       P_SUB, P_CHORUS, P_SUS, P_DECAY, P_NPARAM };
static volatile uint8_t fs_p[P_NPARAM];
/* the oscillators' engine: 0 ANALOG (saw / pulse, triangle sub), 1 FM (a sine carrier and a sine modulator for each of
 * the two, WAVE the modulator's ratio, ENV the index's depth, the index following the envelope; a sine sub),
 * 2 DX (six operators, MSFA's DX7 core — retired, the presets are gone and the knob skips it),
 * 3 FM3 (three operators: one carrier, two modulators in parallel; WAVE the first modulator's ratio, the second an
 * octave above it, ENV the index), 4 CHIP (8-bit GBA: one square, WAVE the duty cycle — 12.5 / 25 / 50 / 75% — a square sub) */
#define FS_NENG 5u                               /* 2: DX, six operators (fs_dx.h); 3: FM3, three operators; 4: CHIP */
static volatile uint8_t fs_eng;                 /* the keys' sound's */
static const int32_t FS_FM_RATIO[12] = {        /* Q16: 0.5 1 1.5 2 2.5 3 3.5 4 5 6 7 9 */
    32768, 65536, 98304, 131072, 163840, 196608, 229376, 262144, 327680, 393216, 458752, 589824};
static const char *const FS_FM_RATIO_NAME[12] = {"0.5", "1", "1.5", "2", "2.5", "3", "3.5", "4", "5", "6", "7", "9"};
static volatile uint32_t fs_bpm = 88;           /* the echo's and the groove's tempo */
static volatile int32_t fs_level;               /* the output's level, Q15 (the screen) */
#define FS_SCOPE_N 256u
static int16_t fs_scope[FS_SCOPE_N];            /* the last output, every 4th frame (the screen) */
static volatile uint32_t fs_scope_w;

/* ---- the event ring: the main loop writes, the ISR reads */
typedef struct { uint8_t type, note; uint16_t id; } fs_ev_t;
enum { EV_ON = 1, EV_OFF, EV_ALL_OFF };
#define FS_EVN 64u
static fs_ev_t fs_evq[FS_EVN];
static volatile uint32_t fs_ev_w, fs_ev_r;
static void fs_push(uint8_t type, uint16_t id, uint8_t note)
{
    uint32_t w = fs_ev_w;
    if (w - fs_ev_r >= FS_EVN) return;          /* full: dropped */
    fs_evq[w % FS_EVN].type = type;
    fs_evq[w % FS_EVN].id = id;
    fs_evq[w % FS_EVN].note = note;
    fs_ev_w = w + 1u;
}
static void fs_on(uint16_t id, uint8_t note) { fs_push(EV_ON, id, note); }
static void fs_off(uint16_t id) { fs_push(EV_OFF, id, 0); }
static void fs_all_off(void) { fs_push(EV_ALL_OFF, 0, 0); }

/* ---- utilities */
static uint32_t fs_rng = 0x9E3779B9u;
static uint32_t fs_xr(void) { fs_rng ^= fs_rng << 13; fs_rng ^= fs_rng >> 17; fs_rng ^= fs_rng << 5; return fs_rng; }
static int32_t fs_noise(void) { return (int32_t)fs_xr() >> 15; }   /* -1..1, Q16 */

static int32_t fs_sin(uint32_t ph)              /* a cycle over 2^32 -> Q15 (Dinghy's refined parabola, ~0.1 %) */
{
    int32_t x = (int32_t)ph >> 16, ax = x < 0 ? -x : x, y, ay;
    y = (x * (32768 - ax)) >> 13;
    ay = y < 0 ? -y : y;
    y += ((((y * ay) >> 15) - y) * 7373) >> 15;
    return y > 32767 ? 32767 : y < -32767 ? -32767 : y;
}
static int32_t mul16(int32_t a, int32_t b) { return (int32_t)(((int64_t)a * b) >> 16); }

/* polyBLEP, Q16: t the phase, dt its step (both 0..65535) */
static int32_t fs_blep(int32_t t, int32_t dt)
{
    if (dt <= 0) return 0;
    if (t < dt) {
        int32_t x = (int32_t)(((uint32_t)t << 15) / (uint32_t)dt) << 1;    /* t / dt, Q16 */
        return x + x - mul16(x, x) - ONE;
    }
    if (t > ONE - dt) {
        int32_t x = -(int32_t)(((uint32_t)(ONE - t) << 15) / (uint32_t)dt << 1);   /* (t - 1) / dt, Q16 */
        return mul16(x, x) + x + x + ONE;
    }
    return 0;
}

/* ---- the voices */
typedef struct {
    uint8_t active, stage, note, bank;          /* bank: the sound it plays (0 the keys', 1 HEX's, 2 CHORD's) */
    uint16_t id;
    uint32_t start, ph1, ph2, ph3, ph4, ph5;    /* ph4, ph5: FM's modulators */
    int32_t env;                                /* Q28: 1.0 = 1 << 28 */
    int32_t ic1, ic2;                           /* the filter's state, Q16 */
    int32_t slop, drift, drift_t;               /* 1/4096 semitone */
    int32_t gl, gr;                             /* Q16 */
    int32_t amp, bright;                        /* the groove's notes: level (Q16), cutoff offset (Q8 semitones) */
    int32_t gate;                               /* samples to the release, -1 = held by a key */
    uint32_t atk_mul, rel_mul;                  /* Q16: the attack's and the release's time x */
    uint32_t rng;                               /* its own drift's dice (a voice may render on either core) */
    uint32_t glide_inc;                         /* (3.2) GLIDE: the pitch's step now, sliding to the note's */
    int32_t glide_step;                         /* ... a block's change in it (0: not gliding) */
} fs_voice_t;
static fs_voice_t fs_v[FS_NV];
static uint8_t fs_last_note[4] = {255, 255, 255, 255};   /* (3.2) GLIDE: the last note each sound played (255: none) */
#include "fs_dx.h"                              /* the DX engine (its voices' operators) */
static volatile int32_t fs_live_amp = 65536;    /* the keys' level (the mixer's LIVE), Q16 */
static volatile uint8_t fs_keys_glide;          /* (3.2) GLIDE: the keys' glide (GLOBAL, SEL, 4th knob; faded.c keeps it) */
static uint32_t fs_vcount;
static void fs_glide_start(fs_voice_t *v, uint32_t bank, uint8_t note);   /* (3.2) below, after the groove */
/* (3.2) per-track sends: the delay and reverb send buses, one per core (the voices and the drums add to them,
 * already scaled by their lane's send; the master sums the cores). The keys': from SPACE, as before. */
static int32_t fs_dsend[2][256], fs_rsend[2][256];
static int32_t fs_keys_dsend, fs_keys_rsend;

static const uint32_t FS_INC_C9[12] = {         /* MIDI 120..131 (C9..B9) at 44.1 kHz: f * 2^32 / 44100 (Dinghy's) */
    815363807u, 863847862u, 915214929u, 969636441u, 1027294024u, 1088380105u,
    1153098554u, 1221665363u, 1294309365u, 1371273005u, 1452813141u, 1539201906u};
static uint32_t fs_note_inc(uint32_t note) { return note > 131u ? FS_INC_C9[11] : FS_INC_C9[note % 12u] >> (10u - note / 12u); }

/* (3.7.1) the governor's cap holds the voices already sounding too, not just new ones: while more sound than
 * fs_vmax allows, the quietest of the extras (releasing tails first, then the groove's, keys held last) are
 * released and faded to a quarter each block, before the render, so a hot pattern sheds load before it overruns */
static void fs_enforce_cap(void)
{
    uint32_t i, n_on = 0, picked = 0, cap = fs_vmax;
    for (i = 0; i < FS_NV; i++) n_on += fs_v[i].active;
    while (n_on > cap) {
        uint32_t best = FS_NV, best_rank = 0;
        int32_t lo = 0x7FFFFFFF;
        for (i = 0; i < FS_NV; i++) {
            uint32_t rank;
            if (!fs_v[i].active || (picked >> i & 1u)) continue;
            rank = fs_v[i].stage == 2u ? 3u : fs_v[i].bank ? 2u : 1u;   /* tail, groove note, a held key */
            if (rank > best_rank || (rank == best_rank && fs_v[i].env < lo)) { best = i; best_rank = rank; lo = fs_v[i].env; }
        }
        if (best == FS_NV) break;
        picked |= 1u << best;
        fs_v[best].stage = 2; fs_v[best].id = 0xFFFFu; fs_v[best].env >>= 2;
        n_on--;
    }
}

/* fade the two quietest tails (releasing voices) fast, so a hot block sheds load instead of crackling */
static void fs_shed_tails(void)
{
    uint32_t i, b1 = FS_NV, b2 = FS_NV;
    int32_t lo1 = 0x7FFFFFFF, lo2 = 0x7FFFFFFF;
    for (i = 0; i < FS_NV; i++) {
        if (!fs_v[i].active || fs_v[i].stage != 2u) continue;
        if (fs_v[i].env < lo1) { lo2 = lo1; b2 = b1; lo1 = fs_v[i].env; b1 = i; }
        else if (fs_v[i].env < lo2) { lo2 = fs_v[i].env; b2 = i; }
    }
    if (b1 != FS_NV) fs_v[b1].env >>= 2;        /* a quarter of their level: they leave within a block or two */
    if (b2 != FS_NV) fs_v[b2].env >>= 2;
}

static fs_voice_t *fs_note_on(uint16_t id, uint8_t note, uint8_t bank)
{
    uint32_t i, best = FS_NV, old = 0xFFFFFFFFu, n_on = 0;
    int32_t lo = 0x7FFFFFFF;
    uint32_t cap = fs_vmax;                     /* the load gate: a hot last block caps new voices at 12, so they steal instead of adding */
    for (i = 0; i < FS_NV; i++) n_on += fs_v[i].active;
    if (fs_render_raw > 75u && cap > 12u) cap = 12u;
    if (n_on < cap)                             /* a free one: core 1's half first (8..15, then 0..7) */
        for (i = 0; i < FS_NV; i++) {
            /* (3.7.1) core 0 also renders the drums, the FX, the master and the USB tap; core 1 only voices, and sat
             * waiting while core 0 set the block's length. Its slots fill first now; one core: the order is moot */
            uint32_t k = (i + FS_NV / 2u) % FS_NV;
            if (!fs_v[k].active) { best = k; break; }
        }
    if (best == FS_NV)                          /* the quietest releasing voice */
        for (i = 0; i < FS_NV; i++) if (fs_v[i].stage == 2u && fs_v[i].env < lo) { lo = fs_v[i].env; best = i; }
    if (best == FS_NV)                          /* the oldest of the groove's: a note held on the keys is kept */
        for (i = 0; i < FS_NV; i++) if (fs_v[i].active && fs_v[i].bank && fs_v[i].start < old) { old = fs_v[i].start; best = i; }
    if (best == FS_NV)                          /* (only keys sounding) the oldest */
        for (i = 0; i < FS_NV; i++) if (fs_v[i].active && fs_v[i].start < old) { old = fs_v[i].start; best = i; }
    {
        fs_voice_t *v = &fs_v[best];
        int32_t pan;
#ifdef DINGHY_HOST
        if (v->active && v->stage != 2u) fs_steals++;   /* (the host's tests: a sounding note cut short) */
#endif
        if (!v->active) {
            v->env = 0; v->ic1 = v->ic2 = 0;
            v->rng = fs_xr(); v->ph1 = fs_xr(); v->ph2 = fs_xr(); v->ph3 = fs_xr(); v->ph4 = v->ph1; v->ph5 = v->ph2;
            v->drift = 0;
        }
        v->active = 1; v->id = id; v->stage = 0; v->note = note;
        v->start = ++fs_vcount;
        v->slop = (int32_t)(fs_xr() % 355u) - 177;   /* analog tuning slop, ~+-4 cents */
        v->drift_t = (int32_t)(fs_xr() % 213u) - 106;
        pan = (int32_t)((best & 1u) ? 19661 : -19661);   /* +-0.3, */
        pan = mul16(pan, 32768 + (int32_t)(fs_xr() >> 17));   /* x 0.5 .. 1 */
        v->gl = ONE - pan; v->gr = ONE + pan;
        v->amp = fs_live_amp; v->bright = 0; v->gate = -1; v->atk_mul = v->rel_mul = ONE; v->bank = bank;
        fs_glide_start(v, bank, note);            /* (3.2) GLIDE: from the sound's previous note */
        fs_dx_on(best, 0);                      /* (the DX engine's operators: from silence) */
        return v;
    }
}
/* a note from the groove (the ISR: engine.c's synth_seq_note): its level, length, pan, brightness and times */
static void fs_seq_release(uint16_t id)
{
    uint32_t i;
    for (i = 0; i < FS_NV; i++)
        if (fs_v[i].active && fs_v[i].id == id) { fs_v[i].stage = 2; fs_v[i].id = 0xFFFFu; }
}
static void fs_seq_note(uint16_t id, uint8_t note, int32_t amp, int32_t gate, int32_t pan, int32_t bright,
                        uint32_t atk_mul, uint32_t rel_mul, uint8_t bank)
{
    fs_voice_t *v;
    fs_seq_release(id);
    v = fs_note_on(id, note, bank);
    v->amp = amp; v->gate = gate; v->bright = bright; v->atk_mul = atk_mul; v->rel_mul = rel_mul;
    pan = pan < -62259 ? -62259 : pan > 62259 ? 62259 : pan;   /* +-0.95 */
    v->gl = ONE - pan; v->gr = ONE + pan;
}
static void fs_note_off(uint16_t id)
{
    uint32_t i;
    for (i = 0; i < FS_NV; i++)
        if (fs_v[i].active && fs_v[i].id == id && fs_v[i].stage != 2u) { fs_v[i].stage = 2; fs_v[i].id = 0xFFFFu; }
}
static int fs_quiet(void)
{
    uint32_t i;
    for (i = 0; i < FS_NV; i++) if (fs_v[i].active) return 0;
    return 1;
}

/* an envelope's rate: 2^30 / samples (~1 - exp(-1 / samples) for the times here) */
static int32_t fs_rate(uint32_t samples) { return samples < 2u ? (1 << 29) : (int32_t)((1u << 30) / samples); }

/* ---- the groove (fs_groove.h): its drums and its notes */
static int32_t dec24(int32_t e, int32_t m) { return (int32_t)(((int64_t)e * m) >> 24); }
#include "fs_groove.h"

/* (3.2) GLIDE: a new note slides from the previous note of the same sound. The voice starts at the old note's
 * pitch and its step moves to the new note's over the glide's blocks (the value is the blocks, 1..127). */
static uint32_t fs_glide_val(uint32_t bank)   /* the sound's glide (bank 0: the keys'; else the lane's) */
{
    return bank == 0u ? (uint32_t)fs_keys_glide : (uint32_t)fs_g.glide[bank - 1u];
}
static void fs_glide_start(fs_voice_t *v, uint32_t bank, uint8_t note)
{
    uint32_t g = fs_glide_val(bank), prev = fs_last_note[bank];
    v->glide_step = 0;
    fs_last_note[bank] = note;
    if (!g || prev >= 128u || prev == note) return;   /* off, no previous note, or the same note */
    {
        uint32_t from = fs_note_inc((uint8_t)prev), to = fs_note_inc(note);
        int32_t diff = (int32_t)to - (int32_t)from;
        if (!diff) return;
        v->glide_inc = from;
        v->glide_step = diff / (int32_t)g;
        if (!v->glide_step) v->glide_step = diff > 0 ? 1 : -1;
    }
}

/* ---- the master's buffers (in the pool: 336 KB there) */
#define CH_N 1024u
#define DLY_N 32768u
#define TAPE_N 2048u
static int32_t ch_buf[CH_N] __attribute__((section(".pool")));
static int16_t dly_l[DLY_N] __attribute__((section(".pool")));   /* Q14: the echo (2.0 = 32767) */
static int16_t dly_r[DLY_N] __attribute__((section(".pool")));
static int32_t tape_l[TAPE_N] __attribute__((section(".pool")));
static int32_t tape_r[TAPE_N] __attribute__((section(".pool")));
static const uint16_t COMB_LEN[4] = {1116, 1188, 1278, 1356};    /* Freeverb-lite, scaled to 44.1 kHz */
static const uint16_t AP_LEN[2] = {555, 441};
#define SPREAD 23u
#define COMB_MAX 1400u
#define AP_MAX 600u
static int16_t comb_l[4][COMB_MAX] __attribute__((section(".pool")));
static int16_t comb_r[4][COMB_MAX] __attribute__((section(".pool")));
static int16_t ap_l[2][AP_MAX] __attribute__((section(".pool")));
static int16_t ap_r[2][AP_MAX] __attribute__((section(".pool")));
static uint32_t comb_il[4], comb_ir[4], ap_il[2], ap_ir[2];
static int32_t comb_sl[4], comb_sr[4];
static uint32_t ch_w, ch_ph, d_w, t_w;
static int32_t dlp_l, dlp_r;
static int32_t hold_l, hold_r, a_l1, a_l2, a_r1, a_r2, crk;
static uint32_t hold_cnt, wow_ph, fl_ph, pwm_ph;
static int32_t t_drift, t_drift_t, prev_d = 413 << 16;   /* the tape's delay, Q16 samples */
static int32_t lvl;

static int16_t sat16(int32_t x) { return (int16_t)(x > 32767 ? 32767 : x < -32767 ? -32767 : x); }
static int32_t rv_fb = 55706, rv_damp = 22938;   /* feedback 0.85, damp 0.35 (WASH stretches them) */
static int32_t comb(int32_t in, int16_t *buf, uint32_t *idx, uint32_t len, int32_t *st)   /* Q14 in the buffer */
{
    int32_t out = buf[*idx];
    *st = mul16(out, ONE - rv_damp) + mul16(*st, rv_damp);
    buf[*idx] = sat16(in + mul16(*st, rv_fb));
    if (++*idx >= len) *idx = 0;
    return out;
}
static int32_t allpass(int32_t in, int16_t *buf, uint32_t *idx, uint32_t len)
{
    int32_t b = buf[*idx];
    buf[*idx] = sat16(in + (b >> 1));
    if (++*idx >= len) *idx = 0;
    return b - in;
}
static int32_t read_frac32(const int32_t *buf, uint32_t mask, uint32_t pos16)   /* pos in Q16 samples */
{
    uint32_t i = pos16 >> 16;
    int32_t a = buf[i & mask], b = buf[(i + 1u) & mask], f = (int32_t)(pos16 & 0xFFFFu);
    return a + mul16(b - a, f);
}
static int32_t fs_clip(int32_t x)                /* Q16 in -> Faded Signal's soft clip of 1.1 x, Q15 out */
{
    uint32_t u = (uint32_t)(x < 0 ? -x : x), i, f;
    int32_t y;
    u = u + u / 10u;                            /* x 1.1 */
    i = u / 768u;                               /* the table: 256 steps over 3.0 */
    if (i >= 256u) y = 32767;
    else { f = u % 768u; y = FS_CLIP[i] + (int32_t)(((FS_CLIP[i + 1u] - FS_CLIP[i]) * (int32_t)f) / 768); }
    return x < 0 ? -y : y;
}

#include "fs_fx.h"                              /* the drop-in FX (the FX page) */

/* ---- the voices: the four sounds a voice may play (0 the keys' (fs_p), 1 HEX's, 2 CHORD's, 3 the FM lane's), worked out
 * once a block; then voices lo..hi-1 into L R. Core 0 renders the first half, core 1 (when it runs) the second */
typedef struct { int32_t wave, sub, sus, a_c, r_c, d_c, k_q16, cut0, env_amt, ratio, fm_depth; uint32_t att_s, rel_s, det_q16, eng, fmamt, dxi; } fs_bank_t;
static fs_bank_t fs_bk[4];
static int32_t fs_vbend, fs_vpw;

/* (v2.9) the LFO (the LFO page): moves the keys' sound's cutoff, pitch, level, wave, reso or pan; a value a sub-block */
enum { LFO_CUT, LFO_PITCH, LFO_AMP, LFO_WAVE, LFO_RESO, LFO_PAN, LFO_NDEST };
enum { LS_SINE, LS_TRI, LS_SAW, LS_SQR, LS_SH, LFO_NSHAPE };
static const char *const LFO_DEST_NAME[LFO_NDEST] = {"CUTOFF", "PITCH", "LEVEL", "WAVE", "RESO", "PAN"};
static const char *const LFO_SHAPE_NAME[LFO_NSHAPE] = {"SINE", "TRI", "SAW", "SQUARE", "S+H"};
static volatile uint8_t fs_lfo_rate = 50, fs_lfo_depth, fs_lfo_dest, fs_lfo_shape;
static uint32_t lfo_ph;
static int32_t lfo_sh, fs_lfo_d;                 /* the S+H's value; the depth, Q15 */
static int32_t fs_lfo_v[256u / FS_CTL + 1u];    /* this block's, Q15 (-depth .. depth) */
static uint32_t fs_lfo_hz_x100(void)             /* 0.05 .. ~20 Hz, x 100 (the page) */
{
    return (uint32_t)(((uint64_t)5u * pitch_q16((int32_t)fs_lfo_rate * 3322)) >> 16);
}
static void lfo_block(uint32_t n)
{
    const uint32_t inc = (uint32_t)(((uint64_t)4870u * pitch_q16((int32_t)fs_lfo_rate * 3322)) >> 16) * FS_CTL;
    uint32_t c, nc = (n + FS_CTL - 1u) / FS_CTL;
    fs_lfo_d = fs_lfo_depth * 258;
    for (c = 0; c < nc; c++) {
        int32_t x, t = (int32_t)(lfo_ph >> 16) - 32768;
        uint32_t was = lfo_ph;
        switch (fs_lfo_shape) {
        case LS_TRI: x = (t < 0 ? -t : t) * 2 - 32768; break;
        case LS_SAW: x = t; break;
        case LS_SQR: x = lfo_ph < 0x80000000u ? 32767 : -32767; break;
        case LS_SH: x = lfo_sh; break;
        default: x = fs_sin(lfo_ph); break;
        }
        if (x > 32767) x = 32767;
        fs_lfo_v[c] = fs_lfo_depth ? (x * fs_lfo_d) >> 15 : 0;
        lfo_ph += inc;
        if (lfo_ph < was) lfo_sh = (int32_t)(fs_xr() & 0xFFFFu) - 32768;   /* (a new value each cycle) */
    }
}
static uint32_t fs_vn;
static int32_t syn1_l[256], syn1_r[256];        /* core 1's half */
static uint32_t vxr(fs_voice_t *v) { uint32_t r = v->rng ? v->rng : 0x2545F491u ^ (uint32_t)(uintptr_t)v; r ^= r << 13; r ^= r >> 17; r ^= r << 5; v->rng = r; return r; }
static void fs_voices(uint32_t lo, uint32_t hi, int32_t *syn_l, int32_t *syn_r, int32_t *dsend, int32_t *rsend)
{
    const fs_bank_t *bk = fs_bk;
    const int32_t bend = fs_vbend, pw = fs_vpw;
    const uint32_t n = fs_vn;
    uint32_t vi, b;
    int32_t dx_out[DX_N];                       /* (its own: either core) */
        for (vi = lo; vi < hi; vi++) {
            fs_voice_t *v = &fs_v[vi];
            uint32_t base_inc;
            int32_t a_cv, r_cv, gain;
            int32_t dsend_v, rsend_v;                /* (3.2) this voice's sends, this block */
            if (!v->active) continue;
            if (v->bank == 0u) { dsend_v = fs_keys_dsend; rsend_v = fs_keys_rsend; }   /* the keys: SPACE */
            else {
                uint32_t lane = M_HEX + v->bank - 1u;
                dsend_v = mul16((int32_t)fs_g.send_d[lane] * 516, 36045);
                rsend_v = (int32_t)fs_g.send_r[lane] * 516;
            }
            const int32_t wave = bk[v->bank].wave, sub = bk[v->bank].sub, sus = bk[v->bank].sus;
            const int32_t a_c = bk[v->bank].a_c, r_c = bk[v->bank].r_c, d_c = bk[v->bank].d_c;
            const int32_t k_q16 = bk[v->bank].k_q16, cut0 = bk[v->bank].cut0, env_amt = bk[v->bank].env_amt;
            const uint32_t att_s = bk[v->bank].att_s, rel_s = bk[v->bank].rel_s, det_q16 = bk[v->bank].det_q16;
            const uint32_t fm = bk[v->bank].eng == 1u, dx = bk[v->bank].eng == 2u, fm3 = bk[v->bank].eng == 3u, chip = bk[v->bank].eng == 4u;
            const int32_t ratio = bk[v->bank].ratio, fm_depth = bk[v->bank].fm_depth;
            if (v->glide_step) {                  /* (3.2) GLIDE: the pitch slides to the note's (analog / FM; DX jumps) */
                uint32_t target = fs_note_inc(v->note);
                base_inc = v->glide_inc;
                v->glide_inc = (uint32_t)((int32_t)v->glide_inc + v->glide_step);
                if ((v->glide_step > 0 && v->glide_inc >= target) || (v->glide_step < 0 && v->glide_inc <= target)) {
                    v->glide_inc = target; v->glide_step = 0;
                }
            } else
                base_inc = fs_note_inc(v->note);
            /* a groove note: its attack and release times x, its level */
            a_cv = v->atk_mul == ONE ? a_c : fs_rate((uint32_t)(((uint64_t)att_s * v->atk_mul) >> 16));
            r_cv = v->rel_mul == ONE ? r_c : fs_rate((uint32_t)(((uint64_t)rel_s * v->rel_mul) >> 16));
            gain = mul16(13107, v->amp);                                 /* x 0.2 x the level */
            for (b = 0; b < n; b += FS_CTL) {
                uint32_t inc1, inc2, inc3, m = n - b < FS_CTL ? n - b : FS_CTL, j;
                int32_t cut, g, a1, a2, a3, f, env = v->env, ic1 = v->ic1, ic2 = v->ic2, dt1, dt2, e15, de15, gle, gre;
                uint32_t p1 = v->ph1, p2 = v->ph2, p3 = v->ph3, p4 = v->ph4, p5 = v->ph5, inc4 = 0, inc5 = 0;
                int32_t idx = 0;
                uint8_t st = v->stage;
                const int32_t lv = v->bank == 0u ? fs_lfo_v[b / FS_CTL] : 0;   /* (v2.9) the LFO: the keys' sound */
                const uint32_t ld = lv ? fs_lfo_dest : LFO_NDEST;
                int32_t wv = wave, kq = k_q16;
                if (ld == LFO_WAVE) { wv += lv * 2; wv = wv < 0 ? 0 : wv > ONE ? ONE : wv; }
                else if (ld == LFO_RESO) { kq -= lv * 2; kq = kq < 4000 ? 4000 : kq > 131072 ? 131072 : kq; }
                v->drift += (v->drift_t - v->drift) >> 9;
                if ((vxr(v) & 255u) == 0u) v->drift_t = (int32_t)(vxr(v) % 213u) - 106;
                inc1 = (uint32_t)(((uint64_t)base_inc * pitch_q16(bend + v->slop + v->drift + (ld == LFO_PITCH ? (lv * 3) >> 1 : 0))) >> 16);
                inc2 = (uint32_t)(((uint64_t)inc1 * det_q16) >> 16);
                inc3 = inc1 >> 1;
                dt1 = (int32_t)(inc1 >> 16); dt2 = (int32_t)(inc2 >> 16);
                /* the cutoff: base, the envelope, key tracking (sqrt(f / 261.6): half a semitone a semitone) */
                cut = cut0 + (int32_t)(((int64_t)env_amt * (env >> 12)) >> 16) + ((int32_t)v->note - 60) * 128 + v->bright + (ld == LFO_CUT ? (lv * 3) >> 3 : 0);   /* (LFO: +-4 octaves) */
                if (cut < (15 << 8) + 128) cut = (15 << 8) + 128;
                if (cut > (139 << 8)) cut = 139 << 8;
                f = cut & 255;
                g = FS_SVF_G[cut >> 8] + (((FS_SVF_G[(cut >> 8) + 1] - FS_SVF_G[cut >> 8]) * f) >> 8);
                a1 = (int32_t)((0x80000000u / (uint32_t)(ONE + mul16(g, g + kq))) << 1);   /* 1 / (1 + g (g + k)) */
                a2 = mul16(g, a1);
                a3 = mul16(g, a2);
                {   /* the envelope once a block (the same curve, m samples at a time), ramped across it */
                    int32_t e0 = env, mm = (int32_t)m;
                    if (st == 0u) { env += (int32_t)(((int64_t)(335544320 - env) * a_cv * mm) >> 30); if (env >= (1 << 28)) { env = 1 << 28; st = 1; } }
                    else if (st == 1u) env += (int32_t)(((int64_t)(sus - env) * d_c * mm) >> 30);
                    else { env -= (int32_t)(((int64_t)env * r_cv * mm) >> 30); if (env < 0) env = 0; }
                    e15 = e0 >> 13;
                    de15 = ((env >> 13) - e15) / mm;
                }
                gle = mul16(gain, v->gl); gre = mul16(gain, v->gr);   /* x 0.2 (x a groove note's level) and the pan */
                if (ld == LFO_AMP) { int32_t a = ONE - (fs_lfo_d - lv); gle = mul16(gle, a); gre = mul16(gre, a); }
                else if (ld == LFO_PAN) { gle = mul16(gle, ONE - lv); gre = mul16(gre, ONE + lv); }
                if (fs_sc_mask >> v->bank & 1u) { gle = mul16(gle, fs_sc_g[b]); gre = mul16(gre, fs_sc_g[b]); }   /* the sidechain */
                if (dx) {                               /* DX: MSFA's note, its own envelopes only (no filter, no ours): */
                    int32_t pk = 0;                     /* the voice ends when it's let go and its sound has faded */
                    fs_dx_block(vi, bk[v->bank].dxi, v->note, st == 2u, bend, bk[v->bank].fmamt, dx_out);
                    for (j = 0; j < m; j++) { int32_t a = dx_out[j] < 0 ? -dx_out[j] : dx_out[j]; if (a > pk) pk = a; }
                    env = st == 2u && (pk >> 10) < 40 ? 0 : 1 << 28;   /* (~ -64 dB) */
                    e15 = 32767; de15 = 0;
                }
                if (fm) {                               /* FM: the modulators' steps, the index (a quarter, then the envelope) */
                    inc4 = (uint32_t)(((uint64_t)inc1 * (uint32_t)ratio) >> 16);
                    inc5 = (uint32_t)(((uint64_t)inc2 * (uint32_t)ratio) >> 16);
                    idx = mul16(fm_depth, 16384 + mul16(49152, env >> 12));
                }
                if (fm3) {                              /* FM3: two modulators in parallel on one carrier — mod2 an octave above mod1 */
                    inc4 = (uint32_t)(((uint64_t)inc1 * (uint32_t)ratio) >> 16);
                    inc5 = inc4 * 2u;
                    idx = mul16(fm_depth, 16384 + mul16(49152, env >> 12));
                }
#define BLEP(t, dt) ((t) < (dt) || (t) > ONE - (dt) ? fs_blep(t, dt) : 0)   /* (only near an edge) */
                for (j = 0; j < m; j++) {
                    int32_t t1, t2, s1, s2, q, o, x, v1, v2, v3, y;
                    if (dx) { y = dx_out[j] >> 10; goto mix; }   /* DX: its block as it is */
                    if (chip) {                          /* CHIP: one square (duty from WAVE) + a square sub — a GBA channel, no detune */
                        int32_t di = (wv >> 14) & 3u;    /* WAVE picks the duty: 12.5 / 25 / 50 / 75% */
                        int32_t th = di == 0 ? 8192 : di == 1 ? 16384 : di == 2 ? 32768 : 49152;
                        o = ((int32_t)(p1 >> 16) < th) ? ONE : -ONE;
                        x = sub ? o + mul16(((int32_t)(p3 >> 16) < 32768) ? ONE : -ONE, sub) : o;
                        goto filt;
                    }
                    if (fm3) {                          /* FM3: one carrier, two modulators in parallel, a sine sub — no detuned pair to beat */
                        uint32_t m1 = (uint32_t)mul16(fs_sin(p4) << 1, idx) << 16;
                        uint32_t m2 = (uint32_t)mul16(fs_sin(p5) << 1, idx >> 1) << 16;
                        o = fs_sin(p1 + m1 + m2) << 1;
                        x = sub ? o + mul16(fs_sin(p3) << 1, sub) : o;
                        p4 += inc4; p5 += inc5;
                        goto filt;
                    }
                    if (fm) {                           /* two FM pairs, a sine sub */
                        uint32_t m1 = (uint32_t)mul16(fs_sin(p4) << 1, idx) << 16, m2 = (uint32_t)mul16(fs_sin(p5) << 1, idx) << 16;
                        o = (fs_sin(p1 + m1) + fs_sin(p2 + m2));          /* (Q15 + Q15: Q16 / 2 x 2) */
                        x = sub ? o + mul16(fs_sin(p3) << 1, sub) : o;
                        p4 += inc4; p5 += inc5;
                        goto filt;
                    }
                    t1 = (int32_t)(p1 >> 16); t2 = (int32_t)(p2 >> 16);
                    s1 = t1 + t1 - ONE - BLEP(t1, dt1);
                    s2 = t2 + t2 - ONE - BLEP(t2, dt2);
                    if (wv) {                               /* (saw only: no pulse to work out) */
                        int32_t u1, u2;
                        q = (t1 + pw) & 0xFFFF; u1 = s1 - (q + q - ONE - BLEP(q, dt1));
                        q = (t2 + pw) & 0xFFFF; u2 = s2 - (q + q - ONE - BLEP(q, dt2));
                        o = ((s1 + mul16(u1 - s1, wv)) + (s2 + mul16(u2 - s2, wv))) >> 1;
                    } else
                        o = (s1 + s2) >> 1;
                    if (sub) {
                        int32_t tri = (int32_t)(p3 >> 16) - 32768;
                        tri = (tri < 0 ? -tri : tri) * 4 - ONE;
                        x = o + mul16(tri, sub);
                    } else
                        x = o;
                filt:
                    v3 = x - ic2;                           /* the state-variable filter (Simper's) */
                    v1 = mul16(a1, ic1) + mul16(a2, v3);
                    v2 = ic2 + mul16(a2, ic1) + mul16(a3, v3);
                    ic1 = v1 + v1 - ic1;
                    ic2 = v2 + v2 - ic2;
                    y = (int32_t)(((int64_t)v2 * e15) >> 15);   /* x the envelope (Q15) */
                    e15 += de15;
                mix:
                    syn_l[b + j] += mul16(y, gle);
                    syn_r[b + j] += mul16(y, gre);
                    dsend[b + j] += mul16(y, dsend_v);   /* (3.2) the voice's sends */
                    rsend[b + j] += mul16(y, rsend_v);
                    p1 += inc1; p2 += inc2; p3 += inc3;
                }
#undef BLEP
                v->env = env; v->ic1 = ic1; v->ic2 = ic2; v->ph1 = p1; v->ph2 = p2; v->ph3 = p3; v->ph4 = p4; v->ph5 = p5;
                v->stage = st;                          /* (a release arrives between blocks: the events above) */
            }
            if (v->gate > 0) {                          /* a groove note's length: then its release */
                v->gate -= (int32_t)n;
                if (v->gate <= 0 && v->stage != 2u) { v->stage = 2; v->id = 0xFFFFu; }
            }
            if (v->stage == 2u && v->env < 80000) { v->active = 0; v->id = 0xFFFFu; }   /* (~0.0003) */
        }
}

/* core 1's job: the second half of the voices */
static void fs_voices_c1(uint32_t arg) { uint32_t i; (void)arg; for (i = 0; i < fs_vn; i++) syn1_l[i] = syn1_r[i] = 0; fs_voices(FS_NV / 2u, FS_NV, syn1_l, syn1_r, fs_dsend[1], fs_rsend[1]); }

/* ---- the render: one ISR block (n frames), added into out (Q15 L R) */
static void fs_audio(int32_t *out, uint32_t n)
{
    static int32_t syn_l[256], syn_r[256], drm_l[256], drm_r[256];
    uint32_t i, vi;
    /* the events the main loop queued */
    while (fs_ev_r != fs_ev_w) {
        fs_ev_t e = fs_evq[fs_ev_r % FS_EVN];
        fs_ev_r++;
        if (e.type == EV_ON) fs_note_on(e.id, e.note, 0);
        else if (e.type == EV_OFF) fs_note_off(e.id);
        else for (vi = 0; vi < FS_NV; vi++) if (fs_v[vi].active) { fs_v[vi].stage = 2; fs_v[vi].id = 0xFFFFu; }
    }
    if (n > 256u) n = 256u;
    for (i = 0; i < n; i++) { syn_l[i] = syn_r[i] = 0; fs_dsend[0][i] = fs_rsend[0][i] = 0; fs_dsend[1][i] = fs_rsend[1][i] = 0; }   /* (3.2) the send buses, both cores */
    fs_keys_rsend = (int32_t)fs_p[P_SPACE] * 516;   /* (3.2) the keys' sends, from SPACE, as before */
    fs_keys_dsend = mul16(fs_keys_rsend, 36045);
    lfo_block(n);
    fs_groove(drm_l, drm_r, n);                 /* first: its HEX / CHORD steps start voices for this block */
    fs_enforce_cap();                           /* (3.7.1) the load's cap, on what sounds now */

    {   /* ---- the voices: half on core 1 (when it runs), half here; then its half added in */
        uint32_t bi;
        int c1;
        fs_vbend = bend_q12();
        fs_vn = n;
        for (bi = 0; bi < 4u; bi++) {
            const volatile uint8_t *pp = bi && (fs_g.snd_ok >> (bi - 1u) & 1u) ? fs_g.snd[bi - 1u] : fs_p;   /* (not recorded yet: the keys') */
            int32_t att_p = pp[P_ATTACK], rel_p = pp[P_RELEASE];
            fs_bk[bi].wave = pp[P_WAVE] * 516;                          /* Q16 */
            fs_bk[bi].sub = pp[P_SUB] * 516;
            fs_bk[bi].sus = (int32_t)pp[P_SUS] << 21;                   /* Q28 */
            /* the 3DS app: attack 0.003 + p^2 x 4 s, release 0.03 + p^2 x 6 s, decay its own seconds (0.02 a step) */
            fs_bk[bi].att_s = 132u + (uint32_t)(att_p * att_p) * 10937u / 1000u;
            fs_bk[bi].rel_s = 1323u + (uint32_t)(rel_p * rel_p) * 16406u / 1000u;
            fs_bk[bi].a_c = fs_rate(fs_bk[bi].att_s); fs_bk[bi].r_c = fs_rate(fs_bk[bi].rel_s);
            fs_bk[bi].d_c = fs_rate(441u + (uint32_t)pp[P_DECAY] * 882u);
            fs_bk[bi].k_q16 = 131072 - pp[P_RESO] * 1001;                   /* 2 - 1.94 reso */
            fs_bk[bi].cut0 = (27 << 8) + 128 + pp[P_CUTOFF] * 206;         /* 40 Hz x 2^(8.5 cutoff), Q8 semitones */
            fs_bk[bi].env_amt = pp[P_ENVAMT] * 157;                        /* 6.5 octaves at full */
            fs_bk[bi].det_q16 = pitch_q16((int32_t)pp[P_DETUNE] * 1230 / 127);   /* up to 30 cents */
            fs_bk[bi].eng = bi && (fs_g.snd_ok >> (bi - 1u) & 1u) ? fs_lane.eng[bi - 1u] : fs_eng;   /* (HEX / CHORD / FM: theirs) */
            fs_bk[bi].ratio = FS_FM_RATIO[pp[P_WAVE] * 12u / 128u];
            fs_bk[bi].fm_depth = pp[P_ENVAMT] * 1548;               /* FM: up to 3 cycles of index, Q16 */
            fs_bk[bi].fmamt = pp[P_ENVAMT];
            fs_bk[bi].dxi = pp[P_WAVE] * FS_DX_N / 128u;           /* DX: WAVE picks the patch */
        }
        pwm_ph += n * 26295u;                   /* 0.27 Hz (2^32 x 0.27 / 44100 a frame) */
        fs_vpw = 32768 + ((fs_sin(pwm_ph) * 20972) >> 15);   /* 0.5 + 0.32 sin */
        c1 = cpu1_run(fs_voices_c1, 0);
        fs_voices(0, c1 ? FS_NV / 2u : FS_NV, syn_l, syn_r, fs_dsend[0], fs_rsend[0]);
        if (c1) {
            if (cpu1_wait() != 0)                /* core 1 late or wrong: held from now on, its half done here */
                fs_voices(FS_NV / 2u, FS_NV, syn_l, syn_r, fs_dsend[0], fs_rsend[0]);
            else
                for (i = 0; i < n; i++) { syn_l[i] += syn1_l[i]; syn_r[i] += syn1_r[i]; }
        }
    }

    {   /* ---- the master */
        const uint32_t bpm = fs_bpm < 40u ? 40u : fs_bpm;
        uint32_t d_t = (44100u * 45u) / bpm;    /* 0.75 beats */
        const int32_t space = fs_p[P_SPACE] * 516, chorus = fs_p[P_CHORUS] * 516, wob = fs_p[P_WOBBLE] * 516;
        const int32_t age_p = fs_p[P_AGE];
        const int32_t age_c = FS_AGE_LP[age_p];
        const uint32_t hold_n = age_p > 89 ? 1u : 0u;
        const int32_t crush = age_p > 44 ? 1 + (age_p - 44) * 9 / 127 : 0;   /* the crush's bits off */
        const int32_t hiss = age_p * 3;          /* Q16: age x 0.006 */
        const uint32_t crack_p = (uint32_t)(age_p * age_p) * 40u / 16129u;
        int32_t d0 = prev_d, d1, d_inc, wow, flt;
        if (d_t > DLY_N - 1u) d_t = DLY_N - 1u;
        t_drift += (t_drift_t - t_drift) >> 9;
        if ((fs_xr() & 127u) == 0u) t_drift_t = fs_noise();
        wow_ph += n * (48695u + (uint32_t)(mul16(14609, t_drift)));   /* 0.5 Hz x (1 + 0.3 drift) */
        fl_ph += n * 613589u;                     /* 6.3 Hz */
        wow = fs_sin(wow_ph); flt = fs_sin(fl_ph);
        /* the tape's delay: 300 + wob x (90 wow + 2 flutter + 96 drift) samples at 32 kHz, x 1.378 here */
        d1 = (413 << 16) + mul16(wob, (124 * wow + 3 * flt) * 2 + 132 * t_drift);
        prev_d = d1;
        d_inc = (d1 - d0) / (int32_t)n;
        fx_begin(bpm);                              /* the FX page's values, and WASH's reverb */
        rv_fb = 55706 + mul16(fx_mix[FX_WASH], fx_wash_fb - 55706);
        rv_damp = 22938 + mul16(fx_mix[FX_WASH], fx_wash_damp - 22938);
        for (i = 0; i < n; i++) {
            int32_t sl = syn_l[i], sr = syn_r[i], mono, tri, tap_l, tap_r, rd_l, rd_r, rin, rl = 0, rr = 0, L, R, c;
            uint32_t chd, dd;
            /* Juno-ish chorus: (3.2 +- 1.6 tri) ms */
            mono = (sl + sr) >> 1;
            ch_buf[ch_w] = mono;
            ch_ph += 43826u;                      /* 0.45 Hz */
            tri = (int32_t)(ch_ph >> 16) - 32768; tri = (tri < 0 ? -tri : tri) * 4 - ONE;
            chd = (uint32_t)(141 * ONE + mul16(tri, 71 * ONE)) ;   /* 3.2 ms + 1.6 tri, Q16 samples */
            tap_l = read_frac32(ch_buf, CH_N - 1u, ((ch_w + CH_N) << 16) - chd);
            chd = (uint32_t)(141 * ONE - mul16(tri, 71 * ONE));
            tap_r = read_frac32(ch_buf, CH_N - 1u, ((ch_w + CH_N) << 16) - chd);
            ch_w = (ch_w + 1u) & (CH_N - 1u);
            sl = mul16(sl, ONE - mul16(chorus, 22938)) + mul16(mul16(tap_l, 52429), chorus);
            sr = mul16(sr, ONE - mul16(chorus, 22938)) + mul16(mul16(tap_r, 52429), chorus);
            /* the ping-pong tape echo */
            rd_l = (int32_t)dly_l[(d_w - d_t) & (DLY_N - 1u)] << 2;
            rd_r = (int32_t)dly_r[(d_w - d_t) & (DLY_N - 1u)] << 2;
            dlp_l += mul16(rd_r - dlp_l, 14942); dlp_r += mul16(rd_l - dlp_r, 14942);   /* 0.3 at 32 kHz */
            dly_l[d_w] = sat16(((fs_dsend[0][i] + fs_dsend[1][i]) + mul16(dlp_l, 40632)) >> 2);   /* (3.2) the tracks' sends, feedback 0.62 */
            dly_r[d_w] = sat16(mul16(dlp_r, 40632) >> 2);
            d_w = (d_w + 1u) & (DLY_N - 1u);
            /* the reverb (3.2: the tracks' sends; WASH still takes the synth mix, as before) */
            rin = mul16(fs_rsend[0][i] + fs_rsend[1][i] + mul16((sl + sr) >> 1, fx_wash) + mul16(rd_l + rd_r, 9830), 1966) >> 2;
            for (c = 0; c < 4; c++) {
                rl += comb(rin, comb_l[c], &comb_il[c], COMB_LEN[c], &comb_sl[c]);
                rr += comb(rin, comb_r[c], &comb_ir[c], COMB_LEN[c] + SPREAD, &comb_sr[c]);
            }
            for (c = 0; c < 2; c++) {
                rl = allpass(rl, ap_l[c], &ap_il[c], AP_LEN[c]);
                rr = allpass(rr, ap_r[c], &ap_ir[c], AP_LEN[c] + SPREAD);
            }
            rl <<= 2; rr <<= 2;
            L = sl + drm_l[i] + mul16(mul16(rd_l, space), 39322) + mul16(rl, mul16(space, 58982) + fx_wash);
            R = sr + drm_r[i] + mul16(mul16(rd_r, space), 39322) + mul16(rr, mul16(space, 58982) + fx_wash);
            /* AGE: the sampler's hold and crush, the cassette's rolloff, hiss, crackle */
            if (hold_cnt++ >= hold_n) { hold_cnt = 0; hold_l = L; hold_r = R; }
            L = hold_l; R = hold_r;
            if (crush) {
                int32_t h = 1 << (crush - 1), mask = ~((1 << crush) - 1);
                L = (L + h) & mask; R = (R + h) & mask;
            }
            a_l1 += mul16(L - a_l1, age_c); a_l2 += mul16(a_l1 - a_l2, age_c);
            a_r1 += mul16(R - a_r1, age_c); a_r2 += mul16(a_r1 - a_r2, age_c);
            L = a_l2; R = a_r2;
            if ((fs_xr() & 0xFFFFu) < crack_p) crk = mul16(fs_noise(), age_p * 155);   /* 0.3 x age */
            L += mul16(fs_noise(), hiss) + crk; R += mul16(fs_noise(), hiss) + crk;
            crk = mul16(crk, 42487);                /* x 0.55 a sample at 32 kHz */
            /* the tape's wow and flutter: a moving read of a short delay */
            tape_l[t_w] = L; tape_r[t_w] = R;
            dd = (uint32_t)d0;
            d0 += d_inc;                            /* (across the block, a step a frame: no 64-bit division) */
            L = read_frac32(tape_l, TAPE_N - 1u, ((t_w + TAPE_N) << 16) - dd);
            R = read_frac32(tape_r, TAPE_N - 1u, ((t_w + TAPE_N) << 16) - dd);
            t_w = (t_w + 1u) & (TAPE_N - 1u);
            /* the soft clip, to the DAC (x 32000 / 32767) */
            fx_tick(&L, &R);                        /* the FX page' drop-in FX */
            L = fs_clip(L) * 32000 / 32767; R = fs_clip(R) * 32000 / 32767;
            out[2u * i] += L;
            out[2u * i + 1u] += R;
            c = (L + R) >> 1;
            if ((i & 3u) == 0u) { fs_scope[fs_scope_w % FS_SCOPE_N] = (int16_t)c; fs_scope_w++; }
            lvl += ((c < 0 ? -c : c) - lvl) >> 10;
        }
        fs_level = lvl;
    }
}
