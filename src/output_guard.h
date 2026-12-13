// Stereo monitor protection. One millisecond blocks at 32 kHz, two blocks
// of latency. No allocation, locks or dependence on Android callback size.
#pragma once
#include <stdint.h>
#include <math.h>
#include <string.h>
enum { GUARD_N=32 };
typedef struct {
	int16_t in[2*GUARD_N], pending[2*GUARD_N], out[2*GUARD_N];
	int pos;
	float gain, limit, previous[2];
} OutputGuard;

static float guard_target(OutputGuard *g){
	float peak=0, energy=0, edges=0;
	for(int i=0;i<GUARD_N;i++){
		float power=0,change=0;
		for(int ch=0;ch<2;ch++){
			float v=g->in[2*i+ch],d=v-g->previous[ch];
			g->previous[ch]=v;
			peak=fmaxf(peak,fabsf(v));
			power=fmaxf(power,v*v); change=fmaxf(change,d*d);
		}
		energy+=power; edges+=change;
	}
	// Keep ordinary dynamics. Loud sustained blocks and high-frequency
	// bursts get a lower ceiling than clean musical transients.
	float scale=fminf(1.f,16384.f/fmaxf(peak,1.f));
	scale=fminf(scale,7400.f/sqrtf(1+energy/GUARD_N));
	if(edges>energy*.75f && edges>GUARD_N*4200.f*4200.f)
		scale=fminf(scale,3200.f/sqrtf(1+edges/GUARD_N));
	return scale;
}
static void guard_process(OutputGuard *g,int16_t *io,int frames){
	for(int i=0;i<frames;i++){
		int j=g->pos*2;
		for(int c=0;c<2;c++){
			g->in[j+c]=io[2*i+c]; io[2*i+c]=g->out[j+c];
		}
		if(++g->pos<GUARD_N)continue;
		g->pos=0;
		float next=guard_target(g);
		float start=fminf(g->gain,g->limit);
		float end=fminf(fminf(g->limit,next),start+(1-start)*.009f);
		for(int k=0;k<GUARD_N;k++){
			float gain=start+(end-start)*((k+1.f)/GUARD_N);
			for(int c=0;c<2;c++)g->out[2*k+c]=(int16_t)(gain*g->pending[2*k+c]);
		}
		g->gain=end; g->limit=next;
		memcpy(g->pending,g->in,sizeof g->in);
	}
}
