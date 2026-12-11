---
title: Setup
intro: "GLO: the room's settings and the Tuning"
---

<!-- SPDX-License-Identifier: GPL-3.0-only -->

## Setup

Settings for the FM-1 itself, not for a sound: how long changes take, the Tuning, the keys' touch and MIDI.

## Knobs

[[GLO]] opens Setup 1; [[GLO]] again, Setup 2; again, MIDI. These belong to the FM-1, not to a sound: scenes don't change them,
except the Tuning.

<img src="../../img/knobs-setup.png" width="520" alt="Knobs 1 to 4 on Setup 1 (fade, morph, scene time), Setup 2 (tuning, tune, stereo, pressure) and MIDI (notes, channel, split at, sync)">

## Setup 1

<img class="shot" src="../../img/screen-setup.png" width="240" alt="The Setup 1 page: the fade, morph and scene times">

| KNOB 1 | KNOB 2 | KNOB 3 | KNOB 4 |
|---|---|---|---|
| Fade | Morph | Scene time | |

| Knob | What it does |
|---|---|
| **Fade** | How long PLAY takes: up to 60 s (1.5 s to start) |
| **Morph** | How long a black key or a new LFO wave takes to move the sound: 0.02–30 s (2 s to start). In a scene's change, its switches take a third of the Scene time when that's longer |
| **Scene time** (on screen Scene) | How long every scene move takes: 0.1 s to 5 minutes (about 8 s to start) |

## Setup 2

<img class="shot" src="../../img/screen-setup2.png" width="240" alt="The Setup 2 page: the Tuning's ring, Tune in Hz, the stereo width and the keys' pressure">

| KNOB 1 | KNOB 2 | KNOB 3 | KNOB 4 |
|---|---|---|---|
| Tuning | Tune | Stereo | Pressure |

| Knob | What it does |
|---|---|
| **Tuning** | The notes the pitch knobs move through ([Tunings](#tunings)) |
| **Tune** | A's pitch: 427 to 453 Hz (440 to start) |
| **Stereo** | Mono to drone I left, drone II right |
| **Pressure** (on screen Press.) | How hard you press the scene keys: up for a light touch, down for a firm one |

## MIDI {#midi}

<img class="shot" src="../../img/screen-midi.png" width="240" alt="The MIDI page: the 16 channels with 1 lit, the split, the clock's beats; Notes Split, Channel 1, Split at C4, Sync on">

| KNOB 1 | KNOB 2 | KNOB 3 | KNOB 4 |
|---|---|---|---|
| Notes | Channel | Split at | Sync |

| Knob | What it does |
|---|---|
| **Notes** | How notes tune the drones: **Split** (to start), one channel split by a note; **Multi**, a channel each; or **Off** |
| **Channel** (on screen Chan.) | The channel: 1 to start; on Multi drone I's, drone II on the next (1-2 up to 15-16) |
| **Split at** | Below it drone I, from it up drone II: C4 to start |
| **Sync** | **On** follows a MIDI clock; **Off** ignores it |

More in [MIDI](midi.md#page).

## Tunings

Eleven Tunings: 12-tone and ten microtonal ones, with notes between a piano's keys. Equal temperaments of 19, 31 and
53 notes, just intonation, the harmonic series, the Indian shrutis and the tunings of La Monte Young, Lou Harrison and
Harry Partch.

> **A sound carries its Tuning.** A scene saved on LMY brings LMY back, even with Pitch lock on. A preset plays on
> 12-tone unless it has its own. The Tuning changes part way through a scene's change.

| Tuning | What it is |
|---|---|
| **12-tone** | Semitones |
| **Quarter** | Quarter tones |
| **19-, 31-, 53-tone** | Equal temperaments |
| **Just** | Just intonation (Ptolemy's 5-limit) |
| **Harmonics** | The odd harmonics 1–15 of A: the drones as notes of one harmonic series |
| **LMY** | La Monte Young's tuning for *The Well-Tuned Piano* |
| **Harrison** | Lou Harrison's tuning for his National Steel guitar |
| **Shrutis** (on screen Shruti) | The 22 shrutis of Indian music |
| **Partch** | Harry Partch's 43 notes to the octave |

### Intervals on a Tuning

Named as composers write them: steps on the equal ones ("11\19"), ratios on the others ("3/2", "7/4"), when what you
hear is within 10 cents; otherwise the familiar name ("5th").

## Good to know

### Knobs

- **The time knobs** give most of their turn to slow times, a second about a quarter of the way.
- **Sync** shows the clock under it: "no clock", "120 BPM", "keeps 120" (stopped, at the last tempo) or "free time".
- **Tune** moves 1 Hz a click, 0.1 with [[SEL]] ("432Hz").
- **A drone playing alone** sits in the middle, whatever Stereo says.
- **The speaker** gets a low cut (about 120 Hz) for bass it can't play; it's off while headphones are in, and the
  sound over USB never has it.
  Headphones get one far below hearing (12 Hz), so the slowest subs and Tick's beats don't push the sound into its limit.

### Tunings

- **Just and Shruti move with drone I** (a movable do): its pitch knob picks the tonic. The others are built on A, so
  Tune moves them; La Monte Young's 1/1 is C, Lou Harrison's and Harry Partch's G.
- **Wander, Chord, a partner's interval and Shift** take the Tuning's notes.

### Pictures

- On Setup 1, a row for each time, ending where its knob is; on Setup 2, the Tuning as a ring, a tick
  a note, turned by Tune; on MIDI, the 16 channels (the ones listened to lit), the split and the clock's beats.
