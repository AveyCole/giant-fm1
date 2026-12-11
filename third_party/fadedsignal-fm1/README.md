# Faded Signal FM-1

[Support on Ko-fi](https://ko-fi.com/aveycole) | [Buy Me a Coffee](https://buymeacoffee.com/aveycole)

A hazy, tape-worn synth, groovebox and FX box for the **M-VAVE FM-1**: a port of
[Faded Signal](https://github.com/AveyCole/faded-signal) (New 3DS) built on
[Dinghy](https://github.com/zvenson/dinghy). Integer DSP throughout (the FM-1 has no FPU).

- **Synth:** 16 voices on both cores, three engines (ANALOG saw/pulse, FM two-operator, DX six-operator on an MSFA
  DX7 core playing Legowelt's "magic DX7" cart), 80 factory sounds plus 8 nameable user slots, scale-locked keys whose
  black keys play chords (named on screen as you play them), arpeggiator, tape age / wow / noise.
- **Modulation:** an LFO (rate, depth, shape; cutoff, pitch, level, wave, reso or pan) and a sidechain (any track or
  the keys ducks the synths, one synth track, the drums or everything, with attack, hold and release).
- **Groovebox:** 9 tracks (KICK, SNARE, METAL, PERC, DR5 clap, DR6 tom, HEX, CHORD, FM), up to 64 steps, each track
  with its own speed and length, p-locks, chance (and A:B conditions), velocity, nudge and ratchets on every step,
  patterns A–D with chain and repeat, 8 songs, 14 drum kits plus a six-sample kit of your own, and the Sequence Genie.
  Record live, quantized or with your timing kept; the keys can play the drum kit.
- **Mixer:** eleven faders: the nine tracks, the live keys, swing.
- **Drop-in FX:** STUTTER, TAPESTOP, REVERSE, LOWPASS, HIGHPASS, RADIO, LO-FI, WARP, VINYL, GATE, DUB, WASH,
  held or latched from the keys.
- **MIDI & USB:** MIDI in (USB and TRS), keys and per-track groove notes out, clock out, THRU; USB audio out at
  44.1 or 48 kHz.
- **On the web:** a [flasher](https://aveycole.github.io/faded-signal-fm1/), a [user kit page](https://aveycole.github.io/faded-signal-fm1/kit.html),
  a [names page](https://aveycole.github.io/faded-signal-fm1/names.html) for songs and sounds, and backups.

## Install

**Easiest:** the [web flasher](https://aveycole.github.io/faded-signal-fm1/) (Chrome / Edge, plug the FM-1 in, press two buttons).

Grab `faded-signal.fwsc` from the [Releases](../../releases) page and install it with the
[FM-1 Firmware Hub](https://thefirmwarehub.com) (Chrome / Edge), or:

```sh
python tools/fm1_install.py faded-signal.fwsc --yes
```

**Going back:** Faded Signal keeps Dinghy's update path, so the Firmware Hub can put the official firmware or any
other FM-1 firmware back on at any time. If something ever goes wrong, hold **OCT-** while switching on to get the USB
rescue (updater only). Your Faded Signal patterns and user sounds are stored on the device and may be lost when you
switch to another firmware. Installing firmware is at your own risk.

## Controls

The full guide, every page and control with screens drawn by the firmware, is the **[manual](https://aveycole.github.io/faded-signal-fm1/manual.html)** ([PDF](docs/faded-signal-manual.pdf)). In short:

| Control | Does |
| --- | --- |
| HOME / SELECT | the home screen (the sound, large, its knobs as arcs); SELECT walks the sound pages |
| PLAY / REC | start / stop the groove; record what you play (GLOBAL, SEL: REC QUANT or FREE) |
| SEQ | groove page: KNOBs edit the selected track; SEL for VOL / PAN / PAGES / TEMPO, the step settings (CHANCE VELO NUDGE RATCH), SPEED / LENGTH / MIDI / NOTE, and PATTERN / CHAIN / REPEAT; OCT-/+ flip pages; black keys mute; PRESETS changes the kit (HEX / CHORD / FM selected: that track's own sound) |
| EDIT | tap: the mixer (eleven faders, four on the knobs, SEL for the next four). Hold on the home screen: the keys play the drum kit |
| LFO / ENV | tap: the LFO page / ENVELOPE. Hold: FILTER / the SIDECHAIN |
| FX | FX page (white keys hold FX, SEL hold/latch, KNOB 1/2 = X/Y); press again for TAPE |
| ARP | arpeggiator on/off (on the groove page: hold 0.7 s to clear the track; holding a step: unlock it) |
| Hold a step + turn a knob | p-lock that step. Locked steps show a dot; tap an on step to remove it |
| GLO (on the groove page) | Sequence Genie: SELECT picks a row, any knob sets it, ALGORITHM the track, SAVE generates, OCT- undoes, OCT+ cancels a queued one, GLO back. Its SCALE starts on HOME (the home key and scale) |
| SAVE | tap: save the sound to a user slot (on the groove page: save the groove). Hold: SONGS |

## Build

The manual is built from `docs/manual.src.html` by `python tools/manual.py`, which draws its screens with the
firmware's own code (`tests/manual_shots.c`) and prints the PDF with Edge or Chrome.

See [docs/DINGHY.md](docs/DINGHY.md) for the toolchain; `python tools/build.py` makes `build/faded-signal.fwsc`.

GPL-3.0. Built on Dinghy by zvenson. The DX engine (`firmware/src/fs_dx.h`) is a C port of the DX7 core of [MSFA](https://github.com/google/music-synthesizer-for-android), Copyright 2012 Google Inc., Apache License 2.0. The second core's start-up and job hand-off (`firmware/hal/fm1_cpu1.h`) come from [X0X](https://github.com/charlesvestal/fm1-x0x) by Charles Vestal, after [Melodee](https://github.com/keremimo/melodee) by Kerem Kilic, by way of [SLOOP](https://github.com/andrerezemini/sloop-lab) by Andre Rezemini (GPL-3.0).

## Support
<p align="center">
  <img src="assets/cheddar-butt.jpg" width="260" alt="Gray and white cat yawning among dry oak leaves"><br>
  <em>Cheddar Butt</em>
</p>
<p align="center">
  <a href="https://ko-fi.com/aveycole">Support on Ko-fi</a> | <a href="https://buymeacoffee.com/aveycole">Buy Me a Coffee</a>
</p>
