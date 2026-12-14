// Giant FM-1: three more instruments in the room (included by world.c; the sound is in mi.cc)
//   MERIDIAN  a synth bed: 25 keys, five knobs, the engine and the octave on buttons (Plaits' engines)
//   THE LOOM  a frame of threads: strike them, pluck them, lay a hand on them; faders for the material (Rings)
//   THE SWARM a cloud that listens to the room: reach in and its grains follow your hand; a fist holds it (Clouds)
#include "mi.h"

enum { IN_BED, IN_LOOM, IN_SWARM, IN_DRUM, IN_CUT, IN_N };
static struct {
	V3 pos[IN_N]; Q4 q[IN_N]; float yaw[IN_N];
	// the bed
	int engine, octave; float knob[5]; unsigned bedTex; bool bedDirty;
	int bedTouch[32]; float bedGap[32];
	uint32_t keyDown[25];          // which strike points hold each key (hand * 8 + head)
	float keyLit[25], travel[25];
	float btnLit[4];
	// the Loom
	float fader[4];                // structure, damping, brightness, model (0..1; the model snaps)
	float amp[12], phase[12], hitPos[12], cool[12];
	int grabT[2]; float grabY[2], grabZ[2], grabX[2]; V3 anchor[2];   // a thread held (to pluck), where
	float mute;
	int loomOct; unsigned loomOctTex; bool octHeld[2]; unsigned loomTex; bool loomDirty;
	V3 ballPrev[NBALLS]; bool ballSeen[NBALLS];
	// the Swarm
	float sw[6];                   // position, size, pitch, density, texture, wet
	bool frozen, wasIn[2];
	struct { V3 p, v; float life, hue; } spark[160];
	float sparkAcc;
	unsigned swTex;
	// grabbing a knob or a wheel: which (kind*16 + index), and the twist so far
	int grab[2]; V3 prevUp[2]; float startVal[2], roll[2]; V3 startAt[2]; int hover[2], mode[2], nearThread[2]; bool pressed[2];
	V3 headPrev[2][MAX_HEADS]; bool headPrevOk[2][MAX_HEADS];
	bool placed;
} IN;

static const char *BED_KNOB[5] = { "HARM", "TIMBRE", "MORPH", "DECAY", "COLOR" };
static const char *LOOM_LABEL[4] = { "MATERIAL", "SUSTAIN", "BRIGHT", "VOICE" };
static const int LOOM_NOTES[12] = { 40, 43, 45, 47, 50, 52, 55, 57, 59, 62, 64, 67 };   // (low to high, left to right)
#define LOOM_Y0 1.00f
#define LOOM_Y1 1.73f
#define LOOM_X(i) (-0.4675f + (i) * 0.085f)
#define LOOM_POST 0.56f
#define SW_Y 1.30f
#define SW_R 0.38f
#define BED_TOP 0.82f

static float in_rnd(void) { static uint32_t s = 0x9e3779b9u; s ^= s << 13; s ^= s >> 17; s ^= s << 5; return (s >> 8) * (1.0f / 16777216.0f); }
static V3 in_w(int k, V3 l) { return vadd(IN.pos[k], qrot(IN.q[k], l)); }
static V3 in_l(int k, V3 w) { return qrot(qconj(IN.q[k]), vsub(w, IN.pos[k])); }

static void in_send(void) {
	mi_bed_params(IN.engine, IN.knob[0], IN.knob[1], IN.knob[2], IN.knob[3], IN.knob[4]);
	int model = (int)(IN.fader[3] * (MI_LOOM_MODELS - 1) + 0.5f);
	mi_loom_params(model, IN.fader[0], IN.fader[2], IN.fader[1], 4);
}
static int mixHeld[2]={-1,-1};
static void in_init(void) {
	mi_init();mix_file(false);pulse_init();
	IN.engine = 8; IN.octave = 0;
	float k0[5] = { 0.5f, 0.5f, 0.5f, 0.55f, 0.5f };
	memcpy(IN.knob, k0, sizeof k0);
	float w0[4] = { 0.30f, 0.65f, 0.55f, 0.0f };
	memcpy(IN.fader, w0, sizeof w0);
	IN.sw[0] = 0.3f; IN.sw[1] = 0.5f; IN.sw[2] = 0; IN.sw[3] = 0.5f; IN.sw[4] = 0.5f; IN.sw[5] = 0;
	IN.grab[0] = IN.grab[1] = -1; IN.grabT[0] = IN.grabT[1] = -1;
	IN.bedDirty = IN.loomDirty = true;
	in_send();
}

// ---------------------------------------------------------------- where they stand
static void rect_of(V3 p, Q4 q, float x0, float x1, float z0, float z1, float r[4]) {
	r[0] = r[2] = 1e9f; r[1] = r[3] = -1e9f;
	for (int k = 0; k < 4; k++) {
		V3 c = vadd(p, qrot(q, v3(k & 1 ? x1 : x0, 0, k & 2 ? z1 : z0)));
		r[0] = fminf(r[0], c.x); r[1] = fmaxf(r[1], c.x); r[2] = fminf(r[2], c.z); r[3] = fmaxf(r[3], c.z);
	}
}
static bool rect_hit(const float a[4], const float b[4]) { return a[1] > b[0] && a[0] < b[1] && a[3] > b[2] && a[2] < b[3]; }
static const float IN_FOOT[IN_N][4] = {   // x0 x1 z0 z1 (with room to stand at it, toward +z)
	{ -0.60f, 0.60f, -0.34f, 0.90f }, { -0.70f, 0.70f, -0.20f, 0.85f }, { -0.45f, 0.45f, -0.45f, 0.80f }, {-.63f,.63f,-.43f,.91f}, {-.65f,.65f,-.39f,.94f} };
static int in_hits(int k, V3 p, float yaw, V3 stand, int stop, const bool *placed) {
	Q4 q = qaxis(v3(0, 1, 0), yaw);
	float me[4], o[4];
	// (the Swarm floats: only its stand and the air round it need the floor, and room to stand at it can be shared)
	bool small = k == IN_SWARM;
	float sz1 = .46f;   // (others' standing room: shared with it)
	rect_of(p, q, IN_FOOT[k][0], IN_FOOT[k][1], IN_FOOT[k][2], small ? 0.45f : IN_FOOT[k][3], me);
	float fm[4] = { -(BODY_W / 2 + 0.62f), BODY_W / 2 + 0.75f, DEV.z - BODY_D / 2 - 0.35f, stand.z + 0.35f };
	if (rect_hit(me, fm)) return -1;
	rect_of(shelfPos, shelfRot, -(HUB_HW + 0.05f) * shelfScale, (HUB_HW + 0.05f) * shelfScale, -0.30f, 0.80f, o); if (rect_hit(me, o)) return -1;
	rect_of(pcPos, pcRot, -0.60f, 0.60f, -0.40f, small ? 0.45f : 0.95f, o); if (rect_hit(me, o)) return -1;
	rect_of(PB.pos, PB.yq, -PB_W / 2 - DK_W - 0.15f, PB_W / 2 + 0.60f, -PB_D / 2 - 0.50f, PB_D / 2 + (small ? 0.10f : 0.60f), o); if (rect_hit(me, o)) return -1;
	for (int j = 0; j < IN_N; j++) if (placed[j]) { rect_of(IN.pos[j], IN.q[j], IN_FOOT[j][0], IN_FOOT[j][1], IN_FOOT[j][2], small ? sz1 : IN_FOOT[j][3], o); if (rect_hit(me, o)) return -1; }
	float hx = (IN_FOOT[k][1] - IN_FOOT[k][0]) / 2 - 0.05f;
	int n = room_box_hits(vadd(p, qrot(q, v3(0, 1.0f, (IN_FOOT[k][2] + 0.25f) / 2))), q, v3(hx, 0.95f, (0.25f - IN_FOOT[k][2]) / 2), stop) * 4;
	if (n < stop) n += room_box_hits(vadd(p, qrot(q, v3(0, 0.95f, (0.30f + IN_FOOT[k][3]) / 2))), q, v3(0.38f, 0.80f, (IN_FOOT[k][3] - 0.30f) / 2), stop) * 2;
	if (n < stop) n += sight_hits(stand, vadd(p, qrot(q, v3(0, 1.0f, 0.2f))), stop);
	return n;
}
enum { MOVE_BOARD=IN_N, MOVE_COUNT };
static struct {
	int hand,kind;
	Q4 gripStart;
    float initialYaw,lastYaw,savedYaw[ENV_COUNT][MOVE_COUNT];
    V3 offset,home,last,saved[ENV_COUNT][MOVE_COUNT];
	bool valid,custom[ENV_COUNT][MOVE_COUNT];
} standMove={.hand=-1};
static V3 stand_pos(int k){return k==MOVE_BOARD?PB.pos:IN.pos[k];}
static Q4 stand_rot(int k){return k==MOVE_BOARD?PB.yq:IN.q[k];}
static float stand_yaw(int k){return k==MOVE_BOARD?PB.yaw:IN.yaw[k];}
static void stand_turn(int k,float yaw){
    if(k==MOVE_BOARD){PB.yaw=yaw;PB.yq=qaxis(v3(0,1,0),yaw);}
    else{IN.yaw[k]=yaw;IN.q[k]=qaxis(v3(0,1,0),yaw);}
}
static void stand_set(int k,V3 p){
	if(k!=MOVE_BOARD){IN.pos[k]=p;return;}
	PB.pos=p;pb_frame();
	for(int j=0;j<FX_PEDALS;j++)if(PB.ped[j].carry<0){
		pb_slot_pose(PB.ped[j].slot,&PB.ped[j].p,&PB.ped[j].q);
		PB.ped[j].t=1;
	}
}
static void pulse_reset(void);
static int stand_target(V3 point){
	V3 cut=in_l(IN_CUT,point);
    if(fabsf(fabsf(cut.x)-.35f)<.12f&&fabsf(cut.y-.763f)<.052f&&fabsf(cut.z-.325f)<.06f)return IN_CUT;
    V3 drum=in_l(IN_DRUM,point);
	if(fabsf(fabsf(drum.x)-.35f)<.119f&&fabsf(drum.y-.786f)<.05f&&fabsf(drum.z-.30f)<.064f)return IN_DRUM;
	V3 l=in_l(IN_SWARM,point);
	float r=hypotf(l.x,l.z);
	if((l.y>-.07f&&l.y<.135f&&r<.29f)||(l.y>=.135f&&l.y<.805f&&r<.105f)||
	   (fabsf(l.y-.835f)<.073f&&r<.26f))return IN_SWARM;
	l=in_l(IN_BED,point);
	if((fabsf(l.x)<.52f&&fabsf(l.z-.223f)<.062f&&fabsf(l.y-.724f)<.052f)||
	   (fabsf(fabsf(l.x)-.48f)<.065f&&l.y>0&&l.y<.76f&&(fabsf(l.z-.16f)<.07f||fabsf(l.z+.26f)<.07f)))return IN_BED;
	l=in_l(IN_LOOM,point);
	if(fabsf(fabsf(l.x)-LOOM_POST)<.069f&&l.y>0&&l.y<1.76f&&fabsf(l.z)<(l.y<.1f?.25f:.082f))return IN_LOOM;
	l=qrot(qconj(PB.yq),vsub(point,PB.pos));
	if(!pb_carrying(0)&&!pb_carrying(1)&&
	   ((fabsf(l.x)<PB_W*.5f&&fabsf(l.z-.18f)<.069f&&l.y>.03f&&l.y<.424f)||
	   (fabsf(fabsf(l.x+.04f)-.415f)<.052f&&fabsf(l.z+.15f)<.067f&&l.y>.56f&&l.y<.80f)))return MOVE_BOARD;
	return -1;
}
static V3 footprint(int k){
	if(k==MOVE_BOARD)return v3(PB_W/2+.59f,.76f,.49f);
	if(k==IN_CUT)return v3(.65f,.50f,.39f);
    if(k==IN_DRUM)return v3(.625f,.72f,.42f);
	if(k==IN_BED)return v3(.595f,.58f,.335f);
	if(k==IN_LOOM)return v3(.675f,.91f,.26f);
	return v3(.38f,.86f,.38f);
}
// Test both local axes of each footprint so diagonally parked instruments
// can approach each other without intersecting the outermost controls.
static bool stand_overlap(int k,V3 p,int j){
    V3 a=footprint(k),b=footprint(j),delta=vsub(stand_pos(j),p);
    Q4 q=stand_rot(k),r=stand_rot(j);
    V3 axes[]={qrot(q,v3(1,0,0)),qrot(q,v3(0,0,1)),qrot(r,v3(1,0,0)),qrot(r,v3(0,0,1))};
    for(int i=0;i<4;i++){
        V3 u=axes[i];
        float extent=a.x*fabsf(vdot(u,axes[0]))+a.z*fabsf(vdot(u,axes[1]))
                   +b.x*fabsf(vdot(u,axes[2]))+b.z*fabsf(vdot(u,axes[3]));
        if(fabsf(vdot(u,delta))>=extent)return false;
    }
    return true;
}
static bool stand_fits(int k,V3 p){
	V3 size=footprint(k);Q4 q=stand_rot(k);
	if(room_box_hits(vadd(p,v3(0,size.y,0)),q,size,1))return false;
	float me[4],o[4];
	rect_of(p,q,-size.x,size.x,-size.z,size.z,me);
	rect_of(DEV,qident(),-BODY_W/2-.06f,BODY_W/2+.06f,-BODY_D/2-.06f,BODY_D/2+.06f,o);
	if(rect_hit(me,o))return false;
	rect_of(pcPos,pcRot,-.62f,.62f,-.46f,.48f,o);if(rect_hit(me,o))return false;
	rect_of(shelfPos,shelfRot,-HUB_HW*shelfScale,HUB_HW*shelfScale,-.35f,.17f,o);if(rect_hit(me,o))return false;
	rect_of(BOWL,qident(),-.19f,.19f,-.19f,.19f,o);if(rect_hit(me,o))return false;
	for(int j=0;j<MOVE_COUNT;j++)if(j!=k&&stand_overlap(k,p,j))return false;
    return true;
}
static void in_place(void) {
    mixHeld[0]=mixHeld[1]=-1;
	boardCut.hand=-1;cutStop=true;pulse_reset();standMove.hand=-1; patchHand[0]=patchHand[1]=-1;
	for(int h=0;h<2;h++) IN.hover[h]=IN.nearThread[h]=IN.grabT[h]=IN.grab[h]=-1;
	memset(IN.headPrevOk,0,sizeof IN.headPrevOk);
	memset(IN.bedTouch,-1,sizeof IN.bedTouch); memset(IN.bedGap,0,sizeof IN.bedGap);
	memset(IN.ballSeen,0,sizeof IN.ballSeen);
	for(int i=0;i<25;i++) if(IN.keyDown[i]) {mi_bed_off(i);IN.keyDown[i]=0;}
	V3 stand = v3(0.0f, 0.0f, DEV.z + BODY_D / 2 + 0.30f);
	static const float HOME[IN_N][2] = { { -2.4f, 1.72f }, { 2.24f, 2.20f }, { 0.0f, 2.70f }, { -1.34f,3.04f }, {1.43f,3.36f} };
	static const float TURN[5] = { 0, 0.45f, -0.45f, 0.9f, -0.9f };
	static const int ORDER[IN_N] = { IN_LOOM, IN_BED, IN_SWARM, IN_DRUM, IN_CUT };
	bool done[IN_N] = { false };
	for (int oi = 0; oi < IN_N; oi++) {
		int k = ORDER[oi];
		V3 home = v3(stand.x + HOME[k][0], 0, stand.z + HOME[k][1]);
		float best = 1e9f; int bestHits = 1 << 30; V3 bp = home; float by = atan2f(stand.x - home.x, stand.z - home.z);
		for (int r = 0; r < 18; r++)
			for (int a = 0; a < 40; a++)
				for (int ti = 0; ti < 5; ti++) {
					float d = 1.2f + r * 0.20f, ang = a * (6.2831853f / 40);
					V3 p = v3(stand.x + d * sinf(ang), 0, stand.z + d * cosf(ang));
					float yaw = atan2f(stand.x - p.x, stand.z - p.z) + TURN[ti];
					V3 off = vsub(p, home);
					float cost = sqrtf(off.x * off.x + off.z * off.z) + d * 0.25f + fabsf(TURN[ti]) * 0.3f;
					if (bestHits == 0 && cost >= best) continue;
					int n = in_hits(k, p, yaw, stand, bestHits == (1 << 30) ? 1 << 30 : bestHits + 1, done);
					if (n < 0 || n > bestHits || (n == bestHits && cost >= best)) continue;
					best = cost; bestHits = n; bp = p; by = yaw;
				}
		// Keep muscle memory across room changes whenever the full footprint fits.
		if(k==IN_LOOM||k==IN_SWARM){
			V3 stable=k==IN_LOOM?v3(2.38f,0,2.26f):v3(0,0,2.98f);
			float yaw=k==IN_LOOM?-(float)M_PI/2:-(float)M_PI;
			if(in_hits(k,stable,yaw,stand,1,done)==0){bp=stable;by=yaw;bestHits=0;}
		}
		IN.pos[k] = bp; IN.yaw[k] = by; IN.q[k] = qaxis(v3(0, 1, 0), by); done[k] = true;
		LOGI("%s: at (%.2f, %.2f) facing %.0f deg, %d in the way", k == IN_BED ? "meridian" : k == IN_LOOM ? "loom" : k==IN_DRUM?"pulse":k==IN_CUT?"chop":"swarm", bp.x, bp.z, by * 57.29578f, bestHits);
	}
	// A scoring pass can find no zero-penalty candidate in a tight room.
    // Repair those placements using physical clearance, without reserving aisles.
    for(int k=IN_N-1;k>=0;k--){
        V3 origin=stand_pos(k);float initial=stand_yaw(k);
        if(stand_fits(k,origin))continue;
        bool found=false;
        for(int radius=0;radius<=45&&!found;radius++)
        for(int i=0;i<(radius?24:1)&&!found;i++){
            float a=i*(2*M_PI/24);
            V3 p=vadd(origin,v3(.105f*radius*cosf(a),0,.105f*radius*sinf(a)));
            for(int t=0;t<8;t++){
                stand_turn(k,initial+(t%2?-1:1)*((t+1)/2)*M_PI/8);
                if(stand_fits(k,p)){stand_set(k,p);found=true;break;}
            }
        }
        if(!found)stand_turn(k,initial);
    }
    for(int k=0;k<MOVE_COUNT;k++){
        int e=room_get_env();
		if(standMove.custom[e][k]){
            float old=stand_yaw(k);
            stand_turn(k,standMove.savedYaw[e][k]);
            if(stand_fits(k,standMove.saved[e][k]))stand_set(k,standMove.saved[e][k]);
            else stand_turn(k,old);
        }
	}
	IN.placed = true;
}

// ---------------------------------------------------------------- the bed's layout (its own frame)
static bool bed_black(int i) { int n = i % 12; return n == 1 || n == 3 || n == 6 || n == 8 || n == 10; }
static void bed_key_rect(int i, float *x0, float *x1, float *z0, float *z1, float *top) {
	int oct = i / 12, n = i % 12;
	static const int WHITE_OF[12] = { 0, 0, 1, 1, 2, 3, 3, 4, 4, 5, 5, 6 };
	float ww = 0.90f / 15;
	float wx = -0.45f + (oct * 7 + WHITE_OF[n]) * ww;
	if (bed_black(i)) { *x0 = wx + ww - 0.017f; *x1 = wx + ww + 0.017f; *z0 = 0.02f; *z1 = 0.11f; *top = BED_TOP + 0.030f; }
	else { *x0 = wx + 0.002f; *x1 = wx + ww - 0.002f; *z0 = 0.02f; *z1 = 0.19f; *top = BED_TOP + 0.018f; }
}
static Q4 bed_panel_q(void) { return qaxis(v3(1, 0, 0), 0.55f); }   // (its far edge up)
#define BED_PANEL_C v3(0, BED_TOP + 0.075f, -0.13f)
static V3 bed_on_panel(float x, float dz, float up) { return vadd(BED_PANEL_C, qrot(bed_panel_q(), v3(x, up, dz))); }
static V3 bed_knob_l(int i) { return bed_on_panel(-0.409f + i * 0.0975f, -0.01f, 0.015f); }
static V3 bed_btn_l(int i) { return bed_on_panel(i & 1 ? 0.42f : 0.12f, i < 2 ? -0.075f : 0.07f, 0.006f); }   // engine < >, octave - +

// Horizontal tracks, directly under their readouts. Dimensions are in metres.
static V3 fader_at(int i,float value){return v3((i-1.5f)*.25f+(value-.5f)*.172f,.822f,.085f);}
static float fader_display(int i){
	float v=IN.fader[i], steps=MI_LOOM_MODELS-1;
	return i==3?roundf(v*steps)/steps:v;
}

// ---------------------------------------------------------------- the panels' faces
static void bed_face(void) {
	enum { TW = 512, TH = 128 };
	static uint32_t px[TW * TH];
	Canvas c = { px, TW, TH };
	cv_clear(&c, rgb(0x1c2428));
	cv_rect(&c, 278, 8, 1, 112, rgb(0x475256));
	cv_text(&c, "MERIDIAN", 140, 112, 1, rgb(0xf6c445), 1);
	for (int i = 0; i < 5; i++) {
		int x = 24 + i * 52;
		char val[8]; snprintf(val,sizeof val,"%d",(int)roundf(IN.knob[i]*100));
		cv_text(&c,val,x+14,9,1,rgb(0x89d9c2),1);
		for(int tick=0;tick<11;tick++){
			float a=(tick-5)*.48f;
			cv_disc(&c,x+14+21*sinf(a),57-23*cosf(a),1.35f,rgb(tick<=IN.knob[i]*10?0xe7b770:0x667273));
		}
		cv_text(&c, BED_KNOB[i], x + 14, 88, 1, rgb(0xe9dfc6), 1);
	}
	cv_rect(&c, 300, 30, 200, 60, rgb(0x0b1012));
	cv_frame(&c, 300, 30, 200, 60, rgb(0x5cc9b5));
	char s[32];
	cv_text(&c, mi_bed_engine_name(IN.engine), 400, 42, 2, rgb(0x5cc9b5), 1);
	snprintf(s, sizeof s, "%d/24   OCT %+d", IN.engine + 1, IN.octave);
	cv_text(&c, s, 400, 70, 1, rgb(0x9fd9cc), 1);
	cv_text(&c, "<  ENGINE  >", 400, 8, 1, rgb(0xe9dfc6), 1);
	cv_text(&c, "-  OCTAVE  +", 400, 104, 1, rgb(0xe9dfc6), 1);
	if (!IN.bedTex) IN.bedTex = gfx_tex_create(TW, TH, px, false); else gfx_tex_update(IN.bedTex, TW, TH, px);
	IN.bedDirty = false;
}
static void loom_face(void) {
	enum { TW=1024, TH=192 };
	static uint32_t px[TW*TH];
	Canvas c={px,TW,TH};
	cv_clear(&c,rgb(0x1b2327));
	
	for(int i=0;i<12;i++){
		int x=512+(int)roundf(LOOM_X(i)*1024);
		int pitch=loom_pitch(i,LOOM_NOTES[i],IN.loomOct);char note[10];snprintf(note,sizeof note,"%s%d",pitchNames[pitch%12],pitch/12-1);
        cv_text(&c,note,x,3,2,rgb(i%5==0?0xf1b579:0xbac4c6),1);
	}
	cv_rect(&c,0,39,TW,2,rgb(0x475359));
	for(int i=0;i<4;i++){
		int x=128+256*i;
		if(i) cv_rect(&c,x-128,58,2,115,rgb(0x435056));
		cv_text(&c,LOOM_LABEL[i],x,54,2,rgb(0xd3d6cf),1);
		char v[16];
		if(i==3) snprintf(v,sizeof v,"%s",mi_loom_model_name((int)roundf(IN.fader[i]*(MI_LOOM_MODELS-1))));
		else snprintf(v,sizeof v,"%d%%",(int)roundf(IN.fader[i]*100));
		cv_text(&c,v,x,86,2,rgb(0x91decb),1);
		for(int j=0;j<=10;j++)cv_rect(&c,x-88+(int)(j*17.6f),126,2,j%5?6:12,rgb(0x99a4a5));
		cv_rect(&c,x-89,149,179,7,rgb(0x080e12));
		cv_rect(&c,x-88,151,(int)(176*fader_display(i)),3,rgb(0xe4a669));
	}
	if (!IN.loomTex) IN.loomTex = gfx_tex_create(TW, TH, px, false); else gfx_tex_update(IN.loomTex, TW, TH, px);
	static uint32_t octPx[512*80];
    Canvas oc={octPx,512,80};cv_clear(&oc,rgb(0x182128));
    for(int i=0;i<2;i++){
        int x=i?404:4;
        cv_rect(&oc,x,4,104,72,rgb(IN.loomOct==(i?2:-2)?0x364349:0x92552d));
        cv_text(&oc,i?"+":"-",x+52,17,4,rgb(0xffebc4),1);
    }
    char label[20];snprintf(label,sizeof label,"OCTAVE %+d",IN.loomOct);
    cv_text(&oc,label,256,25,2,rgb(0x91decb),1);
    if(!IN.loomOctTex)IN.loomOctTex=gfx_tex_create(512,80,octPx,false);
    else gfx_tex_update(IN.loomOctTex,512,80,octPx);
    IN.loomDirty = false;
}
static void swarm_face(void) {
	enum { TW = 256, TH = 64 };
	static uint32_t px[TW * TH];
	Canvas c = { px, TW, TH };
	cv_clear(&c, rgb(0x14181f));
	cv_frame(&c, 2, 2, TW - 4, TH - 4, rgb(0x9ab8ff));
	cv_text(&c, "THE SWARM", 128, 8, 2, rgb(0xc9d8ff), 1);
	cv_text(&c, "GRIP BASE OR RIM TO MOVE", 128, 40, 1, rgb(0x8a9bb8), 1);
	IN.swTex = gfx_tex_create(TW, TH, px, false);
}

// ---------------------------------------------------------------- playing them
// the points that strike: each mallet head, or a real hand's fingertip
static bool can_strike(int h){
	return mixHeld[h]<0&&!trimming[h]&&standMove.hand!=h && W.hands[h].valid && ball_in(h)<0 && !holding(h) && walker_in(h)<0 && !pb_carrying(h);
}
static int in_points(int h, V3 *p, V3 *pp, int *id) {
	const HandIn *H = &W.hands[h];
	if (!can_strike(h)) return 0;
	int n = W.empty[h] ? 1 : MALLETS[W.mallet[h]].n, m = 0;
	for (int i = 0; i < n && i < MAX_HEADS; i++) {
		V3 c = W.head[h][i];
		if (c.y == 0 && c.x == 0) continue;
		p[m] = c; pp[m] = IN.headPrevOk[h][i] ? IN.headPrev[h][i] : c; id[m] = h * 8 + i; m++;
	}
	return m;
}
static void in_points_keep(void) {
	for (int h = 0; h < 2; h++) {
		const HandIn *H = &W.hands[h];
		int n = !can_strike(h) ? 0 : W.empty[h] ? 1 : MALLETS[W.mallet[h]].n;
		for (int i = 0; i < MAX_HEADS; i++) {
			if (i < n && IN.grab[h]<0 && IN.grabT[h]<0) { IN.headPrev[h][i] = W.head[h][i]; IN.headPrevOk[h][i] = true; }
			else IN.headPrevOk[h][i] = false;
		}
	}
}
// the hand's grip, for knobs and wheels: a fist (or a controller's grip), or a real hand's pinch
static bool in_gripping(const HandIn *H) { return H->squeeze > .56f || H->trigger > .68f; }
static V3 in_grip_at(const HandIn *H) { return finger(H); }
#include "pulse_panel.inc"
#include "pw_panel.inc"
#include "chop_panel.inc"
#include "mix_panel.inc"
static void pulse_reset(void){panel.held[0]=panel.held[1]=-1;}
static bool in_grabbed(int h) { return pwHeld[h]>=0 || boardCut.hand==h || mixHeld[h]>=0 || panel.held[h]>=0 || patchHand[h]>=0 || standMove.hand==h || IN.grab[h] >= 0 || IN.grabT[h] >= 0; }
static bool in_busy(int h){return in_grabbed(h)||IN.wasIn[h];}


// A single contact owns one key. The raised key wins in the overlap,
 // and a brief grace period bridges the physical gaps between adjacent keys.
static int bed_under(V3 l){
	for(int black=1;black>=0;--black)for(int i=0;i<25;i++)if(bed_black(i)==black){
		float x0,x1,z0,z1,y;bed_key_rect(i,&x0,&x1,&z0,&z1,&y);
		if(l.x>=x0&&l.x<=x1&&l.z>=z0&&l.z<=z1)return i;
	}
	return -1;
}
static unsigned midiBedLights;
static void bed_release(int id){
	int k=IN.bedTouch[id];
	if(k<0)return;
	IN.keyDown[k]&=~(1u<<id);
	if(!IN.keyDown[k])mi_bed_off(k);
	IN.bedTouch[id]=-1;
}
static void bed_sweep(int id,V3 prev,V3 now,float dt,float radius,Haptic *hap){
	float speed=vlen(vsub(now,prev))/fmaxf(.001f,dt);
	int steps=(int)clampf(ceilf(vlen(vsub(now,prev))/.012f),1,32);
	if(vlen(vsub(now,prev))>.42f){bed_release(id);return;}
	for(int j=1;j<=steps;j++){
		V3 l=vlerp(prev,now,(float)j/steps);
		int k=bed_under(l), old=IN.bedTouch[id];
		float top=BED_TOP+(k>=0 && bed_black(k)?.030f:.018f);
		float y=l.y-radius;
		bool down=k>=0 && y<=top+(old<0?.004f:.014f) && y>=BED_TOP-.055f;
		if(!down){
			IN.bedGap[id]+=dt/steps;
			if(IN.bedGap[id]>.038f||y>BED_TOP+.044f||y<BED_TOP-.055f)bed_release(id);
			continue;
		}
		IN.bedGap[id]=0;
		if(k==old)continue;
		if(old<0 && prev.y-radius<BED_TOP-.01f)continue;
		bed_release(id);
		float vel=clampf(.22f+speed*(old>=0?.29f:.43f),.17f,1);
		if(!IN.keyDown[k])mi_bed_note(k,tuned(48+IN.octave*12+k),vel);
		IN.keyDown[k]|=1u<<id;IN.bedTouch[id]=k;IN.keyLit[k]=1;
		buzz(hap,.13f+vel*.37f,old>=0?.012f:.021f);
	}
}
static void bed_update(float dt, Haptic *out) {
	for (int i = 0; i < 25; i++) {
		IN.keyLit[i] = fmaxf(0, IN.keyLit[i] - dt * 4);
		IN.travel[i]+=(((IN.keyDown[i]||((sharedBed|midiBedLights)&(1u<<i)))?1.f:0.f)-IN.travel[i])*(1-expf(-dt*58));
	}
	for (int i = 0; i < 4; i++) IN.btnLit[i] = fmaxf(0, IN.btnLit[i] - dt * 4);
	for (int h = 0; h < 2; h++) {
		V3 P[MAX_HEADS], PP[MAX_HEADS]; int id[MAX_HEADS];
		int n = IN.grab[h]>=0 || IN.grabT[h]>=0 ? 0 : in_points(h, P, PP, id);
		for (int j = 0; j < n; j++) {
			V3 l = in_l(IN_BED, P[j]), lp = in_l(IN_BED, PP[j]);
			bed_sweep(id[j],lp,l,dt,W.empty[h]?.008f:TIP_R,&out[h]);
			for (int b = 0; b < 4; b++) {   // the buttons: tap them
				V3 bl = qrot(qconj(bed_panel_q()), vsub(l, bed_btn_l(b)));
				bool in = fabsf(bl.x) < 0.035f && fabsf(bl.z) < 0.025f && bl.y < 0.012f && bl.y > -0.03f;
				V3 bpl = qrot(qconj(bed_panel_q()), vsub(lp, bed_btn_l(b)));
				if (in && bpl.y >= 0.012f) {
					IN.btnLit[b] = 1;
					if (b == 0) IN.engine = (IN.engine + MI_BED_ENGINES - 1) % MI_BED_ENGINES;
					if (b == 1) IN.engine = (IN.engine + 1) % MI_BED_ENGINES;
					if (b == 2 && IN.octave > -2) IN.octave--;
					if (b == 3 && IN.octave < 2) IN.octave++;
					IN.bedDirty = true; in_send();
					buzz(&out[h], 0.4f, 0.03f);
				}
			}
		}
		// a strike point gone (the hand put down, the mallet away): its keys up
		uint32_t mask=0xffu<<(h*8);
		for(int j=0;j<n;j++) mask &= ~(1u<<id[j]);
		for(int i=0;i<MAX_HEADS;i++)if(mask&(1u<<(h*8+i)))bed_release(h*8+i);
	}
}

static void loom_strike(int t, float pos, float vel, Haptic *hp) {
	if (IN.cool[t] > 0 || IN.grabT[0]==t || IN.grabT[1]==t) return;
	IN.cool[t] = 0.05f;
	vel = clampf(vel, 0.1f, 1.0f);
	mi_loom_strike(loom_pitch(t,LOOM_NOTES[t],IN.loomOct), clampf(pos, 0.02f, 0.98f), vel);
	IN.amp[t] = fmaxf(IN.amp[t], 0.35f + 0.65f * vel); IN.hitPos[t] = pos;
	if (hp) buzz(hp, 0.3f + 0.5f * vel, 0.03f);
}
static int loom_oct_hit(V3 p){
    if(fabsf(p.y-.718f)>.046f||fabsf(p.z-.085f)>.045f||fabsf(fabsf(p.x)-.202f)>.055f)return 0;
    return p.x<0?-1:1;
}
static void loom_update(float dt, Haptic *out) {
	float fade = 0.4f + 2.6f * (1 - IN.fader[1]);
	for (int t = 0; t < 12; t++) { IN.amp[t] *= expf(-dt * fade); IN.phase[t] += dt * (14 + t * 2.5f); IN.cool[t] -= dt; }
	float mute = 0;
    for(int h=0;h<2;h++){
        int step=0;
        if(W.hands[h].valid&&!holding(h)&&standMove.hand<0){
            if(W.empty[h])step=loom_oct_hit(in_l(IN_LOOM,finger(W.hands+h)));
            else for(int j=0;j<MALLETS[W.mallet[h]].n&&!step;j++)
                step=loom_oct_hit(in_l(IN_LOOM,W.head[h][j]));
        }
        if(step&&!IN.octHeld[h]){
            IN.loomOct=(int)clampf(IN.loomOct+step,-2,2);
            IN.loomDirty=true;buzz(out+h,.34f,.03f);
        }
        IN.octHeld[h]=step!=0;
    }
	for (int h = 0; h < 2; h++) {
		const HandIn *H = &W.hands[h];
		IN.nearThread[h]=-1;
		if (!H->valid) {IN.grabT[h]=-1;continue;}
		// strikes: a point crossing the threads' plane
		V3 P[MAX_HEADS], PP[MAX_HEADS]; int id[MAX_HEADS];
		int n = IN.grab[h]>=0 || IN.grabT[h]>=0 ? 0 : in_points(h, P, PP, id);
		for (int j = 0; j < n; j++) {
			V3 l = in_l(IN_LOOM, P[j]), lp = in_l(IN_LOOM, PP[j]);
			if (l.y > LOOM_Y0 && l.y < LOOM_Y1 && fabsf(l.z) < 0.045f && fabsf(lp.z) < 0.045f) {
				// sliding across them in their plane: each thread it passes rings (a glissando), by how fast it went
				float vx = fabsf(l.x - lp.x) / fmaxf(dt, 1e-3f);
				for (int t = 0; t < 12; t++) {
					float a = lp.x - LOOM_X(t), b = l.x - LOOM_X(t);
					if ((a > 0) != (b > 0) && vx > 0.15f) loom_strike(t, (l.y - LOOM_Y0) / (LOOM_Y1 - LOOM_Y0), 0.25f + vx * 0.25f, &out[h]);
				}
				continue;
			}
			if ((l.z > 0) == (lp.z > 0) || l.y < LOOM_Y0 || l.y > LOOM_Y1) continue;
			float u = lp.z / (lp.z - l.z), x = lp.x + (l.x - lp.x) * u, y = lp.y + (l.y - lp.y) * u;
			for (int t = 0; t < 12; t++) if (fabsf(x - LOOM_X(t)) < 0.0425f) {
				float v = fabsf(l.z - lp.z) / fmaxf(dt, 1e-3f);
				loom_strike(t, (y - LOOM_Y0) / (LOOM_Y1 - LOOM_Y0), v * 0.35f, &out[h]);
			}
		}
		// a hand laid flat on them: the threads go quiet
		V3 palm = H->tracked ? H->joint[0] : H->gripPos;
		V3 pl = in_l(IN_LOOM, palm);
		static V3 palmWas[2];
		float pv = vlen(vsub(palm, palmWas[h])) / fmaxf(dt, 1e-3f);   // (resting on them mutes; sweeping across plays)
		palmWas[h] = palm;
		if (pv < 0.25f && fabsf(pl.z) < 0.05f && fabsf(pl.x) < LOOM_POST - 0.02f && pl.y > LOOM_Y0 && pl.y < LOOM_Y1 && IN.grabT[h] < 0 && W.empty[h] && !in_gripping(H)) {
			mute = 1;
			for (int t = 0; t < 12; t++) if (fabsf(pl.x - LOOM_X(t)) < 0.08f) IN.amp[t] *= expf(-dt * 18);
		}
		// Select the closest string and anchor the bend at the actual contact point.
		V3 gl=in_l(IN_LOOM,in_grip_at(H));
		int nearest=(int)roundf((gl.x-LOOM_X(0))/.085f);
		if(IN.grab[h]<0 && fabsf(gl.z)<.085f && gl.y>LOOM_Y0 && gl.y<LOOM_Y1 &&
		   nearest>=0 && nearest<12 && IN.grabT[1-h]!=nearest) IN.nearThread[h]=nearest;
		if(IN.pressed[h] && IN.grabT[h]<0 && IN.nearThread[h]>=0 && !IN.wasIn[h]){
			IN.grabT[h]=nearest; IN.grabY[h]=clampf(gl.y,LOOM_Y0+.01f,LOOM_Y1-.01f);
			IN.anchor[h]=gl; IN.grabX[h]=IN.grabZ[h]=0;
			buzz(&out[h],.17f,.014f);
		}
		if(IN.grabT[h]>=0){
			int t=IN.grabT[h];
			if(IN.pressed[h]){
				IN.grabX[h]=clampf(gl.x-IN.anchor[h].x,-.068f,.068f);
				IN.grabZ[h]=clampf(gl.z-IN.anchor[h].z,-.12f,.12f);
				IN.amp[t]*=expf(-dt*16);
			}else{
				float pull=hypotf(IN.grabX[h],IN.grabZ[h]);
				IN.cool[t]=0; IN.grabT[h]=-1;
				loom_strike(t,(IN.grabY[h]-LOOM_Y0)/(LOOM_Y1-LOOM_Y0),.2f+pull*9,&out[h]);
			}
		}
	}
	// thrown balls through the threads
	for (int i = 0; i < NBALLS; i++) {
		Ball *b = &W.balls[i];
		if (mirrored_ball(i)||b->state != BALL_THROWN) { IN.ballSeen[i] = false; continue; }
		V3 l = in_l(IN_LOOM, b->p);
		if (IN.ballSeen[i]) {
			V3 lp = in_l(IN_LOOM, IN.ballPrev[i]);
			if ((l.z > 0) != (lp.z > 0) && l.y > LOOM_Y0 && l.y < LOOM_Y1) {
				for (int t = 0; t < 12; t++) if (fabsf(l.x - LOOM_X(t)) < 0.03f + BALL_RAD[i]) {
					loom_strike(t, (l.y - LOOM_Y0) / (LOOM_Y1 - LOOM_Y0), vlen(b->hv) * 0.25f, NULL);
					V3 n = qrot(IN.q[IN_LOOM], v3(0, 0, 1));   // (it bounces off, losing most of its way)
					float vn = vdot(b->hv, n);
					b->hv = vsub(b->hv, vmul(n, 1.6f * vn));
					b->hv = vmul(b->hv, 0.6f);
					break;
				}
			}
		}
		IN.ballPrev[i] = b->p; IN.ballSeen[i] = true;
	}
	IN.mute += (mute - IN.mute) * fminf(1, dt * 20);
	mi_loom_mute(IN.mute);
}

static CloudGesture localCloud,partnerCloud;
static bool localFreeze;
static float swarmLocal[6],sharedWet;
static int midiCloudNote=-1;
static float midiCloudDepth;
#include "prop_contact.inc"
static void swarm_update(float dt, Haptic *out) {
    static bool wasLive;
    bool live=jamState==3||(chaos&CLOUDSTORM);
    if(live&&!wasLive){memcpy(swarmLocal,IN.sw,sizeof swarmLocal);localFreeze=IN.frozen;sharedWet=IN.sw[5];}
    if(live||wasLive){memcpy(IN.sw,swarmLocal,sizeof swarmLocal);IN.frozen=localFreeze;}
    wasLive=live;
	V3 c = in_w(IN_SWARM, v3(0, SW_Y, 0));
	int nin = 0; float depth = 0;
	for (int h = 0; h < 2; h++) {
		const HandIn *H = &W.hands[h];
		V3 hp = H->tracked ? H->joint[0] : H->gripPos;
		V3 l = vmul(qrot(qconj(IN.q[IN_SWARM]), vsub(hp, c)), 1.0f / SW_R);
		bool in = standMove.hand<0 && H->valid && vlen(l) < (IN.wasIn[h] ? 1.12f : 1.0f) && IN.grab[h] < 0 && IN.grabT[h]<0;
		IN.wasIn[h] = in;
		if (!in) continue;
		nin++;
		float d = clampf(1 - vlen(l), 0, 1);
		depth = fmaxf(depth, d);
		if (nin == 1) {   // the first hand in steers it
			IN.sw[0] += (clampf(0.5f - 0.5f * l.z, 0, 1) - IN.sw[0]) * fminf(1, dt * 8);
			float semis = clampf(l.y, -1, 1) * 12;
			if(pitchMask!=4095)semis=pitch_in(60+(int)roundf(semis),48,72)-60;
            float snap = roundf(semis);
			semis = snap + (semis - snap) * 0.35f;   // (it leans toward the semitones)
			IN.sw[2] += (semis - IN.sw[2]) * fminf(1, dt * 10);
			float size;
			if (H->tracked) size = clampf((vlen(vsub(H->joint[10], H->joint[25])) - 0.03f) / 0.09f, 0, 1) * 0.85f + 0.08f;
			else size = 0.92f - 0.8f * H->trigger;
			IN.sw[1] += (size - IN.sw[1]) * fminf(1, dt * 8);
			V3 up = qrot(H->gripRot, v3(0, 1, 0)), r = qrot(IN.q[IN_SWARM], v3(1, 0, 0));
			float roll = atan2f(vdot(up, r), up.y);
			IN.sw[4] += (clampf(0.5f + roll / 2.4f, 0, 1) - IN.sw[4]) * fminf(1, dt * 8);
		}
		// a fist holds the moment; an open hand lets it go
		if (d>.12f && (H->squeeze > 0.7f || (H->tracked && H->squeeze > 0.55f))) { if (!IN.frozen) buzz(&out[h], 0.5f, 0.05f); IN.frozen = true; }
		else if (H->squeeze < 0.3f && IN.frozen) IN.frozen = false;
		buzz(&out[h], 0.05f + 0.25f * mi_swarm_level(), 0.02f);
	}
	if(!nin&&propDepth>0){
        nin=1;depth=propDepth;
        IN.sw[0]=.5f-.5f*propCloud.z;
        IN.sw[2]=pitch_in(60+(int)roundf(12*propCloud.y),48,72)-60;
        IN.sw[4]=.5f+.5f*propCloud.x;
    }
    if(!nin&&midiCloudNote>=0){
        nin=1;depth=midiCloudDepth;
        IN.sw[2]=pitch_in(midiCloudNote,48,72)-60;
    }
    float dens = nin == 0 ? IN.sw[3] : nin == 1 ? 0.55f + 0.40f * clampf(depth * 1.8f, 0, 1) : 0.45f - 0.40f * clampf(depth * 1.8f, 0, 1);
	IN.sw[3] += (dens - IN.sw[3]) * fminf(1, dt * 6);
	float wet = IN.frozen ? .58f : nin>0 ? .58f*clampf((depth-.06f)*2.35f,0,1) : 0;
	IN.sw[5] += (wet - IN.sw[5]) * fminf(1, dt * (wet > IN.sw[5] ? 5.0f : 1.65f));
    if(live){
        localFreeze=IN.frozen;
        memcpy(swarmLocal,IN.sw,sizeof swarmLocal);
        localCloud.active=(nin>0||localFreeze);
        localCloud.freeze=localFreeze;
        for(int i=0;i<6;i++){
            float v=i==2?.5f+IN.sw[i]/24:IN.sw[i];
            localCloud.value[i]=(uint8_t)roundf(255*clampf(v,0,1));
        }
        if((chaos&CLOUDSTORM)){
            V3 dir=qrot(pt.head,v3(0,0,-1));
            float motion=W.hands[0].valid?W.hands[0].gripPos.y-gHeadW.y:dir.y;
            localCloud=(CloudGesture){{(uint8_t)(128+98*sinf(gHeadW.x)),144,(uint8_t)(128+45*clampf(motion,-1,1)),188,(uint8_t)(128+100*sinf(gHeadW.z)),110},1,0};
            for(int k=0;k<6;k++)IN.sw[k]=localCloud.value[k]/255.f;
            IN.sw[2]=(IN.sw[2]-.5f)*24;
        }
        if(partnerCloud.active){
            for(int i=0;i<6;i++){
                float other=partnerCloud.value[i]/255.f;
                if(i==2)other=(other-.5f)*24;
                IN.sw[i]=i==5?fmaxf(other,IN.sw[i]):localCloud.active&&is_room_host()?(other+IN.sw[i])*.5f:other;
            }
            IN.frozen|=partnerCloud.freeze!=0;
        }
        float target=clampf(IN.sw[5],0,.58f);
        sharedWet+=(target-sharedWet)*fminf(1,dt*(target>sharedWet?20:4));
        IN.sw[5]=sharedWet;
    }
	mi_swarm_params(IN.sw[0], IN.sw[1], IN.sw[2], IN.sw[3], IN.sw[4], IN.sw[5], 0.7f, 0.12f, 0.35f, IN.frozen);
	// its sparks: one for each grain it might be playing, where in time (depth) and pitch (height) it is
	float rate = IN.sw[5] * (20 + 140 * fabsf(IN.sw[3] - 0.5f) * 2) * (0.3f + 3 * mi_swarm_level());
	if (IN.frozen) rate *= 0.4f;
	rate += 10 + 60 * mi_swarm_in_level();   // (left alone it still drifts, livelier with what it hears: come and see)
	IN.sparkAcc += rate * dt;
	for (int i = 0; i < 160 && IN.sparkAcc >= 1; i++) {
		if (IN.spark[i].life > 0) continue;
		IN.sparkAcc -= 1;
		float a = in_rnd() * 6.2831853f, rr = sqrtf(in_rnd()) * 0.8f;
		IN.spark[i].p = v3(cosf(a) * rr * SW_R, clampf(IN.sw[2] / 12, -1, 1) * SW_R * 0.75f + (in_rnd() - 0.5f) * 0.1f, (0.5f - IN.sw[0]) * 2 * SW_R * 0.8f + sinf(a) * rr * SW_R * 0.3f);
		IN.spark[i].v = v3((in_rnd() - 0.5f) * 0.1f, (in_rnd() - 0.5f) * 0.1f, (in_rnd() - 0.5f) * 0.1f);
		IN.spark[i].life = 0.15f + IN.sw[1] * 0.9f;
		IN.spark[i].hue = IN.sw[2] / 12;
	}
	if (IN.sparkAcc > 4) IN.sparkAcc = 4;
	for (int i = 0; i < 160; i++) if (IN.spark[i].life > 0) {
		IN.spark[i].life -= dt;
		if (!IN.frozen) IN.spark[i].p = vadd(IN.spark[i].p, vmul(IN.spark[i].v, dt));
	}
}

// Direct controls use one contact point for hover, capture and motion.
static int in_target(V3 at){
	V3 f=in_l(IN_LOOM,at);
	for(int i=0;i<4;i++){
		V3 d=vsub(f,fader_at(i,.5f));
		if(fabsf(d.x)<.116f && fabsf(d.y)<.056f && fabsf(d.z)<.085f)return 16+i;
	}
	float best=.088f; int knob=-1;
	for(int i=0;i<5;i++){
		float d=vlen(vsub(at,in_w(IN_BED,bed_knob_l(i))));
		if(d<best){best=d;knob=i;}
	}
	return knob;
}
static void move_stand(int h,V3 at,bool down,float dt,Haptic *out){
	int k=standMove.kind;
	if(down){
		Q4 delta=qmul(W.hands[h].gripRot,qconj(standMove.gripStart));
        // Extract twist about world up, leaving pitch and roll on the hand.
        float turn=delta.w*delta.w+delta.y*delta.y<.001f?stand_yaw(k)-standMove.initialYaw:
            2*atan2f(delta.y,delta.w);
        float yaw=standMove.initialYaw+turn;
        stand_turn(k,yaw);
        V3 dst=vadd(at,qrot(qaxis(v3(0,1,0),turn),standMove.offset));
		dst.y=clampf(dst.y,0,.28f);
		stand_set(k,vlerp(stand_pos(k),dst,1-expf(-35*dt)));
		dst.y=0;
		standMove.valid=stand_fits(k,dst);
		if(standMove.valid){standMove.last=dst;standMove.lastYaw=yaw;}
	}else{
		V3 place=W.hands[h].valid?standMove.last:standMove.home;
		stand_turn(k,W.hands[h].valid?standMove.lastYaw:standMove.initialYaw);
        stand_set(k,place);
		int env=room_get_env();
		standMove.savedYaw[env][k]=stand_yaw(k);standMove.saved[env][k]=place; standMove.custom[env][k]=true;
		standMove.hand=-1;layout_auto();
		buzz(out+h,.32f,.02f);
	}
}
static int patch_target(V3 at){
	for(int k=0;k<5;k++){
		V3 l=qrot(qconj(PB.yq),vsub(at,patch_point(k,.265f)));
		if(hypotf(l.x,l.y)<.054f && l.z>-.076f && l.z<.093f)return k;
	}
	return -1;
}
static void in_grab_update(float dt,Haptic *out){
	for(int h=0;h<2;h++){
		const HandIn *H=&W.hands[h];
		V3 at=finger(H);
		bool allowed=!trimming[h] && H->valid && !holding(h) && !pb_carrying(h) && ball_in(h)<0 && walker_in(h)<0 && W.grabEnc[h]<0 && W.grabDial[h]<0;
		bool g=allowed && (IN.pressed[h]?(H->squeeze>.35f || H->trigger>.4f):in_gripping(H));
		bool fresh=g&&!IN.pressed[h];
		IN.pressed[h]=g;
        patchFresh[h]=fresh;
        if(!g)patchHand[h]=-1;
		if(chop_grip(h,g,fresh,at,out+h))continue;
        if(pw_grip(h,g,fresh,at,out+h))continue;
        if(mix_grip(h,g,fresh,at))continue;
        if(pulse_grip(h,g,fresh,at,out+h))continue;
		int plug=patch_target(at);
		if(fresh && plug>=0 && IN.grabT[h]<0 && standMove.hand<0){
			patch_action(h,plug,out+h);
            continue;
		}
		if(patchHand[h]>=0)continue;
		int target=stand_target(at);
		if(fresh&&standMove.hand<0&&target>=0&&!stand_taken(target)&&IN.grabT[h]<0){
			standMove.hand=h;standMove.kind=target;standMove.valid=true;
			standMove.home=standMove.last=stand_pos(target);
			standMove.gripStart=H->gripRot;
            standMove.initialYaw=standMove.lastYaw=stand_yaw(target);
            standMove.offset=vsub(standMove.home,at);
			hand_keys_up(h);buzz(out+h,.35f,.028f);
		}
		if(standMove.hand==h){move_stand(h,at,g,dt,out);continue;}
		if(!g) IN.grab[h]=-1;
		int best=allowed?in_target(at):-1;
		IN.hover[h]=best;
		if(fresh && best>=0 && IN.grabT[h]<0 && IN.grab[1-h]!=best){
			IN.grab[h]=best; IN.prevUp[h]=qrot(H->gripRot,v3(0,1,0));
			IN.startAt[h]=at; IN.mode[h]=0; IN.roll[h]=0;
			IN.startVal[h]=best>=16?IN.fader[best-16]:IN.knob[best];
			buzz(&out[h],.23f,.015f);
		}
		if(IN.grab[h]<0)continue;
		int k=IN.grab[h];
		if(k<16){
			V3 up=qrot(H->gripRot,v3(0,1,0)),fwd=qrot(H->gripRot,v3(0,0,-1));
			IN.roll[h]+=DIAL_SIGN*atan2f(vdot(vcross(IN.prevUp[h],up),fwd),vdot(IN.prevUp[h],up));
			IN.prevUp[h]=up;
			float dy=at.y-IN.startAt[h].y;
			if(!IN.mode[h]){
				if(fabsf(dy)>.008f)IN.mode[h]=1;
				else if(fabsf(IN.roll[h])>.11f)IN.mode[h]=2;
			}
			if(!IN.mode[h])continue;
			float v=clampf(IN.startVal[h]+(IN.mode[h]==1?dy/.18f:-IN.roll[h]/4.5f),0,1);
			if((int)(v*20)!=(int)(IN.knob[k]*20))buzz(&out[h],.12f,.011f);
			if(roundf(v*100)!=roundf(IN.knob[k]*100))IN.bedDirty=true;
			IN.knob[k]=v;
		}else{
			k-=16;
			float dx=in_l(IN_LOOM,at).x-in_l(IN_LOOM,IN.startAt[h]).x;
			float old=IN.fader[k],v=clampf(IN.startVal[h]+dx/.172f,0,1);
			if(fresh){
				float offset=in_l(IN_LOOM,at).x-fader_at(k,fader_display(k)).x;
				if(fabsf(offset)>.025f)v=IN.startVal[h]=clampf(fader_display(k)+offset/.172f,0,1);
			}
			int steps=k==3?MI_LOOM_MODELS-1:20;
			if(roundf(old*steps)!=roundf(v*steps))buzz(&out[h],k==3?.32f:.105f,.014f);
			if(roundf(old*100)!=roundf(v*100)||roundf(old*steps)!=roundf(v*steps))IN.loomDirty=true;
			IN.fader[k]=v;
		}
		in_send();
	}
	(void)dt;
}
static bool in_near(int h){
	if(!IN.placed)return false;
	V3 at=finger(&W.hands[h]);
	V3 l=in_l(IN_LOOM,at);
	return pw_target(at,false)>=0||chop_near(at)||mix_target(at)>=0 || pulse_target(at)>=0 || stand_target(at)>=0 || in_target(at)>=0 || (fabsf(l.z)<.095f && fabsf(l.x)<.52f && l.y>LOOM_Y0 && l.y<LOOM_Y1) || vlen(vsub(at,in_w(IN_SWARM,v3(0,SW_Y,0))))<SW_R*1.15f;
}

#if defined(_WIN32) || defined(MAC_DESKTOP) || defined(__EMSCRIPTEN__)
#include "desktop_midi.inc"
#endif
static void in_update(float dt, Haptic *out) {
	if (!IN.placed) return;

	#if defined(_WIN32) || defined(MAC_DESKTOP) || defined(__EMSCRIPTEN__)
    midi_update();
#endif
    contact_update(dt,out);
    pw_update(dt,out);
    pulse_update(dt,out);
	bed_update(dt, out);
	loom_update(dt, out);
	swarm_update(dt, out);propDepth=0;
	in_points_keep();
}

// ---------------------------------------------------------------- drawing them
static void draw_bed(void) {
	const int k = IN_BED;
	Q4 q = IN.q[k];
	Col wood = hexcol(0x734432, 1), dark = hexcol(0x1d2125, 1), brass = hexcol(0xd8a657, 1);
	gfx_draw(MESH_BOX, mtrs(in_w(k, v3(0, BED_TOP - 0.03f, -0.05f)), q, v3(1.04f, 0.06f, 0.50f)), wood, 0, NULL, 0.1f);   // the top
	for (int i = 0; i < 4; i++) gfx_draw(MESH_BOX, mtrs(in_w(k, v3(i & 1 ? 0.48f : -0.48f, (BED_TOP - 0.06f) / 2, i & 2 ? 0.16f : -0.26f)), q, v3(0.05f, BED_TOP - 0.06f, 0.05f)), wood, 0, NULL, 0.05f);
	gfx_draw(MESH_BOX, mtrs(in_w(k, v3(0, BED_TOP + 0.004f, 0.105f)), q, v3(0.93f, 0.008f, 0.19f)), dark, 0, NULL, 0.05f);   // the key bed
	for (int i = 0; i < 25; i++) {
		float x0, x1, z0, z1, top; bed_key_rect(i, &x0, &x1, &z0, &z1, &top);
		
		float h = bed_black(i) ? 0.024f : 0.014f, y = top - h / 2 - IN.travel[i]*.007f;
		Col c = bed_black(i) ? hexcol(0x22252a, 1) : hexcol(0xece4d2, 1);
		if(IN.keyLit[i]>.01f||(sharedBed&(1u<<i)))
			gfx_draw(MESH_BOX,mtrs(in_w(k,v3((x0+x1)/2,BED_TOP+.035f,.011f)),q,v3(.021f,.004f,.008f)),hexcol(0x8fe0c9,1),0,NULL,(sharedBed&(1u<<i))?1:IN.keyLit[i]);
		gfx_draw(MESH_BOX, mtrs(in_w(k, v3((x0 + x1) / 2, y, (z0 + z1) / 2)), q, v3(x1 - x0, h, z1 - z0)), c, 0, NULL, .065f);
	}
	for(int side=-1;side<=1;side+=2){
		gfx_draw(MESH_BOX,mtrs(in_w(k,v3(.492f*side,BED_TOP+.015f,.10f)),q,v3(.048f,.034f,.201f)),wood,0,NULL,0);
		gfx_draw(MESH_BOX,mtrs(in_w(k,v3(.5f*side,BED_TOP+.064f,-.12f)),qmul(q,bed_panel_q()),v3(.036f,.045f,.245f)),wood,0,NULL,0);
	}
	gfx_draw(MESH_BOX,mtrs(in_w(k,v3(0,BED_TOP+.057f,-.218f)),q,v3(.973f,.116f,.034f)),dark,0,NULL,0);
	// the panel behind the keys, sloped toward you
	Q4 pq = qmul(q, bed_panel_q());
	V3 pc = in_w(k, BED_PANEL_C);
	gfx_draw(MESH_BOX, mtrs(vadd(pc, qrot(pq, v3(0, -0.012f, 0))), pq, v3(1.0f, 0.02f, 0.22f)), dark, 0, NULL, 0.1f);
	if (IN.bedDirty || !IN.bedTex) bed_face();
	gfx_draw(MESH_QUAD, mtrs(vadd(pc, qrot(pq, v3(0, 0.0015f, 0))), qmul(pq, qaxis(v3(1, 0, 0), -(float)M_PI / 2)), v3(0.96f, 0.20f, 1)), col(1, 1, 1, 1), IN.bedTex, NULL, 0.7f);
	for (int i = 0; i < 5; i++) {   // the knobs, with a pointer
		V3 kc = in_w(k, bed_knob_l(i));
		Q4 kq = qmul(pq, qaxis(v3(0, 1, 0), (0.5f - IN.knob[i]) * 4.8f));
		bool held = IN.grab[0] == i || IN.grab[1] == i;
		bool hot=IN.hover[0]==i||IN.hover[1]==i;
		gfx_draw(MESH_CYL,mtrs(vadd(kc,qrot(kq,v3(0,-.01f,0))),kq,v3(.057f,.006f,.057f)),hexcol(held?0xe6a85c:hot?0x8ce4cd:0x13171c,1),0,NULL,held||hot?.86f:0);
		gfx_draw(MESH_CYL, mtrs(kc, kq, v3(0.049f, 0.029f, 0.049f)), hexcol(0x374044,1), 0, NULL, held ? 0.5f : 0.15f);
		gfx_draw(MESH_BOX, mtrs(vadd(kc, qrot(kq, v3(0, 0.016f, -0.012f))), kq, v3(0.005f, 0.004f, 0.02f)), brass, 0, NULL, 0.6f);
	}
	for (int b = 0; b < 4; b++) {
		V3 bc = in_w(k, bed_btn_l(b));
		gfx_draw(MESH_BOX, mtrs(bc, pq, v3(0.06f, 0.012f, 0.04f)), IN.btnLit[b] > 0 ? hexcol(0x5cc9b5, 1) : hexcol(0x4a535b, 1), 0, NULL, 0.2f + 0.6f * IN.btnLit[b]);
	}
	float lv = clampf(mi_bed_level(),0,.5f);
	gfx_draw(MESH_SPHERE, mtrs(in_w(k, v3(-0.47f, BED_TOP + 0.15f, -0.20f)), q, v3(0.02f, 0.02f, 0.02f)), hexcol(0xf6c445, 1), 0, NULL, 0.2f + 1.5f * lv);
}
static void loom_bar(float x,float y,float z,float w,float h,float d,uint32_t colour,float emit){
	gfx_draw(MESH_BOX,mtrs(in_w(IN_LOOM,v3(x,y,z)),IN.q[IN_LOOM],v3(w,h,d)),hexcol(colour,1),0,NULL,emit);
}
static void draw_loom(void){
	Q4 q=IN.q[IN_LOOM];
	const uint32_t walnut=0x78442d, steel=0x242c31, brass=0xc49c68;
	for(int s=-1;s<=1;s+=2){
		float x=s*LOOM_POST;
		loom_bar(x,.915f,0,.054f,1.79f,.079f,walnut,0);
		loom_bar(x,.027f,0,.091f,.045f,.44f,steel,0);
		loom_bar(x,.412f,0,.063f,.72f,.085f,steel,0);
		loom_bar(x,.761f,0,.066f,.016f,.088f,brass,0);
		loom_bar(x,1.38f,.04f,.005f,.72f,.003f,brass,.07f);
	}
	loom_bar(0,.21f,0,1.1f,.045f,.045f,steel,0);
	loom_bar(0,1.766f,0,1.112f,.074f,.08f,steel,0);
	loom_bar(0,1.795f,.042f,1.09f,.005f,.004f,brass,.06f);
	loom_bar(0,.889f,0,1.09f,.221f,.123f,steel,0);
	loom_bar(0,.991f,.062f,1.06f,.008f,.006f,brass,.08f);
	static unsigned shownMask,shownRoot;
    if(IN.loomDirty||!IN.loomTex||shownMask!=pitchMask||shownRoot!=scaleRoot){loom_face();shownMask=pitchMask;shownRoot=scaleRoot;}
    loom_bar(0,.718f,.022f,.53f,.138f,.114f,steel,0);
    gfx_draw(MESH_QUAD,mtrs(in_w(IN_LOOM,v3(0,.718f,.081f)),q,v3(.512f,.08f,1)),col(1,1,1,1),IN.loomOctTex,NULL,.8f);
	gfx_draw(MESH_QUAD,mtrs(in_w(IN_LOOM,v3(0,.884f,.063f)),q,v3(1,.1875f,1)),col(1,1,1,1),IN.loomTex,NULL,.78f);
	for(int i=0;i<4;i++){
		V3 f=fader_at(i,fader_display(i));
		bool hover=IN.hover[0]==16+i||IN.hover[1]==16+i;
		bool held=IN.grab[0]==16+i||IN.grab[1]==16+i;
		loom_bar(f.x,f.y,.074f,.037f,.05f,.022f,0x101519,0);
		loom_bar(f.x,f.y,.089f,.033f,.046f,.014f,hover||held?brass:0x808884,.04f);
		loom_bar(f.x,f.y,.097f,.004f,.038f,.003f,held?0xffca82:0xd2f3e8,hover||held?1:.4f);
	}
	for(int t=0;t<12;t++){
		float x=LOOM_X(t),a=fmaxf(IN.amp[t],(sharedLoom&(1u<<t))?.55f:0);
		bool hot=IN.nearThread[0]==t||IN.nearThread[1]==t;
		int hand=IN.grabT[0]==t?0:IN.grabT[1]==t?1:-1;
		Col c=hexcol(hand>=0?0xffb567:hot?0x73e4ce:t%5==0?0xe1ba85:0xc3c8c4,1);
		for(int i=0;i<2;i++){
			float y=i?LOOM_Y1+.01f:LOOM_Y0-.01f;
			gfx_draw(MESH_CYL,mtrs(in_w(IN_LOOM,v3(x,y,0)),q,v3(.017f,.035f,.017f)),hexcol(brass,1),0,NULL,.05f);
		}
		loom_bar(x,1.762f,.043f,.028f,.009f,.006f,hand>=0?0xf6af61:hot||a>.02f?0x85d9c2:0x4a524e,hot||hand>=0?1:a);
		V3 prev=in_w(IN_LOOM,v3(x,LOOM_Y0,0));
		int segments=hand>=0?2:a>.008f?12:1;
		for(int j=1;j<=segments;j++){
			float u=(float)j/segments;
			float y=LOOM_Y0+(LOOM_Y1-LOOM_Y0)*u;
			float dx=0,z=0;
			if(hand>=0 && j==1){y=IN.grabY[hand];dx=IN.grabX[hand];z=IN.grabZ[hand];}
			else if(hand<0 && j<segments){
				float m1=sinf(M_PI*u),m2=sinf(2*M_PI*u)*sinf(2*M_PI*IN.hitPos[t]);
				z=a*.017f*(m1*sinf(IN.phase[t])+.55f*m2*sinf(2.03f*IN.phase[t]));
				dx=a*.006f*m1*cosf(IN.phase[t]);
			}
			V3 next=in_w(IN_LOOM,v3(x+dx,y,z));
			draw_beam(prev,next,c,hot||hand>=0?.005f:.0036f,hot||hand>=0?.83f:.28f+.64f*a);
			prev=next;
		}
	}
}

static void draw_swarm(void) {
	const int k = IN_SWARM;
	Q4 q = IN.q[k];
	V3 c = in_w(k, v3(0, SW_Y, 0));
	gfx_draw(MESH_CYL, mtrs(in_w(k, v3(0, 0.02f, 0)), q, v3(0.46f, 0.04f, 0.46f)), hexcol(0x22262e, 1), 0, NULL, 0.1f);
	gfx_draw(MESH_CYL, mtrs(in_w(k, v3(0, 0.42f, 0)), q, v3(0.05f, 0.80f, 0.05f)), hexcol(0x3a4250, 1), 0, NULL, 0.1f);
	bool hover=false;
	for(int h=0;h<2;h++)if(W.hands[h].valid&&stand_target(finger(W.hands+h))==k)hover=true;
	bool carried=standMove.hand>=0&&standMove.kind==k;
	Col grip=hexcol(carried?(standMove.valid?0x70e0b9:0xf28b55):hover?0xffd6a2:0xaaa69c,1);
	gfx_draw(MESH_CYL,mtrs(in_w(k,v3(0,.047f,0)),q,v3(.437f,.014f,.437f)),grip,0,NULL,.37f);
	gfx_draw(MESH_CYL,mtrs(in_w(k,v3(0,.056f,0)),q,v3(.405f,.012f,.405f)),hexcol(0x25292f,1),0,NULL,.07f);
	gfx_draw(MESH_CYL,mtrs(in_w(k,v3(0,.75f,0)),q,v3(.074f,.11f,.074f)),grip,0,NULL,.30f);
	if(carried){
		V3 floor=IN.pos[k];floor.y=.014f;
		gfx_draw(MESH_CYL,mtrs(floor,q,v3(.50f,.004f,.50f)),grip,0,NULL,.72f);
	}
	Col ring = hover||carried?grip:IN.frozen ? hexcol(0x9fe6ff, 1) : hexcol(0x9ab8ff, 1);
	for (int s = 0; s < 24; s++) {   // a ring under it, and a faint one round it
		float a0 = s * 6.2831853f / 24, a1 = (s + 1) * 6.2831853f / 24;
		draw_beam(in_w(k, v3(cosf(a0) * 0.20f, 0.84f, sinf(a0) * 0.20f)), in_w(k, v3(cosf(a1) * 0.20f, 0.84f, sinf(a1) * 0.20f)), ring, 0.008f, 0.6f);
		draw_beam(in_w(k, v3(cosf(a0) * SW_R, SW_Y, sinf(a0) * SW_R)), in_w(k, v3(cosf(a1) * SW_R, SW_Y, sinf(a1) * SW_R)), col(ring.r, ring.g, ring.b, 0.35f), 0.003f, 0.3f);
	}
	float lv = mi_swarm_level(), inl = mi_swarm_in_level();
	// its heart: brighter with what it hears
	gfx_draw(MESH_SPHERE, mtrs(c, q, v3(0.05f + 0.06f * inl, 0.05f + 0.06f * inl, 0.05f + 0.06f * inl)), col(0.6f, 0.7f, 1.0f, 0.5f), 0, NULL, 0.4f + 1.2f * inl);
	for (int i = 0; i < 160; i++) if (IN.spark[i].life > 0) {
		float h = IN.spark[i].hue, l = fminf(1, IN.spark[i].life * 4);
		Col sc = IN.frozen ? col(0.75f, 0.92f, 1.0f, 1) : col(0.6f + 0.4f * fmaxf(0, h), 0.55f + 0.3f * (1 - fabsf(h)), 0.6f + 0.4f * fmaxf(0, -h), 1);
		float s = (0.006f + 0.012f * IN.sw[1]) * l;
		gfx_draw(MESH_SPHERE, mtrs(vadd(c, qrot(q, IN.spark[i].p)), q, v3(s, s, s)), sc, 0, NULL, 0.8f + 1.5f * lv);
	}
	if (!IN.swTex) swarm_face();
	V3 tp = in_w(k, v3(0, 0.62f, 0.05f));
	gfx_draw(MESH_QUAD, mtrs(tp, q, v3(0.30f, 0.075f, 1)), col(1, 1, 1, 1), IN.swTex, NULL, 0.6f);
}
static void draw_grips(void){
	for(int k=0;k<MOVE_COUNT;k++){
		if(k==IN_SWARM)continue;
		bool active=standMove.hand>=0&&standMove.kind==k,near=false;
		for(int h=0;h<2;h++)if(W.hands[h].valid&&stand_target(finger(W.hands+h))==k)near=true;
		Col tint=hexcol(active?(standMove.valid?0x70e0b9:0xf28b55):near?0xffd7a0:0xb4a48c,1);
		Q4 q=stand_rot(k);V3 p=stand_pos(k);
		for(int side=-1;side<=1;side+=2){
			V3 l=k==IN_BED?v3(side*.33f,.724f,.223f):k==IN_LOOM?v3(side*LOOM_POST,.69f,0):k==IN_CUT?v3(side*.35f,.763f,.325f):k==IN_DRUM?v3(side*.35f,.786f,.30f):v3(side*.35f,.365f,.185f);
			V3 size=k==IN_LOOM?v3(.071f,.13f,.093f):v3(.21f,.033f,.045f);
			boxq(vadd(p,qrot(q,l)),q,size,tint,active||near?.7f:.15f);
			if(k!=IN_LOOM)for(int j=-1;j<=1;j+=2)
				boxq(vadd(p,qrot(q,vadd(l,v3(j*.09f,k==IN_BED?.03f:0,-.027f)))),q,v3(.026f,k==IN_BED?.078f:.03f,.072f),hexcol(0x464541,1),0);
		}
		if(active){
			p.y=.014f;V3 sz=footprint(k);
			for(int side=-1;side<=1;side+=2){
				boxq(vadd(p,qrot(q,v3(0,0,side*sz.z))),q,v3(2*sz.x,.006f,.015f),tint,.85f);
				boxq(vadd(p,qrot(q,v3(side*sz.x,0,0))),q,v3(.015f,.006f,2*sz.z),tint,.85f);
			}
		}
	}
}
static void draw_patch(void){
	static const char *names[]={"MERIDIAN","LOOM","SWARM","FM-1","PULSE"};
	static unsigned labels[5][2];
	Q4 q=PB.yq;
	V3 front=qrot(q,v3(0,0,1));
	Col steel=hexcol(0xb3aca0,1),black=hexcol(0x191b20,1);
	boxq(vadd(PB.pos,qrot(q,v3(0,.319f,.178f))),q,v3(.564f,.124f,.066f),black,0);
	for(int k=0;k<5;k++){
		Col tint=patch_color(k);
		bool dry=direct[k];
		unsigned *tex=&labels[k][dry];
		if(!*tex){
			uint32_t px[160*48];Canvas c={px,160,48};
			cv_clear(&c,rgb(0x191b20));
			cv_text(&c,names[k],80,3,2,rgb(0xede6d4),1);
			cv_text(&c,dry?"DRY":"FX",80,26,2,rgb(dry?0xffb268:0x68e1ba),1);
			*tex=gfx_tex_create(160,48,px,false);
		}
		gfx_draw(MESH_QUAD,mtrs(vadd(patch_point(k,.212f),v3(0,.056f,0)),q,v3(.112f,.038f,1)),col(1,1,1,1),*tex,NULL,.68f);
		V3 tip=patch_tip(k);
        for(int h=0;h<2;h++)if(W.hands[h].valid&&W.laserKind[h]==LZ_PATCH&&W.laserIdx[h]==k){
            Col light=hexcol(dry?0xffbb66:0x7fffe2,1);
            pb_seg(vsub(tip,vmul(front,.022f)),vsub(tip,vmul(front,.012f)),.024f,light);
            V3 center=vadd(patch_point(k,.212f),v3(0,.056f,0));
            for(int j=0;j<4;j++){
                V3 a=v3(j<2?-.053f:.053f,j==0||j==3?-.021f:.021f,.003f);
                V3 b=j%2?v3(-a.x,a.y,a.z):v3(a.x,-a.y,a.z);
                draw_beam(vadd(center,qrot(q,a)),vadd(center,qrot(q,b)),light,.003f,1);
            }
            break;
        }
		pb_seg(patch_point(k,.211f),patch_point(k,.223f),.025f,steel);
		pb_seg(patch_point(k,.223f),patch_point(k,.225f),.014f,black);
		if(dry)pb_seg(vsub(tip,vmul(front,.075f)),vsub(tip,vmul(front,.04f)),.006f,steel);
		pb_seg(vsub(tip,vmul(front,.044f)),tip,.019f,tint);
		pb_seg(vsub(tip,vmul(front,.012f)),tip,.020f,black);
		if(k==3)continue; // FM-1 uses the longer path around the plinth.
		int source=k==4?IN_DRUM:k;
		V3 local=k==4?v3(.37f,.944f,-.32f):k==IN_BED?v3(.38f,.79f,-.28f):k==IN_LOOM?v3(LOOM_POST,.63f,-.04f):v3(0,.43f,-.025f);
		V3 jack=in_w(source,local),back=qrot(IN.q[source],v3(0,0,-1)),end=vadd(jack,vmul(back,.055f));
		pb_seg(jack,end,.015f,tint);
		cord_begin();
		V3 a=cord_drape(end,back,false),b=cord_floor_at(tip,front);
		V3 mid=vlerp(a,b,.5f);
		mid=vadd(mid,vmul(front,.09f*(k+1)));
		for(int i=1;i<9;i++){
			float t=i/9.f;
			cord_add(vlerp(vlerp(a,mid,t),vlerp(mid,b,t),t));
		}
		cord_drape(tip,front,true);
		cord_draw(tint);
	}
}
#include "pulse_draw.inc"
static void in_draw(void) {
	if (!IN.placed) return;
	mix_draw();pulse_draw();chop_draw();pw_draw();
	draw_grips();
	draw_patch();
	draw_bed();
	draw_loom();
	draw_swarm();
}
