/* SPDX-License-Identifier: GPL-3.0-only */
/* The drones' Plaits engines (drone_plaits.cc, C++), called from drone_plaits.c (C) */
#pragma once
#include <stdint.h>
enum { PL_OURS, PL_ADDITIVE, PL_STRINGMACH, PL_VA, PL_SWARM, PL_WAVETABLE, PL_FORMANT, PL_NENG,
       PL_NOISE = PL_NENG, PL_PARTICLE, PL_NALL };   /* after the drones' list: the noise source's two (slot 2) */
#define PL_RING 512u                       /* each drone's samples ahead, and the noise source's: two blocks (a
                                            * power of two) */
#ifndef OM_PLAITS
#define OM_PLAITS 0                        /* 1: the engines built in (./build.sh, host/build_host.sh and the emulator
                                            * pass it); 0: X-Wave alone (the unit tests and drone-cost, which build
                                            * drone.c without the C++) */
#endif
#define PL_GMAX 20.3f                      /* the loudest make-up (Swarm's start 6.40 x the knobs' +10 dB): the ring holds
                                            * each engine x its own / this */
typedef struct {                           /* what one drone's job renders */
    uint8_t eng, old;                      /* the engine; the one it crossfades from (PL_OURS: none) */
    float x, xs;                           /* how far the crossfade is at the first sample (0 old .. 1 new), a sample's step */
    float g_new, g_old;                    /* each one's make-up / PL_GMAX */
    float note, harm, timbre, morph;
    float o_harm, o_timbre, o_morph;       /* the one it crossfades from: its own (the noise source's two differ;
                                            * a drone's engines share the drone's knobs) */
    float tun[18];                         /* the String machine's chord notes 0..17 semitones over the root: each one's
                                            * move to the Tuning's note, semitones (all 0 on 12-tone) */
} pl_req_t;
#if OM_PLAITS
void pl_eng_render(int g, const pl_req_t *q, int16_t *ring, uint32_t w, uint32_t n);
void pl_eng_reset(int g);
#else
static inline void pl_eng_render(int g, const pl_req_t *q, int16_t *ring, uint32_t w, uint32_t n)
{
    (void)g, (void)q, (void)ring, (void)w, (void)n;
}
#endif
