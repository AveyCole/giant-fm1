/* Giant FM-1: a host for an fm1-dock module (third_party/fm1-8p/dock/hb_module.h, ABI 2): FM1-8P (third_party/fm1-8p).
 * fm1-dock runs a module's render() in the audio interrupt and its ui() / draw() in the main loop. Here the audio
 * thread runs it all, as the browser emulators do: the panel's changes (cart_buttons / keys / enc) go to ui() as
 * events between render blocks, and draw() runs about 60 times a second, its picture handed to cart_screen. Its settings record and flash banks live in
 * memory, written to the save file by cart_save. Text in Terminus 16 (the app's), and its 32 px cut for the big. */
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <android/log.h>
#include "hb_module.h"
#include "cart_api.h"

typedef struct { uint8_t h, pad, first, last; const uint8_t *adv, *bw; const uint16_t *off; const uint8_t *data; } felucca_font_t;
#include "../src/felucca_font.h"

extern const hb_module_t hb_module;
#define M (&hb_module)

/* ---- the screen: 240 x 240, RGB565 high byte first (as the app takes it) */
static uint16_t fb[240 * 240];
static uint16_t cvp[240 * 96]; static int cvw, cvh;    /* the canvas, native order */
static inline uint16_t sw(uint16_t c) { return (uint16_t)(c << 8 | c >> 8); }
static inline uint16_t mix565(uint16_t d, uint16_t s, int a) {   /* a 0..15 */
	int r = ((d >> 11) * (15 - a) + (s >> 11) * a) / 15, g = (((d >> 5) & 63) * (15 - a) + ((s >> 5) & 63) * a) / 15,
	    b = ((d & 31) * (15 - a) + (s & 31) * a) / 15;
	return (uint16_t)(r << 11 | g << 5 | b);
}
/* a glyph run into a target (native order pixels, tw x th), clipped to [cx0, cx1) */
static int32_t glyphs(uint16_t *t, int tw, int th, int32_t x, int32_t y, uint32_t big, const char *s, uint16_t fg, int32_t cx0, int32_t cx1) {
	const felucca_font_t *f = big ? &FONT_L : &FONT_S;
	int adv = big ? 16 : 8;
	for (; *s; s++, x += adv) {
		int ch = (uint8_t)*s;
		if (big && ch >= 'a' && ch <= 'z') ch -= 32;      /* (the big cut has capitals only) */
		if (ch < f->first || ch > f->last) ch = '?';
		if (ch == ' ') continue;
		int gi = ch - f->first, gw = f->bw[gi], bpr = (gw + 1) / 2;
		const uint8_t *gd = f->data + f->off[gi];
		for (int gy = 0; gy < f->h; gy++) for (int gx = 0; gx < gw; gx++) {
			uint8_t v = gd[gy * bpr + gx / 2];
			v = (gx & 1) ? (v & 15) : (v >> 4);
			if (!v) continue;
			int px = x + gx - f->pad, py = y + gy;
			if (px < cx0 || px >= cx1 || px < 0 || py < 0 || px >= tw || py >= th) continue;
			t[py * tw + px] = mix565(t[py * tw + px], fg, v);
		}
	}
	return x;
}
static uint16_t fbn[240 * 240];   /* the screen in native order (fb is it swapped, made when asked for) */
static void h_fill(int32_t x, int32_t y, int32_t w, int32_t h, uint16_t c) {
	for (int32_t j = y; j < y + h; j++) for (int32_t i = x; i < x + w; i++) if (i >= 0 && j >= 0 && i < 240 && j < 240) fbn[j * 240 + i] = c;
}
static int32_t h_text_w(uint32_t big, const char *s) { return (int32_t)strlen(s) * (big ? 16 : 8); }
static void h_text(int32_t x, int32_t y, int32_t w, uint32_t big, const char *s, uint16_t fg, uint32_t center) {
	int32_t tx = center ? x + (w - h_text_w(big, s)) / 2 : x;
	glyphs(fbn, 240, 240, tx, y, big, s, fg, x, w > 0 ? x + w : 240);
}
static void h_cv_begin(int32_t w, int32_t h, uint16_t bg) {
	cvw = w > 240 ? 240 : w; cvh = h > 96 ? 96 : h;
	for (int i = 0; i < cvw * cvh; i++) cvp[i] = bg;
}
static void h_cv_rect(int32_t x, int32_t y, int32_t w, int32_t h, uint16_t c) {
	for (int32_t j = y; j < y + h; j++) for (int32_t i = x; i < x + w; i++) if (i >= 0 && j >= 0 && i < cvw && j < cvh) cvp[j * cvw + i] = c;
}
static void h_cv_pixel(int32_t x, int32_t y, uint16_t c) { if (x >= 0 && y >= 0 && x < cvw && y < cvh) cvp[y * cvw + x] = c; }
static void h_cv_line(int32_t x0, int32_t y0, int32_t x1, int32_t y1, uint16_t c) {
	int32_t dx = abs(x1 - x0), dy = -abs(y1 - y0), sx = x0 < x1 ? 1 : -1, sy = y0 < y1 ? 1 : -1, e = dx + dy;
	for (;;) {
		h_cv_pixel(x0, y0, c);
		if (x0 == x1 && y0 == y1) break;
		int32_t e2 = 2 * e;
		if (e2 >= dy) { e += dy; x0 += sx; }
		if (e2 <= dx) { e += dx; y0 += sy; }
	}
}
static void h_cv_text(int32_t x, int32_t y, uint32_t big, const char *s, uint16_t fg) { glyphs(cvp, cvw, cvh, x, y, big, s, fg, 0, cvw); }
static void h_cv_blit(int32_t x, int32_t y) {
	for (int j = 0; j < cvh; j++) for (int i = 0; i < cvw; i++) {
		int px = x + i, py = y + j;
		if (px >= 0 && py >= 0 && px < 240 && py < 240) fbn[py * 240 + px] = cvp[j * cvw + i];
	}
}
static void h_blit(int32_t x, int32_t y, int32_t w, int32_t h, const uint16_t *px) {
	for (int j = 0; j < h; j++) for (int i = 0; i < w; i++) {
		int X = x + i, Y = y + j;
		if (X >= 0 && Y >= 0 && X < 240 && Y < 240) fbn[Y * 240 + X] = sw(px[j * w + i]);
	}
}

/* ---- time, the log, odds and ends */
static struct timespec t0;
static uint64_t ns(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (uint64_t)(t.tv_sec - t0.tv_sec) * 1000000000ull + (uint64_t)(t.tv_nsec - t0.tv_nsec); }
static uint32_t h_ms(void) { return (uint32_t)(ns() / 1000000ull); }
static uint32_t h_ticks(void) { return (uint32_t)(ns() * 24ull / 1000ull); }
static void h_log(const char *s) { __android_log_print(ANDROID_LOG_INFO, "GiantFM1", "fm1-8p: %s", s); }
static void h_log_u32(const char *s, uint32_t v) { __android_log_print(ANDROID_LOG_INFO, "GiantFM1", "%s %08x", s, v); }
static uint32_t rs = 0x2545F491u;
static uint32_t h_rand(void) { rs ^= rs << 13; rs ^= rs >> 17; rs ^= rs << 5; return rs; }
static void h_midi_send(uint32_t st, uint32_t d1, uint32_t d2) { (void)st; (void)d1; (void)d2; }
static atomic_uint masterQ12 = 7600;
static uint32_t h_master(void) { return atomic_load(&masterQ12); }

/* ---- the LEDs: our buttons are bits FX SCL ENV LFO EDIT GLO HOME SAVE ARP SEQ PLAY REC OCT- OCT+ */
static atomic_uint litB, dimB, litK, dimK;
static int btn_of_id(uint32_t id) { return id >= 2 && id <= 13 ? (int)id - 2 : id == 0 ? 12 : id == 1 ? 13 : -1; }
static void h_led(uint32_t id, uint32_t on) {
	if (id >= HB_LED_KEY(0) && id < HB_LED_KEY(27)) {
		uint32_t b = 1u << (id - HB_LED_KEY(0));
		if (on == 1) { atomic_fetch_or(&litK, b); atomic_fetch_and(&dimK, ~b); }
		else if (on == 2) { atomic_fetch_or(&dimK, b); atomic_fetch_and(&litK, ~b); }
		else { atomic_fetch_and(&litK, ~b); atomic_fetch_and(&dimK, ~b); }
		return;
	}
	int bi = btn_of_id(id);
	if (bi < 0) return;
	uint32_t b = 1u << bi;
	if (on == 1) { atomic_fetch_or(&litB, b); atomic_fetch_and(&dimB, ~b); }
	else if (on == 2) { atomic_fetch_or(&dimB, b); atomic_fetch_and(&litB, ~b); }
	else { atomic_fetch_and(&litB, ~b); atomic_fetch_and(&dimB, ~b); }
}

/* ---- its flash: the settings record (240 bytes) and banks 0..15 (8176 bytes each), in memory */
#define NBANKS 16
static uint8_t setRec[240]; static int setLen = -1;
static uint8_t *bank[NBANKS]; static int bankLen[NBANKS];
static int h_load(void *p, uint32_t n) { if (setLen < 0) return 1; memcpy(p, setRec, n < (uint32_t)setLen ? n : (uint32_t)setLen); return 0; }
static void h_save(const void *p, uint32_t n) { if (n > 240) n = 240; memcpy(setRec, p, n); setLen = (int)n; }
static int h_bank_load_n(uint32_t idx, void *p, uint32_t n) {
	if (idx >= NBANKS || !bank[idx]) return -1;
	if (n) memcpy(p, bank[idx], n < (uint32_t)bankLen[idx] ? n : (uint32_t)bankLen[idx]);
	return bankLen[idx];
}
static int h_bank_save_n(uint32_t idx, const void *p, uint32_t n) {
	if (idx >= NBANKS || n > HB_BANK_MAX) return -1;
	if (!n) { free(bank[idx]); bank[idx] = NULL; bankLen[idx] = 0; return 0; }
	if (!bank[idx]) bank[idx] = malloc(HB_BANK_MAX);
	if (!bank[idx]) return -1;
	memcpy(bank[idx], p, n); bankLen[idx] = (int)n;
	return 0;
}
static int h_bank_load(void *p, uint32_t n) { return h_bank_load_n(0, p, n) < 0 ? 1 : 0; }
static int h_bank_save(const void *p, uint32_t n) { return h_bank_save_n(0, p, n); }
static uint32_t h_bank_free(void) { uint32_t f = 0; for (int i = 0; i < NBANKS; i++) if (!bank[i]) f++; return f; }
static uint32_t h_sense_keys(void) { return 0; }
static int h_key_sense(uint32_t k, hb_key_sense_t *o) { (void)k; (void)o; return 1; }
static void h_sense_set(uint32_t on, uint32_t d, uint32_t c, uint32_t ceil) { (void)on; (void)d; (void)c; (void)ceil; }
static int h_c1_run(void (*fn)(uint32_t), uint32_t arg) { (void)fn; (void)arg; return 0; }   /* (one core: it does the work itself) */
static int h_c1_wait(void) { return 0; }
static void h_key_base(uint32_t n) { (void)n; }

static const hb_host_t HOST = {
	HB_ABI, sizeof(hb_host_t), h_ms, h_ticks, h_log, h_log_u32, h_fill, h_text,
	h_cv_begin, h_cv_rect, h_cv_line, h_cv_pixel, h_cv_text, h_cv_blit, h_led, h_rand, h_load, h_save, h_midi_send, h_master,
	h_blit, h_text_w, h_bank_load, h_bank_save, h_sense_keys, h_key_sense, h_sense_set,
	h_bank_load_n, h_bank_save_n, h_bank_free, h_c1_run, h_c1_wait, HB_BOARD_FM1, h_key_base,
};

/* ---- the panel's changes: from the audio thread to the main thread's ui() */
#define QN 256
static uint32_t qev[QN]; static int32_t qarg[QN];
static atomic_uint qw, qr;
static void push(uint32_t ev, int32_t arg) {
	unsigned w = atomic_load(&qw);
	if (w - atomic_load(&qr) >= QN) return;
	qev[w % QN] = ev; qarg[w % QN] = arg;
	atomic_store(&qw, w + 1);
}
static uint32_t btnWas, keyWas;
static uint8_t keyVel[27];
static int ready, drawn, sinceDraw;
static void main_loop(void) {   /* fm1-dock's main loop pass: the events, a draw, the screen out */
	unsigned r = atomic_load(&qr);
	while (r != atomic_load(&qw)) { M->ui(qev[r % QN], qarg[r % QN]); r++; atomic_store(&qr, r); }
	M->draw(drawn ? 0 : 1);
	drawn = 1;
	for (int i = 0; i < 240 * 240; i++) fb[i] = sw(fbn[i]);
}

/* ---- the cartridge */
int cart_rate(void) { return 44100; }
void cart_boot(const char *saveFile) {
	clock_gettime(CLOCK_MONOTONIC, &t0);
	FILE *f = saveFile ? fopen(saveFile, "rb") : NULL;
	if (f) {   /* "HBSV", the settings record (length, bytes), then banks (index, length, bytes) to the end */
		char mg[4]; int32_t n;
		if (fread(mg, 1, 4, f) == 4 && !memcmp(mg, "HBSV", 4) && fread(&n, 4, 1, f) == 1) {
			if (n >= 0 && n <= 240 && fread(setRec, 1, (size_t)n, f) == (size_t)n) setLen = n;
			int32_t idx, len;
			while (fread(&idx, 4, 1, f) == 1 && fread(&len, 4, 1, f) == 1) {
				if (idx < 0 || idx >= NBANKS || len <= 0 || len > (int32_t)HB_BANK_MAX) break;
				bank[idx] = malloc(HB_BANK_MAX);
				if (!bank[idx] || fread(bank[idx], 1, (size_t)len, f) != (size_t)len) break;
				bankLen[idx] = len;
			}
		}
		fclose(f);
	}
	ready = M->init(&HOST) == 0;
	if (!ready) h_log("init failed");
}
void cart_save(const char *saveFile) {
	FILE *f = saveFile ? fopen(saveFile, "wb") : NULL;
	if (!f) return;
	int32_t n = setLen < 0 ? 0 : setLen;
	fwrite("HBSV", 1, 4, f); fwrite(&n, 4, 1, f); fwrite(setRec, 1, (size_t)n, f);
	for (int32_t i = 0; i < NBANKS; i++)
		if (bank[i]) { fwrite(&i, 4, 1, f); fwrite(&bankLen[i], 4, 1, f); fwrite(bank[i], 1, (size_t)bankLen[i], f); }
	fclose(f);
}
void cart_render(int16_t *out, int frames) {
	static int32_t acc[256 * 2];
	uint32_t g = atomic_load(&masterQ12);
	while (frames > 0) {
		int n = frames > 256 ? 256 : frames;
		memset(acc, 0, sizeof acc);
		if (ready) {
			if (atomic_load(&qr) != atomic_load(&qw) || (sinceDraw += n) >= 735) { main_loop(); sinceDraw = 0; }
			M->render(acc, (uint32_t)n);
		}
		for (int i = 0; i < 2 * n; i++) {
			int32_t v = (int32_t)(((int64_t)acc[i] * g) >> 12);
			out[i] = (int16_t)(v > 32767 ? 32767 : v < -32768 ? -32768 : v);
		}
		out += 2 * n; frames -= n;
	}
}
void cart_buttons(uint32_t labels) {
	uint32_t ch = labels ^ btnWas;
	for (int b = 0; b < 14; b++) if (ch >> b & 1) {
		uint32_t id = b < 12 ? (uint32_t)b + 2 : (uint32_t)b - 12;
		push((labels >> b & 1 ? HB_EV_BTN_DOWN : HB_EV_BTN_UP) | id, 0);
	}
	btnWas = labels;
}
void cart_keys(uint32_t mask) {
	uint32_t ch = mask ^ keyWas;
	for (int k = 0; k < 27; k++) if (ch >> k & 1) push((mask >> k & 1 ? HB_EV_KEY_DOWN : HB_EV_KEY_UP) | (uint32_t)k, mask >> k & 1 ? (keyVel[k] ? keyVel[k] : 100) : 0);
	keyWas = mask;
}
void cart_key_vel(int key, int vel) { if (key >= 0 && key < 27) keyVel[key] = (uint8_t)(vel < 1 ? 1 : vel > 127 ? 127 : vel); }
void cart_enc(int role, int n) {
	static const uint32_t ID[7] = { HB_ENC_SELECT, HB_ENC_ALGORITHM, HB_ENC_PRESETS, HB_ENC_KNOB1, HB_ENC_KNOB2, HB_ENC_KNOB3, HB_ENC_KNOB4 };
	if (role >= 0 && role < 7 && n) push(HB_EV_ENC | ID[role], n);
}
void cart_master(uint32_t v) { atomic_store(&masterQ12, v * 4096u * 5u / 2u / 1023u); }   /* (its patches sit low: up to 2.5x) */
const uint16_t *cart_screen(void) { return fb; }
uint32_t cart_lit_buttons(void) { return atomic_load(&litB); }
uint32_t cart_lit_keys(void) { return atomic_load(&litK); }
uint32_t cart_dim_buttons(void) { return atomic_load(&dimB); }
uint32_t cart_dim_keys(void) { return atomic_load(&dimK); }
