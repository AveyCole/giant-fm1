---
title: Performing
intro: "Play it live: change chords unheard, loop your hands, reach another page, play in time, record"
description: "Recipes for playing Niagara Drift live: retune a drone in silence, loop your knob moves, peek at another page, play the drones from a keyboard, follow a MIDI clock, record into a computer."
image: p-retune-1.png
---

<!-- SPDX-License-Identifier: GPL-3.0-only -->

### Change chords without a slide {#retune}

*Drone II out, a new note, back in*

1. Hold [[SEL]] and tap [[PLAY]]: drone II fades out.
2. Tap [[HOME]] twice for **Pitch**, and turn KNOB 3 to a new note.
3. [[SEL]] + [[PLAY]] again: it fades back in on the new chord.

> **Good to know.** How fast it fades is **Fade** (Setup 1, KNOB 1).

![Pitch, drone II out, retuned to Bb4](../media/p-retune-0.png "II OUT, retuned")
![Pitch, drone II back in a minor sixth above](../media/p-retune-1.png "Back in: a minor sixth")

**Listen** (`p-retune`)

- 0:00 P8 Sibyl, Fade 3 s
- 0:01 SEL + PLAY: drone II fades out
- 0:05 Retuned in the silence
- 0:07 SEL + PLAY: back in on a minor chord

### Loop your moves {#loop}

*REC, move, REC*

1. Tap [[REC]] and play: knobs, gestures, scenes.
2. Tap [[REC]] again: what you did plays back, round and round. Play on top.
3. Tap [[REC]] once more to stop.

![Drones, recording](../media/p-loop-0.png "REC 0:02")
![Drones, looping](../media/p-loop-1.png "LOOP")

**Listen** (`p-loop`)

- 0:00 P14 Thrum
- 0:01 REC: drone I's cutoff down and back up
- 0:06 REC again: the move loops

### Reach another page and come back {#peek}

*Hold its button, turn, let go*

1. Hold a page's button, here [[FX]] for **Space**: [the header](../reference/controls.md#screen-header) says PEEK.
2. Turn a knob there.
3. Let go: you're back where you were, the change kept.


### Play the drones from a keyboard {#keys}

*A MIDI keyboard tunes the drones: left of C4 drone I, from C4 up drone II*

1. Plug the keyboard's MIDI out into the TRS jack (through a Type A adapter), or send notes from a computer over USB.
2. Set the keyboard to send on channel 1.
3. Tap [[PLAY]].
4. Play a key below C4: drone I goes to that note and stays there.
5. Play a key from C4 up: drone II goes to that note.

> **Good to know.** Nothing needs holding: each drone stays on the last note you played. To move the split, tap
> [[GLO]] three times for **MIDI** and turn KNOB 3, **Split at**. **Multi** (KNOB 1 there) gives each drone its own
> channel, for two tracks in a DAW: drone I on the channel set, drone II on the next. Notes tune even with Pitch lock
> on; velocity and note-offs are ignored. [[REC]] records the notes with your other moves. More in
> [MIDI](../reference/midi.md).

![MIDI, Notes on Split, channel 1, Split at C4](../media/p-keys-0.png "Split at C4")

**Listen** (`p-keys`)

- 0:00 P1 Niagara: drone I on D3, drone II on A3
- 0:03 A2, below the split: drone I goes down to it and stays
- 0:08 E4, from the split up: drone II goes up to it
- 0:13 F2 and C5 together: a new chord, nothing held

### Play in time with a MIDI clock {#clock}

*Send a clock: the Swell, the LFO, the delay and Wander follow it*

1. Send a MIDI clock from a DAW or a drum machine, over USB or the TRS jack.
2. Tap [[ARP]] for the **Swell**, and turn KNOB 1, **Division**, to a note value: it breathes in time.

> **Good to know.** **Sync** (the MIDI page, [[GLO]]'s third, KNOB 4) on follows a clock, off ignores it. More in
> [MIDI](../reference/midi.md).

![Swell, 1/4 at 80 BPM](../media/p-clock-0.png "1/4 at 80 BPM")
![Swell, 1/4 at 140 BPM](../media/p-clock-1.png "1/4 at 140 BPM")

**Listen** (`p-clock`)

- 0:00 P10 Cistern, a clock at 80 BPM: a breath a beat
- 0:05 The clock at 140 BPM: faster

### Record into a computer {#record}

*The USB cable carries the sound: record it in any app, here Logic*

1. Connect the FM-1's USB to the computer.
2. In Logic, choose **Logic Pro → Settings → Audio**, and on **Devices** set **Input Device** to Niagara Drift FM-1.
3. Choose **Track → New Audio Track**, stereo, input 1 + 2.
4. Tap the track's record button, then [[PLAY]] on the FM-1.

> **Good to know.** The recording is the whole sound, its lows too, even while the FM-1 plays on its speaker, at
> 44.1 kHz, 16-bit stereo: **MASTER** sets its level, and the FM-1 keeps playing. Listen there and leave the track's
> input monitoring off, or you'll hear it twice, a little late. Another app works the same way: pick Niagara Drift FM-1 as its input; a phone or tablet that
> takes USB audio does too.
