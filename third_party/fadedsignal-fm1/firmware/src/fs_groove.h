/* SPDX-License-Identifier: GPL-3.0-only */
/* Faded Signal for FM-1: the groove. The 3DS app's engine.c (from Groovebox 3DS) in integers:
 *
 *   tracks   KICK SNARE METAL PERC (synthesised here), HEX (a note) and CHORD (a chord) on Faded Signal's synth
 *   steps    16, swung (50..75 %), the tempo the echo's (fs_bpm); HEX / CHORD steps: their own note and length,
 *            CHORD steps: a played chord's voicing (SEQ REC) or the SHAPE's chord (the last: IN KEY, the scale's)
 *   kits     six: the drums' sounds and the drum bus's character (saturation, the sampler's crush, the lowpass)
 *
 * Runs in the audio ISR (fs_audio, before the voices: its notes start voices for the block). The main loop edits
 * fs_g (bytes: no tearing that matters) and sets fs_play; the ISR reports fs_gstep / fs_gfrac. */
#pragma once

#define G_NT 9u                                 /* tracks (6 until v2.0, 7 until v2.9) */
#define G_NT7 7u                                /* (v2.0 .. v2.8's saves) */
#define G_ND 6u                                 /* the drums (4 until v2.9): KICK SNARE METAL PERC DR5 DR6 */
#define G_NSYN 3u                               /* the synth lanes: HEX, CHORD, FM */
#define G_NS 64u                                /* steps: 4 pages of 16 */
#define G_PS 16u                                /* a page's */
#define G_CHORD_MAX 5u                          /* a played chord's notes (the FM-1 has 8 voices) */
#define G_NKIT 15u                              /* the 15th: the user's samples (when a kit is in the flash) */
#define G_KIT_USER 14u
#define G_VER 8u                                /* 2: 64 steps, HEX / CHORD sounds of their own; 3: the FM lane; 4: DR5 DR6; 5: WARP, per-track sends, GLIDE; 6: HUMANIZE; 7: per-pattern TEMPO; 8: per-pattern PAGE LENGTH */
enum { G_PITCH, G_DECAY, G_COLOR, G_SHAPE, G_VOL, G_PAN, G_NPARAM };
enum { M_KICK, M_SNARE, M_METAL, M_PERC, M_DR5, M_DR6, M_HEX, M_CHORD, M_FM };   /* M_FM: a second HEX, its own sound (FM's) */
static uint32_t g_t7(uint32_t t) { return t < 4u ? t : t + 2u; }   /* a v2.8 track's place now */

typedef struct {                                /* the groove as saved by v3.1 (G_VER 4): 9 tracks, per-lane lengths */
    uint8_t ver, kit, swing, pad0;
    uint16_t mute;
    uint16_t steps[G_NT][4];
    uint8_t pages, snd_ok;
    uint8_t snd[G_NSYN][14];
    uint8_t prm[G_NT][G_NPARAM];
    uint8_t note[G_NSYN][G_NS];
    uint8_t len[G_NSYN][G_NS];
    uint8_t deflen[G_NSYN];
    uint8_t nv[G_NS];
    int8_t iv[G_NS][G_CHORD_MAX];
    uint8_t preset[G_NSYN];
    uint8_t pad[3];
    uint8_t llen[G_NT];
} fs_groove_v4_t;

typedef struct {                                /* the groove as saved by 3.2 (G_VER 5): 9 tracks, WARP / sends / GLIDE */
    uint8_t ver, kit, swing, pad0;
    uint16_t mute;
    uint16_t steps[G_NT][4];
    uint8_t pages, snd_ok;
    uint8_t snd[G_NSYN][14];
    uint8_t prm[G_NT][G_NPARAM];
    uint8_t note[G_NSYN][G_NS];
    uint8_t len[G_NSYN][G_NS];
    uint8_t deflen[G_NSYN];
    uint8_t nv[G_NS];
    int8_t iv[G_NS][G_CHORD_MAX];
    uint8_t preset[G_NSYN];
    uint8_t pad[3];
    uint8_t llen[G_NT];
    uint8_t warp[G_NT];
    uint8_t send_d[G_NT];
    uint8_t send_r[G_NT];
    uint8_t glide[G_NSYN];
} fs_groove_v5_t;

typedef struct {                                /* the groove as saved by 3.3 (G_VER 6): 9 tracks, WARP / sends / GLIDE / HUMANIZE */
    uint8_t ver, kit, swing, pad0;
    uint16_t mute;
    uint16_t steps[G_NT][4];
    uint8_t pages, snd_ok;
    uint8_t snd[G_NSYN][14];
    uint8_t prm[G_NT][G_NPARAM];
    uint8_t note[G_NSYN][G_NS];
    uint8_t len[G_NSYN][G_NS];
    uint8_t deflen[G_NSYN];
    uint8_t nv[G_NS];
    int8_t iv[G_NS][G_CHORD_MAX];
    uint8_t preset[G_NSYN];
    uint8_t pad[3];
    uint8_t llen[G_NT];
    uint8_t warp[G_NT];
    uint8_t send_d[G_NT];
    uint8_t send_r[G_NT];
    uint8_t glide[G_NSYN];
    uint8_t hum[G_NT];
} fs_groove_v6_t;

typedef struct {                                /* the groove as saved by 3.4 (G_VER 7): 9 tracks, WARP / sends / GLIDE / HUMANIZE / per-pattern TEMPO */
    uint8_t ver, kit, swing, pad0;
    uint16_t mute;
    uint16_t steps[G_NT][4];
    uint8_t pages, snd_ok;
    uint8_t snd[G_NSYN][14];
    uint8_t prm[G_NT][G_NPARAM];
    uint8_t note[G_NSYN][G_NS];
    uint8_t len[G_NSYN][G_NS];
    uint8_t deflen[G_NSYN];
    uint8_t nv[G_NS];
    int8_t iv[G_NS][G_CHORD_MAX];
    uint8_t preset[G_NSYN];
    uint8_t pad[3];
    uint8_t llen[G_NT];
    uint8_t warp[G_NT];
    uint8_t send_d[G_NT];
    uint8_t send_r[G_NT];
    uint8_t glide[G_NSYN];
    uint8_t hum[G_NT];
    uint8_t bpm;
} fs_groove_v7_t;

typedef struct {
    uint8_t ver, kit, swing, pad0;
    uint16_t mute;                              /* bit t */
    uint16_t steps[G_NT][4];                    /* page p, bit s: step 16 p + s plays */
    uint8_t pages, snd_ok;                      /* the pattern's length in pages (1..4); snd_ok: bit h, lane h has its sound */
    uint8_t snd[G_NSYN][14];                    /* HEX, CHORD, FM: the synth sound each plays (fs_p's 14) */
    uint8_t prm[G_NT][G_NPARAM];                /* PITCH DECAY COLOR SHAPE VOL PAN, 0..127 */
    uint8_t note[G_NSYN][G_NS];                 /* the synth lanes: the step's note (0 = the track's PITCH) */
    uint8_t len[G_NSYN][G_NS];                  /* ... the step's length in steps (0 = deflen) */
    uint8_t deflen[G_NSYN];
    uint8_t nv[G_NS];                           /* CHORD: a played chord's notes (0 = the SHAPE's chord) */
    int8_t iv[G_NS][G_CHORD_MAX];               /* ... above the step's note */
    uint8_t preset[G_NSYN];                     /* the synth lanes: the preset they play + 1 (0: recorded / the keys') */
    uint8_t pad[3];
    uint8_t llen[G_NT];                         /* (v2.9) each lane's own length in its steps, 1..64 (0: the pattern's) */
    uint8_t warp[G_NT];                         /* (3.2) WARP: the lane's steps spread across one 16-step page */
    uint8_t send_d[G_NT];                       /* (3.2) the lane's delay send, 0..127 */
    uint8_t send_r[G_NT];                       /* (3.2) the lane's reverb send, 0..127 */
    uint8_t glide[G_NSYN];                      /* (3.2) HEX, CHORD, FM: the lane's glide, 0..127 (0: off) */
    uint8_t hum[G_NT];                          /* (3.3) HUMANIZE: the lane's timing and velocity wobble, 0..127 (0: off) */
    uint8_t bpm;                                /* (3.4) the pattern's own tempo, 40..200 (0: follow the global tempo) */
    uint8_t plen[G_NT];                         /* (3.4) each track's page length in steps, 1..16 (0: 16, the whole page) */
} fs_groove_t;
typedef struct {                                /* the groove as saved by v2.0 .. v2.8 (G_VER 3): 7 tracks */
    uint8_t ver, kit, swing, mute;
    uint16_t steps[G_NT7][4];
    uint8_t pages, snd_ok;
    uint8_t snd[G_NSYN][14];
    uint8_t prm[G_NT7][G_NPARAM];
    uint8_t note[G_NSYN][G_NS], len[G_NSYN][G_NS], deflen[G_NSYN], nv[G_NS];
    int8_t iv[G_NS][G_CHORD_MAX];
    uint8_t preset[G_NSYN];
    uint8_t pad[3];
} fs_groove_v3_t;
/* (v2.9) an array of [7][row] saved by v2.8, widened in place to [9][row] (DR5 DR6 empty): rows[] the arrays in turn
 * (each [7][rows[j]]), then tail bytes as they are. The buffer must have room for the wider layout */
static void g_mv(void *dst, const void *src, uint32_t n)   /* memmove (the device's libc has none) */
{
    uint8_t *d = (uint8_t *)dst; const uint8_t *s = (const uint8_t *)src;
    if (d == s || !n) return;
    if (d < s) while (n--) *d++ = *s++;
    else { d += n; s += n; while (n--) *--d = *--s; }
}
#define memmove g_mv
static void g_widen(uint8_t *b, const uint16_t *rows, uint32_t na, uint32_t tail)
{
    uint32_t j, o7 = 0, o9 = 0;
    for (j = 0; j < na; j++) { o7 += G_NT7 * rows[j]; o9 += G_NT * rows[j]; }
    memmove(b + o9, b + o7, tail);
    for (j = na; j-- > 0;) {
        uint32_t r = rows[j];
        o7 -= G_NT7 * r; o9 -= G_NT * r;
        memmove(b + o9 + 6u * r, b + o7 + 4u * r, 3u * r);
        memmove(b + o9, b + o7, 4u * r);
        memset(b + o9 + 4u * r, 0, 2u * r);
    }
}
typedef struct {                                /* the groove as saved up to v1.9 (G_VER 2): 6 tracks, 2 synth lanes */
    uint8_t ver, kit, swing, mute;
    uint16_t steps[6][4];
    uint8_t pages, snd_ok;
    uint8_t snd[2][14];
    uint8_t prm[6][G_NPARAM];
    uint8_t note[2][G_NS], len[2][G_NS], deflen[2], nv[G_NS];
    int8_t iv[G_NS][G_CHORD_MAX];
    uint8_t pad[2];
} fs_groove_v2_t;
static fs_groove_t fs_g;
static uint32_t g_on(uint32_t t, uint32_t s) { return fs_g.steps[t][s >> 4] >> (s & 15u) & 1u; }
static void g_set(uint32_t t, uint32_t s, uint32_t on)
{
    if (on) fs_g.steps[t][s >> 4] |= (uint16_t)(1u << (s & 15u));
    else fs_g.steps[t][s >> 4] &= (uint16_t)~(1u << (s & 15u));
}
static uint32_t g_plen(uint32_t t) { uint32_t p = fs_g.plen[t]; return p >= 1u && p <= G_PS ? p : G_PS; }   /* (3.4) the track's page length in steps */
static uint32_t g_len(void) { return (fs_g.pages < 1u ? 1u : fs_g.pages > 4u ? 4u : fs_g.pages) * G_PS; }   /* (the pattern: its pages of 16) */
static uint32_t g_llen(uint32_t t) { uint32_t l = fs_g.llen[t]; return l && l <= G_NS ? l : (fs_g.pages < 1u ? 1u : fs_g.pages > 4u ? 4u : fs_g.pages) * g_plen(t); }   /* (v2.9) a lane's length: its own, else its pages of its page length */

/* p-locks: a step's own PITCH DECAY COLOR SHAPE VOL PAN (0 = the track's, else the value + 1). Saved apart (blob 2), so a
 * groove from before them loads as it was. */
#define G_NLK 6u                                /* PITCH DECAY COLOR SHAPE VOL PAN */
#define FS_LK_MAGIC 0x4B4C5346u                 /* "FSLK": blob 2 is the locks only with it (not another firmware's data) */
static struct { uint32_t magic; uint8_t lk[G_NT][G_NS][G_NLK]; } fs_lkf __attribute__((section(".pool")));   /* (v2.9: in the pool, RAM's short) */
#define LKF7_SIZE (4u + G_NT7 * G_NS * G_NLK)   /* (v2.8's blob 2) */
static const uint16_t LK_ROWS[1] = {G_NS * G_NLK};
/* (v2.5) each step's CHANCE, VELO, NUDGE and RATCH: blob 5, apart, so the saves above keep their sizes.
 *   cha  0 always; 1..99 that %; 100.. the loop's A:B, B 2..8 (1:2 2:2 1:3 .. 8:8: plays on pass A of every B)
 *   vel  0 full; 1..127 the hit's level ((v / 127)^2)
 *   nud  -11..11: 24ths of the lane's step, early or late
 *   rat  0, 1 one hit; 2..4 that many, even across the step */
#define FS_ST_MAGIC 0x32535346u                 /* "FSS2" (the test build's "FSST": chance coded otherwise) */
#define G_NCHA (100u + 35u)
static void g_cha_ab(uint32_t c, uint32_t *a, uint32_t *b)   /* c 100..: its A and B */
{
    uint32_t i = c - 100u;
    *b = 2u;
    while (i >= *b) { i -= *b; (*b)++; }
    *a = i + 1u;
}
static struct { uint32_t magic; int8_t nud[G_NT][G_NS]; uint8_t cha[G_NT][G_NS], vel[G_NT][G_NS], rat[G_NT][G_NS];
                uint8_t lcha[G_NT], pad; } fs_stx __attribute__((section(".pool")));   /* lcha: the lane's CHANCE (a step's own, when set, wins) */
#define STX7_SIZE (4u + 4u * G_NT7 * G_NS + G_NT7 + 1u)   /* (v2.8's blob 5) */
static const uint16_t STX_ROWS[5] = {G_NS, G_NS, G_NS, G_NS, 1};   /* nud cha vel rat lcha, then pad (after the magic) */
static void g_stx_widen(uint8_t *b) { g_widen(b + 4, STX_ROWS, 5, 1); }   /* a v2.8 fs_stx image in place */
static void g_lk_widen(uint8_t *lk) { g_widen(lk, LK_ROWS, 1, 0); }       /* a v2.8 [7][64][6] in place */
static void fs_stx_clear(void)
{
    uint8_t *b = (uint8_t *)&fs_stx; uint32_t i;
    for (i = 0; i < sizeof fs_stx; i++) b[i] = 0;
    fs_stx.magic = FS_ST_MAGIC;
}
static void fs_stx_check(void)
{
    uint32_t t, s;
    for (t = 0; t < G_NT; t++) for (s = 0; s < G_NS; s++) {
        if (fs_stx.nud[t][s] < -11 || fs_stx.nud[t][s] > 11) fs_stx.nud[t][s] = 0;
        if (fs_stx.cha[t][s] >= G_NCHA) fs_stx.cha[t][s] = 0;
        if (fs_stx.vel[t][s] > 127u) fs_stx.vel[t][s] = 0;
        if (fs_stx.rat[t][s] > 4u) fs_stx.rat[t][s] = 0;
    }
    for (t = 0; t < G_NT; t++) if (fs_stx.lcha[t] >= G_NCHA) fs_stx.lcha[t] = 0;
}
#define fs_lk fs_lkf.lk
static uint32_t g_locked(uint32_t t, uint32_t s)
{
    uint32_t k;
    for (k = 0; k < G_NLK; k++) if (fs_lk[t][s][k]) return 1;
    return 0;
}
static void g_unlock(uint32_t t, uint32_t s)
{
    uint32_t k;
    for (k = 0; k < G_NLK; k++) fs_lk[t][s][k] = 0;
    fs_stx.nud[t][s] = 0; fs_stx.cha[t][s] = fs_stx.vel[t][s] = fs_stx.rat[t][s] = 0;   /* (and its step settings) */
}
static uint32_t g_live_hit;                     /* (v2.9) a drum struck on the keys: the track's own six, no step's locks */
static void g_params(uint32_t t, uint32_t s, uint8_t *p)   /* the track's six, with the step's locks */
{
    uint32_t k;
    for (k = 0; k < G_NPARAM; k++) p[k] = fs_g.prm[t][k];
    if (g_live_hit) return;
    for (k = 0; k < G_NLK; k++) if (fs_lk[t][s][k]) p[k] = (uint8_t)(fs_lk[t][s][k] - 1u);
}
static void fs_lk_check(void)
{
    uint32_t t, s, k;
    for (t = 0; t < G_NT; t++) for (s = 0; s < G_NS; s++) for (k = 0; k < G_NLK; k++) if (fs_lk[t][s][k] > 128u) fs_lk[t][s][k] = 0;
}
static volatile uint32_t fs_play;               /* the main loop: the groove runs */
static volatile int32_t fs_gstep = -1;          /* the ISR: the step now (-1 = stopped) */
static volatile uint32_t fs_gfrac;              /* ... and how far into it, 0..1023 */
/* each lane's speed (Model:Cycles-style): it steps every G_DIV 32nds, 2x .. 1/8. Saved apart (blob 3). */
#define G_NSPD 5u
static const uint8_t G_DIV[G_NSPD] = {1, 2, 4, 8, 16};
static const char *const G_SPD_NAME[G_NSPD] = {"2X", "1X", "1/2", "1/4", "1/8"};
#define FS_LANE_MAGIC 0x4E4C5346u               /* "FSLN" */
static struct { uint32_t magic; uint8_t spd[G_NT], eng[G_NSYN]; } fs_lane = {FS_LANE_MAGIC, {1, 1, 1, 1, 1, 1, 1, 1, 1}, {0, 0, 1}};   /* eng: the synth lanes' engines */
typedef struct { uint32_t magic; uint8_t spd[6], eng[2]; } fs_lane_v2_t;   /* (as saved up to v1.9) */
typedef struct { uint32_t magic; uint8_t spd[G_NT7], eng[G_NSYN], pad[2]; } fs_lane_v3_t;   /* (v2.0 .. v2.8) */
static void g_lane_from_v3(const fs_lane_v3_t *o)
{
    uint32_t t;
    fs_lane.magic = FS_LANE_MAGIC;
    for (t = 0; t < G_NT; t++) fs_lane.spd[t] = 1;
    for (t = 0; t < G_NT7; t++) fs_lane.spd[g_t7(t)] = o->spd[t];
    for (t = 0; t < G_NSYN; t++) fs_lane.eng[t] = o->eng[t];
}
static uint32_t g_div(uint32_t t) { return G_DIV[fs_lane.spd[t] < G_NSPD ? fs_lane.spd[t] : 1u]; }
static volatile int32_t fs_tstep[G_NT] = {-1, -1, -1, -1, -1, -1, -1, -1, -1};   /* the ISR: each lane's step now */
static volatile int32_t fs_gq = -1;             /* the ISR: 32nds since PLAY */
static volatile uint32_t fs_qfrac;              /* ... how far into the 32nd, 0..1023 */
static volatile int8_t fs_skip[G_NT] = {-1, -1, -1, -1, -1, -1, -1, -1, -1};   /* a step not to play once (just played live) */
static volatile uint8_t fs_dia_root = 2, fs_dia_n = 7;   /* IN KEY's scale (the main loop's key and scale) */
static volatile uint8_t fs_dia_iv[7] = {0, 2, 3, 5, 7, 9, 10};

/* ---- the kits (engine.c's KITS) */
typedef struct {
    const char *name;
    uint8_t p[4][G_NPARAM];                     /* KICK SNARE METAL PERC */
    int32_t drive, back;                        /* Q16: the saturation, and 1.3 / drive after it */
    uint8_t bits, hold;                         /* the sampler's bits, its sample hold */
    uint16_t det;                               /* Q16: random pitch a hit */
} fs_kit_t;
static const fs_kit_t FS_KIT[G_NKIT] = {
    {"DUSTY MPC", {{28, 75, 45, 45, 115, 64}, {40, 48, 72, 35, 95, 62}, {60, 18, 40, 35, 55, 80}, {45, 40, 55, 40, 70, 44}},
     104858, 53248, 12, 0, 393},
    {"TAPE 808", {{18, 105, 25, 15, 120, 64}, {55, 45, 90, 55, 85, 64}, {70, 14, 55, 20, 50, 84}, {70, 35, 20, 20, 70, 40}},
     78643, 70997, 16, 0, 786},
    {"LO-FI RIM", {{35, 55, 50, 60, 110, 64}, {95, 18, 15, 80, 85, 58}, {50, 22, 30, 70, 55, 76}, {85, 25, 60, 10, 65, 46}},
     117965, 47332, 9, 1, 524},
    {"MUFFLED", {{30, 80, 55, 70, 120, 64}, {45, 60, 80, 90, 100, 64}, {64, 30, 70, 45, 60, 80}, {40, 50, 45, 50, 75, 44}},
     157286, 35499, 11, 0, 262},
    {"FIELD REC", {{25, 60, 20, 10, 100, 64}, {50, 80, 95, 25, 70, 60}, {40, 40, 20, 90, 45, 82}, {60, 30, 30, 30, 70, 40}},
     65536, 65536, 14, 0, 983},
    {"CLEAN", {{30, 70, 60, 30, 110, 64}, {50, 55, 75, 70, 95, 64}, {64, 25, 80, 20, 70, 76}, {50, 50, 50, 40, 85, 48}},
     65536, 65536, 16, 0, 0},
    /* v1.8: eight more (back = 1.3 / drive, Q16) */
    {"BROKEN 909", {{40, 65, 70, 60, 115, 64}, {60, 40, 65, 95, 90, 62}, {85, 10, 90, 15, 55, 80}, {55, 30, 40, 30, 65, 46}},
     91750, 60855, 14, 0, 200},
    {"VHS DUB", {{15, 120, 35, 40, 120, 64}, {35, 90, 60, 30, 80, 60}, {50, 45, 25, 70, 45, 82}, {30, 80, 70, 60, 75, 42}},
     117965, 47332, 10, 1, 1100},
    {"CHIP 8BIT", {{50, 40, 90, 90, 110, 64}, {90, 25, 30, 100, 85, 64}, {100, 8, 100, 0, 50, 78}, {100, 20, 90, 110, 70, 48}},
     65536, 65536, 6, 2, 0},
    {"BRUSHES", {{22, 55, 20, 10, 112, 64}, {30, 100, 120, 20, 102, 56}, {30, 60, 15, 120, 40, 86}, {40, 35, 15, 20, 60, 44}},
     65536, 65536, 16, 0, 262},
    {"INDUSTRIAL", {{35, 70, 90, 127, 120, 64}, {70, 50, 110, 70, 100, 64}, {20, 70, 110, 100, 70, 74}, {20, 60, 127, 100, 80, 50}},
     196608, 28399, 12, 0, 300},
    {"SUB 808", {{10, 127, 15, 20, 112, 64}, {65, 35, 95, 60, 80, 64}, {90, 6, 85, 10, 55, 84}, {75, 15, 40, 15, 60, 40}},
     72090, 77455, 16, 0, 0},
    {"WOODEN", {{55, 25, 30, 20, 118, 64}, {100, 15, 10, 40, 92, 60}, {75, 12, 20, 5, 55, 80}, {95, 30, 50, 70, 102, 46}},
     65536, 65536, 15, 0, 500},
    {"DREAMY", {{25, 90, 30, 30, 105, 64}, {40, 110, 85, 15, 70, 58}, {55, 90, 30, 110, 40, 84}, {45, 90, 60, 50, 65, 42}},
     85197, 65536, 13, 0, 1500},
    /* (v2.6) the user's: PITCH as recorded at 64, DECAY 127 the whole sample, COLOR open, SHAPE no drive */
    {"USER KIT", {{64, 127, 127, 0, 112, 64}, {64, 127, 127, 0, 100, 64}, {64, 127, 127, 0, 80, 64}, {64, 127, 127, 0, 85, 64}},
     65536, 65536, 16, 0, 0},
};
/* ---- the user's sample kit: KIT_AT in the flash (the kit page on the flasher site writes it over USB, the backup
 * protocol's regions), read where it is through the plain XIP window. A 256-byte header, then 16-bit mono samples */
#define UK_MAGIC 0x544B5346u                    /* "FSKT" */
#define UK_HDR 256u
typedef struct { uint32_t off, len; char name[8]; } uk_smp_t;   /* off: bytes after the header; len: samples */
typedef struct { uint32_t magic; uint16_t ver, rate; uint32_t data_len, crc; char name[12]; uk_smp_t s[G_ND]; } uk_hdr_t;   /* ver 1: 4 samples, (v2.9) 2: 6 */
/* (v2.9) DR5 (a clap) and DR6 (a tom) on the kits, PITCH DECAY COLOR SHAPE VOL PAN; the user's kit: its samples 5 and 6 */
static const uint8_t FS_KIT_X[2][G_NPARAM] = {{55, 45, 70, 50, 88, 70}, {40, 60, 30, 25, 95, 52}};
static const uint8_t FS_KIT_XU[G_NPARAM] = {64, 127, 127, 0, 85, 64};
#ifndef KIT_SECT
#define KIT_SECT 0u                             /* (a board without the area: no user kit) */
#endif
#ifdef DINGHY_HOST
static uint8_t host_ukit[KIT_SECT ? KIT_SECT * 0x1000u : 4u];   /* (the host's flash: its tests write it) */
#define UK_PTR ((const uint8_t *)host_ukit)
#elif defined(KIT_AT)
#define UK_PTR fm1_xip_ptr(KIT_AT)
#else
#define UK_PTR ((const uint8_t *)0)                 /* (no kit area: g_uk_check stops first) */
#endif
static uint8_t g_uk_ok;
static uk_hdr_t g_uk;
static char g_uk_name[13];
static void g_uk_check(void)                     /* at power-on: a kit whole and ours, or none */
{
    const uint8_t *p = UK_PTR;
    uint32_t i, c = 0xFFFFFFFFu, k;
    g_uk_ok = 0;
    if (!KIT_SECT) return;
    for (i = 0; i < sizeof g_uk; i++) ((uint8_t *)&g_uk)[i] = p[i];
    if (g_uk.magic != UK_MAGIC || (g_uk.ver != 1u && g_uk.ver != 2u) || (g_uk.rate != 22050u && g_uk.rate != 44100u && g_uk.rate != 11025u) ||
        g_uk.data_len > KIT_SECT * 0x1000u - UK_HDR || (g_uk.data_len & 1u))
        return;
    if (g_uk.ver == 1u) for (i = 4; i < G_ND; i++) { g_uk.s[i].off = 0; g_uk.s[i].len = 0; }   /* (a kit of four) */
    for (i = 0; i < G_ND; i++)
        if ((g_uk.s[i].off & 1u) || g_uk.s[i].off > g_uk.data_len || g_uk.s[i].len > (g_uk.data_len - g_uk.s[i].off) / 2u) return;
    for (i = 0; i < g_uk.data_len; i++) {
        c ^= p[UK_HDR + i];
        for (k = 0; k < 8u; k++) c = c & 1u ? (c >> 1) ^ 0xEDB88320u : c >> 1;
    }
    if (~c != g_uk.crc) return;
    for (i = 0; i < 12u && g_uk.name[i] >= ' ' && g_uk.name[i] < 127; i++) g_uk_name[i] = g_uk.name[i];
    g_uk_name[i] = 0;
    if (!i) { const char *d = "USER KIT"; for (i = 0; d[i]; i++) g_uk_name[i] = d[i]; g_uk_name[i] = 0; }
    g_uk_ok = 1;
}
static const char *g_kit_name(uint32_t k) { k %= G_NKIT; return k == G_KIT_USER && g_uk_ok ? g_uk_name : FS_KIT[k].name; }
static uint32_t g_kit_step(uint32_t k, int32_t e)   /* PRESETS on GROOVE: the next kit (the user's only when there is one) */
{
    uint32_t n = g_uk_ok ? G_NKIT : G_NKIT - 1u;
    if (k >= n) k = 0;
    return (uint32_t)(((int32_t)k + e) % (int32_t)n + (int32_t)n) % n;
}
static void fs_groove_kit(uint32_t k)            /* the kit's drum sounds */
{
    uint32_t t, j;
    fs_g.kit = (uint8_t)(k % G_NKIT);
    for (t = 0; t < 4u; t++) for (j = 0; j < G_NPARAM; j++) fs_g.prm[t][j] = FS_KIT[fs_g.kit].p[t][j];
    for (t = 0; t < 2u; t++) for (j = 0; j < G_NPARAM; j++) fs_g.prm[M_DR5 + t][j] = fs_g.kit == G_KIT_USER ? FS_KIT_XU[j] : FS_KIT_X[t][j];
}

/* the 3DS app's default pattern: a hazy little line in D dorian */
static void fs_groove_default(void)
{
    static const uint8_t DEF[G_NT][G_NPARAM] = {
        {30, 70, 40, 40, 110, 64}, {45, 50, 70, 40, 90, 64}, {64, 20, 50, 30, 55, 80},
        {50, 45, 50, 40, 70, 44}, {55, 45, 70, 50, 88, 70}, {40, 60, 30, 25, 95, 52},
        {62, 45, 64, 64, 90, 64}, {50, 100, 64, 127, 80, 64}, {69, 60, 64, 64, 85, 72}};
    static const char *const GRID[G_NT] = {
        "x......x..x.....", "....x.......x...", "x.x.x.x.x.x.x.x.",
        ".......x.....x..", "................", "................",
        "x...x..x..x...x.", "x.......x.......", "................"};
    uint8_t *b = (uint8_t *)&fs_g;
    uint32_t i, t, s;
    for (i = 0; i < sizeof fs_g; i++) b[i] = 0;
    fs_g.ver = G_VER; fs_g.swing = 60; fs_g.pages = 1;
    for (t = 0; t < G_NT; t++) {
        for (i = 0; i < G_NPARAM; i++) fs_g.prm[t][i] = DEF[t][i];
        for (s = 0; s < G_PS; s++) if (GRID[t][s] == 'x') g_set(t, s, 1);
    }
    fs_g.note[0][4] = 65; fs_g.note[0][7] = 69; fs_g.note[0][10] = 67; fs_g.note[0][14] = 64;
    fs_g.note[1][8] = 48;                       /* C maj7 in D dorian */
    fs_g.deflen[0] = 2; fs_g.deflen[1] = 8; fs_g.deflen[2] = 2;
    fs_g.len[0][0] = 3; fs_g.len[0][4] = 2; fs_g.len[0][7] = 3; fs_g.len[0][10] = 4; fs_g.len[0][14] = 2;
    fs_g.len[1][0] = 8; fs_g.len[1][8] = 8;
    fs_groove_kit(0);
}
/* a groove saved by v1.9 or before (6 tracks): into this one, the FM lane empty (its sound: faded.c's default) */
static void fs_groove_from_v2(const fs_groove_v2_t *o)
{
    uint32_t t, k, s;
    fs_groove_default();
    for (t = 0; t < G_NT; t++) for (k = 0; k < 4u; k++) fs_g.steps[t][k] = 0;   /* (the default's steps off) */
    fs_g.kit = o->kit; fs_g.swing = o->swing; fs_g.pages = o->pages; fs_g.snd_ok = o->snd_ok & 3u;
    fs_g.mute = 0;
    for (t = 0; t < 6u; t++) {
        fs_g.mute |= (uint16_t)((o->mute >> t & 1u) << g_t7(t));
        for (k = 0; k < 4u; k++) fs_g.steps[g_t7(t)][k] = o->steps[t][k];
        for (k = 0; k < G_NPARAM; k++) fs_g.prm[g_t7(t)][k] = o->prm[t][k];
    }
    for (t = 0; t < 2u; t++) {
        for (k = 0; k < 14u; k++) fs_g.snd[t][k] = o->snd[t][k];
        for (s = 0; s < G_NS; s++) { fs_g.note[t][s] = o->note[t][s]; fs_g.len[t][s] = o->len[t][s]; }
        fs_g.deflen[t] = o->deflen[t];
        fs_g.preset[t] = o->pad[t];
    }
    for (s = 0; s < G_NS; s++) { fs_g.nv[s] = o->nv[s]; for (k = 0; k < G_CHORD_MAX; k++) fs_g.iv[s][k] = o->iv[s][k]; }
}
/* (v2.9) a groove saved by v2.0 .. v2.8 (7 tracks) into g: DR5 and DR6 come in empty, with the kit's sounds */
static void g_groove_from_v3(fs_groove_t *g, const fs_groove_v3_t *o)
{
    uint32_t t, k, s;
    memset(g, 0, sizeof *g);
    g->ver = G_VER; g->kit = o->kit; g->swing = o->swing; g->pages = o->pages; g->snd_ok = o->snd_ok;
    for (t = 0; t < G_NT7; t++) {
        g->mute |= (uint16_t)((o->mute >> t & 1u) << g_t7(t));
        for (k = 0; k < 4u; k++) g->steps[g_t7(t)][k] = o->steps[t][k];
        for (k = 0; k < G_NPARAM; k++) g->prm[g_t7(t)][k] = o->prm[t][k];
    }
    for (t = 0; t < 2u; t++) for (k = 0; k < G_NPARAM; k++) g->prm[M_DR5 + t][k] = (g->kit % G_NKIT) == G_KIT_USER ? FS_KIT_XU[k] : FS_KIT_X[t][k];
    for (t = 0; t < G_NSYN; t++) {
        for (k = 0; k < 14u; k++) g->snd[t][k] = o->snd[t][k];
        for (s = 0; s < G_NS; s++) { g->note[t][s] = o->note[t][s]; g->len[t][s] = o->len[t][s]; }
        g->deflen[t] = o->deflen[t];
        g->preset[t] = o->preset[t];
    }
    for (s = 0; s < G_NS; s++) { g->nv[s] = o->nv[s]; for (k = 0; k < G_CHORD_MAX; k++) g->iv[s][k] = o->iv[s][k]; }
}
/* (3.2) the sends of a groove that never had them: the synth lanes take the song's SPACE, the drums no delay and
 * the same small reverb they always had (8 x 516 = 4128, near the old fixed 3932) */
static void g_sends_default(fs_groove_t *g, uint8_t space)
{
    uint32_t t;
    (void)space;   /* (3.4.1) the FX sends default to 0 (off): no delay or reverb until the mixer turns it up */
    for (t = 0; t < G_NT; t++) { g->send_d[t] = 0; g->send_r[t] = 0; }
}
/* (3.2) a groove saved by v3.1 (G_VER 4) into g: WARP and GLIDE off, the sends from the song's SPACE */
static void g_groove_from_v4(fs_groove_t *g, const fs_groove_v4_t *o, uint8_t space)
{
    uint32_t i, t;
    uint8_t *d = (uint8_t *)g;
    const uint8_t *s = (const uint8_t *)o;
    for (i = 0; i < sizeof *o; i++) d[i] = s[i];   /* (v4 is the new struct's head: a prefix copy) */
    g->ver = G_VER;
    for (t = 0; t < G_NT; t++) g->warp[t] = 0;
    for (t = 0; t < G_NSYN; t++) g->glide[t] = 0;
    for (t = 0; t < G_NT; t++) g->hum[t] = 0;   /* (3.3) HUMANIZE off */
    g->bpm = 0;   /* (3.4) follow the global tempo */
    for (t = 0; t < G_NT; t++) g->plen[t] = 0;   /* (3.4) every track: the whole 16-step page */
    g_sends_default(g, space);
}
/* (3.3) a groove saved by 3.2 (G_VER 5) into g: HUMANIZE off */
static void g_groove_from_v5(fs_groove_t *g, const fs_groove_v5_t *o)
{
    uint32_t i, t;
    uint8_t *d = (uint8_t *)g;
    const uint8_t *s = (const uint8_t *)o;
    for (i = 0; i < sizeof *o; i++) d[i] = s[i];   /* (v5 is the new struct's head: a prefix copy) */
    g->ver = G_VER;
    for (t = 0; t < G_NT; t++) g->hum[t] = 0;
    g->bpm = 0;   /* (3.4) follow the global tempo */
    for (t = 0; t < G_NT; t++) g->plen[t] = 0;   /* (3.4) every track: the whole 16-step page */
}
/* (3.4) a groove saved by 3.3 (G_VER 6) into g: the tempo follows the global one */
static void g_groove_from_v6(fs_groove_t *g, const fs_groove_v6_t *o)
{
    uint32_t i, t;
    uint8_t *d = (uint8_t *)g;
    const uint8_t *s = (const uint8_t *)o;
    for (i = 0; i < sizeof *o; i++) d[i] = s[i];   /* (v6 is the new struct's head: a prefix copy) */
    g->ver = G_VER;
    g->bpm = 0;
    for (t = 0; t < G_NT; t++) g->plen[t] = 0;
}
/* (3.4) a groove saved by 3.4 (G_VER 7) into g: the page is the whole 16 steps */
static void g_groove_from_v7(fs_groove_t *g, const fs_groove_v7_t *o)
{
    uint32_t i, t;
    uint8_t *d = (uint8_t *)g;
    const uint8_t *s = (const uint8_t *)o;
    for (i = 0; i < sizeof *o; i++) d[i] = s[i];   /* (v7 is the new struct's head: a prefix copy) */
    g->ver = G_VER;
    for (t = 0; t < G_NT; t++) g->plen[t] = 0;
}
static void fs_groove_check(void)                /* (a loaded pattern: in range) */
{
    uint32_t t, s, k;
    if (fs_g.kit >= G_NKIT) fs_g.kit = 0;
    if (fs_g.swing < 50u || fs_g.swing > 75u) fs_g.swing = 60;
    fs_g.mute &= (uint16_t)((1u << G_NT) - 1u);
    for (t = 0; t < G_NT; t++) if (fs_g.llen[t] > G_NS) fs_g.llen[t] = 0;
    for (t = 0; t < G_NT; t++) {
        if (fs_g.warp[t] > 1u) fs_g.warp[t] = 0;
        if (fs_g.send_d[t] > 127u) fs_g.send_d[t] = 127;
        if (fs_g.send_r[t] > 127u) fs_g.send_r[t] = 127;
        if (fs_g.hum[t] > 127u) fs_g.hum[t] = 127;
        if (fs_g.plen[t] && (fs_g.plen[t] < 1u || fs_g.plen[t] > G_PS)) fs_g.plen[t] = 0;   /* (3.4) a bad page length: the whole page */
    }
    if (fs_g.bpm && (fs_g.bpm < 40u || fs_g.bpm > 200u)) fs_g.bpm = 0;   /* (3.4) a bad tempo: follow the global one */
    for (t = 0; t < G_NSYN; t++) if (fs_g.glide[t] > 127u) fs_g.glide[t] = 127;
    if (fs_g.pages < 1u || fs_g.pages > 4u) fs_g.pages = 1;
    for (t = 0; t < G_NSYN; t++) for (k = 0; k < 14u; k++) if (fs_g.snd[t][k] > 127u) fs_g.snd[t][k] = 64;
    for (t = 0; t < G_NT; t++) for (k = 0; k < G_NPARAM; k++) if (fs_g.prm[t][k] > 127u) fs_g.prm[t][k] = 64;
    for (t = 0; t < G_NSYN; t++) {
        if (fs_g.deflen[t] < 1u || fs_g.deflen[t] > G_NS) fs_g.deflen[t] = t ? 8 : 2;
        for (s = 0; s < G_NS; s++) {
            if (fs_g.note[t][s] > 120u) fs_g.note[t][s] = 0;
            if (fs_g.len[t][s] > G_NS) fs_g.len[t][s] = 0;
        }
    }
    for (s = 0; s < G_NS; s++) {
        if (fs_g.nv[s] > G_CHORD_MAX) fs_g.nv[s] = 0;
        for (k = 0; k < G_CHORD_MAX; k++) if (fs_g.iv[s][k] < 0 || fs_g.iv[s][k] > 48) fs_g.iv[s][k] = 0;
    }
}

/* ---- HEX / CHORD -> the synth (engine.c's trigger_synth) */
static int32_t g_clamp(int32_t v, int32_t lo, int32_t hi) { return v < lo ? lo : v > hi ? hi : v; }
static int32_t fs_step_note(uint32_t t, uint32_t s)   /* t: M_HEX or M_CHORD */
{
    uint32_t n = fs_g.note[t - M_HEX][s];
    return n ? (int32_t)n : fs_lk[t][s][G_PITCH] ? (int32_t)fs_lk[t][s][G_PITCH] - 1 : (int32_t)fs_g.prm[t][G_PITCH];
}
static uint32_t fs_step_len(uint32_t t, uint32_t s)
{
    uint32_t l = fs_g.len[t - M_HEX][s];
    if (!l) l = fs_g.deflen[t - M_HEX];
    return l < 1u ? 1u : l > G_NS ? G_NS : l;
}
#define FS_NCHORD 26u
static const int8_t FS_CHORDS[FS_NCHORD][4] = {
    {0, 4, 7, 12}, {0, 3, 7, 12}, {0, 4, 7, 11}, {0, 3, 7, 10}, {0, 4, 7, 10}, {0, 2, 7, 12}, {0, 5, 7, 12}, {0, 3, 10, 14},
    {0, 4, 11, 14}, {0, 4, 10, 14}, {0, 4, 7, 9}, {0, 3, 7, 9}, {0, 3, 6, 9}, {0, 4, 8, 12}, {0, 3, 6, 10}, {0, 5, 7, 10}, {0, 4, 8, 11},
    {0, 4, 7, 14}, {0, 3, 7, 14}, {0, 4, 9, 14}, {0, 3, 9, 14}, {0, 3, 6, 12}, {0, 2, 7, 10}, {0, 4, 8, 10}, {0, 4, 6, 10}, {0, 5, 10, 14}};
/* (3.5.10) the types, in order: MAJ MIN MAJ7 MIN7 DOM7 SUS2 SUS4 MIN9 MAJ9 DOM9 MAJ6 MIN6 DIM7 AUG M7B5 7SUS4 MAJ7#5
 * ADD9 MADD9 6/9 M6/9 DIM 7SUS2 7#5 7B5 9SUS4 */
static const char *const FS_CHORD_NAME[9] = {"MAJ", "MIN", "MAJ7", "MIN7", "DOM7", "SUS2", "SUS4", "MIN9", "IN KEY"};
static uint32_t fs_chord(int32_t root, uint32_t shape, int32_t *out)   /* the SHAPE's chord: 4 or 5 notes */
{
    uint32_t type = shape * 9u / 128u, k, n = fs_dia_n ? fs_dia_n : 7u, r = 0, i;
    int32_t pc, tonic;
    if (type < 8u) { for (k = 0; k < 4u; k++) out[k] = root + FS_CHORDS[type][k]; return 4; }
    pc = (root - (int32_t)fs_dia_root + 120) % 12;   /* IN KEY: the root snapped to the scale, 1-3-5-7 + a low root */
    for (i = 0; i < n; i++) if ((int32_t)fs_dia_iv[i] <= pc) r = i;
    tonic = root - pc;
    for (k = 0; k < 4u; k++) { uint32_t d = r + k * 2u; out[k] = tonic + fs_dia_iv[d % n] + 12 * (int32_t)(d / n); }
    out[4] = tonic + fs_dia_iv[r] - 12;
    return 5;
}
static uint32_t fs_step_samples(void) { return 661500u / (fs_bpm < 40u ? 40u : fs_bpm); }   /* a 16th */
static uint32_t g_hex_slot, g_chord_slot;
#define G_HEX_ID 0x100u                         /* 32 ids: long notes overlap */
#define G_FM_ID 0x300u                          /* the FM lane's 32 */
static uint32_t g_fm_slot;
#define G_CHORD_ID 0x200u                       /* 8 chords x 8 */
/* (v2.7) MIDI: the keys' OUT channel (0 as IN), THRU (the TRS jack's messages on to USB), and each track's notes out:
 * its channel (0 off) and, for the drums, its note. Kept in blob 3 after the lanes (fs_lane) */
#define FS_MIDI_MAGIC 0x494D5346u               /* "FSMI" */
static const uint8_t FS_MIDI_DN[G_ND] = {36, 38, 42, 39, 37, 45};   /* the drums' notes out: GM, DR5 side stick, DR6 low tom */
static struct { uint32_t magic; uint8_t och, thru, ch[G_NT], note[G_ND], pad[3]; } fs_midi = {FS_MIDI_MAGIC, 0, 0, {0}, {36, 38, 42, 39, 37, 45}, {0}};
typedef struct { uint32_t magic; uint8_t och, thru, ch[G_NT7], note[4], pad[3]; } fs_midi_v3_t;   /* (v2.7, v2.8) */
static void g_midi_from_v3(const fs_midi_v3_t *o)
{
    uint32_t t;
    memset(&fs_midi, 0, sizeof fs_midi);
    fs_midi.magic = FS_MIDI_MAGIC; fs_midi.och = o->och; fs_midi.thru = o->thru;
    for (t = 0; t < G_NT7; t++) fs_midi.ch[g_t7(t)] = o->ch[t];
    for (t = 0; t < G_ND; t++) fs_midi.note[t] = t < 4u ? o->note[t] : FS_MIDI_DN[t];
}
static void fs_midi_check(void)
{
    uint32_t i;
    if (fs_midi.och > 16u) fs_midi.och = 0;
    fs_midi.thru &= 1u;
    for (i = 0; i < G_NT; i++) if (fs_midi.ch[i] > 16u) fs_midi.ch[i] = 0;
    for (i = 0; i < G_ND; i++) fs_midi.note[i] &= 127u;
}
#ifdef DINGHY_HOST
static uint32_t g_mout_n, g_mout[64][3];        /* (the host's tests: what went out) */
#define G_MOUT(s, a, b) do { if (g_mout_n < 64u) { g_mout[g_mout_n][0] = (s); g_mout[g_mout_n][1] = (a); g_mout[g_mout_n][2] = (b); } g_mout_n++; } while (0)
#else
#define G_MOUT(s, a, b) midi_out_event((uint32_t)(s) >> 4 | (uint32_t)(s) << 8 | (uint32_t)(a) << 16 | (uint32_t)(b) << 24)
#endif
#define G_MQ 32u                                /* notes out waiting for their note-off */
static struct { int32_t left; uint8_t st, note; } g_moff[G_MQ];
static uint32_t g_moff_n;
static uint8_t g_xmvel = 100;                   /* the hit being fired: its MIDI velocity (VELO, else 100) */
static void g_moff_at(uint32_t i) { G_MOUT(g_moff[i].st, g_moff[i].note, 0); g_moff[i] = g_moff[--g_moff_n]; }
static void g_midi_note(uint32_t t, int32_t note, int32_t len)   /* (the ISR) a track's note out, its off after len samples */
{
    uint32_t ch = fs_midi.ch[t], i;
    uint8_t st;
    if (!ch || note < 0 || note > 127) return;
    st = (uint8_t)(0x80u | (ch - 1u));
    for (i = 0; i < g_moff_n; i++) if (g_moff[i].st == st && g_moff[i].note == (uint8_t)note) { g_moff_at(i); break; }   /* (again: ends first) */
    if (g_moff_n >= G_MQ) g_moff_at(0);
    G_MOUT(0x90u | (ch - 1u), (uint32_t)note, g_xmvel);
    g_moff[g_moff_n].left = len < 64 ? 64 : len; g_moff[g_moff_n].st = st; g_moff[g_moff_n].note = (uint8_t)note; g_moff_n++;
}
static void g_midi_tick(uint32_t n)              /* once a block: the notes whose time is up */
{
    uint32_t i;
    for (i = 0; i < g_moff_n;) { g_moff[i].left -= (int32_t)n; if (g_moff[i].left <= 0) g_moff_at(i); else i++; }
}
static void g_midi_all_off(void) { while (g_moff_n) g_moff_at(0); }
static int32_t g_xvel = ONE;                   /* the hit being fired: its level (VELO, Q16) and how many share its step (RATCH) */
static uint32_t g_xdiv = 1;
static void g_trigger_synth(uint32_t t, uint32_t s)
{
    uint8_t p[G_NPARAM];
    g_params(t, s, p);
    int32_t vol = (int32_t)(p[G_VOL] * p[G_VOL]) * 4;               /* (vol / 127)^2, Q16 */
    int32_t amp = mul16(mul16(vol, 65011), g_xvel);                  /* x 1.6 x the 3DS app's master (100 / 127)^2, x VELO */
    int32_t pan = ((int32_t)p[G_PAN] * 2 - 127) * 413;               /* +-0.8 */
    int32_t bright = ((int32_t)p[G_COLOR] - 64) * 96;                /* +-2 octaves, Q8 semitones */
    uint32_t rel = pitch_q16(((int32_t)p[G_DECAY] - 64) * 1536);     /* 4^((decay - 64) / 64) */
    int32_t gate = (int32_t)(fs_step_len(t, s) * fs_step_samples() * g_div(t) / 2u) - 176, note = fs_step_note(t, s);   /* (a lane's steps: its speed's) */
    if (g_xdiv > 1u) gate /= (int32_t)g_xdiv;   /* (a ratchet: each hit its share of the step) */
    if (gate < 441) gate = 441;
    if (t != M_CHORD) {                         /* HEX and FM: a note (bank 1 HEX's sound, 3 FM's) */
        uint32_t atk = pitch_q16(((int32_t)p[G_SHAPE] - 64) * 1536), *slot = t == M_FM ? &g_fm_slot : &g_hex_slot;
        fs_seq_note((uint16_t)((t == M_FM ? G_FM_ID : G_HEX_ID) + *slot), (uint8_t)g_clamp(note, 12, 120), amp, gate, pan,
                    bright, atk, rel, t == M_FM ? 3u : 1u);
        g_midi_note(t, g_clamp(note, 12, 120), gate);
        *slot = (*slot + 1u) & 31u;
    } else {
        int32_t nn[G_CHORD_MAX];
        uint32_t n, k;
        if (fs_g.nv[s]) {                       /* a played chord: the notes as played */
            n = fs_g.nv[s] > G_CHORD_MAX ? G_CHORD_MAX : fs_g.nv[s];
            for (k = 0; k < n; k++) nn[k] = note + fs_g.iv[s][k];
        } else
            n = fs_chord(g_clamp(note, 24, 100), p[G_SHAPE], nn);
        amp = mul16(amp, 36045);                /* x 0.55 a note */
        for (k = 0; k < n; k++) {
            fs_seq_note((uint16_t)(G_CHORD_ID + g_chord_slot * 8u + k), (uint8_t)g_clamp(nn[k], 12, 120), amp, gate,
                        pan + ((int32_t)(2u * k) - (int32_t)(n - 1u)) * 3932, bright, ONE, rel, 2);
            g_midi_note(t, g_clamp(nn[k], 12, 120), gate);
        }
        g_chord_slot = (g_chord_slot + 1u) & 7u;
    }
}

/* ---- the drums (engine.c's voices) */
typedef struct {
    uint8_t on, type;
    uint16_t age;
    int32_t env, emul, env2, emul2, penv, pmul; /* Q24 */
    uint32_t ph[6], inc[6], ratio;
    int32_t sweep, drive, mix, idx, a1, z1, z2, gl, gr;   /* Q16 */
    const int16_t *smp;                         /* the user kit's: its sample (ph[0] where, ph[1] the fraction) */
} fs_dv_t;
#define G_DV_SMP 15u
static fs_dv_t g_dv[G_ND];
/* exp(-6.9 / samples), Q24 (1 - 6.9 / samples: within 0.6 % for the times here) */
static int32_t fs_ecoef(uint32_t samples) { if (samples < 64u) samples = 64u; return 16777216 - (int32_t)(115762790u / samples); }
static uint32_t fs_hz_inc(uint32_t hz_q8) { return (uint32_t)(((uint64_t)hz_q8 * 24348u) >> 6); }   /* Hz (Q8) -> a phase step */
static uint32_t g_scale(uint32_t inc, int32_t m) { return (uint32_t)(((uint64_t)inc * (uint32_t)m) >> 16); }
static const uint32_t PERC_RATIO[8] = {32768, 65536, 92406, 131072, 180879, 229376, 275251, 353894};
static const uint32_t METAL_RATIO[6] = {65536, 97172, 117992, 166882, 172374, 255398};
/* (3.4.2) the softclip as a table: engine.c's x (27 + x^2) / (27 + 9 x^2), Q16, over [0, 4*ONE] in 1024
 * steps, linear between points (max error 32 LSBs, 0.05% of full scale — inaudible). The division version cost
 * a software divide per call, and RADIO calls it twice a sample; that was the crunch. Odd, so the table holds
 * [0, 4*ONE] only and the sign is mirrored. */
static const int32_t FS_SOFTCLIP_LUT[257] = {
   0,1024,2032,3056,4080,5104,6128,7136,
   8144,9152,10160,11152,12160,13136,14128,15104,
   16080,17040,18000,18960,19904,20832,21760,22688,
   23584,24496,25376,26256,27136,28000,28848,29696,
   30512,31344,32144,32944,33728,34496,35264,36016,
   36752,37488,38208,38896,39600,40272,40944,41600,
   42240,42880,43504,44096,44704,45280,45856,46432,
   46976,47520,48032,48544,49056,49552,50032,50512,
   50960,51424,51856,52272,52704,53104,53504,53904,
   54272,54640,55008,55344,55696,56032,56352,56672,
   56976,57280,57568,57840,58112,58384,58640,58896,
   59136,59376,59600,59824,60048,60256,60464,60656,
   60848,61040,61216,61376,61552,61712,61872,62032,
   62176,62320,62448,62576,62720,62832,62960,63072,
   63184,63296,63392,63488,63584,63680,63776,63856,
   63936,64016,64096,64160,64240,64304,64368,64432,
   64480,64544,64592,64640,64704,64752,64800,64832,
   64880,64928,64960,64992,65024,65056,65088,65120,
   65152,65168,65200,65216,65248,65264,65280,65312,
   65328,65344,65360,65360,65376,65392,65408,65424,
   65424,65440,65440,65456,65472,65472,65472,65488,
   65488,65488,65504,65504,65504,65504,65504,65520,
   65520,65520,65520,65520,65520,65520,65520,65520,
   65520,65536,65520,65520,65520,65520,65520,65536,
   65536,65536,65536,65536,65536,65536,65536,65536,
   65536,65536,65536,65536,65536,65536,65536,65536,
   65536,65536,65536,65536,65536,65536,65536,65536,
   65536,65536,65536,65536,65536,65536,65536,65536,
   65536,65536,65536,65536,65536,65536,65536,65536,
   65536,65536,65536,65536,65536,65536,65536,65536,
   65536,65536,65536,65536,65536,65536,65536,65536,
   65536,65536,65536,65536,65536,65536,65536,65536,
   65536,
};
static int32_t fs_softclip(int32_t x)
{
    int32_t ax, idx, frac, a, b, y;
    if (x > 3 * ONE) x = 3 * ONE; else if (x < -3 * ONE) x = -3 * ONE;
    ax = x < 0 ? -x : x;
    idx = ax >> 10;
    if (idx >= 256) y = FS_SOFTCLIP_LUT[256];
    else {
        frac = ax & 1023;
        a = FS_SOFTCLIP_LUT[idx]; b = FS_SOFTCLIP_LUT[idx + 1];
        y = a + (((b - a) * frac) >> 10);
    }
    return x < 0 ? -y : y;
}
static void g_trigger_drum(uint32_t t, uint32_t st)
{
    uint8_t p[G_NPARAM];
    const fs_kit_t *kit = &FS_KIT[fs_g.kit % G_NKIT];
    fs_dv_t *v = &g_dv[t];
    int32_t drift, vol, c, s;
    uint32_t dec, i;
    g_params(t, st, p);                          /* the track's, with the step's locks: before anything reads p */
    g_midi_note(t, fs_midi.note[t], 2205);      /* (out, if the track has a channel: 50 ms) */
    if (fs_g.kit == G_KIT_USER && g_uk_ok && g_uk.s[t].len > 1u) {   /* the user's sample */
        uint32_t base = (uint32_t)(((uint64_t)g_uk.rate << 16) / 44100u), c1 = (uint32_t)p[G_COLOR] + 1u;
        vol = mul16((int32_t)(p[G_VOL] * p[G_VOL]) * 4, g_xvel);
        v->on = 0;
        v->type = G_DV_SMP; v->age = 0;
        v->smp = (const int16_t *)(const void *)(UK_PTR + UK_HDR + g_uk.s[t].off);
        v->inc[1] = g_uk.s[t].len;
        v->inc[0] = (uint32_t)(((uint64_t)base * (uint32_t)pitch_q16(((int32_t)p[G_PITCH] - 64) * 1536)) >> 16);   /* +-2 octaves */
        v->ph[0] = 0; v->ph[1] = 0;
        v->env = 1 << 24;
        v->emul = p[G_DECAY] >= 127u ? 1 << 24 : fs_ecoef(FS_DECAY_SAMP[p[G_DECAY]]);
        v->a1 = (int32_t)(c1 * c1 * 4u > 65536u ? 65536u : c1 * c1 * 4u);   /* COLOR: a one-pole, open at 127 */
        v->drive = ONE + p[G_SHAPE] * 1548;      /* SHAPE: up to 4x into the soft clip */
        v->z1 = 0;
        v->gl = mul16(vol, FS_PAN[p[G_PAN]]); v->gr = mul16(vol, FS_PAN[127u - p[G_PAN]]);
        v->on = 1;
        return;
    }
    drift = ONE + mul16(fs_noise(), kit->det);
    vol = mul16((int32_t)(p[G_VOL] * p[G_VOL]) * 4, g_xvel);   /* (x VELO) */
    c = p[G_COLOR] * 516; s = p[G_SHAPE] * 516;  /* 0..1, Q16 */
    dec = FS_DECAY_SAMP[p[G_DECAY]];
    v->on = 0;                                 /* (the ISR is the only reader: no race, but be tidy) */
    v->type = (uint8_t)t; v->age = 0;
    v->env = v->env2 = v->penv = 1 << 24;
    v->emul = fs_ecoef(dec);
    v->gl = mul16(vol, FS_PAN[p[G_PAN]]); v->gr = mul16(vol, FS_PAN[127u - p[G_PAN]]);
    for (i = 0; i < 6u; i++) v->ph[i] = 0;
    v->z1 = v->z2 = 0;
    switch (t) {
    case M_KICK:
        v->inc[0] = g_scale(fs_hz_inc(7680u + p[G_PITCH] * 179u), drift);   /* 30 + 0.7 pitch Hz */
        v->sweep = c * 8; v->pmul = fs_ecoef(3969);                          /* the pitch's fall: 0.09 s */
        v->drive = ONE + s * 5;
        break;
    case M_SNARE:
        v->inc[0] = g_scale(fs_hz_inc(25600u + p[G_PITCH] * 640u), drift);  /* 100 + 2.5 pitch Hz */
        v->inc[1] = g_scale(v->inc[0], 96338);                               /* x 1.47 */
        v->sweep = 32768; v->pmul = fs_ecoef(2205);
        v->emul2 = fs_ecoef(dec * 2u / 5u + 441u);
        v->mix = c; v->a1 = FS_SNARE_HP[p[G_SHAPE]];
        break;
    case M_METAL: {
        uint32_t k = g_scale(FS_METAL_INC[p[G_PITCH]], drift);
        for (i = 0; i < 6u; i++) v->inc[i] = g_scale(k, (int32_t)METAL_RATIO[i]);
        v->a1 = FS_METAL_HP[p[G_COLOR]]; v->mix = s;
        break; }
    case M_DR5:                                 /* (v2.9) a clap: three quick bursts of noise, then its tail */
        v->a1 = FS_SNARE_HP[p[G_PITCH]];        /* PITCH: the highpass */
        v->mix = 6554 + c / 2;                  /* COLOR: the lowpass opens */
        v->inc[2] = 220u + (uint32_t)p[G_SHAPE] * 6u;   /* SHAPE: the bursts' spacing, 5 .. 22 ms */
        break;
    case M_DR6:                                 /* (v2.9) a tom: the kick's voice, higher */
        v->inc[0] = g_scale(fs_hz_inc(15360u + p[G_PITCH] * 512u), drift);   /* 60 + 2 pitch Hz */
        v->sweep = c * 2; v->pmul = fs_ecoef(2646);
        v->drive = ONE + s * 2;
        v->type = M_KICK;
        break;
    default:                                    /* M_PERC: 2-op FM */
        v->inc[0] = g_scale(FS_PERC_INC[p[G_PITCH]], drift);
        v->ratio = PERC_RATIO[p[G_SHAPE] * 8u / 128u];
        v->idx = p[G_COLOR] * 493;              /* 6 radians at full, in cycles */
        v->emul2 = fs_ecoef(dec * 3u / 10u + 441u);
        v->sweep = 39322; v->pmul = fs_ecoef(2646);
        break;
    }
    v->on = 1;
}
static int32_t g_tick(fs_dv_t *v)
{
    int32_t out, e8 = v->env >> 8;              /* Q16 */
    if (v->type == G_DV_SMP) {                  /* the user's sample, read in the flash, interpolated */
        uint32_t i = v->ph[0];
        int32_t a, b, x;
        if (i + 1u >= v->inc[1] || v->env < 5033) { v->on = 0; return 0; }
        a = v->smp[i]; b = v->smp[i + 1u];
        x = (a + (int32_t)(((int64_t)(b - a) * (int32_t)v->ph[1]) >> 16)) << 1;   /* Q16 */
        v->ph[1] += v->inc[0]; v->ph[0] += v->ph[1] >> 16; v->ph[1] &= 0xFFFFu;
        v->z1 += mul16(v->a1, x - v->z1); x = v->z1;
        if (v->drive > ONE) x = fs_softclip(mul16(x, v->drive));
        v->env = dec24(v->env, v->emul);
        return mul16(x, e8);
    }
    if (v->type == M_KICK) {
        uint32_t inc = v->inc[0] + g_scale(v->inc[0], mul16(v->sweep, v->penv >> 8));
        v->penv = dec24(v->penv, v->pmul);
        v->ph[0] += inc;
        out = mul16(fs_softclip(mul16(mul16(fs_sin(v->ph[0]) << 1, e8), v->drive)), 62259);   /* x 0.95 */
    } else if (v->type == M_SNARE) {
        int32_t m = mul16(v->sweep, v->penv >> 8), tone, n, hp;
        v->penv = dec24(v->penv, v->pmul);
        v->ph[0] += v->inc[0] + g_scale(v->inc[0], m);
        v->ph[1] += v->inc[1] + g_scale(v->inc[1], m);
        tone = mul16(mul16((fs_sin(v->ph[0]) << 1) + fs_sin(v->ph[1]), 43909), v->env2 >> 8);   /* (a + b / 2) x 0.67 */
        v->env2 = dec24(v->env2, v->emul2);
        n = fs_noise();
        v->z1 += mul16(v->a1, n - v->z1); hp = n - v->z1;
        out = mul16(tone, ONE - v->mix) + mul16(mul16(hp, v->mix), mul16(e8, 85197));          /* x 1.3 */
    } else if (v->type == M_METAL) {
        int32_t sum = 0, x, h1, h2;
        uint32_t i;
        for (i = 0; i < 6u; i++) { v->ph[i] += v->inc[i]; sum += (v->ph[i] & 0x80000000u) ? -1 : 1; }
        x = mul16(sum * 10923, ONE - v->mix) + mul16(fs_noise(), v->mix);
        v->z1 += mul16(v->a1, x - v->z1); h1 = x - v->z1;
        v->z2 += mul16(v->a1, h1 - v->z2); h2 = h1 - v->z2;
        out = mul16(mul16(h2, e8), 104858);     /* x 1.6 */
    } else if (v->type == M_DR5) {
        int32_t n = fs_noise(), hp, g;
        uint32_t k = v->ph[2]++, sp = v->inc[2];
        v->z1 += mul16(v->a1, n - v->z1); hp = n - v->z1;
        v->z2 += mul16(v->mix, hp - v->z2);
        g = k < 3u * sp ? ONE - (int32_t)((k % sp) * 52000u / sp) : e8;   /* each burst falls away, then the tail */
        out = mul16(mul16(v->z2, g), 131072);   /* x 2 */
    } else {
        int32_t m = mul16(v->sweep, v->penv >> 8), mod;
        uint32_t inc = v->inc[0] + g_scale(v->inc[0], m);
        v->penv = dec24(v->penv, v->pmul);
        v->ph[0] += inc;
        v->ph[1] += g_scale(inc, (int32_t)v->ratio);
        mod = mul16(mul16(v->idx, v->env2 >> 8), fs_sin(v->ph[1]) << 1);   /* cycles, Q16 */
        v->env2 = dec24(v->env2, v->emul2);
        out = mul16(fs_sin(v->ph[0] + ((uint32_t)mod << 16)) << 1, e8);
    }
    if (v->age < 11u) { out = out * (int32_t)v->age / 11; v->age++; }   /* a 0.25 ms attack */
    v->env = dec24(v->env, v->emul);
    if (v->env < 5033 && v->age >= 11u) v->on = 0;   /* (0.0003) */
    return out;
}

/* ---- the sequencer and the drum bus: one ISR block into dl / dr (Q16) */
static int32_t g_left;                          /* Q8 samples to the next step */
static uint32_t g_prev_play, g_hold_n;
static int32_t g_l1, g_l2, g_r1, g_r2, g_hl, g_hr;
static int32_t g_steplen8(uint32_t s)            /* swung: the even steps long, the odd short */
{
    int32_t sps2 = (int32_t)(169344000u / (fs_bpm < 40u ? 40u : fs_bpm)) * 2 / 100;   /* 2 x a 16th / 100, Q8 */
    return sps2 * (int32_t)((s & 1u) ? 100u - fs_g.swing : fs_g.swing);
}
static void g_release_all(void)
{
    uint32_t k;
    for (k = 0; k < 32u; k++) { fs_seq_release((uint16_t)(G_HEX_ID + k)); fs_seq_release((uint16_t)(G_FM_ID + k)); }
    for (k = 0; k < 64u; k++) fs_seq_release((uint16_t)(G_CHORD_ID + k));
}
/* the hits waiting their time (NUDGE, RATCH): per lane, samples to go */
#define G_NPQ 8u
static struct { int32_t w; uint8_t st, r; } g_pq[G_NT][G_NPQ];
static uint8_t g_pqn[G_NT];
static uint32_t g_pend;
static void g_push(uint32_t t, uint32_t st, int32_t w, uint32_t r)
{
    if (g_pqn[t] >= G_NPQ) return;
    g_pq[t][g_pqn[t]].w = w; g_pq[t][g_pqn[t]].st = (uint8_t)st; g_pq[t][g_pqn[t]].r = (uint8_t)r;
    g_pqn[t]++; g_pend = 1;
}
static volatile uint32_t g_fill;                /* (3.4) PERFORMANCE FILL: steps left in the fill (0: off) */
static int g_chance(uint32_t t, uint32_t st, uint32_t loop)
{
    uint32_t c = fs_stx.cha[t][st] ? fs_stx.cha[t][st] : fs_stx.lcha[t], a, b;   /* the step's, else the lane's */
    if (!c) return 1;
    if (c < 100u) return fs_xr() % 100u < c;
    g_cha_ab(c, &a, &b);
    return loop % b == a - 1u;
}
static void g_sched(uint32_t t, uint32_t st, uint32_t loop, int32_t at, int32_t L)   /* a step's hits, from now */
{
    uint32_t r, k;
    if (!g_on(t, st) || (fs_g.mute >> t & 1u) || (!g_fill && !g_chance(t, st, loop))) return;   /* (3.4) FILL: every step fires */
    if (fs_g.hum[t]) at += (int32_t)((fs_xr() % (uint32_t)(fs_g.hum[t] + 1u)) * (uint32_t)L / 508u);   /* (3.3) HUMANIZE: a fresh late push, up to a quarter step (L / 4 at 127) */
    r = fs_stx.rat[t][st] < 2u ? 1u : fs_stx.rat[t][st];
    if (g_fill && r < 4u && fs_render_raw <= 75u) r++;   /* (3.4.3) FILL: one more ratchet hit a step, unless the last block was already hot — the fill's burst plus USB recording overran it */
    if (g_fill && t >= M_HEX && fs_render_raw > 85u) r = 1u;   /* (3.4.4) FILL: a synth track's ratchets are the priciest hits (FM/DX voices) — when the block is very hot, one hit a step, the drums carry the fill */
    for (k = 0; k < r; k++) g_push(t, st, at + (int32_t)k * L / (int32_t)r, r);
}
#ifdef DINGHY_HOST
static uint32_t g_hs, g_fire_n, g_fire_at[256], g_fire_t[256];   /* (the host's tests: when each hit fired) */
#endif
/* (v2.9) the sidechain (ENV held): a hit on SOURCE (a track, or the keys) ducks TARGET by AMOUNT, ATTACK, HOLD, RELEASE.
 * Its gain is worked out a sample at a time here; the drums take it as they're mixed, the voices a sub-block at a time */
#define SC_NSRC 10u
#define SC_KEYS 9u
#define SC_NTGT 8u
static const char *const SC_SRC_NAME[SC_NSRC] = {"KICK", "SNARE", "METAL", "PERC", "DR5", "DR6", "HEX", "CHORD", "FM", "KEYS"};
static const char *const SC_TGT_NAME[SC_NTGT] = {"SYNTHS", "KEYS", "HEX", "CHORD", "FM", "LANES", "DRUMS", "ALL"};
static const uint8_t SC_TGT_MASK[SC_NTGT] = {0x0F, 0x01, 0x02, 0x04, 0x08, 0x0E, 0x10, 0x1F};   /* bits 0..3 the voices' sounds (0 the keys'), 4 the drums */
static volatile uint8_t fs_sc_src, fs_sc_tgt, fs_sc_amt, fs_sc_att = 6, fs_sc_hold = 20, fs_sc_rel = 60;
static volatile uint8_t fs_sc_live;             /* the main loop: a note played (SOURCE KEYS) */
static volatile uint8_t fs_drum_live;           /* the main loop: bit t, drum t struck on the keys */
static uint32_t fs_sc_mask;                     /* this block: what ducks (SC_TGT_MASK, less the source) */
static int32_t fs_sc_g[256];                    /* ... and the gain, a sample each, Q16 */
static int32_t sc_env, sc_ia, sc_ir, sc_amt;
static uint32_t sc_st, sc_hn, sc_hold_s;        /* sc_st: 0 idle, 1 attack, 2 hold, 3 release */
static void sc_hit(uint32_t src) { if (fs_sc_amt && src == fs_sc_src) sc_st = 1; }
static void sc_block(void)
{
    static const uint8_t SRC_BIT[SC_NSRC] = {0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x02, 0x04, 0x08, 0x01};
    uint32_t a = fs_sc_att, h = fs_sc_hold, r = fs_sc_rel, src = fs_sc_src < SC_NSRC ? fs_sc_src : 0u;
    sc_ia = (int32_t)(ONE / (1u + a * a * 2205u / 16129u));          /* 0 .. 50 ms */
    sc_hold_s = h * h * 11025u / 16129u;                             /* 0 .. 250 ms */
    sc_ir = (int32_t)(ONE / (441u + r * r * 44100u / 16129u));       /* 10 ms .. 1 s */
    sc_amt = fs_sc_amt * 516;
    fs_sc_mask = fs_sc_amt ? SC_TGT_MASK[fs_sc_tgt % SC_NTGT] & ~(src < G_ND ? 0u : SRC_BIT[src]) : 0u;   /* (a synth source: not itself) */
    if (fs_sc_live) { fs_sc_live = 0; sc_hit(SC_KEYS); }
}
static int32_t sc_tick(void)
{
    if (sc_st == 1u) { sc_env += sc_ia; if (sc_env >= ONE) { sc_env = ONE; sc_st = 2; sc_hn = sc_hold_s; } }
    else if (sc_st == 2u) { if (sc_hn) sc_hn--; else sc_st = 3; }
    else if (sc_st == 3u) { sc_env -= sc_ir; if (sc_env <= 0) { sc_env = 0; sc_st = 0; } }
    return ONE - mul16(sc_amt, sc_env);
}
static void g_fire(uint32_t t, uint32_t st, uint32_t r)
{
    sc_hit(t);
#ifdef DINGHY_HOST
    if (g_fire_n < 256u) { g_fire_at[g_fire_n] = g_hs; g_fire_t[g_fire_n++] = t; }
#endif
    uint32_t v = fs_stx.vel[t][st];
    g_xvel = v ? (int32_t)(v * v) * 4 : ONE;
    if (fs_g.hum[t]) g_xvel = mul16(g_xvel, ONE - (int32_t)((fs_xr() % (uint32_t)(fs_g.hum[t] + 1u)) * 32768 / 127));   /* (3.3) HUMANIZE: a fresh softer hit, down to half */
    g_xmvel = (uint8_t)(v ? v : 100u);
    g_xdiv = r;
    if (t >= M_HEX) g_trigger_synth(t, st); else g_trigger_drum(t, st);
    g_xvel = ONE; g_xdiv = 1;
}
/* MIDI clock out: 24 a quarter on the straight grid (swing moves the steps, not the clock), START / STOP */
#ifdef DINGHY_HOST
static uint32_t g_rt_n[3];                      /* (the host: F8, FA, FC counted) */
#define G_RT(b) (g_rt_n[(b) == 0xF8u ? 0 : (b) == 0xFAu ? 1 : 2]++)
#else
#define G_RT(b) midi_out_event(0xFu | (uint32_t)(b) << 8)
#endif
static int32_t g_clk_left, g_clk_int;
static int g_pat_end(void);                   /* (faded.c: at the pattern's end, 1 = another pattern took over) */
static uint32_t g_clk_n;
static void fs_groove(int32_t *dl, int32_t *dr, uint32_t n)
{
    const uint32_t kn = fs_g.kit % G_NKIT;
    const fs_kit_t *kit = &FS_KIT[kn];
    const int32_t lp = FS_KIT_LP[kn];
    const uint32_t sh = kit->bits < 16u ? 17u - kit->bits : 0u;   /* the crush: bits off a Q16 sample */
    uint32_t play = fs_play, i, t;
    int32_t dsend_d[G_ND], rsend_d[G_ND];              /* (3.2) the drums' send coefficients, this block */
    for (t = 0; t < G_ND; t++) { dsend_d[t] = mul16((int32_t)fs_g.send_d[t] * 516, 36045); rsend_d[t] = (int32_t)fs_g.send_r[t] * 516; }
    if (play && !g_prev_play) { fs_gstep = -1; fs_gq = -1; g_left = 0; g_clk_n = 0; G_RT(0xFAu);
        for (t = 0; t < G_NT; t++) { fs_skip[t] = -1; fs_tstep[t] = -1; g_pqn[t] = 0; } }
    if (!play && g_prev_play) { g_release_all(); g_midi_all_off(); fs_gstep = -1; fs_gq = -1; g_clk_n = 0; G_RT(0xFCu);
        for (t = 0; t < G_NT; t++) { fs_tstep[t] = -1; g_pqn[t] = 0; } }
    g_prev_play = play;
    if (g_moff_n) g_midi_tick(n);
    sc_block();
    if (fs_drum_live) {                         /* (v2.9) the drums struck on the keys */
        uint32_t m = fs_drum_live;
        fs_drum_live = 0;
        g_live_hit = 1;
        for (t = 0; t < G_ND; t++) if (m >> t & 1u) { g_xvel = ONE; g_trigger_drum(t, 0); sc_hit(t); }
        g_live_hit = 0;
    }
    for (i = 0; i < n; i++) {
        int32_t l = 0, r = 0, scg;
        if (play) {
            g_left -= 256;
            if (g_left <= 0) {                  /* a 32nd: the lanes whose step it is */
                uint32_t q = (uint32_t)(fs_gq + 1), len = g_len();
                if (q && !(q & 1u) && (q >> 1) % len == 0u && g_pat_end()) {   /* the next pattern: from its top */
                    q = 0; len = g_len();
                    for (t = 0; t < G_NT; t++) fs_tstep[t] = -1;
                }
                for (t = 0; t < G_NT; t++) {
                    uint32_t d = g_div(t), st, nx, loop, first;
                    int32_t L, nd;
                    uint32_t ll, pl = g_plen(t);   /* (3.4) the track's page length in steps */
                    if (q % d) continue;
                    ll = g_llen(t);                  /* (v2.9) the lane's own length: it loops on its own */
                    if (fs_g.warp[t] && ll < pl) {   /* (3.4) WARP: a short lane's steps spread across one page of the track's length; a lane already the page or a multiple of it plays as it is */
                        st = ((q / d) % pl) * ll / pl;
                        loop = (q / d) / pl;
                    } else {
                        st = (q / d) % ll;
                        loop = (q / d) / ll;
                    }
                    first = fs_tstep[t] < 0;
                    if (fs_g.warp[t] && ll < pl && !first && st == (uint32_t)fs_tstep[t]) continue;   /* the step hasn't advanced */
                    fs_tstep[t] = (int32_t)st;
                    L = (int32_t)(d * fs_step_samples() / 2u);   /* the lane's step, in samples */
                    nd = fs_stx.nud[t][st];
                    if (fs_skip[t] == (int8_t)st) fs_skip[t] = -1;
                    else if (nd >= 0 || first) g_sched(t, st, loop, nd > 0 ? nd * L / 24 : 0, L);   /* (early ones: below, a step ahead) */
                    nx = (st + 1u) % ll;
                    nd = fs_stx.nud[t][nx];
                    if (nd < 0) g_sched(t, nx, nx ? loop : loop + 1u, L + nd * L / 24, L);
                }
                if (!(q & 1u)) {                /* a 16th on the grid: the clock's tick, five more to come */
                    G_RT(0xF8u);
                    g_clk_int = (int32_t)(169344000u / (fs_bpm < 40u ? 40u : fs_bpm) / 6u);
                    g_clk_left = g_clk_int; g_clk_n = 5;
                }
                g_left += g_steplen8(q >> 1) / 2;   /* (swing: on the 16ths) */
                if (!(q & 1u)) { fs_gstep = (int32_t)((q >> 1) % len); if (g_fill) g_fill--; }   /* the 1X step; (3.4) FILL: a step nearer the end */
                fs_gq = (int32_t)q;
            }
            if (g_pend) {                       /* the hits whose time has come */
                g_pend = 0;
                for (t = 0; t < G_NT; t++) {
                    uint32_t k;
                    for (k = 0; k < g_pqn[t];) {
                        if (--g_pq[t][k].w < 0) {
                            uint32_t st = g_pq[t][k].st, r = g_pq[t][k].r;
                            g_pq[t][k] = g_pq[t][--g_pqn[t]];
                            g_fire(t, st, r);
                        } else k++;
                    }
                    if (g_pqn[t]) g_pend = 1;
                }
            }
#ifdef DINGHY_HOST
            g_hs++;
#endif
            if (g_clk_n) { g_clk_left -= 256; if (g_clk_left <= 0) { G_RT(0xF8u); g_clk_n--; g_clk_left += g_clk_int; } }
        }
        fs_sc_g[i] = scg = sc_tick();
        for (t = 0; t < G_ND; t++)
            if (g_dv[t].on) {
                int32_t s = g_tick(&g_dv[t]);
                if ((fs_sc_mask & 0x10u) && t != fs_sc_src) s = mul16(s, scg);   /* (the sidechain: not the source drum) */
                l += mul16(s, g_dv[t].gl); r += mul16(s, g_dv[t].gr);
                fs_dsend[0][i] += mul16(s, dsend_d[t]);   /* (3.2) the drum's sends (core 0: the drums render here) */
                fs_rsend[0][i] += mul16(s, rsend_d[t]);
            }
        if (kit->drive > ONE) {                 /* the kit: saturation -> the sampler's crush -> the lowpass */
            l = mul16(fs_softclip(mul16(l, kit->drive)), kit->back);
            r = mul16(fs_softclip(mul16(r, kit->drive)), kit->back);
        }
        if (g_hold_n++ >= kit->hold) {
            g_hold_n = 0; g_hl = l; g_hr = r;
            if (sh) { int32_t h = 1 << (sh - 1u), m = ~((1 << sh) - 1); g_hl = (g_hl + h) & m; g_hr = (g_hr + h) & m; }
        }
        g_l1 += mul16(lp, g_hl - g_l1); g_l2 += mul16(lp, g_l1 - g_l2);
        g_r1 += mul16(lp, g_hr - g_r1); g_r2 += mul16(lp, g_r1 - g_r2);
        dl[i] = mul16(g_l2, 30474);             /* x 0.75 x the 3DS app's master (100 / 127)^2 */
        dr[i] = mul16(g_r2, 30474);
    }
    if (play && fs_gq >= 0) {
        int32_t len = (g_steplen8((uint32_t)fs_gq >> 1) / 2) >> 8, f = 1024 - (g_left >> 8) * 1024 / (len + 1);
        f = f < 0 ? 0 : f > 1023 ? 1023 : f;
        fs_qfrac = (uint32_t)f;
        fs_gfrac = (uint32_t)(((uint32_t)fs_gq & 1u) * 512u + (uint32_t)f / 2u);   /* how far into the 1X step */
    }
}
