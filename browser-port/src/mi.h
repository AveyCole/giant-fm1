// Giant FM-1: three more instruments in the room, on Mutable Instruments' open module code (MIT, Emilie Gillet):
// the synth bed (Plaits' engines), the Loom (Rings' resonator) and the Swarm (Clouds' granular processor).
// The game thread sets parameters and strikes; the audio thread renders. Plain C for world.c.
#pragma once
#include <stdbool.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

bool mi_prepare_hit(const char *path,const char *name);
int mi_commit_hit(void);
int mi_import_start(int slot,int maxFrames);
int mi_import_poll(int16_t **pcm);
void mi_samples(const char *dir);
int mi_sample_count(void);
const char *mi_sample_name(int slot);
int mi_restore_sample(const char *name);
int mi_has_sample(int slot);
void mi_volume(int channel,float gain);
void mi_init(void);
void mi_drum_shift(int track,int machine,const unsigned char *param,float velocity,int semitones);
void mi_drum_hit(int track,int machine,const unsigned char *param,float velocity);
void mi_drum_block(float *stereo); // 16 stereo frames at 32 kHz
// the audio thread, 32 kHz stereo: adds the bed and the Loom to io, then the Swarm takes in all of it (and gives
// back its grains mixed in)
// Channels 0..3 are Meridian, Loom, Swarm return and FM-1.
void mi_route(int channel, int connected);
void mi_split(int16_t *io, int frames, float *dry);
void mi_process(int16_t *io, int frames);

// the bed: 4 voices of Plaits
#define MI_BED_VOICES 4
#define MI_BED_ENGINES 24
const char *mi_bed_engine_name(int engine);
void mi_bed_params(int engine, float harmonics, float timbre, float morph, float decay, float colour);
void mi_bed_note(int key, float note, float vel);   // a key down (key: anything stable, for its note off)
void mi_bed_off(int key);
float mi_bed_level(void);

// the Loom: Rings
enum { MI_LOOM_MODAL, MI_LOOM_SYMPATHETIC, MI_LOOM_STRING, MI_LOOM_FM, MI_LOOM_CHORDS, MI_LOOM_STRING_REVERB, MI_LOOM_MODELS };
const char *mi_loom_model_name(int model);
void mi_loom_params(int model, float structure, float brightness, float damping, int polyphony);
void mi_loom_strike(float note, float position, float vel);   // note: midi note; position 0..1 along the thread
void mi_loom_mute(float amount);                              // a hand laid on the threads: 0 .. 1
float mi_loom_level(void);

// the Swarm: Clouds (always listening to the room)
void mi_swarm_params(float position, float size, float pitch, float density, float texture,
                     float wet, float spread, float feedback, float reverb, bool freeze);
void mi_jam_mode(bool enabled);
void mi_jam_mix(int16_t *io,int frames);
float mi_swarm_level(void);
float mi_swarm_in_level(void);

#ifdef __cplusplus
}
#endif
