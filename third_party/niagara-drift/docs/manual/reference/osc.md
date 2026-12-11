---
title: Osc and Sub · Drive
intro: "EDIT: each drone's engine and wave, its sub and its drive"
---

<!-- SPDX-License-Identifier: GPL-3.0-only -->

## Osc and Sub · Drive

Each drone's engine and waveform, its sub-oscillator and its drive.

## Knobs

[[EDIT]] opens Osc; [[EDIT]] again, Sub · Drive. KNOB 1–2 are drone I, KNOB 3–4 drone II.

<img src="../../img/knobs-osc.png" width="520" alt="Knobs 1 to 4 on Osc (Wave, Width) and Sub · Drive (Osc/Sb, Drive); KNOB 1 and 2 drone I, KNOB 3 and 4 drone II">

## Osc

<img class="shot" src="../../img/screen-osc.png" width="240" alt="The Osc page: drone I on Wave, its wave between saw and square; drone II on the Swarm engine, its wave as heard, and Scatter 50 on SEL">

| KNOB 1 | KNOB 2 | KNOB 3 | KNOB 4 |
|---|---|---|---|
| I Wave (+ SEL: engine) | I Width (+ SEL: Harmonics) | II Wave (+ SEL: engine) | II Width (+ SEL: Harmonics) |

| Knob | What it does |
|---|---|
| **Wave** | Blends sine → triangle → saw → square |
| **Width** | The square's pulse width |
| **Engine** | Hold [[SEL]] and turn Wave: Wave, or one of six engines from Mutable Instruments Plaits |
| **Harmonics** | Hold [[SEL]] and turn Width: the engine's third control, named for what it does |

### Engines

Each drone plays our Wave oscillator or one of six engines. On an engine, Wave and Width play its two main controls, and the
cards take their names.

| Engine | Wave | Width | Harmonics (+ SEL) | Sound |
|---|---|---|---|---|
| **Analog** | Square | Saw | Detune | Two analog-style waves, from pulse to sync |
| **Wavetable** | Row | Column | Bank | Waves from a grid, gliding through four banks, then stepping through them |
| **Additive** | Peak | Shape | Spread | Organ-like stacks of harmonics, the loudest one moving |
| **Formant** | Freq | Shape | Ratio | Two formants, vowel-like |
| **String machine** | Tone | Voice | Chord | A string ensemble playing a chord, strings to organ |
| **Swarm** | Density | Overlap | Scatter | Eight saws around the note, from a chorus to a buzzing cloud |

Each engine plays about as loud as Wave, so switching to one or turning its knobs mostly changes the sound, not its
level. The first time you pick an engine, it starts at settings that suit it; pick it again and it comes
back as you left it, each drone its own, until the FM-1 is switched off.

The LFO moves both: with a drone's pitch send on the wave ([[G#3]], [[G#4]] on the LFO pages), it moves Wave, and Width a
quarter cycle apart from it, so the two circle (Row and Column go round Wavetable's grid; Additive's peak changes its
shape as it sweeps). The LFO pages call this "osc". Harmonics stays where you set it: it steps.

## Sub · Drive

<img class="shot" src="../../img/screen-source.png" width="240" alt="The Sub · Drive page: each drone's osc and sub lanes, shaped by the drive, and its sub's octave">

| KNOB 1 | KNOB 2 | KNOB 3 | KNOB 4 |
|---|---|---|---|
| I Osc/Sb (+ SEL: sub wave) | I Drive | II Osc/Sb (+ SEL: sub wave) | II Drive |

| Knob | What it does |
|---|---|
| **Osc/Sb** | Crossfades the oscillator with the sub |
| **Sub wave** | Hold [[SEL]] and turn Osc/Sb: Sine, Triangle, Saw or Square |
| **Drive** | Pushes the drone into its filter |

### Sub octave

A black key steps each drone's sub through octaves and subharmonics: [[G#3]] for drone I, [[G#4]] for drone II.

<img src="../../img/black-keys-sub.png" width="560" alt="The black keys with the two sub keys picked out: G#3 for drone I, G#4 for drone II">

## Good to know

- **Picking an engine:** the SEL boxes above the knobs say where: "eng" over KNOB 1 / 3, the Harmonics with its value over KNOB 2 / 4. The engines show as a list over the knobs as you turn, and the
  one you stop on starts when your hand rests, fading in over a second, so turning past the others plays none of them. An engine comes back as you left it, and so does Wave, until the
  FM-1 is switched off. The engine and its settings are saved with the sound and each scene.
- **The String machine's chords** land on the Tuning's notes, as the Strings do: on Just, a just major third.
- **The engines run on the FM-1's second core**, beside the strings. On an FM-1 that started on one core, the drones
  play Wave.
- **On an engine, the partner and the sub stay**, and everything after them (noise, filter, drive, the LFO, Swell).
  The LFO's wave send moves the engine's Wave and Width, a quarter cycle apart ("→ osc" on the LFO page):
  [Engines](#engines).
- **Hard sync, cross-FM and Snarl** bend the Wave oscillator itself. On an engine they reach only the partner and the sub;
  sync's popup says "needs Wave, on drone II".
- **The sine and triangle** are a little louder, so they carry on a small speaker.
- **Width needs a square** in the wave; without one it goes gray, "needs sqr".
- **The sub's octave** shows beside each drone's name ("-1 oct"): −1, −2, ⅓, ⅕, −3, −4.
- **Sub waves:** Sine is the deepest on headphones and the least on a small speaker; Saw the brightest. A change
  glides.
- **The pictures:** on Osc, each drone's engine by its name; on Wave, the wave as Wave and Width shape it, running along; on an engine, its wave as heard; on Sub · Drive, each drone's osc and sub lanes, as loud as their share,
  shaped by the drive.
