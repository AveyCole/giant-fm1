/* Giant FM-1: an FM13DS kit port (the 3DS kit's firmware side: kit/core, kit/hal3ds, the port's generated
 * fel_unity.c) as a cartridge library. Where the 3DS shell (kit/shell/fel_shell.c) drove fel_api.h, this does:
 * the firmware's main-loop pass every 16 ms of audio, its audio in 32-frame blocks, the panel by label. */
#include "cart_api.h"
#include <stdio.h>
#include <string.h>
#include <android/log.h>
void fel_trace(const char *msg) { __android_log_print(ANDROID_LOG_INFO, "GiantFM1", "%s: %s", FEL_TITLE, msg); }
#include <stdlib.h>
#include <stdint.h>
#include <math.h>
/* the firmware brings its own memset / memcpy / memcmp (libc.c, 32-bit lengths): under its own names here */
#define memset fel_fw_memset
#define memcpy fel_fw_memcpy
#define memcmp fel_fw_memcmp
#include KIT_UNITY

static int booted;
static uint32_t splash_ms, frame_acc;
static int16_t q[2 * 2048];
static int qn;

int cart_rate(void) { return fel_sample_rate(); }
void cart_boot(const char *saveFile)
{
	(void)saveFile;   /* (its flash is FEL_SD_DIR/flash.bin, as on the 3DS) */
	if (booted) return;
	booted = 1;
	fel_init();
	fel_set_master(2600);
	fel_set_batt(580);
	splash_ms = 1400;
}
void cart_save(const char *saveFile) { (void)saveFile; if (booted) { fel_save_now(); fel_flash_sync(); } }
void cart_render(int16_t *out, int frames)
{
	int rate = fel_sample_rate();
	while (frames > 0) {
		if (qn == 0) {
			fel_render_audio(q, 256);
			qn = 256;
			frame_acc += 256u * 1000u;
			while (frame_acc >= 16u * (uint32_t)rate) {   /* a main-loop pass every 16 ms */
				frame_acc -= 16u * (uint32_t)rate;
				if (splash_ms) { splash_ms = splash_ms > 16 ? splash_ms - 16 : 0; if (!splash_ms) fel_splash_done(); }
				fel_frame();
			}
		}
		int n = frames < qn ? frames : qn;
		memcpy(out, q + 2 * (256 - qn), (size_t)n * 4);
		out += 2 * n; frames -= n; qn -= n;
	}
}
static uint32_t lbl_to_matrix(uint32_t labels)
{
	uint32_t m = 0;
	for (int b = 0; b < FB_N; b++) if ((labels >> b) & 1u) { int id = fel_panel_btn(b); if (id >= 0) m |= 1u << id; }
	return m;
}
static uint32_t vr_btn, vr_keys;
void cart_buttons(uint32_t labels) { vr_btn = lbl_to_matrix(labels); fel_set_input(vr_btn, vr_keys); }
void cart_keys(uint32_t mask) { vr_keys = mask & ((1u << 27) - 1u); fel_set_input(vr_btn, vr_keys); }
void cart_enc(int role, int n) { int e = fel_enc_role(role); if (e >= 0) fel_enc_add(e, n * fel_enc_dir(role)); }
void cart_master(uint32_t v) { if (v > 1023u) v = 1023u; fel_set_master((uint16_t)((v * v) >> 8)); }
const uint16_t *cart_screen(void) { return fel_display_fb(); }
static uint32_t leds(int want, int keys)
{
	uint32_t m = 0;
	if (keys) { for (int k = 0; k < 27; k++) if (fel_led(14 + k) == want) m |= 1u << k; }
	else for (int b = 0; b < FB_N; b++) { int id = fel_panel_btn(b); if (id >= 0 && fel_led(id) == want) m |= 1u << b; }
	return m;
}
uint32_t cart_lit_buttons(void) { return leds(2, 0); }
uint32_t cart_lit_keys(void) { return leds(2, 1); }
uint32_t cart_dim_buttons(void) { return leds(1, 0); }
uint32_t cart_dim_keys(void) { return leds(1, 1); }
