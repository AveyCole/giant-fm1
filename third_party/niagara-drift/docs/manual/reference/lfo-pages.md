---
title: LFO sends, FX LFO, Mods
intro: "LFO: where the LFO goes, and what else it moves"
---

<!-- SPDX-License-Identifier: GPL-3.0-only -->

## LFO sends, FX LFO, Mods

Where the LFO goes, and what else it moves: the drones, the effects, its own speed.

## Knobs

[[LFO]] always opens LFO sends; [[LFO]] again, FX LFO; again, Mods. The LFO's rate and shapes are on the left knobs: see [LFO](lfo.md).

<img src="../../img/knobs-lfo.png" width="520" alt="Knobs 1 to 4 on LFO sends (each drone's pitch and cutoff), FX LFO (the delay's time and repeats, the reverb's mix and Damp) and Mods (speed mod, source, none, cross-mod)">

## LFO sends

<img class="shot" src="../../img/screen-lfo.png" width="240" alt="The LFO sends page: the two LFOs on one line, each drone's sends as sentences with their keys, then the rate and the SEL box for the noise sends">

| KNOB 1 | KNOB 2 | KNOB 3 | KNOB 4 |
|---|---|---|---|
| I pitch (or wave) | I cutoff (or resonance) (+ SEL: noise) | II pitch (or wave) | II cutoff (or resonance) (+ SEL: noise) |

| Knob | What it does |
|---|---|
| **Pitch send** | How far the LFO moves the drone's pitch, or its wave instead ([[G#3]], [[G#4]] on the LFO pages); on an engine, "osc": its Wave and Width, a quarter cycle apart |
| **Cutoff send** | How far the LFO moves the drone's cutoff, or its resonance instead ([[C#4]], [[C#5]] on the LFO pages). On the resonance it sweeps by how much the filter rings, so the ring rises and falls evenly and is heard at middle depths; near 100 it reaches the top, where the filter rings on its own |
| **Noise send** | Hold [[SEL]] and turn the cutoff send: how far the same LFO moves the drone's noise, on its own. Filtered gets grainy and dark, then opens to a bright hiss; Particle thins to single drops, then thickens into a rush. Only on those two noises |

The noise send uses the cutoff send's LFO ([[A#3]], [[A#4]]) but has its own depth. Set the cutoff send to 0 and the
noise breathes alone; set them the opposite way round and the noise opens as the filter closes.

### How a send works

Each send is a chain: which LFO, how much, scaled by Movement, and what it moves.

<img class="diagram" src="../media/lfo-chain.svg" alt="One send, drone I's pitch: LFO I, LFO II or both, picked with F#3; how much with KNOB 1, the middle none; scaled by Movement (ALGORITHM); then G#3 picks what it moves, drone I's pitch (key off) or its wave (key on). Drone I's cutoff is the same with A#3, KNOB 2 and C#4 (cutoff or resonance); drone II's two use its own keys and KNOB 3 and 4.">

Drone I's pitch send. Its cutoff send is the same with [[A#3]], KNOB 2 and [[C#4]] (cutoff or resonance); drone II's two use its own keys and KNOB 3 and 4.

### Which LFO, and what it moves

On the LFO pages, each drone's four black keys pick the LFO for each send and what it moves.

<img src="../../img/black-keys-sends.png" width="560" alt="The black keys on the LFO pages with each drone's four send keys picked out: F#3 to C#4 for drone I, F#4 to C#5 for drone II">

## FX LFO

<img class="shot" src="../../img/screen-lfo3.png" width="240" alt="The FX LFO page: the clock and the two waves, the key D#5 and the LFO it sends, and a bracket to the delay's time, its repeats, the reverb's mix and its Damp, each lit by its depth">

The LFO on the effects: a depth for each, all moving at once.

| KNOB 1 | KNOB 2 | KNOB 3 | KNOB 4 |
|---|---|---|---|
| Time | Repeat | Mix | Damp |

| Knob | What it does |
|---|---|
| **Time** | How far the LFO moves the delay's time, up to ±25%: the echoes bend in pitch |
| **Repeat** | How far it moves the delay's repeats, up to ±85 |
| **Mix** | How far it moves the reverb's mix, up to the whole way from dry to all wet |
| **Damp** | How far it moves the reverb's Damp, up to ±100: the tail darkens and opens |

### How FX LFO works

<img class="diagram" src="../media/lfo-fx.svg" alt="FX LFO: LFO I, II or both, picked with D#5, scaled by Movement (ALGORITHM), move four things at once: the delay's time (KNOB 1, Time, up to 25%), its repeats (KNOB 2, Repeat, up to 85), the reverb's mix (KNOB 3, Mix, dry to all wet) and its Damp (KNOB 4, up to 100).">

[[D#5]] picks the LFO for all four, and Movement scales them, as it does the sends. Each knob is named and placed as on
the FX pages: the delay's half first, then the reverb's.

## Mods

<img class="shot" src="../../img/screen-lfo2.png" width="240" alt="The Mods page: SPEED, the LFO's clock feeding LFO I and II, from LFO II; CROSS-MOD, its mode and its key">

| KNOB 1 | KNOB 2 | KNOB 3 | KNOB 4 |
|---|---|---|---|
| Speed mod | Source (LFO) | | X-mod |

| Knob | What it does |
|---|---|
| **Speed mod** (on screen Speed) | The LFO speeds up and slows down on one of its own waves, up to 3 octaves either way |
| **Source** | Which LFO moves the speed: I, II or both |
| **X-mod** | How deep cross-mod goes, in the mode [[F#5]] picks: cutoff (I moves II's cutoff), pitch (the drones bend each other, cross-FM) or snarl |

### How the Mods work

<img class="diagram" src="../media/lfo-mods.svg" alt="Mods' two things. Speed mod: LFO I, II or both speed up and slow down the clock itself, KNOB 1 how far (up to 3 octaves), KNOB 2 which LFO. Cross-mod is not the LFO: the drones move each other, KNOB 4 how deep, F#5 picks the mode: I moves II's cutoff, bend each other (cross-FM), or Snarl, the sound bending both.">

Mods shows two things, each titled: SPEED (KNOB 1 and 2) moves with the LFO; CROSS-MOD (KNOB 4) doesn't: it's the drones moving each other.

## Where the LFO goes

<img class="diagram" src="../media/lfo-map.svg" alt="The whole LFO: the clock (SELECT, its rate) drives LFO I (OCT− picks its shape) and LFO II (OCT+). Both, scaled by Movement (ALGORITHM), can reach five places, each with a key that picks LFO I, II or both: drone I's pitch or wave (F#3, G#3, KNOB 1), drone I's cutoff or resonance (A#3, C#4, KNOB 2), drone II's pitch or wave (F#4, G#4, KNOB 3), drone II's cutoff or resonance (A#4, C#5, KNOB 4), and the delay and reverb (D#5, FX LFO's KNOB 1 to 4). Speed mod (Mods KNOB 1 and 2) feeds the waves back to speed up and slow down the clock.">

Everything the LFO can reach, on the three pages. Each key picks LFO I, II or both for its place; Speed mod lets the waves speed up and slow down the clock itself.

## Good to know

### Sends

- **Every black key on the LFO pages:** see [Black keys](black-keys.md#lfo-keys).
- **Under each send's value,** how far it swings as heard ("±12c", "±3.6 oct"), Movement included.
- **On the wave and resonance,** 100 sweeps the whole range, turning at the ends so it keeps moving.
- **On an engine,** the wave send moves the Osc page's two knobs, Wave and Width (Row and Column on Wavetable),
  Width a quarter cycle apart, so the two circle; the page names it "→ osc": [Engines](osc.md#engines).
- **Movement** (ALGORITHM) scales the sends and FX LFO, not Speed mod or Cross-mod.
- **The rate** shows at the bottom left ("rate 26s", or "cycle 4 bars" on a MIDI clock). "mvmt 0%" in its place:
  Movement is at 0, so nothing moves.
- **The noise sends** start at +85 and −85, as the cutoff sends do, so a noise picked on a new sound breathes with its
  drone. A sound saved before them keeps its noise still (its sends at 0).
- **Locked to the Swell** ([[D#4]] held) isn't drawn on the page: the screen says it as you hold the key ("LFO to
  Swell", "Locked"), and the key stays lit while it's locked.

### FX LFO

- **Time and Repeat** are heard only with some delay mix ([Space](space.md)), Damp only with some reverb.
- **Under each depth,** how far it swings as heard ("±20%", "±68"), Movement included.
- **Each sweep turns at its setting's ends** instead of sitting there; the repeats turn at 85, where they would run
  away, so they never howl.
- **The knob on Space or Details** is where the sweep swings around; near an end, that side's swing shrinks so it
  turns there.

### Mods

- **Cross-mod's modes,** as the screen names them: *cutoff* (drone I's sound moves drone II's filter); *pitch* (each
  drone bends the other's pitch, from rough to metallic); *snarl* (the finished sound bends both: a growl).
- **Cross-mod** bends around the pitches you set; they stay where they are.

### Pictures

- On LFO sends, each drone's sends as a sentence with its keys ("[F#3] LFO II → [G#3] wave"), the
  two LFOs above. On FX LFO, the clock and waves, [[D#5]] and the LFO it sends, and a bracket to the four effects,
  each lit by its depth. On Mods, SPEED: the LFO's clock feeding LFO I and II ("from II" when one moves it);
  CROSS-MOD: its mode with its key.
