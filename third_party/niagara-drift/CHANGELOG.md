# Changelog

## 0.4.2 (2026-12)

Recordings over USB keep their bass, Filtered noise stays clean on low notes, and the FM-1's screen shows an install as
it happens. An update from 0.4.1 keeps your sound and scenes, and 0.4.1 still reads a sound saved on 0.4.2.

- **[Recording over USB](https://evanyerburgh.github.io/niagara-drift/manual/recipes/performing/#record)** is always the whole sound, its lows too, even while
  the FM-1 plays on its speaker (the speaker's low cut was recorded with it). Headphones aren't needed for it any more.
- **[Filtered noise](https://evanyerburgh.github.io/niagara-drift/manual/reference/life/#noise)** on a low drone (up to about F#3) no longer reaches the output's
  clip at a high Noise; it sits about as loud as White-pink there.
- **Installing:** the FM-1's screen lights up while an install writes, with how far it has got, a warning not to unplug,
  a message if the cable comes out, and DONE before it restarts (it used to stay dark, which looked like a dead FM-1).
  It shows from this install on.
- **The site:** the [cheat sheet](https://evanyerburgh.github.io/niagara-drift/cheatsheet/niagara-drift-cheatsheet.pdf) is in the menu, and the
  [install page](https://evanyerburgh.github.io/niagara-drift/install/) offers it once an install is done; What's new is linked from About.

## 0.4.1 (2026-12)

Fixes for 0.4: no dropouts on the heaviest sounds, MASTER turns without clicks, Wander plays with the drones far
apart, and the loop keeps a keyboard's notes. An update from 0.4 keeps your sound and scenes, and 0.4 still reads a sound saved on 0.4.1. Tested on
an older FM-1.

- **Dropouts:** on the heaviest sounds (the Strings with both drones on engines and noises, during a scene change)
  the audio could drop out for a moment. It now prepares the sound a moment ahead and catches up instead.
- **MASTER** turned while a drone plays no longer clicks: the volume glides instead of stepping.
- **Wander** with the drones more than two octaves apart lost the notes on one side (from three octaves it moved only
  toward drone I), and from about four octaves apart (drone I very low) it found none and held still; it now moves both
  ways however far apart they are, so a sound with the drones far apart plays a different melody. Pitch moves keeps its usual size then, its rungs named
  root, 4th and 5th.
- **The loop** (REC) records notes from a MIDI keyboard, over USB or the TRS jack, with your other moves.
- **MIDI out:** a pressed key no longer also sends control changes on channel 16 (readings left from testing), which a
  DAW listening could take as bank select, volume or pan. The pressure still goes out as aftertouch on channel 1.
- **The Strings' Mix:** the bottom of the knob was almost silent; from 1 up the strings are now heard, a faint ring
  at first. From 30 up nothing changed.
- **The install page** finds the FM-1 whatever the computer calls it (FM-1s with another firmware's name from before
  were missed, and an FM-1 left waiting in update mode); if it can't, it asks you to unplug the cable and plug it back in.
- **The engines:** Filtered and Particle noise on low notes boom far less into the output's clip (Filtered at a high
  Noise can still clip on the lowest notes, under D2); Additive's Wave on high notes is heard across its whole turn.

## 0.4 (2026-12)

Strings that ring in sympathy with the drones, six new voices for each drone, and noises tuned to them. An update from
0.3 or 0.3.1 keeps your sound and scenes. Tested on an older FM-1.

- **Strings:** eight strings tuned to a chord on drone I, ringing in sympathy with the drones, after Mutable
  Instruments Rings, on FX's third page. They run on the FM-1's second core.
- **Six engines:** each drone plays Wave or one of six engines from Mutable Instruments Plaits: Analog, Wavetable,
  Additive, Formant, String machine and Swarm (SEL + KNOB 1 / 3 on Osc). The LFO on an engine moves its two knobs,
  circling.
- **The noise:** each drone picks its own: white-pink, or Plaits' Filtered and Particle, tuned to the drone. Two new
  pages after ENV, Noise and Noise setup; each drone's noise has an LFO send of its own.
- **FX LFO:** the LFO moves the delay's time and repeats and the reverb's mix and Damp; D#5 picks LFO I, II or both.
- **Choices wait for your hand:** a knob or black key of several choices shows its list as you turn or tap, and the
  sound takes the one you rest on. A black key's first press opens its list; the SEL-held key map is gone.
- **One drone at a time:** stopped, HOME + PLAY starts drone I alone and SEL + PLAY drone II.
- **Scenes:** a scene's switches fade over part of its change, the partners' intervals slide, and each change eases
  in and out.
- **Gestures:** turn SELECT while holding one to latch it at that amount; Gesture time shows its value.
- **The filter LFO on the resonance** moves it where it rings, so every part of the sweep is heard.
- **A reverb type changed while playing** comes in at about the same level.
- **MIDI** has its own page (GLO's third): notes Off, Split or Multi, the channel, the split point, and Sync (moved
  from Setup 1).
- **Pages:** every button opens its first page; the LFO's go LFO sends, FX LFO, Mods. On every drone page SEL +
  KNOB 1 / 3 picks the kind of sound (Osc's engine, Noise's source).
- **The presets:** each gains one of 0.4's sounds, and four have new names: Vespers is Ethership, Piston Caravan,
  Telegraph Enigma, Tape Thrum. SEL + P16's key brings Bare in at once. A new FM-1 starts on P1 Niagara.
- **The site:** a printable cheat sheet for new players; Help's "Unbrick my FM-1" for an FM-1 that won't start; the
  sound over the USB cable, for recording into a computer, phone or tablet.
- **Fixed:** the newer FM-1s (the logo under the screen) showed washed-out colors or a blank screen; the reverb at Inf
  distorted when fully wet, worst on Chorus hall and Shimmer; Wander played a note as soon as it was turned on; the
  screen reader named where a scene's change came from instead of where it's going.

## 0.3.1 (2026-11)

Heavy sounds play smoothly, drone I can sit out on its own, and the manual is in Japanese. An update from 0.3 keeps
your sound and scenes, and 0.3 still reads a sound saved on 0.3.1. Tested on an older FM-1.

- **Heavy sounds:** with Shimmer, Feedback and a fast LFO at once, a page button could take a few tries and a change
  could drop the sound out for seconds. The audio now runs lighter (about 14 points of load) and every tap is seen.
- **Drone I out on its own:** HOME + PLAY fades drone I out and back in over the Fade time, beside SEL + PLAY for
  drone II. The header says I OUT.
- **SEL + a pitch knob glides when turned quickly:** a cent a click turned slowly, as before; turned quickly it sweeps
  freely between the notes.
- **The delay's Time bends** like tape when spun fast, instead of a short bright zip; a scene or preset that jumps
  the time swoops the echoes to it.
- **Headphones:** Tick held lightly with the drones low no longer throws the sound from side to side (a gentle cut
  under 12 Hz, before the output).
- **The gesture keys** light from dark as far as the gesture is heard, and every light on the panel fades without
  steps.
- **The screens:** Pitch draws the two drones' waves on one time line, so a pure interval stands still and a detune
  slides; turning a Reso or tapping a filter key grows that drone's filter curve to fill the picture. Space's labels
  are off the drawings and runaway's tail thins out; Setup 1 shows the shortest times as a jump; the header shows a
  held gesture where LOOP was.
- **The manual in Japanese,** every page (translated with AI; better wording welcome), and a careful pass over the
  English one, checked against the firmware.

## 0.3 (2026-11)

A new look on every page, sixteen new presets, eight gestures and eleven Tunings, with a manual that is now the
site's own pages. An update from 0.2 or 0.2.1 keeps your sound and scenes. Tested on an older FM-1; it saves on the
newer FM-1s' memory chip too, as 0.2.1 does.

- **A new look:** every page redrawn, dark and glowing, with a picture of the sound at the top and what you're turning
  under it. Whatever moves shows its value, and an LFO moving a setting moves its picture. Keys and buttons are named
  in boxes by their note. The panel's lights follow the screen: dark always means off, and when stopped only PLAY
  moves (it breathes).
- **Sixteen presets** in two banks, each its own mood and each moving over a minute: Niagara, Embers, Vespers,
  Dreamhouse, Abyss, Seance, Sonar, Sibyl, Howl, Cistern, Piston, Ashram, Telegraph, Tape, Falling and Bare. After an
  update, 0.2's presets that 0.3 doesn't keep (Eerie, Glass, Tanpura, Whistle, Cathedral, Metal) are in bank 6.
- **Eight gestures:** Weight, Shift, Clean and Wash on the top keys; Tick, Chord, Snarl and Stutter on keys 9–12, as
  deep as you press. Tap one in to stay; a scene saved with a gesture latched brings it back.
- **Eleven Tunings:** 12-tone, quarter tones, 19-, 31- and 53-tone, just, the harmonics, La Monte Young's, Lou
  Harrison's, the shrutis and Partch's 43 notes. The pitch knobs land on the Tuning's notes, the screen names the
  interval between the drones in the Tuning's own terms, and Partner, Shift, Wander and Chord follow it. A sound
  carries its Tuning. Tune A from 427 to 453 Hz.
- **Banks by number:** six of your own and two of presets, picked with SEL and a gesture key: 48 scenes of yours. A
  scene reads as 3.5 (bank 3, key 5).
- **New sounds:** a Shimmer reverb (one sparkling octave that washes in and out); Grain and Self delays whose echoes
  move their own time; a drive after the delay; cross-FM and Snarl, the drones bending each other's pitch; a Feedback
  that sings; each drone's own sub wave; pitch down to 2 Hz and the sub to 4 octaves down.
- **The LFO:** the stepped AND and OR waves; its slowest rate a cycle in 100 s; X-Wave and resonance turn
  at their ends, so every part of a sweep is heard.
- **MIDI clock:** the Swell, the LFO, the delay, Wander and Scene time follow it; Sync on Setup 1 lets the drone run
  free of it.
- **Pages:** HOME opens Drones (the levels and cutoffs), FX opens Space (the effects' amounts). Feedback moved to
  KNOB 1 on Life, Cross-mod to KNOB 4 on Mods, Tune to KNOB 2 on Setup 2 (a tip says so, once).
- **The motion loop** records gestures and scenes too.
- **Screen reader:** the screen as words, for Charles Vestal's FM-1 Screen Reader.
- **The installer** saves your sound and scenes before it installs, and its "Your sounds and scenes" card puts them
  back; a restore that is cut short finishes at the next start.
- **The manual** is now the site's own pages: Play it, Recipes, Reference, Shortcuts and Help, and feedback without an
  account.

## 0.2.1 (2026-11)

Getting on and off Niagara Drift, on every FM-1. The sound is the same as 0.2's, and an update from 0.2 keeps your
sound and scenes. Tested on an older FM-1; the newer FM-1s' memory chip hasn't been tried here yet.

- **Newer FM-1s:** 0.2 didn't recognize the memory chip of some newer FM-1s, so on those it couldn't save and ignored
  every install (it just started again). 0.2.1 works with any standard memory chip, and never ignores an install. An
  FM-1 like that still on 0.2 needs [M-Flasher](https://github.com/jvitkauskas/m-flasher) once to leave it: the
  install page's "Trouble installing?" shows how.
- **Back to M-VAVE's V16 or V15,** whichever bootloader the FM-1 has (0.2 took back only the version whose bootloader
  it already had, so an FM-1 with V15's refused V16). Charles Vestal's fix, from felucca-bsp.
- **The installer takes M-VAVE's V16** as well as V15 (M-VAVE's link now gives V16; V15 is linked on the Internet
  Archive). From 0.2, "Back to M-VAVE's firmware" updates Niagara Drift to 0.2.1 first, then writes M-VAVE's: one
  button.
- **"Trouble installing?"** on the install page, and in the manual: what to do when an install doesn't take.

## 0.2 (2026-10)

A calmer, deeper instrument: slow movement by default, gestures and presets to play, scenes in banks you can
crossfade with pressure. Tested on one FM-1. An update from 0.1 keeps your sound and scenes (scenes 1–12 go to
bank A, 13–16 to B1–B4).

- **A new starting sound** (Preset P1, Niagara): slow and breathing, the filters swept by the LFO, the Swell on,
  delay and reverb in.
- **Twelve Presets** (SEL + G5), fixed: Niagara, Abyss, Eerie, Glass, Heaven, Tanpura, Tape, Whistle, Howl,
  Cathedral, Metal, Clean; each its own sound, movement and effects, levelled to each other. With Pitch lock on they
  keep your pitch. A new FM-1 starts on them.
- **Gestures on D5–G5:** Weight (a full, warm bass), Shift (both drones move, up to a 5th either way), Clean (the
  dirt out, as loud), Wash (into the effects). Hold: in while held, out as slowly as you held it; tap: all the way,
  tap again to let go; SEL as you let go keeps it where it is. PRESETS sets **Gesture time** (x0.1–x10).
- **Scenes in banks:** 12 a bank on F3–C5; banks A, B, C and the Presets (SEL + D5..G5). A tap goes there over the
  Scene time.
- **Crossfade by pressure:** hold a scene key and press harder to move further into its scene; let go and the sound
  glides back. Press all the way to land in the scene (the key flashes); SEL while holding keeps the blend between
  the two. Pressure sensitivity is on Setup 2. The crossfade was Quixotic7's idea; the key pressure is read with
  MONK-1's method (Charles Vestal), from Velo's sensing.
- **Pitch lock** (black key 4), on at start: the pitch knobs and scenes leave the pitch alone.
- **The left encoders, always live:** SELECT the LFO rate, ALGORITHM Movement, PRESETS Gesture time; OCT− / OCT+
  pick LFO Wave I / II. Two pages on most page buttons (a button opens the one you last used).
- **New sounds and moves:** Age (tape: darker, hiss, wow and flutter), Wander (drone II's slow random melody on a
  scale), Pitch glide, Shift's move, the 17 partner intervals (each tempered, then just), a noise color blend.
- **New effects,** after ChoralRoot's (Quixotic7), written anew: a stereo delay (Tape, Wide, Ping-pong, Clean) and
  an eight-line reverb (Room, Hall, Cathedral, Chorus hall; length to Inf, a freeze). Feedback rings in key and holds
  its loudness.
- **The speaker and headphones:** the FM-1 hears which is in use; the speaker gets a low cut, headphones the full
  range. MASTER's top fifth drives the output harder at the same loudness.
- **Level** is an audio taper (saved sounds keep their loudness; the numbers read higher). Band-pass and high-pass
  keep their loudness at high resonance.
- **The screen** in the site's colors: what's turning shown large; SEL held draws the black keys as on the
  keyboard, and touching one names it. Lights at several brightnesses: the OCT lights pulse with the LFO waves, ARP
  breathes with the Swell.
- **Knobs** catch every click on slow, paused turns.
- **Saving and backups:** autosave 4 s after the last change, at most every 30 s. `fm1_install.py --backup` saves
  your sound, scenes and settings to a file and `--restore FILE` puts them back; installing over Niagara Drift from
  the terminal saves a backup first, in `~/niagara-drift-backups/` (the web installer doesn't yet).
- **The website:** the emulator's FM-1 labeled with what every control does, the manual in the order you meet it
  (presets, gestures, scenes first), a link preview and an icon.

Thanks to [ChoralRoot](https://github.com/Quixotic7/ChoralRootFM1) (Quixotic7) for the effects' design, the crossfade
idea and the idea of a backup before installing, and to [MONK-1](https://github.com/charlesvestal/fm1-monk) (Charles Vestal) for
reading key pressure.

## 0.1 beta (2026-10)

The first public version, tested on one FM-1.

- Two drones, each with X-Wave (sine → triangle → saw → square), pulse width, a partner oscillator (interval,
  detune, equal or just tuning), a sub (−1, −2 octaves, ⅓, ⅕), white or pink noise, a 12 dB low-, band- or
  high-pass filter and drive.
- Links: pitch link, hard sync, cross-mod (drone I moves drone II's cutoff).
- The Ultra LFO: one rate (a cycle in 50 s to 70 Hz), two waves of eight shapes, routed to pitch / X-Wave
  and cutoff / resonance; rate mod; lock to the Swell. Movement (OCT− / OCT+) scales every depth 0–200 %.
- The Swell: both drones breathing in time, with swing.
- Effects: a PT2399-style delay into a reverb (Room, Plate, Hall, Chorus hall); Feedback; Character; a Speaker
  low cut.
- Drift, Morph, 16 scenes on the white keys (the current one's key blinks), a 5-minute motion loop.
- SAVE writes at once, even while playing (the sound dips for ~50 ms); autosave when stopped.
- A browser emulator running the same code, and a web installer that can also put M-VAVE's firmware back.

Built on FoMni and X0X (Charles Vestal) and Felucca's FM-1 platform (Leo Kuroshita, Hügelton Instruments).
FoMni's own versions are kept as the tags `fomni-v0.1` … `fomni-v0.3.2`.
