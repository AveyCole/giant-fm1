// Giant FM-1: what a firmware cartridge is. The FM-1 hands a firmware its controls and its screen; the firmware
// makes the sound. To add one: write fw_<name>.c with a Firmware, and list it in g_firmwares (firmware.c).
#pragma once
#include <stdint.h>
#include <stdbool.h>

#define SCREEN_W 240
#define SCREEN_H 240
#define FM1_KEYS 27          // F3 to G5, as on the FM-1: 16 white keys in front, 11 black keys in a row behind

// the FM-1's buttons, in the panel's order: the two rows on the right, then OCT- and OCT+ under the knobs
enum {
	BTN_FX, BTN_SCL, BTN_ENV, BTN_LFO, BTN_EDIT, BTN_GLO,
	BTN_HOME, BTN_SAVE, BTN_ARP, BTN_SEQ, BTN_PLAY, BTN_REC,
	BTN_OCTDN, BTN_OCTUP,
	BTN_COUNT
};
// the encoders. MASTER is the FM-1's volume: the world applies it, unless the firmware takes it itself
enum { ENC_PRESETS, ENC_ALGORITHM, ENC_SELECT, ENC_K1, ENC_K2, ENC_K3, ENC_K4, ENC_MASTER, ENC_COUNT };

extern const char *const BTN_NAME[BTN_COUNT];
extern const char *const ENC_NAME[ENC_COUNT];

static inline bool fm1_is_white(int k) { int pc = (k + 5) % 12; return pc == 0 || pc == 2 || pc == 4 || pc == 5 || pc == 7 || pc == 9 || pc == 11; }

// what the firmware wants lit on the panel, read each frame
typedef struct {
	uint32_t btnLit;          // bit b: button b's light is on
	uint32_t btnDim;          // bit b: a dim glow
	uint32_t keyLit;          // bit k: key k glows (steps, latched FX)
	uint32_t keyLit2;         // bit k: key k glows in the second colour (the playhead)
	bool     playGreen;       // PLAY's light is green (playing) rather than its usual colour
} PanelLights;

typedef struct Firmware {
	const char *name;         // on the cartridge
	const char *tagline;      // under it
	const char *credit;       // who made it, and its licence (shown on the cartridge's back)
	const char *art;          // its library's name: its box art in cart_art.bin (NULL: none)
	uint32_t    shell;        // the cartridge's colour, 0xRRGGBB
	uint32_t    accent;       // its label stripe
	int         rate;         // its sample rate (Hz)
	bool        ownsMaster;   // it takes MASTER itself (the world leaves the volume alone)
	bool (*boot)(const char *dataDir);   // inserted: start (dataDir: where it may keep files). false: it can't run
	void (*halt)(void);                  // pulled out: stop every sound, save what needs saving
	void (*update)(float dt);            // each frame, on the main thread
	void (*key)(int key, bool down, int velocity);   // key 0..26 from F3; velocity 1..127
	void (*button)(int btn, bool down);
	void (*encoder)(int enc, int delta); // detents, + clockwise
	void (*draw)(uint32_t *px);          // the 240x240 screen, 0xAABBGGRR
	void (*lights)(PanelLights *out);
	void (*audio)(int16_t *out, int frames);   // the audio thread: interleaved stereo at its rate
	void (*suspend)(void);               // optional: the app is going away; keep its work (the audio is held off)
} Firmware;

extern const Firmware *const g_firmwares[];
extern const int g_firmware_count;
