// Giant FM-1: the pedalboard's effects. Six pedals, chained in the order they sit on the board (slots left to right),
// after the FM-1's MASTER. The main thread sets knobs, footswitches and the order; the audio thread runs the chain.
#pragma once
#include <stdbool.h>
#include <stdint.h>

#define FX_PEDALS 6
#define FX_SLOTS 7
#define FX_KNOBS 4
enum { FX_DRIVE, FX_CHORUS, FX_PHASER, FX_DELAY, FX_TAPE, FX_NEBULA };
typedef struct {
	const char *name, *knob[FX_KNOBS];
	int nknob;
	uint32_t color, ink;        // the enclosure's paint, its lettering (0xRRGGBB)
	float def[FX_KNOBS];        // where the knobs start (0..1)
	bool trails;                // a delay or reverb: switched off, what's ringing rings out
} FxInfo;
extern const FxInfo FX_INFO[FX_PEDALS];

void fx_init(int rate);
void fx_set(int pedal, int knob, float v);       // 0..1
void fx_on(int pedal, bool on);
void fx_order(const int slots[FX_SLOTS]);        // which pedal sits in each slot (-1: none)
void fx_process(int16_t *io, int frames);        // the audio thread: stereo, in place
