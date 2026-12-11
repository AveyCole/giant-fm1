/* SPDX-License-Identifier: GPL-3.0-only */
/* Faded Signal for the M-VAVE FM-1: the 3DS synth (github.com/AveyCole/faded-signal) as FM-1 firmware, on Dinghy's
 * platform (platform.c: updates, the USB rescue, MIDI, USB audio, the panel, the screen, flash storage).
 *
 *   keys       SCALE mode (SEL): the white keys play the scale's degrees, the black keys its chords (stacked thirds
 *              with a low root, as the 3DS app's chord mode); CHROM mode: a plain keyboard
 *   PRESETS    the sound: Faded Pad, Tape Lead, Hexagon Bells, Sunday Organ, Broken VHS, Low Sun Bass
 *   ALGORITHM  the scale (18, as the 3DS app)      SELECT  the page
 *   KNOB 1-4   the page's four: TONE (EDIT), FILTER (LFO), ENVELOPE (ENV), TAPE (FX); GLOBAL (GLO): key, tempo, MIDI
 *   PLAY       the groove on / off, from any page  OCT- OCT+  the octave      SAVE  save now (else 2 s after a change)
 *   SEQ        the GROOVE page (again: back): white keys the 16 steps, black keys 1-9 mute the tracks, ALGORITHM
 *              the track, PRESETS the kit, SEL the knobs' bank (PITCH DECAY COLOR SHAPE / VOL PAN SWING TEMPO),
 *              ARP clears the track; hold a step on HEX / CHORD: KNOB 1 its note, 2 its length, 3 back to SHAPE's chord
 *   REC        SEQ REC: what you play (a note: HEX, a chord: CHORD) goes into the groove, on the step heard
 *   MIDI in    notes (chromatic), the pedal, the bend, the mod wheel; USB audio out
 *
 * The sound is fs_dsp.h: Faded Signal's synth in integers (the chip has no FPU). tests/host.c runs this on a computer:
 * the screen as a PNG, the sound as a WAV. */
#include <stdint.h>
#ifndef APP_NAME
#define APP_NAME "FADED SIGNAL"
#endif
static void app_idle(void);
#define LCD_IDLE app_idle                       /* while the screen's DMA runs: MIDI in (platform.c) */
#define LCD_MIRROR 1                            /* what is painted also goes to FM-1 Mirror: kit_mirror.h */
#define CV_MAX (240u * 96u)                     /* the canvas: the page's strip is 240 x 92 */
#define STORE_MAGIC 0x47534146u                 /* "FASG": Faded Signal's settings (never another firmware's) */
#include "platform.c"

/* the kit's MIDI in: notes play the synth chromatically (the pedal and the channel already applied) */
static void fs_midi_note(uint32_t on, uint32_t note);
#define MIDI_NOTE(on, note, vel) fs_midi_note(on, note)
#define MIDI_PANIC() fs_all_off()
#define MIDI_THRU fs_midi_thru                 /* (kit_midi.h: each message in; THRU passes the jack's on) */
static void fs_all_off(void);
#include "kit_midi.h"
#include "fs_dsp.h"
#include "fs_genie.h"                           /* Sequence Genie (the 3DS app's) */
static void rec_on(uint32_t note);
static void rec_off(uint32_t note);
static void fs_midi_note(uint32_t on, uint32_t note)
{
    if (note > 127u) return;
    if (on) { fs_on((uint16_t)(0x400u + note), (uint8_t)note); rec_on(note); fs_sc_live = 1; }
    else { fs_off((uint16_t)(0x400u + note)); rec_off(note); }
}

static volatile uint32_t render_pct;            /* the render's share of a block's time, % (GLOBAL shows it) */
/* (3.4.1) the governor: the audio ISR feeds it the whole half-buffer's time (the synth AND the USB tap, the
 * master and the shift), so the load it sees is the real one. Measuring the synth alone hid the USB cost, and
 * recording USB audio overran the block while the governor still thought it was light. */
static void app_audio_load(uint32_t us, uint32_t n)
{
    /* (3.7.1) USB audio is a fixed cost no voice cut removes (48 kHz more: the resampler), so while it streams
     * the governor cuts sooner; and it cuts fast but grows back slowly (a voice every 8 light blocks), so a
     * dense pattern does not climb straight back into an overrun */
    static uint32_t grow;
#if FELUCCA_UAC
    const uint32_t usb = uac.feed ? (uac.ring48 ? 2u : 1u) : 0u;
#else
    const uint32_t usb = 0;
#endif
    const uint32_t hot = 80u - 5u * usb, light = 65u - 5u * usb, over = 85u - 5u * usb;
    const uint32_t top = cpu1_ok ? FS_NV : 10u;
    fs_render_raw = us * 100u / (n * 1000u / 44u);   /* the block's raw %, for the note-on gate */
    render_pct = (render_pct * 7u + fs_render_raw) / 8u;   /* of the block's time (n / 44.1 kHz), smoothed */
    /* the load level (3.2): 2 when the render passes 88%, 1 from 79% (unchanged below that) */
    if (render_pct >= 79u) fs_load = render_pct > 88u ? 2u : 1u;
    /* the governor: fewer voices while the render nears the block's time, more again once it's light */
    if (fs_vmax > top) fs_vmax = top;
    if ((render_pct > hot || fs_render_raw > hot + 5u) && fs_vmax > FS_NV_MIN) { fs_vmax--; grow = 0; }
    else if (render_pct < light && fs_vmax < top) { if (++grow >= 8u) { fs_vmax++; grow = 0; } }
    else grow = 0;
    /* a block that ran hot: fade its two quietest tails and lower the cap by two (fs_audio holds the cap) */
    if (fs_render_raw > over) { fs_shed_tails(); if (fs_vmax > FS_NV_MIN + 1u) fs_vmax -= 2u; }
}
static void app_audio(int32_t *out, uint32_t n)
{
    fs_audio(out, n);
}

#include "kit_mirror.h"                         /* FM-1 Mirror: the screen on a computer */
#define BACKUP_STOP() fs_all_off()
static uint32_t names_ext(const uint8_t *p, uint32_t n, uint8_t *o, uint32_t w);   /* (v2.8) NAMES / RENAME, below */
#define BACKUP_EXT names_ext
#include "kit_backup.h"                        /* the backup page: settings, blobs, slots to a file and back */

/* ---- the music (the 3DS app's presets and scales) */
typedef struct { const char *name; uint8_t p[P_NPARAM]; uint8_t bpm, eng; } preset_t;   /* eng: 1 FM */
static const preset_t PRESET[] = {
    /*                 wave det cut reso env att rel wob age spc sub chor sus dec */
    {"FADED PAD",     {25, 70, 57, 19, 44, 70, 76, 70, 51, 0, 32, 108, 102, 75}, 84},
    {"TAPE LEAD",     {76, 32, 64, 44, 57, 10, 44, 89, 44, 0, 38, 64, 89, 40}, 90},
    {"HEXAGON BELLS", {127, 19, 76, 25, 70, 0, 70, 51, 38, 0, 13, 76, 0, 35}, 80},
    {"SUNDAY ORGAN",  {108, 13, 70, 6, 13, 4, 25, 64, 64, 0, 64, 83, 127, 50}, 86},
    {"BROKEN VHS",    {38, 89, 44, 57, 76, 25, 64, 127, 108, 0, 25, 127, 95, 60}, 76},
    {"LOW SUN BASS",  {64, 25, 32, 51, 64, 0, 32, 38, 51, 0, 102, 25, 64, 20}, 88},
    /* (the FM-1's own) */
    {"GLASS KEYS",    {110, 10, 80, 30, 60, 0, 40, 30, 20, 0, 0, 60, 20, 25}, 88},
    {"WARM STRINGS",  {10, 95, 60, 15, 30, 85, 80, 60, 40, 0, 20, 120, 110, 70}, 88},
    {"NIGHT DRIVE",   {40, 30, 50, 70, 90, 0, 30, 40, 30, 0, 40, 50, 0, 15}, 88},
    {"SUB BOOM",      {0, 10, 25, 30, 40, 0, 20, 20, 30, 0, 127, 0, 100, 40}, 88},
    {"CASSETTE CHOIR", {60, 60, 55, 20, 25, 90, 90, 100, 90, 0, 30, 127, 110, 80}, 88},
    {"DUSTY RHODES",  {100, 20, 55, 15, 50, 2, 55, 50, 70, 0, 40, 70, 30, 45}, 88},
    {"SQUARE LEAD",   {127, 40, 70, 50, 40, 5, 35, 40, 30, 0, 30, 40, 100, 40}, 88},
    {"MOON PAD",      {30, 80, 40, 40, 60, 110, 110, 90, 60, 0, 40, 110, 120, 90}, 88},
    {"BIT BASS",      {80, 10, 40, 60, 70, 0, 20, 10, 127, 0, 90, 0, 90, 25}, 88},
    {"SUNSET PLUCK",  {20, 50, 60, 45, 100, 0, 45, 50, 40, 0, 10, 80, 0, 20}, 88},
    /* the FM engine (WAVE: the ratio; ENV: the index) */
    /*                 ratio det cut reso fm att rel wob age spc sub chor sus dec */
    {"FM BELLS",      {75, 35, 120, 5, 70, 0, 95, 40, 35, 0, 0, 70, 0, 90}, 82, 1},
    {"FM DUSTY EPIANO",  {11, 40, 95, 10, 55, 2, 55, 55, 55, 0, 20, 90, 40, 70}, 86, 1},
    {"FM GLASS",      {37, 25, 120, 0, 45, 30, 90, 45, 30, 0, 0, 100, 90, 60}, 80, 1},
    {"FM BASS",       {11, 15, 70, 30, 85, 0, 25, 20, 40, 0, 70, 20, 50, 35}, 92, 1},
    {"FM TINE ORGAN",    {32, 50, 100, 5, 30, 5, 40, 75, 50, 0, 45, 110, 115, 60}, 84, 1},
    {"FM MUSIC BOX", {101, 30, 115, 0, 60, 0, 70, 90, 70, 0, 0, 60, 0, 55}, 78, 1},
    /* more of the FM engine's own (two operators: the classic two-op sounds) */
    /*                 ratio det cut reso fm att rel wob age spc sub chor sus dec */
    {"FM MARIMBA",    {80, 15, 110, 0, 60, 0, 40, 30, 30, 0, 10, 40, 0, 30}, 90, 1},
    {"FM BRASS",      {16, 45, 100, 10, 90, 25, 45, 50, 40, 0, 20, 70, 110, 60}, 88, 1},
    {"FM CLAV",       {59, 20, 115, 15, 100, 0, 25, 30, 40, 0, 10, 50, 0, 25}, 96, 1},
    {"FM TUBULAR BELL",  {70, 25, 120, 0, 80, 0, 110, 35, 30, 0, 0, 60, 0, 115}, 76, 1},
    {"FM SLAP BASS",  {16, 10, 80, 25, 110, 0, 30, 20, 40, 0, 60, 20, 40, 30}, 94, 1},
    {"FM KALIMBA",    {112, 20, 115, 0, 50, 0, 50, 40, 40, 0, 0, 60, 0, 35}, 86, 1},
    {"FM FLUTE",      {16, 30, 100, 5, 25, 35, 50, 70, 40, 0, 10, 80, 120, 70}, 82, 1},
    {"FM DREAM PAD",  {37, 70, 105, 10, 50, 90, 100, 70, 50, 0, 20, 110, 120, 90}, 78, 1},
    {"FM METAL PLUCK",   {123, 25, 120, 5, 95, 0, 40, 30, 50, 0, 0, 50, 0, 30}, 92, 1},
    {"FM HARP",       {37, 35, 115, 0, 55, 0, 80, 40, 30, 0, 0, 70, 0, 70}, 84, 1},
    /* (3.4.6) the DX presets are gone: the six-operator DX engine pushed the CPU over 90% with
     * only a few tracks, so the 32 Legowelt DX7 patches (indices 32..63) were removed. Old songs
     * that used one remap to preset 0; later presets shift down by 32 (see dx_index). */
    /* (v2.9) more of the base sounds: added at the end only, so saved places keep their sounds */
    /*                 wave det cut reso env att rel wob age spc sub chor sus dec */
    {"VHS STRINGS",   {15, 85, 52, 12, 22, 95, 95, 85, 75, 0, 15, 120, 115, 80}, 82},
    {"ACID TAPE",     {0, 8, 30, 105, 115, 0, 22, 20, 45, 0, 40, 0, 10, 22}, 120},
    {"POLY BRASS",    {35, 55, 45, 25, 80, 12, 40, 40, 40, 0, 20, 70, 95, 45}, 92},
    {"HAZE PAD",      {50, 100, 35, 30, 35, 120, 120, 110, 85, 0, 30, 127, 120, 95}, 76},
    {"WOBBLE BASS",   {90, 20, 28, 80, 95, 0, 25, 30, 55, 0, 110, 10, 70, 30}, 86},
    {"MELLOW KEYS",   {70, 25, 48, 10, 40, 3, 50, 45, 60, 0, 25, 85, 40, 55}, 84},
    {"THIN SYNC LEAD", {120, 60, 85, 60, 70, 2, 30, 35, 25, 0, 0, 30, 100, 35}, 96},
    {"DEEP SUB",      {0, 0, 18, 10, 20, 2, 30, 10, 20, 0, 127, 0, 110, 50}, 84},
    {"CHIME DUST",    {110, 45, 95, 35, 85, 0, 75, 60, 80, 0, 0, 90, 0, 40}, 78},
    {"ORGAN DRIFT",   {100, 35, 62, 8, 10, 6, 30, 95, 70, 0, 70, 100, 127, 50}, 82},
    {"WARM PLUCK",    {45, 30, 40, 40, 95, 0, 35, 35, 45, 0, 30, 60, 0, 18}, 90},
    {"SLOW SWEEP",    {25, 75, 20, 70, 110, 100, 100, 70, 50, 0, 20, 110, 110, 120}, 80},
    /*                 ratio det cut reso fm att rel wob age spc sub chor sus dec */
    {"FM WOOD",       {32, 20, 100, 0, 50, 0, 40, 30, 40, 0, 10, 40, 0, 30}, 90, 1},
    {"FM PERC CLAV",  {101, 15, 110, 15, 75, 0, 25, 25, 30, 0, 0, 30, 30, 20}, 96, 1},
    {"FM SOFT PAD",   {11, 60, 80, 5, 30, 90, 100, 70, 50, 0, 20, 120, 115, 90}, 76, 1},
    {"FM STEEL",      {54, 35, 120, 5, 65, 0, 80, 40, 30, 0, 0, 60, 0, 60}, 84, 1},
    /* (3.4.7) more of the FM engine's own: twelve new two-operator sounds */
    {"FM VIBES",      {43, 20, 110, 10, 60, 0, 70, 30, 40, 0, 0, 80, 20, 70}, 88, 1},
    {"FM GLOCK",      {96, 10, 115, 0, 65, 0, 40, 20, 20, 0, 0, 60, 0, 45}, 96, 1},
    {"FM REED",       {16, 25, 90, 15, 50, 10, 40, 40, 30, 0, 0, 70, 60, 55}, 84, 1},
    {"FM PLUCK BASS", {22, 15, 75, 25, 72, 0, 30, 10, 30, 0, 60, 30, 40, 30}, 94, 1},
    {"FM CHIME",      {86, 5, 110, 0, 62, 0, 110, 10, 25, 0, 0, 90, 0, 100}, 80, 1},
    {"FM HORN",       {32, 30, 100, 20, 65, 15, 60, 50, 35, 0, 0, 60, 70, 50}, 90, 1},
    {"FM NYLON",      {54, 20, 95, 10, 55, 0, 45, 25, 45, 0, 0, 50, 30, 40}, 92, 1},
    {"FM VOX",        {27, 35, 85, 10, 45, 40, 35, 60, 50, 0, 0, 100, 60, 70}, 76, 1},
    {"FM THUMP",      {11, 10, 60, 35, 75, 0, 20, 0, 20, 0, 90, 20, 30, 25}, 96, 1},
    {"FM SPARKLE",    {75, 15, 120, 5, 70, 0, 55, 35, 30, 0, 0, 70, 10, 55}, 92, 1},
    {"FM DRONE",      {16, 40, 70, 20, 40, 60, 30, 70, 60, 0, 0, 110, 60, 90}, 72, 1},
    {"FM TICK",       {64, 5, 115, 10, 68, 0, 15, 0, 15, 0, 0, 40, 0, 15}, 100, 1},
    /* (3.5.2) FM3, one carrier with two modulators in parallel — no detuned pair, so no beating; WOBBLE 0 so the tape doesn't wobble */
    {"FM3 GLASS PAD", {43, 25, 95, 8, 45, 30, 35, 0, 45, 0, 70, 100, 40, 70}, 78, 3},
    {"FM3 BELL TOWER", {75, 10, 105, 0, 50, 0, 50, 0, 30, 0, 0, 80, 0, 100}, 82, 3},
    {"FM3 VELVET",    {27, 30, 90, 12, 42, 20, 40, 0, 40, 0, 70, 90, 50, 60}, 84, 3},
    {"FM3 CRYSTAL",   {96, 5, 105, 0, 55, 0, 35, 0, 25, 0, 0, 70, 0, 55}, 90, 3},
    {"FM3 DEEP BASS", {11, 15, 65, 30, 58, 0, 25, 0, 25, 0, 80, 25, 40, 35}, 92, 3},
    {"FM3 SHIMMER",   {54, 20, 100, 5, 48, 30, 40, 0, 50, 0, 70, 110, 50, 70}, 80, 3},
    {"FM3 HOLLOW",    {32, 25, 80, 18, 38, 5, 35, 0, 35, 0, 60, 60, 40, 55}, 86, 3},
    {"FM3 BRIGHT LEAD", {64, 20, 100, 10, 58, 0, 35, 0, 30, 0, 0, 75, 50, 50}, 94, 3},
    {"FM3 MELLOW",    {16, 35, 85, 10, 38, 20, 40, 0, 45, 0, 70, 90, 50, 60}, 84, 3},
    {"FM3 STRINGS",   {22, 40, 80, 15, 34, 40, 40, 0, 55, 0, 70, 110, 50, 80}, 76, 3},
    {"FM3 PLUCK",     {86, 10, 100, 8, 52, 0, 25, 0, 30, 0, 0, 55, 20, 40}, 96, 3},
    {"FM3 DREAM",     {37, 30, 95, 10, 42, 40, 40, 0, 55, 0, 70, 105, 50, 80}, 74, 3},
    /* (3.4.9) the CHIP engine (8-bit GBA squares, WAVE the duty cycle): twelve sounds, all dry (SPACE 0) */
    {"CHIP LEAD",     {80, 15, 110, 10, 40, 0, 45, 20, 30, 0, 0, 50, 60, 45}, 96, 4},
    {"CHIP BASS",     {48, 10, 70, 15, 30, 0, 30, 0, 20, 0, 90, 20, 50, 30}, 92, 4},
    {"CHIP PLUCK",    {80, 5, 115, 5, 50, 0, 20, 10, 15, 0, 0, 40, 0, 20}, 100, 4},
    {"CHIP SQUARE PAD", {80, 30, 85, 12, 35, 40, 45, 50, 40, 0, 0, 90, 50, 70}, 84, 4},
    {"CHIP THIN",     {16, 20, 120, 5, 45, 0, 50, 30, 25, 0, 0, 60, 40, 50}, 94, 4},
    {"CHIP HOLLOW",   {48, 25, 95, 15, 40, 10, 55, 40, 35, 0, 0, 70, 60, 60}, 88, 4},
    {"CHIP STAB",     {80, 10, 120, 0, 55, 0, 25, 15, 20, 0, 0, 50, 0, 25}, 104, 4},
    {"CHIP BLIP",     {112, 5, 110, 10, 60, 0, 6, 0, 10, 0, 0, 30, 0, 3}, 108, 4},
    {"CHIP WARM",     {112, 20, 90, 10, 35, 15, 50, 45, 35, 0, 0, 80, 70, 55}, 86, 4},
    {"CHIP BUZZ",     {48, 15, 100, 35, 50, 0, 40, 25, 30, 0, 0, 60, 30, 40}, 96, 4},
    {"CHIP SOFT",     {80, 25, 65, 12, 30, 30, 60, 55, 45, 0, 0, 90, 70, 65}, 80, 4},
    {"CHIP 8BIT BASS", {32, 10, 60, 15, 25, 0, 25, 0, 15, 0, 100, 15, 40, 25}, 94, 4},
};
#define NPRESET (sizeof PRESET / sizeof PRESET[0])
typedef struct { const char *name; uint8_t iv[7], n; } scale_t;
static const scale_t SCALE[] = {
    {"DORIAN", {0, 2, 3, 5, 7, 9, 10}, 7},     {"AEOLIAN", {0, 2, 3, 5, 7, 8, 10}, 7},
    {"IONIAN", {0, 2, 4, 5, 7, 9, 11}, 7},     {"LYDIAN", {0, 2, 4, 6, 7, 9, 11}, 7},
    {"MIXOLYDIAN", {0, 2, 4, 5, 7, 9, 10}, 7}, {"PHRYGIAN", {0, 1, 3, 5, 7, 8, 10}, 7},
    {"LOCRIAN", {0, 1, 3, 5, 6, 8, 10}, 7},    {"HARM MINOR", {0, 2, 3, 5, 7, 8, 11}, 7},
    {"MEL MINOR", {0, 2, 3, 5, 7, 9, 11}, 7},  {"PHRYG DOM", {0, 1, 4, 5, 7, 8, 10}, 7},
    {"LYDIAN DOM", {0, 2, 4, 6, 7, 9, 10}, 7}, {"HUNG MINOR", {0, 2, 3, 6, 7, 8, 11}, 7},
    {"MAJ PENT", {0, 2, 4, 7, 9}, 5},          {"MIN PENT", {0, 3, 5, 7, 10}, 5},
    {"BLUES", {0, 3, 5, 6, 7, 10}, 6},         {"HIRAJOSHI", {0, 2, 3, 7, 8}, 5},
    {"IN SEN", {0, 1, 5, 7, 10}, 5},           {"WHOLE TONE", {0, 2, 4, 6, 8, 10}, 6},
};
#define NSCALE (sizeof SCALE / sizeof SCALE[0])
static const char *const NOTE_NAME[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};


/* the pages: four parameters each (GLOBAL, GROOVE, FX, MIXER: their own) */
enum { PG_TONE, PG_FILTER, PG_ENV, PG_TAPE, PG_GLOBAL, PG_GROOVE, PG_FX, PG_MIX, PG_GENIE, PG_SONG, PG_LFO, PG_SIDE, NPAGE };
static const char *const PAGE_NAME[NPAGE] = {"TONE", "FILTER", "ENVELOPE", "TAPE", "GLOBAL", "GROOVE", "FX", "MIXER", "GENIE", "SONGS",
                                             "LFO", "SIDECHAIN"};
/* (v2.9) the LFO and the sidechain's settings: blob 3, after the lanes and the MIDI settings (a v2.8 blob 3 still loads) */
#define MOD_MAGIC 0x444F4D46u                   /* "FMOD" */
static struct { uint32_t magic; uint8_t lfo[4], sc[6], pad[2]; } fs_mod;   /* lfo: RATE DEPTH DEST SHAPE; sc: SRC TGT AMT ATK HOLD REL */
/* (v2.9) GLOBAL's REC: QUANT puts a played note on the nearest step; FREE also keeps how early or late it was, as the
 * step's NUDGE (24ths of the lane's step, -11..11) */
#define REC_FREE fs_mod.pad[0]
static int8_t rec_nudge(uint32_t pos)            /* pos: 0..1023 into the lane's step */
{
    int32_t n = pos >= 512u ? -(int32_t)(((1024u - pos) * 24u + 512u) / 1024u) : (int32_t)((pos * 24u + 512u) / 1024u);
    return (int8_t)(n < -11 ? -11 : n > 11 ? 11 : n);
}
static uint32_t side_bank;                     /* SIDECHAIN's knobs: 0 SOURCE TARGET AMOUNT RELEASE, 1 ATTACK HOLD */
static void mod_default(void)
{
    static const uint8_t L[4] = {50, 0, LFO_CUT, LS_SINE}, S[6] = {0, 0, 0, 6, 20, 60};
    memset(&fs_mod, 0, sizeof fs_mod);
    fs_mod.magic = MOD_MAGIC;
    memcpy(fs_mod.lfo, L, 4); memcpy(fs_mod.sc, S, 6);
}
static void mod_apply(void)                     /* (checked, then into the sound) */
{
    uint32_t k;
    for (k = 0; k < 4u; k++) if (fs_mod.lfo[k] > 127u) fs_mod.lfo[k] = 0;
    for (k = 0; k < 6u; k++) if (fs_mod.sc[k] > 127u) fs_mod.sc[k] = 0;
    fs_mod.pad[0] &= 1u; fs_mod.pad[1] = 0;
    fs_mod.lfo[2] %= LFO_NDEST; fs_mod.lfo[3] %= LFO_NSHAPE; fs_mod.sc[0] %= SC_NSRC; fs_mod.sc[1] %= SC_NTGT;
    fs_lfo_rate = fs_mod.lfo[0]; fs_lfo_depth = fs_mod.lfo[1]; fs_lfo_dest = fs_mod.lfo[2]; fs_lfo_shape = fs_mod.lfo[3];
    fs_sc_src = fs_mod.sc[0]; fs_sc_tgt = fs_mod.sc[1]; fs_sc_amt = fs_mod.sc[2];
    fs_sc_att = fs_mod.sc[3]; fs_sc_hold = fs_mod.sc[4]; fs_sc_rel = fs_mod.sc[5];
}
static uint32_t drum_keys;                      /* (v2.9) the keys play the drum kit (EDIT held on TONE) */
static uint32_t nr_on, nr_rate = 2u;             /* (3.4) NOTE REPEAT: on, and the rate (0 1/4, 1 1/8, 2 1/16, 3 1/32) */
static int32_t nr_gq = -1;                       /* (3.4) NOTE REPEAT: the 32nd a held drum key last rolled on */
static uint32_t nr_t;                            /* (3.4) NOTE REPEAT: when the groove is stopped, the last roll's ms */
static uint32_t glob_bank;                    /* GLOBAL's knobs: 0 KEY TEMPO MIDI IN CPU, 1 MIDI OUT THRU, 2 REPEAT RATE */
#define NSOUNDPG 5u                             /* the pages SELECT walks */
static const int8_t PAGE_P[4][4] = {
    {P_WAVE, P_DETUNE, P_SUB, P_CHORUS},
    {P_CUTOFF, P_RESO, P_ENVAMT, -2},             /* -2: ENGINE */
    {P_ATTACK, P_DECAY, P_SUS, P_RELEASE},
    {P_WOBBLE, P_AGE, P_SPACE, -1},
};
static const char *const P_NAME[P_NPARAM] = {"WAVE", "DETUNE", "CUTOFF", "RESO", "ENV", "ATK", "REL", "WOBBLE",
                                             "AGE", "SPACE", "SUB", "CHORUS", "SUS", "DECAY"};

/* ---- what survives a power-off: the sound as it is, the scale, the key, the tempo, the keys' level */
#define SET_VER 2u
static struct {
    uint8_t ver, preset, scale, root, oct, mode, bpm, ch;
    uint8_t p[P_NPARAM], live, arp;
} set;
/* the user's sounds (SAVE): 8, after the factory's on PRESETS; blob 1 */
#define NUSER 8u
#define USER_VER 1u
/* the engines (FM or not) of the keys' sound and the user's 8: blob 4, apart, so the saves above keep their sizes */
#define ENG_MAGIC 0x4E455346u                   /* "FSEN" */
/* pad: (v2.4) the keys' preset's name, hashed (16 bits), and how many factory presets there were: so a save finds its
 * preset again after the list grows (it is kept by its place in the list). 0 0 0: an older save */
static struct { uint32_t magic; uint8_t live, user[NUSER]; uint8_t glide, pad[2]; } eng = {ENG_MAGIC, 0, {0}, 0, {0}};   /* glide: (3.2) the keys' GLIDE (GLOBAL, SEL, 4th knob) */
static struct { uint8_t ver, used; uint8_t p[NUSER][P_NPARAM]; } user;
static uint32_t nsounds(void) { return NPRESET + NUSER; }
static int is_user(uint32_t i) { return i >= NPRESET && i < NPRESET + NUSER; }

static void load_preset(uint32_t i)              /* (the tempo stays: the groove's) */
{
    uint32_t k;
    set.preset = (uint8_t)(i % nsounds());
    for (k = 0; k < P_NPARAM; k++)
        set.p[k] = is_user(set.preset) ? user.p[set.preset - NPRESET][k] : PRESET[set.preset].p[k];
    eng.live = is_user(set.preset) ? eng.user[set.preset - NPRESET] : PRESET[set.preset].eng;
}
static uint32_t next_preset(uint32_t i, int32_t e)   /* the factory's, then the user's that are used */
{
    uint32_t n = nsounds(), tries;
    for (tries = 0; tries < n; tries++) {
        i = (uint32_t)(((int32_t)i + (e > 0 ? 1 : -1)) % (int32_t)n + (int32_t)n) % n;
        if (!is_user(i) || (user.used >> (i - NPRESET) & 1u)) break;
    }
    return i;
}
static char *put(char *p, const char *a);
static char *put_u(char *p, uint32_t v);
/* (v2.8) names for the user's sounds and the songs, given on the flasher's names page (backup protocol 5 / 6). Blob 1,
 * after the sounds: a blob 1 of v2.7's size still loads (no names: USER n, SONG n) */
#define NAME_N 12u
static char uname[NUSER][NAME_N], sname[8][NAME_N];
/* (3.5.8) the user's chord maps: custom "scales" built on the flasher's chord-map page. A bank of 8; each is a base
 * scale + root for the white keys and one chord per KEY (all 27, white and black): the chord's root pitch class and
 * its type (0..16 the fixed voicings, 17 = IN KEY: the scale's own chord, the unassigned default). In this mode the
 * whole keyboard is chords. Blob 1, after the names. */
#define NCHORDMAP 8u
#define NMAPKEY 27u
#define CHORDMAP_MAGIC 0x504D4844u               /* "CHMQ" (3.5.10): 26 chord types, IN KEY is 127, a stable sentinel */
#define CHORDMAP_MAGIC_OLD 0x504D4843u           /* "CHMP" (3.5.8): 17 types, IN KEY was 17 — migrated on load */
#define CHORDMAP_INKEY 127u
typedef struct { char name[NAME_N]; uint8_t scale, root, key_root[NMAPKEY], key_type[NMAPKEY]; } chordmap_t;
static struct { uint32_t magic; chordmap_t map[NCHORDMAP]; } chordbank;
static volatile uint8_t chordmaps_dirty;   /* a chord map changed (or was migrated): blob 1 (with the names) needs saving */
static void chordbank_default(void)
{
    uint32_t i, k;
    chordbank.magic = CHORDMAP_MAGIC;
    for (i = 0; i < NCHORDMAP; i++) {
        memset(chordbank.map[i].name, 0, NAME_N);
        chordbank.map[i].scale = 0; chordbank.map[i].root = 2;
        for (k = 0; k < NMAPKEY; k++) { chordbank.map[i].key_root[k] = 0; chordbank.map[i].key_type[k] = CHORDMAP_INKEY; }
    }
}
static int is_chordmap(uint32_t s) { return s >= NSCALE && s < NSCALE + NCHORDMAP; }
static chordmap_t *cur_chordmap(void) { return is_chordmap(set.scale) ? &chordbank.map[set.scale - NSCALE] : 0; }
static char *put_named(char *s, const char *nm, const char *dflt, uint32_t n)
{
    uint32_t k;
    if (!nm[0]) return put_u(put(s, dflt), n);
    for (k = 0; k < NAME_N && nm[k]; k++) *s++ = nm[k];
    *s = 0;
    return s;
}
static void names_clean(void)                    /* printable, upper case, 0-padded */
{
    uint32_t i, k, z;
    for (i = 0; i < NUSER + 8u; i++) {
        char *nm = i < NUSER ? uname[i] : sname[i - NUSER];
        for (k = 0, z = 0; k < NAME_N; k++) {
            char c = nm[k];
            if (z || c < ' ' || c > '~') { z = 1; nm[k] = 0; continue; }
            if (c >= 'a' && c <= 'z') nm[k] = (char)(c - 32);
        }
    }
}
static char *preset_name(char *s, uint32_t i)
{
    if (is_user(i)) put_named(s, uname[i - NPRESET], "USER ", i - NPRESET + 1u); else put(s, PRESET[i % NPRESET].name);
    return s;
}
/* GROOVE, HEX or CHORD selected: PRESETS gives the track a sound of its own (fs_g.preset[h]: the preset + 1) */
static void lane_sound(uint32_t h, uint32_t i)   /* synth lane h plays preset i */
{
    uint32_t k;
    for (k = 0; k < P_NPARAM; k++) fs_g.snd[h][k] = is_user(i) ? user.p[i - NPRESET][k] : PRESET[i].p[k];
    fs_g.snd_ok |= (uint8_t)(1u << h);
    fs_g.preset[h] = (uint8_t)(i + 1u);
    fs_lane.eng[h] = is_user(i) ? eng.user[i - NPRESET] : PRESET[i].eng;
}
static void track_preset(uint32_t h, int32_t e)
{
    uint32_t i = fs_g.preset[h] ? fs_g.preset[h] - 1u : set.preset, k;
    i = next_preset(i, e);
    for (k = 0; k < P_NPARAM; k++) fs_g.snd[h][k] = is_user(i) ? user.p[i - NPRESET][k] : PRESET[i].p[k];
    fs_g.snd_ok |= (uint8_t)(1u << h);
    fs_g.preset[h] = (uint8_t)(i + 1u);
    fs_lane.eng[h] = is_user(i) ? eng.user[i - NPRESET] : PRESET[i].eng;   /* (its engine) */
}
static void step_preset(int32_t e)               /* PRESETS: the factory's, then the user's that are used */
{
    uint32_t i = next_preset(set.preset, e);
    load_preset(i);
}
static uint32_t name_hash(const char *s)          /* 1..65535 */
{
    uint32_t h = 2166136261u;
    while (*s) h = (h ^ (uint8_t)*s++) * 16777619u;
    h = (h ^ h >> 16) & 0xFFFFu;
    return h ? h : 1u;
}
static void eng_stamp(void)                      /* (before each save of blob 4) */
{
    uint32_t h = is_user(set.preset) ? 0u : name_hash(PRESET[set.preset].name);
    eng.pad[0] = (uint8_t)h; eng.pad[1] = (uint8_t)(h >> 8); eng.pad[2] = (uint8_t)NPRESET;
}
/* at power-on, after the loads: the saved preset found again if the factory list moved under it (by its name), else
 * the one its place now holds is loaded, so the name shown and the sound agree */
/* (v2.8) the FM engine's two-operator reductions of Legowelt's cart, gone: the DX patches play them as they are. v2.7's
 * list had them at 22..52 of 95; a saved one is found again as its DX twin (the first six letters, spaces aside) */
#define N_GONE 31u
static const char *const FM_GONE[N_GONE] = {
    "FM EINSTOF PIANO", "FM DELICHO", "FM OVERCAST", "FM RAINY HILLS", "FM SYNTHOTAPE", "FM SPACE PROPHET",
    "FM LOW CAR POP", "FM VELO BLEEP", "FM DIM PACIFIC", "FM SEQUENCE ME", "FM FELINE SAW", "FM SWISSYNTH",
    "FM TOORO PULSE", "FM INNSMOUTH", "FM PWM FUZZY", "FM SHARPIE BLOW", "FM ROBOTIC SEQ", "FM SPLIT STRANGE",
    "FM HAGEDISK", "FM HEIMWAVE", "FM WAVES PLY", "FM POLDER MOOD", "FM AGUIRIO", "FM FERNLAND", "FM PINK COOKIE",
    "FM OBIE SPLASH", "FM SID PWM", "FM GARUDA DREAM", "FM VILLAGE ORGAN", "FM NOSTRO SPLIT", "FM VECTOR FRONT"};
#define V27_NPRESET 95u
#define V27_GONE_AT 22u
#define V28_NPRESET 64u
/* (3.4.6) the DX presets are gone too: the six-operator DX engine pushed the CPU over 90% with only
 * a few tracks, so the 32 Legowelt DX7 patches (indices 32..63 of 90) were removed. A saved one
 * remaps to preset 0; later presets shift down by 32. */
#define N_DX_GONE 32u
#define DX_GONE_AT 32u
#define PRE_DX_NPRESET 80u
static const char *const DX_GONE[N_DX_GONE] = {
    "DX TOOROPULSE", "DX OVERCAST P", "DX DELICHO", "DX INNSMOUTH", "DX PWMFUZZY", "DX SHARPIEBLO",
    "DX ROBOTICSEQ", "DX SPLITSTRAN", "DX HAGEDISK", "DX HEIMWAVE", "DX RAINYHILLS", "DX SYNTHOTAPE",
    "DX WAVESPLY", "DX POLDERMOOD", "DX FELINESAW", "DX EINSTOFPIA", "DX AGUIRIO", "DX LOWCARPOPA",
    "DX FERNLAND", "DX PINKCOOKIE", "DX OBIESPLASH", "DX SIDPWM", "DX GARUDAYDRE", "DX VILLAGEORG",
    "DX SPACEPROPH", "DX LITEHOUZE", "DX NOSTROSPLI", "DX VELOBLEEPB", "DX DIMPACIFIC", "DX SEQUENCEME",
    "DX VECTORFRON", "DX SWISSYNTH"};
static int six_key(const char *s, char *k)       /* after "FM " / "DX ": the first six letters, spaces aside */
{
    int n = 0;
    s += 3;
    while (*s && n < 6) { if (*s != ' ') k[n++] = *s; s++; }
    k[n] = 0;
    return n;
}
static int dx_twin(const char *fm)               /* the DX preset a gone FM one came from, -1 none */
{
    char a[8], b[8];
    uint32_t i;
    six_key(fm, a);
    for (i = 0; i < NPRESET; i++)
        if (PRESET[i].eng == 2u) { int k = 0; six_key(PRESET[i].name, b); while (a[k] && a[k] == b[k]) k++; if (a[k] == b[k]) return (int)i; }
    return -1;
}
static uint32_t v27_index(uint32_t i)            /* v2.7's factory index -> this list's (a gone one: its DX twin) */
{
    if (i < V27_GONE_AT) return i;
    if (i < V27_GONE_AT + N_GONE) { int t = dx_twin(FM_GONE[i - V27_GONE_AT]); return t < 0 ? 0u : (uint32_t)t; }
    return i - N_GONE;
}
static uint32_t dx_index(uint32_t i)            /* (3.4.6) a pre-DX-removal index -> this list's (a DX one: 0) */
{
    if (i < DX_GONE_AT) return i;
    if (i < DX_GONE_AT + N_DX_GONE) return 0u;
    return i - N_DX_GONE;
}
static void lane_remap(uint8_t *q, uint32_t on)  /* a synth lane's preset + 1, saved with a list of on presets */
{
    if (*q > on && *q <= on + NUSER) *q = (uint8_t)(*q - on + NPRESET);   /* a user slot */
    else if (*q && on == V27_NPRESET) *q = (uint8_t)(dx_index(v27_index(*q - 1u)) + 1u);   /* v2.7 -> pre-DX -> now */
    else if (*q && on > NPRESET) *q = (uint8_t)(dx_index(*q - 1u) + 1u);   /* (3.4.6) pre-DX-removal -> now */
    else if (*q && on >= V28_NPRESET && on < NPRESET) {}   /* (from v2.8 on, presets are only added at the end) */
    else if (*q) *q = 0;                         /* (the lane keeps its sound: only the name it shows) */
}
static void pat_remap(uint32_t on);
static void preset_refind(void)
{
    uint32_t h = eng.pad[0] | (uint32_t)eng.pad[1] << 8, on = eng.pad[2], i, l, was_user = 0;
    if (on && on != NPRESET) {                   /* the list's length changed: the user's slots moved with it */
        if (set.preset >= on && set.preset < on + NUSER) { set.preset = (uint8_t)(set.preset - on + NPRESET); was_user = 1; }
        for (l = 0; l < G_NSYN; l++) {
            lane_remap(&fs_g.preset[l], on);
        }
        pat_remap(on);                           /* (the other patterns' lanes too) */
    }
    /* (3.4.6) a user preset is only a user preset if the song is current, or it was one when saved:
     * the list shrank when the DX went, so an old factory index can now land in the user range */
    if ((was_user || !on || on == NPRESET) && is_user(set.preset)) return;
    if (h && set.preset < NPRESET && name_hash(PRESET[set.preset].name) == h) return;
    if (h) for (i = 0; i < NPRESET; i++) if (name_hash(PRESET[i].name) == h) { set.preset = (uint8_t)i; return; }
    if (h) for (i = 0; i < N_GONE; i++)             /* a gone FM one: its DX twin, or 0 now the DX is gone */
        if (name_hash(FM_GONE[i]) == h) { int t = dx_twin(FM_GONE[i]); set.preset = (uint8_t)(t >= 0 ? t : 0); load_preset(set.preset); return; }
    if (h) for (i = 0; i < N_DX_GONE; i++)          /* (3.4.6) a gone DX one: no twin left, the first preset */
        if (name_hash(DX_GONE[i]) == h) { set.preset = 0; load_preset(0); return; }
    load_preset(set.preset);
}
static void set_check(void)
{
    uint32_t k;
    if (set.preset >= nsounds()) set.preset = 0;
    if (set.scale >= NSCALE + NCHORDMAP) set.scale = 0;   /* (3.5.7) the built-in scales, then the user's chord maps */
    if (set.root > 11u) set.root = 2;
    if (set.oct < 1u || set.oct > 6u) set.oct = 3;
    set.mode &= 1u; set.arp &= 1u;
    if (set.bpm < 40u || set.bpm > 200u) set.bpm = 88;
    if (set.ch > 16u) set.ch = 0;
    if (set.live > 127u) set.live = 100;
    for (k = 0; k < P_NPARAM; k++) if (set.p[k] > 127u) set.p[k] = 64;
}
/* ---- patterns: A-D, each all of the groove (steps, notes, locks, step settings, kit, mixer, swing, the lanes'
 * sounds); the tempo and the keys' sound are the song's. The one playing lives in fs_g / fs_lk / fs_stx, the others in
 * pat[]. A change waits for the pattern's end while playing (GROOVE's fifth knob set: PATTERN, CHAIN, REPEAT) */
#define NPAT 4u
typedef struct { fs_groove_t g; uint8_t lk[G_NT][G_NS][G_NLK]; uint8_t stx[sizeof fs_stx]; } pat_t;
static pat_t pat[NPAT];
/* (v2.9) a pattern as v2.8 saved it: its groove (7 tracks), locks, step settings; widened in place to pat_t */
#define LK7_BYTES (G_NT7 * G_NS * G_NLK)
#define PAT7_SIZE (sizeof(fs_groove_v3_t) + LK7_BYTES + STX7_SIZE)
static fs_groove_v3_t cv_g7 __attribute__((section(".pool")));   /* (a v2.8 groove on its way in) */
static fs_groove_v4_t cv_g4 __attribute__((section(".pool")));   /* (a v3.1 groove on its way in) */
static fs_groove_v5_t cv_g5;                                     /* (a 3.2 groove on its way in; the pool is full, so this one lives in .bss) */
static fs_groove_v6_t cv_g6;                                     /* (a 3.3 groove on its way in; .bss too) */
static fs_groove_v7_t cv_gv7;                                    /* (a 3.4 groove on its way in; .bss too) */
static void pat_from7(pat_t *p)
{
    uint8_t *b = (uint8_t *)p;
    const uint32_t g7 = sizeof(fs_groove_v3_t), olk = (uint32_t)(p->lk[0][0] - b), ostx = (uint32_t)(p->stx - b);
    memmove(b + ostx, b + g7 + LK7_BYTES, STX7_SIZE);   /* from the back: the step settings, the locks, then the groove */
    g_stx_widen(b + ostx);
    memmove(b + olk, b + g7, LK7_BYTES);
    g_lk_widen(b + olk);
    memcpy(&cv_g7, b, g7);
    g_groove_from_v3(&p->g, &cv_g7);
}
/* (3.2) a pattern as v3.1 saved it: its groove (G_VER 4), locks, step settings; shifted in place to pat_t */
#define PAT4_SIZE (sizeof(fs_groove_v4_t) + G_NT * G_NS * G_NLK + sizeof fs_stx)
static void pat_from4(pat_t *p, uint8_t space)
{
    uint8_t *b = (uint8_t *)p;
    const uint32_t g4 = sizeof(fs_groove_v4_t), lk = G_NT * G_NS * G_NLK;
    const uint32_t olk = (uint32_t)(p->lk[0][0] - b), ostx = (uint32_t)(p->stx - b);
    memmove(b + ostx, b + g4 + lk, sizeof fs_stx);   /* from the back: the step settings, then the locks */
    memmove(b + olk, b + g4, lk);
    memcpy(&cv_g4, b, g4);
    g_groove_from_v4(&p->g, &cv_g4, space);
}
/* (3.3) a pattern as 3.2 saved it: its groove (G_VER 5), locks, step settings; shifted in place to pat_t */
#define PAT5_SIZE (sizeof(fs_groove_v5_t) + G_NT * G_NS * G_NLK + sizeof fs_stx)
static void pat_from5(pat_t *p)
{
    uint8_t *b = (uint8_t *)p;
    const uint32_t g5 = sizeof(fs_groove_v5_t), lk = G_NT * G_NS * G_NLK;
    const uint32_t olk = (uint32_t)(p->lk[0][0] - b), ostx = (uint32_t)(p->stx - b);
    memmove(b + ostx, b + g5 + lk, sizeof fs_stx);   /* from the back: the step settings, then the locks */
    memmove(b + olk, b + g5, lk);
    memcpy(&cv_g5, b, g5);
    g_groove_from_v5(&p->g, &cv_g5);
}
/* (3.4) a pattern as 3.3 saved it: its groove (G_VER 6), locks, step settings; shifted in place to pat_t */
#define PAT6_SIZE (sizeof(fs_groove_v6_t) + G_NT * G_NS * G_NLK + sizeof fs_stx)
static void pat_from6(pat_t *p)
{
    uint8_t *b = (uint8_t *)p;
    const uint32_t g6 = sizeof(fs_groove_v6_t), lk = G_NT * G_NS * G_NLK;
    const uint32_t olk = (uint32_t)(p->lk[0][0] - b), ostx = (uint32_t)(p->stx - b);
    memmove(b + ostx, b + g6 + lk, sizeof fs_stx);   /* from the back: the step settings, then the locks */
    memmove(b + olk, b + g6, lk);
    memcpy(&cv_g6, b, g6);
    g_groove_from_v6(&p->g, &cv_g6);
}
/* (3.4) a pattern as 3.4 saved it: its groove (G_VER 7), locks, step settings; shifted in place to pat_t */
#define PATV7_SIZE (sizeof(fs_groove_v7_t) + G_NT * G_NS * G_NLK + sizeof fs_stx)
static void pat_fromv7(pat_t *p)
{
    uint8_t *b = (uint8_t *)p;
    const uint32_t g7 = sizeof(fs_groove_v7_t), lk = G_NT * G_NS * G_NLK;
    const uint32_t olk = (uint32_t)(p->lk[0][0] - b), ostx = (uint32_t)(p->stx - b);
    memmove(b + ostx, b + g7 + lk, sizeof fs_stx);   /* from the back: the step settings, then the locks */
    memmove(b + olk, b + g7, lk);
    memcpy(&cv_gv7, b, g7);
    g_groove_from_v7(&p->g, &cv_gv7);
}
static volatile uint8_t pat_cur, pat_used = 1u, pat_chain, pat_rep = 1u, pat_loops, pat_lock, pat_moved;
static volatile int8_t pat_next = -1;
static uint8_t pat_dirty;
static void pat_remap(uint32_t on) { uint32_t p, l; for (p = 0; p < NPAT; p++) for (l = 0; l < G_NSYN; l++) lane_remap(&pat[p].g.preset[l], on); }
/* (3.4) the playing tempo: the pattern's own, or the global one when it has none */
static void g_tempo_apply(void) { fs_bpm = fs_g.bpm ? fs_g.bpm : set.bpm; }
static void pat_store(uint32_t i)
{
    pat[i].g = fs_g;
    memcpy(pat[i].lk, fs_lk, sizeof fs_lk);
    fs_stx.magic = FS_ST_MAGIC;
    memcpy(pat[i].stx, &fs_stx, sizeof fs_stx);
}
static void pat_fetch(uint32_t i)
{
    fs_g = pat[i].g;
    memcpy(fs_lk, pat[i].lk, sizeof fs_lk);
    memcpy(&fs_stx, pat[i].stx, sizeof fs_stx);
    g_tempo_apply();   /* (3.4) the new pattern's tempo */
}
static void pat_switch(uint32_t nx)              /* (the ISR, or the main loop with it held off) */
{
    pat_store(pat_cur);
    if (!(pat_used >> nx & 1u)) { pat[nx] = pat[pat_cur]; pat_used |= (uint8_t)(1u << nx); }   /* a new one: a copy */
    pat_fetch(nx);
    pat_cur = (uint8_t)nx; pat_loops = 0; pat_moved = 1;
}
static int g_pat_end(void)
{
    uint32_t nx;
    if (pat_lock) return 0;
    if (pat_next >= 0) { nx = (uint32_t)pat_next; pat_next = -1; }
    else if (pat_chain) {                        /* CHAIN: A to the chain's last, each REPEAT times, round again */
        if (++pat_loops < pat_rep) return 0;
        nx = pat_cur >= pat_chain ? 0u : pat_cur + 1u;
    } else return 0;
    if (nx == pat_cur) { pat_loops = 0; return 0; }
    pat_switch(nx);
    return 1;
}
static void pat_pick(uint32_t nx)                /* PATTERN turned: now when stopped, at the pattern's end when playing */
{
    if (fs_play) { pat_next = nx == pat_cur ? (int8_t)-1 : (int8_t)nx; return; }
    fm1_irq_off(); pat_switch(nx); pat_next = -1; fm1_irq_on();
}

/* ---- packing: the locks and step settings are mostly zeros. A control byte c < 128: the next c + 1 bytes as they
 * are; c >= 128: c - 126 zeros (2..129) */
static void (*pk_sink)(uint8_t);
static uint8_t pk_lit[128];
static uint32_t pk_nl, pk_nz;
static void pk_flush_lit(void) { uint32_t i; if (!pk_nl) return; pk_sink((uint8_t)(pk_nl - 1u)); for (i = 0; i < pk_nl; i++) pk_sink(pk_lit[i]); pk_nl = 0; }
static void pk_flush_z(void)
{
    while (pk_nz) {
        if (pk_nz == 1u) { pk_lit[pk_nl++] = 0; pk_nz = 0; if (pk_nl == 128u) pk_flush_lit(); }
        else { uint32_t r = pk_nz > 129u ? 129u : pk_nz; pk_flush_lit(); pk_sink((uint8_t)(r + 126u)); pk_nz -= r; }
    }
}
static void pk_bytes(const void *p, uint32_t n)
{
    const uint8_t *q = (const uint8_t *)p;
    while (n--) {
        uint8_t b = *q++;
        if (!b) { pk_nz++; continue; }
        pk_flush_z();
        pk_lit[pk_nl++] = b;
        if (pk_nl == 128u) pk_flush_lit();
    }
}
static void pk_end(void) { pk_flush_z(); pk_flush_lit(); }   /* (each part ends whole: a reader may stop there) */
static uint8_t *uk_dst[NPAT];
static uint32_t uk_len[NPAT], uk_n, uk_k, uk_pos, uk_lit;
static int uk_bad;
static void uk_to(uint8_t *const *d, const uint32_t *len, uint32_t n)
{
    uint32_t i;
    for (i = 0; i < n; i++) { uk_dst[i] = d[i]; uk_len[i] = len[i]; }
    uk_n = n; uk_k = 0; uk_pos = 0; uk_lit = 0; uk_bad = 0;
}
static int uk_full(void) { while (uk_k < uk_n && uk_pos >= uk_len[uk_k]) { uk_k++; uk_pos = 0; } return uk_k >= uk_n && !uk_lit; }
static void uk_out(uint8_t b) { uk_full(); if (uk_k >= uk_n) { uk_bad = 1; return; } uk_dst[uk_k][uk_pos++] = b; }   /* (the targets full mid-run: fail, don't write past them — uk_full() is false while a literal run is pending, so the old check wrote into uk_dst[uk_k] past the end) */
static void uk_in(uint8_t c)
{
    if (uk_lit) { uk_out(c); uk_lit--; return; }
    if (c < 128u) uk_lit = c + 1u;
    else { uint32_t z = c - 126u; while (z--) uk_out(0); }
}
static int (*uk_src)(void);                      /* the next packed byte, -1 at the end */
static int uk_run(void)                          /* until the targets are full: 0 done */
{
    while (!uk_full()) { int c = uk_src(); if (c < 0 || uk_bad) return -1; uk_in((uint8_t)c); }
    return uk_bad ? -1 : 0;
}

/* the patterns not playing, over a power-off: blobs 6 and 7, packed (a bank too full for them is not kept) */
#define PB_MAGIC 0x42505346u                    /* "FSPB": (v2.6 .. v2.8) 7 tracks */
#define PB9_MAGIC 0x39505346u                   /* "FSP9": (v2.9) 9 tracks */
#define PB5_MAGIC 0x35505346u                   /* "FSP5": (3.2) 9 tracks, WARP / sends / GLIDE */
#define PB6_MAGIC 0x36505346u                   /* "FSP6": (3.3) 9 tracks, WARP / sends / GLIDE / HUMANIZE */
#define PB7_MAGIC 0x37505346u                   /* "FSP7": (3.4) 9 tracks, WARP / sends / GLIDE / HUMANIZE / per-pattern TEMPO */
#define PB8_MAGIC 0x38505346u                   /* "FSP8": (3.4) 9 tracks, WARP / sends / GLIDE / HUMANIZE / per-pattern TEMPO / PAGE LENGTH */
typedef struct { uint8_t cur, used, chain, rep; } pat_hdr_t;
static uint8_t pb_buf[SECTOR_MAX] __attribute__((section(".pool")));
static uint32_t pb_n, pb_part;
static int pb_bad;
static void pb_sink(uint8_t b)
{
    if (pb_bad) return;
    if (pb_n == SECTOR_MAX) {
        if (pb_part) { pb_bad = 1; return; }
        pb_buf[4] = 2;                           /* (two parts) */
        if (blob_save(6, pb_buf, SECTOR_MAX)) { pb_bad = 1; return; }
        pb_part = 1; pb_n = 0;
    }
    pb_buf[pb_n++] = b;
}
static int pat_bank_save(void)
{
    pat_hdr_t h = {pat_cur, pat_used, pat_chain, pat_rep};
    uint32_t i, m = PB8_MAGIC;
    memcpy(pb_buf, &m, 4); pb_buf[4] = 1; pb_buf[5] = pb_buf[6] = pb_buf[7] = 0;
    pb_n = 8; pb_part = 0; pb_bad = 0; pk_sink = pb_sink; pk_nl = pk_nz = 0;
    pk_bytes(&h, sizeof h); pk_end();
    for (i = 0; i < NPAT; i++) if (i != pat_cur && (pat_used >> i & 1u)) { pk_bytes(&pat[i], sizeof pat[i]); pk_end(); }
    if (pb_bad) return -1;
    while (pb_n < SECTOR_MAX) pb_buf[pb_n++] = 0;
    return blob_save(pb_part ? 7u : 6u, pb_buf, SECTOR_MAX);
}
static uint32_t pr_n, pr_parts, pr_part;
static int pb_src(void)
{
    if (pr_n == SECTOR_MAX) {
        if (pr_part + 1u >= pr_parts || blob_load(7, pb_buf, SECTOR_MAX)) return -1;
        pr_part++; pr_n = 0;
    }
    return pb_buf[pr_n++];
}
static void pat_bank_load(void)                  /* at power-on, after the groove: the others, or A alone */
{
    pat_hdr_t h;
    uint8_t *d[NPAT]; uint32_t len[NPAT], n = 0, i, m;
    pat_cur = 0; pat_used = 1; pat_chain = 0; pat_rep = 1; pat_next = -1;
    if (blob_load(6, pb_buf, SECTOR_MAX)) goto done;
    memcpy(&m, pb_buf, 4);
    if ((m != PB_MAGIC && m != PB9_MAGIC && m != PB5_MAGIC && m != PB6_MAGIC && m != PB7_MAGIC && m != PB8_MAGIC) || pb_buf[4] < 1u || pb_buf[4] > 2u) goto done;
    pr_parts = pb_buf[4]; pr_part = 0; pr_n = 8; uk_src = pb_src;
    d[0] = (uint8_t *)&h; len[0] = sizeof h; uk_to(d, len, 1);
    if (uk_run() || h.cur >= NPAT || !(h.used >> h.cur & 1u) || h.chain >= NPAT || h.rep < 1u || h.rep > 8u) goto done;
    if (m == PB_MAGIC) {                         /* (v2.8's: each pattern read as it was, then widened) */
        for (i = 0; i < NPAT; i++) if (i != h.cur && (h.used >> i & 1u)) {
            d[0] = (uint8_t *)&pat[i]; len[0] = PAT7_SIZE; uk_to(d, len, 1);
            if (uk_run()) goto done;
            pat_from7(&pat[i]);
        }
    } else if (m == PB9_MAGIC) {                 /* (v3.1's: each pattern read as it was, then shifted) */
        for (i = 0; i < NPAT; i++) if (i != h.cur && (h.used >> i & 1u)) {
            d[0] = (uint8_t *)&pat[i]; len[0] = PAT4_SIZE; uk_to(d, len, 1);
            if (uk_run()) goto done;
            pat_from4(&pat[i], set.p[P_SPACE]);
        }
    } else if (m == PB5_MAGIC) {                 /* (3.2's: each pattern read as it was, then shifted) */
        for (i = 0; i < NPAT; i++) if (i != h.cur && (h.used >> i & 1u)) {
            d[0] = (uint8_t *)&pat[i]; len[0] = PAT5_SIZE; uk_to(d, len, 1);
            if (uk_run()) goto done;
            pat_from5(&pat[i]);
        }
    } else if (m == PB6_MAGIC) {                 /* (3.3's: each pattern read as it was, then shifted) */
        for (i = 0; i < NPAT; i++) if (i != h.cur && (h.used >> i & 1u)) {
            d[0] = (uint8_t *)&pat[i]; len[0] = PAT6_SIZE; uk_to(d, len, 1);
            if (uk_run()) goto done;
            pat_from6(&pat[i]);
        }
    } else if (m == PB7_MAGIC) {                 /* (3.4's: each pattern read as it was, then shifted) */
        for (i = 0; i < NPAT; i++) if (i != h.cur && (h.used >> i & 1u)) {
            d[0] = (uint8_t *)&pat[i]; len[0] = PATV7_SIZE; uk_to(d, len, 1);
            if (uk_run()) goto done;
            pat_fromv7(&pat[i]);
        }
    } else {
        for (i = 0; i < NPAT; i++) if (i != h.cur && (h.used >> i & 1u)) { d[n] = (uint8_t *)&pat[i]; len[n++] = sizeof pat[i]; }
        uk_to(d, len, n);
        if (n && uk_run()) goto done;
    }
    pat_cur = h.cur; pat_used = h.used; pat_chain = h.chain; pat_rep = h.rep;
done:
    pat_store(pat_cur);
}

static void fs_midi_thru(int src, uint8_t st, uint8_t d1, uint8_t d2)   /* THRU: the TRS jack's messages on to USB */
{
    if (fs_midi.thru && src == 2 && st >= 0x80u && st < 0xF0u) midi_send(st, d1, d2);
}
static void set_load(void)
{
    g_uk_check();                               /* the user's sample kit, if one is in the flash */
    {   /* blob 1: the user's sounds, (v2.8) then their names and the songs', (3.5.7) then the chord maps.
         * (3.5.8) b1/b1o are stack, not static: they are only read at boot and the chordbank grew the bank past RAM. */
        uint8_t b1[sizeof user + sizeof uname + sizeof sname + sizeof chordbank];
        uint8_t b1o[sizeof user + sizeof uname + sizeof sname];
        memset(uname, 0, sizeof uname); memset(sname, 0, sizeof sname); chordbank_default();
        if (!blob_load(1, b1, sizeof b1)) {
            memcpy(&user, b1, sizeof user); memcpy(uname, b1 + sizeof user, sizeof uname); memcpy(sname, b1 + sizeof user + sizeof uname, sizeof sname);
            memcpy(&chordbank, b1 + sizeof user + sizeof uname + sizeof sname, sizeof chordbank);
            if (chordbank.magic == CHORDMAP_MAGIC_OLD) {   /* (3.5.10) a 3.5.8 bank: its IN KEY was 17, now a real chord (ADD9) */
                uint32_t i2, k2;
                for (i2 = 0; i2 < NCHORDMAP; i2++) for (k2 = 0; k2 < NMAPKEY; k2++)
                    if (chordbank.map[i2].key_type[k2] == 17u) chordbank.map[i2].key_type[k2] = CHORDMAP_INKEY;
                chordbank.magic = CHORDMAP_MAGIC;
                chordmaps_dirty = 1;   /* saved back in the new format on the next blob-1 save */
            } else if (chordbank.magic != CHORDMAP_MAGIC) chordbank_default();
        } else if (!blob_load(1, b1o, sizeof b1o)) {
            memcpy(&user, b1o, sizeof user); memcpy(uname, b1o + sizeof user, sizeof uname); memcpy(sname, b1o + sizeof user + sizeof uname, sizeof sname);
        } else if (blob_load(1, &user, sizeof user)) user.ver = 0;
        names_clean();
    }
    if (user.ver != USER_VER) { user.ver = USER_VER; user.used = 0; }
    if (settings_load(&set, sizeof set) || set.ver != SET_VER) {
        set.ver = SET_VER; set.scale = 0; set.root = 2; set.oct = 3; set.mode = 0; set.ch = 0; set.bpm = 88;
        set.live = 100; set.arp = 0;
        load_preset(0);
    }
    set_check();
    if (blob_load(4, &eng, sizeof eng) || eng.magic != ENG_MAGIC) {   /* the engines: blob 4 (none yet: all ANALOG) */
        uint32_t i; eng.magic = ENG_MAGIC; eng.live = 0; for (i = 0; i < NUSER; i++) eng.user[i] = 0;
        eng.glide = 0;   /* (3.4.1) the keys' GLIDE defaults to off: a stale blob left it on */
        if (!is_user(set.preset)) eng.live = PRESET[set.preset].eng;
    }
    eng.glide = 0;   /* (3.5.4) the keys' GLIDE is off on boot, whatever the blob holds: it comes on only when the knob turns it on */
    fs_keys_glide = eng.glide;               /* (3.2) the keys' GLIDE, into the audio */
    /* the groove: blob 0 ((3.2) v3.1's: 9 tracks, v2.0 .. v2.8's: 7 tracks, v1.9's: 6, converted) */
    if (blob_load(0, &fs_g, sizeof fs_g) || fs_g.ver != G_VER) {
        static fs_groove_v2_t og;
        if (!blob_load(0, &cv_gv7, sizeof cv_gv7) && cv_gv7.ver == 7u) g_groove_from_v7(&fs_g, &cv_gv7);
        else if (!blob_load(0, &cv_g6, sizeof cv_g6) && cv_g6.ver == 6u) g_groove_from_v6(&fs_g, &cv_g6);
        else if (!blob_load(0, &cv_g5, sizeof cv_g5) && cv_g5.ver == 5u) g_groove_from_v5(&fs_g, &cv_g5);
        else if (!blob_load(0, &cv_g4, sizeof cv_g4) && cv_g4.ver == 4u) g_groove_from_v4(&fs_g, &cv_g4, set.p[P_SPACE]);
        else if (!blob_load(0, &cv_g7, sizeof cv_g7) && cv_g7.ver == 3u) { g_groove_from_v3(&fs_g, &cv_g7); g_sends_default(&fs_g, set.p[P_SPACE]); }
        else if (!blob_load(0, &og, sizeof og) && og.ver == 2u) { fs_groove_from_v2(&og); g_sends_default(&fs_g, set.p[P_SPACE]); }
        else { fs_groove_default(); g_sends_default(&fs_g, set.p[P_SPACE]); }
    }
    fs_groove_check();
    { uint32_t h; for (h = 0; h < G_NSYN; h++) if (fs_g.preset[h] > nsounds()) fs_g.preset[h] = 0; }   /* the synth lanes' presets (+ 1) */
    if (blob_load(2, &fs_lkf, sizeof fs_lkf) || fs_lkf.magic != FS_LK_MAGIC) {   /* the locks: blob 2 (older: widened) */
        const uint32_t LK6 = 4u + 6u * G_NS * G_NLK, R = G_NS * G_NLK;
        uint8_t *b = &fs_lk[0][0][0];
        if (!blob_load(2, &fs_lkf, LKF7_SIZE) && fs_lkf.magic == FS_LK_MAGIC) { memset(b + G_NT7 * R, 0, sizeof fs_lk - G_NT7 * R); g_lk_widen(b); }
        else if (!blob_load(2, &fs_lkf, LK6) && fs_lkf.magic == FS_LK_MAGIC) {   /* (v1.9's: 6 tracks, HEX CHORD to 6 7) */
            memset(b + 6u * R, 0, sizeof fs_lk - 6u * R);
            memmove(b + 6u * R, b + 4u * R, 2u * R); memset(b + 4u * R, 0, 2u * R);
        } else memset(b, 0, sizeof fs_lk);
        fs_lkf.magic = FS_LK_MAGIC;
    }
    fs_lk_check();
    {   /* blob 3: the lanes, (v2.7) the MIDI settings, (v2.9) the LFO and the sidechain; v2.8's and older: widened */
        static uint8_t b3[sizeof fs_lane + sizeof fs_midi + sizeof fs_mod];
        const uint32_t L7 = sizeof(fs_lane_v3_t), M7 = sizeof(fs_midi_v3_t);
        fs_lane_v3_t l7; fs_midi_v3_t m7;
        uint32_t mg = 0, ok = 0;
        memset(b3, 0, sizeof b3);
        mod_default();
        if (!blob_load(3, b3, sizeof b3)) {
            memcpy(&fs_lane, b3, sizeof fs_lane); memcpy(&fs_midi, b3 + sizeof fs_lane, sizeof fs_midi);
            memcpy(&fs_mod, b3 + sizeof fs_lane + sizeof fs_midi, sizeof fs_mod);
            ok = 1;
        } else if (!blob_load(3, b3, L7 + M7 + sizeof fs_mod) || !blob_load(3, b3, L7 + M7)) {   /* (v2.9's tests, v2.7, v2.8) */
            memcpy(&l7, b3, L7); memcpy(&m7, b3 + L7, M7);
            g_lane_from_v3(&l7); g_midi_from_v3(&m7);
            memcpy(&mg, b3 + L7 + M7, 4);
            if (mg == MOD_MAGIC) memcpy(&fs_mod, b3 + L7 + M7, sizeof fs_mod);
            ok = l7.magic == FS_LANE_MAGIC;
        } else if (!blob_load(3, &l7, L7) && l7.magic == FS_LANE_MAGIC) { g_lane_from_v3(&l7); ok = 1; }   /* (v2.0 .. v2.6) */
        if (!ok || fs_lane.magic != FS_LANE_MAGIC) {
            fs_lane_v2_t ol;
            uint32_t i; fs_lane.magic = FS_LANE_MAGIC; for (i = 0; i < G_NT; i++) fs_lane.spd[i] = 1;
            fs_lane.eng[0] = fs_lane.eng[1] = 0; fs_lane.eng[2] = 1;
            if (!blob_load(3, &ol, sizeof ol) && ol.magic == FS_LANE_MAGIC) {   /* (v1.9's: 6 lanes) */
                for (i = 0; i < 6u; i++) fs_lane.spd[g_t7(i)] = ol.spd[i];
                fs_lane.eng[0] = ol.eng[0]; fs_lane.eng[1] = ol.eng[1];
            }
        }
        if (fs_midi.magic != FS_MIDI_MAGIC) { memset(&fs_midi, 0, sizeof fs_midi); fs_midi.magic = FS_MIDI_MAGIC; memcpy(fs_midi.note, FS_MIDI_DN, G_ND); }
    }
    fs_midi_check();
    if (!(fs_g.snd_ok >> 2 & 1u)) {              /* the FM lane, never given a sound: EINSTOF PIANO */
        uint32_t i;
        for (i = 0; i < NPRESET; i++) if (PRESET[i].eng == 1u) { lane_sound(2, i); break; }   /* (the first FM one: FM BELLS) */
    }
    { uint32_t i; for (i = 0; i < G_NT; i++) if (fs_lane.spd[i] >= G_NSPD) fs_lane.spd[i] = 1; }
    if (blob_load(5, &fs_stx, sizeof fs_stx) || fs_stx.magic != FS_ST_MAGIC) {   /* the step settings: blob 5 (v2.8's: widened) */
        if (!blob_load(5, &fs_stx, STX7_SIZE) && fs_stx.magic == FS_ST_MAGIC) g_stx_widen((uint8_t *)&fs_stx);
        else fs_stx_clear();
    }
    fs_stx_check();
    preset_refind();
    pat_bank_load();
}
/* (3.5.7) the scale and key the device actually plays in: a chord map's base scale and root, else the scale and key */
static const scale_t *eff_scale(void) { chordmap_t *m = cur_chordmap(); return m ? &SCALE[m->scale % NSCALE] : &SCALE[set.scale % NSCALE]; }
static uint32_t eff_root(void) { chordmap_t *m = cur_chordmap(); return m ? m->root : set.root; }
static const char *scale_name(void)   /* the scale's name, or a chord map's name (its base scale when unnamed) */
{
    chordmap_t *m = cur_chordmap();
    static char buf[NAME_N + 1];
    uint32_t k;
    if (!m) return SCALE[set.scale % NSCALE].name;
    if (m->name[0]) { for (k = 0; k < NAME_N && m->name[k]; k++) buf[k] = m->name[k]; buf[k] = 0; return buf; }
    return SCALE[m->scale % NSCALE].name;
}
static void set_apply(void)                      /* the settings into the sound */
{
    uint32_t k;
    const scale_t *es;
    uint32_t er;
    for (k = 0; k < P_NPARAM; k++) fs_p[k] = set.p[k];
    fs_eng = eng.live < FS_NENG ? eng.live : 0u;
    g_tempo_apply();   /* (3.4) the loaded pattern's own tempo, or the global one */
    midi_ch = set.ch;
    midi_och = fs_midi.och;
    fs_live_amp = (int32_t)(set.live * set.live) * 4 * 127 / 100;   /* (100 = unity, a square law) */
    es = eff_scale(); er = eff_root();   /* (3.5.7) a chord map: its base scale and root, else the scale and key */
    fs_dia_root = er;                      /* CHORD's IN KEY: the key and the scale */
    for (k = 0; k < es->n; k++) fs_dia_iv[k] = es->iv[k];
    fs_dia_n = es->n;
    gn_home_root = er; gn_home_mask = 0;   /* (v2.9) the Genie's HOME scale: this one */
    for (k = 0; k < es->n; k++) gn_home_mask |= 1u << es->iv[k];
    mod_apply();
}

/* ---- the keys */
static int32_t degree_note(int32_t d)            /* the 3DS app's degreeNote */
{
    const scale_t *s = eff_scale();   /* (3.5.7) a chord map: its base scale, else the scale */
    uint32_t r = eff_root();
    int32_t o = d / s->n, r2 = d % s->n;
    if (r2 < 0) { r2 += s->n; o--; }
    return 12 * ((int32_t)set.oct + 1) + (int32_t)r + s->iv[r2] + 12 * o;
}
/* key k (F3 .. G5) -> its white key's index (a black key: the white one left of it) */
static const uint8_t WHITE_OF[27] = {0, 0, 1, 1, 2, 2, 3, 4, 4, 5, 5, 6, 7, 7, 8, 8, 9, 9, 10, 11, 11, 12, 12, 13, 14, 14, 15};
static const int8_t BLACK_IDX[27] = {-1, 0, -1, 1, -1, 2, -1, -1, 3, -1, 4, -1, -1, 5, -1, 6, -1, 7, -1, -1, 8, -1, 9, -1, -1, 10, -1};
static int black_key(uint32_t k) { return (0x54Au >> ((53u + k) % 12u)) & 1u; }   /* key 0 = F3 */
static uint8_t key_notes[27][5], key_n[27];

/* ARP: the notes the keys hold, up, a 16th each (the keys don't sound themselves) */
static uint8_t arp_held[16], arp_n, arp_i, arp_note = 255;
static uint32_t arp_t;
static void arp_add(uint8_t n) { uint32_t i; for (i = 0; i < arp_n; i++) if (arp_held[i] == n) return; if (arp_n < 16u) arp_held[arp_n++] = n; }
static void arp_del(uint8_t n)
{
    uint32_t i, j;
    for (i = 0; i < arp_n; i++) if (arp_held[i] == n) { for (j = i + 1u; j < arp_n; j++) arp_held[j - 1u] = arp_held[j]; arp_n--; return; }
}
static void arp_stop(void) { if (arp_note < 128u) { key_note(0, arp_note, 0); arp_note = 255; } }
static void arp_poll(void)
{
    uint32_t step = 15000u / (set.bpm ? set.bpm : 88u), i, j;
    if (!set.arp || !arp_n) { arp_stop(); return; }
    if (arp_note < 128u && fm1_ms - arp_t < step) return;
    for (i = 1; i < arp_n; i++)                  /* low to high */
        for (j = i; j && arp_held[j - 1u] > arp_held[j]; j--) { uint8_t x = arp_held[j]; arp_held[j] = arp_held[j - 1u]; arp_held[j - 1u] = x; }
    arp_stop();
    arp_i = (uint8_t)((arp_i + 1u) % arp_n);
    arp_note = arp_held[arp_i];
    key_note(1, arp_note, 100);
    arp_t = fm1_ms;
}

static void key_down(uint32_t k)
{
    uint32_t j;
    key_n[k] = 0;
    if (cur_chordmap()) {   /* (3.5.8) a chord map: the whole keyboard is chords */
        int32_t d = WHITE_OF[k], c[5], i;
        chordmap_t *m = cur_chordmap();
        if (m->key_type[k] < FS_NCHORD) {   /* an assigned chord: the root in the key's octave + the type's notes, low root */
            int32_t anchor = degree_note(d);
            int32_t root = 12 * (anchor / 12) + m->key_root[k];
            uint32_t ty = m->key_type[k];
            c[0] = root - 12;
            for (i = 0; i < 4; i++) c[1 + i] = root + FS_CHORDS[ty][i];
        } else {   /* unassigned: the scale's chord on the key's degree, 1-3-5-7-9, low root */
            c[0] = degree_note(d) - 12; c[1] = degree_note(d + 2); c[2] = degree_note(d + 4);
            c[3] = degree_note(d + 6); c[4] = degree_note(d + 8);
        }
        for (i = 0; i < 5; i++) if (c[i] >= 0 && c[i] < 128) key_notes[k][key_n[k]++] = (uint8_t)c[i];
    } else if (set.mode) {                              /* CHROM */
        int32_t n = 53 + 12 * ((int32_t)set.oct - 3) + (int32_t)k;
        if (n >= 0 && n < 128) key_notes[k][key_n[k]++] = (uint8_t)n;
    } else if (!black_key(k)) {                  /* a white key: a degree */
        int32_t n = degree_note(WHITE_OF[k]);
        if (n >= 0 && n < 128) key_notes[k][key_n[k]++] = (uint8_t)n;
    } else {                                     /* a black key: the chord on the degree left of it, 1-3-5-7-9, low root */
        int32_t d = WHITE_OF[k], c[5], i;
        c[0] = degree_note(d) - 12; c[1] = degree_note(d + 2); c[2] = degree_note(d + 4);
        c[3] = degree_note(d + 6); c[4] = degree_note(d + 8);
        for (i = 0; i < 5; i++) if (c[i] >= 0 && c[i] < 128) key_notes[k][key_n[k]++] = (uint8_t)c[i];
    }
    for (j = 0; j < key_n[k]; j++) {
        if (set.arp) arp_add(key_notes[k][j]);
        else key_note(1, key_notes[k][j], 100);
    }
}
static void key_up(uint32_t k)
{
    uint32_t j;
    for (j = 0; j < key_n[k]; j++) {
        if (set.arp) arp_del(key_notes[k][j]);
        else key_note(0, key_notes[k][j], 0);
    }
    key_n[k] = 0;
}

/* (v2.9) the chord the keys hold, by name (three pitch classes or more): the lowest note the root, then its third,
 * fifth, seventh and ninth. -> 0: not a chord */
static int chord_name(char *s)
{
    uint32_t k, j, m = 0, lo = 128, r, n = 0;
    const char *q;
    for (k = 0; k < 27u; k++) for (j = 0; j < key_n[k]; j++) { m |= 1u << (key_notes[k][j] % 12u); if (key_notes[k][j] < lo) lo = key_notes[k][j]; }
    for (k = 0; k < 12u; k++) n += m >> k & 1u;
    if (n < 3u) return 0;
    r = lo % 12u;
    m = ((m >> r) | (m << (12u - r))) & 0xFFFu;  /* the intervals above the root */
#define H(i) (m >> (i) & 1u)
    {
        uint32_t maj = H(4), min = H(3) && !maj, b5 = H(6) && !H(7), s5 = H(8) && !H(7), b7 = H(10), M7 = H(11), d7 = H(9) && min && b5 && !b7;
        uint32_t nine = H(2) && (maj || min), b9 = H(1);
        if (maj && s5) q = M7 ? "MAJ7#5" : b7 ? "7#5" : "AUG";
        else if (maj) q = M7 ? (nine ? "MAJ9" : "MAJ7") : b7 ? (nine ? "9" : (b5 ? "7B5" : "7")) : nine ? (H(9) ? "6/9" : "ADD9") : (H(9) ? "6" : "");
        else if (min && b5) q = d7 ? "DIM7" : b7 ? "M7B5" : "DIM";
        else if (min) q = M7 ? "MMAJ7" : b7 ? (nine ? "M9" : "M7") : nine ? (H(9) ? "M6/9" : "MADD9") : (H(9) ? "M6" : "M");
        else if (H(5) && H(7)) q = b7 ? "7SUS4" : "SUS4";
        else if (H(5) && H(2)) q = b7 ? "9SUS4" : "SUS4";
        else if (H(2) && H(7)) q = b7 ? "7SUS2" : "SUS2";
        else return 0;
        s = put(put(s, NOTE_NAME[r]), q);
        if (b9) put(s, "B9");
    }
#undef H
    return 1;
}

/* ---- the screen: the name, the key and scale, the page, the scope / the groove */
#define C_BG    RGB(14, 16, 24)
#define C_CREAM RGB(240, 228, 200)
#define C_ACC   RGB(242, 140, 110)               /* the faded salmon */
#define C_TEAL  RGB(96, 196, 186)
#define C_FAINT RGB(110, 112, 128)
#define C_BAR   RGB(52, 56, 72)

static char *put(char *p, const char *a) { while (*a) *p++ = *a++; *p = 0; return p; }
static char *put_u(char *p, uint32_t v)
{
    char b[10];
    uint32_t n = 0;
    do { b[n++] = (char)('0' + v % 10u); v /= 10u; } while (v);
    while (n) *p++ = b[--n];
    *p = 0;
    return p;
}
static void strip_text(uint32_t y, uint32_t h, const felucca_font_t *f, const char *s, uint16_t c)   /* centred, on C_BG */
{
    cv_begin(240, h, C_BG);
    cv_text((240 - text_w(f, s)) / 2, 0, f, s, c);
    cv_blit(0, y);
}
static void draw_head(void)
{
    lcd_fill(0, 0, 240, 240, C_BG);              /* ((v2.9) no title on every page: the boot shows it) */
}
static uint32_t toast_t;                         /* a message over the name for a moment (SAVE, the kit) */
static char toast[32];
static void say(const char *a, const char *b) { put(put(toast, a), b); toast_t = fm1_ms ? fm1_ms : 1u; }
static const char *const G_TNAME[G_NT];          /* (the GROOVE page's, below) */
static uint32_t g_track;
/* ---- SCRAMBLE (GLO + EDIT): the current groove track's six, fresh values once.
 * The Redux screen: the word, each letter tilted its own way, over the whole
 * screen for a moment, in Faded Signal's colours. */
static uint32_t scramble_t;                      /* 0: not showing; else the ms it started */
static uint32_t scramble_seed;
static void scramble_track(void);                /* (below, once g_dirty is declared) */
static void draw_name(uint32_t page)
{
    char s[40];
    const char *n = is_user(set.preset) ? s : PRESET[set.preset].name;
    if (is_user(set.preset)) put_named(s, uname[set.preset - NPRESET], "USER ", set.preset - NPRESET + 1u);
    if (toast_t) n = toast;
    else if (page == PG_GROOVE && g_track >= M_HEX) {   /* HEX / CHORD: the sound the track plays */
        uint32_t h = g_track - M_HEX;
        char *p = put(s, G_TNAME[g_track]); p = put(p, "  ");
        if (fs_g.preset[h]) preset_name(p, fs_g.preset[h] - 1u); else put(p, fs_g.snd_ok >> h & 1u ? "RECORDED" : "MAIN SOUND");
        n = s;
    }
    else if (page == PG_GROOVE) { s[0] = (char)('A' + pat_cur); s[1] = 0; put(put(s + 1, "  "), g_kit_name(fs_g.kit)); n = s; }   /* the kit */
    else if (page == PG_GENIE) { put(put(s, "GENIE  "), G_TNAME[g_track]); n = s; }
    else if (page == PG_SONG) { put(s, "SONGS"); n = s; }
    strip_text(24, 34, text_w(&FONT_L, n) <= 236 ? &FONT_L : &FONT_S, n, toast_t ? C_ACC : page == PG_GROOVE ? C_TEAL : C_CREAM);
}
static void draw_info(void)
{
    char s[48], *p = s;
    p = put(p, NOTE_NAME[eff_root()]); p = put(p, " "); p = put(p, scale_name());   /* (3.5.7) a chord map: its name */
    p = put(p, "  OCT "); p = put_u(p, set.oct);
    p = put(p, set.mode ? "  CHROM" : "  SCALE");
    if (set.arp) p = put(p, "  ARP");
    if (drum_keys) p = put(p, "  DRUMS");
    strip_text(60, 18, &FONT_S, s, C_FAINT);
}
static void col(int32_t x, int32_t w, int32_t y, const char *name, const char *val, uint32_t v)   /* a knob's column */
{
    cv_text(x + (w - text_w(&FONT_S, name)) / 2, y, &FONT_S, name, C_FAINT);
    cv_text(x + (w - text_w(&FONT_S, val)) / 2, y + 20, &FONT_S, val, C_CREAM);
    cv_rect(x + 8, y + 44, w - 16, 6, C_BAR);
    cv_rect(x + 8, y + 44, (int32_t)(v * (uint32_t)(w - 16) / 127u), 6, C_TEAL);
}
static void page_title(uint32_t pg)
{
    uint32_t c;
    cv_text((240 - text_w(&FONT_S, PAGE_NAME[pg])) / 2, 0, &FONT_S, PAGE_NAME[pg], C_ACC);
    for (c = 0; c < NSOUNDPG; c++) cv_rect(96 + (int32_t)c * 10, 22, 6, 3, c == pg ? C_ACC : C_BAR);
}
static uint32_t batt_pct(uint32_t raw);           /* (3.7.2) below, beside HOME */
static void draw_page(uint32_t pg)
{
    uint32_t c;
    char s[24];
    cv_begin(240, 92, C_BG);
    page_title(pg);
    for (c = 0; c < 4u; c++) {
        const char *name = "";
        uint32_t v = 0;
        s[0] = 0;
        if (pg == PG_GLOBAL) {
            static const char *const G[4] = {"KEY", "TEMPO", "MIDI", "CPU"}, *const G2[4] = {"OUT", "THRU", "REC", "GLIDE"}, *const G3[4] = {"RATE", "BATT", "", ""};
            static const char *const NR_RATE[4] = {"1/4", "1/8", "1/16", "1/32"};
            name = glob_bank == 2u ? G3[c] : glob_bank ? G2[c] : G[c];
            if (glob_bank == 2u) {                    /* (3.4) the third set (SEL): NOTE REPEAT's rate */
                if (c == 0u) { put(s, nr_on ? NR_RATE[nr_rate] : "OFF"); v = nr_rate * 127u / 3u; }
                else if (c == 1u) { if (batt_raw16) put_u(s, batt_raw16 / 16u); else put(s, "--"); v = batt_pct(batt_raw16 / 16u) * 127u / 100u; }   /* (3.7.2) raw, for calibrating */
                else { s[0] = 0; v = 0; }
            } else if (glob_bank) {                    /* the second set (SEL): where the keys' notes go out, THRU */
                if (c == 0u) { if (fs_midi.och) put_u(s, fs_midi.och); else put(s, "AS IN"); v = fs_midi.och * 127u / 16u; }
                else if (c == 1u) { put(s, fs_midi.thru ? "ON" : "OFF"); v = fs_midi.thru ? 127u : 0u; }
                else if (c == 2u) { put(s, REC_FREE ? "FREE" : "QUANT"); v = REC_FREE ? 127u : 0u; }   /* (v2.9) */
                else if (c == 3u) { if (eng.glide) put_u(s, eng.glide); else put(s, "OFF"); v = eng.glide; }   /* (3.2) the keys' GLIDE */
                else continue;
            } else
            if (c == 0u) put(s, NOTE_NAME[set.root]), v = set.root * 127u / 11u;
            else if (c == 1u) put_u(s, set.bpm), v = (set.bpm - 40u) * 127u / 160u;
            else if (c == 2u) { if (set.ch) put_u(s, set.ch); else put(s, "OMNI"); v = set.ch * 127u / 16u; }
            else {                               /* the render's time, of the 5.8 ms a block has (device only) */
                uint32_t pct = render_pct > 100u ? 100u : render_pct;
#ifdef DINGHY_HOST
                put(s, "--");
#else
                put(put(put_u(s, pct), "%"), cpu1_ok ? " 2C" : " 1C");   /* (the second core: running or not) */
#endif
                v = pct * 127u / 100u;
            }
        } else if (pg == PG_LFO) {               /* (v2.9) RATE DEPTH DEST SHAPE */
            static const char *const L[4] = {"RATE", "DEPTH", "DEST", "SHAPE"};
            name = L[c];
            v = fs_mod.lfo[c];
            if (c == 0u) { uint32_t h = fs_lfo_hz_x100(); char *p = put_u(s, h / 100u); *p++ = '.'; *p++ = (char)('0' + h / 10u % 10u); *p++ = (char)('0' + h % 10u); put(p, "HZ"); }
            else if (c == 1u) put_u(s, v);
            else if (c == 2u) { put(s, LFO_DEST_NAME[v % LFO_NDEST]); v = v * 127u / (LFO_NDEST - 1u); }
            else { put(s, LFO_SHAPE_NAME[v % LFO_NSHAPE]); v = v * 127u / (LFO_NSHAPE - 1u); }
        } else if (pg == PG_SIDE) {              /* (v2.9) SOURCE TARGET AMOUNT RELEASE; SEL: ATTACK HOLD */
            static const char *const S0[4] = {"SOURCE", "TARGET", "AMOUNT", "RELEASE"}, *const S1[4] = {"ATTACK", "HOLD", "", ""};
            static const uint8_t I0[4] = {0, 1, 2, 5}, I1[4] = {3, 4, 0, 0};
            uint32_t ix = side_bank ? I1[c] : I0[c];
            if (side_bank && c >= 2u) continue;
            name = side_bank ? S1[c] : S0[c];
            v = fs_mod.sc[ix];
            if (ix == 0u) { put(s, SC_SRC_NAME[v % SC_NSRC]); v = v * 127u / (SC_NSRC - 1u); }
            else if (ix == 1u) { put(s, SC_TGT_NAME[v % SC_NTGT]); v = v * 127u / (SC_NTGT - 1u); }
            else if (ix == 2u) { if (v) put_u(s, v); else put(s, "OFF"); }
            else {                               /* the times, in ms (as sc_block works them out) */
                uint32_t ms = ix == 3u ? v * v * 50u / 16129u : ix == 4u ? v * v * 250u / 16129u : 10u + v * v * 1000u / 16129u;
                put(put_u(s, ms), "MS");
            }
        } else if (PAGE_P[pg][c] == -2) {        /* the engine */
            static const char *const EN[FS_NENG] = {"ANALOG", "FM", "DX", "FM3", "CHIP"};
            name = "ENGINE";
            put(s, EN[eng.live % FS_NENG]);
            v = eng.live * 127u / (FS_NENG - 1u);
        } else if (PAGE_P[pg][c] == P_WAVE && eng.live == 2u) {   /* DX: WAVE is the patch */
            name = "PATCH";
            v = set.p[P_WAVE];
            put_u(s, v * FS_DX_N / 128u + 1u);
        } else if (PAGE_P[pg][c] == P_WAVE && eng.live == 1u) {   /* FM: WAVE is the modulator's ratio */
            name = "RATIO";
            v = set.p[P_WAVE];
            put(s, FS_FM_RATIO_NAME[v * 12u / 128u]);
        } else if (PAGE_P[pg][c] == P_ENVAMT && eng.live) {   /* FM: ENV is the index */
            name = "FM AMT";
            v = set.p[P_ENVAMT];
            put_u(s, v);
        } else if (PAGE_P[pg][c] >= 0) {
            name = P_NAME[PAGE_P[pg][c]];
            v = set.p[PAGE_P[pg][c]];
            put_u(s, v);
        } else
            continue;
        col((int32_t)c * 60, 60, 34, name, s, v);
    }
    cv_blit(0, 84);
}
/* ---- (v2.9) HOME (TONE): the name big, the four knobs as arcs, the key below */
static uint32_t rec_arm;                         /* (SEQ REC's, below) */
static void tone_knob(uint32_t c, const char **name, char *s, uint32_t *v)
{
    const int32_t p = PAGE_P[PG_TONE][c];
    *v = set.p[p];
    *name = P_NAME[p];
    if (p == P_WAVE && eng.live == 2u) { *name = "PATCH"; put_u(s, *v * FS_DX_N / 128u + 1u); }
    else if (p == P_WAVE && eng.live == 1u) { *name = "RATIO"; put(s, FS_FM_RATIO_NAME[*v * 12u / 128u]); }
    else put_u(s, *v);
}
static void home_arc(int32_t cx, int32_t cy, int32_t r, uint32_t v)   /* 270 degrees, lower left round to lower right */
{
    const uint32_t N = 54u, lit = v * N / 127u;
    uint32_t i;
    for (i = 0; i <= N; i++) {
        uint32_t ph = 0x60000000u + (uint32_t)(((uint64_t)0xC0000000u * i) / N);   /* 135 .. 405 degrees */
        int32_t x = cx + ((r * fs_sin(ph + 0x40000000u)) >> 15), y = cy + ((r * fs_sin(ph)) >> 15);
        cv_rect(x - 1, y - 1, 3, 3, i <= lit && v ? C_TEAL : C_BAR);
    }
}
/* (3.7.2) the battery. Not calibrated yet: GLOBAL's third set (SEL) shows the raw reading (BATT); read it on a
 * full battery and a nearly flat one and put the two here. Until then: a 1:2 divider on a 3.3 V reference
 * (4.2 V ~ 651, 3.3 V ~ 512). Over BATT_CHG: on the charger (USB lifts PB1 past a full cell) */
#ifndef BATT_FULL
#define BATT_FULL 651u
#endif
#ifndef BATT_EMPTY
#define BATT_EMPTY 512u
#endif
#ifndef BATT_CHG
#define BATT_CHG (BATT_FULL + 20u)
#endif
static uint32_t batt_pct(uint32_t raw)            /* a Li-ion cell's curve, 3.3 .. 4.2 V, in 1/1000 of the span */
{
    static const uint16_t X[7] = {0, 333, 444, 555, 666, 777, 1000}, Y[7] = {0, 10, 40, 65, 80, 90, 100};
    uint32_t f, i;
    if (raw <= BATT_EMPTY) return 0;
    if (raw >= BATT_FULL) return 100;
    f = (raw - BATT_EMPTY) * 1000u / (BATT_FULL - BATT_EMPTY);
    for (i = 1; f > X[i]; i++) {}
    return Y[i - 1] + (Y[i] - Y[i - 1]) * (f - X[i - 1]) / (X[i] - X[i - 1]);
}
/* 0: none (no reading yet); 1..5: 0..4 bars, plus 8 on the charger */
static uint32_t batt_state(void)
{
    uint32_t raw = batt_raw16 / 16u, pct;
    if (!raw) return 0;
    if (raw >= BATT_CHG) return 5u | 8u;
    pct = batt_pct(raw);
    return 1u + (pct >= 75u ? 4u : pct >= 50u ? 3u : pct >= 25u ? 2u : pct >= 8u ? 1u : 0u);
}
static uint32_t batt_x(void) { return 206u; }   /* the icon's left edge, top right of HOME */
static void draw_batt(uint32_t st, uint32_t blink_on)   /* (the HOME canvas: 20 x 9 body, the nub, 4 bars) */
{
    const int32_t x = (int32_t)batt_x(), y = 6;
    uint32_t bars = (st & 7u) - 1u, k;
    uint16_t c = (st & 8u) ? C_TEAL : bars <= 1u ? C_ACC : C_FAINT;
    if (!st) return;
    if (!(st & 8u) && bars == 0u && !blink_on) return;   /* nearly flat: it blinks */
    cv_rect(x, y, 20, 1, c); cv_rect(x, y + 8, 20, 1, c);
    cv_rect(x, y, 1, 9, c); cv_rect(x + 19, y, 1, 9, c);
    cv_rect(x + 20, y + 2, 2, 5, c);
    for (k = 0; k < bars && k < 4u; k++) cv_rect(x + 2 + (int32_t)k * 4, y + 2, 3, 5, c);
}
static uint32_t batt_blink(void) { return (fm1_ms / 500u) & 1u; }

static void draw_home(void)
{
    static const char *const EN[FS_NENG] = {"ANALOG", "FM", "DX", "FM3", "CHIP"};
    char s[48], nm[40], *p;
    const char *n = nm;
    uint32_t c, v;
    /* the top: the sound's place and engine, the transport; then the name, one line or two */
    cv_begin(240, 96, C_BG);
    if (is_user(set.preset)) p = put_u(put(s, "USER "), set.preset - NPRESET + 1u);
    else p = put_u(put(put_u(s, set.preset + 1u), " / "), NPRESET);
    put(put(p, "  "), EN[eng.live % FS_NENG]);
    cv_text(10, 4, &FONT_S, s, C_FAINT);
    if (rec_arm || fs_play) {
        const char *t = rec_arm ? "REC" : "PLAY";
        cv_text((batt_state() ? (int32_t)batt_x() - 6 : 230) - text_w(&FONT_S, t), 4, &FONT_S, t, rec_arm ? C_ACC : C_TEAL);
    }
    draw_batt(batt_state(), batt_blink());        /* (3.7.2) */
    if (toast_t) n = toast; else preset_name(nm, set.preset);
    if (text_w(&FONT_L, n) <= 220) cv_text(10, 40, &FONT_L, n, toast_t ? C_ACC : C_CREAM);
    else {                                       /* two lines: the last space the first line fits up to */
        char a[40];
        uint32_t k, cut = 0;
        for (k = 0; n[k] && k < 39u; k++) {
            a[k] = 0;                            /* a: the name up to this space */
            if (n[k] == ' ' && k && text_w(&FONT_L, a) <= 220) cut = k;
            a[k] = n[k];
        }
        if (cut) {
            a[cut] = 0;
            cv_text(10, 26, &FONT_L, a, toast_t ? C_ACC : C_CREAM);
            n += cut + 1u;
        }
        cv_text(10, cut ? 58 : 40, text_w(&FONT_L, n) <= 220 ? &FONT_L : &FONT_S, n, toast_t ? C_ACC : C_CREAM);
    }
    cv_rect(10, 94, 220, 1, C_BAR);
    cv_blit(0, 0);
    /* the knobs */
    cv_begin(240, 96, C_BG);
    for (c = 0; c < 4u; c++) {
        const char *kn;
        int32_t cx = 30 + (int32_t)c * 60;
        s[0] = 0;
        tone_knob(c, &kn, s, &v);
        home_arc(cx, 40, 22, v);
        cv_text(cx - text_w(&FONT_S, s) / 2, 32, &FONT_S, s, C_CREAM);
        cv_text(cx - text_w(&FONT_S, kn) / 2, 70, &FONT_S, kn, C_FAINT);
    }
    cv_blit(0, 96);
    /* the key, the scale, the octave, the tempo */
    cv_begin(240, 48, C_BG);
    for (c = 0; c < 3u; c++) {                   /* roomy; then tight; then without the tempo */
        const char *g = c ? " " : "  ";
        p = put(s, NOTE_NAME[eff_root()]); p = put(p, " "); p = put(p, scale_name());   /* (3.5.7) a chord map: its name */
        p = put_u(put(put(p, g), "OCT "), set.oct);
        if (c < 2u) { p = put_u(put(p, g), set.bpm); p = put(p, " BPM"); }
        if (set.mode) p = put(put(p, g), "CHROM");
        if (set.arp) p = put(put(p, g), "ARP");
        if (drum_keys) p = put(put(p, g), "DRUMS");
        if (text_w(&FONT_S, s) <= 236) break;
    }
    cv_text((240 - text_w(&FONT_S, s)) / 2, 18, &FONT_S, s, C_FAINT);
    cv_blit(0, 192);
}
static void draw_scope(uint32_t run, int32_t step)
{
    uint32_t i, w = fs_scope_w, n = g_len();
    int32_t prev = 0;
    cv_begin(240, 60, C_BG);
    for (i = 0; i < 16u && run; i++)             /* the groove's steps (this page of them) */
        cv_rect(8 + (int32_t)i * 14, 54, 10, 4, step >= 0 && (uint32_t)step % G_PS == i ? C_ACC : C_BAR);
    (void)n;
    for (i = 0; i < 232u; i++) {                 /* the last ~21 ms, the scope */
        int32_t y = 26 - (fs_scope[(w - 232u + i) % FS_SCOPE_N] * 24) / 32768;
        if (y < 2) y = 2; if (y > 50) y = 50;
        if (i) cv_line(4 + (int32_t)i - 1, prev, 4 + (int32_t)i, y, C_TEAL);
        prev = y;
    }
    cv_blit(0, 178);
}

/* ---- SEQ REC (the 3DS app's): notes struck within 80 ms are one take; let go, a note goes to HEX, two or more to
 * CHORD as the chord played, on the step heard, as long as they were held. The track keeps the sound it was recorded
 * with (fs_g.snd): the keys' sound may change after, and HEX and CHORD may each have their own */
#define JOIN_MS 80u
static uint32_t rec_arm, g_dirty;
static void scramble_track(void)                 /* the current groove track's six, fresh values once */
{
    uint32_t k;
    scramble_seed ^= fm1_ms * 2654435761u ^ (uint32_t)(fs_gstep + 1) ^ (g_track + 1u) * 0x9E3779B1u;
    if (!scramble_seed) scramble_seed = 0x9E3779B1u;
    for (k = 0; k < G_NPARAM; k++) {
        uint32_t lo = k == G_VOL ? 80u : 0u;   /* (the level stays audible) */
        fs_g.prm[g_track][k] = (uint8_t)gn_range(&scramble_seed, lo, 127u);
    }
    scramble_t = fm1_ms ? fm1_ms : 1u;
    g_dirty = 1;
}
static struct { uint32_t open, t0, n, held, early, q, qf; int32_t step; uint8_t note[G_CHORD_MAX]; } take;
static void take_commit(void)
{
    uint32_t n = take.n, i, j, len, t, ms, h;
    int32_t s;
    if (!n || !take.step) return;                /* (take.step: 1 = a take with a time) */
    for (i = 1; i < n; i++)                      /* low to high */
        for (j = i; j && take.note[j - 1u] > take.note[j]; j--) {
            uint8_t x = take.note[j]; take.note[j] = take.note[j - 1u]; take.note[j - 1u] = x;
        }
    t = n == 1u ? (g_track == M_FM ? M_FM : M_HEX) : M_CHORD;   /* (one note: the FM lane when it's the one selected) */
    h = t - M_HEX;
    {                                            /* the step heard, in the lane's own steps (its speed) */
        uint32_t d = g_div(t), st = take.q / d, pos = ((take.q % d) * 1024u + take.qf) / d;
        take.early = pos >= 512u;                /* nearer the lane's next step than this one */
        s = (int32_t)((st + take.early) % g_llen(t));
        if (REC_FREE) fs_stx.nud[t][s] = rec_nudge(pos);   /* (v2.9) FREE: as played, on NUDGE's 24ths */
        ms = fm1_ms - take.t0;                  /* how long it was held, in the lane's steps (a 32nd: 7500 / bpm ms) */
        len = (ms * fs_bpm + 3750u * d) / (7500u * d);
    }
    len = len < 1u ? 1u : len > g_len() ? g_len() : len;
    fs_g.note[h][s] = take.note[0];
    fs_g.len[h][s] = (uint8_t)len;
    if (t == M_CHORD) {
        fs_g.nv[s] = (uint8_t)n;
        for (i = 0; i < n; i++) fs_g.iv[s][i] = (int8_t)(take.note[i] - take.note[0]);
    }
    for (i = 0; i < P_NPARAM; i++) fs_g.snd[h][i] = set.p[i];   /* the sound it was played with */
    fs_g.snd_ok |= (uint8_t)(1u << h);
    fs_g.preset[h] = (uint8_t)(set.preset + 1u);   /* (the preset it was played with) */
    fs_lane.eng[h] = eng.live;                  /* (and its engine) */
    g_set(t, (uint32_t)s, 1);
    if (take.early) fs_skip[t] = (int8_t)s;      /* the step is still to come: it sounded already, live */
    g_dirty = 1;
}
/* (v2.9) EDIT held on TONE: the keys play the kit, white keys the six drums over and over; with REC armed and
 * playing, a hit goes on the drum's step heard (the nearer one) */
/* (3.4) NOTE REPEAT: a held drum key re-struck at the rate. While the groove
 * runs it rides the pattern's own 32nd count (so rolls land on the grid);
 * stopped, it free-runs on the tempo, so a held key rolls either way. */
static void nr_poll(uint32_t keys, uint32_t page)
{
    static const uint32_t NR_DIV[4] = {8u, 4u, 2u, 1u};   /* 1/4, 1/8, 1/16, 1/32: 32nds a repeat */
    uint32_t div, q, k;
    if (!nr_on) return;
    div = NR_DIV[nr_rate];
    if (fs_play && fs_gq >= 0) {
        q = (uint32_t)fs_gq;
        if (q % div != 0u || (int32_t)q == nr_gq) return;
        nr_gq = (int32_t)q; nr_t = fm1_ms;
    } else {
        uint32_t step_ms = 7500u / (fs_bpm < 40u ? 40u : fs_bpm);   /* a 32nd, in ms */
        if (fm1_ms - nr_t < step_ms * div) return;
        nr_t = fm1_ms;
    }
    if (page == PG_GROOVE || !drum_keys) return;
    for (k = 0; k < 27u; k++)
        if ((keys >> k & 1u) && !black_key(k)) fs_drum_live |= (uint8_t)(1u << (WHITE_OF[k] % G_ND));
}
static void drum_key(uint32_t k)
{
    uint32_t t;
    if (black_key(k)) return;
    t = WHITE_OF[k] % G_ND;
    fs_drum_live |= (uint8_t)(1u << t);
    if (rec_arm && fs_play && fs_gq >= 0) {
        uint32_t d = g_div(t), q = (uint32_t)fs_gq, st = q / d, pos = ((q % d) * 1024u + fs_qfrac) / d, early = pos >= 512u;
        uint32_t s = (st + early) % g_llen(t);
        g_set(t, s, 1);
        if (REC_FREE) fs_stx.nud[t][s] = rec_nudge(pos);
        if (early) fs_skip[t] = (int8_t)s;      /* (heard already: not again when the step comes) */
        g_dirty = 1;
    }
}
static void rec_on(uint32_t note)
{
    if (!rec_arm || !fs_play || fs_gq < 0) return;
    if (take.open && fm1_ms - take.t0 > JOIN_MS) return;   /* (a late note of a take: it sounds, unrecorded) */
    if (!take.open) {
        take.open = 1; take.t0 = fm1_ms; take.n = take.held = 0;
        take.q = (uint32_t)fs_gq; take.qf = fs_qfrac;   /* when: the lane's step is worked out at the end */
        take.step = 1;
    }
    if (take.n < G_CHORD_MAX) take.note[take.n++] = (uint8_t)note;
    take.held++;
}
static void rec_off(uint32_t note)
{
    (void)note;
    if (!take.open) return;
    if (take.held) take.held--;
    if (!take.held) { take_commit(); take.open = 0; }
}

/* ---- the GROOVE page: the six tracks' steps (a page of 16), the playhead, the track's four (or the held step's) */
static const char *const G_TNAME[G_NT] = {"KCK", "SNR", "MTL", "PRC", "DR5", "DR6", "HEX", "CHD", "FM"};
static const char *const G_PNAME[6][4] = {{"PITCH", "DECAY", "COLOR", "SHAPE"}, {"VOL", "PAN", "PAGES", "TEMPO"}, {"CHANCE", "VELO", "NUDGE", "RATCH"},
                                          {"SPEED", "LENGTH", "WARP", "MIDI"}, {"PATTERN", "CHAIN", "REPEAT", ""}, {"PLEN", "", "", ""}};   /* (3.4) bank 5: the page's length in steps */
static uint32_t g_track = M_KICK, g_bank, g_view;
static int32_t g_held = -1;                      /* a step key held: its p-locks on the knobs (HEX / CHORD: note, length) */
static uint32_t g_was_on, g_turned;
static uint32_t save_down, save_t;             /* SAVE pressed: a tap saves, held 0.6 s opens SONGS */
static uint32_t arp_hold, arp_hold_t;           /* ARP pressed on the GROOVE page: clears the track if held 0.7 s */              /* ... it was on when pressed; a knob turned while it was held */
static void note_name(char *s, uint32_t n) { put_u(put(s, NOTE_NAME[n % 12u]), n / 12u - 1u); }

/* (v2.9) nine rows of 13 from y 60 (the key's line gives its room on GROOVE), in two strips (the canvas holds 96) */
#define GR_Y0 60
static void draw_grows(uint32_t t0, uint32_t t1, int32_t ps)
{
    uint32_t t, s;
    cv_begin(240, (t1 - t0) * 13u, C_BG);
    for (t = t0; t < t1; t++) {
        int32_t y = 1 + (int32_t)(t - t0) * 13;
        uint32_t muted = fs_g.mute >> t & 1u;
        cv_text(2, y - 1, &FONT_S, G_TNAME[t], t == g_track ? C_ACC : muted ? C_BAR : C_FAINT);
        if (fs_lane.spd[t] != 1u) cv_rect(31, y + (fs_lane.spd[t] ? 8 : 1), 3, 3, C_ACC);   /* not 1X: a dot (low: slower) */
        for (s = 0; s < G_PS; s++) {   /* (3.4) the page's 16 boxes; past the track's page length they are darkened */
            uint32_t st = g_view * g_plen(t) + s, on = s < g_plen(t) ? g_on(t, st) : 0;
            uint16_t c = on ? (muted ? C_FAINT : t == g_track ? C_ACC : C_TEAL) : s < g_plen(t) ? C_BAR : RGB(20, 22, 30);
            if (ps >= 0 && s < g_plen(t) && (int32_t)st == fs_tstep[t]) c = on ? C_CREAM : C_FAINT;   /* (each lane: its own playhead) */
            if (s < g_plen(t) && st >= g_llen(t)) c = on ? C_FAINT : RGB(28, 30, 40);   /* (past the lane's end) */
            cv_rect(36 + (int32_t)s * 13, y, 11, 11, c);
            if (on && g_locked(t, st)) cv_rect(36 + (int32_t)s * 13 + 4, y + 4, 3, 4, C_BG);   /* a p-lock: a dot */
            if (s < g_plen(t) && (int32_t)st == g_held && t == g_track) cv_rect(36 + (int32_t)s * 13, y + 9, 11, 2, C_CREAM);   /* held */
        }
    }
    cv_blit(0, (uint32_t)(GR_Y0 + (int32_t)t0 * 13));
}
static void draw_groove(int32_t ps)
{
    draw_grows(0, 5, ps);
    draw_grows(5, G_NT, ps);
}
static void draw_gparams(void)
{
    uint32_t c, v, p;
    char s[16];
    cv_begin(240, 60, C_BG);
    for (p = 0; p < 4u; p++) {                   /* the 4 pages: the one shown bright, the pattern's dim, the rest off */
        uint16_t pc = p == g_view ? C_ACC : p < fs_g.pages ? C_FAINT : C_BAR;
        cv_rect(84 + (int32_t)p * 18, 0, 14, 4, pc);
    }
    for (c = 0; c < 4u; c++) {
        const char *name = G_PNAME[g_bank][c];
        s[0] = 0;
        if (g_held >= 0 && g_bank == 0u) {       /* the held step: its p-locks (HEX / CHORD: note, length first) */
            uint32_t hs = (uint32_t)g_held;
            if (g_track >= M_HEX && c < 2u) {
                name = c ? "LENGTH" : "NOTE";
                if (c == 0u) { v = (uint32_t)fs_step_note(g_track, hs); note_name(s, v); }
                else { v = fs_step_len(g_track, hs); put_u(s, v); v = v * 127u / G_NS; }
            } else {
                uint8_t p[G_NPARAM];
                g_params(g_track, hs, p);
                v = p[c];
                put_u(s, v);
                if (fs_lk[g_track][hs][c]) {      /* locked: the column's name in the accent */
                    cv_text((int32_t)c * 60 + (60 - text_w(&FONT_S, name)) / 2, 6, &FONT_S, name, C_ACC);
                    name = "";
                }
            }
        } else if (g_bank == 0u) {
            v = fs_g.prm[g_track][c];
            if (c == 0u && g_track >= M_HEX) note_name(s, v); else put_u(s, v);
        } else if (g_bank == 2u) {               /* the held step's CHANCE VELO NUDGE RATCH */
            if (g_held < 0 && c) { put(s, "-"); v = 0; }
            else {
                uint32_t hs = g_held < 0 ? 0u : (uint32_t)g_held, x;
                if (c == 0u) { x = g_held < 0 || !fs_stx.cha[g_track][hs] ? fs_stx.lcha[g_track] : fs_stx.cha[g_track][hs];
                    if (g_held >= 0 && fs_stx.cha[g_track][hs]) { cv_text((int32_t)c * 60 + (60 - text_w(&FONT_S, name)) / 2, 6, &FONT_S, name, C_ACC); name = ""; } if (!x) put(s, "100%"); else if (x < 100u) put(put_u(s, x), "%"); else { uint32_t a, b; g_cha_ab(x, &a, &b); put_u(put(put_u(s, a), ":"), b); } v = (x == 0u ? 0u : x < 100u ? 100u - x : x) * 127u / (G_NCHA - 1u); }
                else if (c == 1u) { x = fs_stx.vel[g_track][hs]; if (x) put_u(s, x); else put(s, "FULL"); v = x ? x : 127u; }
                else if (c == 2u) { int32_t nd = fs_stx.nud[g_track][hs]; if (nd < 0) { s[0] = '-'; put_u(s + 1, (uint32_t)-nd); } else if (nd) { s[0] = '+'; put_u(s + 1, (uint32_t)nd); } else put(s, "0"); v = (uint32_t)(nd + 11) * 127u / 22u; }
                else { x = fs_stx.rat[g_track][hs]; put_u(s, x < 2u ? 1u : x); v = (x < 2u ? 1u : x) * 127u / 4u; }
            }
        } else if (g_bank == 4u) {               /* the patterns */
            static const char *const CH[NPAT] = {"OFF", "A-B", "A-C", "A-D"};
            if (c == 0u) { s[0] = (char)('A' + pat_cur); s[1] = 0; if (pat_next >= 0) { s[1] = '>'; s[2] = (char)('A' + pat_next); s[3] = 0; } v = pat_cur * 127u / (NPAT - 1u); }
            else if (c == 1u) { put(s, CH[pat_chain]); v = pat_chain * 127u / (NPAT - 1u); }
            else if (c == 2u) { put(put_u(s, pat_rep), "X"); v = pat_rep * 127u / 8u; }
            else if (c == 3u && g_track >= M_HEX) { name = "GLIDE"; if (fs_g.glide[g_track - M_HEX]) put_u(s, fs_g.glide[g_track - M_HEX]); else put(s, "OFF"); v = fs_g.glide[g_track - M_HEX]; }
            else if (c == 3u) { name = "NOTE"; put_u(s, fs_midi.note[g_track]); v = fs_midi.note[g_track]; }
            else continue;
        } else if (g_bank == 3u && c == 1u) {    /* (v2.9) the lane's own length, in its steps */
            if (fs_g.llen[g_track]) put_u(s, fs_g.llen[g_track]); else put(put_u(s, g_len()), " PAT");
            v = g_llen(g_track) * 127u / G_NS;
        } else if (g_bank == 3u && c == 2u) {    /* (3.2) WARP */
            put(s, fs_g.warp[g_track] ? "ON" : "OFF"); v = fs_g.warp[g_track] ? 127u : 0u;
        } else if (g_bank == 3u && c == 3u) {    /* the track's MIDI out: its channel */
            if (fs_midi.ch[g_track]) put_u(s, fs_midi.ch[g_track]); else put(s, "OFF"); v = fs_midi.ch[g_track] * 127u / 16u;
        } else if (g_bank == 3u) {               /* the lane's speed */
            put(s, G_SPD_NAME[fs_lane.spd[g_track]]); v = (G_NSPD - 1u - fs_lane.spd[g_track]) * 127u / (G_NSPD - 1u);
        } else if (g_bank == 5u) {               /* (3.4) the current track's page length in steps (the other knobs: nothing) */
            if (c != 0u) continue;
            put_u(s, g_plen(g_track)); v = g_plen(g_track) * 127u / G_PS;
        } else if (c < 2u && g_held >= 0) {     /* the held step's VOL / PAN */
            uint8_t p[G_NPARAM];
            g_params(g_track, (uint32_t)g_held, p);
            v = p[G_VOL + c]; put_u(s, v);
            if (fs_lk[g_track][g_held][G_VOL + c]) {
                cv_text((int32_t)c * 60 + (60 - text_w(&FONT_S, name)) / 2, 6, &FONT_S, name, C_ACC);
                name = "";
            }
        } else if (c < 2u) { v = fs_g.prm[g_track][G_VOL + c]; put_u(s, v); }
        else if (c == 2u) { put_u(s, fs_g.pages); v = fs_g.pages * 127u / 4u; }
        else { uint32_t tp = fs_g.bpm ? fs_g.bpm : set.bpm; if (!fs_g.bpm) put(put_u(s, tp), "g"); else put_u(s, tp); v = (tp - 40u) * 127u / 160u; }   /* (3.4) the pattern's tempo, or the global one (g) */
        col((int32_t)c * 60, 60, 6, name, s, v);
    }
    cv_blit(0, 178);
}

/* ---- the GENIE page (GLO on the GROOVE page): the 3DS app's Sequence Genie rows. SELECT a row, any knob its value,
 * ALGORITHM the track; SAVE generates, OCT- undoes, OCT+ cancels a queued one, GLO back. Opens on the lamp. */
static uint32_t gn_focus, gn_intro, gn_intro_t, gn_res_t;
static int32_t gn_was = -1;                      /* the playhead last pass (a queued Genie waits for step 1) */
static int gn_res;
static void gn_value(uint32_t row, char *s)
{
    static const char *const TIMING[3] = {"NOW", "PAGE", "PATTERN"}, *const ONOFF[2] = {"OFF", "ON"},
        *const TARGET[3] = {"BOTH", "RHYTHM", "NOTES"};
    s[0] = 0;
    switch (row) {
    case 0:  if (gn_queue_track >= 0) put(s, "QUEUED"); break;
    case 1:  put(s, TIMING[gn.timing]); break;
    case 2:  if (gn.config.scale == GN_HOME) put(put(s, "HOME "), scale_name()); else put(s, GN_SCALE_NAME[gn.config.scale]); break;
    case 3:  if (gn.config.scale == GN_HOME) put(put(s, NOTE_NAME[eff_root()]), " (HOME)"); else put(s, NOTE_NAME[gn.config.root]); break;
    case 4:  note_name(s, gn.config.note_min); break;
    case 5:  note_name(s, gn.config.note_max); break;
    case 6:  put(put_u(s, gn.config.density), "%"); break;
    case 7:  put(s, ONOFF[gn.random_velocity]); break;
    case 8:  put_u(s, gn.velocity_min); break;
    case 9:  put_u(s, gn.velocity_max); break;
    case 10: put(s, ONOFF[gn.random_decay]); break;
    case 11: put_u(s, gn.decay_min); break;
    case 12: put_u(s, gn.decay_max); break;
    case 13: put(s, ONOFF[gn.random_pan]); break;
    case 14: put_u(s, gn.pan_min); break;
    case 15: put_u(s, gn.pan_max); break;
    case 16: put(s, TARGET[gn.target]); break;
    case 17: put(put_u(s, gn.mutation), "%"); break;
    case 18: put(s, gn.rhythm ? "EUCLID" : "RANDOM"); break;
    case 19: put_u(s, gn.hits); break;
    case 20: put_u(s, gn.rotation); break;
    case 0 + 21: put(s, "OCT-"); break;
    case 0 + 22: put(s, "OCT+"); break;
    default: break;
    }
    if (row == 0u && !s[0]) put(s, "SAVE");
}
#define GN_VIS 7u                                /* rows on the screen */
static void draw_genie(void)
{
    uint32_t i, first = gn_focus < 3u ? 0u : gn_focus - 3u;
    char v[24];
    if (first > GENIE_ROWS - GN_VIS) first = GENIE_ROWS - GN_VIS;
    for (i = 0; i < GN_VIS; i++) {
        uint32_t row = first + i, f = row == gn_focus, act = row == 0u || row >= 21u;
        cv_begin(240, 18, f ? C_BAR : C_BG);
        cv_text(10, 0, &FONT_S, GN_LABEL[row], f ? C_ACC : act ? C_TEAL : C_FAINT);
        gn_value(row, v);
        cv_text(230 - (int32_t)text_w(&FONT_S, v), 0, &FONT_S, v, act ? C_FAINT : C_CREAM);
        cv_blit(0, 82u + i * 19u);
    }
    cv_begin(240, 22, C_BG);                     /* the scroll position, and the last result */
    for (i = 0; i < GENIE_ROWS; i++) cv_rect(8 + (int32_t)i * 10, 0, 6, 3, i == gn_focus ? C_ACC : C_BAR);
    if (gn_res) { const char *r = gn_result_text(gn_res); cv_text((240 - text_w(&FONT_S, r)) / 2, 5, &FONT_S, r, C_ACC); }
    else cv_text((240 - text_w(&FONT_S, "SAVE GO  OCT- UNDO  GLO BACK")) / 2, 5, &FONT_S, "SAVE GO  OCT- UNDO  GLO BACK", C_FAINT);
    cv_blit(0, 216);
}
/* the intro, as A.V.'s Sequence Genie opens: sparkles, the lamp, the name, a row of steps (in Faded Signal's colours) */
static void gn_plus(int32_t x, int32_t y, uint32_t r, uint16_t c)
{
    lcd_fill((uint32_t)(x - (int32_t)r), (uint32_t)y, 2u * r + 1u, 1, c);
    lcd_fill((uint32_t)x, (uint32_t)(y - (int32_t)r), 1, 2u * r + 1u, c);
    lcd_fill((uint32_t)(x - 1), (uint32_t)y, 3, 1, c); lcd_fill((uint32_t)x, (uint32_t)(y - 1), 1, 3, c);
}
static void draw_genie_intro(void)
{
    /* (v2.9) the whole screen: the name at the top, a row of steps, and the smoke from the lamp's spout rising into it.
     * '#' the lamp, '+' its shine, '=' its band */
    static const char *const LAMP[] = {
        "...............##.......................",
        "..............####......................",
        "...............##.......................",
        "............########....................",
        "..........############..................",
        "........################...............#",
        "..####.##################.............##",
        ".##..####++###############...........##.",
        ".#...###++#################.........###.",
        ".#...###+###################......####..",
        ".##..##############################.....",
        "..################################......",
        "......###=====================###.......",
        ".......########################.........",
        ".........####################...........",
        "...........################.............",
        ".............############...............",
        "..............##########................",
        "............##############..............",
        "..........##################............",
    };
    const uint32_t LX = 54u, LY = 156u, SC = 3u;   /* the lamp: 40 x 20 at 3x, its spout's tip at the right */
    uint32_t x, y, i;
    lcd_fill(0, 0, 240, 240, C_BG);
    cv_begin(240, 70, C_BG);                     /* the name */
    cv_text((240 - text_w(&FONT_S, "SEQUENCE")) / 2, 8, &FONT_S, "SEQUENCE", C_TEAL);
    cv_text((240 - text_w(&FONT_L, "GENIE")) / 2, 28, &FONT_L, "GENIE", C_CREAM);
    cv_blit(0, 6);
    for (i = 0; i < 16u; i++) {                  /* the steps the smoke becomes: a beat, then three */
        uint32_t px = 34u + i * 11u;
        if (i % 4u == 0u) lcd_fill(px, 92, 7, 7, C_TEAL); else lcd_fill(px + 2u, 94, 3, 3, C_FAINT);
    }
    for (i = 0; i < 26u; i++) {                  /* the smoke: from the spout, curling up to the last step */
        int32_t sx = (int32_t)(LX + 39u * SC) + 2 - (int32_t)i + ((10 * fs_sin(i * 0x0B000000u)) >> 15);
        int32_t sy = (int32_t)(LY + 5u * SC) - 2 - (int32_t)i * 2 - (int32_t)(i * i) / 13;
        uint32_t r = i < 8u ? 2u : i < 18u ? 3u : 4u;
        if (sy < 104) break;
        lcd_fill((uint32_t)sx, (uint32_t)sy, r, r, i > 16u ? C_TEAL : C_FAINT);
    }
    gn_plus(24, 128, 3, C_CREAM); gn_plus(46, 150, 2, C_CREAM); gn_plus(210, 136, 2, C_CREAM);   /* sparkles */
    gn_plus(28, 210, 2, C_TEAL); gn_plus(214, 196, 3, C_CREAM);
    for (y = 0; y < sizeof LAMP / sizeof LAMP[0]; y++)
        for (x = 0; LAMP[y][x]; x++) {
            char ch = LAMP[y][x];
            if (ch != '.') lcd_fill(LX + x * SC, LY + y * SC, SC, SC, ch == '+' ? C_CREAM : ch == '=' ? C_TEAL : C_ACC);
        }
}

/* ---- SCRAMBLE: the word over the whole screen, each letter tilted its own way.
 * (the Redux screen, in Faded Signal's colours: cream / salmon / teal on the dark navy) */
static void cv_glyph_tilt(int32_t cx, int32_t cy, const felucca_font_t *f, char ch, int32_t deg, uint16_t c)
{
    uint16_t ramp[16];
    uint32_t r = c >> 11, g = (c >> 5) & 63u, b = c & 31u, a;
    uint32_t gi = glyph(f, (uint8_t)ch), gx, gy, w, bpr;
    const uint8_t *gd;
    int32_t sin15, cos15;
    uint32_t ph = (uint32_t)(deg * 11930465);   /* degrees -> a cycle over 2^32 */
    sin15 = fs_sin(ph);
    cos15 = fs_sin(ph + 0x40000000u);            /* +90 degrees */
    for (a = 0; a < 16u; a++)
        ramp[a] = (uint16_t)(((r * a / 15u) << 11) | ((g * a / 15u) << 5) | (b * a / 15u));
    w = f->bw[gi];
    bpr = (w + 1u) / 2u;
    gd = f->data + f->off[gi];
    for (gy = 0; gy < f->h; gy++)
        for (gx = 0; gx < w; gx++) {
            uint32_t v = gd[gy * bpr + gx / 2u];
            v = (gx & 1u) ? (v & 15u) : (v >> 4);
            if (v) {
                int32_t rx = (int32_t)gx - (int32_t)(w / 2u);
                int32_t ry = (int32_t)gy - (int32_t)(f->h / 2u);
                int32_t dx = (rx * cos15 - ry * sin15) >> 15;
                int32_t dy = (rx * sin15 + ry * cos15) >> 15;
                cv_pset(cx + dx, cy + dy, ramp[v]);
            }
        }
}
/* one quarter of a circle's outline (midpoint circle, integer only) */
static void cv_quarter(int32_t cx, int32_t cy, int32_t r, uint32_t q, uint16_t c)
{
    int32_t x = r, y = 0, err = 1 - r;
    while (x >= y) {
        if (q == 0u) { cv_pset(cx - x, cy - y, c); cv_pset(cx - y, cy - x, c); }
        else if (q == 1u) { cv_pset(cx + x, cy - y, c); cv_pset(cx + y, cy - x, c); }
        else if (q == 2u) { cv_pset(cx - x, cy + y, c); cv_pset(cx - y, cy + x, c); }
        else { cv_pset(cx + x, cy + y, c); cv_pset(cx + y, cy + x, c); }
        y++;
        if (err < 0) err += 2 * y + 1;
        else { x--; err += 2 * (y - x) + 1; }
    }
}
/* the outline of a rounded rectangle (x, y, w, h: the outer box; r: the corner) */
static void cv_rrect(int32_t x, int32_t y, int32_t w, int32_t h, int32_t r, uint16_t c)
{
    cv_line(x + r, y, x + w - r, y, c);
    cv_line(x + r, y + h, x + w - r, y + h, c);
    cv_line(x, y + r, x, y + h - r, c);
    cv_line(x + w, y + r, x + w, y + h - r, c);
    cv_quarter(x + r, y + r, r, 0u, c);
    cv_quarter(x + w - r, y + r, r, 1u, c);
    cv_quarter(x + r, y + h - r, r, 2u, c);
    cv_quarter(x + w - r, y + h - r, r, 3u, c);
}
/* the letters, each tilted its own way (the sketch: three rows, S C R / A M / B L E) */
static const struct { char ch; int32_t x, y, deg; uint16_t col; } SCRAMBLE_L[8] = {
    {'S', 68, 76, -12, C_ACC}, {'C', 120, 76, 6, C_TEAL}, {'R', 172, 76, -5, C_CREAM},
    {'A', 94, 120, 10, C_ACC}, {'M', 146, 120, -8, C_TEAL},
    {'B', 68, 164, 5, C_CREAM}, {'L', 120, 164, -10, C_ACC}, {'E', 172, 164, 12, C_TEAL},
};
static void draw_scramble_body(void)
{
    uint32_t i;
    int32_t t;
    for (t = 0; t < 3; t++)   /* (the outline, bold: three outlines, a pixel apart) */
        cv_rrect(36 + t, 50 + t, 168 - 2 * t, 144 - 2 * t, 28 - t, C_ACC);
    for (i = 0; i < 8u; i++)
        cv_glyph_tilt(SCRAMBLE_L[i].x, SCRAMBLE_L[i].y, &FONT_L, SCRAMBLE_L[i].ch, SCRAMBLE_L[i].deg, SCRAMBLE_L[i].col);
}
static void draw_scramble(void)
{
    lcd_fill(0, 0, 240, 240, C_BG);
    cv_begin(240, 80, C_BG); cv_oy = 0;    draw_scramble_body(); cv_blit(0, 0);
    cv_begin(240, 80, C_BG); cv_oy = -80;  draw_scramble_body(); cv_blit(0, 80);
    cv_begin(240, 80, C_BG); cv_oy = -160; draw_scramble_body(); cv_blit(0, 160);
    cv_oy = 0;
}

/* ---- the FX page: the 12 drop-in FX on the first 12 white keys (held, or latched with SEL), x / y on KNOB 1 / 2 */
static uint32_t fx_latch, fx_focus;
static void draw_fx(void)
{
    uint32_t i;
    char s[16];
    cv_begin(240, 92, C_BG);
    for (i = 0; i < FX_N; i++) {
        int32_t x = 2 + (int32_t)(i % 4u) * 60, y = (int32_t)(i / 4u) * 24;
        uint32_t on = fx_on >> i & 1u;
        cv_rect(x, y, 56, 20, on ? C_ACC : i == fx_focus ? C_FAINT : C_BAR);
        cv_text(x + (56 - text_w(&FONT_S, FX_NAME[i])) / 2, y + 2, &FONT_S, FX_NAME[i], on ? C_BG : C_CREAM);
    }
    cv_text(4, 74, &FONT_S, fx_latch ? "SEL: LATCH" : "SEL: HOLD", C_FAINT);
    cv_blit(0, 84);
    cv_begin(240, 60, C_BG);
    put_u(s, fx_x[fx_focus]); col(0, 120, 6, FX_XL[fx_focus], s, fx_x[fx_focus]);
    put_u(s, fx_y[fx_focus]); col(120, 120, 6, FX_YL[fx_focus], s, fx_y[fx_focus]);
    cv_blit(0, 178);
}

/* ---- the MIXER page (EDIT): the six tracks' levels, the keys' level, the swing */
static uint32_t mix_bank, mix_page;                 /* (3.2) mix_page: 0 LEVEL, 1 DELAY, 2 REVERB (OCT switches it); (3.3) 3 HUMANIZE */
/* eleven faders: the nine tracks' volumes, the keys' level, the swing; the knobs turn four at a time (SEL: the next four) */
#define MIX_N (G_NT + 2u)                       /* (v2.9) eleven */
#define MIX_BANKS 3u
static const char *const MIX_NAME[MIX_N] = {"KCK", "SNR", "MTL", "PRC", "DR5", "DR6", "HEX", "CHD", "FM", "LIV", "SWG"};
static const char *const MIX_LONG[MIX_N] = {"KICK", "SNARE", "METAL", "PERC", "DR5", "DR6", "HEX", "CHORD", "FM", "LIVE KEYS", "SWING"};
static uint32_t mix_get(uint32_t i)
{
    if (mix_page == 1u) {               /* (3.2) DELAY sends (the keys: SPACE; SWING: none) */
        if (i < G_NT) return fs_g.send_d[i];
        return i == G_NT ? set.p[P_SPACE] : 0;
    }
    if (mix_page == 2u) {               /* (3.2) REVERB sends */
        if (i < G_NT) return fs_g.send_r[i];
        return i == G_NT ? set.p[P_SPACE] : 0;
    }
    if (mix_page == 3u) {               /* (3.3) HUMANIZE (the keys and SWING: none) */
        if (i < G_NT) return fs_g.hum[i];
        return 0;
    }
    if (i < G_NT) return fs_g.prm[i][G_VOL];
    return i == G_NT ? set.live : fs_g.swing;
}
static int32_t clampi(int32_t v, int32_t lo, int32_t hi);
static uint32_t mix_set(uint32_t i, int32_t e)   /* -> 1: the settings changed (LIVE) */
{
    if (mix_page == 1u) {               /* (3.2) DELAY sends */
        if (i < G_NT) { fs_g.send_d[i] = (uint8_t)clampi((int32_t)fs_g.send_d[i] + e * 2, 0, 127); return 0; }
        if (i == G_NT) { set.p[P_SPACE] = (uint8_t)clampi((int32_t)set.p[P_SPACE] + e * 2, 0, 127); return 1; }   /* the keys' delay send: SPACE */
        return 0;
    }
    if (mix_page == 2u) {               /* (3.2) REVERB sends */
        if (i < G_NT) { fs_g.send_r[i] = (uint8_t)clampi((int32_t)fs_g.send_r[i] + e * 2, 0, 127); return 0; }
        if (i == G_NT) { set.p[P_SPACE] = (uint8_t)clampi((int32_t)set.p[P_SPACE] + e * 2, 0, 127); return 1; }   /* the keys' reverb send: SPACE */
        return 0;
    }
    if (mix_page == 3u) {               /* (3.3) HUMANIZE */
        if (i < G_NT) { fs_g.hum[i] = (uint8_t)clampi((int32_t)fs_g.hum[i] + e * 2, 0, 127); return 0; }
        return 0;
    }
    if (i < G_NT) { fs_g.prm[i][G_VOL] = (uint8_t)clampi((int32_t)fs_g.prm[i][G_VOL] + e * 2, 0, 127); return 0; }
    if (i == G_NT) { set.live = (uint8_t)clampi((int32_t)set.live + e * 2, 0, 127); return 1; }
    fs_g.swing = (uint8_t)clampi((int32_t)fs_g.swing + e, 50, 75);
    return 0;
}
static uint32_t mix_knob, mix_knob_t;            /* the knob turned last (+ 1), and when: its label at the bottom */
static void draw_mix_body(void)
{
    uint32_t i;
    char s[40];
    static const char *const MIX_TITLE[4] = {"MIXER LEVEL", "MIXER DELAY", "MIXER REVERB", "MIXER HUMAN"};   /* (3.2) OCT switches the page */
    cv_text((240 - text_w(&FONT_S, MIX_TITLE[mix_page])) / 2, 0, &FONT_S, MIX_TITLE[mix_page], C_ACC);
    for (i = 0; i < MIX_N; i++) {                /* (v2.9) eleven faders: the four the knobs turn lit and named */
        int32_t x = 3 + (int32_t)i * 21, top = 22, h = 66;
        uint32_t v = mix_get(i), sw = i == MIX_N - 1u, on = i / 4u == mix_bank, c = i % 4u;
        uint32_t fill = (mix_page && sw) ? 0u : sw ? (v - 50u) * (uint32_t)h / 25u : v * (uint32_t)h / 127u;   /* (3.2) SWING has no send */
        uint32_t hot = on && mix_knob == c + 1u;
        cv_rect(x + 6, top, 9, h, C_BAR);
        cv_rect(x + 6, top + h - (int32_t)fill, 9, (int32_t)fill, hot ? C_ACC : on ? C_TEAL : C_FAINT);
        if (on) {                                /* names staggered (the faders are close), values below */
            int32_t ly = top + h + 2 + (int32_t)(c & 1u) * 18;
            cv_text(x + 10 - text_w(&FONT_S, MIX_NAME[i]) / 2, ly, &FONT_S, MIX_NAME[i], hot ? C_ACC : C_CREAM);
        }
    }
    if (mix_knob) {                              /* the knob being turned, by name */
        uint32_t fi = mix_bank * 4u + mix_knob - 1u;
        if (fi >= MIX_N) fi = MIX_N - 1u;
        char *p = put_u(put(s, "KNOB "), mix_knob);
        p = put(p, "  "); p = put(p, MIX_LONG[fi]); p = put(p, "  ");
        put_u(p, mix_get(fi));
        cv_text((240 - text_w(&FONT_S, s)) / 2, 134, &FONT_S, s, C_ACC);
    } else {
        static const char *const HINT[MIX_BANKS] = {"SEL: MORE OCT: SENDS", "SEL: MORE OCT: SENDS", "SEL: BACK OCT: SENDS"};   /* (3.2) */
        const char *h = HINT[mix_bank % MIX_BANKS];
        cv_text((240 - text_w(&FONT_S, h)) / 2, 134, &FONT_S, h, C_FAINT);
    }
}
static void draw_mix(void)                        /* 152 rows, in two halves (the canvas holds 96) */
{
    cv_begin(240, 76, C_BG); cv_oy = 0; draw_mix_body(); cv_blit(0, 84);
    cv_begin(240, 76, C_BG); cv_oy = -76; draw_mix_body(); cv_oy = 0; cv_blit(0, 160);
}

/* ---- MIDI in: from the main loop, and from app_idle while the screen draws (idle_ok) */
static uint32_t idle_ok;
static void app_idle(void)
{
    if (idle_ok) midi_poll(1);
}

static int32_t clampi(int32_t v, int32_t lo, int32_t hi) { return v < lo ? lo : v > hi ? hi : v; }

/* SAVE: the sound as a user sound (over the user sound playing, else into the first free; all 8 used: the oldest) */
static uint32_t user_next;
static void save_user(void)
{
    uint32_t i, slot = NUSER, k;
    if (is_user(set.preset)) slot = set.preset - NPRESET;
    else for (i = 0; i < NUSER; i++) if (!(user.used >> i & 1u)) { slot = i; break; }
    if (slot == NUSER) { slot = user_next % NUSER; user_next++; }
    for (k = 0; k < P_NPARAM; k++) user.p[slot][k] = set.p[k];
    eng.user[slot] = eng.live;
    user.used |= (uint8_t)(1u << slot);
    set.preset = (uint8_t)(NPRESET + slot);
    {
        char s[4];
        put_u(s, slot + 1u);
        say("SAVED  USER ", s);
    }
}

/* the boot intro: the 3DS app's banner, 2.5 s or until a key */
#include "fs_banner.h"
static void splash(void)
{
    uint32_t i, h, t0, n = FS_BANNER_W * (FS_BANNER_H / 2u);
    lcd_fill(0, 0, 240, 60, FS_BANNER_TOP);
    lcd_fill(0, 180, 240, 60, FS_BANNER_BOT);
    for (h = 0; h < 2u; h++) {                   /* in halves: the canvas holds fewer rows than the banner */
        cv_begin(FS_BANNER_W, FS_BANNER_H / 2u, 0);
        for (i = 0; i < n; i++) cv_px[i] = FS_BANNER[h * n + i];
        cv_blit(0, 60u + h * (FS_BANNER_H / 2u));
    }
    t0 = fm1_ms;
    while (fm1_ms - t0 < 2500u) {
        platform_poll();
        if (fm1_in.notes) break;
    }
    while (fm1_in.notes) platform_poll();        /* the key that skipped it plays nothing */
}

/* ---- songs: SAVE held opens SONGS: 8 of them in the slots (16 KiB each), all of it: the sound and the settings, the
 * patterns, the chain. (The user's 8 sounds stay apart: a song on one plays what it holds now.) Saving waits for the
 * groove to stop: an erase stalls the sound. v2.4's and v2.5's songs (one pattern) still load, as A */
#define SONG_MAGIC 0x474E4F53u                  /* "SONG": v2.4's (no step settings) */
#define SONG2_MAGIC 0x32474E53u                 /* "SNG2": v2.5's (one pattern) */
#define SONG3_MAGIC 0x33474E53u                 /* "SNG3": (v2.6) packed, the patterns */
#define SONG4_MAGIC 0x34474E53u                 /* "SNG4": (v2.9) the same, 9 tracks */
#define NSONG 8u
typedef struct {                                /* (v2.4, v2.5: 7 tracks) */
    uint32_t magic;
    uint8_t setb[sizeof set], engb[sizeof eng], laneb[sizeof(fs_lane_v3_t)];
    fs_groove_v3_t g;
    uint8_t lk[G_NT7][G_NS][G_NLK];
} song1_t;
typedef struct { song1_t a; uint8_t stx[STX7_SIZE]; } song2_t;
typedef struct { uint8_t setb[sizeof set], engb[sizeof eng], laneb[sizeof(fs_lane_v3_t)]; pat_hdr_t p; } song3_hdr_t;   /* (v2.6 .. v2.8) */
typedef struct { uint8_t setb[sizeof set], engb[sizeof eng], laneb[sizeof fs_lane]; pat_hdr_t p; } song4_hdr_t;
static uint32_t song_sel, song_used, song_back;
static int song_read(uint32_t i)                 /* 4, 3, 2, 1: the song's kind; 0 none (only its header and crc read) */
{
    int32_t n = slot_rlen(i);
    uint32_t m = 0;
    if (n < 4 || slot_rget(i, 0, &m, 4)) return 0;
    if (m == SONG4_MAGIC) return 4;
    if (m == SONG3_MAGIC) return 3;
    if (m == SONG2_MAGIC && n == (int32_t)sizeof(song2_t)) return 2;
    if (m == SONG_MAGIC && n == (int32_t)sizeof(song1_t)) return 1;
    return 0;
}
static void song_scan(void)
{
    uint32_t i;
    song_used = 0;
    for (i = 0; i < NSONG; i++) if (song_read(i)) song_used |= 1u << i;
}
static uint8_t ss_buf[256];
static uint32_t ss_n;
static int ss_bad;
static void ss_sink(uint8_t b) { if (ss_n == sizeof ss_buf) { if (slot_wput(ss_buf, ss_n)) ss_bad = 1; ss_n = 0; } ss_buf[ss_n++] = b; }
static int song_save(uint32_t i)
{
    song4_hdr_t h;
    uint32_t k, m = SONG4_MAGIC;
    eng_stamp();
    memcpy(h.setb, &set, sizeof set); memcpy(h.engb, &eng, sizeof eng); memcpy(h.laneb, &fs_lane, sizeof fs_lane);
    h.p.cur = pat_cur; h.p.used = pat_used; h.p.chain = pat_chain; h.p.rep = pat_rep;
    fs_stx.magic = FS_ST_MAGIC;
    if (slot_wbegin(i) || slot_wput((const uint8_t *)&m, 4)) return -1;
    ss_n = 0; ss_bad = 0; pk_sink = ss_sink; pk_nl = pk_nz = 0;
    pk_bytes(&h, sizeof h); pk_end();
    for (k = 0; k < NPAT; k++) {
        if (!(pat_used >> k & 1u)) continue;
        if (k == pat_cur) { pk_bytes(&fs_g, sizeof fs_g); pk_bytes(fs_lk, sizeof fs_lk); pk_bytes(&fs_stx, sizeof fs_stx); }
        else pk_bytes(&pat[k], sizeof pat[k]);
        pk_end();
    }
    if (ss_n && slot_wput(ss_buf, ss_n)) ss_bad = 1;
    if (ss_bad || slot_wend()) return -1;
    song_used |= 1u << i;
    return 0;
}
static int song_delete(uint32_t i)             /* (3.5.6) erase the slot: no header is written, so it reads as empty */
{
    if (i >= NSONG) return -1;
    if (slot_wbegin(i)) return -1;
    song_used &= ~(1u << i);
    return 0;
}
static void song_blank(void)                     /* (3.5.7) a blank song slot loads as a blank pattern: no steps, no locks, one pattern */
{
    uint32_t t, k;
    fs_groove_default();   /* the default sounds and track settings */
    for (t = 0; t < G_NT; t++) for (k = 0; k < 4u; k++) fs_g.steps[t][k] = 0;   /* ... with no steps on any track */
    memset(fs_lk, 0, sizeof fs_lk);
    fs_stx_clear();
    g_sends_default(&fs_g, set.p[P_SPACE]);
    pat_cur = 0; pat_used = 1; pat_chain = 0; pat_rep = 1; pat_loops = 0;
    pat_store(0);   /* the blank pattern is pattern A */
}
static uint32_t sr_i, sr_off, sr_n, sr_len;
static int sr_src(void)
{
    if (sr_n >= ss_n) {
        uint32_t k;
        if (sr_off >= sr_len) return -1;
        k = sr_len - sr_off > sizeof ss_buf ? sizeof ss_buf : sr_len - sr_off;
        if (slot_rget(sr_i, sr_off, ss_buf, k)) return -1;
        sr_off += k; ss_n = k; sr_n = 0;
    }
    return ss_buf[sr_n++];
}static int song_load(uint32_t i)                 /* (the sound picks it up at once: the last copy with the audio held off) */
{
    song4_hdr_t h;
    fs_lane_v3_t l7;
    int v = song_read(i);
    if (!v) return -1;                            /* (diag) no valid song in the slot: bad magic or size */
    pat_lock = 1;                                /* (no pattern change from the ISR meanwhile) */
    if (v >= 3) {
        uint8_t *d[NPAT]; uint32_t len[NPAT], k;
        sr_i = i; sr_len = (uint32_t)slot_rlen(i); sr_off = 4; ss_n = 0; sr_n = 0;   /* (past the magic) */
        uk_src = sr_src;
        if (v == 3) {                            /* (v2.6 .. v2.8: 7 tracks, each pattern widened) */
            song3_hdr_t h3;
            d[0] = (uint8_t *)&h3; len[0] = sizeof h3; uk_to(d, len, 1);
            if (uk_run()) { pat_lock = 0; return -2; }   /* (diag) the header's RLE unpack failed */
            memcpy(h.setb, h3.setb, sizeof h.setb); memcpy(h.engb, h3.engb, sizeof h.engb); h.p = h3.p;
            memcpy(&l7, h3.laneb, sizeof l7);
        } else {
            d[0] = (uint8_t *)&h; len[0] = sizeof h; uk_to(d, len, 1);
            if (uk_run()) { pat_lock = 0; return -2; }   /* (diag) the header's RLE unpack failed */
        }
        if (h.p.cur >= NPAT || !(h.p.used >> h.p.cur & 1u) || h.p.chain >= NPAT || h.p.rep < 1u || h.p.rep > 8u) { pat_lock = 0; return -3; }   /* (diag) the header's cur/used/chain/rep are out of range */
        if (v == 3) {
            for (k = 0; k < NPAT; k++) if (h.p.used >> k & 1u) {
                d[0] = (uint8_t *)&pat[k]; len[0] = PAT7_SIZE; uk_to(d, len, 1);
                if (uk_run()) { pat_lock = 0; return -5; }   /* (diag) a pattern's RLE unpack failed */
                pat_from7(&pat[k]);
            }
        } else {
            /* (3.4) SONG4: the patterns are whatever version saved them, so read the first pattern's
             * version byte first and take that size (an old song's patterns are shorter than today's).
             * The byte is decoded by hand, not with uk_run(): uk_run() will not stop cleanly after
             * one byte mid-run — it writes past a 1-byte target into an unset pointer and faults. */
            uint8_t vb = 0;
            uint32_t save_pos = sr_off - ss_n + sr_n, psz = 0, lit = 0;
            for (;;) {
                int c = uk_src();
                if (c < 0) { pat_lock = 0; return -6; }   /* (diag) the stream ran out while reading the version byte */
                if (lit) { vb = (uint8_t)c; break; }
                if (c < 128) { lit = (uint32_t)c + 1u; continue; }
                vb = 0; break;   /* (a zero run: the byte is 0, no version 0 exists) */
            }
            sr_off = save_pos; ss_n = 0; sr_n = 0;   /* (back to the first pattern's part) */
            if (vb == G_VER) psz = sizeof pat[0];
            else if (vb == 7u) psz = PATV7_SIZE;
            else if (vb == 6u) psz = PAT6_SIZE;
            else if (vb == 5u) psz = PAT5_SIZE;
            else if (vb == 4u) psz = PAT4_SIZE;
            else { pat_lock = 0; return -4; }   /* (diag) the first pattern's version byte is not 4, 5, 6, 7 or 8 */
            {   /* (3.5.4) the pattern's size is whatever the version says — unless the version's size is
             * wrong for this song (a 3.2/3.3 save whose layout the reconstruction miscounted by a byte).
             * So try the version's size first, then every other version's size, and keep the one that
             * unpacks the first pattern cleanly; a wrong size cannot unpack cleanly (it overflows the
             * target or runs the stream out), so the size that works is the song's real one. */
                static const uint32_t try_sz[5] = { PAT4_SIZE, PAT5_SIZE, PAT6_SIZE, PATV7_SIZE, sizeof pat[0] };
                uint32_t first = NPAT, cand[6], nc = 0, ci;
                for (k = 0; k < NPAT; k++) if (h.p.used >> k & 1u) { first = k; break; }
                cand[nc++] = psz;
                for (ci = 0; ci < 5u; ci++) if (try_sz[ci] != psz) cand[nc++] = try_sz[ci];
                psz = 0;
                for (ci = 0; ci < nc; ci++) {
                    sr_off = save_pos; ss_n = 0; sr_n = 0;
                    d[0] = (uint8_t *)&pat[first]; len[0] = cand[ci]; uk_to(d, len, 1);
                    if (!uk_run()) { psz = cand[ci]; break; }
                }
                if (!psz) { pat_lock = 0; return -5; }   /* (diag) no size unpacks the first pattern: the data is corrupt, not just miscounted */
                sr_off = save_pos; ss_n = 0; sr_n = 0;
            }
            for (k = 0; k < NPAT; k++) if (h.p.used >> k & 1u) {
                d[0] = (uint8_t *)&pat[k]; len[0] = psz; uk_to(d, len, 1);
                if (uk_run()) { pat_lock = 0; return -5; }   /* (diag) a pattern's RLE unpack failed */
                if (vb == 7u) pat_fromv7(&pat[k]);
                else if (vb == 6u) pat_from6(&pat[k]);
                else if (vb == 5u) pat_from5(&pat[k]);
                else if (vb == 4u) pat_from4(&pat[k], set.p[P_SPACE]);
            }
        }
    } else {                                     /* one pattern (v2.4, v2.5): read into the bank's room, played as A */
        song2_t *o = (song2_t *)(void *)pat;
        if (slot_load(i, o, v == 2 ? sizeof(song2_t) : sizeof(song1_t))) { pat_lock = 0; return -7; }   /* (diag) the slot read failed */
        fm1_irq_off();
        memcpy(&set, o->a.setb, sizeof set); memcpy(&eng, o->a.engb, sizeof eng);
        memcpy(&l7, o->a.laneb, sizeof l7); g_lane_from_v3(&l7);
        memcpy(&cv_g7, &o->a.g, sizeof cv_g7); g_groove_from_v3(&fs_g, &cv_g7);
        memcpy(fs_lk, o->a.lk, LK7_BYTES); g_lk_widen(&fs_lk[0][0][0]);
        if (v == 2) { memcpy(&fs_stx, o->stx, STX7_SIZE); g_stx_widen((uint8_t *)&fs_stx); } else fs_stx_clear();
        pat_cur = 0; pat_used = 1; pat_chain = 0; pat_rep = 1; pat_next = -1; pat_loops = 0;
        fs_stx_check(); fs_groove_check(); fs_lk_check();
        pat_store(0);                            /* (over the room it was read into) */
        fm1_irq_on();
        pat_lock = 0; pat_dirty = 1;
        set_check();
        preset_refind();
        return 0;
    }    fm1_irq_off();
    memcpy(&set, h.setb, sizeof set); memcpy(&eng, h.engb, sizeof eng);
    if (v == 3) g_lane_from_v3(&l7); else memcpy(&fs_lane, h.laneb, sizeof fs_lane);
    pat_cur = h.p.cur; pat_used = h.p.used; pat_chain = h.p.chain; pat_rep = h.p.rep; pat_next = -1; pat_loops = 0;
    pat_fetch(pat_cur);
    fs_stx_check();
    fs_groove_check();
    fs_lk_check();
    fm1_irq_on();
    pat_lock = 0; pat_dirty = 1;
    set_check();
    preset_refind();
    return 0;
}
static volatile uint8_t names_dirty;
static void user_blob_save(void)                 /* blob 1: the sounds, then the names, then the chord maps */
{
    static uint8_t b1[sizeof user + sizeof uname + sizeof sname + sizeof chordbank];
    memcpy(b1, &user, sizeof user); memcpy(b1 + sizeof user, uname, sizeof uname); memcpy(b1 + sizeof user + sizeof uname, sname, sizeof sname);
    memcpy(b1 + sizeof user + sizeof uname + sizeof sname, &chordbank, sizeof chordbank);
    blob_save(1, b1, sizeof b1);
}
/* the backup protocol's (v2.8) 5 NAMES -> 5, 8 songs then NUSER sounds: used (0/1), 12 name bytes (0-padded);
 * 6 RENAME kind (0 song, 1 sound) index name(..12) -> 6, kind, index, rc (0 ok, 1 no such). Saved with blob 1 */
static uint32_t names_ext(const uint8_t *p, uint32_t n, uint8_t *o, uint32_t w)
{
    uint32_t i, k;
    if (p[3] == 5u) {
        if (n != 4u) return 0;
        for (i = 0; i < NSONG + NUSER; i++) {
            const char *nm = i < NSONG ? sname[i] : uname[i - NSONG];
            o[w++] = (uint8_t)(i < NSONG ? song_used >> i & 1u : user.used >> (i - NSONG) & 1u);
            for (k = 0; k < NAME_N; k++) o[w++] = (uint8_t)nm[k] & 0x7Fu;
        }
        return w;
    }
    if (p[3] == 7u) {   /* (3.5.8) CHORDMAP: one chord map in (index, name 12, scale, root, key roots 27, key types 27) */
        chordmap_t *m;
        if (n != 73u) return 0;
        o[w++] = p[4];
        if (p[4] >= NCHORDMAP) { o[w++] = 1; return w; }
        m = &chordbank.map[p[4]];
        for (k = 0; k < NAME_N; k++) m->name[k] = (char)(p[5 + k] & 0x7F);
        m->scale = p[17] % NSCALE; m->root = p[18] % 12u;
        for (k = 0; k < NMAPKEY; k++) m->key_root[k] = p[19 + k] % 12u;
        for (k = 0; k < NMAPKEY; k++) { uint8_t t = p[46 + k]; m->key_type[k] = (t == CHORDMAP_INKEY) ? CHORDMAP_INKEY : t % FS_NCHORD; }
        chordbank.magic = CHORDMAP_MAGIC;
        chordmaps_dirty = 1;
        o[w++] = 0;
        return w;
    }
    if (p[3] == 8u) {   /* (3.5.8) CHORDMAPS: one map out (index in, name 12, scale, root, key roots 27, key types 27) */
        chordmap_t *m;
        if (n != 5u || p[4] >= NCHORDMAP) return 0;
        m = &chordbank.map[p[4]];
        o[w++] = p[4];
        for (k = 0; k < NAME_N; k++) o[w++] = (uint8_t)m->name[k] & 0x7Fu;
        o[w++] = m->scale; o[w++] = m->root;
        for (k = 0; k < NMAPKEY; k++) o[w++] = m->key_root[k];
        for (k = 0; k < NMAPKEY; k++) o[w++] = m->key_type[k];
        return w;
    }
    if (p[3] != 6u) return 0;   /* not NAMES, RENAME, CHORDMAP or CHORDMAPS */
    if (n < 6u || n > 6u + 32u) return 0;                 /* (a longer name: cut to 12) */
    o[w++] = p[4]; o[w++] = p[5];
    if (p[4] > 1u || p[5] >= (p[4] ? NUSER : NSONG)) { o[w++] = 1; return w; }
    {
        char *nm = p[4] ? uname[p[5]] : sname[p[5]];
        for (k = 0; k < NAME_N; k++) nm[k] = k < n - 6u ? (char)p[6 + k] : 0;
        names_clean();
    }
    names_dirty = 1;
    o[w++] = 0;
    return w;
}
static void draw_songs(void)
{
    uint32_t i;
    char s[16];
    for (i = 0; i < NSONG; i++) {
        uint32_t f = i == song_sel, u = song_used >> i & 1u;
        const char *v = u ? "SAVED" : "EMPTY";
        cv_begin(240, 16, f ? C_BAR : C_BG);
        put_named(s, sname[i], "SONG ", i + 1u);
        cv_text(10, 0, &FONT_S, s, f ? C_ACC : u ? C_CREAM : C_FAINT);
        cv_text(230 - (int32_t)text_w(&FONT_S, v), 0, &FONT_S, v, u ? C_TEAL : C_FAINT);
        cv_blit(0, 82u + i * 16u);
    }
    cv_begin(240, 22, C_BG);
    cv_text((240 - text_w(&FONT_S, "SAVE STORE  SEL LOAD  GLO BACK")) / 2, 5, &FONT_S, "SAVE STORE  SEL LOAD  GLO BACK", C_FAINT);
    cv_blit(0, 216);
}

/* page pg (1..3) empty on every track (no steps, no locks): it becomes a copy of page pg - 1 (steps, their notes,
 * lengths, chords and p-locks). One with something in it is left as it is (a page shortened away and added back) */
static void g_page_dup(uint32_t pg)
{
    uint32_t t, s, k;
    for (t = 0; t < G_NT; t++) {
        uint32_t pl = g_plen(t), d = pg * pl, o = d - pl;   /* (3.4) each track's page is its own length */
        for (s = 0; s < pl; s++) if (g_on(t, d + s)) return;   /* (the page's own steps) */
        for (s = 0; s < pl; s++) for (k = 0; k < G_NLK; k++) if (fs_lk[t][d + s][k]) return;
        for (s = 0; s < pl; s++) if (fs_stx.nud[t][d + s] || fs_stx.cha[t][d + s] || fs_stx.vel[t][d + s] || fs_stx.rat[t][d + s]) return;
    }
    for (t = 0; t < G_NT; t++) {
        uint32_t pl = g_plen(t), d = pg * pl, o = d - pl;
        for (s = 0; s < pl; s++) g_set(t, d + s, g_on(t, o + s));
        for (s = 0; s < pl; s++) for (k = 0; k < G_NLK; k++) fs_lk[t][d + s][k] = fs_lk[t][o + s][k];
        for (s = 0; s < pl; s++) {
            fs_stx.nud[t][d + s] = fs_stx.nud[t][o + s]; fs_stx.cha[t][d + s] = fs_stx.cha[t][o + s];
            fs_stx.vel[t][d + s] = fs_stx.vel[t][o + s]; fs_stx.rat[t][d + s] = fs_stx.rat[t][o + s];
        }
    }
    for (t = 0; t < G_NSYN; t++) {
        uint32_t pl = g_plen(M_HEX + t), d = pg * pl, o = d - pl;   /* (the synth lanes: their own page lengths) */
        for (s = 0; s < pl; s++) { fs_g.note[t][d + s] = fs_g.note[t][o + s]; fs_g.len[t][d + s] = fs_g.len[t][o + s]; }
    }
    {
        uint32_t pl = g_plen(M_HEX), d = pg * pl, o = d - pl;   /* (the chord's notes: the CHORD lane's length) */
        for (s = 0; s < pl; s++) {
            fs_g.nv[d + s] = fs_g.nv[o + s];
            for (k = 0; k < G_CHORD_MAX; k++) fs_g.iv[d + s][k] = fs_g.iv[o + s][k];
        }
    }
}

static void app_main(void)
{
    uint32_t prev = 0, k, t_change = 0, dirty = 0, page = PG_TONE, scope_t = 0;
    uint32_t name_drawn = ~0u, info_drawn = ~0u, page_drawn = ~0u, page_sig = ~0u;
    uint32_t page_back = PG_TONE, page_was = PG_TONE, gdirty = 0, udirty = 0, gp_drawn = 0;
    set_load();
    set_apply();
    splash();
    gn_init(); gn.config.root = set.root; gn.config.scale = GN_HOME;  /* (the Genie: DORIAN in the key)
                                                  */
    draw_head();

    for (;;) {
        uint32_t keys, down, up, b, rel, chg = 0, info, sig;
        int32_t e;
        if (mirror_poll()) { draw_head(); name_drawn = info_drawn = page_drawn = ~0u; }
        if (backup_poll()) { platform_poll(); continue; }
        platform_poll();

        keys = fm1_in.notes;                     /* bit k: key k (0 = F3 .. 26 = G5) */
        down = keys & ~prev;
        up = prev & ~keys;
        prev = keys;
        for (k = 0; k < 27u; k++) {
            if (up >> k & 1u) {
                key_up(k);                       /* (a note started on another page ends) */
                if (!black_key(k) && WHITE_OF[k] < g_plen(g_track) && g_held == (int32_t)(g_view * g_plen(g_track) + WHITE_OF[k])) {
                    if (g_was_on && !g_turned) {   /* a step that was on, tapped (no lock made): off, locks and all */
                        g_set(g_track, (uint32_t)g_held, 0);
                        g_unlock(g_track, (uint32_t)g_held);
                        g_dirty = 1;
                    }
                    g_held = -1;
                }
                if (page == PG_FX && !black_key(k) && WHITE_OF[k] < FX_N && !fx_latch) fx_on &= (uint16_t)~(1u << WHITE_OF[k]);
            }
            if (!(down >> k & 1u)) continue;
            if (page == PG_FX) {                 /* a drop-in FX: held (or latched) */
                if (!black_key(k) && WHITE_OF[k] < FX_N) {
                    fx_focus = WHITE_OF[k];
                    if (fx_latch) fx_on ^= (uint16_t)(1u << fx_focus); else fx_on |= (uint16_t)(1u << fx_focus);
                }
                continue;
            }
            if (page != PG_GROOVE && drum_keys && !black_key(k)) { drum_key(k); continue; }   /* (black keys: still the synth's chords) */
            if (page != PG_GROOVE) { key_down(k); continue; }
            if (!black_key(k) && WHITE_OF[k] < g_plen(g_track)) {   /* a step (of the page shown): on now; one already on goes off when
                                                  * let go, unless a knob locked something meanwhile (past the track's page length: nothing) */
                uint32_t st = g_view * g_plen(g_track) + WHITE_OF[k];
                g_was_on = g_on(g_track, st);
                g_turned = 0;
                if (!g_was_on) { g_set(g_track, st, 1); g_dirty = 1; }
                g_held = (int32_t)st;
            } else if (BLACK_IDX[k] < (int8_t)G_NT) {   /* black keys 1-9: the tracks' mutes */
                fs_g.mute ^= (uint16_t)(1u << BLACK_IDX[k]);
                g_dirty = 1;
            }
        }

        if (down && page != PG_GROOVE && page != PG_FX) {   /* (v2.9) a chord struck: its name, over the sound's */
            char cn[24];
            if (chord_name(cn)) say(cn, "");
        }
        nr_poll(keys, page);   /* (3.4) NOTE REPEAT: a held drum key rolls, at the rate (off unless toggled on) */
        b = fm1_input_edges(&rel);               /* buttons pressed since the last call */
        {   /* (3.2) GLO + EDIT: SCRAMBLE the current groove track (both at once, or one held and the other within half a second).
             * (a chord must not open the mixer or the Genie: whichever button was pressed first has
             * already acted, so the page goes back to where it was before that press; and an EDIT
             * pressed first on the TONE page must not open the mixer when it is let go) */
            static uint32_t cg_held, ce_held, cg_t, ce_t, cg_page, ce_page, chord_edit;
            static uint32_t cs_held, cs_t, cs_page;   /* (3.4) FILL: SEQ's held state (GLO + SEQ: a fill) */
            static uint32_t ca_held, ca_t, ca_page;   /* (3.4) NOTE REPEAT: ARP's held state (GLO + ARP: repeat on/off) */
            static uint32_t csel_held, csel_t, csel_page;   /* (3.5.6) DELETE: SEL's held state (EDIT + SEL on SONGS: delete the slot) */
            uint32_t chord = 0, fill = 0, nr = 0, del = 0;
            if (b & (1u << BTN_GLO)) { if (!cg_held) { cg_page = page; cg_t = fm1_ms; } cg_held = 1; }
            if (b & (1u << BTN_EDIT)) { if (!ce_held) { ce_page = page; ce_t = fm1_ms; } ce_held = 1; }
            if (b & (1u << BTN_SEQ)) { if (!cs_held) { cs_page = page; cs_t = fm1_ms; } cs_held = 1; }
            if (b & (1u << BTN_ARP)) { if (!ca_held) { ca_page = page; ca_t = fm1_ms; } ca_held = 1; }
            if (b & (1u << BTN_SEL)) { if (!csel_held) { csel_page = page; csel_t = fm1_ms; } csel_held = 1; }
            if (rel & (1u << BTN_SEL)) csel_held = 0;
            if (rel & (1u << BTN_GLO)) cg_held = 0;
            if (rel & (1u << BTN_EDIT)) ce_held = 0;
            if (rel & (1u << BTN_SEQ)) cs_held = 0;
            if (rel & (1u << BTN_ARP)) ca_held = 0;
            if ((b & (1u << BTN_GLO)) && (b & (1u << BTN_EDIT))) chord = 1;   /* both at once */
            else if ((b & (1u << BTN_EDIT)) && cg_held) chord = 1;   /* (3.4.5) GLO held, EDIT now — no time limit: a held modifier is a chord whenever the second button lands */
            else if ((b & (1u << BTN_GLO)) && ce_held) chord = 1;   /* EDIT held, GLO now */
            if ((b & (1u << BTN_GLO)) && (b & (1u << BTN_SEQ))) fill = 1;   /* (3.4) both at once */
            else if ((b & (1u << BTN_SEQ)) && cg_held) fill = 1;   /* (3.4.5) GLO held, SEQ now — no time limit */
            else if ((b & (1u << BTN_GLO)) && cs_held) fill = 1;   /* SEQ held, GLO now */
            if ((b & (1u << BTN_GLO)) && (b & (1u << BTN_ARP))) nr = 1;   /* (3.4) both at once */
            else if ((b & (1u << BTN_ARP)) && cg_held) nr = 1;   /* (3.4.5) GLO held, ARP now — no time limit */
            else if ((b & (1u << BTN_GLO)) && ca_held) nr = 1;   /* ARP held, GLO now */
            if (page == PG_SONG) {   /* (3.5.6) EDIT + SEL on SONGS: delete the selected slot (both at once, or one held and the other now) */
                if ((b & (1u << BTN_EDIT)) && (b & (1u << BTN_SEL))) del = 1;
                else if ((b & (1u << BTN_SEL)) && ce_held) del = 1;
                else if ((b & (1u << BTN_EDIT)) && csel_held) del = 1;
            }
            if (chord) {
                if (!(b & (1u << BTN_GLO)) && cg_held) { page = cg_page; gn_intro = 0; }   /* (GLO already acted: back to where it was) */
                if (!(b & (1u << BTN_EDIT)) && ce_held) page = ce_page;   /* (EDIT already acted: back to where it was) */
                scramble_track();
                chord_edit = 1;   /* (an EDIT in this chord must not open the mixer when it is let go) */
                cg_t = ce_t = fm1_ms;   /* (hold one, tap the other again: still a scramble) */
                b &= ~((1u << BTN_GLO) | (1u << BTN_EDIT));
            }
            if (fill) {   /* (3.4) a fill: the next 16 steps play dense, then it ends itself */
                if (!(b & (1u << BTN_GLO)) && cg_held) { page = cg_page; gn_intro = 0; }
                if (!(b & (1u << BTN_SEQ)) && cs_held) page = cs_page;
                g_fill = 16u;
                say("FILL", "");
                cg_t = cs_t = fm1_ms;   /* (hold one, tap the other again: still a fill) */
                b &= ~((1u << BTN_GLO) | (1u << BTN_SEQ));
            }
            if (nr) {   /* (3.4) NOTE REPEAT on/off: the same chord style as SCRAMBLE and FILL */
                static const char *const NR_RATE[4] = {"1/4", "1/8", "1/16", "1/32"};
                if (!(b & (1u << BTN_GLO)) && cg_held) { page = cg_page; gn_intro = 0; }
                if (!(b & (1u << BTN_ARP)) && ca_held) page = ca_page;
                nr_on ^= 1u;
                say(nr_on ? "REPEAT ON" : "REPEAT OFF", nr_on ? NR_RATE[nr_rate] : "");
                cg_t = ca_t = fm1_ms;   /* (hold one, tap the other again: still a toggle) */
                b &= ~((1u << BTN_GLO) | (1u << BTN_ARP));
            }
            if (del) {   /* (3.5.6) EDIT + SEL on SONGS: delete the selected song slot (an erase stalls the sound, so stop first) */
                char s[16];
                put_named(s, sname[song_sel], "SONG ", song_sel + 1u);
                if (fs_play) say("STOP TO DELETE", "");
                else if (!(song_used >> song_sel & 1u)) say(s, "  EMPTY");
                else if (song_delete(song_sel)) say("DELETE FAILED", "");
                else say(s, "  DELETED");
                b &= ~((1u << BTN_EDIT) | (1u << BTN_SEL));
            }
            if (chord_edit && (rel & (1u << BTN_EDIT))) { rel &= ~(1u << BTN_EDIT); chord_edit = 0; }
        }
        if (page == PG_SONG) {                   /* SONGS: SAVE stores, SEL loads, GLO (or HOME) back */
            char s[16];
            put_named(s, sname[song_sel], "SONG ", song_sel + 1u);
            if (b & (1u << BTN_SAVE)) {
                if (fs_play) say("STOP TO SAVE", "");
                else if (song_save(song_sel)) say("SAVE FAILED", "");
                else say(s, "  SAVED");
            }
            if (b & (1u << BTN_SEL)) {
                int lr;
                if (!(song_used >> song_sel & 1u)) { song_blank(); set_apply(); dirty = 1; g_dirty = 1; t_change = fm1_ms; say(s, "  BLANK"); }   /* (3.5.7) an empty slot loads as a blank pattern */
                else if ((lr = song_load(song_sel))) { char e[24]; put_u(put(e, "LOAD FAILED -"), (uint32_t)(-lr)); say(e, ""); }   /* (diag) the code says where the load stopped */
                else { set_apply(); dirty = 1; g_dirty = 1; t_change = fm1_ms; say(s, "  LOADED"); }
            }
            if (b & (1u << BTN_GLO | 1u << BTN_HOME)) page = song_back;
            b &= ~((1u << BTN_SAVE) | (1u << BTN_SEL) | (1u << BTN_GLO) | (1u << BTN_HOME) | (1u << BTN_ARP));
        } else if (page != PG_GENIE) {           /* SAVE: a tap saves as it always has (on letting go); held 0.6 s, SONGS */
            if (b & (1u << BTN_SAVE)) { save_down = 1; save_t = fm1_ms; }
            b &= ~(1u << BTN_SAVE);
            if (save_down && (rel & (1u << BTN_SAVE))) {
                save_down = 0;
                if (page == PG_GROOVE) { gdirty = 1; t_change = fm1_ms - 2001u; say("GROOVE  SAVED", ""); }
                else { save_user(); udirty = dirty = 1; t_change = fm1_ms - 2001u; }
            }
            if (save_down && fm1_ms - save_t >= 600u) {
                save_down = 0;
                song_back = page; page = PG_SONG; song_scan();
            }
        }
        if (page == PG_GENIE) {                  /* the Genie: SAVE generate, OCT- undo, OCT+ cancel the queue, GLO back */
            int r = GR_NONE;
            if (b & (1u << BTN_SAVE)) r = gn_generate(g_track, fm1_ms * 2654435761u ^ fs_gfrac);
            if (b & (1u << BTN_OCT_DOWN)) r = gn_undo_track_(g_track);
            if (b & (1u << BTN_OCT_UP)) r = gn_cancel();
            if (r != GR_NONE) { gn_res = r; gn_res_t = fm1_ms; if (r == GR_GENERATED || r == GR_UNDONE) g_dirty = 1; }
            if (b & (1u << BTN_GLO)) page = PG_GROOVE;
            if (b) gn_intro = 0;
            b &= ~((1u << BTN_SAVE) | (1u << BTN_OCT_DOWN) | (1u << BTN_OCT_UP) | (1u << BTN_GLO) | (1u << BTN_SEL) | (1u << BTN_ARP));
        } else if (page == PG_GROOVE && (b & (1u << BTN_GLO))) {   /* GROOVE: GLO opens the Genie, on the lamp */
            page = PG_GENIE; gn_intro = 1; gn_intro_t = fm1_ms; gn_res = GR_NONE;
            b &= ~(1u << BTN_GLO);
        }
        if (page == PG_GROOVE) {                 /* GROOVE: OCT- / OCT+ the page of steps shown */
            if (b & (1u << BTN_OCT_DOWN) && g_view > 0u) g_view--;
            if (b & (1u << BTN_OCT_UP) && g_view < 3u) g_view++;
        } else if (page == PG_MIX) {             /* (3.2) MIXER: OCT- / OCT+ the fader page (LEVEL DELAY REVERB) */
            if (b & (1u << BTN_OCT_DOWN)) mix_page = (mix_page + 3u) % 4u;
            if (b & (1u << BTN_OCT_UP)) mix_page = (mix_page + 1u) % 4u;
            mix_knob = 0;
        } else {
            if (b & (1u << BTN_OCT_DOWN) && set.oct > 1u) { set.oct--; chg = 1; }
            if (b & (1u << BTN_OCT_UP) && set.oct < 6u) { set.oct++; chg = 1; }
        }
        if (b & (1u << BTN_SEL)) {
            if (page == PG_GROOVE) g_bank = (g_bank + 1u) % 6u;   /* GROOVE: the knobs' next four (the sixth: the page's length) */
            else if (page == PG_FX) { fx_latch ^= 1u; if (!fx_latch) fx_on = 0; }
            else if (page == PG_MIX) { mix_bank = (mix_bank + 1u) % MIX_BANKS; mix_knob = 0; }   /* (the label: the old set's knob)
                                                  */
            else if (page == PG_GLOBAL) glob_bank = (glob_bank + 1u) % 3u;   /* GLOBAL: MIDI OUT / THRU, then REPEAT RATE */
            else if (page == PG_SIDE) side_bank ^= 1u;     /* SIDECHAIN: ATTACK HOLD */
            else { set.mode ^= 1u; chg = 1; }
        }
        if (b & (1u << BTN_PLAY)) fs_play ^= 1u;  /* the groove, from any page */
        if (b & (1u << BTN_REC)) rec_arm ^= 1u;   /* SEQ REC */
        if (b & (1u << BTN_SEQ)) { if (page == PG_GROOVE) page = page_back; else { page_back = page; page = PG_GROOVE; } }
        if (b & (1u << BTN_ARP)) {
            if (page == PG_GROOVE && g_held >= 0) {   /* holding a step: its locks off */
                g_unlock(g_track, (uint32_t)g_held);
                g_turned = 1; g_dirty = 1;
                say("UNLOCKED", "");
            } else if (page == PG_GROOVE) {      /* a track is cleared only by a hold (below): a tap says so */
                arp_hold_t = fm1_ms; arp_hold = 1;
                say("HOLD ARP: CLEAR ", G_TNAME[g_track]);
            }
            else { arp_stop(); arp_n = 0; set.arp ^= 1u; chg = 1; say(set.arp ? "ARP  ON" : "ARP  OFF", ""); }
        }
        if (rel & (1u << BTN_ARP)) arp_hold = 0;   /* let go before the hold: nothing cleared */
        if (arp_hold && page != PG_GROOVE) arp_hold = 0;
        if (arp_hold && fm1_ms - arp_hold_t >= 700u) {   /* ARP held 0.7 s on the GROOVE page: the track cleared */
            arp_hold = 0;
            for (k = 0; k < 4u; k++) fs_g.steps[g_track][k] = 0;
            for (k = 0; k < G_NS; k++) g_unlock(g_track, k);
            g_dirty = 1; say("CLEARED  ", G_TNAME[g_track]);
        }
        {   /* (v2.9) EDIT, LFO, ENV: a tap and a hold (0.6 s) each do their own:
             *   EDIT  the mixer; held on TONE: the keys play the drum kit, or the synth again
             *   LFO   the LFO; held: FILTER
             *   ENV   ENVELOPE; held: SIDECHAIN */
            static const uint8_t HB[3] = {BTN_EDIT, BTN_LFO, BTN_ENV};
            static uint32_t hb_down, hb_done, hb_t[3];
            uint32_t h;
            for (h = 0; h < 3u; h++) {
                uint32_t bit = 1u << HB[h], tap = 0, hold = 0;
                if (h == 0u && page != PG_TONE) { if (b & bit) page = page == PG_MIX ? PG_TONE : PG_MIX; hb_down &= ~1u; continue; }
                if (b & bit) { hb_down |= 1u << h; hb_done &= ~(1u << h); hb_t[h] = fm1_ms; }
                if ((hb_down >> h & 1u) && !(hb_done >> h & 1u) && fm1_ms - hb_t[h] >= 600u) { hold = 1; hb_done |= 1u << h; }
                if ((rel & bit) && (hb_down >> h & 1u)) { hb_down &= ~(1u << h); tap = !(hb_done >> h & 1u); }
                if (h == 0u) {
                    if (tap) page = PG_MIX;
                    if (hold) {
                        for (k = 0; k < 27u; k++) key_up(k);
                        drum_keys ^= 1u;
                        say(drum_keys ? "KEYS PLAY  " : "KEYS PLAY  SYNTH", drum_keys ? g_kit_name(fs_g.kit) : "");
                    }
                } else if (h == 1u) { if (tap) page = PG_LFO; if (hold) page = PG_FILTER; }
                else { if (tap) page = PG_ENV; if (hold) page = PG_SIDE; }
            }
        }
        if (b & (1u << BTN_FX)) page = page == PG_FX ? PG_TAPE : PG_FX;      /* FX: the drop-ins, again: TAPE */
        if (b & (1u << BTN_GLO)) page = page == PG_GLOBAL ? PG_TONE : PG_GLOBAL;
        if (b & (1u << BTN_HOME)) page = PG_TONE;
        if (page != page_was && (page == PG_GROOVE || page == PG_FX))   /* (the notes the keys were holding end) */
            for (k = 0; k < 27u; k++) key_up(k);
        page_was = page;
        if ((e = fm1_enc_take(ENC_SELECT)) != 0) {
            if (page == PG_SONG) song_sel = (uint32_t)clampi((int32_t)song_sel + e, 0, NSONG - 1);
            else if (page == PG_GENIE) { gn_focus = (uint32_t)clampi((int32_t)gn_focus + e, 0, GENIE_ROWS - 1); gn_intro = 0; gn_res = GR_NONE; }
            else if (page < NSOUNDPG) page = (uint32_t)clampi((int32_t)page + e, 0, NSOUNDPG - 1);
        }
        if ((e = fm1_enc_take(ENC_PRESETS)) != 0) {
            if (page == PG_SONG) song_sel = (uint32_t)clampi((int32_t)song_sel + e, 0, NSONG - 1);
            else if (page == PG_GROOVE && g_track >= M_HEX) { track_preset(g_track - M_HEX, e); g_dirty = 1; }
            else if (page == PG_GROOVE) {
                fs_groove_kit(g_kit_step(fs_g.kit, e));
                say("KIT  ", g_kit_name(fs_g.kit));
                g_dirty = 1;
            } else { step_preset(e); chg = 1; }
        }
        if ((e = fm1_enc_take(ENC_ALGORITHM)) != 0) {
            if (page == PG_GROOVE || page == PG_GENIE) g_track = (uint32_t)clampi((int32_t)g_track + e, 0, G_NT - 1);
            else if (page == PG_FX) fx_focus = (uint32_t)clampi((int32_t)fx_focus + e, 0, FX_N - 1);
            else if (page == PG_SONG) {}
            else { set.scale = (uint8_t)(((int32_t)set.scale + e) % (int32_t)(NSCALE + NCHORDMAP) + (int32_t)(NSCALE + NCHORDMAP)) % (NSCALE + NCHORDMAP); chg = 1; }   /* (3.5.7) ALGORITHM: the scales, then the user's chord maps */
        }
        for (k = 0; k < 4u; k++) {
            if ((e = fm1_enc_take(ENC_KNOB1 + k)) == 0) continue;
            if (page == PG_GENIE) { gn_turn(gn_focus, e); gn_intro = 0; gn_res = GR_NONE; continue; }
            if (page == PG_SONG) continue;       /* (SONGS: the knobs do nothing) */
            if (page == PG_FX) {
                volatile uint8_t *p = k == 0u ? &fx_x[fx_focus] : k == 1u ? &fx_y[fx_focus] : 0;
                if (p) *p = (uint8_t)clampi((int32_t)*p + e * 2, 0, 127);
                continue;
            }
            if (page == PG_MIX) {
                if (mix_bank * 4u + k >= MIX_N) continue;   /* (the last set: one fader) */
                mix_knob = k + 1u; mix_knob_t = fm1_ms;
                if (mix_set(mix_bank * 4u + k, e)) chg = 1;
                g_dirty = 1;
                continue;
            }
            if (page == PG_GROOVE) {
                if (g_held >= 0 && g_bank == 0u) {   /* the held step's p-locks (HEX / CHORD: note, length first) */
                    uint32_t s = (uint32_t)g_held, lk = k;
                    g_turned = 1;
                    if (g_track >= M_HEX && k < 2u) {
                        uint32_t h = g_track - M_HEX;
                        if (k == 0u) fs_g.note[h][s] = (uint8_t)clampi((int32_t)fs_step_note(g_track, s) + e, 24, 108);
                        else fs_g.len[h][s] = (uint8_t)clampi((int32_t)fs_step_len(g_track, s) + e, 1, G_NS);
                    } else {
                        uint8_t p[G_NPARAM];
                        g_params(g_track, s, p);
                        fs_lk[g_track][s][lk] = (uint8_t)(clampi((int32_t)p[lk] + e * 2, 0, 127) + 1);
                        if (g_track == M_CHORD && lk == G_SHAPE) fs_g.nv[s] = 0;   /* a SHAPE lock: the SHAPE's chord */
                    }
                } else if (g_bank == 0u) {
                    uint8_t *p = &fs_g.prm[g_track][k];
                    *p = (uint8_t)clampi((int32_t)*p + (k == 0u && g_track >= M_HEX ? e : e * 2), 0, 127);
                } else if (g_bank == 2u) {       /* the held step's CHANCE VELO NUDGE RATCH */
                    uint32_t s;
                    if (k == 0u) {             /* CHANCE (the knob: 100 %, 99 .. 1 %, then 1:2 .. 8:8): the held step's, else the lane's */
                        uint8_t *cp = g_held < 0 ? &fs_stx.lcha[g_track] : &fs_stx.cha[g_track][g_held];
                        int32_t c = *cp || g_held < 0 ? *cp : fs_stx.lcha[g_track], pos = c == 0 ? 0 : c < 100 ? 100 - c : c;   /* (a step's first turn: from the lane's) */
                        pos = clampi(pos + e, 0, (int32_t)G_NCHA - 1);
                        *cp = (uint8_t)(pos == 0 ? 0 : pos < 100 ? 100 - pos : pos);
                        if (g_held >= 0) g_turned = 1;
                        g_dirty = 1;
                        continue;
                    }
                    if (g_held < 0) { say("HOLD A STEP", ""); continue; }
                    s = (uint32_t)g_held; g_turned = 1;
                    if (0) {}
                    else if (k == 1u) { int32_t x = fs_stx.vel[g_track][s] ? fs_stx.vel[g_track][s] : 127; x = clampi(x + e * 4, 1, 127); fs_stx.vel[g_track][s] = (uint8_t)(x == 127 ? 0 : x); }
                    else if (k == 2u) fs_stx.nud[g_track][s] = (int8_t)clampi((int32_t)fs_stx.nud[g_track][s] + e, -11, 11);
                    else { int32_t x = fs_stx.rat[g_track][s] < 2u ? 1 : fs_stx.rat[g_track][s]; fs_stx.rat[g_track][s] = (uint8_t)clampi(x + e, 1, 4); }
                } else if (g_bank == 4u) {       /* PATTERN (now, or at the end when playing), CHAIN, REPEAT */
                    if (k == 0u) pat_pick((uint32_t)clampi((pat_next >= 0 ? pat_next : (int32_t)pat_cur) + e, 0, NPAT - 1));
                    else if (k == 1u) pat_chain = (uint8_t)clampi((int32_t)pat_chain + e, 0, NPAT - 1);
                    else if (k == 2u) pat_rep = (uint8_t)clampi((int32_t)pat_rep + e, 1, 8);
                    else if (k == 3u && g_track >= M_HEX) fs_g.glide[g_track - M_HEX] = (uint8_t)clampi((int32_t)fs_g.glide[g_track - M_HEX] + e, 0, 127);   /* (3.2) GLIDE */
                    else if (k == 3u) fs_midi.note[g_track] = (uint8_t)clampi((int32_t)fs_midi.note[g_track] + e, 0, 127);   /* (3.2) a drum's MIDI note (moved from SPEED) */
                    pat_dirty = 1;
                } else if (g_bank == 5u) {       /* (3.4) PLEN: the current track's page length in steps, 1..16 (its page is that many steps, then the next one) */
                    if (k != 0u) continue;
                    fs_g.plen[g_track] = (uint8_t)clampi((int32_t)g_plen(g_track) + e, 1, (int32_t)G_PS);
                } else if (g_bank == 3u && k == 1u) {   /* (v2.9) LENGTH: 1..64 (at the pattern's: follows it) */
                    int32_t x = clampi((int32_t)g_llen(g_track) + e, 1, (int32_t)G_NS);
                    fs_g.llen[g_track] = (uint8_t)((uint32_t)x == g_len() ? 0 : x);
                } else if (g_bank == 3u && k == 2u) {   /* (3.4) WARP: a short lane's steps spread across one 16-step page (16 or a multiple: as it is) */
                    fs_g.warp[g_track] = (uint8_t)clampi((int32_t)fs_g.warp[g_track] + e, 0, 1);
                } else if (g_bank == 3u && k == 3u) {   /* the track's MIDI out: its channel (OFF, 1-16) */
                    fs_midi.ch[g_track] = (uint8_t)clampi((int32_t)fs_midi.ch[g_track] + e, 0, 16);
                } else if (g_bank == 3u) {       /* the lane's speed */
                    if (k == 0u) fs_lane.spd[g_track] = (uint8_t)clampi((int32_t)fs_lane.spd[g_track] - e, 0, G_NSPD - 1);
                } else if (k < 2u && g_held >= 0) {   /* the held step's VOL / PAN locks */
                    uint8_t p[G_NPARAM];
                    g_params(g_track, (uint32_t)g_held, p);
                    fs_lk[g_track][g_held][G_VOL + k] = (uint8_t)(clampi((int32_t)p[G_VOL + k] + e * 2, 0, 127) + 1);
                    g_turned = 1;
                } else if (k < 2u) {
                    uint8_t *p = &fs_g.prm[g_track][G_VOL + k];
                    *p = (uint8_t)clampi((int32_t)*p + e * 2, 0, 127);
                } else if (k == 2u) {             /* PAGES: a page added comes in as a copy of the one before it (if it's empty) */
                    uint32_t was = fs_g.pages;
                    fs_g.pages = (uint8_t)clampi((int32_t)fs_g.pages + e, 1, 4);
                    for (; was >= 1u && was < fs_g.pages; was++) g_page_dup(was);
                }
                else { uint32_t cur = fs_g.bpm ? fs_g.bpm : set.bpm; fs_g.bpm = (uint8_t)clampi((int32_t)cur + e, 40, 200); g_tempo_apply(); chg = 1; }   /* (3.4) the pattern's own tempo */
                g_dirty = 1;
                continue;
            }
            if (page == PG_LFO) {                /* (v2.9) the LFO: RATE DEPTH, then DEST SHAPE a step a click */
                uint8_t *p = &fs_mod.lfo[k];
                if (k < 2u) *p = (uint8_t)clampi((int32_t)*p + e * 2, 0, 127);
                else *p = (uint8_t)clampi((int32_t)*p + (e > 0 ? 1 : -1), 0, (k == 2u ? LFO_NDEST : LFO_NSHAPE) - 1);
                mod_apply(); g_dirty = 1;
                continue;
            }
            if (page == PG_SIDE) {               /* (v2.9) the sidechain */
                static const uint8_t I0[4] = {0, 1, 2, 5}, I1[4] = {3, 4, 9, 9};
                uint32_t ix = side_bank ? I1[k] : I0[k];
                if (ix > 5u) continue;
                if (ix < 2u) fs_mod.sc[ix] = (uint8_t)clampi((int32_t)fs_mod.sc[ix] + (e > 0 ? 1 : -1), 0, (ix ? SC_NTGT : SC_NSRC) - 1);
                else fs_mod.sc[ix] = (uint8_t)clampi((int32_t)fs_mod.sc[ix] + e * 2, 0, 127);
                mod_apply(); g_dirty = 1;
                continue;
            }
            if (page == PG_GLOBAL && !glob_bank) {
                if (k == 0u) set.root = (uint8_t)(((int32_t)set.root + e) % 12 + 12) % 12;
                else if (k == 1u) { set.bpm = (uint8_t)clampi((int32_t)set.bpm + e, 40, 200); g_tempo_apply(); }   /* (3.4) the global tempo */
                else if (k == 2u) set.ch = (uint8_t)clampi((int32_t)set.ch + e, 0, 16);
            } else if (page == PG_GLOBAL && glob_bank == 2u) {   /* (3.4) NOTE REPEAT's rate */
                if (k == 0u) nr_rate = (uint32_t)clampi((int32_t)nr_rate + (e > 0 ? 1 : -1), 0, 3);
            } else if (page == PG_GLOBAL && glob_bank) {
                if (k == 0u) { fs_midi.och = (uint8_t)clampi((int32_t)fs_midi.och + e, 0, 16); midi_och = fs_midi.och; }
                else if (k == 1u) fs_midi.thru = e > 0 ? 1u : 0u;
                else if (k == 2u) REC_FREE = e > 0 ? 1u : 0u;   /* (v2.9) REC: QUANT / FREE */
                else if (k == 3u) { eng.glide = (uint8_t)clampi((int32_t)eng.glide + e, 0, 127); fs_keys_glide = eng.glide; }   /* (3.2) the keys' GLIDE */
                g_dirty = 1;
            } else if (PAGE_P[page][k] == -2) { /* ENGINE: (v2.9) that engine's first preset, so the name and the sound agree */
                uint32_t ne = (uint32_t)clampi((int32_t)eng.live + (e > 0 ? 1 : -1), 0, FS_NENG - 1), i;
                if (ne == 2u) ne = (uint32_t)clampi((int32_t)ne + (e > 0 ? 1 : -1), 0, FS_NENG - 1);   /* (3.5.2) DX is gone from the list: skip it */
                if (ne != eng.live)
                    for (i = 0; i < NPRESET; i++) if (PRESET[i].eng == ne) { load_preset(i); say(PRESET[i].name, ""); break; }
            } else if (PAGE_P[page][k] == P_WAVE && eng.live == 2u) {   /* DX: the next patch (its name for a moment) */
                uint32_t pi = set.p[P_WAVE] * FS_DX_N / 128u;
                pi = (uint32_t)clampi((int32_t)pi + (e > 0 ? 1 : -1), 0, FS_DX_N - 1);
                set.p[P_WAVE] = (uint8_t)(pi * 128u / FS_DX_N + 2u);
                say("DX ", FS_DX_NAME[pi]);
            } else if (PAGE_P[page][k] >= 0) {
                uint8_t *p = &set.p[PAGE_P[page][k]];
                *p = (uint8_t)clampi((int32_t)*p + e * 2, 0, 127);
            }
            chg = 1;
        }
        if (chg) { set_apply(); dirty = 1; t_change = fm1_ms; }

        midi_poll(0);
        arp_poll();

        for (k = 0; k < 27u; k++) {              /* the keys held, lit; GROOVE: the steps, the mutes; FX: the FX on */
            uint32_t on = keys >> k & 1u;
            if (page == PG_GROOVE) {
                if (!black_key(k)) {
                    uint32_t st = g_view * g_plen(g_track) + WHITE_OF[k];
                    on = WHITE_OF[k] < g_plen(g_track) ? g_on(g_track, st) : 0;   /* (3.4) past the track's page length: dark */
                    if ((int32_t)st == fs_tstep[g_track]) on ^= 1u;   /* the lane's playhead, inverted */
                } else on = BLACK_IDX[k] < (int8_t)G_NT && !(fs_g.mute >> BLACK_IDX[k] & 1u);
            } else if (page == PG_FX)
                on = !black_key(k) && WHITE_OF[k] < FX_N && (fx_on >> WHITE_OF[k] & 1u);
            fm1_led_key(KEY_LED(k), on);
        }
        fm1_led_key(BTN_SEQ, page == PG_GROOVE);
        fm1_led_key(BTN_REC, rec_arm);
        fm1_led_key(BTN_ARP, set.arp);
        fm1_led_key(BTN_OCT_DOWN, page == PG_GROOVE ? g_view > 0u : set.oct < 3u);
        fm1_led_key(BTN_OCT_UP, page == PG_GROOVE ? g_view < 3u : set.oct > 3u);
        fm1_led_key(BTN_SEL, page == PG_GROOVE ? g_bank != 0u : page == PG_FX ? fx_latch : page == PG_MIX ? mix_bank != 0u : set.mode);
        fm1_led_key(BTN_EDIT, page == PG_MIX || (drum_keys && (fm1_ms & 512u)));   /* (the drum keys: a slow blink) */
        fm1_led_key(BTN_LFO, page == PG_FILTER || page == PG_LFO);
        fm1_led_key(BTN_ENV, page == PG_ENV || page == PG_SIDE);
        fm1_led_key(BTN_FX, page == PG_FX || page == PG_TAPE);
        fm1_led_key(BTN_GLO, page == PG_GLOBAL);
        fm1_led_key(BTN_HOME, page == PG_TONE);
        fm1_led_key(BTN_PLAY, fs_play && (fs_gstep & 3) != 3);

        idle_ok = 1;                             /* the drawing below may read MIDI meanwhile (LCD_IDLE) */
        if (toast_t && fm1_ms - toast_t > 1500u) toast_t = 0;
        if (gn_res && fm1_ms - gn_res_t > 2000u) gn_res = GR_NONE;
        if (gn_poll(fs_gstep, gn_was)) g_dirty = 1;   /* a queued Genie lands on its step 1 */
        gn_was = fs_gstep;
        if (page == PG_GENIE && gn_intro && fm1_ms - gn_intro_t > 1500u) gn_intro = 0;
        if (gn_intro && page == PG_GENIE) {      /* the lamp, once, until it times out or a control is touched */
            if (page_drawn != NPAGE) { page_drawn = NPAGE; draw_genie_intro(); }
            idle_ok = 0;
            continue;
        }
        if (scramble_t && fm1_ms - scramble_t > 1500u) scramble_t = 0;
        if (scramble_t) {                        /* SCRAMBLE: the word over the whole screen, briefly */
            if (page_drawn != NPAGE) { page_drawn = NPAGE; draw_scramble(); }
            idle_ok = 0;
            continue;
        }
        if (page == PG_TONE) {                   /* (v2.9) HOME: all its own, the whole screen */
            sig = set.preset | eng.live << 8 | set.root << 10 | set.scale << 14 | set.oct << 19 | set.mode << 22 | set.arp << 23
                | drum_keys << 24 | rec_arm << 25 | fs_play << 26 | (toast_t != 0u) << 27;
            sig = sig * 31u + set.bpm + (toast_t & 0xFFFu) * 977u;
            { uint32_t b = batt_state(); sig = sig * 31u + b + ((b & 7u) == 1u && !(b & 8u) ? batt_blink() * 16u : 0u); }   /* (3.7.2) */
            for (k = 0; k < P_NPARAM; k++) sig = sig * 31u + set.p[k];
            if (page_drawn != PG_TONE || sig != page_sig) { page_drawn = PG_TONE; page_sig = sig; draw_home(); }
        } else {
        if (page_drawn == PG_TONE) { draw_head(); name_drawn = info_drawn = ~0u; page_drawn = ~0u; }   /* (from HOME: all again) */
        if (page_drawn == NPAGE) { draw_head(); name_drawn = info_drawn = ~0u; }   /* (after the lamp: all again) */
        if (page != page_drawn && page_drawn != NPAGE) { lcd_fill(0, 82, 240, 158, C_BG); if (page_drawn == PG_GROOVE) info_drawn = ~0u; }   /* another page: what the last one left goes first (GROOVE: the key's line too) */
        {
            uint32_t ns = ((set.preset | (page == PG_GROOVE) << 6 | (page == PG_GENIE) << 30 | (uint32_t)(page == PG_SONG) << 31 | g_track << 27 | fs_g.kit << 7) ^ (uint32_t)fs_g.preset[0] << 13 ^ (uint32_t)fs_g.preset[1] << 20 ^ (uint32_t)fs_g.preset[2] << 3 ^ (uint32_t)fs_g.snd_ok << 25) | (toast_t != 0u) << 10 | (toast_t & 0xFFFu) << 11;
            ns ^= (uint32_t)pat_cur * 0x9E3779B1u;   /* (the groove's header: its pattern) */
            if (ns != name_drawn) { name_drawn = ns; draw_name(page); }
        }
        info = set.root | set.scale << 4 | set.oct << 9 | set.mode << 12 | set.arp << 13 | drum_keys << 14;
        if (info != info_drawn && page != PG_GROOVE) { info_drawn = info; draw_info(); }   /* (GROOVE: the grid has its room) */
        if (page == PG_GROOVE) {                 /* the grid (and the playhead), the track's four */
            const uint8_t *gb = (const uint8_t *)&fs_g;
            uint32_t gp = g_track | g_bank << 4 | (uint32_t)(g_held + 1) << 7 | g_view << 14, gg;   /* (fields apart: the old bank << 3 collided with track 8's bit 3, so SEL on the FM track took two presses to show) */
            for (k = 0; k < sizeof fs_g; k++) gp = gp * 31u + gb[k];
            gb = &fs_lk[0][0][0];
            for (k = 0; k < sizeof fs_lk; k++) gp = gp * 31u + gb[k];
            for (k = 0; k < G_NT; k++) gp = gp * 31u + fs_lane.spd[k];
            for (k = 0; k < G_NS; k++) gp = gp * 31u + (uint8_t)fs_stx.nud[g_track][k] + fs_stx.cha[g_track][k] * 37u + fs_stx.vel[g_track][k] * 1031u + fs_stx.rat[g_track][k] * 65537u;
            gp = gp * 31u + fs_stx.lcha[g_track];
            gp = gp * 31u + fs_midi.ch[g_track] + (g_track < G_ND ? fs_midi.note[g_track] : 0u) * 17u;
            gp = gp * 31u + (pat_cur | (uint32_t)(pat_next + 1) << 3 | (uint32_t)pat_chain << 6 | (uint32_t)pat_rep << 9);   /* (the step settings: the track's) */
            gp = gp * 31u + set.bpm;
            gg = gp * 31u + (uint32_t)(fs_gstep + 1);
            for (k = 0; k < G_NT; k++) gg = gg * 31u + (uint32_t)(fs_tstep[k] + 1) + fs_lane.spd[k] * 977u;
            if (page_drawn != PG_GROOVE || gp != gp_drawn) { gp_drawn = gp; draw_gparams(); }
            if (page_drawn != PG_GROOVE || gg != page_sig) { page_sig = gg; draw_groove(fs_gstep); }
            page_drawn = PG_GROOVE;
        } else if (page == PG_SONG) {
            sig = song_sel | song_used << 4 | (toast_t != 0u) << 12;
            if (page_drawn != PG_SONG || sig != page_sig) { page_drawn = PG_SONG; page_sig = sig; draw_songs(); }
        } else if (page == PG_GENIE) {
            sig = gn_focus | (uint32_t)gn_res << 5 | (uint32_t)(gn_queue_track + 1) << 9 | g_track << 12;
            { const uint8_t *gb = (const uint8_t *)&gn; for (k = 0; k < sizeof gn; k++) sig = sig * 31u + gb[k]; }
            if (page_drawn != PG_GENIE || sig != page_sig) { page_drawn = PG_GENIE; page_sig = sig; draw_genie(); }
        } else if (page == PG_FX) {
            sig = fx_on | fx_focus << 12 | fx_latch << 16 | (uint32_t)fx_x[fx_focus] << 17 | (uint32_t)fx_y[fx_focus] << 24;
            if (page_drawn != PG_FX || sig != page_sig) { page_drawn = PG_FX; page_sig = sig; draw_fx(); }
        } else if (page == PG_MIX) {
            if (mix_knob && fm1_ms - mix_knob_t > 2000u) mix_knob = 0;   /* (the label fades after 2 s) */
            sig = mix_bank | mix_page << 4 | (uint32_t)set.live << 8 | (uint32_t)fs_g.swing << 16 | mix_knob << 24;
            for (k = 0; k < G_NT; k++) {   /* (3.4) every value the mixer shows, so a knob turn redraws on any page (the sends and HUMANIZE were missing: a turn changed the value but not the picture) */
                sig = sig * 31u + fs_g.prm[k][G_VOL];
                sig = sig * 31u + fs_g.send_d[k];
                sig = sig * 31u + fs_g.send_r[k];
                sig = sig * 31u + fs_g.hum[k];
            }
            sig = sig * 31u + set.p[P_SPACE];
            if (page_drawn != PG_MIX || sig != page_sig) { page_drawn = PG_MIX; page_sig = sig; draw_mix(); }
        } else {
            sig = page | (uint32_t)set.bpm << 4 | (uint32_t)set.ch << 12 | (uint32_t)set.root << 17;
            if (page == PG_GLOBAL) sig ^= (render_pct > 100u ? 100u : render_pct) << 22 ^ (glob_bank | (uint32_t)fs_midi.och << 1 | (uint32_t)fs_midi.thru << 6) * 0x9E3779B1u;   /* (the CPU figure, as it moves) */
            for (k = 0; k < P_NPARAM; k++) sig = sig * 31u + set.p[k];
            sig = sig * 31u + eng.live;
            for (k = 0; k < 4u; k++) sig = sig * 31u + fs_mod.lfo[k];
            for (k = 0; k < 6u; k++) sig = sig * 31u + fs_mod.sc[k];
            sig = sig * 31u + side_bank + REC_FREE * 7u;
            if (page == PG_GLOBAL && glob_bank == 2u) sig = sig * 31u + batt_raw16 / 16u;   /* (3.7.2) BATT, as it moves */
            if (page == PG_GLOBAL) sig = sig * 31u + nr_rate + nr_on * 7u + eng.glide * 131u;   /* (3.4) NOTE REPEAT's rate and on/off, and the keys' GLIDE: the knob's label */
            if (page != page_drawn || sig != page_sig) { page_drawn = page; page_sig = sig; draw_page(page); }
            if (fm1_ms - scope_t >= 66u) { scope_t = fm1_ms; draw_scope(fs_play, fs_gstep); }   /* ~15 a second */
        }
        }
        idle_ok = 0;
        if (pat_moved) { pat_moved = 0; pat_dirty = 1; g_dirty = 1; }   /* (the ISR moved to another pattern) */
        if (g_dirty) { g_dirty = 0; gdirty = 1; t_change = fm1_ms; }

        if ((dirty || gdirty || udirty) && fs_quiet() && !fs_play && fm1_ms - t_change > 2000u) {   /* silent and stopped
                                                 * (an erase stalls the sound) */
            if (dirty) { set_check(); settings_save(&set, sizeof set); eng_stamp(); blob_save(4, &eng, sizeof eng); dirty = 0; }
            if (gdirty) { blob_save(0, &fs_g, sizeof fs_g); fs_lkf.magic = FS_LK_MAGIC; blob_save(2, &fs_lkf, sizeof fs_lkf); { static uint8_t b3[sizeof fs_lane + sizeof fs_midi + sizeof fs_mod]; memcpy(b3, &fs_lane, sizeof fs_lane); memcpy(b3 + sizeof fs_lane, &fs_midi, sizeof fs_midi); memcpy(b3 + sizeof fs_lane + sizeof fs_midi, &fs_mod, sizeof fs_mod); blob_save(3, b3, sizeof b3); } fs_stx.magic = FS_ST_MAGIC; blob_save(5, &fs_stx, sizeof fs_stx); gdirty = 0;
                if (pat_dirty) { pat_dirty = 0; if (pat_bank_save()) say("PATTERNS TOO FULL", ""); } }
            if (udirty || names_dirty || chordmaps_dirty) { user_blob_save(); eng_stamp(); blob_save(4, &eng, sizeof eng); udirty = 0; names_dirty = 0; chordmaps_dirty = 0; }
        }
    }
}
