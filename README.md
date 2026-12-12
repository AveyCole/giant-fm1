# Giant FM-1

A VR synthesizer for Meta Quest (OpenXR, native C, OpenGL ES 3): a room-sized FM-1 synthesizer you play with two
mallets. Beside it floats the Firmware Hub screen: it lists the FM-1 firmwares on The Firmware Hub
(https://thefirmwarehub.com), about 450 of them, and the 39 built into the game. Choose one and its cartridge comes
down a pneumatic tube into the dock and boots on the FM-1's screen and big monitor; send it back and the tube takes it
up again. A hub firmware is the FM-1's own firmware file (`.fwsc`), fetched when chosen and run unchanged on an
emulated FM-1 (fm1-emu); the built-in ones are native ports. In each environment the screen finds open floor near the
FM-1, clear of the walls and furniture.

## Playing
| | |
|---|---|
| Mallets | strike keys and buttons; grip a knob to turn it (or point at a far one and grip). Harder strikes play louder (velocity, where the firmware reads it; on the others the volume follows your strikes). The FM-1 is solid: a mallet stops on the keys and holds them down while it rests there |
| Grip while a mallet rests on keys | let go of it: it lies there holding them down until you grip it again (or CLEAR in SETTINGS) |
| The Firmware Hub screen (your left) | point the laser and pull the trigger, or tap the glass with a mallet: ON THE HUB / BUILT IN, the kinds (SYNTH, GROOVE, DRUMS...), a card for its details, SEND TO FM-1 to have it delivered, RETURN to send the one in the dock back. The stick (pointing at it) or the arrows turn the pages. Hub firmwares fm1-emu has not played yet say so. The list is fetched once a day; firmwares are kept once fetched (`Android/data/com.aveycole.giantfm1/files/hub`), with what each saved to its flash |
| Grip the cartridge in the dock | take it out; let go away from the dock and it goes back up the tube |
| Point and grip (the laser) | pull the docked cartridge or a rack mallet to you from afar; point at the dock or the hub screen and let go to send a cartridge there |
| Grip a ball from the bowl (by the rack) | drop or throw it over the keys: it keeps bouncing and playing until you take it out |
| Grip a walker from the tray, twist to wind it | set it on the keys: it marches in time, playing each key it lands on, turning at the ends |
| Grip the FM-1's body and shake it | the balls on the keys get flung about (settled ones pop up again) and bounce on to new notes |
| SETTINGS (on the bowl's stand) | opens a panel: tempo, sync (balls land on the beat), scale, bounce, gravity, gate, walk speed, clear |
| Grip a mallet on the rack (right of the FM-1) | swap to it: thirds, fifths, octaves, triads or seventh chords, a head per note |
| The old PC (on a desk, your right if there's room) | a web browser, for looking up firmware tutorials: point the laser at its screen and pull the trigger (or grip) to touch, drag to scroll, right stick scrolls; or tap the glass with a mallet. Videos play on it |
| BACK / HOME / RELOAD / KEYBOARD (under the PC's screen) | the browser's buttons; KEYBOARD (or tapping a text box, or the beige keyboard) pops up a glass keyboard over the desk, played with the laser or the mallets |
| The pedalboard (behind you, a cord running to it along the floor from the FM-1's back) | six effects the FM-1 plays through, left to right as they sit: DRIVE, CHORUS, PHASER, DELAY, TAPE ECHO and NEBULA (a huge, slowly moving reverb; DECAY all the way up holds forever), on into the amp. Grip a pedal to lift it and let go over a slot to move it (onto another pedal: they swap), so the chain is in any order. Grip a knob (with your hand or the mallet's head at it) and twist, or point the stick; strike a footswitch with a mallet to switch it on or off. Or use the laser: point at a knob and hold the trigger (or grip) and twist, or push the stick; pull the trigger at a footswitch or a deck button to press it. Saved as you go |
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
- `src/` the app: `main.c` (OpenXR), `world.c` (the FM-1, hub screen and tube, dock, mallets), `room.c` (environments),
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
