---
title: Black keys
intro: Switches, and the LFO's routing on the LFO pages
---

<!-- SPDX-License-Identifier: GPL-3.0-only -->

## Black keys

The 11 black keys are switches, with two sets of jobs: one for the drones, on every page but the LFO pages, and one
for the LFO, while an LFO page is open. LFO reset ([[D#4]]) and X-mod ([[F#5]]) do the same in both.

A key shows its setting over the knobs, as a knob of choices does: its name, the choice in white, the ones before and
after in gray. On a key with several choices (Sub, Filter, X-mod and the LFO keys), the first press only shows the
setting it has; nothing changes. Press again while it shows to step to the next choice. The sound changes once you
stop, so tapping past a choice doesn't play it. The on / off keys switch at once and show the new state.

## Drone keys

On every other page, each drone has three keys, and five more are for both.

<img src="../../img/black-keys-drones.png" width="720" alt="The black keys for the drones: F#3 Partner, G#3 Sub, A#3 Filter for drone I; C#4 Pitch lock, D#4 LFO reset; F#4 Partner, G#4 Sub, A#4 Filter for drone II; C#5 Pitch link, D#5 Hard sync, F#5 X-mod">

Each drone's own keys:

| Switch | Drone I | Drone II | Choices |
|---|---|---|---|
| **Partner** | [[F#3]] | [[F#4]] | On or off |
| **Sub** | [[G#3]] | [[G#4]] | −1 oct, −2 oct, ⅓, ⅕, −3 oct, −4 oct |
| **Filter** | [[A#3]] | [[A#4]] | Low-, band- or high-pass (on screen LP, BP, HP) |

The keys for both:

| Key | Switch | What it does |
|---|---|---|
| [[C#4]] | **Pitch lock** (on screen "Pitch lock btwn scenes") | Scenes and presets keep the drones' pitches (on to start); the pitch knobs still tune |
| [[D#4]] | **LFO reset** | Restarts the LFO; hold to lock it to the Swell |
| [[C#5]] | **Pitch link** | Drone II follows drone I |
| [[D#5]] | **Hard sync** | Drone II syncs to drone I |
| [[F#5]] | **X-mod** | Cross-mod's mode: off; **cutoff** (I moves II's cutoff); **pitch** (the drones bend each other's pitch); **snarl** |

## LFO keys

On the [LFO pages](lfo-pages.md), each drone's four keys set its two sends.

<img src="../../img/black-keys-lfo.png" width="720" alt="The black keys on the LFO pages: F#3 Pitch LFO, G#3 Pitch to Wave, A#3 Cutoff LFO, C#4 Cutoff to reso for drone I; D#4 LFO reset; F#4, G#4, A#4, C#5 the same for drone II; D#5 FX LFO; F#5 X-mod">

Each drone's own keys:

| Switch | Drone I | Drone II | Choices |
|---|---|---|---|
| **Pitch LFO** (on screen Osc LFO) | [[F#3]] | [[F#4]] | Which LFO moves the pitch: I, II or both |
| **Pitch to Wave** (Osc to) | [[G#3]] | [[G#4]] | The pitch send moves the wave instead (on an engine, "osc": its Wave and Width) |
| **Cutoff LFO** (Filt LFO) | [[A#3]] | [[A#4]] | Which LFO moves the cutoff: I, II or both |
| **Cutoff to reso** (Filt to) | [[C#4]] | [[C#5]] | The cutoff send moves resonance instead |

The others:

| Key | Switch | Choices |
|---|---|---|
| [[D#5]] | **FX LFO** | Which LFO moves the effects on [FX LFO](lfo-pages.md#fx-lfo): I, II or both |
| [[D#4]] · [[F#5]] | **LFO reset**, **X-mod** | As on every other page |

## Good to know

**Lights:** dark is off, lit is on. A key of several choices shows which by its light:

| Key | Dim | Lit | Winking |
|---|---|---|---|
| **Filter** | Low-pass | High-pass | Band-pass |
| **Sub** | −1 oct | −2, −3, −4 oct | ⅓, ⅕ |
| **An LFO key** | LFO I | LFO II | Both |
| **Pitch to Wave**, **Cutoff to reso** | Pitch, Cutoff | Wave, Reso | |
| **X-mod** | | Cutoff | Pitch, Snarl |
| **LFO reset** | | Locked to the Swell | |

- **An LFO key** switched: the screen names the key and its choice ("Osc LFO I", "II"); the LFO sends page draws what
  now moves what.
- **Pitch lock:** the pitch knobs still tune; the lock keeps the pitch through scenes and presets. The first time you
  tap a scene or preset with it on, a tip says so: "PITCH LOCKED: [C#4]".
- **Pitch link:** KNOB 3 on Pitch sets the gap ("+7 st").
- **LFO reset:** hold half a second to lock the LFO to the Swell; hold again to free it. Locked while the Swell is
  off, the popup adds "turn on Swell, [ARP] twice": [[ARP]] opens the Swell page, a second tap turns it on.
- **Sub, with Osc/Sb turned to the oscillator:** the sub isn't heard, so the popup adds "turn up sub, [EDIT] page 2"
  under its name: Osc/Sb is on Sub · Drive, [[EDIT]]'s second page.
- **Hard sync, with drone II on an engine:** the popup adds "needs Wave, on drone II" (sync bends only the Wave
  oscillator).
- **A key or button the screen names in a box** ("needs [F#3]", "[EDIT] page 2") blinks while the message shows.
