// Giant FM-1: the four-track tape deck (tape.h). Each track is stereo, 16-bit, at the world's rate, up to TAPE_SECONDS.
// Commands from the main thread are carried out on the audio thread, between blocks. Recording replaces what an armed
// track had there (a punch-in); the other tracks play under it. Saving runs on a thread of its own and writes a mix of
// all the tracks at their levels and each track that has anything on it, as WAV files in <data>/recordings.
#include <errno.h>
#include <math.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include "tape.h"
#ifdef __ANDROID__
#include <android/log.h>
#define TLOG(...) __android_log_print(ANDROID_LOG_INFO, "GiantFM1", __VA_ARGS__)
#else
#define TLOG(...) fprintf(stderr, __VA_ARGS__)
#endif

static int RATE = 32000, MAXF;
static int16_t *trk[TAPE_TRACKS];                       // interleaved stereo, MAXF frames each
static atomic_int cmdQ, state, pos, armed, saving;
static atomic_int tlen[TAPE_TRACKS];                    // frames recorded on each
static atomic_int levelQ[TAPE_TRACKS], meterQ[TAPE_TRACKS];   // (x 1000)
static float level[TAPE_TRACKS], meter[TAPE_TRACKS];
static char folder[300], status[96];

void tape_init(int rate, const char *dir) {
	RATE = rate; MAXF = rate * TAPE_SECONDS;
	for (int t = 0; t < TAPE_TRACKS; t++) {
		trk[t] = (int16_t *)calloc((size_t)MAXF * 2, sizeof(int16_t));   // (pages taken from the system only as they're written)
		atomic_store(&levelQ[t], 800); level[t] = 0.8f;
	}
	snprintf(folder, sizeof folder, "%s/recordings", dir ? dir : ".");
}
void tape_cmd(int c) { atomic_store(&cmdQ, c); }
void tape_arm(int t, bool on) {
	if (t < 0 || t >= TAPE_TRACKS) return;
	int m = atomic_load(&armed);
	atomic_store(&armed, on ? m | 1 << t : m & ~(1 << t));
}
bool tape_armed(int t) { return atomic_load(&armed) >> t & 1; }
void tape_level(int t, float v) { if (t >= 0 && t < TAPE_TRACKS) atomic_store(&levelQ[t], (int)(v * 1000 + 0.5f)); }
int tape_state(void) { return atomic_load(&state); }
float tape_pos(void) { return (float)atomic_load(&pos) / RATE; }
float tape_track_len(int t) { return (float)atomic_load(&tlen[t]) / RATE; }
float tape_len(void) { int m = 0; for (int t = 0; t < TAPE_TRACKS; t++) if (atomic_load(&tlen[t]) > m) m = atomic_load(&tlen[t]); return (float)m / RATE; }
float tape_meter(int t) { return atomic_load(&meterQ[t]) / 1000.0f; }
const char *tape_status(void) { return status; }
const char *tape_folder(void) { return folder; }

// ---- the audio thread
void tape_process(int16_t *io, int frames) {
	if (!trk[0]) return;
	int c = atomic_exchange(&cmdQ, TAPE_CMD_NONE), st = atomic_load(&state), p = atomic_load(&pos);
	if (c == TAPE_CMD_STOP) { if (st == TAPE_STOP) p = 0; st = TAPE_STOP; }   // (stop again: back to the start)
	else if (c == TAPE_CMD_PLAY) st = TAPE_PLAY;
	else if (c == TAPE_CMD_REW) p = 0;
	else if (c == TAPE_CMD_REC && !atomic_load(&saving)) {
		if (!atomic_load(&armed)) {   // nothing armed: the first empty track (or the first)
			int t = 0;
			while (t < TAPE_TRACKS && atomic_load(&tlen[t]) > 0) t++;
			atomic_store(&armed, 1 << (t < TAPE_TRACKS ? t : 0));
		}
		st = TAPE_REC;
	}
	int arm = atomic_load(&armed);
	float pk[TAPE_TRACKS] = { 0 };
	for (int t = 0; t < TAPE_TRACKS; t++) level[t] = atomic_load(&levelQ[t]) / 1000.0f;
	if (st != TAPE_STOP) {
		for (int i = 0; i < frames && p < MAXF; i++, p++) {
			int32_t live[2] = { io[2 * i], io[2 * i + 1] };
			float o[2] = { (float)live[0], (float)live[1] };
			for (int t = 0; t < TAPE_TRACKS; t++) {
				int16_t *s = trk[t] + (size_t)p * 2;
				if (st == TAPE_REC && (arm >> t & 1)) {
					s[0] = (int16_t)live[0]; s[1] = (int16_t)live[1];
					float a = fabsf((float)live[0]) / 32768;
					if (a > pk[t]) pk[t] = a;
				} else if (p < atomic_load(&tlen[t])) {
					float g = level[t] * 1.25f;
					o[0] += s[0] * g; o[1] += s[1] * g;
					float a = fabsf(s[0] * g) / 32768;
					if (a > pk[t]) pk[t] = a;
				}
			}
			for (int k = 0; k < 2; k++) io[2 * i + k] = (int16_t)(o[k] > 32767 ? 32767 : o[k] < -32768 ? -32768 : o[k]);
		}
		if (st == TAPE_REC) for (int t = 0; t < TAPE_TRACKS; t++) if ((arm >> t & 1) && p > atomic_load(&tlen[t])) atomic_store(&tlen[t], p);
		if (p >= MAXF) st = TAPE_STOP;
	}
	float fall = expf(-(float)frames / (0.3f * RATE));
	for (int t = 0; t < TAPE_TRACKS; t++) {
		meter[t] = fmaxf(pk[t], meter[t] * fall);
		atomic_store(&meterQ[t], (int)(meter[t] * 1000));
	}
	atomic_store(&pos, p);
	atomic_store(&state, st);
}

// ---- saving
static void put32(FILE *f, uint32_t v) { uint8_t b[4] = { v, v >> 8, v >> 16, v >> 24 }; fwrite(b, 1, 4, f); }
static void put16(FILE *f, uint16_t v) { uint8_t b[2] = { v, v >> 8 }; fwrite(b, 1, 2, f); }
static FILE *wav_open(const char *path, int frames) {
	FILE *f = fopen(path, "wb");
	if (!f) return NULL;
	uint32_t data = (uint32_t)frames * 4;
	fwrite("RIFF", 1, 4, f); put32(f, 36 + data); fwrite("WAVE", 1, 4, f);
	fwrite("fmt ", 1, 4, f); put32(f, 16); put16(f, 1); put16(f, 2); put32(f, RATE); put32(f, RATE * 4); put16(f, 4); put16(f, 16);
	fwrite("data", 1, 4, f); put32(f, data);
	return f;
}
typedef struct { char base[360]; int frames, len[TAPE_TRACKS]; float lvl[TAPE_TRACKS]; } SaveJob;
static void *save_thread(void *arg) {
	SaveJob *j = (SaveJob *)arg;
	char path[400]; int ok = 0, want = 1;
	int16_t *blk = (int16_t *)malloc(4096 * 2 * sizeof(int16_t));
	snprintf(path, sizeof path, "%s_mix.wav", j->base);
	FILE *f = blk ? wav_open(path, j->frames) : NULL;
	if (f) {   // the mix: every track at its level (as you hear it)
		for (int a = 0; a < j->frames; a += 4096) {
			int n = j->frames - a < 4096 ? j->frames - a : 4096;
			for (int i = 0; i < n * 2; i++) {
				float v = 0;
				for (int t = 0; t < TAPE_TRACKS; t++) if (a + i / 2 < j->len[t]) v += trk[t][(size_t)a * 2 + i] * j->lvl[t] * 1.25f;
				blk[i] = (int16_t)(v > 32767 ? 32767 : v < -32768 ? -32768 : v);
			}
			fwrite(blk, sizeof(int16_t), n * 2, f);
		}
		ok += fclose(f) == 0;
	}
	for (int t = 0; t < TAPE_TRACKS; t++) {   // and each track as it was recorded
		if (j->len[t] <= 0) continue;
		want++;
		snprintf(path, sizeof path, "%s_track%d.wav", j->base, t + 1);
		f = wav_open(path, j->len[t]);
		if (!f) continue;
		fwrite(trk[t], sizeof(int16_t), (size_t)j->len[t] * 2, f);
		ok += fclose(f) == 0;
	}
	free(blk);
	const char *name = strrchr(j->base, '/');
	const char *tm = strrchr(j->base, '_');   // (the take's time, from its name)
	if (ok == want) snprintf(status, sizeof status, "SAVED TAKE %.2s:%.2s:%.2s", tm ? tm + 1 : "", tm ? tm + 4 : "", tm ? tm + 7 : "");
	else snprintf(status, sizeof status, "SAVED %d OF %d FILES", ok, want);
	TLOG("tape: %s (%d of %d files) in %s", status, ok, want, folder);
	free(j);
	atomic_store(&saving, 0);
	return NULL;
}
int tape_save(void) {
	if (atomic_load(&saving) || atomic_load(&state) == TAPE_REC) return -1;
	SaveJob *j = (SaveJob *)calloc(1, sizeof *j);
	if (!j) return -1;
	int files = 1;
	for (int t = 0; t < TAPE_TRACKS; t++) {
		j->len[t] = atomic_load(&tlen[t]); j->lvl[t] = atomic_load(&levelQ[t]) / 1000.0f;
		if (j->len[t] > j->frames) j->frames = j->len[t];
		if (j->len[t] > 0) files++;
	}
	if (j->frames <= 0) { free(j); snprintf(status, sizeof status, "NOTHING RECORDED YET"); return -1; }
	if (mkdir(folder, 0775) != 0 && errno != EEXIST) { free(j); snprintf(status, sizeof status, "CAN'T MAKE THE FOLDER"); return -1; }
	time_t now = time(NULL); struct tm tm; localtime_r(&now, &tm);
	char stamp[40]; strftime(stamp, sizeof stamp, "%Y-%m-%d_%H-%M-%S", &tm);
	snprintf(j->base, sizeof j->base, "%s/GiantFM1_%s", folder, stamp);
	snprintf(status, sizeof status, "SAVING...");
	atomic_store(&saving, 1);
	pthread_t th;
	if (pthread_create(&th, NULL, save_thread, j) != 0) { atomic_store(&saving, 0); free(j); snprintf(status, sizeof status, "SAVE FAILED"); return -1; }
	pthread_detach(th);
	return files;
}
