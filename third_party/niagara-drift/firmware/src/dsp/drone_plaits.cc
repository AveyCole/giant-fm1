/* SPDX-License-Identifier: GPL-3.0-only */
/* PLAITS ENGINES AS THE DRONES' OSCILLATORS (0.4 try, ledger 74): Mutable Instruments Plaits' own code (Emilie
 * Gillet, MIT; firmware/third_party/mutable, eurorack f4cfa76, stmlib d18def8), its engines called directly as Mutable
 * Dreams does (not Plaits' Voice: no trigger, no low-pass gate, no other engines' memory). One engine a drone at a time,
 * built in that drone's storage when it's chosen. Its out at Plaits' own output level (the Voice's out gain, 16 bits).
 * Called by the second core's job (drone_plaits.c, in drone.c); on the host and the emulator at the block's start.
 * IN_RAM (stmlib's, on the FM-1 our RAM code, .app_ram): pl_eng_render and the String machine's and Particle noise's
 * render (flattened: each helper inlined), what the second core runs most on a heavy sound (~4.6 KB); the other
 * engines stay in the flash (no room for all nine, ~17.7 KB). A direct call from RAM code to the flash fails the link:
 * pl_get (once a block) through a pointer, the other engines' Render through their vtables. */
#include <new>
#include "plaits/dsp/engine/additive_engine.h"
#include "plaits/dsp/engine2/string_machine_engine.h"
#include "plaits/dsp/engine/virtual_analog_engine.h"
#include "plaits/dsp/engine/swarm_engine.h"
#include "plaits/dsp/engine/wavetable_engine.h"
#include "plaits/dsp/engine/grain_engine.h"
#include "plaits/dsp/engine/noise_engine.h"
#include "plaits/dsp/engine/particle_engine.h"   /* (kNumParticles, Particle, Diffuser: its engine not used) */
#include "stmlib/utils/buffer_allocator.h"

extern "C" {
#include "drone_plaits.h"
#include "fastmath.h"
}

#if defined(OM_HOST) || defined(__EMSCRIPTEN__)
#define PL_POOL
#else
#define PL_POOL __attribute__((section(".pool")))
#endif

namespace {

/* PARTICLE NOISE without its diffuser: Plaits' ParticleEngine (Emilie Gillet, MIT) as it is, but the all-pass diffuser
 * (an 8,192-sample, 16 KB buffer: no room) left out; below the middle of Morph it gave the dust a short reverberant
 * smear, our reverb's job here (Evan heard the two, 2026-11-22). PL_DIFFUSE (the host only) keeps it. */
class PlParticle : public plaits::Engine {
 public:
  PlParticle() { }
  ~PlParticle() { }
  virtual void Init(stmlib::BufferAllocator *allocator) {
    for (int i = 0; i < plaits::kNumParticles; ++i)
      particle_[i].Init();
    post_filter_.Init();
#ifdef PL_DIFFUSE
    diffuser_.Init(allocator->Allocate<uint16_t>(8192));
#else
    (void)allocator;
#endif
  }
  virtual void Reset() {
#ifdef PL_DIFFUSE
    diffuser_.Reset();
#endif
  }
  virtual void LoadUserData(const uint8_t *user_data) { (void)user_data; }
  IN_RAM virtual void Render(const plaits::EngineParameters &p, float *out, float *aux, size_t size, bool *already_enveloped) {
    using namespace plaits;
    (void)already_enveloped;
    const float f0 = NoteToFrequency(p.note);
    const float density_sqrt = NoteToFrequency(60.0f + p.timbre * p.timbre * 72.0f);
    const float density = density_sqrt * density_sqrt * (1.0f / kNumParticles);
    const float gain = 1.0f / density;
    const float q_sqrt = stmlib::SemitonesToRatio(p.morph >= 0.5f ? (p.morph - 0.5f) * 120.0f : 0.0f);
    const float q = 0.5f + q_sqrt * q_sqrt;
    const float spread = 48.0f * p.harmonics * p.harmonics;
    const bool sync = p.trigger & TRIGGER_RISING_EDGE;
    std::fill(&out[0], &out[size], 0.0f);
    std::fill(&aux[0], &aux[size], 0.0f);
    for (int i = 0; i < kNumParticles; ++i)
      particle_[i].Render(sync, density, gain, f0, spread, q, out, aux, size);
    post_filter_.set_f_q<stmlib::FREQUENCY_DIRTY>(f0 < 0.49f ? f0 : 0.49f, 0.5f);
    post_filter_.Process<stmlib::FILTER_MODE_LOW_PASS>(out, out, size);
#ifdef PL_DIFFUSE
    const float raw_sqrt = 2.0f * fabsf(p.morph - 0.5f), raw = raw_sqrt * raw_sqrt;
    const float diffusion = p.morph < 0.5f ? raw : 0.0f;
    diffuser_.Process(0.8f * diffusion * diffusion, 0.5f * diffusion + 0.25f, out, size);
#endif
  }
 private:
  plaits::Particle particle_[plaits::kNumParticles];
#ifdef PL_DIFFUSE
  plaits::Diffuser diffuser_;
#endif
  stmlib::Svf post_filter_;
};

constexpr size_t pl_r8(size_t n) { return (n + 7u) & ~static_cast<size_t>(7u); }
constexpr size_t pl_mx(size_t a, size_t b) { return a > b ? a : b; }
constexpr size_t kMemAdd = plaits::kNumHarmonics * sizeof(float);
constexpr size_t kMemSm = plaits::kChordNumChords * plaits::kChordNumNotes * sizeof(float)   /* the chords' ratios */
                          + plaits::kChordNumChords * sizeof(int)                            /* their note counts */
                          + plaits::kChordNumNotes * sizeof(float)                           /* the sorted ratios */
                          + 1024 * sizeof(plaits::Ensemble::E::T);                           /* the ensemble's lines */
constexpr size_t kMemVa = plaits::kMaxBlockSize * sizeof(float);
constexpr size_t kMemSw = plaits::kNumSwarmVoices * sizeof(plaits::SwarmVoice);
constexpr size_t kWaveMap = 256;    /* the wavetable's map: Init allocates one bank's 64, LoadUserData fills all 4
                                     * banks' 256 (in Plaits the rest lands in the next allocation) */
constexpr size_t kFpAdd = pl_r8(sizeof(plaits::AdditiveEngine)) + pl_r8(kMemAdd);
constexpr size_t kFpSm = pl_r8(sizeof(plaits::StringMachineEngine)) + pl_r8(kMemSm);
constexpr size_t kFpVa = pl_r8(sizeof(plaits::VirtualAnalogEngine)) + pl_r8(kMemVa);
constexpr size_t kFpSw = pl_r8(sizeof(plaits::SwarmEngine)) + pl_r8(kMemSw);
constexpr size_t kFpWt = pl_r8(sizeof(plaits::WavetableEngine));              /* its map is shared: below */
constexpr size_t kFpGr = pl_r8(sizeof(plaits::GrainEngine));
constexpr size_t kFpOther = pl_mx(pl_mx(kFpAdd, kFpVa), pl_mx(pl_mx(kFpSw, kFpWt), kFpGr));
constexpr size_t kArena = pl_mx(kFpSm, kFpOther) + kFpOther;
constexpr size_t kMemNo = plaits::kMaxBlockSize * sizeof(float);
constexpr size_t kFpNo = pl_r8(sizeof(plaits::NoiseEngine)) + pl_r8(kMemNo);
#ifdef PL_DIFFUSE
constexpr size_t kFpPa = pl_r8(sizeof(PlParticle)) + 8192 * sizeof(uint16_t);
#else
constexpr size_t kFpPa = pl_r8(sizeof(PlParticle));
#endif
constexpr size_t kNzArena = kFpNo + kFpPa;   /* the noise source's two, one from each end (a change crossfades) */

struct pl_slot {
    plaits::Engine *eng;
    int which;
};

char pl_area[2][kArena] __attribute__((aligned(8))) PL_POOL;   /* a drone's two engines */
char pl_nz_area[2][kNzArena] __attribute__((aligned(8))) PL_POOL;   /* each drone's noise source's */
pl_slot pl_s[4][2] PL_POOL;                  /* drone I's engines, drone II's, their noise sources' (slots 2, 3) */
const int16_t *pl_wmap[kWaveMap] PL_POOL;   /* one wave map for every wavetable: LoadUserData writes it the same
                                             * each time (pointers to the built-in waves), and only there */

size_t pl_fp(int which)
{
    switch (which) {
    case PL_ADDITIVE: return kFpAdd;
    case PL_STRINGMACH: return kFpSm;
    case PL_VA: return kFpVa;
    case PL_SWARM: return kFpSw;
    case PL_WAVETABLE: return kFpWt;
    case PL_NOISE: return kFpNo;
    case PL_PARTICLE: return kFpPa;
    default: return kFpGr;
    }
}

template <class E>
plaits::Engine *pl_new(char *at, stmlib::BufferAllocator *a, size_t mem)
{
    E *e = new (at) E();
    a->Init(at + pl_r8(sizeof(E)), mem);
    return e;
}

plaits::Engine *pl_make(char *at, int which)
{
    stmlib::BufferAllocator a(0, 0);
    plaits::Engine *e;
    switch (which) {
    case PL_ADDITIVE: e = pl_new<plaits::AdditiveEngine>(at, &a, kMemAdd); break;
    case PL_STRINGMACH: e = pl_new<plaits::StringMachineEngine>(at, &a, kMemSm); break;
    case PL_VA: e = pl_new<plaits::VirtualAnalogEngine>(at, &a, kMemVa); break;
    case PL_SWARM: e = pl_new<plaits::SwarmEngine>(at, &a, kMemSw); break;
    case PL_WAVETABLE:
        e = pl_new<plaits::WavetableEngine>(at, &a, 0);
        a.Init(pl_wmap, sizeof pl_wmap);
        break;
    case PL_NOISE: e = pl_new<plaits::NoiseEngine>(at, &a, kMemNo); break;
#ifdef PL_DIFFUSE
    case PL_PARTICLE: e = pl_new<PlParticle>(at, &a, 8192 * sizeof(uint16_t)); break;
#else
    case PL_PARTICLE: e = pl_new<PlParticle>(at, &a, 0); break;
#endif
    default: e = pl_new<plaits::GrainEngine>(at, &a, 0); break;  /* the formant (Plaits' "granular formant") */
    }
    e->Init(&a);
    if (which == PL_WAVETABLE)      /* the map's other 192 (Init took one bank's 64) */
        a.Allocate<const int16_t *>(kWaveMap - 64);
    if (a.free() != 0)              /* took less than its share: one of its allocations failed (a newer Plaits?) */
        return 0;                   /* (silence, never a null buffer) */
    e->LoadUserData(0);             /* as Plaits' Voice does (the wavetable's map; nothing for the others) */
    e->Reset();
    return e;
}

plaits::Engine *pl_get(int g, int which, int keep)   /* drone g's engine `which`, built in the slot not holding `keep` */
{
    const int nz = g >= 2;                             /* a noise source: its own area, its two engines only */
    pl_slot *s = pl_s[g & 3];
    int i;
    if (nz && which != PL_NOISE && which != PL_PARTICLE)
        return 0;
    for (i = 0; i < 2; i++)
        if (s[i].eng && s[i].which == which)
            return s[i].eng;
    i = s[0].eng && s[0].which == keep ? 1 : 0;
    char *at = (nz ? pl_nz_area[g & 1] : pl_area[g & 1]) + (i ? (nz ? kNzArena : kArena) - pl_fp(which) : 0);
    s[i].eng = pl_make(at, which);
    s[i].which = which;
    return s[i].eng;
}

plaits::Engine *(*volatile const pl_get_far)(int, int, int) = pl_get;   /* pl_eng_render's way to it (RAM code calls
                                                                        * the flash only through a pointer) */

}  // namespace

/* THE MUTABLE NOISES' BOOM TAKEN OUT (ledger 172, the 0.4 QA): tuned to a low note, Filtered and Particle put most of
 * their energy under 200 Hz, where the ear hears little; made up to our white noise there, it filled the headroom (a
 * drone on D2, the noise an octave up: 5-11 % of samples in the output's clip at every Noise from 100 to 200). With
 * the engine tuned no lower than C3 (drone_plaits.c), a two-pole high-pass (Butterworth, NZ_HPF Hz) on the noise slots
 * takes out the boom and leaves what's heard: at or over our white noise all along the knob, under 0.5 % clipped */
#ifndef NZ_HPF
#define NZ_HPF 200
#endif
namespace {
constexpr float kHpK = 3.14159265f * NZ_HPF / 44100.0f, kHpQ = 0.70710678f;   /* tan(k) ~ k this low */
constexpr float kHpN = 1.0f / (1.0f + kHpK / kHpQ + kHpK * kHpK);
constexpr float kHpB0 = kHpN, kHpA1 = 2.0f * (kHpK * kHpK - 1.0f) * kHpN, kHpA2 = (1.0f - kHpK / kHpQ + kHpK * kHpK) * kHpN;
float pl_hp[2][2];                                     /* each noise slot's state (transposed direct form II) */
}

extern "C" IN_RAM void pl_eng_render(int g, const pl_req_t *q, int16_t *ring, uint32_t w, uint32_t n)
{
    if (q->eng <= PL_OURS || q->eng >= PL_NALL)
        return;
    const bool two = q->old > PL_OURS && q->old < PL_NALL && q->old != q->eng;
    plaits::Engine *e = pl_get_far(g, q->eng, two ? q->old : PL_OURS);
    plaits::Engine *o = two ? pl_get_far(g, q->old, q->eng) : 0;
    if (!e) {                                          /* (never: pl_make's check) */
        for (uint32_t j = 0; j < n; j++)
            ring[(w + j) & (PL_RING - 1u)] = 0;
        return;
    }
    plaits::EngineParameters p;
    float x = q->x;
    p.trigger = plaits::TRIGGER_UNPATCHED;
    p.note = q->note;
    p.timbre = q->timbre;
    p.morph = q->morph;
    p.harmonics = q->harm;
    p.accent = 0.8f;
    plaits::EngineParameters po = p;                   /* the one it crossfades from, at its own settings */
    po.timbre = q->o_timbre;
    po.morph = q->o_morph;
    po.harmonics = q->o_harm;
    plaits::chord_tune = q->tun;                       /* the String machine's chords on the Tuning (Evan, 2026-11-22) */
    while (n) {
        const uint32_t k = n < plaits::kMaxBlockSize ? n : plaits::kMaxBlockSize;
        float out[plaits::kMaxBlockSize], aux[plaits::kMaxBlockSize], out2[plaits::kMaxBlockSize];
        bool env = false;
        e->Render(p, out, aux, k, &env);
        if (o)
            o->Render(po, out2, aux, k, &env);
        for (uint32_t j = 0; j < k; j++) {             /* the Voice's: out x 0.8, inverted, 16 bits */
            float y = out[j] * q->g_new;
            if (o) {                                   /* an equal-power crossfade: two different sounds, no dip */
                const float a = x < 1.0f ? x : 1.0f;
                y = y * fm_sqrtf(a) + out2[j] * q->g_old * fm_sqrtf(1.0f - a);
                x += q->xs;
            }
            if (g >= 2) {                              /* a noise slot: the boom out (b = b0, -2 b0, b0) */
                float *h = pl_hp[g & 1];
                const float v = kHpB0 * y + h[0];
                h[0] = -2.0f * kHpB0 * y - kHpA1 * v + h[1];
                h[1] = kHpB0 * y - kHpA2 * v;
                y = v;
            }
            int32_t s = 1 + static_cast<int32_t>(y * (0.8f * -32767.0f));
            ring[(w + j) & (PL_RING - 1u)] = static_cast<int16_t>(s < -32768 ? -32768 : s > 32767 ? 32767 : s);
        }
        w += k;
        n -= k;
    }
}

#if !defined(OM_HOST) && !defined(__EMSCRIPTEN__)
extern "C" void __cxa_pure_virtual(void) { for (;;) {} }   /* (Engine's pure virtuals: never called) */
#endif

extern "C" void pl_eng_reset(int g)    /* the next render builds its engine anew */
{
    for (int i = 0; i < 2; i++) {
        pl_s[g & 3][i].eng = 0;
        pl_s[g & 3][i].which = PL_OURS;
    }
}
