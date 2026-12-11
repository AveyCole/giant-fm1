/* Giant FM-1: an FM13DS port whose firmware sits behind a small core API (X0X, AMB-1 and LOOM-8: x0_core.h;
 * Melodee: mel_core.h) as a cartridge library. Its frontend (the port's main.c) is not built: this is. Its flash
 * image is kept in a file, restored before it boots, as the 3DS frontend does with the SD card. PFX: x0 or mel. */
#include <stdio.h>
#include <stdlib.h>
#include <stdbool.h>
#include "cart_api.h"
#include CORE_H
#include "wifimidi.h"

/* no Wi-Fi MIDI in VR */
void wm_send_any(uint8_t st, uint8_t d1, uint8_t d2) { (void)st; (void)d1; (void)d2; }
bool wm_poll(uint8_t msg[3]) { (void)msg; return false; }
wm_state_t wm_state(void) { return WM_OFF; }

#define CAT2(a, b) a##_##b
#define CAT(a, b) CAT2(a, b)
#define F(name) CAT(PFX, name)

static int booted;
static float L[1024], R[1024];
static int16_t clip16(float v) { v *= 32767.0f; return (int16_t)(v > 32767 ? 32767 : v < -32768 ? -32768 : v); }

int cart_rate(void) { return (int)RATE; }
void cart_boot(const char *saveFile)
{
	if (booted) return;
	booted = 1;
	FILE *f = saveFile ? fopen(saveFile, "rb") : NULL;
	if (f) {
		static uint8_t img[1u << 21];
		size_t n = fread(img, 1, sizeof img, f);
		fclose(f);
		if (n) F(flash_restore)(img, n);
	}
	BOOT_CALL;
}
void cart_save(const char *saveFile)
{
	size_t n = 0;
	if (!booted) return;
	F(autosave_now)();
	const uint8_t *img = F(flash)(&n);
	FILE *f = saveFile && img ? fopen(saveFile, "wb") : NULL;
	if (f) { fwrite(img, 1, n, f); fclose(f); }
}
void cart_render(int16_t *out, int frames)
{
	while (frames > 0) {
		int n = frames > 1024 ? 1024 : frames;
		F(render)(L, R, (uint32_t)n);
		for (int i = 0; i < n; i++) { out[2 * i] = clip16(L[i]); out[2 * i + 1] = clip16(R[i]); }
		out += 2 * n; frames -= n;
	}
}
void cart_buttons(uint32_t labels) { F(buttons)(labels & 0x3FFFu); }
void cart_keys(uint32_t mask) { F(keys)(mask & ((1u << 27) - 1u)); }
void cart_enc(int role, int n) { if (role >= 0 && role < 7) F(encoder)(role, n); }
void cart_master(uint32_t v) { F(master)(v); }
const uint16_t *cart_screen(void) { return F(screen)(); }
uint32_t cart_lit_buttons(void) { return F(led_buttons)(); }
uint32_t cart_lit_keys(void) { return F(led_keys)(); }
#ifdef HAS_DIM
uint32_t cart_dim_buttons(void) { return F(dim_buttons)(); }
uint32_t cart_dim_keys(void) { return F(dim_keys)(); }
#else
uint32_t cart_dim_buttons(void) { return 0; }
uint32_t cart_dim_keys(void) { return 0; }
#endif
