# Giant FM-1

**[Play Giant FM-1 in your browser](https://aveycole.github.io/giant-fm1/?v=114)** · Choose Play solo or join one of ten public rooms. Pick the same room number as a friend. Each room holds four players. Use Rooms to switch or leave.

Room counts are approximate. The lobby uses anonymous seat updates over a public MQTT broker. WebRTC shares instrument audio and avatar movement directly with peers. Joining may reveal your IP address. Microphones stay off. Direct connections can fail on restrictive networks. Each player controls a separate studio. The full firmware hub requires the native app.

## JamWizards Free for Windows and Mac

[Download for Windows x64](https://github.com/AveyCole/giant-fm1/releases/latest/download/GiantFM1-Windows.zip) · [Download for Apple Silicon](https://github.com/AveyCole/giant-fm1/releases/latest/download/GiantFM1-Apple-Silicon.zip) · [Release notes](https://github.com/AveyCole/giant-fm1/releases/tag/v1.11.35-free)

Play Giant with Faded Signal, Pulse and Loom in the studio. Save your sessions or join a friend's jam.

**[Get the full JamWizards on itch.io for $1.99](https://aveygravy.itch.io/jamwizards)** to host jams, play outdoors and use the full instrument collection, including Patchwork, Splice, Larynx, Halo and Rainwheel. One purchase covers your friend group.

The public source and the [free Quest APK](https://github.com/AveyCole/giant-fm1/releases/download/v1.10.13/GiantFM1-Quest.apk) remain Giant FM-1. [Earlier desktop releases](https://github.com/AveyCole/giant-fm1/releases) are still available.

## Giant FM-1 feature guide

Features vary by edition. The guide below covers the broader project, including instruments and hosting options that are outside JamWizards Free.

## Patchwork and cat avatars

[Patchwork](Patchwork.txt) sits above the Splice table. Record one instrument, combine several inputs or sample the room mix. Pick up a slice in MOVE mode and drop it onto a pad.

Open the main menu to choose a cat, wizard hat color, trim, gem and percussion sound.

## MIDI and tuning

On **Windows and Apple Silicon**, open the main menu with **M** or the controller menu button. Choose **MIDI**, pick an input with the arrows, and turn MIDI on. Your selection and switch setting are saved on this computer. The game waits for a missing device to return. Select **Rescan** to retry.

Play near the FM-1, Meridian, Loom, Pulse or Swarm. Each new note goes to the nearest instrument. [MIDI mappings and scales](MIDI-and-Scales.txt)

**Global Scale** on all platforms includes 34 Sequence Genie presets, 12 roots and a custom note editor. Loom also has octave controls below its faders.

## Start a jam

On the same network, choose **Host LAN Jam** on one device and **Join LAN Jam** on the others. Accept each player on the host. For internet play, follow the [private room guide](Private-Jams.txt). The host runs the session.

Play together in Free Play, take turns in Pass the Loop or mix Chaos Jam modes. Try avatar percussion, the musical rubber chicken, and ribbon and step painting. Move instruments together or unplug an FX cable with the laser.

**Layouts** gives you three snapshots per room plus automatic solo saves. [Transfer layouts between builds](Layouts.txt) by copying your layout file while the app is closed.

**Share PC** is available in Giant FM-1 1.10.13 and was removed from JamWizards. In the older version it lets everyone in the room see and control the host’s in-game browser at once. Share only with trusted players and avoid sensitive pages. Guests see a reduced-resolution feed without browser audio. Stop sharing in the main menu.

The Apple Silicon app is ad-hoc signed and has not been notarized by Apple. macOS may block it from opening.

## Support and showcase

[Support on Ko-fi](https://ko-fi.com/aveycole) | [Buy Me a Coffee](https://buymeacoffee.com/aveycole)

[![Giant FM-1 on Quest](media/showcase.jpg)](media/Giant-FM1.mp4)

[Watch the Giant FM-1 showcase](https://raw.githubusercontent.com/AveyCole/giant-fm1/main/media/Giant-FM1.mp4)

A VR synthesizer for Meta Quest (OpenXR, native C, OpenGL ES 3): a room-sized FM-1 synthesizer you play with two
mallets. Beside it floats the Firmware Hub screen: it lists the FM-1 firmwares on The Firmware Hub
(https://thefirmwarehub.com), about 450 of them, and the 39 built into the game. Choose one and its cartridge comes
down a pneumatic tube into the dock and boots on the FM-1's screen and big monitor; send it back and the tube takes it
up again. A hub firmware is the FM-1's own firmware file (`.fwsc`), fetched when chosen and run unchanged on an
emulated FM-1 (fm1-emu); the built-in ones are native ports. In each environment the screen finds open floor near the
FM-1, clear of the walls and furniture.

The rooms default to a 2.20 m wide FM-1 with its playing surface at 0.90 m. A / X fades between rooms. The player keeps their position if there is space, otherwise the change returns them to the keyboard. Stick movement slides along walls. Physical movement stays one-to-one.

The monitor mix has a stereo peak ceiling of half digital full scale, with additional attenuation for high-energy bursts. The limiter follows tape playback and does not change saved WAV files.

For app-only Quest builds with an existing trusted GiantFM1.apk, use `./build.ps1 -ReuseQuestCartridges`. The default build still recompiles the cartridges.

## Moving equipment

Grab a stand or the pedalboard and turn your hand or controller to rotate it around the grip. An amber handle means the release would collide. Letting go there returns to the last clear position and angle. Positions and rotations are remembered separately in each environment for the session.

## Mixer

Above Agent Looper, pinch or grip a colored fader and drag vertically. The white mark is unity, the top is +6 dB and the bottom mutes the channel. Meridian starts at -10 dB and Pulse at +5 dB. Loom, FM-1 and the Swarm return start at unity. Each portable instrument has a matching volume control that travels with its stand. Changes apply to both dry and FX routing and save when the app pauses. Recorded loops keep their own levels.

Click the left thumbstick to toggle standing height while seated.

## Pulse WAV samples

Copy WAV files with their original names to `Android/data/com.aveycole.giantfm1/files/Pulse/` on the Quest. Fully quit and relaunch to scan that folder. Pulse loads up to 192 valid files in alphabetical order, ignoring subfolders. Use 16/24/32-bit PCM or 32-bit float WAV, mono or stereo, 8–96 kHz, up to two minutes per file. Pulse keeps stereo, streams longer sounds and resamples into the 32 kHz studio mix. Set DECAY to 127 for full playback. Another hit on that track retriggers the sample.

Select one of the eight tracks on the middle row. On the SAMPLES screen above Pulse, use PREV and NEXT to browse, then pinch or grip a filename to assign and audition it. Each track in each pattern remembers its filename when the app pauses. USE SYNTH restores that track's original voice. VOICE cycles through synth sounds.

Pitch, decay, level, chance, ratchets, step conditions and parameter locks work with samples. COLOR and SHAPE apply to synth voices. Older numbered assignments migrate automatically. If a file disappears, MISS appears and the track uses its default synth voice until you restore the file or pick another.

## Pulse

Pulse uses eight independent Mutable Instruments Plaits voices. Grab either front handle to move it. Pinch or squeeze controls at the panel. The beat starts stopped, with a starter groove in A and blank patterns in B, C and D. The four patterns save locally when the app pauses.

- Press RUN to start or stop. Select a track on the middle row. VOICE cycles its sound. MUTE toggles the current track or hold MUTE and press a track. BPM changes the shared Agent Looper and toy tempo. The transports start independently.
- Tap a numbered step to toggle it. Hold a step with one hand and turn or slide a knob with the other. Purple marks a step with locks. Hold the step and press CLR to remove its locks while keeping the hit. Hold CLR first and tap a step to erase the entire hit.
- PITCH, DECAY, COLOR, SHAPE and LEVEL change the sound. CHANCE sets probability. RATCHET divides a step into one to four hits. EVERY plays the hit once per one to four passes. Adjust these without holding a step to edit the track defaults.
- Select a track on the middle row. The front row starts in CHROM mode. Play all 16 triggers with fingers or mallets, from the tuned root up 15 semitones. Green marks the root and octave. STEP toggles pattern editing. REC starts live recording with pitch intervals that follow track tuning. Press REC again to stop recording.
- LEN cycles one to four pages of 16 steps. PAGE changes the visible page. PTN switches patterns. LINK plays A through D in order. COPY and PASTE duplicate a full pattern. SWG cycles swing and FILL adds a rotating five-hit rhythm to empty steps of the current track and page.

## Pedalboard inputs

Pinch or grip a colored plug on the front of the board to pull it out to DRY. Pinch it again to reconnect FX. Meridian, Loom, Swarm, FM-1 and Pulse are independent. Dry sound still reaches Agent Looper and tape. Swarm samples the pre-pedal FM-1, Meridian and Loom mix and its own cable routes the grains. Existing echo and reverb tails can ring out. Connections start in FX on launch.

## Splice table and Agent Looper transfers

Select a Pulse track on the middle row. Finish recording or overdubbing in Agent Looper, then press **PULSE 1–8** beside bank A or B. This copies all completed layers between the trim handles to a unique stereo WAV in the Pulse folder and assigns it to the selected pattern and track at its original pitch with full decay. Existing steps and parameter locks stay in place. The looper continues independently, so stop the bank to hear Pulse alone.

At the **SPLICE** table, press **LOAD A** or **LOAD B** to take a copy. Grab the orange rotary cutter at the back right, press its wheel onto the waveform, and lift before making another cut. Release to return it to its holder. For a shortcut in **CUT**, position the orange line and pinch or pull the trigger to split a waveform tile. Each tile expands to an equal width, irrespective of duration. Make up to 16 slices, each at least 20 ms. In **MOVE**, tap to audition, or hold and lift a tile, then drop it on another slot to reorder. **LOOP** repeats the sequence and **STOP** silences the preview. **UNDO** reverses the last edit and **RESET** restores the original take. Move or rotate the table using the two handles below the front edge.

**SEND 1** exports the highlighted tile. **SEND ALL** exports the arrangement in order. Both save a WAV and assign it to the indicated Pulse track. Exports remain available in the browser. The working board and looper banks are temporary, so export before leaving the app or loading another bank.

## Agent Looper on Quest

The panel over the pedals captures the stereo instrument mix **after effects and before tape playback**. Touch its pads with a finger or mallet, or point and pull the trigger. Turn on CLICK for a monitor-only beat during recording. The tempo buttons also change the toy tempo.

1. Choose FREE on an empty bank for manual recording. Tap the same pad to cycle through 1, 2, 4 or 8 bars in 4/4. The first take fixes the cycle for that bank.
2. Tap REC. In free mode tap END to start playback. In timed mode the take finishes automatically. PLAY restarts a stopped bank from its beginning.
3. Tap DUB for a full pass. AUTO continues overdubbing at cycle boundaries. Ending a partial overdub discards that incomplete pass. UNDO cancels the current take or removes the last completed layer. Tap CLEAR twice within two seconds to erase a bank.
4. Bank B can record LIVE, FROM A or a balanced LIVE+A mix. Record A first for the last two options. ON A LOOP waits for A to restart before starting B. A paused bank must be playing for the boundary to arrive.
5. Drag S or E on a recorded waveform with a pinch, grip or trigger. Release to set the start or end for every layer in that bank. Drag back out to restore the original range. Overdubs follow the selected range.
6. To keep a performance, record it onto the four-track deck and use SAVE. The two loop banks are in memory until exit.

This Quest version uses the room's 32 kHz stereo engine, with eight layers per bank and up to 48 seconds per cycle. It omits desktop audio device selection, MIDI, independent layer editing, pitch and time stretching, WAV import and individual bank export.

## Playing

The FM-1 needs a cartridge from the Firmware Hub. Meridian and the Loom can be played immediately. Audio follows VR focus and restarts after a device change or a stalled stream.

| Hand tracking | Gesture |
|---|---|
| Walk | Turn either empty palm up. Pinch thumb and index finger, then slide your hand horizontally. The small ring marks the starting point. Release to stop. |
| Teleport | Point an empty hand down at clear floor, away from controls. Pinch until the ring appears. Hold for at least 0.18 seconds and release on teal. Orange means blocked. Raise the ray above horizontal to cancel. |
| Turn, switch rooms or retrieve the mallets | Hold a palm up and touch a button above it with the other index finger. |

| | |
|---|---|
| Meridian glissando | Keep a fingertip or mallet on the front of the keys and slide sideways. Slide farther back to include raised keys. |
| FM-1 and Meridian knobs | Place the index fingertip on a control. Grip, pull the trigger or pinch, then drag vertically or twist. The first motion selects the gesture until release. |
| Moving equipment | Pinch or grip Meridian's front handles, the Loom's side rails, the Swarm's floor base, stem or upper rim, or the pedalboard's front handles or looper posts. Move by hand, stick or the other hand's palm walk. Teal marks a clear spot. Release to set down or release on amber to use the last clear spot. Solo moves autosave per room. Open Layouts to save or recall an arrangement. |
| Loom | Sweep across the twelve strings or grab a highlighted string, pull sideways or toward you, then release. Drag the four faders horizontally. The voice fader selects one of six models. |
| Mallets | strike keys and buttons; grip a knob to turn it (or point at a far one and grip). Harder strikes play louder (velocity, where the firmware reads it; on the others the volume follows your strikes). The FM-1 is solid: a mallet stops on the keys and holds them down while it rests there |
| Grip while a mallet rests on keys | let go of it: it lies there holding them down until you grip it again (or CLEAR in SETTINGS) |
| The Firmware Hub screen (your left) | point the laser and pull the trigger, or tap the glass with a mallet: ON THE HUB / BUILT IN, the kinds (SYNTH, GROOVE, DRUMS...), a card for its details, SEND TO FM-1 to have it delivered, RETURN to send the one in the dock back. The stick (pointing at it) or the arrows turn the pages. Hub firmwares fm1-emu has not played yet say so. The list is fetched once a day; firmwares are kept once fetched (`Android/data/com.aveycole.giantfm1/files/hub`), with what each saved to its flash |
| Grip the cartridge in the dock | take it out; let go away from the dock and it goes back up the tube |
| Point and grip (the laser) | pull the docked cartridge or a rack mallet to you from afar; point at the dock or the hub screen and let go to send a cartridge there |
| Balls | Grip or pinch a nearby ball. Release while swinging to throw. Release slowly over the keys or aim there for an assisted drop. Bat balls with palms, fingertips, mallets or another ball. A quick swipe also knocks a ball off its tray. |
| Bounce and sync | At 100% balls keep bouncing on the keys. Lower values decay, with sync maintaining a smaller pulse on the beat grid. Gate sets the toy note length. CLEAR recalls loose toys. Balls resting away from the keys return after 30 seconds. |
| Grip a walker from the tray, twist to wind it | set it on the keys: it marches in time, playing each key it lands on, turning at the ends |
| Grip the FM-1's body and shake it | the balls on the keys get flung about (settled ones pop up again) and bounce on to new notes |
| SETTINGS (on the bowl's stand) | opens a panel: tempo, sync, scale, bounce, gravity, gate, walker speed and clear. Pinch a dial and drag vertically or twist |
| Grip a mallet on the rack (right of the FM-1) | swap to it: thirds, fifths, octaves, triads or seventh chords, a head per note |
| The old PC (on a desk, your right if there's room) | a web browser, for looking up firmware tutorials: point the laser at its screen and pull the trigger (or grip) to touch, drag to scroll, right stick scrolls; or tap the glass with a mallet. Videos play on it |
| BACK / HOME / RELOAD / KEYBOARD (under the PC's screen) | the browser's buttons; KEYBOARD (or tapping a text box, or the beige keyboard) pops up a glass keyboard over the desk, played with the laser or the mallets |
| The pedalboard (behind you, a cord running to it along the floor from the FM-1's back) | six effects the FM-1 plays through, left to right as they sit: DRIVE, CHORUS, PHASER, DELAY, TAPE ECHO and NEBULA (a damped stereo reverb with finite decay and a smooth bypass), on into the amp. Grip a pedal to lift it and let go over a slot to move it (onto another pedal: they swap), so the chain is in any order. Grip a knob (with your hand or the mallet's head at it) and twist, or point the stick; strike a footswitch with a fingertip or mallet to switch it on or off. Or use the laser: point at a knob and hold the trigger (or grip) and twist, or push the stick; pull the trigger at a footswitch or a deck button to press it. Saved as you go |
| The four-track tape deck (the board's left end) | records what comes out of the pedals. ARM the tracks to record on, REC (nothing armed: the first empty track), PLAY, STOP (twice: back to the start), REW; the tracks play back under what you play, so you can record over them. Each track's knob sets its level. SAVE writes a mix and each track as WAV files (32 kHz stereo) to `Android/data/com.aveycole.giantfm1/files/recordings` on the headset (open it over USB). Strike the buttons with a mallet or squeeze at them |
| Left stick / right stick | walk / snap turn |
| A / X | next environment (Studio, Poolrooms, Liminal, Loft 16, Interior 20, Old Factory) |
| B / Y | recentre |

Floating tags over every control name it and say what it's for on the firmware in the dock; they brighten as a mallet comes near. KNOB 1-4's tags show the part of the firmware's own screen naming that knob, live, so they follow its pages.

## Building (Windows, no Gradle)
Needs the Android SDK (build-tools, platform 32+), NDK and a JDK.
```powershell
.\build.ps1            # GiantFM1.apk for the Quest (also builds the firmware cartridges)
.\build.ps1 -Preview   # GiantFM1-preview.apk: an x86-64 flat-screen build for the Android emulator
```

## Layout
- `src/` the app: `main.c` (OpenXR), `world.c` (the FM-1, hub screen and tube, dock, mallets), `venues.c` (six procedural environments, with the legacy scenes retained in `room.c`),
  `firmware.c` / `fw_open.c` (the firmware interface), `hub.c` (the Firmware Hub screen: catalog, fetching) with
  `java/.../HubNet.java`, `fw_hub.c` (the hub's cartridge), `json.c`, `fx.c` (the pedals' effects), `tape.c` (the tape deck), `gfx.c`, `canvas.c`.
- `cartridges/fwsc/` the FM-1 emulator cartridge (Rust): fm1-emu's machine behind the cartridge interface, built into
  `libcart_fwsc.so` by `build.ps1` (needs Rust with the `aarch64-linux-android` target, and `x86_64-linux-android` for the preview).
- `java/` the PC's web browser (`WebPanel.java`: a WebView on a virtual display, its picture a texture `web.c` shows).
- `tools/cart_art/` the cartridges' box art (`make_art.py` -> `src/cart_art.bin`).
- `cartridges/` the cartridge loader and per-firmware adapters, built into `libcart_*.so`.
- `third_party/` OpenXR loader and the FM-1 firmware sources each cartridge wraps, under their own licences
  (see each folder's LICENSE).
  FM1-8P (`third_party/fm1-8p`, https://github.com/ericdahl-dev/fm1-8p) is an fm1-dock module: `cartridges/cart_hbmod.c`
  hosts it, with fm1-dock's module header (`third_party/fm1-8p/dock/hb_module.h`, GPL-3.0, joakimeriksson/fm1-dock).

## Credits
- FM-1 emulation: fm1-emu by Joakim Eriksson (https://github.com/joakimeriksson/fm1-emu), MIT, in `third_party/fm1-emu`.
- The firmware list: The Firmware Hub, https://thefirmwarehub.com (CC BY 4.0). Each firmware is its maker's, under its
  own licence, named on its card with its repository.
- The wind-up walkers are "Vintage Toy Robot" by Tom Scudder (https://sketchfab.com/3d-models/vintage-toy-robot-7780d6de101b47e085fc5397f7e33701), CC-BY-4.0; `tools/robot/make_robot.py` turns it into `src/robot.bin`.
