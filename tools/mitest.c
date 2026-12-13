// (a bench: render the bed, the Loom and the Swarm for 10 s, time it, write raw 32 kHz stereo to the path given)
#include <stdio.h>
#include <time.h>
#include "../src/mi.h"
int main(int argc, char **argv) {
	mi_init();
	FILE *f = argc > 1 ? fopen(argv[1], "wb") : NULL;
	static short buf[256 * 2];
	struct timespec a, b; clock_gettime(CLOCK_MONOTONIC, &a);
	mi_bed_params(8, 0.5f, 0.5f, 0.5f, 0.5f, 0.5f);
	mi_loom_params(0, 0.4f, 0.6f, 0.6f, 4);
	mi_swarm_params(0.3f, 0.5f, 0, 0.7f, 0.5f, 0.8f, 0.6f, 0.2f, 0.4f, 0);
	int blocks = 10 * 32000 / 256;
	for (int i = 0; i < blocks; i++) {
		if (i % 40 == 0) { mi_bed_note(i, 48 + (i / 40) % 12 * 2, 0.8f); mi_loom_strike(55 + (i / 40) % 5 * 3, (i / 40) % 7 / 7.0f, 0.9f); }
		if (i % 40 == 20) mi_bed_off(i - 20);
		for (int j = 0; j < 512; j++) buf[j] = 0;
		mi_process(buf, 256);
		if (f) fwrite(buf, 4, 256, f);
	}
	clock_gettime(CLOCK_MONOTONIC, &b);
	double s = (b.tv_sec - a.tv_sec) + (b.tv_nsec - a.tv_nsec) * 1e-9;
	printf("10 s of audio in %.2f s (%.0f%% of one core)\n", s, s * 10);
	if (f) fclose(f);
	return 0;
}
