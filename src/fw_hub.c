// Giant FM-1: the Firmware Hub's cartridge. One cartridge, its name and package whatever was last chosen on the hub
// screen (hub.c): the package (.fwsc, the FM-1's own firmware file) runs unchanged in fm1-emu, Joakim Eriksson's FM-1
// emulator (MIT), built into libcart_fwsc.so (cartridges/fwsc). Each insertion powers the emulated FM-1 on with the
// package; pulling it out powers it off, keeping what the firmware wrote to its flash in <dataDir>/hub/<id>.flash.
#include <dlfcn.h>
#include <stdatomic.h>
#include <stdio.h>
#include <string.h>
#include <android/log.h>
#include "firmware.h"
#include "fw_hub.h"

#define LOG(...) __android_log_print(ANDROID_LOG_INFO, "GiantFM1", __VA_ARGS__)

static struct {
	void *h;
	int (*package)(const char *);
	void (*boot)(const char *), (*halt)(void), (*render)(int16_t *, int);
	void (*buttons)(uint32_t), (*keys)(uint32_t), (*enc)(int, int), (*master)(uint32_t), (*keyVel)(int, int);
	const uint16_t *(*screen)(void);
	uint32_t (*litB)(void), (*litK)(void), (*dimB)(void), (*dimK)(void);
	float (*speed)(void);
	int (*halted)(char *, int);
	bool loaded, running;
	char pkg[400], save[400];
	char name[48], tagline[48], credit[400];
	atomic_uint btnState, keyState, masterVal;
	atomic_int encAcc[7], vel[FM1_KEYS];
	uint32_t btnSent, keySent, masterSent;
} H;

static bool load(void) {
	if (H.loaded) return true;
	H.h = dlopen("libcart_fwsc.so", RTLD_NOW | RTLD_LOCAL);
	if (!H.h) { LOG("hub cart: %s", dlerror()); return false; }
#define S(f, n) if (!(*(void **)&H.f = dlsym(H.h, n))) { LOG("hub cart: no %s", n); return false; }
	S(package, "cart_package") S(boot, "cart_boot") S(halt, "cart_halt_machine") S(render, "cart_render")
	S(buttons, "cart_buttons") S(keys, "cart_keys") S(enc, "cart_enc") S(master, "cart_master") S(keyVel, "cart_key_vel")
	S(screen, "cart_screen") S(litB, "cart_lit_buttons") S(litK, "cart_lit_keys") S(dimB, "cart_dim_buttons")
	S(dimK, "cart_dim_keys") S(speed, "cart_speed") S(halted, "cart_halted")
#undef S
	H.loaded = true;
	return true;
}

static int role_of(int e) {
	switch (e) {
	case ENC_SELECT: return 0;
	case ENC_ALGORITHM: return 1;
	case ENC_PRESETS: return 2;
	case ENC_K1: case ENC_K2: case ENC_K3: case ENC_K4: return 3 + (e - ENC_K1);
	default: return -1;
	}
}

static bool hb_boot(const char *dataDir) {
	(void)dataDir;
	if (!H.pkg[0] || !load()) return false;
	if (H.package(H.pkg)) { LOG("hub cart: can't read %s", H.pkg); return false; }
	atomic_store(&H.btnState, 0); atomic_store(&H.keyState, 0);
	for (int i = 0; i < 7; i++) atomic_store(&H.encAcc[i], 0);
	if (!atomic_load(&H.masterVal)) atomic_store(&H.masterVal, 760);
	H.btnSent = H.keySent = 0; H.masterSent = ~0u;
	H.boot(H.save);
	H.running = true;
	LOG("hub cart: %s powered on", H.name);
	return true;
}
static void hb_halt(void) {
	if (!H.running) return;
	H.running = false;
	H.halt();   // (its flash saved)
	LOG("hub cart: %s powered off", H.name);
}
static void hb_update(float dt) { (void)dt; }
static void hb_key(int k, bool down, int v) {
	if (k < 0 || k >= FM1_KEYS) return;
	if (down) { atomic_store(&H.vel[k], v < 1 ? 1 : v > 127 ? 127 : v); atomic_fetch_or(&H.keyState, 1u << k); }
	else atomic_fetch_and(&H.keyState, ~(1u << k));
}
static void hb_button(int b, bool down) {
	if (b < 0 || b >= BTN_COUNT) return;
	if (down) atomic_fetch_or(&H.btnState, 1u << b); else atomic_fetch_and(&H.btnState, ~(1u << b));
}
static void hb_encoder(int e, int d) {
	if (e == ENC_MASTER) {
		int v = (int)atomic_load(&H.masterVal) + d * 40;
		atomic_store(&H.masterVal, (unsigned)(v < 0 ? 0 : v > 1023 ? 1023 : v));
		return;
	}
	int r = role_of(e);
	if (r >= 0) atomic_fetch_add(&H.encAcc[r], d);
}
static void hb_draw(uint32_t *px) {
	const uint16_t *s = H.running ? H.screen() : NULL;
	if (!s) { memset(px, 0, SCREEN_W * SCREEN_H * 4); return; }
	for (int i = 0; i < SCREEN_W * SCREEN_H; i++) {
		uint16_t v = (uint16_t)((s[i] >> 8) | (s[i] << 8));
		uint32_t r = (v >> 11) & 31, g = (v >> 5) & 63, b = v & 31;
		r = r << 3 | r >> 2; g = g << 2 | g >> 4; b = b << 3 | b >> 2;
		px[i] = 0xff000000u | b << 16 | g << 8 | r;
	}
}
static void hb_lights(PanelLights *L) {
	if (!H.running) return;
	uint32_t b = H.litB();
	L->btnLit = b & ((1u << BTN_COUNT) - 1);
	L->playGreen = (b >> 14) & 1;
	if (L->playGreen) L->btnLit |= 1u << BTN_PLAY;
	L->btnDim = H.dimB();
	L->keyLit = H.litK() | H.dimK();
}
static void hb_audio(int16_t *out, int frames) {
	if (!H.running) { memset(out, 0, (size_t)frames * 4); return; }
	uint32_t b = atomic_load(&H.btnState), k = atomic_load(&H.keyState), m = atomic_load(&H.masterVal);
	if (b != H.btnSent) { H.buttons(b); H.btnSent = b; }
	if (k != H.keySent) {
		for (int i = 0; i < FM1_KEYS; i++) if ((k & ~H.keySent) >> i & 1) H.keyVel(i, atomic_load(&H.vel[i]));
		H.keys(k); H.keySent = k;
	}
	if (m != H.masterSent) { H.master(m); H.masterSent = m; }
	for (int r = 0; r < 7; r++) { int d = atomic_exchange(&H.encAcc[r], 0); if (d) H.enc(r, d); }
	H.render(out, frames);
}
static void hb_suspend(void) {}

Firmware FW_HUB = { .name = H.name, .tagline = H.tagline, .credit = H.credit, .art = NULL, .shell = 0x23303a, .accent = 0x5cc9b5,
	.rate = 44100, .ownsMaster = true, .boot = hb_boot, .halt = hb_halt, .update = hb_update, .key = hb_key,
	.button = hb_button, .encoder = hb_encoder, .draw = hb_draw, .lights = hb_lights, .audio = hb_audio, .suspend = hb_suspend };

void fw_hub_set(const char *pkg, const char *save, const char *name, const char *tagline, const char *credit,
                uint32_t shell, uint32_t accent) {
	snprintf(H.pkg, sizeof H.pkg, "%s", pkg);
	snprintf(H.save, sizeof H.save, "%s", save);
	snprintf(H.name, sizeof H.name, "%s", name);
	snprintf(H.tagline, sizeof H.tagline, "%s", tagline);
	snprintf(H.credit, sizeof H.credit, "%s", credit);
	FW_HUB.shell = shell; FW_HUB.accent = accent;
}
bool fw_hub_ready(void) { return H.pkg[0] != 0; }
float fw_hub_speed(void) { return H.running && H.speed ? H.speed() : 0; }
bool fw_hub_halted(char *why, int n) { return H.running && H.halted && H.halted(why, n); }
