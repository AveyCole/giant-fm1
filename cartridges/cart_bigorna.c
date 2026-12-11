/* Giant FM-1: Bigorna (nzimas/bigorna) — 6-track industrial/IDM groovebox as a cartridge library */
#define HOST 1
#include <stdint.h>
#include <stdio.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "cart_api.h"
#define RAMTAB
#include "fw_tables.h"

#define NELEM(a) (sizeof(a) / sizeof((a)[0]))
#define RING_PUBLISH() __asm__ volatile("" ::: "memory")
#define FM1_TICKS_PER_US 24u
static volatile uint32_t fm1_ms;
static uint32_t host_ticks;
static uint32_t fm1_ticks(void) { return host_ticks += 1u; }

static int str_eq(const char *a, const char *b) { return strcmp(a, b) == 0; }
static unsigned str_len(const char *s) { return (unsigned)strlen(s); }
static void str_cpy(char *d, const char *s, unsigned max)
{
	unsigned i = 0;
	while (s[i] && i + 1 < max) { d[i] = s[i]; i++; }
	d[i] = 0;
}
static void fmt_fix(char *b, int32_t v, int decimals)
{
	char t[12]; int n = 0, neg = v < 0, i;
	uint32_t u = (uint32_t)(neg ? -v : v);
	do { t[n++] = (char)('0' + u % 10u); u /= 10u; if (n == decimals) t[n++] = '.'; } while (u || n <= decimals);
	if (neg) t[n++] = '-';
	for (i = 0; i < n; i++) b[i] = t[n - 1 - i];
	b[n] = 0;
}
static void fmt_int(char *b, int32_t v) { fmt_fix(b, v, 0); }

static uint16_t fb[240 * 240];
static uint16_t scr_out[240 * 240];
static void lcd_sync(void) {}
static void lcd_blit(uint32_t x, uint32_t y, uint32_t w, uint32_t h, const uint16_t *px)
{
	for (uint32_t j = 0; j < h; j++)
		for (uint32_t i = 0; i < w; i++)
			if (x + i < 240u && y + j < 240u) {
				uint16_t c = px[j * w + i];
				fb[(y + j) * 240u + x + i] = (uint16_t)((c >> 8) | (c << 8));
			}
}
static void lcd_fill(uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint16_t c)
{
	for (uint32_t j = y; j < y + h && j < 240u; j++)
		for (uint32_t i = x; i < x + w && i < 240u; i++)
			fb[j * 240u + i] = c;
}

#include "dsp.h"
#include "speech.c"
#include "gfx.c"
#include "sound.h"
#include "voice.c"
#include "osc.c"
#include "fmt.c"
#include "fmd.c"
#include "wav.c"
#include "fx.c"
#include "mangle.c"
#define MQ 64u
static uint32_t midi_in_q[MQ];
static volatile uint32_t mi_w, mi_r;
static void midi_out_event(uint32_t pkt) { (void)pkt; }
#include "midi.c"
#include "midi_uart.c"
static int audio_worker_online;
static int audio_worker_submit(void (*fn)(void *), void *ctx) { (void)fn; (void)ctx; return 0; }
static int audio_worker_join(void) { return 1; }
static void audio_worker_check(void) {}
static void fm1_irq_off(void) {}
static void fm1_irq_on(void) {}
#include "tracks.c"
#include "params.c"
#include "gen.c"

#define FM1_NCOL 11u
static const int8_t FM1_KEYMAP[6][FM1_NCOL] = {
	{-1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1}, {5, 11, 4, 10, 3, 9, 2, 8, -1, -1, -1},
	{34, 35, 36, 37, 38, 40, 39, 13, 7, 6, 12}, {23, 24, 25, 26, 27, 28, 29, 30, 31, 32, 33},
	{0, 1, 15, 14, 17, 16, 19, 18, 20, 21, 22}, {-1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1}};
static struct { uint32_t notes, buttons; } fm1_in;
static uint32_t host_press, host_rel;
static int32_t host_enc[7];
static uint8_t fm1_led_dim[FM1_NCOL];
static uint32_t fm1_input_edges(uint32_t *rel)
{
	uint32_t p = host_press; host_press = 0;
	if (rel) *rel = host_rel;
	host_rel = 0;
	return p;
}
static int32_t fm1_enc_take(uint32_t e) { int32_t s = host_enc[e]; host_enc[e] = 0; return s; }
static struct { uint8_t config; volatile uint8_t suspended; } usb;
static uint8_t host_led[64];
static void fm1_led_key(uint32_t id, int on) { if (id < 64u) host_led[id] = (uint8_t)!!on; }
#include "ui.c"
#include "projects.c"
#include "setup.c"
#include "backup.c"
#include "phrase.c"
#include "logo.c"

static uint8_t host_flash[0x100000];
static int prj_flash_read(uint32_t off, void *p, uint32_t n) { memcpy(p, host_flash + off, n); return 0; }
static int host_prj_in(uint32_t off, uint32_t n) { return (off >= 0x97000u && off + n <= 0xE0000u) || (off >= 0xE5000u && off + n <= 0xFE000u); }
static int prj_flash_erase(uint32_t off) { if (!host_prj_in(off, 4096u) || (off & 4095u)) return -8; memset(host_flash + off, 0xFF, 4096u); return 0; }
static int prj_flash_prog(uint32_t off, const void *p, uint32_t n)
{
	if (!host_prj_in(off, n)) return -8;
	for (uint32_t i = 0; i < n; i++) host_flash[off + i] &= ((const uint8_t *)p)[i];
	return 0;
}

static uint32_t master_val = 760, btn_prev;
static uint64_t samp_acc;
static uint32_t last_ui_ms;

static uint32_t to_bg_btn(uint32_t labels)
{
	uint32_t m = 0;
	for (uint32_t b = 0; b < 14; b++) if ((labels >> b) & 1u) m |= 1u << (b < 12 ? b + 2 : b - 12);
	return m;
}

static void sync_screen(void)
{
	for (int i = 0; i < 240 * 240; i++) scr_out[i] = (uint16_t)(fb[i] >> 8 | fb[i] << 8);
}

int cart_rate(void) { return 44100; }
void cart_boot(const char *saveFile)
{
	memset(host_flash, 0xFF, sizeof host_flash);
	FILE *f = saveFile ? fopen(saveFile, "rb") : NULL;
	if (f) { fread(host_flash, 1, sizeof host_flash, f); fclose(f); }
	fm1_ms = 0; samp_acc = 0; last_ui_ms = 0;
	tracks_init();
	ui_init();
	ui_leds();
	ui_draw();
	ui_publish();
	sync_screen();
}
void cart_save(const char *saveFile)
{
	FILE *f = saveFile ? fopen(saveFile, "wb") : NULL;
	if (f) { fwrite(host_flash, 1, sizeof host_flash, f); fclose(f); }
}
void cart_render(int16_t *out, int frames)
{
	static int32_t blk[2 * CTL];
	static int16_t q[2 * CTL];
	static int qn, qp;
	while (frames > 0) {
		if (qn == 0) {
			uint32_t m = master_val > 1023 ? 1024 : master_val;
			uint32_t g = (m * m) >> 8;
			mix_block(blk);
			for (uint32_t i = 0; i < 2u * CTL; i++) {
				int32_t v = (blk[i] * (int32_t)g) >> 12;
				q[i] = (int16_t)(v > 32767 ? 32767 : v < -32767 ? -32767 : v);
			}
			qn = CTL; qp = 0;
			samp_acc += CTL;
			fm1_ms = (uint32_t)(samp_acc * 1000u / 44100u);
			if (fm1_ms - last_ui_ms >= 16u) {
				last_ui_ms = fm1_ms;
				ui_input();
				ui_leds();
				ui_draw();
				ui_publish();
				sync_screen();
			}
		}
		int n = frames < qn ? frames : qn;
		memcpy(out, q + 2 * qp, (size_t)n * 4);
		out += 2 * n; frames -= n; qn -= n; qp += n;
	}
}
void cart_buttons(uint32_t labels)
{
	uint32_t want = to_bg_btn(labels);
	host_press |= want & ~btn_prev;
	host_rel   |= btn_prev & ~want;
	fm1_in.buttons = want;
	btn_prev = want;
}
void cart_keys(uint32_t mask) { fm1_in.notes = mask & 0x7FFFFFFu; }
void cart_enc(int role, int n)
{
	if (role >= 0 && role < 7) host_enc[role == 2 ? 6 : role >= 3 ? role - 1 : role] += n;
}
void cart_master(uint32_t v) { master_val = v > 1023 ? 1023 : v; }
const uint16_t *cart_screen(void) { return scr_out; }
uint32_t cart_lit_buttons(void)
{
	uint32_t l = 0;
	for (uint32_t b = 0; b < 14; b++) if (host_led[b < 12 ? b + 2 : b - 12]) l |= 1u << b;
	return l;
}
uint32_t cart_lit_keys(void)
{
	uint32_t l = 0;
	for (uint32_t k = 0; k < 27; k++) if (host_led[14 + k]) l |= 1u << k;
	return l;
}
uint32_t cart_dim_buttons(void) { return 0; }
uint32_t cart_dim_keys(void) { return 0; }
