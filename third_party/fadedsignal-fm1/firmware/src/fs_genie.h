/* SPDX-License-Identifier: GPL-3.0-only */
/* Faded Signal for FM-1: Sequence Genie, the 3DS Faded Signal's (source/genie.c, from Groovebox 3DS, ported there
 * from Supermodel REDUX) on this groove. The same 23 rows and the same generator; what the 3DS app writes as a
 * step's velocity, DECAY and PAN lock becomes a VOL, DECAY and PAN p-lock here, and HEX / CHORD notes go to the
 * step's own note (as the 3DS app's PITCH lock does). QUEUE: PAGE lands at the next page's first step, PATTERN at
 * the pattern's (the 3DS app has one page, so both are step 1 there). */
#pragma once

#define GENIE_SCALE_COUNT 20u
#define GN_HOME 19u                              /* (v2.9) the home page's key and scale, as they are */
static uint32_t gn_home_mask = 0xfffu, gn_home_root;   /* (faded.c keeps them: set_apply) */
#define GENIE_ROWS 23u

/* Scale masks: first 19 whole-semitone Braids scales in the Supermodel order.
   Copyright 2015 Emilie Gillet (emilie.o.gillet@gmail.com).
   Permission is hereby granted, free of charge, to any person obtaining a copy of this software and
   associated documentation files (the "Software"), to deal in the Software without restriction,
   including without limitation the rights to use, copy, modify, merge, publish, distribute,
   sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is
   furnished to do so, subject to the following conditions: The above copyright notice and this
   permission notice shall be included in all copies or substantial portions of the Software.
   THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED. */
static const uint32_t GN_SCALE_MASK[GENIE_SCALE_COUNT] = {
    0xfff, 0xab5, 0x5ad, 0x6ad, 0x295, 0x5ab, 0xad5, 0x6b5, 0x56b, 0x699,
    0x4e9, 0x4a9, 0x5bb, 0x1a3, 0x18b, 0x9cd, 0x9b3, 0x5b3, 0x555, 0,
};
static const char *const GN_SCALE_NAME[GENIE_SCALE_COUNT] = {
    "CHROM", "MAJOR", "MINOR", "DOR", "MAJ PENTA", "PHRYG", "LYD", "MIXO", "LOCR", "BLUES MAJ",
    "BLUES MIN", "MIN PENTA", "FOLK", "JAPAN", "GAMELAN", "GYPSY", "ARABIAN", "FLAMENCO", "WHOLE", "HOME",
};
enum { GR_NONE, GR_GENERATED, GR_UNDONE, GR_NO_UNDO, GR_BUSY, GR_QUEUED,
       GR_QUEUE_CANCELLED, GR_START_PLAYBACK, GR_CANCELLING, GR_NOTHING_QUEUED };
static const char *gn_result_text(int r)
{
    switch (r) {
    case GR_GENERATED: return "GENERATED";
    case GR_UNDONE: return "UNDONE";
    case GR_NO_UNDO: return "NO UNDO ON THIS TRACK";
    case GR_BUSY: return "BUSY / CHECK RANGE";
    case GR_QUEUED: return "QUEUED";
    case GR_QUEUE_CANCELLED: return "QUEUE CANCELLED";
    case GR_START_PLAYBACK: return "START PLAYBACK FIRST";
    case GR_CANCELLING: return "CANCELLING";
    case GR_NOTHING_QUEUED: return "NOTHING QUEUED";
    default: return "";
    }
}

typedef struct {
    uint32_t length, density, note_min, note_max, scale, root, seed;
} gn_config_t;
typedef struct {
    gn_config_t config;
    uint32_t seeded;
    uint32_t random_velocity, velocity_min, velocity_max;
    uint32_t random_decay, decay_min, decay_max;
    uint32_t random_pan, pan_min, pan_max;
    uint32_t target, mutation, rhythm, hits, rotation, timing;   /* timing 0 NOW, 1 PAGE, 2 PATTERN */
} gn_t;

/* one track's steps, as the genie reads and writes them (the 3DS app's TrackSteps) */
typedef struct {
    uint16_t steps[4];
    uint8_t note[G_NS], len[G_NS], nv[G_NS];
    uint8_t lk[G_NS][G_NLK];
} gn_track_t;
static gn_t gn;
static gn_track_t gn_undo, gn_queue;
static int32_t gn_undo_track = -1, gn_queue_track = -1;
static uint32_t gn_undo_valid;

static void gn_get(uint32_t t, gn_track_t *w)
{
    uint32_t s, k;
    for (k = 0; k < 4u; k++) w->steps[k] = fs_g.steps[t][k];
    for (s = 0; s < G_NS; s++) {
        w->note[s] = t >= M_HEX ? fs_g.note[t - M_HEX][s] : 0u;
        w->len[s] = t >= M_HEX ? fs_g.len[t - M_HEX][s] : 0u;
        w->nv[s] = t == M_CHORD ? fs_g.nv[s] : 0u;
        for (k = 0; k < G_NLK; k++) w->lk[s][k] = fs_lk[t][s][k];
    }
}
static void gn_put(uint32_t t, const gn_track_t *w)
{
    uint32_t s, k;
    for (k = 0; k < 4u; k++) fs_g.steps[t][k] = w->steps[k];
    for (s = 0; s < G_NS; s++) {
        if (t >= M_HEX) { fs_g.note[t - M_HEX][s] = w->note[s]; fs_g.len[t - M_HEX][s] = w->len[s]; }
        if (t == M_CHORD) fs_g.nv[s] = w->nv[s];
        for (k = 0; k < G_NLK; k++) fs_lk[t][s][k] = w->lk[s][k];
    }
}
static uint32_t gn_on(const gn_track_t *w, uint32_t s) { return w->steps[s >> 4] >> (s & 15u) & 1u; }
static void gn_set(gn_track_t *w, uint32_t s, uint32_t on)
{
    if (on) w->steps[s >> 4] |= (uint16_t)(1u << (s & 15u));
    else w->steps[s >> 4] &= (uint16_t)~(1u << (s & 15u));
}

static uint32_t gn_random15(uint32_t *seed) { uint32_t s = *seed; s ^= s << 13; s ^= s >> 17; s ^= s << 5; *seed = s; return s & 32767u; }
static uint32_t gn_range(uint32_t *seed, uint32_t lo, uint32_t hi) { return lo + gn_random15(seed) % (hi - lo + 1u); }

static void gn_init(void)                        /* the 3DS app's defaults (page_genie_init) */
{
    uint8_t *b = (uint8_t *)&gn;
    uint32_t i;
    for (i = 0; i < sizeof gn; i++) b[i] = 0;
    gn.config.length = 16; gn.config.density = 50; gn.config.note_min = 48; gn.config.note_max = 72;
    gn.config.seed = 0x6d2b79f5u;
    gn.velocity_min = 1; gn.velocity_max = 127; gn.decay_max = 127; gn.pan_max = 128;
    gn.mutation = 100; gn.hits = 4;
}

static int32_t gn_notes(gn_config_t *c, uint8_t *out)   /* a MIDI note, or 255 = a rest, a step */
{
    uint8_t choices[128];
    uint32_t count = 0, note, seed, hits = 0, i, mask;
    if (c->length < 1u || c->length > 64u || c->density > 100u || c->note_min > 127u || c->note_max > 127u ||
        c->note_min > c->note_max || c->scale >= GENIE_SCALE_COUNT || c->root > 11u)
        return -1;
    {
        uint32_t root = c->scale == GN_HOME ? gn_home_root % 12u : c->root;   /* (HOME: the home key's too) */
        mask = c->scale == GN_HOME ? gn_home_mask : GN_SCALE_MASK[c->scale];
        for (note = c->note_min; note <= c->note_max; note++)
            if (mask & (1u << ((note + 12u - root) % 12u))) choices[count++] = (uint8_t)note;
    }
    if (!count) return -1;
    seed = c->seed ? c->seed : 0x6d2b79f5u;
    for (i = 0; i < c->length; i++) {
        uint8_t n = 255;
        if (gn_random15(&seed) % 100u < c->density) { n = choices[gn_random15(&seed) % count]; hits++; }
        out[i] = n;
    }
    c->seed = seed;
    return (int32_t)hits;
}

static uint32_t gn_valid(void)
{
    return gn.random_velocity <= 1u && gn.velocity_min >= 1u && gn.velocity_max <= 127u && gn.velocity_min <= gn.velocity_max &&
           gn.random_decay <= 1u && gn.decay_max <= 127u && gn.decay_min <= gn.decay_max &&
           gn.random_pan <= 1u && gn.pan_max <= 128u && gn.pan_min <= gn.pan_max &&
           gn.target <= 2u && gn.mutation <= 100u && gn.rhythm <= 1u && gn.hits <= 64u && gn.rotation <= 63u && gn.timing <= 2u;
}

static int gn_generate(uint32_t track, uint32_t entropy)
{
    gn_config_t c = gn.config;
    uint8_t notes[64];
    gn_track_t work;
    uint32_t melodic = track >= M_HEX, i;
    if (track >= G_NT || !gn_valid()) return GR_BUSY;
    if (gn.timing && !fs_play) return GR_START_PLAYBACK;
    if (gn.timing && gn_queue_track >= 0) return GR_BUSY;
    c.length = g_len();
    if (gn.rhythm || gn.target == 2u) c.density = 100;
    if (!gn.seeded) c.seed ^= entropy;
    if (gn_notes(&c, notes) < 0) return GR_BUSY;
    gn.seeded = 1;

    gn_get(track, &work);
    gn_undo = work; gn_undo_track = (int32_t)track; gn_undo_valid = 1;
    for (i = 0; i < c.length; i++) {
        uint32_t was_note, hit = notes[i] != 255;
        if (!gn.mutation || (gn.mutation < 100u && gn_random15(&c.seed) % 100u >= gn.mutation)) continue;
        was_note = gn_on(&work, i);
        if (gn.target == 2u && !was_note) continue;          /* notes only: the empty steps stay empty */
        if (gn.target == 2u) hit = was_note;
        else if (gn.rhythm) {
            uint32_t hits = gn.hits < c.length ? gn.hits : c.length;
            hit = ((i + c.length - gn.rotation % c.length) * hits) % c.length < hits;
        }
        gn_set(&work, i, hit);
        if (!hit) continue;
        /* the drums take the rhythm; HEX and CHORD the notes too */
        if (melodic && (gn.target != 1u || !was_note)) {
            work.note[i] = notes[i] != 255 ? notes[i] : (uint8_t)fs_g.prm[track][G_PITCH];
            work.nv[i] = 0;                                  /* (CHORD: the SHAPE's chord on that root) */
        }
        if (gn.random_velocity) work.lk[i][G_VOL] = (uint8_t)(gn_range(&c.seed, gn.velocity_min, gn.velocity_max) + 1u);
        if (gn.random_decay) work.lk[i][G_DECAY] = (uint8_t)(gn_range(&c.seed, gn.decay_min, gn.decay_max) + 1u);
        if (gn.random_pan) {
            uint32_t p = gn_range(&c.seed, gn.pan_min, gn.pan_max);
            work.lk[i][G_PAN] = (uint8_t)((p > 127u ? 127u : p) + 1u);
        }
    }
    gn.config.seed = c.seed;
    if (gn.timing) { gn_queue = work; gn_queue_track = (int32_t)track; return GR_QUEUED; }
    gn_put(track, &work);
    return GR_GENERATED;
}
static int gn_undo_track_(uint32_t track)
{
    if (gn_queue_track == (int32_t)track) { gn_queue_track = -1; gn_undo_valid = 0; return GR_QUEUE_CANCELLED; }
    if (!gn_undo_valid || gn_undo_track != (int32_t)track) return GR_NO_UNDO;
    gn_put(track, &gn_undo);
    gn_undo_valid = 0;
    return GR_UNDONE;
}
static int gn_cancel(void)
{
    if (gn_queue_track < 0) return GR_NOTHING_QUEUED;
    gn_queue_track = -1;
    return GR_CANCELLING;
}
/* the main loop, each pass: a queued genie lands when the playhead reaches its page's (or the pattern's) step 1 */
static uint32_t gn_poll(int32_t step, int32_t was)
{
    if (gn_queue_track < 0 || step < 0 || step == was) return 0;
    if (gn.timing == 1u ? (uint32_t)step % G_PS != 0u : step != 0) return 0;
    gn_put((uint32_t)gn_queue_track, &gn_queue);
    gn_queue_track = -1;
    return 1;
}

static const char *const GN_LABEL[GENIE_ROWS] = {"GENERATE", "QUEUE", "SCALE", "KEY", "LOW NOTE", "HIGH NOTE", "DENSITY",
    "RANDOM VEL", "VEL MIN", "VEL MAX", "RAND DECAY", "DECAY MIN", "DECAY MAX", "RANDOM PAN", "PAN MIN", "PAN MAX",
    "TARGET", "MUTATION", "RHYTHM", "HITS", "ROTATION", "UNDO", "CANCEL QUEUE"};
static void gn_turn(uint32_t row, int32_t delta)  /* a row's value (the 3DS app's genie_page_turn while editing) */
{
    uint32_t *field = 0;
    int32_t min = 0, max = 127, v;
    switch (row) {
    case 1:  field = &gn.timing; max = 2; break;
    case 2:  field = &gn.config.scale; max = GENIE_SCALE_COUNT - 1; break;
    case 3:  field = &gn.config.root; max = 11; break;
    case 4:  field = &gn.config.note_min; max = (int32_t)gn.config.note_max; break;
    case 5:  field = &gn.config.note_max; min = (int32_t)gn.config.note_min; break;
    case 6:  field = &gn.config.density; max = 100; break;
    case 7:  field = &gn.random_velocity; max = 1; break;
    case 8:  field = &gn.velocity_min; min = 1; max = (int32_t)gn.velocity_max; break;
    case 9:  field = &gn.velocity_max; min = (int32_t)gn.velocity_min; break;
    case 10: field = &gn.random_decay; max = 1; break;
    case 11: field = &gn.decay_min; max = (int32_t)gn.decay_max; break;
    case 12: field = &gn.decay_max; min = (int32_t)gn.decay_min; break;
    case 13: field = &gn.random_pan; max = 1; break;
    case 14: field = &gn.pan_min; max = (int32_t)gn.pan_max; break;
    case 15: field = &gn.pan_max; min = (int32_t)gn.pan_min; max = 128; break;
    case 16: field = &gn.target; max = 2; break;
    case 17: field = &gn.mutation; max = 100; break;
    case 18: field = &gn.rhythm; max = 1; break;
    case 19: field = &gn.hits; max = 64; break;
    case 20: field = &gn.rotation; max = 63; break;
    default: return;
    }
    v = (int32_t)*field + delta;
    *field = (uint32_t)(v < min ? min : v > max ? max : v);
}
