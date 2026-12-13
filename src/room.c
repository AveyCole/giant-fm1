// Giant FM-1: where the FM-1 stands. Six environments, swapped with A / X: a plain studio (drawn here), and five
// baked models (Poolrooms, Liminal, Loft 16, Interior 20, Old Factory) embedded from envs.bin.
#include <math.h>
#include <string.h>
#include <stdlib.h>
#include "room.h"
#include "gfx.h"
#include "canvas.h"
#include "vmath.h"

// the studio's box (the FM-1, its shelf and the monitor in world.c are placed in it)
#define X0 -3.40f
#define X1  3.30f
#define Z0 -2.90f
#define Z1  2.90f
#define HH  2.65f
#define PI_F 3.14159265f

static unsigned tFloor, tRug, tWall, tShadow;
static int curEnv = ENV_STUDIO;
static float T;

// Embedded binary bundle of all 5 GLB environments (Poolrooms, Liminal, Loft 16, Interior 20, Old Factory)
__asm__(
	".section .rodata\n"
	".balign 16\n"
	".global g_envs_bin\n"
	"g_envs_bin:\n"
	".incbin \"envs.bin\"\n"
	".previous\n"
);
extern const uint8_t g_envs_bin[];

typedef struct {
	int mesh;
	int texIdx;
	Col col;
	float emit, spec;
	uint32_t flags;
} EnvPart;

typedef struct {
	bool loaded;
	int nTex;
	unsigned tex[24];
	int nParts;
	EnvPart parts[24];
} GlbEnv;

static GlbEnv glbEnvs[ENV_COUNT - 1];   // index = env - 1 (0..4)
// each model room made larger, about the FM-1 (the middle of the room): room for the shelf, the PC and the pedalboard
// (the loft's model is half as big again as life: made smaller, its furniture life-size, the FM-1 still giant)
static const float ENV_SCALE[ENV_COUNT - 1] = { 1.6f, 1.0f, 0.75f, 1.0f, 1.15f };
// then moved: its floor to y 0 (under the FM-1), and the loft so the FM-1 and the rest stand in the open back right
// of its sunken living area
static const float ENV_OFF[ENV_COUNT - 1][3] = { { 0, -0.148f * 1.6f, 0 }, { 0, 0, 0 }, { -0.9f, -0.211f * 0.75f, -0.3f }, { 0, 0, 0 }, { 0, -0.02f * 1.15f, 0 } };
// each environment's triangles (world space, 9 floats each), kept to find room for the shelf (room_box_clear)
static struct { int n; float *t; } envTris[ENV_COUNT - 1];

static unsigned decode_bc1_tex(const uint8_t *src, int W, int H, bool repeat)
{
	uint32_t *px = (uint32_t *)malloc((size_t)W * H * sizeof(uint32_t));
	if (!px) return 0;
	int bw = W / 4, bh = H / 4;
	for (int by = 0; by < bh; by++) {
		for (int bx = 0; bx < bw; bx++) {
			uint16_t c0 = (uint16_t)(src[0] | (src[1] << 8));
			uint16_t c1 = (uint16_t)(src[2] | (src[3] << 8));
			uint32_t bits = (uint32_t)src[4] | ((uint32_t)src[5] << 8) | ((uint32_t)src[6] << 16) | ((uint32_t)src[7] << 24);
			src += 8;
			uint32_t r0 = ((c0 >> 11) & 31) * 255 / 31, g0 = ((c0 >> 5) & 63) * 255 / 63, b0 = (c0 & 31) * 255 / 31;
			uint32_t r1 = ((c1 >> 11) & 31) * 255 / 31, g1 = ((c1 >> 5) & 63) * 255 / 63, b1 = (c1 & 31) * 255 / 31;
			uint32_t pal[4];
			pal[0] = 0xff000000u | (b0 << 16) | (g0 << 8) | r0;
			pal[1] = 0xff000000u | (b1 << 16) | (g1 << 8) | r1;
			if (c0 > c1) {
				pal[2] = 0xff000000u | (((2 * b0 + b1 + 1) / 3) << 16) | (((2 * g0 + g1 + 1) / 3) << 8) | ((2 * r0 + r1 + 1) / 3);
				pal[3] = 0xff000000u | (((b0 + 2 * b1 + 1) / 3) << 16) | (((g0 + 2 * g1 + 1) / 3) << 8) | ((r0 + 2 * r1 + 1) / 3);
			} else {
				pal[2] = 0xff000000u | (((b0 + b1) / 2) << 16) | (((g0 + g1) / 2) << 8) | ((r0 + r1) / 2);
				pal[3] = 0x00000000u;   // BC1 1-bit alpha cutout (plants/foliage)
			}
			for (int py = 0; py < 4; py++) {
				uint32_t *row = px + (by * 4 + py) * W + bx * 4;
				for (int px0 = 0; px0 < 4; px0++) {
					row[px0] = pal[bits & 3u];
					bits >>= 2;
				}
			}
		}
	}
	unsigned t = gfx_tex_create(W, H, px, false);
	if (repeat) gfx_tex_repeat(t);
	free(px);
	return t;
}

static uint32_t rd_u32(const uint8_t **p) { uint32_t v; memcpy(&v, *p, 4); *p += 4; return v; }
static int32_t  rd_i32(const uint8_t **p) { int32_t  v; memcpy(&v, *p, 4); *p += 4; return v; }
static float    rd_f32(const uint8_t **p) { float    v; memcpy(&v, *p, 4); *p += 4; return v; }

static void ensure_glb_env(int idx)
{
	if (idx < 0 || idx >= ENV_COUNT - 1 || glbEnvs[idx].loaded) return;
	const uint8_t *p = g_envs_bin;
	uint32_t numEnvs = rd_u32(&p);
	if ((uint32_t)idx >= numEnvs) return;
	for (uint32_t e = 0; e <= (uint32_t)idx; e++) {
		uint32_t nTex = rd_u32(&p);
		if (e == (uint32_t)idx) {
			glbEnvs[idx].nTex = (int)(nTex > 24 ? 24 : nTex);
			for (uint32_t t = 0; t < nTex; t++) {
				uint32_t w = rd_u32(&p), h = rd_u32(&p), rep = rd_u32(&p);
				size_t sz = (size_t)(w / 4) * (h / 4) * 8;
				if (t < 24) glbEnvs[idx].tex[t] = decode_bc1_tex(p, (int)w, (int)h, rep != 0);
				p += sz;
			}
			uint32_t nParts = rd_u32(&p);
			glbEnvs[idx].nParts = (int)(nParts > 24 ? 24 : nParts);
			for (uint32_t k = 0; k < nParts; k++) {
				int32_t ti = rd_i32(&p);
				float r = rd_f32(&p), g = rd_f32(&p), b = rd_f32(&p), a = rd_f32(&p);
				float emit = rd_f32(&p), spec = rd_f32(&p);
				uint32_t flags = rd_u32(&p), nv = rd_u32(&p), ni = rd_u32(&p);
				const float *vf = (const float *)p; p += (size_t)nv * 8 * sizeof(float);
				const uint32_t *ix = (const uint32_t *)p; p += (size_t)ni * sizeof(uint32_t);
				{   // keep its triangles
					float *t = (float *)realloc(envTris[idx].t, (size_t)(envTris[idx].n + ni / 3) * 9 * sizeof(float));
					if (t) {
						envTris[idx].t = t;
						for (uint32_t i = 0; i + 2 < ni; i += 3)
							for (int c = 0; c < 3; c++) {
								const float *v = vf + (size_t)ix[i + c] * 8;
								float *d = t + ((size_t)envTris[idx].n + i / 3) * 9 + c * 3;
								d[0] = v[0] * ENV_SCALE[idx] + ENV_OFF[idx][0]; d[1] = v[1] * ENV_SCALE[idx] + ENV_OFF[idx][1]; d[2] = v[2] * ENV_SCALE[idx] + ENV_OFF[idx][2];
							}
						envTris[idx].n += (int)(ni / 3);
					}
				}
				if (k < 24) {
					GfxVtx *v = (GfxVtx *)malloc((size_t)nv * sizeof(GfxVtx));
					if (v) {
						for (uint32_t i = 0; i < nv; i++) {
							const float *s = vf + i * 8;
							v[i].p[0] = s[0]; v[i].p[1] = s[1]; v[i].p[2] = s[2];
							v[i].n[0] = s[3]; v[i].n[1] = s[4]; v[i].n[2] = s[5];
							v[i].t[0] = s[6]; v[i].t[1] = s[7];
							v[i].c[0] = 1.0f; v[i].c[1] = 1.0f; v[i].c[2] = 1.0f; v[i].c[3] = 0.0f;
						}
						glbEnvs[idx].parts[k].mesh = gfx_mesh_create(v, (int)nv, ix, (int)ni);
						free(v);
					} else {
						glbEnvs[idx].parts[k].mesh = -1;
					}
					glbEnvs[idx].parts[k].texIdx = ti;
					glbEnvs[idx].parts[k].col = col(r, g, b, a);
					glbEnvs[idx].parts[k].emit = emit;
					glbEnvs[idx].parts[k].spec = spec;
					glbEnvs[idx].parts[k].flags = flags;
				}
			}
			glbEnvs[idx].loaded = true;
		} else {
			for (uint32_t t = 0; t < nTex; t++) {
				uint32_t w = rd_u32(&p), h = rd_u32(&p); rd_u32(&p);
				p += (size_t)(w / 4) * (h / 4) * 8;
			}
			uint32_t nParts = rd_u32(&p);
			for (uint32_t k = 0; k < nParts; k++) {
				p += 32; // texIdx(4) + col(16) + emit(4) + spec(4) + flags(4)
				uint32_t nv = rd_u32(&p), ni = rd_u32(&p);
				p += (size_t)nv * 8 * sizeof(float) + (size_t)ni * sizeof(uint32_t);
			}
		}
	}
}

// ---------------------------------------------------------------- deterministic PRNG & helpers
static uint32_t seed = 202612;
static uint32_t rnd(void) { seed = seed * 1664525u + 1013904223u; return seed >> 8; }
static float frnd(void) { return (float)(rnd() & 0xffff) / 65535.0f; }
static uint32_t lerp3(uint32_t a, uint32_t b, float t)
{
	if (t < 0) t = 0;
	if (t > 1) t = 1;
	uint32_t r = 0;
	for (int s = 0; s < 24; s += 8) {
		float ca = (float)((a >> s) & 255), cb = (float)((b >> s) & 255);
		r |= (uint32_t)(ca + (cb - ca) * t + 0.5f) << s;
	}
	return r;
}
static uint32_t shade(uint32_t c, float f) { return lerp3(0, c, f > 1 ? 1 : f); }

static unsigned tex(int w, int h, const uint32_t *px, bool repeat)
{
	unsigned t = gfx_tex_create(w, h, px, false);
	if (repeat) gfx_tex_repeat(t);
	return t;
}

// narrow oak planks
static unsigned make_floor(void)
{
	enum { N = 256 };
	static uint32_t px[N * N];
	for (int band = 0; band < 10; band++) {
		int x0 = band * N / 10, x1 = (band + 1) * N / 10;
		int y = -(int)(rnd() % 180);
		while (y < N) {
			int len = 95 + (int)(rnd() % 140);
			uint32_t base = lerp3(0x8e5624, 0xbc7a3a, frnd());
			float ph = frnd() * 6.28f;
			for (int yy = y; yy < y + len; yy++) for (int x = x0; x < x1; x++) {
				if (yy < 0 || yy >= N) continue;
				float g = 0.87f + 0.08f * sinf(x * 0.85f + ph + 0.14f * sinf(yy * 0.05f)) + 0.04f * sinf(yy * 0.27f + x * 0.5f);
				bool edge = (x == x0) || (yy == y);
				px[yy * N + x] = rgb(edge ? 0x3b200e : shade(base, g));
			}
			y += len;
		}
	}
	return tex(N, N, px, true);
}

// plush mottled grey rug with thin off-white hexagon lines
static unsigned make_rug(void)
{
	enum { W = 128, H = 222 };
	static uint32_t px[W * H];
	const float rx = 1.0f, ry = 1.7320508f;
	for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) {
		float u = (x + 0.5f) / W, v = (y + 0.5f) / H * ry;
		float ax = fmodf(u, rx) - 0.5f, ay = fmodf(v, ry) - ry / 2;
		float bx = fmodf(u + 0.5f, rx) - 0.5f, by = fmodf(v + ry / 2, ry) - ry / 2;
		float gx, gy;
		if (ax * ax + ay * ay < bx * bx + by * by) { gx = ax; gy = ay; } else { gx = bx; gy = by; }
		gx = fabsf(gx); gy = fabsf(gy);
		float d = fmaxf(gx * 0.5f + gy * 0.8660254f, gx);
		float e = 0.5f - d;
		float pile = 0.5f + 0.25f * sinf(x * 1.9f + y * 2.7f) + 0.25f * (frnd() - 0.5f);
		uint32_t base = lerp3(0x787b7e, 0x8d9093, pile);
		float line = e < 0.015f ? 1.0f : (e < 0.026f ? (0.026f - e) / 0.011f : 0.0f);
		px[y * W + x] = rgb(lerp3(base, 0xcaccd0, line * 0.78f));
	}
	return tex(W, H, px, true);
}

static unsigned make_wall(void)    // flat matte plaster with gentle texture
{
	enum { N = 128 };
	static uint32_t px[N * N];
	for (int y = 0; y < N; y++) for (int x = 0; x < N; x++) {
		float m = 0.975f + 0.008f * sinf(x * 0.2454f * 2 + 1.3f * sinf(y * 0.0491f * 4)) + 0.022f * (frnd() - 0.5f);
		uint32_t g = (uint32_t)(255 * (m > 1 ? 1 : m));
		px[y * N + x] = 0xff000000u | g << 16 | g << 8 | g;
	}
	return tex(N, N, px, true);
}

static unsigned make_shadow(void)  // soft dark contact shadow
{
	enum { N = 64 };
	static uint32_t px[N * N];
	for (int y = 0; y < N; y++) for (int x = 0; x < N; x++) {
		float dx = (x + 0.5f) / N * 2 - 1, dy = (y + 0.5f) / N * 2 - 1, r = sqrtf(dx * dx + dy * dy);
		float a = r >= 1 ? 0 : (1 - r) * (1 - r) * (3 - 2 * (1 - r));
		px[y * N + x] = (uint32_t)(a * 190) << 24;
	}
	return tex(N, N, px, false);
}

static void apply_env_lights(int env)
{
	if (env == ENV_POOLROOMS) {
		static const V3 LP[] = {
			{  0.0f, 4.4f, -1.2f },
			{ -4.2f, 3.8f,  2.0f },
			{  4.2f, 3.8f, -4.5f },
			{ -7.5f, 3.4f,  2.8f },
			{  0.0f, 0.4f, -1.0f }
		};
		Col LC[] = {
			col(0.88f, 0.98f, 1.08f, 1),
			col(0.75f, 0.92f, 1.02f, 1),
			col(0.70f, 0.88f, 1.00f, 1),
			col(1.25f, 1.32f, 1.38f, 1),
			col(0.24f, 0.68f, 0.82f, 1)
		};
		static const float LR[] = { 9.5f, 8.0f, 8.0f, 10.0f, 5.0f };
		gfx_set_lights(5, LP, LC, LR);
		gfx_set_room(-7.8f, 7.8f, -9.8f, 7.8f, 4.9f);
	} else if (env == ENV_LIMINAL) {
		static const V3 LP[] = {
			{  0.0f, 3.8f, -2.0f },
			{  1.5f, 2.2f,  1.0f },
			{ -1.5f, 2.2f, -0.5f }
		};
		Col LC[] = {
			col(1.18f, 0.96f, 0.62f, 1),
			col(0.85f, 0.72f, 0.50f, 1),
			col(0.65f, 0.58f, 0.45f, 1)
		};
		static const float LR[] = { 8.0f, 6.5f, 6.5f };
		gfx_set_lights(3, LP, LC, LR);
		gfx_set_room(0, 0, 0, 0, 0);   // baked lightmap: disable procedural box AO
	} else if (env == ENV_LOFT || env == ENV_INTERIOR20) {
		static const V3 LP[] = {
			{  0.0f, 4.5f, -1.5f },
			{ -3.5f, 3.2f,  2.0f },
			{  3.5f, 3.2f, -3.0f },
			{  0.0f, 2.2f,  3.5f }
		};
		Col LC[] = {
			col(1.15f, 1.05f, 0.90f, 1),
			col(0.85f, 0.88f, 0.96f, 1),
			col(0.95f, 0.85f, 0.72f, 1),
			col(0.70f, 0.72f, 0.78f, 1)
		};
		static const float LR[] = { 12.0f, 10.0f, 10.0f, 9.0f };
		gfx_set_lights(4, LP, LC, LR);
		gfx_set_room(0, 0, 0, 0, 0);
	} else if (env == ENV_FACTORY) {
		static const V3 LP[] = {
			{  0.0f, 5.5f, -2.0f },
			{ -5.0f, 4.8f,  1.5f },
			{  5.0f, 4.8f, -5.0f },
			{  0.0f, 2.5f,  2.5f }
		};
		Col LC[] = {
			col(1.05f, 0.96f, 0.82f, 1),
			col(0.68f, 0.78f, 0.92f, 1),
			col(0.95f, 0.72f, 0.48f, 1),
			col(0.55f, 0.62f, 0.72f, 1)
		};
		static const float LR[] = { 16.0f, 14.0f, 14.0f, 10.0f };
		gfx_set_lights(4, LP, LC, LR);
		gfx_set_room(0, 0, 0, 0, 0);
	} else {   // the studio: two warm ceiling lights, a cool one over the FM-1, a lamp in the back left corner
		static const V3 LP[] = {
			{ -0.9f, HH - 0.25f, -0.4f }, { 1.3f, HH - 0.25f, -0.4f }, { 0.0f, 1.9f, -1.4f }, { -2.95f, 1.3f, -1.75f },
		};
		Col LC[] = { col(1.0f, 0.88f, 0.70f, 1), col(1.0f, 0.88f, 0.70f, 1), col(0.55f, 0.66f, 0.85f, 1), col(0.95f, 0.70f, 0.45f, 1) };
		static const float LR[] = { 4.0f, 4.0f, 2.6f, 2.0f };
		gfx_set_lights(4, LP, LC, LR);
		gfx_set_room(X0, X1, Z0, Z1, HH);
	}
}

// triangle / box overlap (separating axes), the box centred at the origin with half-sizes h
static bool tri_box(const V3 v[3], V3 h) {
	float mn, mx;
#define AXTEST(a) do { V3 A = (a); float r = h.x * fabsf(A.x) + h.y * fabsf(A.y) + h.z * fabsf(A.z); \
		float p0 = vdot(v[0], A), p1 = vdot(v[1], A), p2 = vdot(v[2], A); \
		mn = fminf(p0, fminf(p1, p2)); mx = fmaxf(p0, fmaxf(p1, p2)); if (mn > r || mx < -r) return false; } while (0)
	V3 e[3] = { vsub(v[1], v[0]), vsub(v[2], v[1]), vsub(v[0], v[2]) }, ax[3] = { { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 } };
	for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) { V3 a = vcross(ax[i], e[j]); if (vdot(a, a) > 1e-12f) AXTEST(a); }
	for (int i = 0; i < 3; i++) AXTEST(ax[i]);
	AXTEST(vcross(e[0], e[1]));
#undef AXTEST
	return true;
}
int room_box_hits(V3 c, Q4 q, V3 h, int stop)
{
	Q4 qi = qconj(q);
	int n = 0;
	if (curEnv == ENV_STUDIO) {   // the studio: inside its walls
		for (int k = 0; k < 8; k++) {
			V3 w = vadd(c, qrot(q, v3(k & 1 ? h.x : -h.x, k & 2 ? h.y : -h.y, k & 4 ? h.z : -h.z)));
			if (w.x < X0 + 0.02f || w.x > X1 - 0.55f || w.z < Z0 + 0.02f || w.z > Z1 - 0.02f) n++;
			if (fabsf(w.x + 2.95f) < 0.26f && fabsf(w.z + 1.75f) < 0.26f && w.y < 1.70f) n++;   // (the floor lamp)
		}
		{   // (the lamp inside the box, between its corners)
			V3 l = qrot(qi, vsub(v3(-2.95f, 0.8f, -1.75f), c));
			if (fabsf(l.x) < h.x + 0.22f && fabsf(l.z) < h.z + 0.22f && fabsf(l.y) < h.y + 0.8f) n += 4;
		}
		return n;
	}
	int idx = curEnv - 1;
	ensure_glb_env(idx);
	float rr = sqrtf(vdot(h, h));
	for (int i = 0; i < envTris[idx].n && n < stop; i++) {
		const float *t = envTris[idx].t + (size_t)i * 9;
		V3 v[3];
		for (int k = 0; k < 3; k++) v[k] = vsub(v3(t[k * 3], t[k * 3 + 1], t[k * 3 + 2]), c);
		// (quick reject: the triangle's box against the sphere round this one)
		if (fminf(v[0].x, fminf(v[1].x, v[2].x)) > rr || fmaxf(v[0].x, fmaxf(v[1].x, v[2].x)) < -rr ||
		    fminf(v[0].y, fminf(v[1].y, v[2].y)) > rr || fmaxf(v[0].y, fmaxf(v[1].y, v[2].y)) < -rr ||
		    fminf(v[0].z, fminf(v[1].z, v[2].z)) > rr || fmaxf(v[0].z, fmaxf(v[1].z, v[2].z)) < -rr) continue;
		for (int k = 0; k < 3; k++) v[k] = qrot(qi, v[k]);
		if (tri_box(v, h)) n++;
	}
	return n;
}

void room_set_env(int env)
{
	if (env < 0 || env >= ENV_COUNT) env = 0;
	curEnv = env;
	apply_env_lights(curEnv);
}
int room_get_env(void) { return curEnv; }
void room_next_env(void) { room_set_env((curEnv + 1) % ENV_COUNT); }
const char *room_env_name(int env)
{
	static const char *NAMES[ENV_COUNT] = { "STUDIO", "POOLROOMS", "LIMINAL", "LOFT 16", "INTERIOR 20", "OLD FACTORY" };
	return (env >= 0 && env < ENV_COUNT) ? NAMES[env] : NAMES[0];
}

void room_init(void)
{
	tFloor = make_floor(); tRug = make_rug(); tWall = make_wall(); tShadow = make_shadow();
	apply_env_lights(curEnv);
}
void room_update(float dt) { T += dt; }

// ---------------------------------------------------------------- drawing
static Q4 FACE_PZ, FACE_NZ, FACE_PX, FACE_NX, FACE_UP, FACE_DN;
static const Col WHITE = { 1, 1, 1, 1 };
static void quad(V3 c, Q4 q, float w, float h, Col col, unsigned t, const float *uv, float emit) { gfx_draw(MESH_QUAD, mtrs(c, q, v3(w, h, 1)), col, t, uv, emit); }
static void box(float cx, float cy, float cz, float sx, float sy, float sz, uint32_t c, float emit) { gfx_draw(MESH_BOX, mtrs(v3(cx, cy, cz), qident(), v3(sx, sy, sz)), hexcol(c, 1), 0, NULL, emit); }
static void shadow(float x, float z, float w, float d, float a)
{
	gfx_draw(MESH_QUAD, mtrs(v3(x, 0.006f, z), FACE_UP, v3(w, d, 1)), col(1, 1, 1, a), tShadow, NULL, 0);
}

// the studio: oak floor, a rug under the FM-1, slate-blue walls over a dark skirting, acoustic panels on the far
// wall, two round ceiling lights, a low bench along the right wall and a floor lamp in the left corner
static void draw_studio(void)
{
	float W_ = X1 - X0, D_ = Z1 - Z0, cx = (X0 + X1) / 2, cz = (Z0 + Z1) / 2;
	float fuv[4] = { 0, 0, W_ / 1.2f, D_ / 1.2f }, wuv[4] = { 0, 0, 3, 2 };
	quad(v3(cx, 0, cz), FACE_UP, W_, D_, WHITE, tFloor, fuv, 0.0f);
	quad(v3(cx, HH, cz), FACE_DN, W_, D_, hexcol(0xe9e6df, 1), 0, NULL, 0.08f);
	Col wall = hexcol(0x5d6b78, 1);
	quad(v3(cx, HH / 2, Z0), FACE_PZ, W_, HH, wall, tWall, wuv, 0.0f);
	quad(v3(cx, HH / 2, Z1), FACE_NZ, W_, HH, wall, tWall, wuv, 0.0f);
	quad(v3(X0, HH / 2, cz), FACE_PX, D_, HH, wall, tWall, wuv, 0.0f);
	quad(v3(X1, HH / 2, cz), FACE_NX, D_, HH, wall, tWall, wuv, 0.0f);
	// skirting and a ceiling cove
	box(cx, 0.05f, Z0 + 0.01f, W_, 0.10f, 0.02f, 0x24282d, 0); box(cx, 0.05f, Z1 - 0.01f, W_, 0.10f, 0.02f, 0x24282d, 0);
	box(X0 + 0.01f, 0.05f, cz, 0.02f, 0.10f, D_, 0x24282d, 0); box(X1 - 0.01f, 0.05f, cz, 0.02f, 0.10f, D_, 0x24282d, 0);
	box(cx, HH - 0.03f, Z0 + 0.02f, W_, 0.06f, 0.04f, 0xd9d4ca, 0.05f); box(cx, HH - 0.03f, Z1 - 0.02f, W_, 0.06f, 0.04f, 0xd9d4ca, 0.05f);
	box(X0 + 0.02f, HH - 0.03f, cz, 0.04f, 0.06f, D_, 0xd9d4ca, 0.05f); box(X1 - 0.02f, HH - 0.03f, cz, 0.04f, 0.06f, D_, 0xd9d4ca, 0.05f);
	// acoustic panels: a staggered row on the far wall, two on each side wall
	static const uint32_t PANEL[4] = { 0x2f3a46, 0x3b4a58, 0x8a4f3a, 0x2f3a46 };
	for (int i = 0; i < 8; i++) {
		float x = X0 + 0.45f + i * (W_ - 0.9f) / 7, y = 2.05f + ((i & 1) ? 0.12f : -0.12f);
		box(x, y, Z0 + 0.03f, 0.42f, 0.42f, 0.05f, PANEL[i & 3], 0.02f);
	}
	for (int i = 0; i < 2; i++) {
		box(X0 + 0.03f, 1.75f, -1.6f + i * 1.2f, 0.05f, 0.9f, 0.55f, 0x3b4a58, 0.02f);
		box(X1 - 0.03f, 1.75f, -1.6f + i * 1.2f, 0.05f, 0.9f, 0.55f, 0x3b4a58, 0.02f);
	}
	// the rug under the FM-1
	float ruv[4] = { 0, 0, 1, 1 };
	quad(v3(0.0f, 0.004f, -0.85f), FACE_UP, 3.0f, 2.0f, WHITE, tRug, ruv, 0.0f);
	// ceiling lights
	for (int i = 0; i < 2; i++) {
		float x = i ? 1.3f : -0.9f;
		gfx_draw(MESH_CYL, mtrs(v3(x, HH - 0.03f, -0.4f), qident(), v3(0.42f, 0.04f, 0.42f)), hexcol(0xfff4e0, 1), 0, NULL, 1.0f);
	}
	// a low bench along the right wall, a floor lamp in the back left corner (clear of the hub screen)
	box(X1 - 0.25f, 0.42f, -0.2f, 0.40f, 0.05f, 1.6f, 0x6b4a32, 0.02f);
	box(X1 - 0.25f, 0.20f, -0.95f, 0.36f, 0.40f, 0.05f, 0x2a2d31, 0); box(X1 - 0.25f, 0.20f, 0.55f, 0.36f, 0.40f, 0.05f, 0x2a2d31, 0);
	gfx_draw(MESH_CYL, mtrs(v3(-2.95f, 0.02f, -1.75f), qident(), v3(0.30f, 0.04f, 0.30f)), hexcol(0x22252a, 1), 0, NULL, 0);
	gfx_draw(MESH_CYL, mtrs(v3(-2.95f, 0.75f, -1.75f), qident(), v3(0.025f, 1.46f, 0.025f)), hexcol(0x22252a, 1), 0, NULL, 0);
	gfx_draw(MESH_CYL, mtrs(v3(-2.95f, 1.52f, -1.75f), qident(), v3(0.40f, 0.30f, 0.40f)), hexcol(0xf0dcb8, 1), 0, NULL, 0.85f);
	shadow(X1 - 0.25f, -0.2f, 0.6f, 1.9f, 0.35f);
}

static void draw_glb_env(int idx)
{
	ensure_glb_env(idx);
	GlbEnv *e = &glbEnvs[idx];
	float sc = ENV_SCALE[idx];
	V3 off = v3(ENV_OFF[idx][0], ENV_OFF[idx][1], ENV_OFF[idx][2]);
	M4 id = mtrs(off, qident(), v3(sc, sc, sc));
	gfx_set_cull(false);
	for (int k = 0; k < e->nParts; k++) {
		EnvPart *pt = &e->parts[k];
		if (pt->mesh < 0) continue;
		unsigned t = (pt->texIdx >= 0 && pt->texIdx < e->nTex) ? e->tex[pt->texIdx] : 0;
		M4 m = (pt->flags & 1u) ? mtrs(vadd(off, v3(0, 0.008f * sinf(T * 1.4f), 0)), qident(), v3(sc, sc, sc)) : id;
		gfx_set_spec(pt->spec);
		gfx_draw(pt->mesh, m, pt->col, t, NULL, pt->emit);
	}
	gfx_set_spec(1.0f);
	gfx_set_cull(true);
	shadow(0.0f, -0.95f, 2.5f, 1.45f, 0.50f);
	shadow(-1.65f, -0.20f, 0.80f, 1.45f, 0.40f);
}

void room_draw(void)
{
	static bool once;
	if (!once) {
		once = true;
		FACE_PZ = qident();
		FACE_NZ = qaxis(v3(0, 1, 0), PI_F);
		FACE_PX = qaxis(v3(0, 1, 0), PI_F / 2);
		FACE_NX = qaxis(v3(0, 1, 0), -PI_F / 2);
		FACE_UP = qaxis(v3(1, 0, 0), -PI_F / 2);
		FACE_DN = qaxis(v3(1, 0, 0), PI_F / 2);
	}
	if (curEnv > ENV_STUDIO) { draw_glb_env(curEnv - 1); return; }
	draw_studio();
	shadow(0.0f, -0.95f, 2.5f, 1.45f, 0.50f);
}
