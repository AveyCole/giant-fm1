// Giant FM-1: the Firmware Hub screen (hub.h). The catalog is The Firmware Hub's (https://thefirmwarehub.com,
// CC BY 4.0: the hub named with its address on the screen, each card's maker and repository named), read at most once
// a day and kept in <dataDir>/hub/catalog.json; a package chosen goes to <dataDir>/hub/fw/. Fetches run on threads of
// their own through HubNet (java), so the screen never waits on the network.
#include "hub.h"
#include "canvas.h"
#include "firmware.h"
#include "fw_hub.h"
#include "gfx.h"
#include "json.h"
#include "hub_tested.h"
#include <jni.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <android/log.h>

#define LOG(...) __android_log_print(ANDROID_LOG_INFO, "GiantFM1", __VA_ARGS__)
#define HUB_URL "https://thefirmwarehub.com/"

typedef struct {
	char id[48], name[40], author[40], repo[80], kind[16], lic[24], version[24], pkg[160], what[640];
	int size, stars;
	uint32_t color;
	bool tested, beta;
} Entry;

// ---------------------------------------------------------------- state
static JavaVM *vm;
static jobject act;
static char dataDir[300], hubDir[340];
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;   // (E, nE, status: the catalog thread's)
static Entry *E; static int nE;
static char status[80] = "FETCHING THE CATALOG...", updated[40];
static atomic_bool dirty = true;

static uint32_t px[HUB_W * HUB_H];
static unsigned tex;
static int tab;              // 0 the hub, 1 built in
static int kindSel;          // the hub's chips
static int page;
static int sel = -1;         // the card opened (index into the shown list), -1: the grid
static int hoverX[2] = { -1, -1 }, hoverY[2] = { -1, -1 };
static int docked = -1;      // g_firmwares index in the dock
static char dockedId[48];    // ... and for the hub's cartridge, which firmware
static int want = -1;        // asked for, for hub_take
static bool wantReturn;
static float spin;
// a hub package being fetched (dl*), and the one fetched last, waiting for the cartridge (ready*)
static atomic_int dlState;   // 0 idle, 1 fetching, 2 done, 3 failed
static Entry dlEntry, readyEntry;
static char dlErr[80];
static bool readyWaiting;

static const char *const KINDS[] = { "ALL", "SYNTH", "GROOVE", "DRUMS", "TRACKER", "CHORDS", "OTHER" };
#define NKINDS 7

// ---------------------------------------------------------------- text: the font has ASCII only
static void ascii(char *dst, int n, const char *s) {
	int o = 0;
	for (const unsigned char *p = (const unsigned char *)(s ? s : ""); *p && o < n - 1;) {
		unsigned c = *p;
		if (c < 0x80) { dst[o++] = (c == '\n' || c == '\t' || c == '\r') ? ' ' : (char)c; p++; continue; }
		int len = c >= 0xf0 ? 4 : c >= 0xe0 ? 3 : c >= 0xc0 ? 2 : 1;
		unsigned cp = len == 2 ? (c & 31) : len == 3 ? (c & 15) : (c & 7);
		for (int i = 1; i < len && p[i]; i++) cp = cp << 6 | (p[i] & 63);
		p += len;
		const char *r = NULL;
		if (cp == 0x2013 || cp == 0x2014 || cp == 0x2212) r = "-";
		else if (cp == 0x2018 || cp == 0x2019 || cp == 0x2032) r = "'";
		else if (cp == 0x201c || cp == 0x201d) r = "\"";
		else if (cp == 0x2026) r = "...";
		else if (cp == 0xd7) r = "x";
		else if (cp == 0xb7 || cp == 0x2022) r = "-";
		else if (cp == 0x2192) r = "->";
		else if (cp == 0xa0 || cp == 0x202f) r = " ";
		else if (cp >= 0xc0 && cp < 0x180) {   // Latin letters with accents: the bare letter
			static const char L[] = "AAAAAAACEEEEIIIIDNOOOOOxOUUUUYTsaaaaaaaceeeeiiiidnooooo/ouuuuyty"
			                        "AaAaAaCcCcCcCcDdDdEeEeEeEeEeGgGgGgGgHhHhIiIiIiIiIiJjJjKkkLlLlLlLlLlNnNnNnnNnOoOoOoOoRrRrRrSsSsSsSsTtTtTtUuUuUuUuUuUuWwYyYZzZzZzs";
			static char one[2];
			int i = (int)cp - 0xc0;
			one[0] = i < (int)sizeof L - 1 ? L[i] : '?'; one[1] = 0;
			r = one;
		}
		if (!r) continue;   // (emoji and the rest: left out)
		for (; *r && o < n - 1; r++) dst[o++] = *r;
	}
	dst[o] = 0;
}
static void upper(char *s) { for (; *s; s++) if (*s >= 'a' && *s <= 'z') *s -= 32; }
static void fit(char *s, int maxChars) {   // cut to fit, with "..."
	if ((int)strlen(s) > maxChars && maxChars > 3) { s[maxChars - 3] = 0; strcat(s, "..."); }
}

// ---------------------------------------------------------------- the network (HubNet.get on this thread)
static bool fetch(const char *url, const char *path, char *err, int errN) {
	JNIEnv *e = NULL;
	if (!vm || !act) { snprintf(err, errN, "no network here"); return false; }
	if ((*vm)->AttachCurrentThread(vm, &e, NULL) != JNI_OK || !e) { snprintf(err, errN, "no Java"); return false; }
	bool ok = false;
	jclass actCls = (*e)->GetObjectClass(e, act);
	jobject loader = (*e)->CallObjectMethod(e, act, (*e)->GetMethodID(e, actCls, "getClassLoader", "()Ljava/lang/ClassLoader;"));
	jclass loaderCls = (*e)->FindClass(e, "java/lang/ClassLoader");
	jstring name = (*e)->NewStringUTF(e, "com.aveycole.giantfm1.HubNet");
	jclass cls = (jclass)(*e)->CallObjectMethod(e, loader, (*e)->GetMethodID(e, loaderCls, "loadClass", "(Ljava/lang/String;)Ljava/lang/Class;"), name);
	if ((*e)->ExceptionCheck(e) || !cls) { (*e)->ExceptionClear(e); snprintf(err, errN, "no HubNet"); goto out; }
	jmethodID get = (*e)->GetStaticMethodID(e, cls, "get", "(Ljava/lang/String;Ljava/lang/String;)Ljava/lang/String;");
	jstring jr = (jstring)(*e)->CallStaticObjectMethod(e, cls, get, (*e)->NewStringUTF(e, url), (*e)->NewStringUTF(e, path));
	if ((*e)->ExceptionCheck(e) || !jr) { (*e)->ExceptionClear(e); snprintf(err, errN, "fetch failed"); goto out; }
	const char *r = (*e)->GetStringUTFChars(e, jr, NULL);
	ok = r && !r[0];
	if (!ok) snprintf(err, errN, "%s", r ? r : "?");
	(*e)->ReleaseStringUTFChars(e, jr, r);
out:
	(*vm)->DetachCurrentThread(vm);
	return ok;
}
static char *read_file(const char *path) {
	FILE *f = fopen(path, "rb");
	if (!f) return NULL;
	fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
	char *b = n > 0 && n < (32 << 20) ? malloc((size_t)n + 1) : NULL;
	if (b && fread(b, 1, (size_t)n, f) == (size_t)n) b[n] = 0; else { free(b); b = NULL; }
	fclose(f);
	return b;
}

// ---------------------------------------------------------------- the catalog
static bool tested(const char *id) {
	for (size_t i = 0; i < sizeof HUB_TESTED / sizeof *HUB_TESTED; i++) if (!strcmp(HUB_TESTED[i], id)) return true;
	return false;
}
static bool skipped(const char *id) {
	for (size_t i = 0; i < sizeof HUB_SKIP / sizeof *HUB_SKIP; i++) if (!strcmp(HUB_SKIP[i], id)) return true;
	return false;
}
static uint32_t hexcolor(const char *s) {
	if (!s || s[0] != '#' || strlen(s) < 7) return 0;
	return (uint32_t)strtoul(s + 1, NULL, 16) & 0xffffff;
}
static int by_stars(const void *a, const void *b) {
	const Entry *x = a, *y = b;
	if (x->stars != y->stars) return y->stars - x->stars;
	return strcmp(x->name, y->name);
}
static bool load_catalog(const char *path) {
	char *text = read_file(path);
	Json *root = json_parse(text);
	free(text);
	Json *list = json_get(root, "firmwares");
	if (!list || list->type != J_ARR) { json_free(root); return false; }
	int n = 0;
	for (Json *f = list->child; f; f = f->next) n++;
	Entry *e = calloc((size_t)n + 1, sizeof *e);
	int m = 0;
	for (Json *f = list->child; f && e; f = f->next) {
		const char *pkg = json_str(f, "pkg", NULL), *id = json_str(f, "id", NULL);
		if (!pkg || !id || skipped(id) || json_num(f, "linkOnly", 0)) continue;
		bool fm1 = false;
		Json *dev = json_get(f, "devices");
		for (Json *d = dev ? dev->child : NULL; d; d = d->next) if (d->str && !strcmp(d->str, "m-vave-fm-1")) fm1 = true;
		if (!fm1) continue;
		Entry *x = &e[m++];
		snprintf(x->id, sizeof x->id, "%s", id);
		snprintf(x->pkg, sizeof x->pkg, "%s", pkg);
		ascii(x->name, sizeof x->name, json_str(f, "name", id));
		ascii(x->author, sizeof x->author, json_str(f, "author", ""));
		ascii(x->repo, sizeof x->repo, json_str(f, "repo", ""));
		ascii(x->lic, sizeof x->lic, json_str(f, "lic", ""));
		ascii(x->version, sizeof x->version, json_str(f, "version", ""));
		ascii(x->what, sizeof x->what, json_str(f, "what", ""));
		Json *k = json_get(f, "kind");
		const char *ks = k && k->type == J_STR ? k->str : k && k->type == J_ARR && k->child && k->child->str ? k->child->str : "other";
		ascii(x->kind, sizeof x->kind, ks); upper(x->kind);
		x->size = (int)json_num(f, "size", 0);
		x->stars = (int)json_num(f, "stars", 0);
		x->color = hexcolor(json_str(f, "color", NULL));
		x->beta = json_num(f, "beta", 0) != 0;
		x->tested = tested(id);
	}
	qsort(e, (size_t)m, sizeof *e, by_stars);
	char up[40];
	ascii(up, sizeof up, json_str(root, "updated", ""));
	json_free(root);
	pthread_mutex_lock(&lock);
	free(E); E = e; nE = m;
	snprintf(updated, sizeof updated, "%s", up);
	pthread_mutex_unlock(&lock);
	LOG("hub: %d FM-1 firmwares in the catalog (%s)", m, up);
	return m > 0;
}
static void set_status(const char *s) {
	pthread_mutex_lock(&lock); snprintf(status, sizeof status, "%s", s); pthread_mutex_unlock(&lock);
	atomic_store(&dirty, true);
}
static void *catalog_thread(void *arg) {
	(void)arg;
	char path[400], err[80];
	snprintf(path, sizeof path, "%s/catalog.json", hubDir);
	struct stat st;
	bool fresh = !stat(path, &st) && time(NULL) - st.st_mtime < 24 * 3600;   // (the hub asks: at most once a day)
	if (fresh && load_catalog(path)) { set_status(""); return NULL; }
	if (fetch(HUB_URL "catalog.json", path, err, sizeof err) && load_catalog(path)) { set_status(""); return NULL; }
	LOG("hub: catalog: %s", err);
	if (load_catalog(path)) set_status("OFFLINE: THE LIST FROM BEFORE");
	else { char s[80]; snprintf(s, sizeof s, "OFFLINE: NO CATALOG (%s)", err); upper(s); set_status(s); }
	return NULL;
}
static void *download_thread(void *arg) {
	(void)arg;
	Entry x = dlEntry;
	const char *base = strrchr(x.pkg, '/');
	base = base ? base + 1 : x.pkg;
	char path[500], url[400];
	snprintf(path, sizeof path, "%s/fw/%s", hubDir, base);
	snprintf(url, sizeof url, "%s%s", strncmp(x.pkg, "http", 4) ? HUB_URL : "", x.pkg);
	struct stat st;
	bool have = !stat(path, &st) && (x.size <= 0 || st.st_size == x.size);
	if (!have && !fetch(url, path, dlErr, sizeof dlErr)) { LOG("hub: %s: %s", url, dlErr); atomic_store(&dlState, 3); atomic_store(&dirty, true); return NULL; }
	if (!have && !stat(path, &st) && x.size > 0 && st.st_size != x.size) {
		snprintf(dlErr, sizeof dlErr, "size %ld, not %d", (long)st.st_size, x.size);
		remove(path);
		atomic_store(&dlState, 3); atomic_store(&dirty, true);
		return NULL;
	}
	LOG("hub: %s ready (%s)", x.id, have ? "kept from before" : "fetched");
	atomic_store(&dlState, 2); atomic_store(&dirty, true);
	return NULL;
}

// ---------------------------------------------------------------- the list shown
#define COLS 3
#define ROWS 4
#define PER (COLS * ROWS)
static bool kind_ok(const Entry *x) {
	if (kindSel == 0) return true;
	if (kindSel == NKINDS - 1) {
		for (int k = 1; k < NKINDS - 1; k++) if (!strcmp(x->kind, KINDS[k])) return false;
		return true;
	}
	return !strcmp(x->kind, KINDS[kindSel]);
}
static int builtin_count(void) { return g_firmware_count - 1; }   // (the last is the hub's own)
static int shown(int *idx, int max) {   // the shown list: catalog indexes (hub) or g_firmwares indexes (built in)
	int n = 0;
	if (tab == 1) { for (int i = 0; i < builtin_count() && n < max; i++) idx[n++] = i; return n; }
	for (int i = 0; i < nE && n < max; i++) if (kind_ok(&E[i])) idx[n++] = i;
	return n;
}

// ---------------------------------------------------------------- drawing
#define BG 0x0d1418
#define PANEL 0x16232b
#define CARD 0x1b2a33
#define CARD_HI 0x24394a
#define INK 0xe9dfc6
#define DIM 0x8fa3a8
#define TEAL 0x5cc9b5
#define ORANGE 0xf08a5d
typedef struct { int x, y, w, h; } Rect;
static bool in(Rect r, int x, int y) { return x >= r.x && y >= r.y && x < r.x + r.w && y < r.y + r.h; }
static bool hovered(Rect r) { for (int h = 0; h < 2; h++) if (in(r, hoverX[h], hoverY[h])) return true; return false; }
static Rect tabRect(int i) { Rect r = { 300 + i * 214, 10, 204, 38 }; return r; }
static Rect chipRect(int i) { Rect r = { 12 + i * 112, 60, 104, 30 }; return r; }
static Rect cardRect(int i) { Rect r = { 12 + (i % COLS) * 336, 100 + (i / COLS) * 118, 328, 110 }; return r; }
static Rect prevRect(void) { Rect r = { 330, 578, 80, 34 }; return r; }
static Rect nextRect(void) { Rect r = { 614, 578, 80, 34 }; return r; }
static Rect sendRect(void) { Rect r = { 560, 480, 300, 64 }; return r; }
static Rect backRect(void) { Rect r = { 176, 480, 160, 64 }; return r; }
static Rect retRect(void) { Rect r = { 360, 480, 180, 64 }; return r; }
static Rect ejectRect(void) { Rect r = { 860, 578, 152, 34 }; return r; }

static void button(Canvas *c, Rect r, const char *label, uint32_t fill, uint32_t ink, bool on, int scale) {
	bool hv = hovered(r);
	cv_rect(c, r.x, r.y, r.w, r.h, rgb(on ? fill : hv ? CARD_HI : CARD));
	if (hv) cv_frame(c, r.x, r.y, r.w, r.h, rgb(TEAL));
	cv_text(c, label, r.x + r.w / 2, r.y + r.h / 2 - 8 * scale, scale, rgb(on ? ink : INK), 1);
}
static void wrap(Canvas *c, const char *s, int x, int y, int cols, int maxLines, uint32_t ink) {
	char line[160];
	for (int l = 0; l < maxLines && *s; l++) {
		while (*s == ' ') s++;
		int n = (int)strlen(s);
		if (n > cols) { n = cols; while (n > 0 && s[n] != ' ') n--; if (n == 0) n = cols; }
		if (l == maxLines - 1 && (int)strlen(s) > n) { n = n > 3 ? n - 3 : n; snprintf(line, sizeof line, "%.*s...", n, s); }
		else snprintf(line, sizeof line, "%.*s", n, s);
		cv_text(c, line, x, y + l * 20, 1, rgb(ink), 0);
		s += n;
	}
}
static uint32_t kind_color(const char *k) {
	if (!strcmp(k, "SYNTH")) return 0x5cc9b5; if (!strcmp(k, "GROOVE")) return 0xf08a5d; if (!strcmp(k, "DRUMS")) return 0xe0c040;
	if (!strcmp(k, "TRACKER")) return 0x8fb8de; if (!strcmp(k, "CHORDS")) return 0xff8fa3; return 0xb0a0d0;
}
static void draw_card(Canvas *c, Rect r, const char *name, const char *by, const char *kind, const char *extra, uint32_t stripe, bool inDock, bool warn) {
	bool hv = hovered(r);
	cv_rect(c, r.x, r.y, r.w, r.h, rgb(hv ? CARD_HI : CARD));
	cv_rect(c, r.x, r.y, 6, r.h, rgb(stripe));
	if (hv) cv_frame(c, r.x, r.y, r.w, r.h, rgb(TEAL));
	char t[64];
	snprintf(t, sizeof t, "%s", name); upper(t); fit(t, 18);
	cv_text(c, t, r.x + 18, r.y + 10, 2, rgb(INK), 0);
	snprintf(t, sizeof t, "%s", by); fit(t, 38);
	cv_text(c, t, r.x + 18, r.y + 48, 1, rgb(DIM), 0);
	cv_text(c, kind, r.x + 18, r.y + 78, 1, rgb(stripe), 0);
	cv_text(c, extra, r.x + r.w - 12, r.y + 78, 1, rgb(warn ? 0xd0a060 : DIM), 2);
	if (inDock) { cv_rect(c, r.x + r.w - 118, r.y + 8, 110, 22, rgb(ORANGE)); cv_text(c, "IN THE DOCK", r.x + r.w - 63, r.y + 11, 1, rgb(0x0a1319), 1); }
}
static void redraw(void) {
	Canvas c = { px, HUB_W, HUB_H };
	cv_clear(&c, rgb(BG));
	pthread_mutex_lock(&lock);
	// the header
	cv_rect(&c, 0, 0, HUB_W, 52, rgb(PANEL));
	cv_text(&c, "FIRMWARE HUB", 18, 12, 2, rgb(TEAL), 0);
	char t[160];
	snprintf(t, sizeof t, "ON THE HUB  %d", nE); button(&c, tabRect(0), t, TEAL, 0x0a1319, tab == 0, 1);
	snprintf(t, sizeof t, "BUILT IN  %d", builtin_count()); button(&c, tabRect(1), t, TEAL, 0x0a1319, tab == 1, 1);
	if (status[0]) cv_text(&c, status, HUB_W - 14, 20, 1, rgb(0xd0a060), 2);
	else if (updated[0]) { snprintf(t, sizeof t, "LIST OF %s", updated); cv_text(&c, t, HUB_W - 14, 20, 1, rgb(DIM), 2); }
	int idx[600];
	int n = shown(idx, 600), pages = n ? (n + PER - 1) / PER : 1;
	if (page >= pages) page = pages - 1;
	if (page < 0) page = 0;
	if (sel >= n) sel = -1;
	if (tab == 0) for (int k = 0; k < NKINDS; k++) button(&c, chipRect(k), KINDS[k], ORANGE, 0x0a1319, kindSel == k, 1);
	else cv_text(&c, "THE CARTRIDGES THAT CAME WITH THE GAME: NATIVE PORTS, NO EMULATION", 16, 68, 1, rgb(DIM), 0);
	if (sel < 0) {
		for (int i = 0; i < PER && page * PER + i < n; i++) {
			int k = idx[page * PER + i];
			if (tab == 0) {
				const Entry *x = &E[k];
				char by[64], extra[48];
				snprintf(by, sizeof by, "BY %s", x->author); upper(by);
				snprintf(extra, sizeof extra, "%s*%d", x->tested ? "" : "UNTESTED  ", x->stars);
				draw_card(&c, cardRect(i), x->name, by, x->kind, extra, x->color ? x->color : kind_color(x->kind),
				          docked == g_firmware_count - 1 && !strcmp(dockedId, x->id), !x->tested);
			} else {
				const Firmware *f = g_firmwares[k];
				char by[64]; snprintf(by, sizeof by, "%s", f->credit ? f->credit : "");
				char *bar = strchr(by, '|'); if (bar) *bar = 0;
				snprintf(t, sizeof t, "BY %s", by);
				draw_card(&c, cardRect(i), f->name, t, f->tagline, "", f->accent, docked == k, false);
			}
		}
		if (!n) cv_text(&c, tab == 0 && status[0] ? status : "NOTHING HERE", HUB_W / 2, 320, 2, rgb(DIM), 1);
		button(&c, prevRect(), "<", TEAL, 0, false, 2);
		button(&c, nextRect(), ">", TEAL, 0, false, 2);
		snprintf(t, sizeof t, "PAGE %d / %d", page + 1, pages);
		cv_text(&c, t, HUB_W / 2, 587, 1, rgb(INK), 1);
	} else {
		// a card opened
		int k = idx[sel];
		cv_rect(&c, 160, 100, 704, 460, rgb(PANEL));
		cv_frame(&c, 160, 100, 704, 460, rgb(TEAL));
		bool isDocked;
		if (tab == 0) {
			const Entry *x = &E[k];
			isDocked = docked == g_firmware_count - 1 && !strcmp(dockedId, x->id);
			snprintf(t, sizeof t, "%s", x->name); upper(t); fit(t, 26);
			cv_text(&c, t, 184, 118, 3, rgb(INK), 0);
			snprintf(t, sizeof t, "BY %s", x->author); upper(t);
			cv_text(&c, t, 184, 172, 2, rgb(x->color ? x->color : kind_color(x->kind)), 0);
			snprintf(t, sizeof t, "GITHUB.COM/%s", x->repo); fit(t, 80);
			cv_text(&c, t, 184, 210, 1, rgb(TEAL), 0);
			snprintf(t, sizeof t, "%s   VERSION %s   %s   %d KB   *%d%s", x->kind, x->version[0] ? x->version : "?", x->lic,
			         x->size / 1024, x->stars, x->beta ? "   BETA" : "");
			upper(t);
			cv_text(&c, t, 184, 236, 1, rgb(DIM), 0);
			cv_text(&c, x->tested ? "PLAYED IN FM1-EMU: KNOWN TO RUN" : "NOT YET PLAYED IN FM1-EMU: IT MAY NOT RUN",
			        184, 262, 1, rgb(x->tested ? 0x59d97a : 0xd0a060), 0);
			wrap(&c, x->what, 184, 296, 84, 8, INK);
		} else {
			const Firmware *f = g_firmwares[k];
			isDocked = docked == k;
			cv_text(&c, f->name, 184, 118, 3, rgb(INK), 0);
			cv_text(&c, f->tagline, 184, 172, 2, rgb(f->accent), 0);
			const char *s = f->credit ? f->credit : "";
			for (int y = 220; *s && y < 460; y += 22) {
				char line[80]; int m = 0;
				while (*s && *s != '|' && m < 79) line[m++] = *s++;
				line[m] = 0;
				if (*s == '|') s++;
				cv_text(&c, line, 184, y, 1, rgb(INK), 0);
			}
		}
		button(&c, backRect(), "BACK", TEAL, 0, false, 2);
		int ds = atomic_load(&dlState);
		bool fetching = ds == 1 && tab == 0 && !strcmp(dlEntry.id, E[k].id);
		if (isDocked) button(&c, retRect(), "RETURN", ORANGE, 0x0a1319, false, 2);
		if (fetching) {
			static const char *const SP[4] = { "FETCHING   ", "FETCHING.  ", "FETCHING.. ", "FETCHING..." };
			button(&c, sendRect(), SP[(int)(spin * 4) & 3], TEAL, 0x0a1319, true, 2);
		} else if (!isDocked) button(&c, sendRect(), "SEND TO FM-1", TEAL, 0x0a1319, true, 2);
		else cv_text(&c, "IN THE DOCK NOW", 710, 500, 2, rgb(ORANGE), 1);
		if (ds == 3 && tab == 0 && !strcmp(dlEntry.id, E[k].id)) {
			snprintf(t, sizeof t, "COULD NOT FETCH IT: %s", dlErr); upper(t); fit(t, 80);
			cv_text(&c, t, 184, 452, 1, rgb(0xe06050), 0);
		}
	}
	// the dock's state and the credits
	if (docked >= 0) {
		const Firmware *f = g_firmwares[docked];
		snprintf(t, sizeof t, "IN THE DOCK: %s", f->name); upper(t); fit(t, 40);
		cv_text(&c, t, 16, 587, 1, rgb(ORANGE), 0);
		if (docked == g_firmware_count - 1) {
			float sp = fw_hub_speed();
			char why[120];
			if (fw_hub_halted(why, sizeof why)) { snprintf(t, sizeof t, "IT STOPPED: %s", why); upper(t); fit(t, 60); cv_text(&c, t, 16, 566, 1, rgb(0xe06050), 0); }
			else if (sp > 0) { snprintf(t, sizeof t, "EMULATED AT %.1fX REAL TIME%s", sp, sp < 1.05f ? ": TOO SLOW HERE" : ""); cv_text(&c, t, 16, 566, 1, rgb(sp < 1.05f ? 0xe06050 : DIM), 0); }
		}
		button(&c, ejectRect(), "RETURN", ORANGE, 0x0a1319, false, 1);
	}
	cv_rect(&c, 0, HUB_H - 22, HUB_W, 22, rgb(PANEL));
	cv_text(&c, "FIRMWARE LIST: THE FIRMWARE HUB - HTTPS://THEFIRMWAREHUB.COM (CC BY 4.0)", 12, HUB_H - 19, 1, rgb(DIM), 0);
	cv_text(&c, "FM-1 EMULATION: FM1-EMU, MIT", HUB_W - 12, HUB_H - 19, 1, rgb(DIM), 2);
	pthread_mutex_unlock(&lock);
}

// ---------------------------------------------------------------- the world's side
void hub_bind(void *javaVM, void *activity) { vm = (JavaVM *)javaVM; act = (jobject)activity; }
void hub_init(const char *dir) {
	snprintf(dataDir, sizeof dataDir, "%s", dir ? dir : ".");
	snprintf(hubDir, sizeof hubDir, "%s/hub", dataDir);
	mkdir(hubDir, 0770);
	char fw[400]; snprintf(fw, sizeof fw, "%s/fw", hubDir); mkdir(fw, 0770);
	tex = gfx_tex_create(HUB_W, HUB_H, px, false);
	pthread_t t;
	if (!pthread_create(&t, NULL, catalog_thread, NULL)) pthread_detach(t);
	// the firmware the hub's cartridge held last time
	char path[400]; snprintf(path, sizeof path, "%s/last.txt", hubDir);
	char *last = read_file(path);
	if (last) {
		Entry x = { 0 };
		char *p = last, *f[6] = { 0 };
		for (int i = 0; i < 6 && p; i++) { f[i] = p; p = strchr(p, '\n'); if (p) *p++ = 0; }
		if (f[5]) {
			snprintf(x.id, sizeof x.id, "%s", f[0]); snprintf(x.pkg, sizeof x.pkg, "%s", f[1]);
			snprintf(x.name, sizeof x.name, "%s", f[2]); snprintf(x.author, sizeof x.author, "%s", f[3]);
			snprintf(x.repo, sizeof x.repo, "%s", f[4]); snprintf(x.kind, sizeof x.kind, "%s", f[5]);
			readyEntry = x; readyWaiting = true;
			hub_commit();
		}
		free(last);
	}
}
void hub_frame(float dt) {
	spin += dt;
	static float tick;
	tick += dt;
	if (atomic_load(&dlState) == 1 && tick > 0.25f) atomic_store(&dirty, true);
	if (docked == g_firmware_count - 1 && tick > 1.0f) atomic_store(&dirty, true);   // (its speed)
	if (atomic_load(&dlState) == 2) {   // fetched: its cartridge is asked for
		atomic_store(&dlState, 0);
		readyEntry = dlEntry; readyWaiting = true;
		want = g_firmware_count - 1;
	}
	if (!atomic_exchange(&dirty, false)) return;
	tick = 0;
	redraw();
	gfx_tex_update(tex, HUB_W, HUB_H, px);
	gfx_tex_mipmap(tex);   // (seen from across the room: the smaller levels too)
}
unsigned hub_tex(void) { return tex; }
void hub_point(int h, float u, float v, bool on) {
	int x = on ? (int)(u * HUB_W) : -1, y = on ? (int)(v * HUB_H) : -1;
	if (x != hoverX[h] || y != hoverY[h]) {
		// redraw only when what is under it changes (a rough cell)
		bool moved = (x / 8 != hoverX[h] / 8) || (y / 8 != hoverY[h] / 8);
		hoverX[h] = x; hoverY[h] = y;
		if (moved) atomic_store(&dirty, true);
	}
}
static void pick(int k) {   // SEND on a card: k into the shown list's source
	if (tab == 1) { want = k; return; }
	if (atomic_load(&dlState) == 1) return;
	pthread_mutex_lock(&lock);
	dlEntry = E[k];
	pthread_mutex_unlock(&lock);
	atomic_store(&dlState, 1);
	pthread_t t;
	if (!pthread_create(&t, NULL, download_thread, NULL)) pthread_detach(t);
	else atomic_store(&dlState, 3);
}
void hub_tap(float u, float v) {
	int x = (int)(u * HUB_W), y = (int)(v * HUB_H);
	atomic_store(&dirty, true);
	pthread_mutex_lock(&lock);
	int idx[600], n = shown(idx, 600);
	pthread_mutex_unlock(&lock);
	for (int i = 0; i < 2; i++) if (in(tabRect(i), x, y)) { if (tab != i) { tab = i; page = 0; sel = -1; } return; }
	if (docked >= 0 && in(ejectRect(), x, y)) { wantReturn = true; return; }
	if (sel >= 0) {
		if (in(backRect(), x, y)) { sel = -1; return; }
		bool isDocked = tab == 1 ? docked == idx[sel] : (docked == g_firmware_count - 1 && !strcmp(dockedId, E[idx[sel]].id));
		if (isDocked && in(retRect(), x, y)) { wantReturn = true; return; }
		if (!isDocked && in(sendRect(), x, y)) { pick(idx[sel]); return; }
		if (x < 160 || x > 864 || y < 100 || y > 560) sel = -1;   // (a tap beside it closes it)
		return;
	}
	if (tab == 0) for (int k = 0; k < NKINDS; k++) if (in(chipRect(k), x, y)) { kindSel = k; page = 0; return; }
	if (in(prevRect(), x, y)) { hub_scroll(-1); return; }
	if (in(nextRect(), x, y)) { hub_scroll(1); return; }
	for (int i = 0; i < PER; i++) if (in(cardRect(i), x, y) && page * PER + i < n) { sel = page * PER + i; return; }
}
void hub_scroll(int d) {
	if (sel >= 0) return;
	pthread_mutex_lock(&lock);
	int idx[600], n = shown(idx, 600), pages = n ? (n + PER - 1) / PER : 1;
	pthread_mutex_unlock(&lock);
	page = ((page + d) % pages + pages) % pages;
	atomic_store(&dirty, true);
}
int hub_take(void) { int w = want; want = -1; return w; }
bool hub_take_return(void) { bool r = wantReturn; wantReturn = false; return r; }
void hub_commit(void) {
	if (!readyWaiting) return;
	readyWaiting = false;
	Entry *x = &readyEntry;
	const char *base = strrchr(x->pkg, '/');
	base = base ? base + 1 : x->pkg;
	char pkg[500], save[400], name[48], tag[48], credit[400], who[40], repo[80];
	snprintf(pkg, sizeof pkg, "%s/fw/%s", hubDir, base);
	snprintf(save, sizeof save, "%s/%s.flash", hubDir, x->id);
	snprintf(name, sizeof name, "%s", x->name); upper(name); fit(name, 20);
	snprintf(tag, sizeof tag, "%s FROM THE HUB", x->kind);
	snprintf(who, sizeof who, "%s", x->author); upper(who); fit(who, 26);
	snprintf(repo, sizeof repo, "%s", x->repo); upper(repo); fit(repo, 26);
	snprintf(credit, sizeof credit, "%s|GITHUB.COM/|%s||RUN BY FM1-EMU (MIT)|VIA THE FIRMWARE HUB", who, repo);
	uint32_t accent = x->color ? x->color : kind_color(x->kind);
	fw_hub_set(pkg, save, name, tag, credit, 0x1d2830, accent);
	snprintf(dockedId, sizeof dockedId, "%s", x->id);
	// kept for next time
	char path[400]; snprintf(path, sizeof path, "%s/last.txt", hubDir);
	FILE *f = fopen(path, "w");
	if (f) { fprintf(f, "%s\n%s\n%s\n%s\n%s\n%s\n", x->id, x->pkg, x->name, x->author, x->repo, x->kind); fclose(f); }
	atomic_store(&dirty, true);
}
bool hub_pending(void) { return readyWaiting; }
void hub_set_docked(int fw) { if (fw != docked) { docked = fw; atomic_store(&dirty, true); } }
const char *hub_debug_pick(const char *id) {
	pthread_mutex_lock(&lock);
	int k = -1;
	for (int i = 0; i < nE; i++) if (!strcmp(E[i].id, id)) k = i;
	pthread_mutex_unlock(&lock);
	if (k < 0) return nE ? "not in the catalog" : "no catalog yet";
	tab = 0; pick(k);
	return "";
}
