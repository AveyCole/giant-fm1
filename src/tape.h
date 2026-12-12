// Giant FM-1: the four-track tape deck. It records what comes out of the pedalboard onto any of four tracks and plays
// them back under what you play live (so you can play along and record more). SAVE writes the takes to WAV files.
#pragma once
#include <stdbool.h>
#include <stdint.h>

#define TAPE_TRACKS 4
#define TAPE_SECONDS 180
enum { TAPE_STOP, TAPE_PLAY, TAPE_REC };
enum { TAPE_CMD_NONE, TAPE_CMD_STOP, TAPE_CMD_PLAY, TAPE_CMD_REC, TAPE_CMD_REW };

void tape_init(int rate, const char *dir);        // dir: where the recordings folder goes
void tape_cmd(int cmd);
void tape_arm(int t, bool on);
bool tape_armed(int t);
void tape_level(int t, float v);                  // 0..1 (0.8: as recorded)
int tape_state(void);
float tape_pos(void), tape_len(void);             // seconds
float tape_track_len(int t);
float tape_meter(int t);                          // 0..1, the track's level just now (falls back slowly)
int tape_save(void);                              // writes the WAVs (in the background): files it will write, or -1 (nothing to save / busy)
const char *tape_status(void);                    // what the last save did ("" when there's nothing to say)
const char *tape_folder(void);
void tape_process(int16_t *io, int frames);       // the audio thread, after the pedalboard
