---
title: Noise and Life
intro: "ENV: each drone's noise and its setup; Feedback, Drift, Character, Age"
---

<!-- SPDX-License-Identifier: GPL-3.0-only -->

## Noise and Life {#life-and-noise}

Each drone's noise: white to pink, or one of two noises tuned to the drone; and what keeps the drones alive and worn.

## Knobs

[[ENV]] opens Noise; [[ENV]] again, Noise setup; again, Life.

<img src="../../img/knobs-life.png" width="520" alt="Knobs 1 to 4 on Noise (each drone's noise and its source's main setting), Noise setup (each source's other two settings) and Life (feedback, drift, character, age)">

## Noise

<img class="shot" src="../../img/screen-tone.png" width="240" alt="The Noise page: drone I's filtered noise as a hill on its note, drone II's particle noise as a taller hill full of drops">

| KNOB 1 | KNOB 2 | KNOB 3 | KNOB 4 |
|---|---|---|---|
| I noise (+ SEL: source) | I color, reso or density | II noise (+ SEL: source) | II color, reso or density |

Each drone has its own noise source; [[SEL]] + KNOB 1 / 3 picks it, round and round: Filtered, Particle, White-pink. A
drone with no noise in a preset, or in a new FM-1's sound, is on Filtered, so turning its noise up starts there.

| Source | What it is | KNOB 2 / 4 |
|---|---|---|
| **Filtered** | Noise through a resonant filter tuned to the drone: air to a whistle | **Reso**: a wide band of air (0) to a narrow whistle (100) |
| **Particle** | Little resonant drops at random, around the drone's note | **Density**: a drop now and then (0) to a rush (100) |
| **White-pink** | Plain noise, not tuned: hiss to rumble | **Color**: white (left) to pink (right) |

| Knob | What it does |
|---|---|
| **Noise** | How much noise beside the oscillators: 100 is level with a saw. Past 100 the drone's oscillators, partner and sub fade out; at 200 you hear its noise alone ("only" under the number) |

## Noise setup

<img class="shot" src="../../img/screen-noise2.png" width="240" alt="The Noise setup page: each drone's noise on a line marked note, +1, +2, +3, drone I's a filter's hill, drone II's single drops">

| KNOB 1 | KNOB 2 | KNOB 3 | KNOB 4 |
|---|---|---|---|
| I clock or ring | I filter or scatter | II clock or ring | II filter or scatter |

| Knob | What it does |
|---|---|
| **Clock** (Filtered) | The noise's own rate: high is smooth; turned down, it gets grainy |
| **Filter** (Filtered) | The filter's shape: low-pass (left), band-pass (middle), high-pass (right) |
| **Ring** (Particle) | Each drop's ring: a tap (left) to a long ping (right) |
| **Scatter** (Particle) | How far the drops' pitches spread around the note: all on it (0) to four octaves either way (100) |
| **Octave** ([[SEL]] + KNOB 1 / 3) | Where Filtered and Particle sit: on the drone's note, or 1, 2 or 3 octaves above (+1 to start) |

White-pink isn't tuned and has nothing to set here: its half says "white-pink: no setup".

## Life

<img class="shot" src="../../img/screen-life.png" width="240" alt="The Life page: feedback rings, a flame, a hand-drawn wave and a worn wave above the four knobs">

| KNOB 1 | KNOB 2 | KNOB 3 | KNOB 4 |
|---|---|---|---|
| Feedback | Drift | Character | Age |

| Knob | What it does |
|---|---|
| **Feedback** (on screen Feedbk) | The finished sound, after the delay and reverb, fed back into the drones: a resonant, thickening color. Past about 70 it sings on its own |
| **Drift** | Slow random modulation: each drone's pitch, cutoff, wave, level and partner detune wander around where you set them. 0 holds everything still |
| **Character** (on screen Char.) | The oscillators from clean to vintage: softer edges, a bent saw, a little pitch jitter |
| **Age** | Wear like an old tape: darker, a little hiss, slow wow and flutter |

## Good to know

- **Feedback** is timed to drone I's pitch, so it mostly rings on drone I's harmonics; with a high resonance it can
  sing at the filter's peak instead. It holds about the same loudness when it sings.
- **Age** wears in over about 20 s, and out as slowly. Character is the oscillators' own wear; Age is the tape's.
- **Where the noise goes:** white-pink goes through the drone's filter, so it follows the cutoff, resonance and the
  filter's LFO. Filtered and Particle come after the filter: they have their own filter or ring, so a low cutoff
  doesn't hide them. The LFO reaches them by each drone's noise send (LFO sends, [[SEL]] + KNOB 2 / 4): it moves
  Filtered's Clock or Particle's Density, and the pictures move with it ([LFO sends](lfo-pages.md#lfo-sends)). Both follow the drone's pitch, with its LFO and Drift: change the note and they move with it.
- **A sound keeps its noise:** each drone's source, its settings and its octave are saved with the sound, in scenes
  and Presets. A source picked by hand fades in over half a second; a scene's, over half its Scene time.
- **The pictures:** on Life, rings for Feedback (the outer one red once it sings), a flame for Drift, a wave going
  hand-drawn for Character, a worn saw for Age. On Noise, each drone's noise across its pitch, from an octave under
  the drone's note to four above, as tall as it sounds (from nothing at Noise 0), white-pink cut off by the drone's
  filter; Filtered's Reso a peak rising from its hill; Particle's drops are the specks. On Noise setup, each noise's
  own shape on a line marked note, +1, +2, +3 octaves, as tall as on Noise (at Noise 0, gray); Particle's drops drawn
  one by one, coming and going.
