#include <stdlib.h>
// Giant FM-1: a flat-screen preview with no headset. The same world, firmware and sound, but the camera and the two
// mallets follow a script: the cartridge goes in, the groove starts, a tune is played, steps are set, a knob turns.
// Built only with build.ps1 -Preview (an x86-64 APK for the Android emulator).
// build.ps1 -Phone builds it for a phone instead (GFM_PHONE): no script, the camera is yours to move by touch:
//   drag to look round, two fingers to walk (up: forward) and pinch to zoom, the volume keys to rise and sink;
//   tap the floor to go there, tap a screen, a pedal or a button to press it (the laser's trigger, from where you look).
#include <sys/system_properties.h>
#include <stdio.h>
#include <android_native_app_glue.h>
#include <android/log.h>
#include <aaudio/AAudio.h>
#include <EGL/egl.h>
#include <GLES3/gl3.h>
#include <string.h>
#include <time.h>
#include <sys/stat.h>
#include "gfx.h"
#include "web.h"
#include "hub.h"
#include "world.h"
#include "room.h"
#include "firmware.h"

#define LOG(...) __android_log_print(ANDROID_LOG_INFO, "GiantFM1", __VA_ARGS__)

static EGLDisplay dpy = EGL_NO_DISPLAY; static EGLSurface surf = EGL_NO_SURFACE; static EGLContext ctx = EGL_NO_CONTEXT;
static EGLConfig cfg; static int winW, winH; static bool ready;

static bool egl_up(ANativeWindow *w) {
	if (dpy == EGL_NO_DISPLAY) {
		dpy = eglGetDisplay(EGL_DEFAULT_DISPLAY);
		eglInitialize(dpy, NULL, NULL);
		const EGLint a[] = { EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_DEPTH_SIZE, 24,
		                     EGL_RENDERABLE_TYPE, 0x40, EGL_SURFACE_TYPE, EGL_WINDOW_BIT, EGL_NONE };
		EGLint n = 0;
		if (!eglChooseConfig(dpy, a, &cfg, 1, &n) || n < 1) { LOG("no config"); return false; }
		const EGLint ca[] = { EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE };
		ctx = eglCreateContext(dpy, cfg, EGL_NO_CONTEXT, ca);
	}
	surf = eglCreateWindowSurface(dpy, cfg, w, NULL);
	if (!eglMakeCurrent(dpy, surf, surf, ctx)) { LOG("make current"); return false; }
	eglQuerySurface(dpy, surf, EGL_WIDTH, &winW); eglQuerySurface(dpy, surf, EGL_HEIGHT, &winH);
	return true;
}

static aaudio_data_callback_result_t on_audio(AAudioStream *s, void *ud, void *data, int32_t n) {
	(void)s; (void)ud; world_audio((int16_t *)data, n); return AAUDIO_CALLBACK_RESULT_CONTINUE;
}
static void audio_open(void) {
	AAudioStreamBuilder *b; AAudioStream *s;
	if (AAudio_createStreamBuilder(&b) != AAUDIO_OK) return;
	AAudioStreamBuilder_setSampleRate(b, 32000); AAudioStreamBuilder_setChannelCount(b, 2);
	AAudioStreamBuilder_setFormat(b, AAUDIO_FORMAT_PCM_I16); AAudioStreamBuilder_setDataCallback(b, on_audio, NULL);
	if (AAudioStreamBuilder_openStream(b, &s) == AAUDIO_OK) AAudioStream_requestStart(s);
	AAudioStreamBuilder_delete(b);
}

// ---------------------------------------------------------------- the script
typedef struct { float t, hold; int kind, idx; } Hit;
static int wkey(int w) { int n = 0; for (int k = 0; k < FM1_KEYS; k++) if (fm1_is_white(k) && n++ == w) return k; return 0; }

#define L_HITS 4
#define R_HITS 15
static Hit lh[L_HITS], rh[R_HITS];
static void script(void) {
	Hit l[L_HITS] = { { 6.4f, 0.05f, TGT_BUTTON, BTN_PLAY }, { 11.0f, 0.05f, TGT_BUTTON, BTN_SEQ }, { 13.6f, 0.05f, TGT_BUTTON, BTN_SEQ }, { 17.3f, 0.05f, TGT_BUTTON, BTN_FX } };
	memcpy(lh, l, sizeof l);
	const int tune[8] = { 7, 9, 10, 11, 9, 7, 5, 4 };
	for (int i = 0; i < 8; i++) rh[i] = (Hit){ 6.9f + i * 0.42f, 0.12f, TGT_KEY, wkey(tune[i]) };
	const int steps[4] = { 2, 6, 10, 14 };
	for (int i = 0; i < 4; i++) rh[8 + i] = (Hit){ 11.6f + i * 0.4f, 0.05f, TGT_KEY, wkey(steps[i]) };
	rh[12] = (Hit){ 17.9f, 1.2f, TGT_KEY, wkey(5) };    // FX: RADIO, held
	rh[13] = (Hit){ 19.6f, 0.9f, TGT_KEY, wkey(0) };    // FX: STUTTER, held
	rh[14] = (Hit){ 99, 0, TGT_KEY, 0 };
}
static float smooth(float x) { x = clampf(x, 0, 1); return x * x * (3 - 2 * x); }
static V3 hover_of(const Hit *h) { return vadd(world_target(h->kind, h->idx), v3(0, 0.13f, 0.06f)); }
// the mallet head's place at time t, for one hand's list of hits
static V3 tip_at(const Hit *hits, int n, float t, V3 rest, float from) {
	V3 prev = rest; float prevEnd = from;
	for (int i = 0; i < n; i++) {
		const Hit *h = &hits[i];
		V3 tgt = vadd(world_target(h->kind, h->idx), v3(0, h->kind == TGT_KEY ? 0.02f : 0.025f, 0));
		V3 hov = hover_of(h);
		float a = h->t - 0.12f, b = h->t + h->hold, c = b + 0.16f;
		if (t < a) {   // on the way from the last place to above this one
			float span = a - prevEnd;
			return vlerp(prev, hov, span > 0.01f ? smooth((t - prevEnd) / span) : 1);
		}
		if (t < h->t) return vlerp(hov, vsub(tgt, v3(0, 0.0f, 0)), (t - a) / 0.12f);   // down, fast
		if (t < b) return vsub(tgt, v3(0, 0.012f, 0));
		if (t < c) return vlerp(vsub(tgt, v3(0, 0.012f, 0)), hov, smooth((t - b) / 0.16f));
		prev = hov; prevEnd = c;
	}
	return prev;
}

static void pose_mallet(HandIn *h, V3 tipW, V3 rig, float pitch) {
	Q4 q = qaxis(v3(1, 0, 0), pitch);
	V3 aim = vsub(tipW, qrot(q, v3(0, 0, -0.27f)));
	h->valid = true;
	h->aimRot = h->gripRot = q;
	h->aimPos = vsub(aim, rig);
	h->gripPos = vsub(vadd(aim, qrot(q, v3(0, -0.02f, 0.05f))), rig);
}

static void pose_head(HandIn *h, V3 headW, V3 rig, float pitch) {   // the mallet's head itself at headW
	Q4 q = qaxis(v3(1, 0, 0), pitch);
	V3 aim = vsub(headW, qrot(q, v3(0, 0, -0.40f)));
	h->valid = true;
	h->aimRot = h->gripRot = q;
	h->aimPos = vsub(aim, rig);
	h->gripPos = vsub(vadd(aim, qrot(q, v3(0, -0.02f, 0.05f))), rig);
}
static bool camSet; static V3 camP; static Q4 camQ;
static float fovX = 0.95f;   // half the view's width, radians

#ifdef GFM_PHONE
// ---------------------------------------------------------------- the phone: touch
#include <android/input.h>
static struct { int n, maxN; float cx, cy, spread, sx, sy, t0; bool moved; } TS;
static float lookDX, lookDY, panX, panY, zoomK = 1; static int heightKey;
static bool tapPend; static float tapX, tapY;
static int32_t on_input(struct android_app *app, AInputEvent *e) {
	(void)app;
	if (AInputEvent_getType(e) == AINPUT_EVENT_TYPE_KEY) {
		int k = AKeyEvent_getKeyCode(e);
		if (k != AKEYCODE_VOLUME_UP && k != AKEYCODE_VOLUME_DOWN) return 0;
		heightKey = AKeyEvent_getAction(e) == AKEY_EVENT_ACTION_UP ? 0 : (k == AKEYCODE_VOLUME_UP ? 1 : -1);
		return 1;
	}
	if (AInputEvent_getType(e) != AINPUT_EVENT_TYPE_MOTION) return 0;
	int act = AMotionEvent_getAction(e) & AMOTION_EVENT_ACTION_MASK, n = (int)AMotionEvent_getPointerCount(e);
	float cx = 0, cy = 0, sp = 0;
	for (int i = 0; i < n; i++) { cx += AMotionEvent_getX(e, i); cy += AMotionEvent_getY(e, i); }
	cx /= n; cy /= n;
	for (int i = 0; i < n; i++) sp += hypotf(AMotionEvent_getX(e, i) - cx, AMotionEvent_getY(e, i) - cy);
	sp /= n;
	if (act == AMOTION_EVENT_ACTION_DOWN) {
		TS.n = n; TS.maxN = n; TS.cx = TS.sx = cx; TS.cy = TS.sy = cy; TS.spread = sp; TS.t0 = AMotionEvent_getEventTime(e) * 1e-9f; TS.moved = false;
	} else if (act == AMOTION_EVENT_ACTION_POINTER_DOWN || act == AMOTION_EVENT_ACTION_POINTER_UP) {
		if (n > TS.maxN) TS.maxN = n;
		TS.n = -1;   // (the fingers changed: start over from the next move)
	} else if (act == AMOTION_EVENT_ACTION_MOVE) {
		if (TS.n != n) { TS.n = n; TS.cx = cx; TS.cy = cy; TS.spread = sp; return 1; }
		float dx = cx - TS.cx, dy = cy - TS.cy;
		if (fabsf(cx - TS.sx) + fabsf(cy - TS.sy) > 0.02f * winW) TS.moved = true;
		if (n == 1) { lookDX += dx; lookDY += dy; }
		else { panX += dx; panY += dy; if (TS.spread > 20 && sp > 20) zoomK *= sp / TS.spread; }
		TS.cx = cx; TS.cy = cy; TS.spread = sp;
	} else if (act == AMOTION_EVENT_ACTION_UP) {
		if (fabsf(cx - TS.sx) + fabsf(cy - TS.sy) > 0.02f * winW) TS.moved = true;
		if (TS.n == 1 && TS.maxN == 1) { lookDX += cx - TS.cx; lookDY += cy - TS.cy; }   // (the last of the drag, if its moves came together)
		if (!TS.moved && TS.maxN == 1 && AMotionEvent_getEventTime(e) * 1e-9f - TS.t0 < 0.45f)   // (the events' own times: not when they were read) { tapPend = true; tapX = cx; tapY = cy; }
		TS.n = 0;
	} else if (act == AMOTION_EVENT_ACTION_CANCEL) TS.n = 0;
	return 1;
}
static bool phInit; static V3 phP; static float phYaw, phPitch = -0.35f;
static bool glide; static V3 glideTo;
static int tapPhase; static V3 tapDir;
static Q4 look_q(float yaw, float pitch) { return qmul(qaxis(v3(0, 1, 0), yaw), qaxis(v3(1, 0, 0), pitch)); }
// the camera from what the fingers did since last frame; the right hand, at the eye, for a tap's laser
static void phone_frame(float dt, HandIn hands[2], V3 rig, Q4 rigQ) {
	float per = 2 * tanf(fovX) / (winW > 0 ? winW : 1);   // (radians a pixel, near the middle)
	phYaw += atanf(lookDX * per); phPitch += atanf(lookDY * per); lookDX = lookDY = 0;   // (the scene follows the finger)
	phPitch = clampf(phPitch, -1.45f, 1.45f);
	V3 fwd = v3(-sinf(phYaw), 0, -cosf(phYaw)), right = v3(cosf(phYaw), 0, -sinf(phYaw));
	float mPerPx = 4.0f / (winH > 0 ? winH : 1);
	if (panX != 0 || panY != 0) glide = false;
	phP = vadd(phP, vadd(vmul(fwd, -panY * mPerPx), vmul(right, panX * mPerPx))); panX = panY = 0;
	fovX = clampf(atanf(tanf(fovX) / zoomK), 0.18f, 1.25f); zoomK = 1;
	phP.y = clampf(phP.y + heightKey * 1.2f * dt, 0.25f, 6.0f);
	if (glide) {
		V3 d = vsub(glideTo, phP); float l = vlen(d), step = fmaxf(1.2f, l * 3.0f) * dt;
		if (l <= step) { phP = glideTo; glide = false; } else phP = vadd(phP, vmul(d, step / l));
	}
	camP = phP; camQ = look_q(phYaw, phPitch); camSet = true;
	if (tapPend) {   // a tap: which way it points, from the eye
		tapPend = false;
		float vy = atanf(tanf(fovX) * winH / winW);
		V3 dc = v3((2 * tapX / winW - 1) * tanf(fovX), (1 - 2 * tapY / winH) * tanf(vy), -1);
		tapDir = vnorm(qrot(camQ, dc)); tapPhase = 1;
	}
	if (tapPhase > 0) {   // the right hand at the eye, its laser along the tap: aim (2 frames), then the trigger (3), then let go (2)
		Q4 q = look_q(atan2f(-tapDir.x, -tapDir.z), asinf(clampf(tapDir.y, -1, 1)));
		HandIn *h = &hands[1];
		h->valid = true;
		h->aimRot = h->gripRot = qmul(qconj(rigQ), q);
		h->aimPos = h->gripPos = qrot(qconj(rigQ), vsub(vadd(camP, v3(0, -0.12f, 0)), rig));
		h->trigger = tapPhase >= 3 && tapPhase <= 5 ? 1.0f : 0.0f;
	}
}
// after the world has looked: if the tap's laser found nothing to press, go where it points (the floor, or a few steps)
static void phone_after(void) {
	if (tapPhase == 0) return;
	if (tapPhase == 2) {
		int k = world_debug_laser(1) / 100;
		if (k == 0 || k == 13) {   // (nothing, or only glass)
			tapPhase = 0;
			V3 flat = v3(tapDir.x, 0, tapDir.z); float fl = vlen(flat);
			if (fl < 1e-3f) return;
			flat = vmul(flat, 1 / fl);
			float dist = tapDir.y < -0.03f ? fminf((phP.y - 0.0f) / -tapDir.y * fl, 12.0f) : 2.0f;
			dist = fmaxf(0, dist - 0.45f);   // (stop short, before it, not on it)
			glideTo = vadd(phP, vmul(flat, dist)); glide = true;
			return;
		}
	}
	if (++tapPhase > 7) tapPhase = 0;
}
#endif

void android_main(struct android_app *app) {
	const char *dir = app->activity->internalDataPath;
	if (dir) mkdir(dir, 0777);
	bool started = false;
	struct timespec t0, now, last;
	script();
#ifdef GFM_PHONE
	app->onInputEvent = on_input;
#endif
	while (!app->destroyRequested) {
		int ev; struct android_poll_source *src;
		while (ALooper_pollOnce(ready ? 0 : 100, NULL, &ev, (void **)&src) >= 0) {
			if (src) src->process(app, src);
			if (app->destroyRequested) return;
		}
		if (!app->window) { ready = false; continue; }
		if (!ready) {
			if (!egl_up(app->window)) return;
			ready = true;
			if (!started) {
				gfx_init(); gfx_set_encode(true);
				web_bind(app->activity->vm, app->activity->clazz);
				hub_bind(app->activity->vm, app->activity->clazz);
				world_init(dir);
				{   // adb shell setprop debug.gfm.env N: start in that environment (0 = the studio)
					char pv[PROP_VALUE_MAX] = "";
					if (__system_property_get("debug.gfm.env", pv) > 0 && atoi(pv) > 0) room_set_env(atoi(pv) % ENV_COUNT);
				}
				audio_open();
				clock_gettime(CLOCK_MONOTONIC, &t0); last = t0;
				started = true;
			}
		}
		clock_gettime(CLOCK_MONOTONIC, &now);
		float t = (float)(now.tv_sec - t0.tv_sec) + (now.tv_nsec - t0.tv_nsec) * 1e-9f - 0.5f;
		float dt = (float)(now.tv_sec - last.tv_sec) + (now.tv_nsec - last.tv_nsec) * 1e-9f;
		last = now;
		if (dt <= 0) dt = 1.0f / 60;
		if (dt > 0.1f) dt = 0.1f;   // (a stall: as long as it may be, not a sixtieth, or a mallet moving through it looks fast)

		// the head: first toward the shelf, then round to the FM-1
		float yaw = t < 0 ? 0 : -1.15f * (1 - smooth((t - 1.6f) / 1.6f)) * smooth(t / 0.8f);
		float pitch = -0.18f - 0.32f * smooth((t - 1.8f) / 1.4f);
		V3 headP = v3(0.02f * sinf(t * 0.7f), 1.62f + 0.01f * sinf(t * 1.3f), 0);
		Q4 headQ = qmul(qaxis(v3(0, 1, 0), yaw), qaxis(v3(1, 0, 0), pitch));
		{   // adb shell setprop debug.gfm.cam "x y z yaw pitch" (degrees): look from there instead (for screenshots)
			char pv[PROP_VALUE_MAX] = "";
			float cx, cy, cz, cyaw, cpit;
			camSet = false;
			if (__system_property_get("debug.gfm.cam", pv) > 0 && sscanf(pv, "%f %f %f %f %f", &cx, &cy, &cz, &cyaw, &cpit) == 5) {
				camQ = qmul(qaxis(v3(0, 1, 0), cyaw * 0.0174533f), qaxis(v3(1, 0, 0), cpit * 0.0174533f));
				camP = v3(cx, cy, cz);
				camSet = true;
			}
		}
		{   // adb shell setprop debug.gfm.mallet "L R": the kinds of mallet in each hand (0 single .. 5 sevenths)
			char pv[PROP_VALUE_MAX] = ""; int ml, mr;
			if (started && __system_property_get("debug.gfm.mallet", pv) > 0 && sscanf(pv, "%d %d", &ml, &mr) == 2) { world_debug_mallet(0, ml); world_debug_mallet(1, mr); }
		}
		{   // adb shell setprop debug.gfm.fw N: put cartridge N in at once (instead of the hand carrying the first one)
			static int fwDone;
			char pv[PROP_VALUE_MAX] = "";
#ifdef GFM_PHONE
			fwDone = 1;   // (the phone: you choose on the hub screen)
#endif
			if (!fwDone && started && t > 1.0f) {   // (no setting: the first one, down the tube)
				world_debug_insert(__system_property_get("debug.gfm.fw", pv) > 0 && pv[0] >= '0' && pv[0] <= '9' ? atoi(pv) : 0); fwDone = 1;
			}
		}
		{   // adb shell setprop debug.gfm.hub ID: that Firmware Hub firmware fetched and sent down the tube (once the catalog is in)
			static int hubDone; static float hubTry;
			char pv[PROP_VALUE_MAX] = "";
			if (!hubDone && started && t > 6.0f && t > hubTry && __system_property_get("debug.gfm.hub", pv) > 0 && pv[0]) {
				const char *why = world_debug_hub(pv);
				if (!why[0]) hubDone = 1; else { hubTry = t + 1.0f; LOG("hub %s: %s", pv, why); }
			}
		}
		{   // adb shell setprop debug.gfm.tap "U V SEQ": a tap on the hub screen (each new SEQ taps once)
			static int lastSeq = -1;
			char pv[PROP_VALUE_MAX] = ""; float u, v; int seq;
			if (started && __system_property_get("debug.gfm.tap", pv) > 0 && sscanf(pv, "%f %f %d", &u, &v, &seq) == 3 && seq != lastSeq) { lastSeq = seq; world_debug_hubtap(u, v); }
		}
		V3 rig; Q4 rigQ; world_rig(&rig, &rigQ);
		if (camSet && started) { headP = qrot(qconj(rigQ), vsub(camP, rig)); headQ = qmul(qconj(rigQ), camQ); }   // the debug camera is the head too

		HandIn hands[2]; memset(hands, 0, sizeof hands);
		// the left mallet: the buttons
		pose_mallet(&hands[0], tip_at(lh, L_HITS, t, v3(-0.45f, 1.18f, -0.2f), 3.0f), rig, -0.95f);
		// the right hand: carries the cartridge in, then plays
		if (t < 3.6f) {
			V3 cart = world_target(TGT_SHELF_CART, 0), slot = world_target(TGT_SLOT, 0);
			V3 rest = v3(0.6f, 1.2f, -0.1f), p;
			if (t < 1.4f) p = vlerp(rest, cart, smooth((t - 0.2f) / 1.1f));
			else if (t < 3.3f) { float u = smooth((t - 1.5f) / 1.7f); p = vlerp(cart, slot, u); p.y += sinf(u * (float)M_PI) * 0.25f; }
			else p = slot;
			hands[1].valid = true;
			hands[1].gripRot = hands[1].aimRot = qaxis(v3(1, 0, 0), -0.4f);
			hands[1].gripPos = hands[1].aimPos = vsub(p, rig);
			hands[1].squeeze = (t > 1.35f && t < 3.35f) ? 1.0f : 0.0f;
		} else if (t > 14.2f && t < 16.9f) {   // grab PRESETS and twist the wrist
			V3 e = vadd(world_target(TGT_ENCODER, ENC_PRESETS), v3(0, 0.05f, 0.02f));
			float roll = 1.6f * smooth((t - 14.6f) / 2.0f);
			Q4 q = qmul(qaxis(v3(1, 0, 0), -1.1f), qaxis(v3(0, 0, -1), roll));
			hands[1].valid = true;
			hands[1].gripRot = hands[1].aimRot = q;
			hands[1].gripPos = vsub(e, rig);
			hands[1].aimPos = vsub(vadd(e, qrot(q, v3(0, 0, 0.3f))), rig);   // (mallet held back, clear of the keys)
			hands[1].squeeze = t > 14.45f && t < 16.7f ? 1.0f : 0.0f;
		} else {
			pose_mallet(&hands[1], tip_at(rh, R_HITS, t, v3(0.55f, 1.2f, -0.15f), 3.8f), rig, -0.95f);
		}
		{   // adb shell setprop debug.gfm.drop 1: slow and sure, for the solid mallets (any frame rate). The right hand pushes
			// 8 cm into a key (6-8 s: the mallet stops on it), lets go of it there (7.6 s), leaves, and takes it back (16.5 s);
			// the left strikes three keys slow, medium and fast (10, 12, 14 s)
			char dv[PROP_VALUE_MAX] = "";
			if (t > 4.5f && __system_property_get("debug.gfm.drop", dv) > 0 && atoi(dv) > 0) {
				static bool logOn; if (!logOn) { world_debug_logvel(); logOn = true; }
				V3 ka = world_target(TGT_KEY, wkey(5)), rest = v3(0.55f, 1.2f, -0.15f), up = vadd(ka, v3(0, 0.20f, 0)), deep = vadd(ka, v3(0, -0.08f, 0));
				V3 grip = vadd(ka, v3(0, 0.03f, 0.26f)), head;
				if (t < 6.0f) head = vlerp(rest, up, smooth(t - 5.0f));
				else if (t < 6.5f) head = vlerp(up, deep, smooth((t - 6.0f) / 0.5f));
				else if (t < 8.0f) head = deep;
				else if (t < 9.0f) head = vlerp(deep, rest, smooth(t - 8.0f));
				else head = rest;
				pose_head(&hands[1], head, rig, -0.95f);
				if (t > 15.0f && t < 17.5f) {   // the grip to the lying mallet's handle
					V3 g = t < 16.2f ? vlerp(vadd(rest, v3(0, 0, 0)), grip, smooth((t - 15.0f) / 1.2f)) : t < 16.9f ? grip : vlerp(grip, rest, smooth((t - 16.9f) / 0.6f));
					Q4 q = qaxis(v3(1, 0, 0), -0.6f);
					hands[1].gripRot = hands[1].aimRot = q;
					hands[1].gripPos = vsub(g, rig);
					hands[1].aimPos = vsub(vadd(g, v3(0, 0.15f, 0.10f)), rig);   // (its own mallet held up, clear)
				} else if (t >= 17.5f) pose_head(&hands[1], vadd(rest, v3(0, 0.1f, 0)), rig, -0.95f);
				hands[1].squeeze = (t > 7.6f && t < 7.8f) || (t > 16.5f && t < 16.7f) ? 1.0f : 0.0f;
				// the left: strikes from 15 cm up, coming down in 0.6, 0.25 and 0.08 s
				const float at[3] = { 10, 12, 14 }, down[3] = { 0.6f, 0.25f, 0.08f }; const int kk[3] = { 9, 10, 11 };
				V3 lrest = v3(-0.45f, 1.18f, -0.2f), lh2 = lrest;
				for (int i = 0; i < 3; i++) {
					V3 k = world_target(TGT_KEY, wkey(kk[i])), hi = vadd(k, v3(0, 0.15f + 0.035f, 0)), lo = vadd(k, v3(0, -0.03f, 0));
					float s0 = at[i] - down[i] - 0.9f;   // (to above the key, a pause, then down)
					if (t >= s0 && t < s0 + 0.8f) lh2 = vlerp(lrest, hi, smooth((t - s0) / 0.8f));
					else if (t >= s0 + 0.8f && t < at[i] - down[i]) lh2 = hi;
					else if (t >= at[i] - down[i] && t < at[i]) lh2 = vlerp(hi, lo, (t - (at[i] - down[i])) / down[i]);
					else if (t >= at[i] && t < at[i] + 0.4f) lh2 = lo;
					else if (t >= at[i] + 0.4f && t < at[i] + 0.9f) lh2 = vlerp(lo, lrest, smooth((t - at[i] - 0.4f) / 0.5f));
				}
				pose_head(&hands[0], lh2, rig, -0.95f);
			}
		}
		{   // adb shell setprop debug.gfm.toys "walkers sync panel": walkers on the keys, the balls' SYNC, the settings panel open
			static int toysDone;
			char pv[PROP_VALUE_MAX] = ""; int nw, sy, op;
			{ static int pcDone; if (!pcDone && started && t > 12.0f && __system_property_get("debug.gfm.pc", pv) > 0) { char ty[64] = ""; int ok = 0; sscanf(pv, "%d %63s", &ok, ty); world_debug_pc(ok, ty); pcDone = 1; } }
			{   // debug.gfm.tape 1: record 5.5 s .. 14 s, stop, play it back at 15 s, save at 16 s
				static int tstep; static const float TT[4] = { 5.5f, 14.0f, 15.0f, 16.0f }; static const int TB[4] = { 3, 1, 2, 4 };
				if (started && tstep < 4 && t > TT[tstep] && __system_property_get("debug.gfm.tape", pv) > 0 && atoi(pv) > 0) world_debug_tape(TB[tstep++]);
			}
			if (!toysDone && started && t > 0.6f && __system_property_get("debug.gfm.toys", pv) > 0 && sscanf(pv, "%d %d %d", &nw, &sy, &op) == 3) { world_debug_toys(nw, sy, op); toysDone = 1; }
		}
		{   // adb shell setprop debug.gfm.balls N: drop N balls over the keys
			static int ballsDone;
			char pv[PROP_VALUE_MAX] = "";
			{ char sv[PROP_VALUE_MAX] = ""; if (started && __system_property_get("debug.gfm.shake", sv) > 0 && atof(sv) > 0 && t > atof(sv) && t < atof(sv) + 0.6f) world_debug_shake(t - (float)atof(sv)); }   // (debug.gfm.shake T: shake at T s)
			if (!ballsDone && started && t > 0.6f && __system_property_get("debug.gfm.balls", pv) > 0 && atoi(pv) != 0) { world_debug_balls(atoi(pv)); ballsDone = 1; }
		}
		{   // adb shell setprop debug.gfm.laser N: the right hand stands back and lasers shelf cartridge N into the dock
			static int lzCart = -2;
			char pv[PROP_VALUE_MAX] = "";
			if (lzCart == -2) lzCart = __system_property_get("debug.gfm.laser", pv) > 0 && pv[0] >= '0' && pv[0] <= '9' ? atoi(pv) : -1;
			if (lzCart >= 0 && t > 0) {
				static V3 cartAt; static int got;
				if (!got) { cartAt = world_target(TGT_SHELF_CART, lzCart); got = 1; }
				V3 grip = v3(0.25f, 1.25f, 0.05f), slot = world_target(TGT_SLOT, 0);
				V3 to = t < 2.2f ? cartAt : vlerp(cartAt, vadd(slot, v3(0, 0.15f, 0)), fminf(1, smooth((t - 2.2f) / 1.0f)));
				V3 d = vsub(to, grip); float l = sqrtf(d.x * d.x + d.y * d.y + d.z * d.z);
				Q4 q = qmul(qaxis(v3(0, 1, 0), atan2f(-d.x, -d.z)), qaxis(v3(1, 0, 0), asinf(d.y / l)));
				memset(&hands[1], 0, sizeof hands[1]);
				hands[1].valid = true;
				hands[1].aimRot = hands[1].gripRot = qmul(qconj(rigQ), q);   // (the hands are in the rig's frame)
				hands[1].aimPos = hands[1].gripPos = qrot(qconj(rigQ), vsub(grip, rig));
				hands[1].squeeze = t > 1.2f && t < 3.6f ? 1.0f : 0.0f;
				static int lastK = -1; int k = world_debug_laser(1);
				if (k != lastK) { __android_log_print(ANDROID_LOG_INFO, "GiantFM1", "laser: t %.2f -> %d", t, k); lastK = k; }
			}
		}
#ifdef GFM_PHONE
		{   // adb shell setprop debug.gfm.ptap "X Y SEQ": a tap at that pixel (each new SEQ once), for testing without a finger
			static int lastSeq = -1; char pv[PROP_VALUE_MAX] = ""; float x, y; int seq;
			if (__system_property_get("debug.gfm.ptap", pv) > 0 && sscanf(pv, "%f %f %d", &x, &y, &seq) == 3 && seq != lastSeq) { if (lastSeq != -1 || seq > 0) { tapPend = true; tapX = x; tapY = y; } lastSeq = seq; }
		}
		memset(hands, 0, sizeof hands);
		if (phInit) {
			phone_frame(dt, hands, rig, rigQ);
			headP = qrot(qconj(rigQ), vsub(camP, rig)); headQ = qmul(qconj(rigQ), camQ);
		} else { headP = v3(0, 1.62f, 0); headQ = qident(); camSet = false; }
#endif
		Haptic hap[2];
		world_update(dt, hands, headP, headQ, hap);
#ifdef GFM_PHONE
		if (!phInit && started) {   // (where you stand, once the world has put you there: at the FM-1, facing it)
			world_rig(&rig, &rigQ);
			phP = vadd(rig, qrot(rigQ, v3(0, 1.62f, 0))); V3 f = qrot(rigQ, v3(0, 0, -1)); phYaw = atan2f(-f.x, -f.z); phInit = true;
			LOG("phone: camera at %.2f %.2f %.2f", phP.x, phP.y, phP.z);
		}
		phone_after();
#endif

		glViewport(0, 0, winW, winH);
		glClearColor(0.018f, 0.014f, 0.04f, 1);
		glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
		float hx = fovX, vy = atanf(tanf(hx) * winH / winW);
		V3 ep = vadd(rig, qrot(rigQ, headP)); Q4 eq = qmul(rigQ, headQ);
		if (camSet) { ep = camP; eq = camQ; }   // (the world, not the rig: the room as it stands)
		gfx_begin_eye(mfrustum(-hx, hx, -vy, vy, 0.05f, 100), mview(ep, eq), ep);
		world_render();
		eglSwapBuffers(dpy, surf);
	}
}
