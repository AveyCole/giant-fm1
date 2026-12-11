---
title: Space, Details, Strings
intro: "FX: the delay, the drive, the reverb and the strings"
---

<!-- SPDX-License-Identifier: GPL-3.0-only -->

## Space, Details, Strings {#space-and-details}

The effects: a delay with six types, a drive, a reverb with five, and eight strings that ring with the drones.

## Knobs

[[FX]] opens Space, the amounts you play; [[FX]] again, Details, what you set before playing; a third time,
Strings.

<img src="../../img/knobs-space.png" width="520" alt="Knobs 1 to 4 on Space (delay repeats, delay mix, reverb length, reverb mix), Details (drive, delay time, reverb damp, reverb type) and Strings (mix, chord, tone, length)">

| Page | KNOB 1 | KNOB 2 | KNOB 3 | KNOB 4 |
|---|---|---|---|---|
| Space | Delay repeats | Delay mix | Reverb length | Reverb mix |
| Details | Drive (after the delay) | Delay time · SEL: delay type | Reverb damp | Reverb type · SEL: into reverb |
| Strings | Mix | Chord | Tone · SEL: Hollow | Length |

## Delay

<img class="shot" src="../../img/screen-fx.png" width="240" alt="The Space page: the delay's echoes as half-rings on the left, the reverb's tail as rings on the right">

| Knob | What it does |
|---|---|
| **Repeats** (on screen Repeat) | How many echoes. Past about 85 they run away into self-oscillation |
| **Mix** | How loud the echoes are |
| **Time** | 70 ms to 1.45 s. Turning it bends the echoes' pitch, as tape does |
| **Type** | [[SEL]] + Time: one of six ([Delay types](#delay-types)) |
| **Drive** | Distorts the drones and their echoes together: ghost notes, beating, crackle |

### Delay types

Plain to most alive.

| Type | What you hear |
|---|---|
| **Clean** | The echoes as played, no wow: a just-tuned drone stays still |
| **Wide** | The right side's echoes at three-quarters of the left's time |
| **Ping-pong** | The echoes bounce from side to side |
| **Tape** | Warm, with a gentle wow; a new sound starts with it |
| **Grain** | Tape shaken by its own echoes |
| **Self** | Tape that sags as its echoes get louder |

## Reverb

<img class="shot" src="../../img/screen-fx2.png" width="240" alt="The Details page: drive, time, damp and type, with the two SEL choices above">

| Knob | What it does |
|---|---|
| **Length** | 0.3 to 40 s. At the top, **Inf**: a freeze |
| **Mix** | How loud the reverb is |
| **Damp** | Darkens the tail |
| **Type** | One of five ([Reverb types](#reverb-types)) |
| **Into reverb** | [[SEL]] + Type: Both, Echoes or Drones |

### Reverb types

Smallest to largest, then the two that move.

| Type | What you hear |
|---|---|
| **Room** | Small and close |
| **Hall** | A hall: larger, a little further away |
| **Cathedral** | The largest and furthest, the tail starting latest |
| **Chorus hall** | A hall whose tail swings and shimmers, the widest |
| **Shimmer** | The Hall with an octave above what's playing, washing in over about 8 s |

A type changed while a drone plays comes in at about the old one's level, then eases to its own over a few seconds
(not at Inf, nor in the first few seconds after PLAY or a preset).

A long tail, turned up loud on a loud sound, is held back once it grows past a ceiling, so only its loudest swells
are trimmed; at Inf the ceiling is lower.

## Strings

<img class="shot" src="../../img/screen-strings.png" width="240" alt="The Strings page: eight strings between a nut and a bridge, each in its own lane, shimmering as they ring">

Eight strings tuned to a chord on drone I, ringing in sympathy with the drones, before the delay and the reverb.

| Knob | What it does |
|---|---|
| **Mix** | How loud the strings are, from a faint ring low on the knob to louder than the drones. At 0 they're off; turned up from 0 they wash in over 4 s, and back to 0 they wash out |
| **Chord** | The notes they're tuned to, around drone I: low, the octave and fifth under it; turned up, fifths and octaves over it. It moves in steps |
| **Tone** | Darker to brighter |
| **Length** | How long they ring, from a short pluck to a long hum; at 100, about 40 s after the drones stop, as the reverb's longest |
| **Hollow** | [[SEL]] + Tone: where the drones touch the strings, from the end (thin and bright) to the middle (hollow) |

## Good to know

### Delay

- **Drive** sits after the delay and before the reverb, and holds the loudness: the first fifth blends a little in,
  then up to a hard clip.
- **Runaway repeats** are held by a soft clip; [the header](controls.md#screen-header) says "runaway".

### Reverb

- **Into reverb:** Both (the drones and their echoes), Echoes (the drones stay dry), Drones (the echoes stay dry on
  top).
- **A freeze** holds what's in it (Damp is out at Inf); PLAY to stop lets it go.

### Both

- **Changing type** crossfades once your hand rests on one; the type knobs go round both ways.
- **The pictures:** on Space, the echoes as half-rings on the left and the reverb's tail as rings on the right; on
  Details, the same with the SEL choices above Time and Type. Each is drawn on a time line that opens out near its
  start, so short and long times both show: the echoes' half spans 2 s, the reverb's 40 s. The knobs' values are the
  delay's Time and the reverb's Length.
- The delay and reverb are ChoralRoot's design (see [About](../about.md#where-it-came-from)).

### Strings

- **Mix 0 is off**: no key turns them on; a scene or preset with Mix 0 turns them off, fading out.
- **After a stop** they ring out by Length, as the reverb does: [Fade](setup.md) takes the drones out, then the strings
  die away on their own.
- **They follow the Tuning**: the octaves stay pure, each fifth is the Tuning's.
- **The picture:** eight strings between a nut and a bridge, each shimmering as wide as you hear it: Mix makes them
  wider, Chord tightens the ripple, Tone takes it from round to pointed, Length carries it farther along the string,
  Hollow moves where it's widest; gray and still when off.
- **On the second core:** they run on the FM-1's second processor. An FM-1 that can't run it says "Not on this FM-1"
  on the page, and the strings stay silent; everything else plays as before.
- They're Mutable Instruments Rings' sympathetic strings, by Emilie Gillet (see [About](../about.md#where-it-came-from)).
