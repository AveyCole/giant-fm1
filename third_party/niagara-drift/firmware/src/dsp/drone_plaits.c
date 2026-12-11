/* SPDX-License-Identifier: GPL-3.0-only */
/* THE DRONES' ENGINES (0.4; OM_PLAITS, on by default, 0 builds X-Wave alone): a Plaits engine in place of a drone's oscillator and its
 * partner, after them everything ours (the sub, noise, Character, Feedback, drive, filter, level). The engines are
 * Mutable Instruments' own code (drone_plaits.cc, C++), on the second core beside the strings.
 * WHERE IT RUNS: its own job on the second core, handed over mid-block (pl_mid, after the strings' wait: their job is
 * back) and waited for at the block's end (pl_end), so it renders while CPU0 runs the effects and never holds the
 * drones or the strings up. Each job renders what each drone will need next, into that drone's ring; render_group
 * reads only what earlier jobs finished (the ring is written after this block's drones were read). Who writes what:
 *   pl_job_in: CPU0, only in pl_after (no job is out); the job reads it
 *   pl_ring: the job writes from pl_job_in.w on; CPU0 reads the samples before it (pl_r .. + pl_fill), never the same
 *   pl_r, pl_fill, pl_x, pl_note: CPU0's
 * The host and the emulator run the job at the block's start on the same pl_job_in: the same samples.
 * Included in drone.c, before drone_strings.c. */

#include "drone_plaits.h"

/* A CHANGE CROSSFADES (Evan, 2026-11-21: a change between engines "is like a switch, it is sudden"; he picked a true
 * crossfade): ours to an engine and back on CPU0 (pl_x), one engine to another in the job (both rendered, equal power),
 * over pl_ft: 1 s from the Osc page's knob, half the Scene time from a scene (the engine flips half way: the fade ends
 * with the glide), at least 50 ms (dr_pl_fade) */
#define PL_FADE_MIN_S 0.05f
/* EACH ENGINE'S LEVEL, as loud as our oscillator (ledger 127, 2026-11-30; the loudness, A-weighted and 200 Hz
 * high-passed): at its start (PL_START in ui.c) as loud as X-Wave's saw on the same note, the filter open (Bare's drone
 * I; it was 1.5-7 dB over: the first levelling was on another sound), then made up across each of its three knobs and
 * the note it plays (below), so a turn changes the sound, not mostly its loudness. With the 16 bits' scale */
static const float PL_GAIN[PL_NENG] = {0.0f, 1.174f / PL_GMAX, 2.632f / PL_GMAX, 2.089f / PL_GMAX, 6.403f / PL_GMAX, 1.967f / PL_GMAX, 1.259f / PL_GMAX};
/* ... its level across Wave (its Timbre), Width (its Morph) and Harmonics (0, 10, .. 100; the start 1), each measured
 * with the other two at the start, against the start (the host, ~/niagara-drift-notes/renders/2026-11-30-engine-levels/):
 * the big swings were Formant's Timbre (17 dB under at 0) and Morph (20 under at 100), Swarm's Morph (9 under at 0),
 * the String machine's Timbre (8 under at 0); a quiet end is made up +10 dB at most (its energy where the ear hears
 * little, as the noises'), and the three together +10 at most. Additive, String machine, Analog, Swarm, Wavetable,
 * Formant */
static const float PL_LV_T[PL_NENG - 1][11] = {
    {0.920f, 1.117f, 1.293f, 1.091f, 1.000f, 1.275f, 1.007f, 1.084f, 1.164f, 0.847f, 0.801f},
    {2.427f, 1.654f, 1.411f, 1.216f, 1.089f, 1.000f, 1.105f, 1.149f, 1.336f, 1.503f, 1.479f},
    {1.471f, 1.553f, 1.404f, 1.011f, 0.986f, 1.000f, 1.068f, 0.896f, 0.782f, 0.763f, 0.681f},
    {0.953f, 0.910f, 1.066f, 0.886f, 1.154f, 1.000f, 1.081f, 1.049f, 1.063f, 1.096f, 1.170f},
    {0.772f, 1.191f, 1.252f, 0.870f, 0.864f, 1.000f, 1.152f, 0.889f, 0.874f, 0.853f, 0.998f},
    {3.162f, 3.162f, 3.105f, 2.095f, 1.352f, 1.000f, 0.871f, 0.793f, 0.739f, 0.726f, 0.748f},
};
static const float PL_LV_M[PL_NENG - 1][11] = {
    {1.508f, 1.482f, 1.398f, 1.366f, 1.000f, 0.847f, 0.662f, 0.854f, 0.859f, 0.580f, 0.800f},
    {1.185f, 1.295f, 1.330f, 1.000f, 0.786f, 0.927f, 1.038f, 1.058f, 1.100f, 0.960f, 0.875f},
    {1.091f, 1.047f, 0.989f, 0.934f, 1.001f, 1.000f, 0.933f, 0.882f, 0.785f, 0.912f, 1.382f},
    {3.162f, 2.662f, 2.124f, 1.604f, 1.248f, 1.000f, 0.792f, 0.651f, 0.625f, 0.648f, 0.644f},
    {1.134f, 1.164f, 1.146f, 0.925f, 1.035f, 1.000f, 0.913f, 1.435f, 1.070f, 0.984f, 0.527f},
    {3.162f, 1.923f, 1.405f, 1.034f, 1.033f, 1.000f, 1.051f, 1.061f, 1.436f, 3.162f, 3.162f},
};
static const float PL_LV_H[PL_NENG - 1][11] = {
    {1.012f, 1.077f, 1.024f, 0.883f, 0.797f, 0.812f, 0.893f, 1.000f, 1.132f, 1.256f, 1.368f},
    {1.000f, 1.030f, 1.070f, 1.079f, 1.201f, 1.185f, 1.181f, 1.188f, 1.178f, 1.274f, 1.261f},
    {1.376f, 1.322f, 1.283f, 1.234f, 1.186f, 1.000f, 0.983f, 0.938f, 0.902f, 0.870f, 0.845f},
    {1.108f, 1.022f, 1.065f, 0.962f, 1.029f, 1.000f, 0.936f, 0.881f, 0.828f, 0.888f, 0.800f},
    {1.000f, 1.000f, 1.000f, 1.000f, 1.000f, 1.000f, 1.000f, 1.000f, 1.000f, 1.000f, 1.000f},   /* Wavetable: a bank each step, none */
    {2.215f, 2.170f, 2.115f, 1.953f, 1.495f, 1.000f, 1.220f, 1.366f, 1.313f, 1.255f, 1.208f},
};
/* ... and by the note it plays (MIDI 36, 48, .. 96; 1 at the drones' D3), against our saw on each note: Additive
 * and Formant thin out up high (Additive 18 dB under at 96 against its D3, made up +10 at most) */
static const float PL_LV_N[PL_NENG - 1][6] = {
    {0.735f, 0.943f, 1.342f, 1.888f, 3.162f, 3.162f},
    {0.959f, 0.964f, 1.198f, 1.425f, 1.710f, 2.837f},
    {1.123f, 1.031f, 0.860f, 0.815f, 0.774f, 0.746f},
    {1.016f, 0.997f, 1.016f, 1.018f, 1.012f, 1.034f},
    {0.854f, 0.982f, 1.097f, 1.189f, 1.317f, 1.407f},
    {0.667f, 0.942f, 1.349f, 1.740f, 2.220f, 2.354f},
};

/* ADDITIVE'S WAVE ON HIGH NOTES (ledger 173, the 0.4 QA): Wave (Timbre) picks the loudest of its 24 harmonics, so on
 * a high note its top half went over 10 kHz and, past the hearing, silent (C#5: Wave 75-100 all above 10 kHz; D#6
 * silent). Above the middle of the room a note has (the loudest harmonic under ~8 kHz), the rest of the turn is squeezed into it, so every part is heard and the lower half plays the harmonics it did (Evan, 2026-12-04: a squeeze of the whole knob moved Wave 25 to a lower pitch);
 * from E4 down it is as before */
static float pl_add_timbre(float t, float note)
{
    const float top = fm_clampf((18.18f * fm_exp2f((69.0f - note) * (1.0f / 12.0f)) - 1.0f) * (1.0f / 23.0f), 0.0f, 1.0f),
                k = 0.5f * top;
    return t < k ? t : k + (t - k) * (top - k) / (1.0f - k);
}

static float pl_tab11(const float *t, float x)   /* a table over 0, 10, .. 100, at x (0..1) */
{
    const float v = fm_clampf(x * 10.0f, 0.0f, 10.0f);
    const int i = (int)v < 10 ? (int)v : 9;
    return t[i] + (t[i + 1] - t[i]) * (v - (float)i);
}
static float pl_mk(int e, float timbre, float morph, float harm, float note)   /* engine e's make-up there */
{
    float m, v;
    int i;
    if (e < PL_ADDITIVE || e >= PL_NENG)
        return 1.0f;
    e -= PL_ADDITIVE;
    v = fm_clampf((note - 36.0f) * (1.0f / 12.0f), 0.0f, 5.0f);
    i = (int)v < 5 ? (int)v : 4;
    m = pl_tab11(PL_LV_T[e], timbre) * pl_tab11(PL_LV_M[e], morph) * pl_tab11(PL_LV_H[e], harm) *
        (PL_LV_N[e][i] + (PL_LV_N[e][i + 1] - PL_LV_N[e][i]) * (v - (float)i));
    return m < 3.162f ? m : 3.162f;
}

#define PL_NSLOT 4                          /* the job's slots: drone I's engine, drone II's, their noise sources */
static int16_t pl_ring[PL_NSLOT][PL_RING] DR_POOL;   /* each slot's samples ahead (4 KB) */
static struct {                             /* CPU0 -> the job */
    uint32_t w[PL_NSLOT], want[PL_NSLOT];   /* where to write, how many */
    pl_req_t q[PL_NSLOT];                   /* what: the engine, the one it crossfades from, the knobs */
} pl_job_in DR_POOL;
static uint32_t pl_r[PL_NSLOT], pl_fill[PL_NSLOT];   /* CPU0's: the next sample to read; how many are ready */

/* EACH DRONE'S NOISE SOURCE (0.4; P_NZ_SRC_0 + g): Plaits' Filtered or Particle noise in place of our random numbers,
 * an engine on the second core a drone (slots 2 and 3), so the drone's Noise is still how much, its filter, LFO and
 * Swell still shape it (Evan, 2026-11-24, from renders against a separate noise voice: "I like A better"; the Noise
 * knob's second half, the drone's own sound fading out, "gives me the transition I wanted"). Tuned P_NZ_OCT octaves
 * over the drone's own note, one octave up to start (Evan, on the FM-1: "+1 octave"), gliding as a knob does. Good out of the box
 * (Evan's rule): each source starts where it sounds best, as the renders he picked it from (Filtered's wind: Clock 80,
 * Reso 40, Filter 50; Particle's rain: Density 68 (Timbre 0.75), Ring 20 (its Morph 0.6), Scatter 30), its three controls saved with
 * the sound, each drone's its own. A change crossfades: ours and an engine on CPU0 (pl_nzx1, a step a block), Filtered
 * and Particle in the job, as the drones' engines; over nz_ft, half a second from the knob, half the Scene time from a
 * scene (dr_nz_fade) */
#define NZ_GMAX 32.0f
static const float NZ_MK[2] = {1.07f * 2.61f * 0.422f, 0.89f * 17.9f * 0.589f};
/* ... and its LEVEL across the setting under the hand (Reso, Density 0, 10, .. 100; the start's in between), so a turn
 * changes the sound, not mostly its loudness (the same measure, in passes: the drones' drive bends Particle's clicks):
 * Filtered's Reso within 1 dB of our white noise all the way; Particle's Density, which moved 18 dB, within 1 dB from
 * 50 up, its rush brought down; its fewest drops (0-40) stay 3-10 dB under: their clicks already reach the drones' soft
 * clip, so more gain only roughens them. In dB: Filtered +3.8 +1.3 -0.3 -0.9 -0.7 -1.5 -2.3 -0.9 -1.6 +1.1 -1.6; Particle +7.9 +7.5 +7.3 +7.4 +6.5 +6.5 +3.9 +0 -4.3 -6.8 -10.7 */
static const float NZ_LV[2][11] = {
    {1.549f, 1.161f, 0.966f, 0.902f, 0.923f, 0.841f, 0.767f, 0.902f, 0.832f, 1.135f, 0.832f},
    {2.483f, 2.371f, 2.317f, 2.344f, 2.113f, 2.113f, 1.567f, 1.000f, 0.610f, 0.457f, 0.292f}};
static float nz_xf[2], nz_xs[2];            /* CPU0's: that crossfade at the next sample asked for, its step a sample */
static float pl_nzx1[2];                    /* CPU0's: how far each drone's source replaces ours, this block */
#if OM_PLAITS                               /* (drone.c reads it only with the engines) */
static float pl_nzw = NZ_GMAX * 65536.0f * (1.0f / (1.7320508f * 1.2083f));   /* a ring sample to our white noise's
                                             * scale (NZ_GMAX x the ring's 16 bits to white's 32, over white's level:
                                             * 2^31 / sqrt 3 x 1.208) */
#endif
static float nz_ft[2] = {0.5f, 0.5f};       /* the next change's fade, s (dr_nz_fade) */
void dr_nz_fade(int g, int ms)
{
    const float s = (float)ms * 0.001f;
    nz_ft[g & 1] = s > PL_FADE_MIN_S ? s : PL_FADE_MIN_S;
}
static uint8_t nz_thru[2];                  /* CPU0's: that drone's noise change goes through ours (the budget, below) */
/* A DRONE'S NOISE ENGINE SLEEPS AT NOISE 0 (Evan, 2026-11-30, with the quiet Presets on Filtered): its samples are
 * read only while the drone's Noise is above 0 (render_group), so with the knob and its glide both at 0 nothing is
 * made; it wakes as the knob leaves 0, before its glide is heard, and comes straight in (nz_wake: no crossfade from
 * ours, which would be heard as white noise first) */
static uint8_t nz_wake[2];                  /* CPU0's: woken, to come in at once when its first samples are there */
static uint8_t nz_slept[2];                 /* ... asleep (its Noise at 0) since it last made samples */
static int nz_quiet(int g)
{
    return par[DR_GP(g & 1, GP_NOISE)] == 0 && pfs[DR_GP(g & 1, GP_NOISE)] <= 0.0f;
}
static int nz_want(int g)                   /* drone g's source as saved, as an engine (PL_OURS: ours; asleep, ours) */
{
    const int v = par[P_NZ_SRC_0 + (g & 1)];
    return !OM_PLAITS || nz_quiet(g) ? PL_OURS
         : v == DR_NZ_FILTERED ? PL_NOISE : v == DR_NZ_PARTICLE ? PL_PARTICLE : PL_OURS;
}
static int nz_sel(int g)                    /* ... as heard: ours while a change goes through ours */
{
    return nz_thru[g & 1] ? PL_OURS : nz_want(g);
}
/* Filtered's level across its Clock and its Filter (0, 10, .. 100), measured as the noise voice (2026-11-23, Reso 40
 * and 90: the same shape), against Clock 80 and Filter 50: a slow Clock is grainy and quiet (26 dB under at 0, its
 * energy low, where the ear hears little), made up only as far as its peaks allow (+10 dB at most: the rest would pass
 * full scale); the Filter within 1 dB (it swung 4). Particle's Ring and Scatter need none: within 1.6 dB */
static const float NZ_CK[11] = {3.199f, 2.985f, 2.985f, 2.985f, 2.723f, 2.570f, 2.188f, 0.881f, 1.0f, 1.396f, 1.758f};
static const float NZ_FL[11] = {0.989f, 1.202f, 1.396f, 1.429f, 1.202f, 1.0f, 1.216f, 1.288f, 1.274f, 1.084f, 0.881f};
/* PARTICLE'S DENSITY SPREAD EVENLY (Evan, 2026-11-24, on the FM-1: it "spends too long on single drops"): Plaits'
 * Timbre sets the drops a second as 2^(12 t^2) (1.6 a second at 0); as Timbre itself the knob gave 0-40 to 1.6-6 drops
 * and 80-100 to one rush (318-6,300). Timbre^2 = 0.827 x the knob makes it even in drops a second, 1.6 at 0, ~9 at 25,
 * ~48 at 50, ~1,500 at 100 (a rush); Evan's starting sound (Timbre 0.75) is the knob's 68, its new start */
#define NZ_DENS_K (0.5625f / 0.68f)    /* the knob's 68 is Timbre 0.75 exactly */
static float nz_dens_t(float d)             /* the knob (0..100) to Particle's Timbre */
{
    return fm_sqrtf(NZ_DENS_K * fm_clampf(d, 0.0f, 100.0f) * 0.01f);
}
static float nz_tabv(const float *t, float x)   /* a table over 0, 10, .. 100, at x */
{
    const float v = fm_clampf(x * 0.1f, 0.0f, 10.0f);
    const int i = (int)v < 10 ? (int)v : 9;
    return t[i] + (t[i + 1] - t[i]) * (v - (float)i);
}
static float nz_tab(const float *t, int p)  /* a table over a knob (0, 10, .. 100), at its value as it glides */
{
    const float v = fm_clampf(pfs[p] * 0.1f, 0.0f, 10.0f);
    const int i = (int)v < 10 ? (int)v : 9;
    return t[i] + (t[i + 1] - t[i]) * (v - (float)i);
}
/* ... and its level by the note it plays (MIDI 36, 48, .. 96; Evan, 2026-11-24: on the drone's own note it sounded
 * lower and darker than the noise voice): an engine tuned low puts its energy where the ear hears little (Noise 200,
 * white the reference, the host: Filtered -15.9 -8.9 -3.5 -1.3 -1.7 -8.5 dB, Particle -21.6 -10.0 -3.2 -1.1 -0.5
 * -1.6), made up to our white noise as far as +6 dB and peaks under 0.85 allow (low, it stays darker: its sound).
 * Ledger 172 (the 0.4 QA): low, they filled the headroom (5-35 % of samples in the output's clip); now tuned no
 * lower than C3 (nz_after) and their boom under 200 Hz taken out (a high-pass in the job, drone_plaits.cc): at or over
 * our white noise above 200 Hz all along Noise 0-200, under 0.5 % clipped. Ledger 193 (the 0.4.1 QA, Evan's pick
 * 2026-12-11): Filtered on notes 48-66 (a drone up to ~F#3, the noise an octave up) still came out 6-10 dB over our
 * white-pink (A-weighted + 200 Hz high-pass) and clipped 3-8 % of samples at half MASTER (Noise 100-200); its make-up
 * at MIDI 48, 60 and 72 brought down to 0-4 dB over white-pink, <= 0.3 % clipped (the Presets with it: 0.6 dB at most) */
static const float NZ_NT[2][6] = {{1.995f, 1.0f, 0.6f, 0.85f, 1.216f, 1.995f},
                                  {1.995f, 1.884f, 1.445f, 1.135f, 1.059f, 1.202f}};
static float nz_nt(int e, float note)       /* engine e's make-up at its note */
{
    const float v = fm_clampf((note - 36.0f) * (1.0f / 12.0f), 0.0f, 5.0f);
    const int i = (int)v < 5 ? (int)v : 4, k = e == PL_PARTICLE;
    return NZ_NT[k][i] + (NZ_NT[k][i + 1] - NZ_NT[k][i]) * (v - (float)i);
}
/* PARTICLE'S RING, its level (Evan, 2026-11-24, on the FM-1: Ring "not heard"): Ring lengthens each drop's ping,
 * which with sparse drops is mostly louder (at Density 0, 16 dB from Ring 0 to 100) and with a rush barely changes
 * (within 3 dB from Density 50 up: the drops already fill the sound, so Ring is heard in the sparse half). Made up over
 * Density x Ring (0, 25, .. 100 each; the host, noise only, against Ring 20 at the same Density), so a turn of Ring
 * changes the drops' ring, not mostly their loudness */
static const float NZ_RG[5][5] = {{1.556f, 0.895f, 0.612f, 0.400f, 0.247f},
                                    {1.127f, 0.971f, 0.515f, 0.459f, 0.439f},
                                    {1.294f, 0.938f, 0.807f, 0.745f, 0.780f},
                                    {1.180f, 0.959f, 0.971f, 0.865f, 1.028f},
                                    {1.086f, 0.979f, 0.935f, 1.026f, 0.853f}};
static float nz_ring_mk(int g)              /* drone g's Particle: Ring's make-up at its Density and Ring */
{
    const float u = fm_clampf(pfs[P_NZ_DENS_0 + g] * 0.04f, 0.0f, 4.0f), w = fm_clampf(pfs[P_NZ_RING_0 + g] * 0.04f, 0.0f, 4.0f);
    const int i = (int)u < 4 ? (int)u : 3, j = (int)w < 4 ? (int)w : 3;
    const float a = u - (float)i, b = w - (float)j;
    return (NZ_RG[i][j] * (1.0f - b) + NZ_RG[i][j + 1] * b) * (1.0f - a) +
           (NZ_RG[i + 1][j] * (1.0f - b) + NZ_RG[i + 1][j + 1] * b) * a;
}
static float nz_mk(int g, int e)            /* drone g's engine e's make-up at its setting as it glides, / NZ_GMAX */
{
    const int k = e == PL_PARTICLE;
    g &= 1;
    if (e != PL_NOISE && e != PL_PARTICLE)
        return 0.0f;
    return NZ_MK[k] * (k ? nz_tabv(NZ_LV[1], 100.0f * nz_dens_t(pfs[P_NZ_DENS_0 + g])) : nz_tab(NZ_LV[0], P_NZ_RESO_0 + g)) *
           (k ? nz_ring_mk(g) : nz_tab(NZ_CK, P_NZ_CLOCK_0 + g) * nz_tab(NZ_FL, P_NZ_FILT_0 + g)) * (1.0f / NZ_GMAX);
}
/* the drone's noise send (0.4, row 30(b); Evan, 2026-11-29, picked from renders, then a send of its own, not tied to the
 * cutoff send): the cutoff send's LFO (its tap) moves Filtered's Clock and Particle's Density by the noise send's depth
 * (P_NZ_LFO_0 / 1, squared as the other depths, by Movement), so the noise can breathe with the drone's filter, against
 * it, or alone (after the filter since #146, the filter's sweep didn't reach it). A knob value 0..1 slid to fit the swing,
 * as lfo_fit; the LFO as its route left the last block (the engines read their knobs once a block). The noise's level
 * make-up stays at the knob's setting, so its dips are heard, as in the renders */
static float nz_lfo(int g, float b)
{
    const grp_t *v = &grp[g];
    const uint32_t t = BLK / CR - 1u;
    float fl = lfo_at(v->rt[1], t);
    if (v->rw[1] < 1.0f)
        fl = lfo_at(v->rp[1], t) + (fl - lfo_at(v->rp[1], t)) * v->rw[1];
    const float famt = depth_amtf(pfs[P_NZ_LFO_0 + g]) * pfs[P_MOVE] * 0.02f;
    const float o = 0.5f * fl * famt, sp = 0.5f * fm_fabsf(famt) * (v->rt[1] == DR_LFO_BOTH || v->rp[1] == DR_LFO_BOTH ? 2.0f : 1.0f);
    if (sp <= 0.5f)
        return fm_clampf(fm_clampf(b, sp, 1.0f - sp) + o, 0.0f, 1.0f);
    return fm_clampf(0.5f + o * (0.5f / sp), 0.0f, 1.0f);
}
volatile float dr_nz_clock[2], dr_nz_dens[2];   /* Filtered's Clock and Particle's Density as heard (knob units), the screen's */
static void nz_knobs(int g, int e, float *t, float *m, float *h)   /* drone g's engine e's Timbre, Morph, Harmonics */
{
    const int k = e == PL_PARTICLE;
    g &= 1;
    float dk = pfs[P_NZ_DENS_0 + g], ck = pfs[P_NZ_CLOCK_0 + g] * 0.01f;
    if (pfs[P_NZ_LFO_0 + g] != 0.0f) {      /* (else the knobs exactly, as before) */
        dk = 100.0f * nz_lfo(g, dk * 0.01f);
        ck = nz_lfo(g, ck);
    }
    dr_nz_dens[g] = dk;
    dr_nz_clock[g] = 100.0f * ck;
    *t = k ? nz_dens_t(dk) : ck;
    *m = k ? 0.5f + pfs[P_NZ_RING_0 + g] * 0.005f : pfs[P_NZ_RESO_0 + g] * 0.01f;   /* Ring: Morph 0.5 .. 1 */
    *h = (k ? pfs[P_NZ_SCAT_0 + g] : pfs[P_NZ_FILT_0 + g]) * 0.01f;
}
static float pl_x[2];                       /* CPU0's: how far Plaits replaces our oscillators, 0..1 */
static float pl_note[2];                    /* CPU0's: each drone's pitch as its oscillator heard it last (render_group) */
static float pl_xf[2], pl_xs[2];            /* CPU0's: that crossfade at the next sample asked for, its step a sample */
static float pl_wait[2];                    /* CPU0's: samples left of a change's fade while it waits its turn (0: none) */
static float pl_ft[2] = {1.0f, 1.0f};       /* the next change's fade, s (the UI's, dr_pl_fade) */
static float pl_fs[2] = {1.0f / DR_SR, 1.0f / DR_SR};   /* ... ours to an engine and back: its step a sample (render_group,
                                                       * in RAM: worked out here, not there) */

void dr_pl_fade(int g, int ms)              /* the UI, before it changes drone g's engine: over ms */
{
    const float s = (float)ms * 0.001f;
    pl_ft[g & 1] = s > PL_FADE_MIN_S ? s : PL_FADE_MIN_S;
    pl_fs[g & 1] = 1.0f / (pl_ft[g & 1] * DR_SR);
}
_Static_assert(PL_NENG == DR_NENG, "drone.h's engines are drone_plaits.h's");

/* THE SECOND CORE'S BUDGET (the CPU plan's step 2, 2026-11-24): each drone's engine and its noise engine (0.4: up to
 * four at once, the strings beside them) share the job, and a crossfade from one engine to another runs both. What each
 * costs (host instructions a sample, one slot, playing alone in it: PL_COST, 2026-11-24), and what the job may take:
 * the most it ran on the FM-1 with the strings on and no late block (2026-11-22, the engine turns: String machine to
 * Swarm beside Wavetable and a Particle noise, 452 + 320 + 383 + 262; blocks to 5.54 of 5.8 ms; the 0.4 stress test
 * sets it again). A crossfade that would take the job past it goes through ours instead (pl_thru,
 * nz_thru): the old engine fades out to our oscillator (or our white .. pink) over half the time, then the new one in
 * over the other half, so a slot never runs two engines; under it, as before */
static const uint16_t PL_ECOST[PL_NALL] = {0, 273, 377, 156, 218, 338, 173, 178, 262};   /* 2026-11-28 (#147: the
                                             * unheard aux outputs skipped, JamesOS's exact speed-ups; the budget's
                                             * line unchanged, so more crossfades play both engines) */
#define PL_BUDGET 1420u
static uint8_t pl_thru[2];                  /* CPU0's: that drone's engine change goes through ours */
static uint8_t nz_last[2], nz_old[2];       /* CPU0's: each drone's noise engine playing (on while ours fades back
                                             * in); the one it crossfades from (PL_OURS: none) */
static uint8_t pl_last[2];                  /* CPU0's: the engine last chosen (it plays on while fading out) */
static uint8_t pl_old[2];                   /* CPU0's: the engine pl_last crossfades from (PL_OURS: none) */
static uint32_t pl_load(void)               /* the job as it stands: every engine it renders, crossfades' both */
{
    uint32_t c = 0;
    int g;
    for (g = 0; g < 2; g++)
        c += PL_ECOST[pl_last[g]] + PL_ECOST[pl_old[g]] + PL_ECOST[nz_last[g]] + PL_ECOST[nz_old[g]];
    return c;
}
static int pl_want(int g)                   /* drone g's engine as saved (P_PL_ENG_0 + g; PL_OURS: ours, or none built) */
{
    const int e = par[P_PL_ENG_0 + (g & 1)];
    return !OM_PLAITS || e < 0 || e >= PL_NENG ? PL_OURS : e;
}
static int pl_sel(int g)                    /* ... as heard: ours while a change goes through ours */
{
    return pl_thru[g & 1] ? PL_OURS : pl_want(g);
}

static int pl_active(void)
{
    return pl_sel(0) || pl_sel(1) || pl_x[0] > 0.0f || pl_x[1] > 0.0f || nz_sel(0) || nz_sel(1) || pl_nzx1[0] > 0.0f ||
           pl_nzx1[1] > 0.0f;
}

#if defined(PL_COST) && defined(__APPLE__)   /* the host: the job's instructions a sample, printed at exit */
#include <libproc.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
static uint64_t pl_ci, pl_cn;
static uint64_t pl_instr(void)
{
    struct rusage_info_v4 ri;
    proc_pid_rusage(getpid(), RUSAGE_INFO_V4, (rusage_info_t *)&ri);
    return ri.ri_instructions;
}
static uint64_t pl_cmax[9];                 /* the costliest job a block, by how many engines it ran */
static void pl_cost_report(void)
{
    int k;
    if (pl_cn)
        fprintf(stderr, "plaits job: %.0f host instr/sample (%llu samples)\n", (double)pl_ci / (double)pl_cn,
                (unsigned long long)pl_cn);
    for (k = 1; k < 9; k++)
        if (pl_cmax[k])
            fprintf(stderr, "plaits job, %d engines: at most %llu host instr\n", k, (unsigned long long)pl_cmax[k]);
}
#endif
DR_FAR_FN(void, pl_eng_render, (int, const pl_req_t *, int16_t *, uint32_t, uint32_t))   /* (in RAM: drone_plaits.cc) */
static void pl_job(void)                    /* the job's part (the second core) */
{
    int g;
#if defined(PL_COST) && defined(__APPLE__)
    static int reg;
    uint64_t i0 = pl_instr();
    if (!reg)
        reg = 1, atexit(pl_cost_report);
#endif
    for (g = 0; g < PL_NSLOT; g++) {
        const uint32_t n = pl_job_in.want[g] <= PL_RING ? pl_job_in.want[g] : PL_RING;
        if (n && pl_job_in.q[g].eng != PL_OURS)
            DR_FAR(pl_eng_render)(g, &pl_job_in.q[g], pl_ring[g], pl_job_in.w[g], n);
    }
#if defined(PL_COST) && defined(__APPLE__)
    if (pl_job_in.want[0] || pl_job_in.want[1] || pl_job_in.want[2] || pl_job_in.want[3]) {
        uint32_t w = BLK;
        const uint64_t c = pl_instr() - i0;
        int ne = 0;
        for (g = 0; g < PL_NSLOT; g++)
            if (pl_job_in.want[g] && pl_job_in.q[g].eng != PL_OURS)
                ne += 1 + (pl_job_in.q[g].old != PL_OURS);
        if (ne < 9 && c > pl_cmax[ne])
            pl_cmax[ne] = c;
        pl_ci += c;
        pl_cn += w;
    }
#endif
}

/* THE STRING MACHINE'S CHORDS ON THE TUNING (Evan, 2026-11-22, as the strings): each chord note's 12-tone step k over
 * drone g's set note moved to the Tuning's note nearest its just size (dr_tun_over, as the partner's interval); worked
 * out again only when what dr_tun_over reads changes: the sound's Tuning, this drone's set note and drone I's (a
 * moving Tuning, Just or Shruti, is built on drone I's: the review of #130 found drone II's chord left on its old root),
 * all from base[] as dr_tun_over (a gesture moving par[] changes nothing here) */
static void pl_tune(int g, float *tun)
{
    static const int16_t JUST[12] = {0, 112, 204, 316, 386, 498, 590, 702, 814, 884, 1018, 1088};
    static int16_t key_t[2] = {-1, -1}, key_p[2], key_1[2];
    static float memo[2][18];
    const int t = base[P_TUNING], p = base[DR_GP(g & 1, GP_PITCH)], p1 = base[DR_GP(0, GP_PITCH)];
    int k;
    if (key_t[g & 1] != t || key_p[g & 1] != p || key_1[g & 1] != p1) {
        key_t[g & 1] = (int16_t)t;
        key_p[g & 1] = (int16_t)p;
        key_1[g & 1] = (int16_t)p1;
        for (k = 0; k < 18; k++)
            memo[g & 1][k] = dr_tun_over(g, (float)k, JUST[k % 12] + 1200 * (k / 12)) - (float)k;
    }
    for (k = 0; k < 18; k++)
        tun[k] = memo[g & 1][k];
}

static void nz_after(int g, int ran)        /* (CPU0, no job out) drone g's noise source's part of pl_after (slot 2 + g) */
{
    const int z = 2 + g;
    pl_req_t *q = &pl_job_in.q[z];
    int s;
    if (ran)
        pl_fill[z] += pl_job_in.want[z];
    if (nz_thru[g] && (nz_last[g] == PL_OURS || nz_last[g] == nz_want(g)))
        nz_thru[g] = 0;                     /* through ours: there (the new one fades in now), or back to where it was */
    s = nz_sel(g);
    if (s && s != nz_last[g] && nz_last[g] != PL_OURS && pl_nzx1[g] > 0.0f && nz_old[g] == PL_OURS &&
        pl_load() + PL_ECOST[s] > PL_BUDGET) {
        nz_thru[g] = 1;                     /* the job's budget: through ours, each half over half the time */
        nz_ft[g] *= 0.5f;
        s = PL_OURS;
    }
    if (nz_quiet(g))
        nz_slept[g] = 1;
    else if (!s || nz_last[g] != PL_OURS)
        nz_slept[g] = 0;                    /* ours heard, or an engine on: a change crossfades as before */
    else if (nz_slept[g]) {
        nz_slept[g] = 0;
        nz_wake[g] = 1;                     /* woken from silence: straight in once there (below) */
    }
    if (s && s != nz_last[g]) {
        if (nz_last[g] != PL_OURS && pl_nzx1[g] > 0.0f) {   /* Filtered to Particle or back: the job crossfades them,
                                                             * from the louder one if one was still on its way */
            nz_old[g] = nz_old[g] != PL_OURS && nz_xf[g] < 0.5f ? nz_old[g] : nz_last[g];
            nz_xf[g] = 0.0f;
            nz_xs[g] = 1.0f / (nz_ft[g] * DR_SR);
        }
        nz_last[g] = (uint8_t)s;
    }
    pl_nzx1[g] = s && pl_fill[z] >= BLK ? (nz_wake[g] ? 1.0f : fm_minf(pl_nzx1[g] + (float)BLK / (nz_ft[g] * DR_SR), 1.0f))
                                        : fm_maxf(pl_nzx1[g] - (float)BLK / (nz_ft[g] * DR_SR), 0.0f);
    if (!s || pl_fill[z] >= BLK)
        nz_wake[g] = 0;
    if (!s && pl_nzx1[g] <= 0.0f) {         /* ours alone: nothing made, nothing kept */
        nz_last[g] = nz_old[g] = PL_OURS;
        pl_r[z] += pl_fill[z];
        pl_fill[z] = 0;
    }
    q->eng = nz_last[g];
    q->old = nz_old[g];
    q->x = nz_xf[g];
    q->xs = nz_xs[g];
    q->note = pl_note[g] + 12.0f * pfs[P_NZ_OCT_0 + g];
    while (q->note < 48.0f)                 /* no lower than C3, by octaves (ledger 172): below, its energy is under */
        q->note += 12.0f;                   /* 200 Hz, heard 4-30 dB under our white noise, and it clipped */
    q->g_new = nz_mk(g, nz_last[g]) * nz_nt(nz_last[g], q->note);
    q->g_old = nz_mk(g, nz_old[g]) * nz_nt(nz_old[g], q->note);
    pl_job_in.w[z] = pl_r[z] + pl_fill[z];
    pl_job_in.want[z] = nz_last[g] == PL_OURS ? 0u : PL_RING - pl_fill[z] < BLK ? PL_RING - pl_fill[z] : BLK;
    if (nz_old[g] != PL_OURS) {             /* the crossfade moves on by what this job renders */
        nz_xf[g] += (float)pl_job_in.want[z] * nz_xs[g];
        if (nz_xf[g] >= 1.0f)
            nz_old[g] = PL_OURS;
    }
    nz_knobs(g, nz_last[g], &q->timbre, &q->morph, &q->harm);
    nz_knobs(g, nz_old[g], &q->o_timbre, &q->o_morph, &q->o_harm);
}

static void pl_after(int ran)               /* (CPU0, no job out) what the job made counted; the next job's asked */
{
    int g;
    for (g = 0; g < 2; g++) {
        if (ran)
            pl_fill[g] += pl_job_in.want[g];
        pl_req_t *q = &pl_job_in.q[g];
        const int h = g ^ 1;
        int s;
        if (pl_thru[g] && (pl_last[g] == PL_OURS || pl_last[g] == pl_want(g)))
            pl_thru[g] = 0;                 /* through ours: there (the new one fades in now), or back to where it was */
        s = pl_sel(g);
        if (pl_wait[g] > 0.0f)
            pl_wait[g] -= (float)BLK;
        if (!s || s == pl_last[g])
            pl_wait[g] = 0.0f;
        if (s && s != pl_last[g]) {
            int now = 1;
            if (pl_last[g] != PL_OURS && pl_x[g] > 0.0f) {   /* engine to engine: the job crossfades them */
                const float win = pl_wait[g] > 0.0f ? pl_wait[g] : pl_ft[g] * DR_SR;
                /* (drone I is asked first: for drone II, what drone I's job renders now, its last block of a fade
                 * included; for drone I, drone II's state as its job will start) */
                const int h_two = h < g ? pl_job_in.q[h].old != PL_OURS : pl_old[h] != PL_OURS;
                if (h_two && pl_old[g] == PL_OURS) {
                    /* THE DRONES TAKE TURNS (Evan, 2026-11-22): the other drone is crossfading two engines too; four
                     * at once fill the second core's block (a scene changing both: 3.3 ms of 5.8, late blocks). This
                     * one waits: the other's fade finishes by half this one's time, then this one fades over the
                     * rest, so both are through when this one would have been. Three engines at most. */
                    if (pl_wait[g] <= 0.0f) {
                        const float half = win * 0.5f, left = (1.0f - pl_xf[h]) / pl_xs[h];
                        pl_wait[g] = win;
                        if (left > half)
                            pl_xs[h] = (1.0f - pl_xf[h]) / half;
                    }
                    now = 0;
                } else if (pl_old[g] == PL_OURS && pl_load() + PL_ECOST[s] > PL_BUDGET) {
                    /* the job's budget: through ours, each half over half the time left */
                    pl_thru[g] = 1;
                    pl_fs[g] = 2.0f / (win > PL_FADE_MIN_S * DR_SR ? win : PL_FADE_MIN_S * DR_SR);
                    pl_wait[g] = 0.0f;
                    now = 0;
                } else {                    /* a third before the last is through: from the louder of the two */
                    const float t = win > PL_FADE_MIN_S * DR_SR ? win : PL_FADE_MIN_S * DR_SR;
                    pl_old[g] = pl_old[g] != PL_OURS && pl_xf[g] < 0.5f ? pl_old[g] : pl_last[g];
                    pl_xf[g] = 0.0f;
                    pl_xs[g] = 1.0f / t;
                    pl_wait[g] = 0.0f;
                }
            }
            if (now)
                pl_last[g] = (uint8_t)s;
        }
        if (!s && pl_x[g] <= 0.0f) {        /* ours alone: nothing made, nothing kept */
            pl_last[g] = pl_old[g] = PL_OURS;
            pl_r[g] += pl_fill[g];
            pl_fill[g] = 0;
        }
        q->eng = pl_last[g];
        pl_job_in.w[g] = pl_r[g] + pl_fill[g];
        pl_job_in.want[g] = pl_last[g] == PL_OURS ? 0u   /* a block's worth a job at most: the first never takes two */
                          : PL_RING - pl_fill[g] < BLK ? PL_RING - pl_fill[g] : BLK;
        q->old = pl_old[g];
        q->x = pl_xf[g];
        q->xs = pl_xs[g];
        if (pl_old[g] != PL_OURS) {         /* the crossfade moves on by what this job renders */
            pl_xf[g] += (float)pl_job_in.want[g] * pl_xs[g];
            if (pl_xf[g] >= 1.0f)
                pl_old[g] = PL_OURS;
        }
        if (q->eng == PL_STRINGMACH || q->old == PL_STRINGMACH)
            pl_tune(g, q->tun);
        else {                              /* none read it; zeros, so no later engine meets stale offsets */
            int k;
            for (k = 0; k < 18; k++)
                q->tun[k] = 0.0f;
        }
        q->note = pl_note[g];
        q->harm = pfs[P_PL_HARM_0 + g] * 0.01f;   /* as it glides */
        q->timbre = dr_xw[g] * 0.01f;       /* the Osc page's knobs: Wave is Timbre (as X-Wave heard it: the LFO's
                                             * X-Wave send and Wander move it, Evan's engine-aware LFO), Width Morph,
                                             * its LFO a quarter cycle on (row 30(b): the two circle) */
        q->morph = mw_now(g);
        q->o_harm = q->harm;
        q->o_timbre = q->old == PL_ADDITIVE ? pl_add_timbre(q->timbre, q->note) : q->timbre;
        if (q->eng == PL_ADDITIVE)
            q->timbre = pl_add_timbre(q->timbre, q->note);
        q->o_morph = q->morph;
        q->g_new = PL_GAIN[q->eng] * pl_mk(q->eng, q->timbre, q->morph, q->harm, q->note);   /* its knobs as heard */
        q->g_old = PL_GAIN[q->old] * pl_mk(q->old, q->o_timbre, q->morph, q->harm, q->note);
    }
    nz_after(0, ran);
    nz_after(1, ran);
}

int (*dr_pl_hand)(void);                    /* the platform's: hand the job to CPU1 (1 handed; 0 none: here) */
static int pl_out, pl_ran;                  /* CPU0's: a job is out; the last job ran */
void dr_pl_job(uint32_t arg) { (void)arg; pl_job(); }   /* the job (on the second core) */
static void pl_off(void);
int (*dr_c2_hand)(int st, int pl);          /* (OM_PL_EARLY) the platform's: both jobs as one at the block's start */
int (*dr_pl_wait)(void);                    /* (OM_PL_EARLY) the platform's: that job back */
/* OM_PL_EARLY (the stress test, 2026-11-24): the job asked for and handed over at the block's start, with the strings'
 * (one job: the strings', then the engines'), so it renders beside the whole of CPU0's block, not only the effects.
 * The ring then holds one block ahead at a block's start (the drones read it while the job writes the next): a job
 * asks only for what the drones will read next block, never the samples they read now. The host runs it here too. */
static int pl_start(int st)                 /* (CPU0, the block's start, no job out) 1: handed over with the strings'
                                             * job (st: theirs wanted); 0: the strings' alone is the platform's */
{
    int want;
    if (!OM_PL_EARLY)
        return 0;
    if (!pl_active() && !pl_ran) {
        pl_after(0);
        want = 0;
    } else {
        pl_after(pl_ran);
        pl_ran = 0;
        want = 1;
    }
    if (!dr_st_wait) {                      /* the host and the emulator: here, now */
        if (want) {
            pl_job();
            pl_ran = 1;
        }
        return 0;
    }
    if (!want && !st)
        return 0;
    if (want && !dr_st_avail) {             /* no second core: ours (the strings' job is the platform's to refuse) */
        pl_off();
        want = 0;
        if (!st)
            return 0;
    }
    if (dr_c2_hand && dr_c2_hand(st, want)) {
        pl_out = want;
        return 1;
    }
    if (want)
        pl_off();
    return 0;
}
static void pl_mid(void)                    /* (CPU0, after the strings' wait) what the last job made, the next one */
{
    if (OM_PL_EARLY)
        return;
    if (!pl_active() && !pl_ran) {
        pl_after(0);
        return;
    }
    pl_after(pl_ran);
    pl_ran = 0;
    if (!dr_st_wait) {                      /* the host and the emulator: here, now */
        pl_job();
        pl_ran = 1;
    } else if (dr_st_avail && dr_pl_hand && dr_pl_hand()) {
        pl_out = 1;
    } else {
        pl_off();                           /* no second core: ours */
    }
}
static void pl_end(void)                    /* (CPU0, the block's end) the job back */
{
    if (!pl_out)
        return;
    pl_out = 0;
    if ((OM_PL_EARLY && dr_pl_wait ? dr_pl_wait() : dr_st_wait()) < 0) {   /* the second core retired: ours again */
        dr_st_avail = 0;
        pl_off();
        return;
    }
    pl_ran = 1;
}

static void pl_off(void)                    /* (CPU0) the second core gone: ours again, at once */
{
    int g;
    for (g = 0; g < 2; g++) {               /* the noise sources too: our white .. pink */
        pl_nzx1[g] = 0.0f;
        nz_last[g] = nz_old[g] = PL_OURS;
        pl_r[2 + g] += pl_fill[2 + g];
        pl_fill[2 + g] = 0;
        pl_job_in.want[2 + g] = 0;
    }
    for (g = 0; g < 2; g++) {
        pl_x[g] = 0.0f;
        pl_old[g] = PL_OURS;
        pl_wait[g] = 0.0f;
        pl_r[g] += pl_fill[g];
        pl_fill[g] = 0;
        pl_job_in.want[g] = 0;
    }
}
