# JIANT FM on the Akai MPC and Force

> **This page describes the release [`ports-live-V10.8.92-live1`](https://github.com/juanjiant-bit/JIANT/releases/tag/ports-live-V10.8.92-live1)**
> (JIANT FM V10.8.92 as a full-screen app on the standalone MPCs and the Force, built from branch
> `ccr-5aea3961-u3bo7p-smk37` at commit `796865ba`, where its sources are; that build's title bar still reads "JIANT BIO").
> Jump to [Install](#install) or [the controls](#the-controls); more in
> [JIANT Studio](https://juanjiant-bit.github.io/JIANT/studio/#ports).

JIANT FM **V10.8.92** (the FM-1's public firmware: its engines, pages and songs) as the whole
instrument of a standalone MPC: the firmware's core ([`ports/core`](https://github.com/juanjiant-bit/JIANT/tree/ccr-5aea3961-u3bo7p-smk37/ports/core), with `FELUCCA_HOST_POWER`: every track
its own 8 voices, GEN at full size, the SAMPLE and GRAIN engines), JIANT's 240 x 240 screen at 2x in the middle of
the MPC's 1280 x 800 touch screen, the FM-1's buttons, encoders and keys around it on the touch screen, and the MPC's
pads, Q-Links, data wheel and buttons as the FM-1's panel. Free (GPL-3.0-only). Not a plugin: it runs **in place of
the MPC app** while it is used, from a USB drive or SD card, and gives the MPC app back when you leave it.

**Not yet tried on hardware: testers welcome.** It builds for both generations, runs its tests on Linux and under
qemu-user, and follows what the projects that run their own programs on these MPCs found ([RESEARCH.md](https://github.com/juanjiant-bit/JIANT/blob/ccr-5aea3961-u3bo7p-smk37/ports/mpc-live/RESEARCH.md)).

![JIANT FM on an MPC Live's screen (the host build's picture)](docs/jiant-fm-mpc-live.png)

| | Models | Build |
| --- | --- | --- |
| Gen1 | MPC Live, Live II, One, One+, X, X SE, Key 37, Key 61, Force | 32-bit ARM (armv7 hard-float, Cortex-A7 code) |
| Gen2 | MPC Live III, One G2, Key 37 G2, XL | aarch64 |

Both builds are in the one release zip; the launcher picks by `uname -m`.

## Install

You need **MPC OS 3.10.1 or later with Developer mode on** (Preferences > Enhancements > Developer Panel: MPC OS's
own switch; it also turns SSH on). Nothing is installed on the MPC itself.

**From the Open MPC catalog** (the *Alt OS* tab under MPC / Force, once the entry [`catalog/jiant-fm.json`](https://github.com/juanjiant-bit/JIANT/blob/ccr-5aea3961-u3bo7p-smk37/ports/mpc-live/catalog/jiant-fm.json)
is listed): its card links this release's zip; download it and go on as below. (The catalog does not install alt OS
entries itself.)

**By hand:**

1. Download `JIANT-FM-MPC-V10.8.92-live1.zip` from the release
   [`ports-live-V10.8.92-live1`](https://github.com/juanjiant-bit/JIANT/releases/tag/ports-live-V10.8.92-live1).
2. Unzip it onto the top level of a FAT32 / exFAT USB drive or SD card: `autorun.sh` and the `JIANT-FM` folder at its
   root.
3. **Save your MPC project** (JIANT stops the MPC app).
4. Insert the drive. MPC OS asks *AUTORUN SCRIPT ... Do you want to run it now?*: **YES** starts JIANT FM, **NO** leaves
   the MPC alone. Over SSH instead: `sh /media/<drive>/JIANT-FM/jiant-fm.sh`.

## Back to the stock app

- **EXIT** at the top right of the screen, then **YES**; or hold **SHIFT + MAIN** 2 s (Force: SHIFT + NAVIGATE).
- JIANT writes its music to the drive and the launcher starts the MPC app (`acvs`) again. It does the same when
  JIANT fails, or when its unit is stopped (`systemctl stop jiant-fm`).
- Turning the MPC off and on always brings it up stock: nothing outside the drive and `/run` (RAM) is written.

Uninstall: delete `autorun.sh` and `JIANT-FM/` from the drive (`JIANT-FM/data` holds your music and samples).

## The controls

Touch screen: the FM-1's buttons (held while touched), SELECT / ALGO / PRESET / K1..K4 (drag up or down on a knob: a
step every 14 pixels), MASTER (drag), the FM-1's 27 keys F3..G5 (slide across them), SAMPLES, EXIT.

| MPC (Live, Live II, One, One+, X, X SE, Key; Gen2 assumed the same) | FM-1 |
| --- | --- |
| pads 1..16 | 16 of the 27 keys; **PAD BANK A..D** picks the window: A F3..G#4, B A3..C5, C C#4..E5, D E4..G5 |
| Q-Link 1..4 | K1..K4 (SHIFT + Q-Link 1 / 2: ALGORITHM / PRESETS) |
| Q-Link 5, 6, 7 (X, X SE, XL) | ALGORITHM, PRESETS, SELECT |
| data wheel | SELECT (SHIFT: PRESETS) |
| MAIN / MENU / UNDO (or PROG EDIT) / COPY | HOME / GLO / EDIT / SAVE |
| TAP (or STEP SEQ) / NOTE REPEAT | SEQ / ARP |
| FULL LEVEL / 16 LEVEL / ERASE / Q-LINK | FX / SCL / ENV / LFO |
| PLAY, PLAY START / STOP / REC, OVERDUB | PLAY / PLAY while playing / REC |
| - / + | OCT - / OCT + |
| SHIFT + MENU (BROWSE), BROWSE, SAMPLE EDIT | the SAMPLE BROWSER |
| SHIFT + MAIN held 2 s | back to the MPC app |

| Force | FM-1 |
| --- | --- |
| the 8 x 8 pads | the bottom four rows: all 27 keys, F3 at the bottom left, 8 a row |
| Q-Link 1..4 / 5 / 6 / 7 / 8 | K1..K4 / ALGORITHM / PRESETS / SELECT / MASTER |
| data wheel | SELECT (SHIFT: PRESETS) |
| NAVIGATE / MENU / EDIT / SAVE | HOME / GLO / EDIT / SAVE |
| STEP SEQ / ARP / MIXER / CLIP / KNOBS / NOTE | SEQ / ARP / FX / ENV / LFO / SCL |
| PLAY / STOP / REC / - / + | as on the MPC |
| LOAD | the SAMPLE BROWSER |
| SHIFT + NAVIGATE held 2 s | back to the MPC app |

The lights: the FM-1's lit buttons on the buttons standing for them, PAD BANK's window, the pads in JIANT's orange
where their key is lit (white while held), the browser's slots. MIDI keyboards on the DIN and USB ports play JIANT.
The SAMPLE BROWSER and the sample engines are the MPC Sample app's
([its README](../mpc-sample/README.md#samples-sample-grain-and-drum-xs-sample-layer)); here the slots' WAVs are in
`JIANT-FM/data/Samples`, and its buttons are on the touch screen (CLOSE, PLAY, LOAD, CLEAR, SOURCE, REC; the slots
over the keys, or the pads). Recording takes the MPC's input (LINE and MIC alike: JIANT sets no input route) or
JIANT's own output (RESAMPLE).

## How it runs

`autorun.sh` (Developer mode's AUTORUN SCRIPT, as root) or SSH starts `JIANT-FM/jiant-fm.sh` in a unit of its own
(`systemd-run --unit=jiant-fm`). The launcher copies the build for this CPU to `/run/jiant-fm` (the drives are mounted
noexec), checks that it starts (`--version`) before touching anything, logs the stock `/usr/bin/MPC` md5, stops the
MPC app (`systemctl stop acvs`), runs `jiant-fm --data JIANT-FM/data --config JIANT-FM/jiant-fm.conf`, and starts the
MPC app again when it ends, however it ends. `JIANT-FM/jiant-fm.log` says what happened.

`jiant-fm` takes the DRM card (a dumb buffer on the connected panel; the picture turned 90 degrees onto the 800 x 1280
portrait panels, `rotate=270` in `jiant-fm.conf` if it shows upside down), the touch screen (evdev, multi-touch), the
audio (ALSA through `libasound.so.2` opened at run time: `hw:CARD=Audio,DEV=0` on Gen1, S32_LE, the MPC's period of
128 frames; a 48 kHz-only device through a linear resampler), the surface's *Private* MIDI port (in, and out for the
lights) and every other MIDI input. Threads as in the MPC Sample app: the core on the audio thread (SCHED_FIFO), the
surface and touches through a lock-free queue, the screen through a seqlock, the flash and samples written by a
service thread.

| File | |
| --- | --- |
| [`src/live_app.h`](https://github.com/juanjiant-bit/JIANT/blob/ccr-5aea3961-u3bo7p-smk37/ports/mpc-live/src/live_app.h), [`.cpp`](https://github.com/juanjiant-bit/JIANT/blob/ccr-5aea3961-u3bo7p-smk37/ports/mpc-live/src/live_app.cpp) | the app: the core, the queue, the touches, the lights, the flash, the samples |
| [`src/surface_map.h`](https://github.com/juanjiant-bit/JIANT/blob/ccr-5aea3961-u3bo7p-smk37/ports/mpc-live/src/surface_map.h) | the MPC's and Force's surface as the FM-1's panel (the table at its top) |
| [`src/ui.cpp`](https://github.com/juanjiant-bit/JIANT/blob/ccr-5aea3961-u3bo7p-smk37/ports/mpc-live/src/ui.cpp) | the 1280 x 800 picture and its touch areas |
| [`src/hw_linux.cpp`](https://github.com/juanjiant-bit/JIANT/blob/ccr-5aea3961-u3bo7p-smk37/ports/mpc-live/src/hw_linux.cpp) | DRM / fbdev, evdev, ALSA PCM and rawmidi |
| [`src/main.cpp`](https://github.com/juanjiant-bit/JIANT/blob/ccr-5aea3961-u3bo7p-smk37/ports/mpc-live/src/main.cpp) | `jiant-fm` and its tools: `--version`, `--selftest`, `--headless DIR`, `--persist-write` / `--persist-read`, `--bench`, `--probe` |
| [`release/`](https://github.com/juanjiant-bit/JIANT/tree/ccr-5aea3961-u3bo7p-smk37/ports/mpc-live/release) | the launcher, `autorun.sh`, the settings and the README of the zip |
| [`tools/make_release.py`](https://github.com/juanjiant-bit/JIANT/blob/ccr-5aea3961-u3bo7p-smk37/ports/mpc-live/tools/make_release.py) | the zip and the catalog entry |

## Build and test

```sh
ports/mpc-live/build.sh test       # Linux: the host build (a fake device) and its tests
ports/mpc-live/build.sh armv7      # Gen1 MPCs and the Force    (zig cc: pip install ziglang)
ports/mpc-live/build.sh aarch64    # Gen2 MPCs
ports/mpc-live/build.sh qemu       # both under qemu-user: --version and --selftest
ports/mpc-live/build.sh release V10.8.92-live1   # ports/mpc-live/dist/JIANT-FM-MPC-V10.8.92-live1.zip
```

The cross builds use zig's clang against glibc 2.36 (MPC OS 3.10.1 has 2.39) with libc++ linked in: the binaries need
only `libc.so.6` and `libm.so.6`. `build.sh qemu` needs `qemu-arm`/`qemu-aarch64` (or the `-static` ones) and the ARM
glibcs (`apt install libc6-armhf-cross libc6-arm64-cross`); it is skipped without them.

The tests (`tests/live_test.cpp` and the tools): the surface maps of an MPC Live, an MPC X and a Force; the app with
JIANT booted: a pad sounds and lets go, the lights (pad colours, nothing resent while unchanged), a Q-Link and the
touch SELECT move JIANT's screen, the touch EDIT opens JIANT's EDIT page, a touch key and a MIDI keyboard play, the
SAMPLE BROWSER loads a 48 kHz WAV into slot 3 and names it in `slots.json`, EXIT asks and leaves; `--selftest` (a pad
through the whole app and a picture: what qemu runs); `--headless` (a session's pictures and sound); the music kept on
the drive found again by a new process; the device loop itself on ALSA's null PCM; and the MPC Sample app's own
control-map test. CI: [`.github/workflows/mpc-live.yml`](https://github.com/juanjiant-bit/JIANT/blob/ccr-5aea3961-u3bo7p-smk37/.github/workflows/mpc-live.yml); the release (by hand):
[`mpc-live-release.yml`](https://github.com/juanjiant-bit/JIANT/blob/ccr-5aea3961-u3bo7p-smk37/.github/workflows/mpc-live-release.yml), a pre-release `ports-live-<version>` with the
zip, its checksum and the catalog entry.

## The Open MPC catalog

The catalog type is **alt_os** (`device: "mpc"`): a standalone app that takes the stock app's place from its drive,
with a way back (open-mpc/mpc-vst-plugins `docs/CATALOG_SPEC.md`, *Alternative OS*). Not an addin: an addin is a
library inside the running MPC app, which keeps the screen, the audio and the pads ([RESEARCH.md](https://github.com/juanjiant-bit/JIANT/blob/ccr-5aea3961-u3bo7p-smk37/ports/mpc-live/RESEARCH.md)).
[`catalog/jiant-fm.json`](https://github.com/juanjiant-bit/JIANT/blob/ccr-5aea3961-u3bo7p-smk37/ports/mpc-live/catalog/jiant-fm.json) is the entry for `catalog/alt_os.json`'s `systems`, written by
`make_release.py` with the release zip's URL and sha256 (the copy here is from a local build; the release's own
`jiant-fm.json` asset carries the published zip's sha256 and is the one to submit). Open MPC's
`tools/alt_os_check.py` accepts it except for what only a device and a maintainer can give: a **device report**
(`tested`: first boot, normal use, return to stock, uninstall), then the **Gen1 3.10.1 MPC binary's md5** in
`stock_firmware` (both from a tester's `jiant-fm.log`; the Gen2 3.10.1 one is there), and a maintainer's review of the
`root` flag (`flags_reviewed`).

## Not verified

Everything on hardware: the picture's rotation and the touch's frame, the surface's lights without MPC's own
initialisation, the pad index in the colour SysEx, the Key models' keyboard (port and channel; `midi_public=1` reads
the Public port too), the Gen2 audio device and surface ids, Developer mode's autorun from an SD card (tried by others
on a USB drive's root only), the Force on MPC OS 3.10.1, the CPU load on the RK3288 (`jiant-fm --bench` over SSH says).
