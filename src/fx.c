// Giant FM-1: the pedalboard's effects (fx.h). Floats, stereo, at the world's rate. Knobs glide to where they're set
// (a delay's time glides too, so turning it bends the repeats' pitch, as on a tape or analog delay). A delay or reverb
// switched off stops taking in sound but lets its repeats and tail ring out; the others crossfade to the dry sound.
#include <math.h>
#include <string.h>
#include "fx.h"

const FxInfo FX_INFO[FX_PEDALS] = {
	{ "DRIVE",     { "GAIN", "TONE", "LEVEL", NULL },       3, 0xd8a12a, 0x1b1712, { 0.35f, 0.55f, 0.55f, 0 }, false },
	{ "CHORUS",    { "RATE", "DEPTH", "MIX", NULL },        3, 0x5cc9b5, 0x0f2a26, { 0.30f, 0.50f, 0.55f, 0 }, false },
	{ "PHASER",    { "RATE", "DEPTH", "FEEDBACK", NULL },   3, 0xe0572f, 0x1f0d08, { 0.25f, 0.70f, 0.45f, 0 }, false },
	{ "DELAY",     { "TIME", "FEEDBACK", "MIX", NULL },     3, 0x4c7bd9, 0xeef2fb, { 0.45f, 0.40f, 0.35f, 0 }, true },
	{ "TAPE ECHO", { "TIME", "REPEATS", "WOBBLE", "MIX" },  4, 0x3f5a3a, 0xe9dfc6, { 0.40f, 0.45f, 0.35f, 0.40f }, true },
	{ "NEBULA",    { "MIX", "DECAY", "SIZE", "MOD" },       4, 0x1d1b3a, 0xc9b8ff, { 0.40f, 0.60f, 0.65f, 0.40f }, true },
};

static float SR = 32000;
static volatile float knobT[FX_PEDALS][FX_KNOBS];   // set (main thread)
static volatile int onT[FX_PEDALS], slotT[FX_SLOTS];
static float knob[FX_PEDALS][FX_KNOBS];             // gliding (audio thread)
static float onAmt[FX_PEDALS];                      // 0 off .. 1 on, gliding

static inline float clampf_(float v, float a, float b) { return v < a ? a : v > b ? b : v; }
static inline float soft(float x) { x = clampf_(x, -3, 3); return x * (27 + x * x) / (27 + 9 * x * x); }   // ~tanh
static inline float expmap(float v, float lo, float hi) { return lo * powf(hi / lo, v); }
#define DENORM 1e-18f

// ---- a delay line: write one sample a time, read back a fractional number of samples
typedef struct { float *b; int n, w; } Line;
static float lineRead(const Line *l, float d) {   // d samples ago (1 .. n-2)
	float p = (float)l->w - d;
	while (p < 0) p += l->n;
	int i = (int)p; float a = p - i;
	int j = i + 1 >= l->n ? 0 : i + 1;
	return l->b[i] + (l->b[j] - l->b[i]) * a;
}
static inline void lineWrite(Line *l, float v) { l->b[l->w] = v; if (++l->w >= l->n) l->w = 0; }

// ---- DRIVE
static float drHp[2], drHpX[2], drLp[2];
static void drive(float *L, float *R, int n, const float *k) {
	float g = 1 + 60 * k[0] * k[0], fc = expmap(k[1], 900, 14000), lvl = k[2] * 0.62f;
	float a = 1 - expf(-6.2831853f * fc / SR), hp = 1 - 6.2831853f * 90 / SR;
	for (int i = 0; i < n; i++) for (int c = 0; c < 2; c++) {
		float *x = c ? &R[i] : &L[i];
		float h = hp * (drHp[c] + *x - drHpX[c]); drHpX[c] = *x; drHp[c] = h;   // (the lows out first: a tighter break-up)
		float y = soft(h * g + 0.08f * h * h * g);                             // (a little uneven: warmer)
		drLp[c] += (y - drLp[c]) * a;
		*x = drLp[c] * lvl;
	}
}

// ---- CHORUS
static float chB[2][2048]; static Line chL[2] = { { chB[0], 2048, 0 }, { chB[1], 2048, 0 } };
static float chPh;
static void chorus(float *L, float *R, int n, const float *k) {
	float rate = expmap(k[0], 0.08f, 6.0f), depth = 0.0004f + k[1] * 0.0056f, mix = k[2];
	for (int i = 0; i < n; i++) {
		chPh += rate / SR; if (chPh >= 1) chPh -= 1;
		for (int c = 0; c < 2; c++) {
			float *x = c ? &R[i] : &L[i];
			float lfo = sinf(6.2831853f * (chPh + c * 0.25f));
			lineWrite(&chL[c], *x);
			float wet = lineRead(&chL[c], (0.012f + depth * lfo) * SR);
			*x = *x * (1 - 0.45f * mix) + wet * 0.75f * mix;
		}
	}
}

// ---- PHASER
static float phX[2][6], phY[2][6], phFb[2], phPh, phA[2];
static void phaser(float *L, float *R, int n, const float *k) {
	float rate = expmap(k[0], 0.05f, 4.0f), depth = k[1], fb = k[2] * 0.85f;
	for (int i = 0; i < n; i++) {
		phPh += rate / SR; if (phPh >= 1) phPh -= 1;
		if ((i & 15) == 0) for (int c = 0; c < 2; c++) {
			float lfo = 0.5f + 0.5f * sinf(6.2831853f * (phPh + c * 0.18f));
			float fc = 180 * powf(1 + depth * 24, lfo);
			float t = tanf(3.14159265f * clampf_(fc, 20, SR * 0.45f) / SR);
			phA[c] = (t - 1) / (t + 1);
		}
		for (int c = 0; c < 2; c++) {
			float *x = c ? &R[i] : &L[i];
			float v = *x + phFb[c] * fb;
			for (int s = 0; s < 6; s++) { float y = phA[c] * v + phX[c][s] - phA[c] * phY[c][s]; phX[c][s] = v; phY[c][s] = y + DENORM; v = y; }
			phFb[c] = soft(v);
			*x = 0.6f * (*x + v);
		}
	}
}

// ---- DELAY: stereo ping-pong
#define DL_N 65536
static float dlB[2][DL_N]; static Line dlL[2] = { { dlB[0], DL_N, 0 }, { dlB[1], DL_N, 0 } };
static float dlTime = 0.4f, dlLp[2];
static void delay(float *L, float *R, int n, const float *k, float on) {
	float target = expmap(k[0], 0.03f, 1.5f) * SR, fb = k[1] * 1.02f, mix = k[2];
	float dry = mix < 0.5f ? 1 : 2 * (1 - mix), wet = fminf(1, 2 * mix);
	for (int i = 0; i < n; i++) {
		dlTime += (target - dlTime) * 0.0004f;
		float wl = lineRead(&dlL[0], dlTime), wr = lineRead(&dlL[1], dlTime);
		float in = 0.5f * (L[i] + R[i]) * on;
		dlLp[0] += (wr - dlLp[0]) * 0.55f; dlLp[1] += (wl - dlLp[1]) * 0.55f;   // (each repeat a touch darker)
		lineWrite(&dlL[0], soft(in + dlLp[0] * fb) + DENORM);
		lineWrite(&dlL[1], soft(dlLp[1] * fb) + DENORM);
		float d = 1 + (dry - 1) * on;
		L[i] = L[i] * d + wl * wet; R[i] = R[i] * d + wr * wet;
	}
}

// ---- TAPE ECHO: a warm, wobbly, saturating echo
#define TP_N 32768
static float tpB[TP_N]; static Line tpL = { tpB, TP_N, 0 };
static float tpTime = 0.3f, tpLp, tpHp, tpHpX, tpW, tpF;
static void tape(float *L, float *R, int n, const float *k, float on) {
	float target = expmap(k[0], 0.06f, 0.8f) * SR, fb = k[1] * 1.08f, wob = k[2], mix = k[3];
	float dry = mix < 0.5f ? 1 : 2 * (1 - mix), wet = fminf(1, 2 * mix) * 0.9f;
	float a = 1 - expf(-6.2831853f * 3200 / SR), hp = 1 - 6.2831853f * 140 / SR;
	for (int i = 0; i < n; i++) {
		tpTime += (target - tpTime) * 0.00025f;
		tpW += 0.55f / SR; if (tpW >= 1) tpW -= 1;
		tpF += 6.8f / SR; if (tpF >= 1) tpF -= 1;
		float mod = (sinf(6.2831853f * tpW) * 0.0028f + sinf(6.2831853f * tpF) * 0.00025f) * wob * SR;
		float w = lineRead(&tpL, tpTime + mod + 4);
		tpLp += (w - tpLp) * a;
		float h = hp * (tpHp + tpLp - tpHpX); tpHpX = tpLp; tpHp = h;
		float in = 0.5f * (L[i] + R[i]) * on;
		lineWrite(&tpL, soft(1.3f * (in + h * fb)) / 1.3f + DENORM);
		float d = 1 + (dry - 1) * on;
		L[i] = L[i] * d + tpLp * wet; R[i] = R[i] * d + tpLp * wet;
	}
}

// ---- NEBULA: a huge, slowly moving reverb. Four diffusers, then eight delay lines feeding each other (a Householder
// mix: no energy lost but what DECAY takes), each line darkened and its length gently swept (MOD)
#define NB_LINES 8
#define NB_N 16384
static float nbB[NB_LINES][NB_N]; static Line nbL[NB_LINES];
static float nbApB[4][2048]; static Line nbAp[4];
static float nbLp[NB_LINES], nbLen[NB_LINES], nbPh[NB_LINES];
static const float NB_MS[NB_LINES] = { 37.1f, 43.7f, 53.3f, 61.9f, 71.1f, 79.7f, 89.3f, 97.9f };
static const float NB_RATE[NB_LINES] = { 0.11f, 0.17f, 0.23f, 0.29f, 0.37f, 0.43f, 0.53f, 0.61f };
static const int NB_AP[4] = { 142, 107, 379, 277 };
static void nebula(float *L, float *R, int n, const float *k, float on) {
	float mix = k[0], size = 0.35f + k[2] * k[2] * 2.4f, modD = k[3] * k[3] * 48;
	float t60 = k[1] >= 0.985f ? 1e9f : expmap(k[1] / 0.985f, 0.6f, 70.0f);   // (all the way up: it holds forever)
	float dry = mix < 0.5f ? 1 : 2 * (1 - mix), wet = fminf(1, 2 * mix);
	float damp = 1 - expf(-6.2831853f * expmap(1 - k[1], 4500, 11000) / SR);
	float g[NB_LINES];
	for (int j = 0; j < NB_LINES; j++) g[j] = t60 > 1e8f ? 1.0f : powf(10, -3 * (NB_MS[j] * 0.001f * size) / t60);
	for (int i = 0; i < n; i++) {
		float x = 0.5f * (L[i] + R[i]) * on * 0.6f;
		for (int a = 0; a < 4; a++) {   // diffusion: the attack smeared into a wash
			float d = lineRead(&nbAp[a], (float)NB_AP[a]);
			float v = x + 0.65f * d;
			lineWrite(&nbAp[a], v + DENORM);
			x = d - 0.65f * v;
		}
		float y[NB_LINES], s = 0;
		for (int j = 0; j < NB_LINES; j++) {
			float target = NB_MS[j] * 0.001f * size * SR;
			nbLen[j] += (target - nbLen[j]) * 0.00005f;
			nbPh[j] += NB_RATE[j] / SR; if (nbPh[j] >= 1) nbPh[j] -= 1;
			float v = lineRead(&nbL[j], nbLen[j] + modD * (1 + sinf(6.2831853f * nbPh[j])) + 2);
			nbLp[j] += (v - nbLp[j]) * damp;
			y[j] = nbLp[j] * g[j];
			s += y[j];
		}
		s *= 2.0f / NB_LINES;
		float oL = 0, oR = 0;
		for (int j = 0; j < NB_LINES; j++) {
			lineWrite(&nbL[j], y[j] - s + x + DENORM);
			oL += (j & 1) ? -y[j] : y[j];
			oR += (j & 2) ? -y[j] : y[j];
		}
		float d = 1 + (dry - 1) * on;
		L[i] = L[i] * d + oL * 0.32f * wet; R[i] = R[i] * d + oR * 0.32f * wet;
	}
}

void fx_init(int rate) {
	SR = (float)rate;
	for (int j = 0; j < NB_LINES; j++) { nbL[j] = (Line){ nbB[j], NB_N, 0 }; nbLen[j] = NB_MS[j] * 0.001f * SR; nbPh[j] = j * 0.13f; }
	for (int a = 0; a < 4; a++) nbAp[a] = (Line){ nbApB[a], 2048, 0 };
	for (int p = 0; p < FX_PEDALS; p++) for (int k = 0; k < FX_KNOBS; k++) knobT[p][k] = knob[p][k] = FX_INFO[p].def[k];
	dlTime = expmap(FX_INFO[FX_DELAY].def[0], 0.03f, 1.5f) * SR;
	tpTime = expmap(FX_INFO[FX_TAPE].def[0], 0.06f, 0.8f) * SR;
	for (int s = 0; s < FX_SLOTS; s++) slotT[s] = -1;
}
void fx_set(int p, int k, float v) { if (p >= 0 && p < FX_PEDALS && k >= 0 && k < FX_KNOBS) knobT[p][k] = clampf_(v, 0, 1); }
void fx_on(int p, bool on) { if (p >= 0 && p < FX_PEDALS) onT[p] = on; }
void fx_order(const int slots[FX_SLOTS]) { for (int s = 0; s < FX_SLOTS; s++) slotT[s] = slots[s]; }

void fx_process(int16_t *io, int frames) {
	static float L[512], R[512];
	while (frames > 0) {
		int n = frames > 512 ? 512 : frames;
		for (int i = 0; i < n; i++) { L[i] = io[2 * i] * (1.0f / 32768); R[i] = io[2 * i + 1] * (1.0f / 32768); }
		float glide = 1 - expf(-(float)n / (0.03f * SR));
		for (int p = 0; p < FX_PEDALS; p++) for (int k = 0; k < FX_KNOBS; k++) knob[p][k] += (knobT[p][k] - knob[p][k]) * glide;
		for (int s = 0; s < FX_SLOTS; s++) {
			int p = slotT[s];
			if (p < 0 || p >= FX_PEDALS) continue;
			float target = onT[p] ? 1.0f : 0.0f, a0 = onAmt[p];
			onAmt[p] += (target - onAmt[p]) * fminf(1, (float)n / (0.015f * SR));
			float on = 0.5f * (a0 + onAmt[p]);
			if (FX_INFO[p].trails) {
				if (p == FX_DELAY) delay(L, R, n, knob[p], on);
				else if (p == FX_TAPE) tape(L, R, n, knob[p], on);
				else nebula(L, R, n, knob[p], on);
			} else {
				if (on < 0.001f) continue;
				static float dL[512], dR[512];
				memcpy(dL, L, n * sizeof(float)); memcpy(dR, R, n * sizeof(float));
				if (p == FX_DRIVE) drive(L, R, n, knob[p]);
				else if (p == FX_CHORUS) chorus(L, R, n, knob[p]);
				else phaser(L, R, n, knob[p]);
				if (on < 0.999f) for (int i = 0; i < n; i++) { L[i] = dL[i] + (L[i] - dL[i]) * on; R[i] = dR[i] + (R[i] - dR[i]) * on; }
			}
		}
		for (int i = 0; i < n; i++) {
			float l = L[i] * 32768, r = R[i] * 32768;
			io[2 * i] = (int16_t)(l > 32767 ? 32767 : l < -32768 ? -32768 : l);
			io[2 * i + 1] = (int16_t)(r > 32767 ? 32767 : r < -32768 ? -32768 : r);
		}
		io += 2 * n; frames -= n;
	}
}
