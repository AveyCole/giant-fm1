// Giant FM-1: the room, the giant FM-1, the Firmware Hub screen and its tube, and what the hands do to them
#pragma once
#include <stdint.h>
#include <stdbool.h>
#include "vmath.h"

typedef struct {
	bool  valid;
	V3    gripPos, aimPos;   // in the world (the rig applied)
	Q4    gripRot, aimRot;
	float trigger, squeeze;
	float stickX, stickY;
	bool  btnLower, btnUpper, menu, toss, tap;   // A / X and B / Y
	uint8_t drumTarget;  // one-based avatar zone under the desktop cursor
	bool  tracked;              // a real hand (hand tracking), not a controller: then joint[] holds it
	V3    joint[26];            // XR_EXT_hand_tracking's joints (0 palm, 1 wrist, 2-5 thumb .. 21-25 little), as gripPos
} HandIn;

typedef struct { float amp, sec; } Haptic;

void world_load_size(void);
void world_init(const char *dataDir);
// the play space's offset in the world: world = rigPos + rigRot * stage
void world_height(float dt, float eyeY, bool pressed);
void world_rig(V3 *pos, Q4 *rot);
// hands in stage space; head in stage space. haptics out: one buzz a hand, or amp 0
void world_update(float dt, const HandIn stageHands[2], V3 headPos, Q4 headRot, Haptic out[2]);
void world_render(void);
bool world_hand_empty(int hand);              // no mallet in that hand (a tracked hand then points; with one, it holds it)
void world_audio(int16_t *out, int frames);   // the audio thread, 32 kHz stereo
void world_pause(void);                       // the app is going to the background

// for the scripted preview: where a control's top is in the world, and a cartridge sent to the slot
enum { TGT_KEY, TGT_BUTTON, TGT_ENCODER, TGT_SHELF_CART, TGT_SLOT };
V3   world_target(int kind, int idx);
void world_debug_insert(int cart);
const char *world_debug_hub(const char *id);   // a Firmware Hub firmware fetched and sent down the tube ("" or why not)
void world_debug_hubtap(float u, float v);      // a tap on the hub screen (0..1 from its top left)
void world_debug_mallet(int hand, int kind);
void world_debug_balls(int n);
void world_debug_logvel(void);     // (the preview: log each mallet strike's velocity, and the lying mallets)
void world_debug_shake(float t);   // (the preview: shake the FM-1 side to side, t seconds into the shake)
void world_debug_tape(int button);   // (the preview: press a tape deck button: 0 REW 1 STOP 2 PLAY 3 REC 4 SAVE 5.. ARM)
void world_debug_pc(int openKb, const char *type);   // (the preview: the glass keyboard open, text typed into the browser)
void world_debug_toys(int walkers, int sync, int openPanel);   // (the preview: walkers on the keys, ball sync, the settings panel)                 // (the preview: drop n balls over the keys)
int world_debug_laser(int hand);              // (the preview: what that hand's laser points at, kind * 100 + index)   // (the preview: give a hand a chord mallet)
