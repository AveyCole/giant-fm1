/* Giant FM-1: MNM-1 (sirpearson/fm-1-monomachine) — 6-track Monomachine-inspired groovebox */
#define memset mnm_libc_memset
#define memcpy mnm_libc_memcpy
#define memcmp mnm_libc_memcmp
#include "../third_party/mnm1/web/emu/mnm_web.c"
#undef memset
#undef memcpy
#undef memcmp
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "cart_api.h"

static int16_t clip16(float v) { v *= 32767.0f; return (int16_t)(v > 32767 ? 32767 : v < -32768 ? -32768 : v); }

int cart_rate(void) { return 44100; }
void cart_boot(const char *saveFile)
{
	FILE *f = saveFile ? fopen(saveFile, "rb") : NULL;
	if (f) {
		uint32_t n = web_nobj();
		for (uint32_t i = 0; i < n; i++) {
			int32_t len = -1;
			if (fread(&len, 4, 1, f) != 1) break;
			if (len > 0 && len <= (int32_t)web_store_max()) {
				if (fread(web_store(i), 1, (size_t)len, f) == (size_t)len) web_store_set_len(i, len);
			}
		}
		fclose(f);
	}
	web_boot();
}
void cart_save(const char *saveFile)
{
	FILE *f = saveFile ? fopen(saveFile, "wb") : NULL;
	if (!f) return;
	uint32_t n = web_nobj();
	for (uint32_t i = 0; i < n; i++) {
		int32_t len = web_store_len(i);
		fwrite(&len, 4, 1, f);
		if (len > 0) fwrite(web_store(i), 1, (size_t)len, f);
	}
	fclose(f);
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
void cart_enc(int role, int n) { web_enc(role, n); }
void cart_master(uint32_t v) { web_master(v * 4u); }
const uint16_t *cart_screen(void) { return web_fb(); }
uint32_t cart_lit_buttons(void) { return web_lit_buttons(); }
uint32_t cart_lit_keys(void) { return web_lit_keys(); }
uint32_t cart_dim_buttons(void) { return 0; }
uint32_t cart_dim_keys(void) { return 0; }
