// Copyright 2014 Emilie Gillet.
//
// Author: Emilie Gillet (emilie.o.gillet@gmail.com)
//
// Permission is hereby granted, free of charge, to any person obtaining a copy
// of this software and associated documentation files (the "Software"), to deal
// in the Software without restriction, including without limitation the rights
// to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
// copies of the Software, and to permit persons to whom the Software is
// furnished to do so, subject to the following conditions:
// 
// The above copyright notice and this permission notice shall be included in
// all copies or substantial portions of the Software.
// 
// THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
// IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
// FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
// AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
// LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
// OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
// THE SOFTWARE.
// 
// See http://creativecommons.org/licenses/MIT/ for more information.
//
// -----------------------------------------------------------------------------
//
// Ensemble FX.

#ifndef PLAITS_DSP_FX_ENSEMBLE_H_
#define PLAITS_DSP_FX_ENSEMBLE_H_

#include "stmlib/stmlib.h"

#include "stmlib/dsp/dsp.h"

#include "plaits/dsp/oscillator/sine_oscillator.h"
#include "plaits/dsp/fx/fx_engine.h"
#include "plaits/resources.h"

namespace plaits {

class Ensemble {
 public:
  typedef FxEngine<1024, FORMAT_16_BIT> E;  // Niagara Drift: 16-bit lines (2 KB a drone, was 4)
  
  Ensemble() { }
  ~Ensemble() { }
  
  void Init(E::T* buffer) {
    engine_.Init(buffer);
    phase_1_ = 0;
    phase_2_ = 0;
  }
  
  void Reset() {
    engine_.Clear();
  }
  
  void Process(float* left, float* right, size_t size) {
    typedef E::Reserve<511, E::Reserve<511> > Memory;
    E::DelayLine<Memory, 0> line_l;
    E::DelayLine<Memory, 1> line_r;
    E::Context c;
    // Niagara Drift (2026-11-28, after JamesOS): the block's constants worked out once, not every sample (the writes
    // through left / right kept the compiler from it); the same values
    const float dry_amount = 1.0f - amount_ * 0.5f;
    const float amount = amount_;
    const float a = depth_ * 160.0f;
    const float b = depth_ * 16.0f;
    
    const uint32_t one_third = 1417339207UL;
    const uint32_t two_third = 2834678415UL;
    while (size) {
      // Update LFO.
      phase_1_ += 67289; // 0.75 Hz
      phase_2_ += 589980; // 6.57 Hz
      float slow_0 = SineRaw(phase_1_);
      float slow_120 = SineRaw(phase_1_ + one_third);
      float slow_240 = SineRaw(phase_1_ + two_third);
      float fast_0 = SineRaw(phase_2_);
      float fast_120 = SineRaw(phase_2_ + one_third);
      float fast_240 = SineRaw(phase_2_ + two_third);
      
      // Max deviation: 176
      
      const float mod_1 = slow_0 * a + fast_0 * b + 192;
      const float mod_2 = slow_120 * a + fast_120 * b + 192;
      const float mod_3 = slow_240 * a + fast_240 * b + 192;

      // Niagara Drift (2026-11-28, after JamesOS): SineRaw reads one table cell, so the three offsets hold for as
      // many samples as all six reads stay in their cells; the same values, read once a run
      size_t run = 1 + RunInCell(phase_1_, 67289u);
      const size_t run_2 = 1 + RunInCell(phase_2_, 589980u);
      if (run_2 < run) run = run_2;
      if (size < run) run = size;
      size -= run;
      phase_1_ += (run - 1) * 67289u;
      phase_2_ += (run - 1) * 589980u;
      
      for (size_t i = 0; i < run; ++i) {
        engine_.Start(&c);
        float wet = 0.0f;
      
        // Sum L & R channel to send to chorus line.
        c.Read(*left, 1.0f);
        c.Write(line_l, 0.0f);
        c.Read(*right, 1.0f);
        c.Write(line_r, 0.0f);
      
        c.Interpolate(line_l, mod_1, 0.33f);
        c.Interpolate(line_l, mod_2, 0.33f);
        c.Interpolate(line_r, mod_3, 0.33f);
        c.Write(wet, 0.0f);
        *left = wet * amount + *left * dry_amount;
        
#ifndef PLAITS_NO_AUX  // Niagara Drift (2026-11-28): the right channel (the String machine's aux) isn't heard
                       // there; its input still goes into line_r, which the left reads
        c.Interpolate(line_r, mod_1, 0.33f);
        c.Interpolate(line_r, mod_2, 0.33f);
        c.Interpolate(line_l, mod_3, 0.33f);
        c.Write(wet, 0.0f);
        *right = wet * amount + *right * dry_amount;
#endif
        left++;
        right++;
      }
    }
  }
  
  // the samples after this one that phase (and phase + a third, + two thirds) stay in their sine cells, stepping by
  // step (the three reads' cell boundaries, in order within a cell: first, second, the cell's own end)
  static inline uint32_t RunInCell(uint32_t phase, uint32_t step) {
    const uint32_t cell = 1u << (32 - kSineLUTBits);
    const uint32_t mask = cell - 1u;
    const uint32_t first = cell - (1417339207UL & mask);   // phase + a third leaves its cell
    const uint32_t second = cell - (2834678415UL & mask);  // phase + two thirds
    static_assert(((1u << (32 - kSineLUTBits)) - (1417339207UL & ((1u << (32 - kSineLUTBits)) - 1u))) <
                  ((1u << (32 - kSineLUTBits)) - (2834678415UL & ((1u << (32 - kSineLUTBits)) - 1u))),
                  "the thirds' boundaries in order");
    const uint32_t f = phase & mask;
    const uint32_t end = f < first ? first : (f < second ? second : cell);
    return (end - 1u - f) / step;
  }
  
  inline void set_amount(float amount) {
    amount_ = amount;
  }
  
  inline void set_depth(float depth) {
    depth_ = depth;
  }
  
 private:
  E engine_;
  
  float amount_;
  float depth_;
  
  uint32_t phase_1_;
  uint32_t phase_2_;
  
  DISALLOW_COPY_AND_ASSIGN(Ensemble);
};

}  // namespace plaits

#endif  // PLAITS_DSP_FX_ENSEMBLE_H_