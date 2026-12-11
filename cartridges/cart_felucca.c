/* Giant FM-1: Felucca, or a fork of it that keeps its browser emulator (JIANT), as a cartridge library.
 * CART_WEB names the emulator's file; everything of the firmware comes in through it. */
#include <stdio.h>
#include <stdlib.h>
#include "cart_api.h"
#include CART_WEB

static int16_t clip16(float v) { v *= 32767.0f; return (int16_t)(v > 32767 ? 32767 : v < -32768 ? -32768 : v); }

int cart_rate(void) { return (int)web_sample_rate(); }
void cart_boot(const char *saveFile)
{
	web_nor_erase();
	FILE *f = saveFile ? fopen(saveFile, "rb") : NULL;
	if (f) { fread(web_nor(), 1, web_nor_size(), f); fclose(f); }
	web_boot();
}
void cart_save(const char *saveFile)
{
	FILE *f = saveFile ? fopen(saveFile, "wb") : NULL;
	if (f) { fwrite(web_nor(), 1, web_nor_size(), f); fclose(f); }
}
void cart_render(int16_t *out, int frames)
{
	while (frames > 0) {
		int n = frames > 1024 ? 1024 : frames;
		web_render((uint32_t)n);
		float *l = web_out_l(), *r = web_out_r();
		for (int i = 0; i < n; i++) { out[2 * i] = clip16(l[i]); out[2 * i + 1] = clip16(r[i]); }
		out += 2 * n; frames -= n;
	}
}
void cart_buttons(uint32_t labels) { web_buttons(labels); }
void cart_keys(uint32_t mask) { web_keys(mask); }
void cart_enc(int role, int n) { web_enc((uint32_t)role, n); }
void cart_master(uint32_t v) { web_master(v); }
const uint16_t *cart_screen(void) { return web_screen(); }
uint32_t cart_lit_buttons(void) { return web_lit_buttons(); }
uint32_t cart_lit_keys(void) { return web_lit_keys(); }
uint32_t cart_dim_buttons(void) { return web_dim_buttons(); }
uint32_t cart_dim_keys(void) { return web_dim_keys(); }
