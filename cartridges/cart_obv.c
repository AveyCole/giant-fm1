/* Giant FM-1: a firmware built on Dinghy, run on its host build's fake FM-1 (tests/host.c), as a cartridge library:
 * OberVave (FM13DS's ports/obervave: obv_core.c) and Faded Signal FM-1 (third_party/fadedsignal-fm1, its tests/host.c
 * replaced by the same j3_ functions). As in the OberVave 3DS frontend: app_main runs on its own thread holding the device, and lets go of it in each
 * platform_poll (j3_poll here) so the audio can render a block. */
#include <stdio.h>
#include <stdbool.h>
#include <string.h>
#include <time.h>
#include <pthread.h>
#include <stdatomic.h>
#include "cart_api.h"
#ifndef CART_NO_WM
#include "wifimidi.h"
void wm_send_any(uint8_t st, uint8_t d1, uint8_t d2) { (void)st; (void)d1; (void)d2; }
bool wm_poll(uint8_t msg[3]) { (void)msg; return false; }
wm_state_t wm_state(void) { return WM_OFF; }
#endif

void j3_app_main(void);
void j3_audio(int32_t *blk);
uint32_t j3_half_frames(void);
void j3_keys(uint32_t mask);
void j3_button(uint32_t b, int down);
void j3_enc(uint32_t e, int32_t steps);
const uint16_t *j3_fb(void);
uint64_t j3_leds(void), j3_glow(void);
void *j3_store(uint32_t i, uint32_t *size);

static pthread_mutex_t dev = PTHREAD_MUTEX_INITIALIZER;
static pthread_t app;
static int booted;
static atomic_uint btn_state, key_state, master = 1023;
static atomic_int enc_acc[7];
static uint32_t btn_sent;
static uint64_t t0;
static uint16_t scr[240 * 240];
static atomic_ullong leds, glow;
static uint64_t now_ms(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (uint64_t)t.tv_sec * 1000u + (uint64_t)t.tv_nsec / 1000000u; }

static uint32_t to_obv(uint32_t labels)   /* labels FX..REC, OCT-, OCT+ -> BTN_*: OCT- OCT+ FX .. REC */
{
	uint32_t m = 0;
	for (uint32_t b = 0; b < 14; b++) if ((labels >> b) & 1u) m |= 1u << (b < 12 ? b + 2 : b - 12);
	return m;
}
static uint32_t from_obv(uint64_t m)
{
	uint32_t l = 0;
	for (uint32_t b = 0; b < 14; b++) if ((m >> (b < 12 ? b + 2 : b - 12)) & 1u) l |= 1u << b;
	return l;
}
uint32_t j3_poll(void)                    /* the app thread's turn: input in, screen out, then the audio's turn */
{
	static uint64_t last_scr;
	uint32_t want = to_obv(atomic_load(&btn_state)), d = want & ~btn_sent, u = btn_sent & ~want;
	for (uint32_t b = 0; b < 14; b++) { if (d >> b & 1u) j3_button(b, 1); if (u >> b & 1u) j3_button(b, 0); }
	btn_sent = want;
	j3_keys(atomic_load(&key_state));
	for (int r = 0; r < 7; r++) {         /* roles SELECT ALGO PRESETS K1..K4 -> ENC_*: SELECT ALGO K1..K4 PRESETS */
		int n = atomic_exchange(&enc_acc[r], 0);
		if (n) j3_enc(r == 2 ? 6u : r >= 3 ? (uint32_t)(r - 1) : (uint32_t)r, n);
	}
	uint64_t now = now_ms();
	if (now - last_scr >= 16) {
		last_scr = now;
		const uint16_t *fb = j3_fb();   /* (the host keeps it in native order; the panel's is high byte first) */
		for (int i = 0; i < 240 * 240; i++) scr[i] = (uint16_t)(fb[i] >> 8 | fb[i] << 8);
		atomic_store(&leds, j3_leds()); atomic_store(&glow, j3_glow());
	}
	pthread_mutex_unlock(&dev);
	struct timespec ts = { 0, 1000000 };
	nanosleep(&ts, NULL);
	pthread_mutex_lock(&dev);
	return (uint32_t)(now_ms() - t0);
}
static void *app_main_thread(void *a) { (void)a; pthread_mutex_lock(&dev); j3_app_main(); return NULL; }

int cart_rate(void) { return 44100; }
void cart_boot(const char *saveFile)
{
	if (booted) return;
	booted = 1;
	FILE *f = saveFile ? fopen(saveFile, "rb") : NULL;
	if (f) {
		for (uint32_t k = 0; k < 3; k++) { uint32_t n; void *p = j3_store(k, &n); if (fread(p, 1, n, f) != n) memset(p, 0, n); }
		fclose(f);
	}
	t0 = now_ms();
	pthread_create(&app, NULL, app_main_thread, NULL);
}
void cart_save(const char *saveFile)
{
	if (!booted) return;
	pthread_mutex_lock(&dev);
	FILE *f = saveFile ? fopen(saveFile, "wb") : NULL;
	if (f) { for (uint32_t k = 0; k < 3; k++) { uint32_t n; const void *p = j3_store(k, &n); fwrite(p, 1, n, f); } fclose(f); }
	pthread_mutex_unlock(&dev);
}
void cart_render(int16_t *out, int frames)
{
	static int32_t blk[2 * 512];
	static int16_t q[2 * 512];
	static int qn, qp;
	uint32_t hf = j3_half_frames();
	while (frames > 0) {
		if (qn == 0) {
			uint32_t m = atomic_load(&master), g = ((m > 1023 ? 1024 : m) * (m > 1023 ? 1024 : m)) >> 8;
			pthread_mutex_lock(&dev);
			j3_audio(blk);
			pthread_mutex_unlock(&dev);
			for (uint32_t i = 0; i < 2 * hf; i++) { int32_t v = (blk[i] * (int32_t)g) >> 12; q[i] = (int16_t)(v > 32767 ? 32767 : v < -32767 ? -32767 : v); }
			qn = (int)hf; qp = 0;
		}
		int n = frames < qn ? frames : qn;
		memcpy(out, q + 2 * qp, (size_t)n * 4);
		out += 2 * n; frames -= n; qn -= n; qp += n;
	}
}
void cart_buttons(uint32_t labels) { atomic_store(&btn_state, labels); }
void cart_keys(uint32_t mask) { atomic_store(&key_state, mask & 0x7FFFFFFu); }
void cart_enc(int role, int n) { if (role >= 0 && role < 7) atomic_fetch_add(&enc_acc[role], n); }
void cart_master(uint32_t v) { atomic_store(&master, v); }
const uint16_t *cart_screen(void) { return scr; }
uint32_t cart_lit_buttons(void) { return from_obv(atomic_load(&leds)); }
uint32_t cart_lit_keys(void) { return (uint32_t)(atomic_load(&leds) >> 14) & 0x7FFFFFFu; }
uint32_t cart_dim_buttons(void) { return from_obv(atomic_load(&glow)); }
uint32_t cart_dim_keys(void) { return (uint32_t)(atomic_load(&glow) >> 14) & 0x7FFFFFFu; }
