---
title: MIDI
intro: Notes, the clock and the MIDI page
---

<!-- SPDX-License-Identifier: GPL-3.0-only -->

## MIDI

Notes tune the drones and a clock puts them in time, over USB or the TRS jack.

## Messages

<img class="diagram" src="../media/midi-in.svg" alt="MIDI in, over USB or the TRS jack, from a DAW, a drum machine or a keyboard: keys below the split note tune drone I, from it up drone II (or set the interval, with Pitch link on); a clock, with Sync on, sets the time of the Swell, the LFO, the delay, Wander and Scene time. Notes, Channel, Split at and Sync are on the MIDI page (GLO).">

| Message | What it does |
|---|---|
| **Notes** | Tune the drones (how: **Notes**, below) |
| **Clock** | Puts the drones in time: after about two beats it locks ("120 BPM") |
| **Start** | Brings the Swell back to its top at once; the LFO glides back to its own |
| **Stop**, **Continue** | Ignored: when the clock stops coming, everything carries on at the last tempo ("keeps 120") |

## MIDI page {#page}

<img class="shot" src="../media/r-midi-0.png" width="240" alt="The MIDI page with a clock at 120 BPM: the 16 channels with 1 lit, the split, the clock's beats; Notes Split, Channel 1, Split at C4, Sync on with 120 BPM under it">

Tap [[GLO]] three times for **MIDI**, its third page. Above the knobs: the 16 channels, the ones listened to lit; the
split, drone I's side and drone II's; the clock's beats (white when Sync is on).

| KNOB 1 | KNOB 2 | KNOB 3 | KNOB 4 |
|---|---|---|---|
| Notes | Channel (on screen Chan.) | Split at | Sync |

| Knob | What it does |
|---|---|
| **Notes** | **Split** (to start): one channel, split by a note. **Multi**: a channel each. **Off**: notes ignored |
| **Channel** | The channel, 1 to start. Multi: drone I's, drone II on the next: 1-2 up to 15-16 |
| **Split at** | Split's note: keys below it tune drone I, from it up drone II. C4 to start, C1 to C8 |
| **Sync** | **On** follows a clock, **Off** ignores it |

**Split:** tap a key and its drone goes to that note and stays there; nothing needs holding. Below the split, drone I;
from the split up, drone II.

**Multi:** for two tracks in a DAW, one a drone. An FM-1 updated from 0.3 starts on Multi 1-2, as it was.

Under Sync, what the clock is doing:

| Under Sync | Means |
|---|---|
| **120 BPM** | Following a clock at that tempo |
| **keeps 120** | The clock stopped; the last tempo carries on |
| **no clock** | Sync is on, but nothing is coming in |
| **free time** | Sync is off: the drones keep their own time |

## On a clock

<img class="shot" src="../media/r-midi-1.png" width="240" alt="Details on a MIDI clock: the delay's Time as a note value, 1/4, its knob named Dly note">

What follows the clock, with Sync on:

| What | On the clock |
|---|---|
| **The Swell** (KNOB 1 on its page) | A breath a **Division**: 32 bars to 1/4 |
| **The LFO** (SELECT) | A cycle a division: 32 bars to 1/16 ("LFO CYCLE") |
| **The delay** (Time, Details) | A **note value**: 1/16, 1/8T, 1/8, 1/4T, 1/8D, 1/4, 1/2T, 1/4D, 1/2, 1/2D, 1 bar |
| **Wander** | Its notes land on the beat (on the bar, when slow), still at random |
| **Scene time** (Setup 1) | In **bars**: 1, 2, 4, 8 or 16; a scene change ends on a bar line |

The Swell's division, the delay's note value and Scene time's bars are lists: turning the knob shows them over the
knobs, and the sound changes once your hand rests, so turning from 1/16 to 1 bar doesn't play the notes between.

## Good to know

Recipes: [Play the drones from a keyboard](../recipes/performing.md#keys), [Play in time with a MIDI clock](../recipes/performing.md#clock)

### Notes

- **The TRS jack is Type A:** a keyboard's 5-pin MIDI out plays the FM-1 through a Type A adapter, no computer
  needed.
- **Notes tune,** even with Pitch lock on; they don't start or stop the drones (PLAY and the drones' outs do).
  Note-offs, velocity, other channels and controllers (CC) are ignored.

### Clock

- **Sync off** ignores the clock and Start; notes still tune.
- **The clock** needs to be at least 20 BPM.
- **A wobbly clock** is smoothed, and nothing drifts from it however long it runs.
- **While synced,** scenes leave the Swell's on / off and division alone.
- **A delay note value** longer than the delay holds is halved.
- **In Logic:** File → Project Settings → Synchronization → MIDI, tick Clock for the FM-1.

### What goes out

- **One thing goes out:** over USB, the FM-1 sends how hard you press each pressure key (scene keys 1–8 and keys
  9–12) as polyphonic aftertouch on channel 1, on that key's own note. A DAW can record it, or let it move another
  synth. It sends no notes and no clock.
