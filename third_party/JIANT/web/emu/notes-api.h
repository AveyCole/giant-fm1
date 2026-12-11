/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Juan Ignacio Antonucci (Juan Jiant) */
/* (studio, the song's MIDI) The notes each track plays, for the offline render (web/emu/stems.js): the firmware's own
 * MIDI OUT ALL (MENU > CONTROL > MIDI OUT: every note the FM-1 plays, the sequencer, the arp, FUGUE, the punch-in repeats,
 * OCT and RANDOM on them, each track on its channel 1..6, every note sent on remembered and its note-off sent, all of them
 * at STOP: seq.c seq_note_on / seq_note_off / mo_flush), read through Studio's tap (felucca_web.c web_midi_tap /
 * web_midi_take: usb.c queues it with no USB host). Nothing here plays or sounds: only what goes out as MIDI changes.
 *   web_notes(1)    MIDI OUT set to ALL for this device (the setting it had kept, put back by web_notes(0)) and the tap
 *                   on, emptied; web_notes(0) both back. Returns whether it is on
 *   web_ring_lag()  the samples rendered and not handed out yet (felucca_web.c's ring): a web_render(128) that renders
 *                   the next I2S half (HALF_FRAMES 128) hands out its first sample at the output's frame + this lag, read
 *                   before the call: the notes it sent are that half's (each sounds 0..127 samples after the half's
 *                   first: the ISR renders a half at once, its CTL blocks and each note's sample inside; stems.js puts
 *                   them on the half's middle)
 *   web_bpm()       the tempo the sequencer keeps (GLO > BPM: fx.c seq_time, FS * 60 samples are BPM beats exactly; the
 *                   beat in whole samples, web_beat_samples, is a little short of it and drifts against the steps)
 * Appended to a pinned felucca_web.c by the site's build (.github/workflows/emulator.yml), as pm-api.h and wt-api.h are;
 * once (the guard). Nothing of the firmware changes for this file. */
#ifndef JIANT_NOTES_API
#define JIANT_NOTES_API 1
static uint8_t web_nt_on, web_nt_was;
EXPORT uint32_t web_notes(uint32_t on)
{
    if (on && !web_nt_on) {
        web_nt_was = (uint8_t)midi_out_mode;
        midi_out_mode = MO_ALL;                           /* (ui_input.c copies it into mo_lvl every frame) */
        mo_lvl = MO_ALL;                                  /* .. and from the next block on, before the first frame */
        web_nt_on = 1;
        web_mo_tap = 1;
        mo_r = mo_w;
    } else if (!on && web_nt_on) {
        midi_out_mode = web_nt_was;
        mo_lvl = (uint8_t)(web_nt_was & 3u);
        web_nt_on = 0;
        web_mo_tap = 0;
    }
    return web_nt_on;
}
EXPORT uint32_t web_ring_lag(void) { return ring_w - ring_r; }
EXPORT uint32_t web_bpm(void) { return (uint32_t)song.g[G_BPM]; }
#endif
