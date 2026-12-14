// Giant FM-1: the bed, the Loom and the Swarm, on Mutable Instruments' module code (MIT, Emilie Gillet).
// Plaits and Rings run at their own 48 kHz and are brought down to the room's 32 kHz; Clouds runs at 32 kHz as it was made.
#include "mi.h"
#include <math.h>
#include <string.h>
#include <atomic>

#include "plaits/dsp/voice.h"
#include "rings/dsp/part.h"
#include "rings/dsp/patch.h"
#include "rings/dsp/performance_state.h"
#include "clouds/dsp/granular_processor.h"
#include "stmlib/utils/buffer_allocator.h"

// ------------------------------------------------------------- the game thread's settings, for the audio thread
struct BedSet { int engine; float harmonics, timbre, morph, decay, colour; };
struct LoomSet { int model; float structure, brightness, damping; int poly; };
struct SwarmSet { float position, size, pitch, density, texture, wet, spread, feedback, reverb; bool freeze; };
static BedSet bedSet = { 8, 0.5f, 0.5f, 0.5f, 0.5f, 0.5f };
static LoomSet loomSet = { 0, 0.4f, 0.5f, 0.6f, 4 };
static SwarmSet swarmSet = { 0.4f, 0.5f, 0.0f, 0.6f, 0.5f, 0.0f, 0.6f, 0.15f, 0.35f, false };
// Single producer / single consumer snapshots. Writing a setting never
// races the block reading a multi-field patch and never stalls the audio thread.
template<class T> struct Settings {
	T slots[3]{};
	int write=1, read=0;
	std::atomic<int> middle{2};
	void send(const T& v){
		slots[write]=v;
		write=middle.exchange(write|4,std::memory_order_acq_rel)&3;
	}
	void receive(T& v){
		if(middle.load(std::memory_order_acquire)&4){
			read=middle.exchange(read,std::memory_order_acq_rel)&3;
			v=slots[read];
		}
	}
};
static Settings<BedSet> bedUpdates;
static Settings<LoomSet> loomUpdates;
static Settings<SwarmSet> swarmUpdates;

// events: a small ring, game thread writes, audio thread reads
struct Ev { int kind; int key; float a, b, c; };   // kind 1 bed on, 2 bed off, 3 loom strike
static constexpr unsigned EVENT_CAP=256;
static Ev evs[EVENT_CAP];
static std::atomic<unsigned> evW(0), evR(0);
static void push(Ev e) {
	unsigned w = evW.load(std::memory_order_relaxed);
	if (w - evR.load(std::memory_order_acquire) >= EVENT_CAP) return;
	evs[w & (EVENT_CAP-1)] = e;
	evW.store(w + 1, std::memory_order_release);
}
static std::atomic<float> loomMute(0), lvBed(0), lvLoom(0), lvSwarm(0), lvIn(0);

// ------------------------------------------------------------- the bed
static plaits::Voice kit[8];
alignas(16) static char kitMem[8][16384];
static plaits::Voice bedVoice[MI_BED_VOICES];
static char bedMem[MI_BED_VOICES][16384];
struct BedV { int key; float note, vel, env; bool gate, trig; unsigned age; int attackFrames; };
static BedV bedV[MI_BED_VOICES];
// Per-voice amplitude, independent of the engine's own low-pass gate.
// A Plaits engine may keep emitting a signal even at zero accent.
struct KeyEdge {
	float level, last[2], tail[2];
	int fade;
};
static KeyEdge edge[MI_BED_VOICES];
static unsigned bedAge;

static const char *BED_NAMES[MI_BED_ENGINES] = {
	"FILTERED", "PHASE DIST", "6-OP A", "6-OP B", "6-OP C", "TERRAIN", "STRINGS", "CHIP",
	"TWO OSC", "SHAPER", "FM", "GRAIN", "ADDITIVE", "TABLE", "CHORDS", "VOICE",
	"SWARM", "NOISE", "DUST", "PLUCK", "MODAL", "KICK", "SNARE", "HAT" };
const char *mi_bed_engine_name(int e) { return e >= 0 && e < MI_BED_ENGINES ? BED_NAMES[e] : ""; }

// ------------------------------------------------------------- the Loom
static rings::Part loom;
static uint16_t loomReverb[32768];
static float loomPos = 0.5f;
static bool loomStrum; static float loomNote = 48, loomVel = 1;
static float loomIn[rings::kMaxBlockSize];
static const char *LOOM_NAMES[MI_LOOM_MODELS] = { "BELL", "SYMPATHY", "STRING", "FM", "CHORDS", "HALL" };
const char *mi_loom_model_name(int m) { return m >= 0 && m < MI_LOOM_MODELS ? LOOM_NAMES[m] : ""; }

// ------------------------------------------------------------- the Swarm
static clouds::GranularProcessor swarm;
static uint8_t swarmBig[118784], swarmSmall[65536 - 128];

// ------------------------------------------------------------- 48k -> 32k (3 in, 2 out), stereo
struct Down { float prev[2]; float lp[2][2]; double pos; };
static Down downBed, downLoom;
// a gentle low pass at about 14 kHz first (two one-poles), then linear steps of 1.5
static void down_run(Down *d, const float *in, int n48, float *out, int *n32) {
	int o = 0;
	const float k = 0.62f;
	for (int i = 0; i < n48; i++) {
		float s[2];
		for (int c = 0; c < 2; c++) {
			float sample=in[i*2+c];
			uint32_t bits; memcpy(&bits,&sample,4);
			if((bits&0x7fffffffU)>0x40800000U)sample=0; // nonfinite or out of range
			d->lp[c][0] += k * (sample - d->lp[c][0]);
			d->lp[c][1] += k * (d->lp[c][0] - d->lp[c][1]);
			s[c] = d->lp[c][1];
		}
		while (d->pos <= 1.0) {   // an output between prev (0) and this sample (1)
			float a = (float)d->pos;
			out[o * 2] = d->prev[0] + (s[0] - d->prev[0]) * a;
			out[o * 2 + 1] = d->prev[1] + (s[1] - d->prev[1]) * a;
			o++;
			d->pos += 1.5;
		}
		d->pos -= 1.0;
		d->prev[0] = s[0]; d->prev[1] = s[1];
	}
	*n32 = o;
}
// what's been made at 48k and not yet given out at 32k
static float bedQ[2 * 512], loomQ[2 * 512];
static int bedQn, loomQn;

static bool inited;
extern "C" void mi_init(void) {
	if (inited) return;
	for (int v = 0; v < MI_BED_VOICES; v++) {
		stmlib::BufferAllocator a(bedMem[v], sizeof bedMem[v]);
		bedVoice[v].Init(&a);
		bedV[v] = BedV{ -1, 60, 0, 0, false, false, 0, 0 };
	}
	for(int i=0;i<8;i++){
		stmlib::BufferAllocator allocator(kitMem[i],sizeof kitMem[i]);
		kit[i].Init(&allocator);
	}
	loom.Init(loomReverb);
	loom.set_polyphony(4);
	loom.set_model(rings::RESONATOR_MODEL_MODAL);
	swarm.Init(swarmBig, sizeof swarmBig, swarmSmall, sizeof swarmSmall);
	swarm.set_playback_mode(clouds::PLAYBACK_MODE_GRANULAR);
	swarm.set_quality(0);
	swarm.Prepare();
	inited = true;
}

extern "C" void mi_bed_params(int engine, float h, float t, float m, float d, float c) {
	bedUpdates.send(BedSet{ engine, h, t, m, d, c });
}
extern "C" void mi_bed_note(int key, float note, float vel) { push(Ev{ 1, key, note, vel, 0 }); }
extern "C" void mi_bed_off(int key) { push(Ev{ 2, key, 0, 0, 0 }); }
extern "C" float mi_bed_level(void) { return lvBed.load(); }
extern "C" void mi_loom_params(int model, float s, float b, float d, int poly) { loomUpdates.send(LoomSet{ model, s, b, d, poly }); }
extern "C" void mi_loom_strike(float note, float pos, float vel) { push(Ev{ 3, 0, note, pos, vel }); }
extern "C" void mi_loom_mute(float a) { loomMute.store(a); }
extern "C" float mi_loom_level(void) { return lvLoom.load(); }
extern "C" void mi_swarm_params(float position, float size, float pitch, float density, float texture,
                                float wet, float spread, float feedback, float reverb, bool freeze) {
	swarmUpdates.send(SwarmSet{ position, size, pitch, density, texture, wet, spread, feedback, reverb, freeze });
}
extern "C" float mi_swarm_level(void) { return lvSwarm.load(); }
extern "C" float mi_swarm_in_level(void) { return lvIn.load(); }

static void events(void) {
	unsigned r = evR.load(std::memory_order_relaxed), w = evW.load(std::memory_order_acquire);
	for (; r != w; r++) {
		const Ev &e = evs[r & (EVENT_CAP-1)];
		if (e.kind == 1) {   // the oldest voice (or one free) takes the note
			int best = 0;
			for (int v = 0; v < MI_BED_VOICES; v++) {
				if (bedV[v].key == e.key) { best = v; break; }
				bool freeB = !bedV[best].gate, freeV = !bedV[v].gate;
				if (freeV && !freeB) best = v;
				else if (freeV == freeB && bedV[v].age < bedV[best].age) best = v;
			}
			KeyEdge &k=edge[best];
			k.tail[0]=k.last[0]; k.tail[1]=k.last[1];
			k.fade=240; k.level=0;
			bedV[best] = BedV{ e.key, e.a, e.b, 0.f, true, true, ++bedAge, 720 };
		} else if (e.kind == 2) {
			for (int v = 0; v < MI_BED_VOICES; v++) if (bedV[v].key == e.key) bedV[v].gate = false;
		} else if (e.kind == 3) {
			loomStrum = true; loomNote = e.a; loomPos = e.b; loomVel = e.c;
		}
	}
	evR.store(r, std::memory_order_release);
}

// one 48k block of the bed (24 frames), stereo floats added into out
static void bed_block(float *out, int n) {
	static plaits::Voice::Frame fr[plaits::kMaxBlockSize];
	BedSet s = bedSet;
	for (int v = 0; v < MI_BED_VOICES; v++) {
		BedV &V = bedV[v];
		// a simple attack / release on top of Plaits' own gate (the low pass gate follows it: a held key holds)
		// A fast slide can press and release a key inside one audio callback.
		// Always let its attack through for 15 ms at 48 kHz.
		bool enabled=V.gate||V.attackFrames>0;
		if(V.attackFrames>0)V.attackFrames-=n;

		KeyEdge &k=edge[v];
		float rate=enabled?1.f/18.f:1.f/(80.f+160.f*s.decay);
		V.env=fminf(1.f,fmaxf(0.f,V.env+(enabled?rate:-rate)));
		if(!enabled && !k.fade && k.level==0)continue;
		plaits::Patch p;
		memset(&p, 0, sizeof p);
		p.note = V.note; p.harmonics = s.harmonics; p.timbre = s.timbre; p.morph = s.morph;
		p.engine = s.engine; p.decay = s.decay; p.lpg_colour = s.colour;
		plaits::Modulations m;
		memset(&m, 0, sizeof m);
		m.trigger = V.trig ? 1.0f : (enabled ? 0.5f : 0.0f);
		m.trigger_patched = true;
		m.level = V.env * (0.45f + 0.55f * V.vel);
		m.level_patched = true;
		V.trig = false;
		bedVoice[v].Render(p, m, fr, n);
		for (int i = 0; i < n; i++) {
			float u=k.level+(V.env-k.level)*((i+1.f)/n);
			float gain=u*u*(3.f-2.f*u)*(.45f/32768.f);
			float t=k.fade/240.f;
			float tail=t*t*(3.f-2.f*t);
			if(k.fade)--k.fade;
			k.last[0]=fr[i].out*gain+k.tail[0]*tail;
			k.last[1]=fr[i].aux*gain+k.tail[1]*tail;
			out[2*i]+=k.last[0];out[2*i+1]+=k.last[1];
		}
		k.level=V.env;
	}
}
static void loom_block(float *out, int n) {
	static float o[rings::kMaxBlockSize], a[rings::kMaxBlockSize];
	LoomSet s = loomSet;
	int model = s.model == MI_LOOM_CHORDS ? rings::RESONATOR_MODEL_SYMPATHETIC_STRING_QUANTIZED
	          : s.model == MI_LOOM_STRING_REVERB ? rings::RESONATOR_MODEL_STRING_AND_REVERB
	          : s.model == MI_LOOM_FM ? rings::RESONATOR_MODEL_FM_VOICE
	          : s.model == MI_LOOM_STRING ? rings::RESONATOR_MODEL_STRING
	          : s.model == MI_LOOM_SYMPATHETIC ? rings::RESONATOR_MODEL_SYMPATHETIC_STRING : rings::RESONATOR_MODEL_MODAL;
	if (loom.model() != model) loom.set_model((rings::ResonatorModel)model);
	if (loom.polyphony() != s.poly) loom.set_polyphony(s.poly);
	rings::PerformanceState ps{};
	ps.strum = loomStrum; ps.internal_exciter = true; ps.internal_strum = false; ps.internal_note = false;
	ps.tonic = 0; ps.note = loomNote; ps.fm = 0;
	{   // chords that stay in the Loom's key (E minor): material picks unison, the key's own third, a fifth or an octave
		int pc = ((int)roundf(loomNote) % 12 + 12) % 12;
		bool majorThird = pc == 7 || pc == 2 || pc == 0;   // (G, D, C: their third in E minor is major)
		static const int PICK[4] = { 1, -1, 6, 9 };    // (Rings' 4-voice table: 1 unison, 3/4 minor/major third, 6 fifth, 9 octave)
		int k = (int)(s.structure * 3.99f);
		ps.chord = PICK[k] < 0 ? (majorThird ? 4 : 3) : PICK[k];
	}
	rings::Patch p{};
	float mute = loomMute.load();
	p.structure = s.structure;
	p.brightness = s.brightness * (0.55f + 0.45f * loomVel);
	p.damping = s.damping * (1 - 0.85f * mute);
	p.position = loomPos;
	loomStrum = false;
	memset(loomIn, 0, sizeof loomIn);
	loom.Process(ps, p, loomIn, o, a, n);
	for (int i = 0; i < n; i++) { out[i * 2] += o[i] * 0.55f; out[i * 2 + 1] += a[i] * 0.55f; }
}

static float peak(const float *x, int n, float was) {
	float m = 0; for (int i = 0; i < n; i++) m = fmaxf(m, fabsf(x[i]));
	return fmaxf(m, was * 0.97f);
}

// Render-thread targets, audio-thread ramps. Advance exactly once per stereo pair.
struct ChannelGain {
    std::atomic<float> target;
    float value;
    ChannelGain(float start):target(start),value(start){}
    float step(){
        float to=target.load(std::memory_order_relaxed);
        value += (to-value)*.004f;
        if(fabsf(to-value)<.00002f)value=to;
        return value;
    }
};
static ChannelGain channelGain[5]={{.316228f},{1.f},{1.f},{1.f},{1.778279f}};
extern "C" void mi_volume(int k,float gain){
    if((unsigned)k<5 && isfinite(gain) && gain>=0 && gain<=2)
        channelGain[k].target.store(gain,std::memory_order_relaxed);
}
static std::atomic<unsigned> bypass{0};
extern "C" void mi_route(int channel, int connected) {
	if ((unsigned)channel >= 4) return;
	if (connected) bypass.fetch_and(~(1u << channel));
	else bypass.fetch_or(1u << channel);
}
static int16_t sample16(float x) {
	return !isfinite(x) ? 0 : (int16_t)fminf(32767, fmaxf(-32768, x));
}
extern "C" void mi_process(int16_t *io, int frames) { mi_split(io, frames, nullptr); }
// The audio thread alone switches the Clouds input. In a jam it hears
// the entire local monitor, including the decoded remote return.
static bool jamBus;
extern "C" void mi_jam_mode(bool enabled){jamBus=enabled;}
static void swarm_bus(int16_t *io,int frames,float *mix,float *dry,float *swarmSend);
extern "C" void mi_jam_mix(int16_t *io,int frames){
 if(!jamBus||!inited||frames<=0||frames>256)return;
 float monitor[512];for(int i=0;i<2*frames;i++)monitor[i]=io[i];
 swarm_bus(io,frames,monitor,nullptr,nullptr);
}
static float samplerTap[4][512];
extern "C" const float *mi_sampler_bus(int k){return samplerTap[k];}
extern "C" void mi_split(int16_t *io, int frames, float *dry) {
	// All four sends ramp over 10 ms. Keep the Swarm's sidechain pre-fader.
	static float send[4] = {1,1,1,1};
	const unsigned mask = dry ? bypass.load() : 0;
	if (dry) memset(dry,0,2*frames*sizeof(float));
	if (!inited) return;
	bedUpdates.receive(bedSet); loomUpdates.receive(loomSet); swarmUpdates.receive(swarmSet);
	events();
	static float mix[2 * 4096], swarmSend[4096];
	static float b48[2 * 24], b32[2 * 32];
	if (frames > 4096) frames = 4096;
	memset(mix, 0, sizeof(float) * 2 * frames);
	// the bed and the Loom: 48k blocks until there's enough at 32k
	float pb = 0, pl = 0;
	while (bedQn < frames) {
		memset(b48, 0, sizeof b48);
		bed_block(b48, 24);
		int n; down_run(&downBed, b48, 24, b32, &n);
		if (bedQn + n > 512) break;
		memcpy(bedQ + bedQn * 2, b32, sizeof(float) * 2 * n); bedQn += n;
	}
	while (loomQn < frames) {
		memset(b48, 0, sizeof b48);
		loom_block(b48, 24);
		int n; down_run(&downLoom, b48, 24, b32, &n);
		if (loomQn + n > 512) break;
		memcpy(loomQ + loomQn * 2, b32, sizeof(float) * 2 * n); loomQn += n;
	}
	int nb = bedQn < frames ? bedQn : frames, nl = loomQn < frames ? loomQn : frames;
	for (int i=0;i<frames;i++) {
		for(int k=0;k<4;k++){
			float target=(mask & (1u<<k)) ? 0.f : 1.f;
			send[k]+=fminf(1.f/320,fmaxf(-1.f/320,target-send[k]));
		}
		swarmSend[i]=send[2];
        float m=channelGain[0].step(),l=channelGain[1].step(),fm=channelGain[3].step();
		for(int c=0;c<2;c++){
			int j=2*i+c;
			float bed=i<nb?bedQ[j]*32767:0, loom=i<nl?loomQ[j]*32767:0;
			bed*=m; loom*=l;
            float source=io[j]*fm;
            mix[j]=source+bed+loom;
            if(j<512){samplerTap[0][j]=source;samplerTap[1][j]=bed;samplerTap[2][j]=loom;samplerTap[3][j]=0;}
			float wet=source*send[3]+bed*send[0]+loom*send[1];
			if(dry) dry[j]=mix[j]-wet;
			io[j]=sample16(wet);
		}
	}
	pb = peak(bedQ, nb * 2, lvBed.load()); pl = peak(loomQ, nl * 2, lvLoom.load());
	memmove(bedQ, bedQ + nb * 2, sizeof(float) * 2 * (bedQn - nb)); bedQn -= nb;
	memmove(loomQ, loomQ + nl * 2, sizeof(float) * 2 * (loomQn - nl)); loomQn -= nl;
	lvBed.store(pb); lvLoom.store(pl);
    if(!jamBus)swarm_bus(io,frames,mix,dry,swarmSend);
}
static void swarm_bus(int16_t *io,int frames,float *mix,float *dry,float *swarmSend){
	SwarmSet s = swarmSet;
	clouds::Parameters *P = swarm.mutable_parameters();
	P->position = s.position; P->size = s.size; P->pitch = s.pitch; P->density = s.density; P->texture = s.texture;
	P->dry_wet = 1.0f; P->stereo_spread = s.spread; P->feedback = s.feedback; P->reverb = s.reverb;
	P->freeze = s.freeze; P->trigger = false; P->gate = false;
	float pin = lvIn.load() * 0.97f, psw = lvSwarm.load() * 0.97f;
	static clouds::ShortFrame in[32], out[32];
	for (int i = 0; i < frames; i += 32) {
		int n = frames - i < 32 ? frames - i : 32;
		for (int j = 0; j < n; j++) { in[j].l = sample16(mix[(i + j) * 2]); in[j].r = sample16(mix[(i + j) * 2 + 1]); pin = fmaxf(pin, fabsf(in[j].l) / 32768.0f); }
		for (int j = n; j < 32; j++) in[j].l = in[j].r = 0;
		swarm.Process(in, out, 32);
		for (int j = 0; j < n; j++) {
			float sendLevel=swarmSend?swarmSend[i+j]:1.f, gain=s.wet*channelGain[2].step(), left=out[j].l*gain, right=out[j].r*gain;
			int idx=2*(i+j);if(idx<512){samplerTap[3][idx]=left;samplerTap[3][idx+1]=right;}
			if(dry){dry[idx]+=left*(1-sendLevel);dry[idx+1]+=right*(1-sendLevel);}
			float headroom=jamBus?1.f-.38f*gain:1.f;
            float l=io[idx]*headroom+left*sendLevel, r=io[idx+1]*headroom+right*sendLevel;
			psw = fmaxf(psw, fabsf(out[j].l) / 32768.0f * s.wet);
			io[(i + j) * 2] = (int16_t)(l > 32767 ? 32767 : l < -32768 ? -32768 : l);
			io[(i + j) * 2 + 1] = (int16_t)(r > 32767 ? 32767 : r < -32768 ? -32768 : r);
		}
	}
	swarm.Prepare();
	lvIn.store(pin); lvSwarm.store(psw);
}

// Dedicated voices keep the sequencer independent of Meridian's voice allocator.
struct DrumVoice {
    int sample,band;double cursor,rate;float right,rightTail;bool gap;
	plaits::Patch patch;
	float gain,env,fall,previous,last,tail; int fade;
	bool hit;
	int blocks;
};
static DrumVoice drum[8];
#include "pulse_samples.inc"
static Down kitDown={{},{},1.0};
extern "C" void mi_drum_hit(int track,int machine,const unsigned char *p,float velocity){
    mi_drum_shift(track,machine,p,velocity,0);
}
extern "C" void mi_drum_shift(int track,int machine,const unsigned char *p,float velocity,int semitones){
    if((unsigned)semitones>15)return;
	static const int engine[]={21,22,23,23,10,20,10,14};
	static const int notes[]={36,49,69,65,43,68,55,48};
	if((unsigned)track>=8||(unsigned)machine>=232)return;
    DrumVoice &v=drum[track];
    v.sample=mi_has_sample(machine-8)?machine-8:-1;
    v.cursor=0;
    v.gap=false;v.rightTail=v.right;
    if(v.sample>=0){
        v.rate=userHits[v.sample].rate/32000.0*exp2((p[0]-64)/32.0+semitones/12.0);
        v.band=v.rate<=1?0:(int)ceil(8*log2(v.rate));
    }
    wanted[track].store(v.sample<0?0:page_key(v.sample,1));
    if(machine>=8)machine=track;
	v.patch={};
	v.patch.engine=engine[machine];
	v.patch.note=notes[machine]+(p[0]-64)*.375f+semitones;
	v.patch.decay=p[1]/127.f; v.patch.harmonics=p[2]/127.f;
	v.patch.timbre=p[3]/127.f; v.patch.morph=machine<4?v.patch.decay:.45f;
	v.patch.lpg_colour=.55f;
	v.gain=.30f*velocity*p[4]/127.f;
	v.fall=expf(-.0005f/(.022f+.56f*v.patch.decay*v.patch.decay));
	if(v.sample>=0)v.fall=p[1]==127?1.f:expf(-.0005f/(.022f*exp2f(p[1]/12.f)));
    v.tail=v.last;v.fade=v.sample>=0?48:72;v.previous=0;v.hit=true;v.env=1;v.blocks=0;
	if(track==2&&drum[3].sample<0)drum[3].fall=.85f;
}
extern "C" void mi_drum_block(float *stereo){
	float raw[48]={}; plaits::Voice::Frame fr[24];
	if(inited)for(int k=0;k<8;k++){
		DrumVoice &v=drum[k];
		if(v.env<.0006f)continue;
		plaits::Modulations mod={};
		mod.trigger_patched=true; mod.trigger=v.hit?1:0;
		if(v.sample>=0)continue;
        kit[k].Render(v.patch,mod,fr,24);
        v.hit=false;
		float amp=v.gain*v.env*fminf(1.f,++v.blocks*.45f);
		float pan=(k%3-1)*.12f;
		for(int j=0;j<24;j++){
			float g=v.previous+(amp-v.previous)*((j+1.f)/24.f);
			float a=g*fr[j].out/32768.f+v.tail*(v.fade/72.f);
			if(v.fade)--v.fade;
			v.last=v.right=a;
			raw[j*2]+=a*(1-pan);raw[j*2+1]+=a*(1+pan);
		}
		v.previous=amp;v.env*=v.fall;
	}
	int count;
	down_run(&kitDown,raw,24,stereo,&count);
    if(inited)for(int k=0;k<8;k++){
        DrumVoice &v=drum[k];
        if(v.sample<0||v.env<.0006f)continue;
        const UserHit &s=userHits[v.sample];
        int block=(int)v.cursor/CHUNK;
        const float *data=s.pcm;
        int key=page_key(v.sample,block);
        StreamPage &page=pages[k][block%RING];
        if(block){
            wanted[k].store(key);
            int expected=key;
            data=page.key.compare_exchange_strong(expected,-2)?page.data:nullptr;
        }
        if(!data&&!v.gap){
            v.gap=true;v.tail=v.last;v.rightTail=v.right;v.fade=48;v.previous=0;
        }
        if(data)v.gap=false;
        float amp=data?v.gain*v.env*fminf(1.f,++v.blocks*.45f):0;
        for(int j=0;j<16;j++){
            int a=(int)v.cursor;
            float l=0,r=0;
            if(data&&a<s.count){
                const float *x=data+2*(a-block*CHUNK+PAD-15);
                const float *w=kernels[v.band][(int)((v.cursor-a)*128)];
                for(int t=0;t<TAPS;t++){l+=w[t]*x[2*t];r+=w[t]*x[2*t+1];}
            }
            float g=v.previous+(amp-v.previous)*((j+1)/16.f);
            float tail=v.fade/48.f;
            if(v.fade)--v.fade;
            v.last=g*l+v.tail*tail;v.right=g*r+v.rightTail*tail;
            stereo[2*j]+=v.last;stereo[2*j+1]+=v.right;
            v.cursor+=v.rate;
        }
        if(block&&data)page.key.store(key);
        v.previous=amp;v.env*=v.fall;
        if(v.cursor>=s.count||v.env<.0006f){v.env=0;v.last=v.right=0;wanted[k].store(0);}
    }
	for(int j=0;j<32;j+=2){
        float scale=32768.f*channelGain[4].step();
        stereo[j]*=scale; stereo[j+1]*=scale;
    }
}
