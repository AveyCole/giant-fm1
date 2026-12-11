// Giant FM-1: the open-source FM-1 firmwares as cartridges. Each one is its own library (cartridges/cart_*.c, built
// from the firmware's sources and its simulated FM-1), loaded when its cartridge goes in. The firmware runs on the
// audio thread, as on the device its audio drives its clock: the panel's changes are handed over there.
#include <dlfcn.h>
#include <math.h>
#include <stdatomic.h>
#include <stdio.h>
#include <string.h>
#include <android/log.h>
#include "firmware.h"

#define LOG(...) __android_log_print(ANDROID_LOG_INFO, "GiantFM1", __VA_ARGS__)

typedef struct {
	const char *lib, *save;
	void *h;
	int (*rate)(void);
	void (*boot)(const char *), (*savef)(const char *);
	void (*render)(int16_t *, int);
	void (*buttons)(uint32_t), (*keys)(uint32_t), (*enc)(int, int), (*master)(uint32_t);
	const uint16_t *(*screen)(void);
	uint32_t (*litB)(void), (*litK)(void), (*dimB)(void), (*dimK)(void);
	void (*keyVel)(int, int);   // (optional: a firmware that reads velocity)
	char savePath[300];
	bool ok;
	// the panel, from the main thread
	atomic_uint btnState, keyState, masterVal;
	atomic_int encAcc[7];
	atomic_int vel[FM1_KEYS], lastVel;   // each key's strike, and the latest (the volume follows it where keyVel is missing)
	float gain;                          // (the audio thread's, gliding to the latest strike's)
	// what the audio thread last gave the firmware
	uint32_t btnSent, keySent, masterSent;
} Open;

// our encoders to the firmwares' roles (panel.c: SELECT, ALGORITHM, PRESETS, KNOB 1-4)
static int role_of(int e) {
	switch (e) {
	case ENC_SELECT: return 0;
	case ENC_ALGORITHM: return 1;
	case ENC_PRESETS: return 2;
	case ENC_K1: case ENC_K2: case ENC_K3: case ENC_K4: return 3 + (e - ENC_K1);
	default: return -1;
	}
}

#define SYM(field, name) do { *(void **)&o->field = dlsym(o->h, name); if (!o->field) { LOG("%s: no %s", o->lib, name); return false; } } while (0)
static bool o_boot(Open *o, const char *dataDir) {
	if (!o->h) {
		o->h = dlopen(o->lib, RTLD_NOW | RTLD_LOCAL);
		if (!o->h) { LOG("dlopen %s: %s", o->lib, dlerror()); return false; }
		SYM(rate, "cart_rate"); SYM(boot, "cart_boot"); SYM(savef, "cart_save"); SYM(render, "cart_render");
		SYM(buttons, "cart_buttons"); SYM(keys, "cart_keys"); SYM(enc, "cart_enc"); SYM(master, "cart_master");
		SYM(screen, "cart_screen"); SYM(litB, "cart_lit_buttons"); SYM(litK, "cart_lit_keys");
		SYM(dimB, "cart_dim_buttons"); SYM(dimK, "cart_dim_keys");
		*(void **)&o->keyVel = dlsym(o->h, "cart_key_vel");
		atomic_store(&o->lastVel, 90); o->gain = 1;
		snprintf(o->savePath, sizeof o->savePath, "%s/%s", dataDir, o->save);
		atomic_store(&o->masterVal, 760);
		o->boot(o->savePath);     // (once: a firmware stays powered while the app runs, pulled out or not)
		LOG("%s: booted at %d Hz", o->lib, o->rate());
		o->ok = true;
	}
	// the panel as it is now: nothing held
	atomic_store(&o->btnState, 0); atomic_store(&o->keyState, 0);
	for (int i = 0; i < 7; i++) atomic_store(&o->encAcc[i], 0);
	return o->ok;
}
static void o_halt(Open *o) {
	if (!o->ok) return;
	atomic_store(&o->btnState, 0); atomic_store(&o->keyState, 0);
	o->buttons(0); o->keys(0); o->btnSent = o->keySent = 0;   // (the audio thread no longer runs it)
	o->savef(o->savePath);
}
static void o_key(Open *o, int k, bool down, int v) {
	if (k < 0 || k >= FM1_KEYS) return;
	if (down) { v = v < 1 ? 1 : v > 127 ? 127 : v; atomic_store(&o->vel[k], v); atomic_store(&o->lastVel, v); }
	if (down) atomic_fetch_or(&o->keyState, 1u << k); else atomic_fetch_and(&o->keyState, ~(1u << k));
}
static void o_button(Open *o, int b, bool down) {
	if (b < 0 || b >= BTN_COUNT) return;
	if (down) atomic_fetch_or(&o->btnState, 1u << b); else atomic_fetch_and(&o->btnState, ~(1u << b));
}
static void o_encoder(Open *o, int e, int d) {
	if (e == ENC_MASTER) {
		int v = (int)atomic_load(&o->masterVal) + d * 40;
		atomic_store(&o->masterVal, (unsigned)(v < 0 ? 0 : v > 1023 ? 1023 : v));
		return;
	}
	int r = role_of(e);
	if (r >= 0) atomic_fetch_add(&o->encAcc[r], d);
}
static void o_draw(Open *o, uint32_t *px) {
	const uint16_t *s = o->ok ? o->screen() : NULL;
	if (!s) { memset(px, 0, SCREEN_W * SCREEN_H * 4); return; }
	for (int i = 0; i < SCREEN_W * SCREEN_H; i++) {
		uint16_t v = (uint16_t)((s[i] >> 8) | (s[i] << 8));   // (the panel's byte order: high byte first)
		uint32_t r = (v >> 11) & 31, g = (v >> 5) & 63, b = v & 31;
		r = r << 3 | r >> 2; g = g << 2 | g >> 4; b = b << 3 | b >> 2;
		px[i] = 0xff000000u | b << 16 | g << 8 | r;
	}
}
static void o_lights(Open *o, PanelLights *L) {
	if (!o->ok) return;
	uint32_t b = o->litB();
	L->btnLit = b & ((1u << BTN_COUNT) - 1);
	L->playGreen = (b >> 14) & 1;
	if (L->playGreen) L->btnLit |= 1u << BTN_PLAY;
	L->btnDim = o->dimB();
	L->keyLit = o->litK() | o->dimK();
}
static void o_audio(Open *o, int16_t *out, int frames) {
	if (!o->ok) { memset(out, 0, (size_t)frames * 4); return; }
	uint32_t b = atomic_load(&o->btnState), k = atomic_load(&o->keyState), m = atomic_load(&o->masterVal);
	if (b != o->btnSent) { o->buttons(b); o->btnSent = b; }
	if (k != o->keySent) {
		if (o->keyVel) for (int i = 0; i < FM1_KEYS; i++) if ((k & ~o->keySent) >> i & 1) o->keyVel(i, atomic_load(&o->vel[i]));
		o->keys(k); o->keySent = k;
	}
	if (m != o->masterSent) { o->master(m); o->masterSent = m; }
	for (int r = 0; r < 7; r++) { int d = atomic_exchange(&o->encAcc[r], 0); if (d) o->enc(r, d); }
	o->render(out, frames);
	if (!o->keyVel) {   // keys that are only up or down: the strike's force sets the volume (90 is as before)
		float target = (float)atomic_load(&o->lastVel) / 90.0f;
		target = target < 0.22f ? 0.22f : target > 1.3f ? 1.3f : target;
		float step = 1.0f / (0.012f * 44100.0f);
		for (int i = 0; i < frames; i++) {
			o->gain += o->gain < target ? fminf(step, target - o->gain) : -fminf(step, o->gain - target);
			for (int c = 0; c < 2; c++) {
				float v = out[2 * i + c] * o->gain;
				out[2 * i + c] = (int16_t)(v > 32767 ? 32767 : v < -32768 ? -32768 : v);
			}
		}
	}
}
static void o_update(Open *o, float dt) { (void)o; (void)dt; }
static void o_suspend(Open *o) { if (o->ok) o->savef(o->savePath); }

#define OPEN_FW(ID, LIB, SAVE, NAME, TAG, CREDIT, SHELL, ACCENT, RATE)                                       \
	static Open ID##_o = { .lib = LIB, .save = SAVE };                                                    \
	static bool ID##_boot(const char *d) { return o_boot(&ID##_o, d); }                                    \
	static void ID##_halt(void) { o_halt(&ID##_o); }                                                       \
	static void ID##_update(float dt) { o_update(&ID##_o, dt); }                                           \
	static void ID##_key(int k, bool d, int v) { o_key(&ID##_o, k, d, v); }                                 \
	static void ID##_button(int b, bool d) { o_button(&ID##_o, b, d); }                                    \
	static void ID##_encoder(int e, int d) { o_encoder(&ID##_o, e, d); }                                   \
	static void ID##_draw(uint32_t *px) { o_draw(&ID##_o, px); }                                           \
	static void ID##_lights(PanelLights *L) { o_lights(&ID##_o, L); }                                      \
	static void ID##_audio(int16_t *out, int n) { o_audio(&ID##_o, out, n); }                              \
	static void ID##_suspend(void) { o_suspend(&ID##_o); }                                                 \
	const Firmware FW_##ID = { .name = NAME, .tagline = TAG, .credit = CREDIT, .art = LIB, .shell = SHELL, .accent = ACCENT, \
		.rate = RATE, .ownsMaster = true, .boot = ID##_boot, .halt = ID##_halt, .update = ID##_update,       \
		.key = ID##_key, .button = ID##_button, .encoder = ID##_encoder, .draw = ID##_draw,                 \
		.lights = ID##_lights, .audio = ID##_audio, .suspend = ID##_suspend };

// Faded Signal FM-1 (Avey Cole's, on Dinghy): the whole firmware, as on the FM-1
OPEN_FW(FADED_SIGNAL, "libcart_fadedsignal.so", "fadedsignal.save", "FADED SIGNAL", "TAPE-WORN SYNTH + GROOVE",
        "AVEY COLE|ON DINGHY||FADED SIGNAL FM-1 3.8|FREE SOFTWARE, GPL-3.0", 0x2b2f4a, 0xf08a5d, 44100)
OPEN_FW(FELUCCA, "libcart_felucca.so", "felucca.nor", "FELUCCA", "SIX ENGINES, FOUR TRACKS",
        "LEO KUROSHITA|HUGELTON INSTRUMENTS||FELUCCA 1.8.4|FREE SOFTWARE, GPL-3.0", 0x1f3b4d, 0x7fd1c1, 44100)
OPEN_FW(JIANT, "libcart_jiant.so", "jiant.nor", "JIANT FM", "BIO-GENERATIVE GROOVEBOX",
        "JUAN JIANT|FORK OF FELUCCA, SONGS|FROM SLOOP||FREE SOFTWARE, GPL-3.0", 0x3d1f1a, 0xff7a4d, 44100)
// from FM13DS (Avey Cole's FM-1 firmware ports for the 3DS): the same ports, with the VR world as their shell
OPEN_FW(SLOOP, "libcart_sloop.so", "sloop.save", "SLOOP", "LIVE GROOVEBOX",
        "ISOD89|BASED ON FELUCCA||SLOOP 2.8.5|VIA FM13DS, GPL-3.0", 0x16302a, 0x9be36b, 44100)
OPEN_FW(HORTATOR, "libcart_hortator.so", "hortator.save", "HORTATOR", "8-TRACK DRUM MACHINE",
        "DEADACTIVE|BASED ON FELUCCA||VIA FM13DS, GPL-3.0", 0x2a2a2a, 0xe04040, 44100)
OPEN_FW(TONITOR, "libcart_tonitor.so", "tonitor.save", "TONITOR", "AMBIENT LAYERS + LOOPERS",
        "NZIMAS|BASED ON FELUCCA||VIA FM13DS, GPL-3.0", 0x24364a, 0x8fb8de, 44100)
OPEN_FW(GHOULBOX, "libcart_ghoulbox.so", "ghoulbox.save", "GHOULBOX", "DUNGEON SYNTH",
        "JASON PERSINGER|BASED ON FELUCCA||GHOULBOX 2.4.1|VIA FM13DS, GPL-3.0", 0x2b1d14, 0xd98a2b, 44100)
OPEN_FW(SKIFF, "libcart_skiff.so", "skiff.save", "SKIFF", "SIX-TRACK GROOVEBOX",
        "ILLUMINUS5|BASED ON FELUCCA||SKIFF 2.7.2|VIA FM13DS, GPL-3.0", 0x1d3a4f, 0x58c4e0, 44100)
OPEN_FW(CORALFLOWER, "libcart_coralflower.so", "coralflower.save", "CORALFLOWER", "CHORDS UNDER A FLOWER",
        "FICUSFICUSOV|BASED ON FELUCCA||CORALFLOWER 0.7.1|VIA FM13DS, GPL-3.0", 0x4a2433, 0xff8fa3, 44100)
OPEN_FW(X0X, "libcart_x0x.so", "x0x.save", "X0X", "909 / 808 / 303 GROOVEBOX",
        "CHARLES VESTAL|FORK OF FELUCCA||X0X 1.3.1|VIA FM13DS, GPL-3.0", 0x3a3020, 0xf0c040, 44100)
OPEN_FW(AMB, "libcart_amb.so", "amb.save", "AMB-1", "GENERATIVE AMBIENT",
        "CHARLES VESTAL|ON FM1-BASE||AMB-1 1.3.3|VIA FM13DS, MPL-2.0", 0x1c2c3c, 0x9fd3c7, 44100)
OPEN_FW(LOOM, "libcart_loom.so", "loom.save", "LOOM-8", "EIGHT-TRACK GROOVEBOX",
        "CHARLES VESTAL|ON FM1-BASE||LOOM-8 0.20.3|VIA FM13DS, GPL-3.0", 0x30243c, 0xc69cff, 44100)
OPEN_FW(MELODEE, "libcart_melodee.so", "melodee.save", "MELODEE", "SYNTH ENGINES + SEQUENCER",
        "KEREM KILIC|ELLIC STUDIO||MELODEE 1.6.1|VIA FM13DS, GPL-3.0", 0x4a2a55, 0xf2b84b, 44100)
OPEN_FW(OBERVAVE, "libcart_obervave.so", "obervave.save", "OBERVAVE", "8-VOICE ANALOG POLYSYNTH",
        "ZVENSON|ON DINGHY||OBERVAVE 3.5.5|VIA FM13DS, GPL-3.0", 0x3b2d1e, 0xe8b070, 44100)
// Expanded open-source firmwares from FirmwareHub / GitHub
OPEN_FW(NIAGARA, "libcart_niagara.so", "niagara.save", "NIAGARA DRIFT", "TWIN DRIFTING DRONES",
        "EVAN YERBURGH|PLAITS BY MUTABLE INSTRUMENTS||NIAGARA DRIFT|FREE SOFTWARE, GPL-3.0", 0x16323a, 0x7ad8e8, 44100)
OPEN_FW(FOMNI, "libcart_fomni.so", "fomni.save", "FOMNI-1", "OMNICHORD CHORD HARP",
        "CHARLES VESTAL|STRUMPLATE + CHORDS||FOMNI-1|FREE SOFTWARE, GPL-3.0", 0x4e4638, 0xe8b448, 44100)
OPEN_FW(GLITCHBOX, "libcart_glitchbox.so", "glitchbox.nor", "GLITCHBOX", "EXPERIMENTAL GLITCH SYNTH",
        "ERIK DE VOS|BASED ON FELUCCA||GLITCHBOX|FREE SOFTWARE, GPL-3.0", 0x1a1c28, 0xff3c78, 44100)
OPEN_FW(MEOW1, "libcart_meow1.so", "meow1-meow.nor", "MEOW-1", "CAT VOCALIZATION SYNTH",
        "JB-INTERACTIVE|BASED ON FELUCCA||MEOW-1|FREE SOFTWARE, GPL-3.0", 0x3a2e38, 0xf2a67a, 44100)
OPEN_FW(BYTEMANIA, "libcart_bytemania.so", "bytemania.save", "BYTEMANIA", "BYTEBEAT ALGO SYNTH",
        "LLOZD|ON DINGHY||BYTEMANIA|FREE SOFTWARE, GPL-3.0", 0x14261c, 0x4cf082, 44100)
OPEN_FW(SID1, "libcart_sid1.so", "sid1.save", "SID-1", "C64 6581/8580 CHIPTUNE",
        "PUTCHDEV|ON DINGHY||SID-1|FREE SOFTWARE, GPL-3.0", 0x262848, 0x7aa4ff, 44100)
OPEN_FW(WITCHBOX, "libcart_witchbox.so", "witchbox.save", "WITCHBOX", "6-TRACK 2-STEP GROOVEBOX",
        "DAVID P RYAN|ON DINGHY||WITCHBOX|FREE SOFTWARE, GPL-3.0", 0x24182a, 0xb870f0, 44100)
OPEN_FW(BIGORNA, "libcart_bigorna.so", "bigorna.nor", "BIGORNA", "INDUSTRIAL / IDM GROOVEBOX",
        "NUNO ZIMAS|6-TRACK DIGITONE-STYLE||BIGORNA|FREE SOFTWARE, GPL-3.0", 0x24262b, 0xff5a2c, 44100)
OPEN_FW(MNM1, "libcart_mnm1.so", "mnm1.save", "MNM-1", "6-TRACK MONOMACHINE SYNTH",
        "SIRPEARSON|MONOMACHINE WORKFLOW||MNM-1|FREE SOFTWARE, GPL-3.0", 0x2e3238, 0xd8d8d0, 44100)
OPEN_FW(BLUEHARE, "libcart_bluehare.so", "bluehare-2.nor", "BLUE HARE", "MULTI-ENGINE TRACKER",
        "TRISTANO SURIANI|BASED ON FELUCCA||BLUE HARE|FREE SOFTWARE, GPL-3.0", 0x1a2844, 0x62a8ff, 44100)
OPEN_FW(GOLANA, "libcart_golana.so", "golana.nor", "GOLANA DZ", "CUSTOM FELUCCA EDITION",
        "DZWERG|BASED ON FELUCCA||GOLANA DZ|FREE SOFTWARE, GPL-3.0", 0x2c2218, 0xe8b848, 44100)
OPEN_FW(WAVELOOP, "libcart_waveloop.so", "waveloop.nor", "WAVELOOP", "WAVETABLE + LOOPER SYNTH",
        "ELI7VH|BASED ON FELUCCA||WAVELOOP|FREE SOFTWARE, GPL-3.0", 0x162e34, 0x48e0d0, 44100)
OPEN_FW(CESARI, "libcart_cesari.so", "cesari-2.nor", "CESARI", "EXPRESSIVE FELUCCA FORK",
        "BRIWIL|BASED ON FELUCCA||CESARI|FREE SOFTWARE, GPL-3.0", 0x382024, 0xf07868, 44100)
OPEN_FW(SIMORGH, "libcart_simorgh.so", "simorgh-santur.nor", "SIMORGH", "MICROTONAL / WORLD SYNTH",
        "RUNESTONE74|BASED ON FELUCCA||SIMORGH|FREE SOFTWARE, GPL-3.0", 0x2a1c36, 0xe89840, 44100)
OPEN_FW(MINITONE, "libcart_minitone.so", "minitone.nor", "MINI-TONE", "FM DRUM + POLYSYNTH",
        "ELDONTYRELLCORP|BASED ON FELUCCA||MINI-TONE|FREE SOFTWARE, GPL-3.0", 0x2e2a24, 0xf0c850, 44100)
// Wave 3 open-source firmwares
OPEN_FW(MAKU, "libcart_maku.so", "maku.nor", "MAKU", "CUSTOM FELUCCA GROOVEBOX",
        "OKUMURARI2|BASED ON FELUCCA||MAKU|FREE SOFTWARE, GPL-3.0", 0x242038, 0xc888ff, 44100)
OPEN_FW(PELUCCO, "libcart_pelucco.so", "pelucco.nor", "PELUCCO", "CUSTOM FELUCCA SYNTH",
        "GADLELE|BASED ON FELUCCA||PELUCCO|FREE SOFTWARE, GPL-3.0", 0x1d3428, 0x82e088, 44100)
OPEN_FW(TUNA, "libcart_tuna.so", "tuna.nor", "TUNA", "SYNTH + TUNER EDITION",
        "DELIRIOUX|BASED ON FELUCCA||TUNA|FREE SOFTWARE, GPL-3.0", 0x183042, 0x4fd4f0, 44100)
OPEN_FW(YANFEI, "libcart_yanfei.so", "yanfei.nor", "YANFEI", "EXPRESSIVE SYNTH FORK",
        "IZUMOE|BASED ON FELUCCA||YANFEI|FREE SOFTWARE, GPL-3.0", 0x441c24, 0xff6e68, 44100)
OPEN_FW(PATRICKTRONICS, "libcart_patricktronics.so", "patricktronics.nor", "PATRICKTRONICS", "SYNTH + SEQUENCER MOD",
        "GAUMONDP|BASED ON FELUCCA||PATRICKTRONICS|FREE SOFTWARE, GPL-3.0", 0x222c3a, 0xf2b44c, 44100)
OPEN_FW(TRIBE, "libcart_tribe.so", "tribe.save", "FM1-TRIBE", "ELECTRIBE-STYLE GROOVEBOX",
        "APIEL|STEP SEQUENCER + SYNTH||FM1-TRIBE|FREE SOFTWARE, GPL-3.0", 0x341c2c, 0xff5298, 44100)
OPEN_FW(DUB1, "libcart_dub1.so", "dub1.save", "DUB-1", "DUB DELAY + GROOVEBOX",
        "SBEGUERIA|DUB ECHO + BASS||DUB-1|FREE SOFTWARE, GPL-3.0", 0x1e2c1c, 0xf0c430, 44100)
OPEN_FW(LCD4, "libcart_lcd4.so", "lcd4.save", "LCD-4", "4-TRACK LCD GROOVEBOX",
        "DEVRVEGA|4-TRACK PORTABLE||LCD-4|FREE SOFTWARE, GPL-3.0", 0x2c3428, 0x9ad878, 44100)
OPEN_FW(CRT4, "libcart_crt4.so", "crt4.save", "CRT-4", "4-TRACK RETRO CRT SYNTH",
        "DEVRVEGA|PHOSPHOR CRT 4-TRACK||CRT-4|FREE SOFTWARE, GPL-3.0", 0x1c2026, 0x58e8b0, 44100)
OPEN_FW(FM18P, "libcart_fm18p.so", "fm18p.save", "FM1-8P", "ANALOG-STYLE POLYSYNTH",
        "ERIC DAHL|32 JX-8P-STYLE TONES||FM1-8P|FREE SOFTWARE, GPL-3.0", 0x1a1d24, 0xff8a3c, 44100)
