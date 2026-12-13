// Giant FM-1: the room, the giant FM-1, the firmware shelf, and what the hands do to them.
//
// The FM-1 lies on a plinth with its top at about hip height, keys toward you. Its coordinates ("device space") have
// the top surface at y = 0, x to the right and z toward the player. The shelf of firmware cartridges stands to the
// right. Each controller holds a mallet: strike keys and buttons with its head; hold the grip near a knob and twist
// your wrist (or push the thumbstick) to turn it; grip a cartridge to carry it, and let go over the slot to load it.
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "world.h"
#include "web.h"
#include "gfx.h"
#include "canvas.h"
#include "room.h"
#include "mi.h"
#include "output_guard.h"
#include "agent_looper.h"
#include <stdatomic.h>
#include "firmware.h"

// ---------------------------------------------------------------- layout
// The panel is the real FM-1's, measured off a photo of it and scaled up: PS metres a photo pixel, the photo's
// centre (600, 207.5) at the device's centre. Left: MASTER and SELECT, PRESETS and ALGORITHM, OCT- and OCT+ under
// them. Middle: the square screen. Right: KNOB 1-4, then two rows of six buttons. In front: 11 black keys in a
// row of their own, and 16 white keys under them, F3 to G5. The top tilts up a little toward the back.
static const V3 DEV = { 0.0f, 0.90f, -0.95f };   // the FM-1's top surface centre, in the world
#define TILT 0.14f
static Q4 DQ;                                      // the device's tilt
static const float fmSizes[]={1.f,.85f,.72f,.60f};
static float fmSize=1.f;
#define PS (.0034375f*fmSize)
#define PX(x) (((x) - 600.0f) * PS)
#define PZ(y) (((y) - 207.5f) * PS)
#define BODY_W (640 * PS)
#define BODY_D (365 * PS)
#define WSTEP (37.7f * PS)
#define KEY_W (30 * PS)
#define BLACK_Z0 PZ(245)
#define BLACK_Z1 PZ(300)
#define WHITE_Z0 PZ(305)
#define WHITE_Z1 PZ(375)
#define KEY_TOP 0.03f
#define TIP_R (.035f*fmSize)        // the mallet head's radius
#define MALLET_LEN (.40f*fmSize)
#include "cart_filter.h"

typedef struct { float x, z, r; } EncPos;
static EncPos ENC_POS[ENC_COUNT];
static void set_fm_size(int index){
    fmSize=fmSizes[index];
    const EncPos layout[ENC_COUNT] = {
	{ PX(321), PZ(138), 17 * PS }, { PX(392), PZ(140), 17 * PS }, { PX(392), PZ(70), 17 * PS },   // PRESETS ALGORITHM SELECT
	{ PX(640), PZ(70), 17 * PS }, { PX(713), PZ(70), 17 * PS }, { PX(788), PZ(70), 17 * PS }, { PX(861), PZ(70), 17 * PS },
	{ PX(323), PZ(70), 17 * PS },                                                                // MASTER
};
    memcpy(ENC_POS,layout,sizeof layout);
}
// a button's centre and size (device space)
static void btn_rect(int b, float *x, float *z, float *w, float *d) {
	if (b < BTN_OCTDN) { *x = PX(650 + (b % 6) * 41.2f); *z = PZ(b < 6 ? 141 : 182); *w = 36 * PS; *d = 30 * PS; }
	else { *x = PX(b == BTN_OCTDN ? 330 : 382); *z = PZ(192); *w = 40 * PS; *d = 20 * PS; }
}
#define BTN_TOP 0.03f
#define SCR_X PX(510)
#define SCR_Z PZ(116)
#define SCR_SIZE (115 * PS)
static const V3 SLOT = { -1.38f, 0.0f, -0.30f };   // cartridge dock on the left, right next to the shelf
#define CART_W 0.26f
#define CART_H 0.32f
#define CART_D 0.05f
#define CART_SINK 0.13f                              // how far an inserted cartridge goes in
// the big monitor over the FM-1 (world)
static const V3 MON = { 0.0f, 1.74f, -1.85f };   // under the room's ceiling
#define MON_SIZE 1.45f
#define MON_TILT 0.12f

static V3 dev(V3 p) { return vadd(DEV, qrot(DQ, p)); }
static V3 to_dev(V3 w) { return qrot(qconj(DQ), vsub(w, DEV)); }
static Q4 dq(Q4 q) { return qmul(DQ, q); }

static bool is_white(int k) { return fm1_is_white(k); }
static int whites_before(int k) { int w = 0; for (int i = 0; i < k; i++) if (is_white(i)) w++; return w; }
// a key's footprint and top, in device space: the black keys sit midway between the white ones, a row behind
static void key_rect(int k, float *x0, float *x1, float *z0, float *z1, float *top) {
	int w = whites_before(k);
	float cx = is_white(k) ? (w - 7.5f) * WSTEP : (w - 8.0f) * WSTEP;
	*x0 = cx - KEY_W / 2; *x1 = cx + KEY_W / 2;
	if (is_white(k)) { *z0 = WHITE_Z0; *z1 = WHITE_Z1; } else { *z0 = BLACK_Z0; *z1 = BLACK_Z1; }
	*top = KEY_TOP;
}

// ---------------------------------------------------------------- the shelf (5 rows x 8 columns = 40 cartridges)
#define SHELF_SLOTS 40
static V3 shelfPos; static Q4 shelfRot; static float shelfScale = 1.0f;   // (smaller where a room has no space for it)
// ---------------------------------------------------------------- the Firmware Hub screen (where the shelf stood: shelfPos, facing you)
// a touch screen floating at standing height, in a thin frame; the pneumatic tube runs from its back to over the dock
#define HUB_SW 1.12f            // the picture (16:10, as HUB_W x HUB_H)
#define HUB_SH 0.70f
#define HUB_HW 0.64f            // half its width, with the frame (for placing things clear of it)
#define HUB_Y 1.28f             // its centre's height
#define HUB_TILTA 0.16f         // leaning back, to face you
static V3 hub_c(void) { return vadd(shelfPos, v3(0, HUB_Y, 0)); }
static Q4 hub_q(void) { return qmul(shelfRot, qaxis(v3(1, 0, 0), -HUB_TILTA)); }
// the tube comes into the back of the screen: a housing there (the cartridges' store), its port on the housing's back
static atomic_bool roomQuiet;
static bool stopDown[2];
static void room_stop_toggle(void);
static V3 stop_pos(void){
    return vadd(hub_c(),qrot(hub_q(),v3(0,-.46f*shelfScale,.038f)));
}
#define HUB_HOUSE v3(0.16f, 0.02f, -0.105f)   // the housing's centre, in the screen's frame
static V3 hub_port(void) { V3 h = HUB_HOUSE; return vadd(hub_c(), qrot(hub_q(), v3(h.x * shelfScale, h.y * shelfScale, h.z - 0.06f))); }
static V3 hub_back(void) { return qrot(hub_q(), v3(0, 0, -1)); }   // out of the screen's back
#define TUBE_N 176
#define TUBE_R .228f
static V3 tubeP[TUBE_N];        // even steps: 0 the mouth over the dock .. TUBE_N-1 the hub screen's port
static float tubeLen;
static V3 tube_recv(void);
static void tube_build(void);
static V3 tube_at(float s, V3 *tan) {
	float f = clampf(s, 0, 1) * (TUBE_N - 1);
	int i = (int)f; if (i > TUBE_N - 2) i = TUBE_N - 2;
	V3 d = vsub(tubeP[i + 1], tubeP[i]);
	float l = vlen(d);
	if (tan) *tan = l > 1e-5f ? vmul(d, 1 / l) : v3(0, 1, 0);
	return vadd(tubeP[i], vmul(d, f - i));
}
static Q4 qarc(V3 a, V3 b) {   // the shortest turn from a to b (unit vectors)
	V3 ax = vcross(a, b);
	float c = vdot(a, b), sn = vlen(ax);
	if (sn < 1e-5f) return c > 0 ? qident() : qaxis(v3(1, 0, 0), (float)M_PI);
	return qaxis(vmul(ax, 1 / sn), atan2f(sn, c));
}
// Transport a frame down the centerline so a descending vertical tangent
// never flips the carrier. The glass uses the very same cross sections.
static Q4 tubeQ[TUBE_N];
static int tubeGlass[ENV_COUNT],sleeve;
static Q4 tube_rotation(float u){
	float t=clampf(u,0,1)*(TUBE_N-1);
	int i=(int)t;if(i>=TUBE_N-1)return tubeQ[TUBE_N-1];
	return qslerp(tubeQ[i],tubeQ[i+1],t-i);
}
enum { SIDES=40 };
static void tube_section(GfxVtx *v,V3 p,Q4 q,float r,float radial,float up){
	for(int j=0;j<SIDES;j++){
		float a=6.2831853f*j/SIDES;
		V3 dir=qrot(q,v3(cosf(a),0,sinf(a)));
		V3 point=vadd(p,vmul(dir,r));
		V3 normal=vadd(vmul(dir,radial),qrot(q,v3(0,up,0)));
		v[j]=(GfxVtx){{point.x,point.y,point.z},{normal.x,normal.y,normal.z},{0,0},{1,1,1,0}};
	}
}
static void tube_strip(uint32_t *ix,int start){
	for(int j=0;j<SIDES;j++){
		int a=start+j,b=start+(j+1)%SIDES;
		*ix++=a;*ix++=a+SIDES;*ix++=b+SIDES;
		*ix++=a;*ix++=b+SIDES;*ix++=b;
	}
}
static void tube_mesh(void){
	Q4 q=qident();
	for(int i=0;i<TUBE_N;i++){
		V3 tangent=vnorm(vsub(tubeP[i<TUBE_N-1?i+1:i],tubeP[i>0?i-1:i]));
		q=qnorm(qmul(qarc(qrot(q,v3(0,1,0)),tangent),q));
		tubeQ[i]=q;
	}
	int e=room_get_env();
	if(tubeGlass[e]>0)return;
	static GfxVtx v[TUBE_N*SIDES];
	static uint32_t ix[(TUBE_N-1)*6*SIDES];
	for(int i=0;i<TUBE_N;i++){
		tube_section(v+i*SIDES,tubeP[i],tubeQ[i],TUBE_R,1,0);
		if(i)tube_strip(ix+(i-1)*6*SIDES,(i-1)*SIDES);
	}
	tubeGlass[e]=gfx_mesh_create(v,TUBE_N*SIDES,ix,(TUBE_N-1)*6*SIDES);
	if(sleeve>0)return;
	const float height[]={-.5f,.5f,.5f,.5f,.5f,-.5f,-.5f,-.5f};
	const float radius[]={.5f,.5f,.5f,.435f,.435f,.435f,.435f,.5f};
	for(int j=0;j<8;j++){
		tube_section(v+j*SIDES,v3(0,height[j],0),qident(),radius[j],j<2?1:j==4||j==5?-1:0,j==2||j==3?1:j>=6?-1:0);
		if(!(j&1))tube_strip(ix+j/2*6*SIDES,j*SIDES);
	}
	sleeve=gfx_mesh_create(v,8*SIDES,ix,24*SIDES);
}
static void collar(V3 p,Q4 q,float y,float diameter,float length,Col color,float glow){
	if(sleeve>0)gfx_draw(sleeve,mtrs(vadd(p,qrot(q,v3(0,y,0))),q,v3(diameter,length,diameter)),color,0,NULL,glow);
}

// the capsule: waiting at the top, coming down with a cartridge, going down empty for one, going back up
enum { CAP_IDLE, CAP_DOWN, CAP_OPEN, CAP_UP_EMPTY, CAP_FETCH, CAP_UP };
static struct { int state, cart; float s, wait; } CAP = { CAP_IDLE, -1, 1, 0 };
static int wantFw = -1;                      // a cartridge asked for on the screen, waiting for the dock and the tube
static bool pokeArm[2], hubTrigWas[2];
static float hubStick[2];
// ---------------------------------------------------------------- chord mallets: heads on a crossbar, white keys apart
// (heads 2 white keys apart land on a third: 0 2 4 is a triad on any white key, 0 2 4 6 a seventh chord)
typedef struct { const char *name, *desc; int n; int8_t step[4]; } MalletKind;
static const MalletKind MALLETS[] = {
	{ "SINGLE", "ONE HEAD", 1, { 0 } },
	{ "THIRDS", "2 HEADS, A THIRD", 2, { 0, 2 } },
	{ "FIFTHS", "2 HEADS, A FIFTH", 2, { 0, 4 } },
	{ "OCTAVES", "2 HEADS, AN OCTAVE", 2, { 0, 7 } },
	{ "TRIADS", "3 HEADS: A CHORD", 3, { 0, 2, 4 } },
	{ "SEVENTHS", "4 HEADS: 7TH CHORD", 4, { 0, 2, 4, 6 } },
};
#define NMALLETS ((int)(sizeof MALLETS / sizeof MALLETS[0]))
#define MAX_HEADS 4
#define KEY_TRAVEL 0.02f               // how far a key goes down (drawn so, and where a mallet head stops on it)
#define DROP_KEYBIT 8                  // (keyBy: a mallet left lying on the keys)
#define MAX_DROPS 8
typedef struct { int kind; V3 tip0, tip1; Q4 q0, q1; float t; uint32_t keys; } Drop;   // device space, settling 0..1
static float head_x(int kind, int i) {   // a head's place along the crossbar, centred on the shaft
	const MalletKind *m = &MALLETS[kind];
	return (m->step[i] - m->step[m->n - 1] * 0.5f) * WSTEP;
}
// the rack: to the right of the FM-1, the mallets standing in a row front to back, heads up
#define RACK_X (BODY_W / 2 + 0.30f)
#define RACK_Y 0.95f                     // the handles' tops
static V3 rack_slot(int i) { return v3(RACK_X, RACK_Y, DEV.z - 0.42f + i * 0.17f); }
static int rack_near(V3 grip);
static void draw_beam(V3 from, V3 to, Col c, float r, float glow);
static void set_defaults(void);
static void robot_load(void);
static void place_pc(void); static void pc_init(void); static void pc_update(float dt);
static void place_board(void); static void pb_init(void); static bool pb_carrying(int h); static bool pb_grab(int h, Haptic *hap);
static void pb_hand(int h, bool sq, bool sqUp, float dt, Haptic *hap, V3 tipW); static void pb_carry_update(int h); static void pb_put_down(int h);
static void pb_hand_lost(int h); static void pb_update(float dt); static void draw_pedalboard(void); static void pb_save(void);
static int patch_ray(V3 o,V3 d,float *best);
static void patch_action(int h,int plug,Haptic *hap);
static bool patchFresh[2];
static void pb_laser(V3 o, V3 d, float *best, int *kind, int *idx); static int pb_hover(int h);
static void pc_laser(V3 o, V3 d, float *best, int *kind, int *idx, int h);
static void pc_input(int h, float dt, Haptic *hap);

// ---------------------------------------------------------------- state
enum { CART_SHELF, CART_HELD, CART_INSERTED, CART_FLYING, CART_WAIT, CART_TUBE };   // (SHELF: kept in the hub screen's store, out of sight; WAIT: under the tube's mouth for the capsule)
typedef struct {
	int fw, state, hand, slot;
	V3 pos, fromP, offP; Q4 rot, fromR, offR;
	float t; bool toSlot;
	float pull;                    // 1 -> 0 while the laser pulls it into the hand
	unsigned labelTex, backTex;
} Cart;
// what a hand's laser points at
enum { LZ_NONE, LZ_CART, LZ_MALLET, LZ_DOCK, LZ_SHELF, LZ_BALL, LZ_ZONE, LZ_WALKER, LZ_DIAL, LZ_PANELBTN, LZ_WEB, LZ_PCBTN, LZ_PCKB, LZ_GLASS, LZ_ROOM_STOP, LZ_PEDAL, LZ_PATCH };
// bouncing balls: in a bowl by the rack; dropped over the keyboard they bounce on it, playing the keys they land on,
// held in by the keyboard's edges, until a hand takes them out
#define NBALLS 6
#define BALL_R 0.032f   // (the middle size: each ball has its own, BALL_RAD)
// six sizes, each its own sound: the small ones light and lively (soft notes, bounce on and on, short), the big ones
// heavy (loud, thud and settle, long notes) and wide enough to land on two or three keys at once (a cluster)
static const float BALL_RAD[NBALLS] = { 0.018f, 0.024f, 0.032f, 0.040f, 0.050f, 0.062f };
static float ball_sz(int i) { return BALL_RAD[i] / BALL_R; }
#define BALL_KEYBIT 4                  // (keyBy: bits 0 and 1 are the hands, this one the balls)
enum { BALL_BOWL, BALL_HELD, BALL_FLY, BALL_BOUNCE, BALL_THROWN };   // (thrown: free in the room, till it lands on the keys or settles)
typedef struct {
	int state, hand;
	V3 p, prevP;
	double start, land, immunity;
	int owner;
	float grid;
	V3 v;                          // bouncing: its velocity on the FM-1 (device space)
	V3 from, to; float t;          // flying, or being pulled into the hand
	float apex;                    // bouncing: how high above the keys each bounce takes it
	bool toZone;                   // flying to the keyboard (else home to the bowl)
	V3 hv;                         // held: the hand's speed, smoothed (for a throw); thrown: its speed in the world
	float rest;                    // thrown: how long it has lain still (then home it goes)
} Ball;
static const uint32_t BALL_COL[NBALLS] = { 0xf2545b, 0xf6c445, 0x5cc9b5, 0x6c8cf5, 0xc77dff, 0xf08a5d };
// wind-up walkers: from a tray by the bowl; twist the wrist while holding one to wind it, set it on the keys and it
// marches along them in time, a white key a step, playing each key it lands on, turning round at the ends
#define NWALKERS 3
enum { WK_TRAY, WK_HELD, WK_FLY, WK_KEYS };
typedef struct {
	int state, hand;
	V3 p, from, to; float t; bool toZone;   // (in the world)
	int dir;                       // on the keys: +1 to the right, -1 to the left (device x)
	float cur, next, lane;         // on the keys: the step it's on, the one it's going to (device x), its row (device z)
	int wind;                      // steps left in its spring
	long stepIdx;                  // the beat grid's step it last stepped on
	float keyAng;                  // the winding key's turn (drawn)
} Walker;
static const uint32_t WALKER_COL[NWALKERS] = { 0xe94f37, 0x3f88c5, 0xf6c445 };
// the toys' settings: a panel that pops up over the bowl
enum { SET_TEMPO, SET_SYNC, SET_SCALE, SET_BOUNCE, SET_GRAVITY, SET_GATE, SET_WALK, SET_CLEAR, NSET };
static const char *const SET_NAME[NSET] = { "TEMPO", "SYNC", "SCALE", "BOUNCE", "GRAVITY", "GATE", "WALK", "CLEAR" };
static const char *const SYNC_NAME[] = { "OFF", "1/1", "1/2", "1/4", "1/8", "1/16" };
static const float SYNC_DIV[] = { 0, 1.0f, 0.5f, 0.25f, 0.125f, 0.0625f };   // of a bar
static const char *const SCALE_NAME[] = { "ALL", "MAJOR", "MINOR", "PENTA", "BLUES" };
static const uint16_t SCALE_MASK[] = { 0xfff, 0xab5, 0x5ad, 0x295, 0x4e9 };    // bit n: pitch class n from C is in it
static const char *const WALK_NAME[] = { "1/2", "1/4", "1/8", "1/16" };
static const float WALK_DIV[] = { 0.5f, 0.25f, 0.125f, 0.0625f };

static struct {
	char dataDir[256];
	V3 rigPos; float rigYaw;
    float heightStart, heightTarget, heightTime; bool raised, heightPressed; bool centred;
	Cart carts[SHELF_SLOTS]; int ncart;
	const Firmware *fw;            // the firmware running (NULL: no cartridge)
	int insertedCart;
	pthread_mutex_t audioLock;
	// controls
	uint8_t keyBy[FM1_KEYS];       // bit h: hand h is pressing it
	float keyAnim[FM1_KEYS], impact[FM1_KEYS];
	uint8_t btnBy[BTN_COUNT];
	float btnAnim[BTN_COUNT];
	float encAngle[ENC_COUNT];     // the knob's drawn turn (radians)
	int hoverEnc[2], grabEnc[2], rayEnc[2];   // near the hand; held; pointed at from afar
	_Atomic float master;                  // MASTER, 0..1
	float masterShow;              // seconds left of the MASTER readout on the screen
	// the audio thread's resampler (a firmware at another rate than the world's 32 kHz)
	int rsPos; int16_t rsPrev[CART_TAPS*2]; const Firmware *rsFw;
	V3 prevUp[2]; float twistAcc[2], encY[2], encRoll[2]; int encMode[2];
	float stickRepeat[2];
	bool squeezeWas[2], upperWas[2], lowerWas[2];
	bool snapWas;
	V3 tip[2], prevTip[2]; bool tipValid[2];
	int mallet[2];                                   // which kind each hand holds (MALLETS)
	V3 head[2][MAX_HEADS], prevHead[2][MAX_HEADS];   // its heads, now and a frame ago
	V3 rawHead[2][MAX_HEADS], prevRawHead[2][MAX_HEADS];   // where the hand puts them (before the FM-1 stops them)
	V3 lift[2]; bool lifting[2];   // how far the FM-1 holds the mallet up off where the hand has it
	bool empty[2];                 // the hand left its mallet lying on the keys
	uint8_t keyVel[FM1_KEYS];      // each key's last strike
	Drop drops[MAX_DROPS]; int ndrop;
	int laserKind[2], laserIdx[2]; V3 laserFrom[2], laserHit[2];   // the laser: what it points at, from where to where
	Ball balls[NBALLS];
	float ballKeyT[FM1_KEYS];      // how much longer a toy's strike holds the key down
	Walker walkers[NWALKERS];
	int set[NSET];                 // the settings (see set_* below)
	bool panelOpen; float panelAnim; bool panelDirty; unsigned panelTex;
	int hoverDial[2], grabDial[2];
	bool btnNear[2];               // the hand is at the settings button
	bool shaking[2]; V3 shakeP[2], shakeV[2];   // gripping the FM-1's body to shake it: the hand, and its speed (device space)
	double clock;                  // seconds, for the beat grid
	PanelLights lights;
	HandIn hands[2];               // in the world
	// textures
	unsigned screenTex, atlasTex, floorTex, skyTex, logoTex;
	uint32_t screenPx[SCREEN_W * SCREEN_H];
	float blink;
} W;
static int shelfEnv = -1;
static bool shelfLeft = true;

#include <android/log.h>
#include "fx.h"
#include "tape.h"
#include "hub.h"
#include "fw_hub.h"
#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, "GiantFM1", __VA_ARGS__)
// put the shelf where the environment has room for it: as near as can be to its usual place on your left,
// turned to face where you stand, clear of the walls and furniture, of the FM-1 and its dock, and in sight
// a wall or an archway between where you stand and front (a thing's face): everything stays in the one room with you
static int sight_hits(V3 stand, V3 front, int stop) {
	int n = 0;
	for (int r = 0; r < 2 && n < stop; r++) {   // (at chest height, and at 2 m: an archway's top)
		V3 eye = v3(stand.x, r ? 2.0f : 1.25f, stand.z), f = v3(front.x, r ? 2.0f : front.y, front.z), d = vsub(f, eye);
		float len = sqrtf(vdot(d, d));
		if (len > 0.6f) n += room_box_hits(vmul(vadd(eye, f), 0.5f), qaxis(v3(0, 1, 0), atan2f(d.x, d.z)), v3(0.05f, r ? 0.06f : 0.30f, len / 2 - 0.25f), stop) * 20;
	}
	return n;
}
static int shelf_hits(V3 p, float yaw, V3 stand, int stop, float sc)   // what the shelf there would cut into (-1: no place for it)
{
	Q4 q = qaxis(v3(0, 1, 0), yaw);
	// clear of the FM-1 and its dock: its footprint outside the box around them
	float ax0 = -(BODY_W / 2 + 0.62f), ax1 = BODY_W / 2 + 0.75f, az0 = DEV.z - BODY_D / 2 - 0.35f, az1 = stand.z + 0.25f;
	float sx0 = 1e9f, sx1 = -1e9f, sz0 = 1e9f, sz1 = -1e9f;
	for (int k = 0; k < 4; k++) {
		V3 c = vadd(p, qrot(q, v3(k & 1 ? HUB_HW * sc : -HUB_HW * sc, 0, k & 2 ? 0.14f : -0.80f)));
		sx0 = fminf(sx0, c.x); sx1 = fmaxf(sx1, c.x); sz0 = fminf(sz0, c.z); sz1 = fmaxf(sz1, c.z);
	}
	if (sx1 > ax0 && sx0 < ax1 && sz1 > az0 && sz0 < az1) return -1;
	// the screen itself and the air round it (0.75 m up to over its top), then room to stand at it, then a clear view of it from where you stand
	int n = room_box_hits(vadd(p, qrot(q, v3(0, 1.35f, -0.30f))), q, v3(HUB_HW * sc + 0.04f, 0.62f, 0.44f), stop) * 4;   // (and the tube's elbow behind it)
	if (n < stop) n += room_box_hits(vadd(p, qrot(q, v3(0, 0.25f + 0.85f, 0.55f))), q, v3(HUB_HW * sc, 0.85f, 0.33f), stop) * 2;
	if (n < stop) n += sight_hits(stand, vadd(p, qrot(q, v3(0, HUB_Y, 0.10f))), stop);
	return n;
}
static void place_shelf(void)
{
	V3 stand = v3(0.0f, 0.0f, DEV.z + BODY_D / 2 + 0.30f);
	V3 home = v3(-2.00f, 0.0f, -0.05f);   // (to the left, near the dock, the tube's way short)
	float best = 1e9f; int bestHits = 1 << 30; V3 bp = home; float by = atan2f(1.85f, 0.28f), bs = 1.0f;
	static const float SCALES[3] = { 1.0f, 0.85f, 0.72f };   // full size where it fits, else smaller
	for (int si = 0; si < 3 && bestHits > 0; si++)
		for (int r = 0; r < 15; r++)              // distance from where you stand: 1.35 .. 4.15 m
			for (int a = 0; a < 48; a++) {         // all the way round
				float d = 1.35f + r * 0.20f, ang = a * (6.2831853f / 48);
				V3 p = v3(stand.x + d * sinf(ang), 0.0f, stand.z + d * cosf(ang));
				float yaw = atan2f(stand.x - p.x, stand.z - p.z);
				V3 off = vsub(p, home);
				float cost = sqrtf(off.x * off.x + off.z * off.z) + (p.x > 0 ? 0.6f : 0) + (p.z < DEV.z ? 0.8f : 0);
				if (bestHits == 0 && cost >= best) continue;
				int n = shelf_hits(p, yaw, stand, bestHits == (1 << 30) ? 1 << 30 : bestHits + 1, SCALES[si]);
				if (n < 0 || n > bestHits || (n == bestHits && cost >= best)) continue;
				best = cost; bestHits = n; bp = p; by = yaw; bs = SCALES[si];
			}
	shelfScale = bs;
	LOGI("hub screen: %s at (%.2f, %.2f) facing %.0f deg, size %.2f, %d in the way", room_env_name(room_get_env()), bp.x, bp.z, by * 57.29578f, bs, bestHits);
	shelfPos = bp; shelfRot = qaxis(v3(0, 1, 0), by);
	shelfLeft = bp.x < 0;
	tube_build();
	for (int i = 0; i < W.ncart; i++) {   // the cartridges in its store go with it
		Cart *c = &W.carts[i];
		if (c->state == CART_SHELF) { c->pos = hub_port(); c->rot = shelfRot; }
	}
}


// ---------------------------------------------------------------- labels: one atlas of text, 4 x 25 cells of 256 x 40
#define ATLAS_W 1024
#define ATLAS_H 1024
#define CELL_W 256
#define CELL_H 40
static uint32_t atlasPx[ATLAS_W * ATLAS_H];
static int nlabels;
static int lblFloatBtn[BTN_COUNT], lblFloatEnc[ENC_COUNT], lblFloatDock, lblDescBtn[BTN_COUNT], lblDescEnc[ENC_COUNT], lblDescDock;
static V3 gHeadW;
static bool mirrored_ball(int),stand_taken(int),catch_stick(int);
static bool player_contact(V3,float,V3*,int,Haptic*);
static void touch_ball(int),scene_before(float),scene_finish(float,Haptic*),launch_prop(int,Haptic*);
static uint32_t sharedKeys,sharedButtons,sharedBed,sharedLoom,sharedPulse;
static bool throwPressed[2];
static void shared_next(void);
static const char *const BTN_DESC[BTN_COUNT] = {
	"EFFECTS", "SCALE", "ENVELOPE", "MODULATION", "EDIT SOUND", "GLOBAL",
	"MAIN SCREEN", "SAVE", "ARPEGGIATOR", "SEQUENCER", "START / STOP", "RECORD",
	"OCTAVE DOWN", "OCTAVE UP",
};
static const char *const ENC_SHORT[ENC_COUNT] = { "PRESETS", "ALGO", "SELECT", "KNOB 1", "KNOB 2", "KNOB 3", "KNOB 4", "MASTER" };
static const char *const ENC_DESC[ENC_COUNT] = {
	"CHOOSE A SOUND", "FM ALGORITHM", "TURN TO PICK", "PARAMETER 1", "PARAMETER 2", "PARAMETER 3", "PARAMETER 4", "VOLUME",
};
   // the head in the world, for the floating labels to face
static int lblBtn[BTN_COUNT], lblEnc[ENC_COUNT], lblSlot, lblShelf, lblShelfHint, lblEmpty;
static int lblMallet[8], lblFloatRack, lblDescRack, lblFloatBalls, lblDescBalls, lblFloatWalk, lblDescWalk, lblSettings;
static int label_add_sc(const char *s, uint32_t hex, int force);
static int label_add(const char *s, uint32_t hex) { return label_add_sc(s, hex, 0); }
static void label_draw(int i, const char *s, uint32_t hex, int force);
static int label_add_sc(const char *s, uint32_t hex, int force) {
	int i = nlabels++;
	label_draw(i, s, hex, force);
	return i;
}
static void label_draw(int i, const char *s, uint32_t hex, int force) {
	Canvas c = { atlasPx, ATLAS_W, ATLAS_H };
	int cx = (i % 4) * CELL_W, cy = (i / 4) * CELL_H;
	for (int y = 0; y < CELL_H; y++) memset(&atlasPx[(cy + y) * ATLAS_W + cx], 0, CELL_W * 4);
	Canvas cell = c; (void)cell;
	// draw into the atlas at the cell's place (centred), scale 2: 16 x 32 px a character
	int w = cv_text_w(s, 2), sc = 2;
	if (w > CELL_W - 8 || force == 1) sc = 1;
	cv_text(&c, s, cx + CELL_W / 2, cy + (sc == 2 ? 4 : 12), sc, rgb(hex), 1);
}
// ---------------------------------------------------------------- what the controls do on the firmware loaded
// For each firmware (by its library): where its screen shows the four knobs' names and values (x, y, w, h of KNOB 1,
// the next a step to the right; w 0: it shows none), so the knobs' tags show that part of the live screen, whatever
// page it's on; and what its buttons and the other knobs do, from its own panel diagram (NULL: the FM-1's own words).
// Buttons: FX SCL ENV LFO EDIT GLO HOME SAVE ARP SEQ PLAY REC OCT- OCT+; knobs: PRESETS ALGO SELECT K1-4 MASTER.
typedef struct { const char *lib; int16_t kx, ky, kw, kh, kstep; const char *btn[BTN_COUNT]; const char *enc[ENC_COUNT]; } FwLabels;
#define FELUCCA_CARDS 3, 28, 57, 44, 59
static const FwLabels FW_LABELS[] = {
	{ "libcart_felucca.so", FELUCCA_CARDS }, { "libcart_glitchbox.so", FELUCCA_CARDS }, { "libcart_meow1.so", FELUCCA_CARDS },
	{ "libcart_minitone.so", FELUCCA_CARDS }, { "libcart_waveloop.so", FELUCCA_CARDS }, { "libcart_pelucco.so", FELUCCA_CARDS },
	{ "libcart_tuna.so", FELUCCA_CARDS }, { "libcart_yanfei.so", FELUCCA_CARDS }, { "libcart_patricktronics.so", FELUCCA_CARDS },
	{ "libcart_cesari.so", FELUCCA_CARDS }, { "libcart_simorgh.so", FELUCCA_CARDS }, { "libcart_ghoulbox.so", FELUCCA_CARDS },
	{ "libcart_fadedsignal.so", 0, 112, 60, 88, 60 }, { "libcart_sloop.so", 0, 182, 60, 58, 60 },
	{ "libcart_hortator.so", 0, 15, 60, 40, 60 }, { "libcart_skiff.so", 0, 28, 60, 46, 60 },
	{ "libcart_coralflower.so", 0, 200, 60, 40, 60 }, { "libcart_x0x.so", 0, 172, 60, 64, 60 },
	{ "libcart_amb.so", 0, 186, 60, 54, 60 }, { "libcart_loom.so", 0, 160, 60, 50, 60 },
	{ "libcart_obervave.so", 0, 62, 60, 80, 60 }, { "libcart_fomni.so", 2, 178, 59, 60, 59 },
	{ "libcart_niagara.so", 0, 160, 60, 60, 60 }, { "libcart_bytemania.so", 2, 170, 60, 44, 60 },
	{ "libcart_sid1.so", 0, 150, 60, 74, 60 }, { "libcart_witchbox.so", 0, 200, 60, 40, 60 },
	{ "libcart_mnm1.so", 0, 80, 60, 48, 60 }, { "libcart_golana.so", 2, 148, 59, 70, 59 },
	{ "libcart_jiant.so", 0, 45, 60, 38, 60 },
	{ "libcart_tribe.so", 0, 170, 60, 70, 60,
	  { "EFFECTS", "ENGINE, MIX", "ENVELOPE", "LFO", "SOUND", "GLOBAL", "CLIPS", "SAVE", "KEYS, ARP", "STEPS (HOLD: CONFIG)",
	    "PLAY / STOP", "RECORD", "PAGE / OCTAVE -", "PAGE / OCTAVE +" },
	  { "SET IN GLO", "SET IN GLO", "SET IN GLO", NULL, NULL, NULL, NULL, "SET IN GLO" } },
	{ "libcart_dub1.so", 0, 180, 60, 60, 60,
	  { "DUB", "DESK (HOLD: LOCK)", "CHORD", "BASS", "CHORDS (HOLD: NEXT)", "SETUP (HOLD: SAVE)", "FORM", "NOISE", "PINGS",
	    "DRUMS", "PLAY / REST", "DUB HOLD (HOLD: GRID)", "LEVEL -5 (BOTH: MUTE)", "LEVEL +5 (BOTH: MUTE)" },
	  { "PIECE", "VOICE / SCREEN", "DJ FILTER", NULL, NULL, NULL, NULL, "VOLUME" } },
	{ "libcart_lcd4.so", 0, 186, 60, 54, 60,
	  { "FX (HOLD: EFFECTS)", "MIXER", "TRACK (HOLD: ACCENT)", "SOUND", "HOLD: CLEAR", "SETUP", "PATTERNS (HOLD: CHAIN)",
	    "SAVE", "CHORDS (HOLD: CHAIN)", "STEPS", "PLAY / STOP", "WRITE", "OCTAVE (DRUMS: PART)", "OCTAVE (DRUMS: PART)" },
	  { "SOUND (DRUMS: KIT)", "TRACK 1-4", "PAGE", NULL, NULL, NULL, NULL, "VOLUME" } },
	{ "libcart_crt4.so", 0, 184, 60, 56, 60,
	  { "FX (HOLD: EFFECTS)", "MIXER", "TRACK (HOLD: ACCENT)", "SOUND", "HOLD: CLEAR", "SETUP", "PATTERNS (HOLD: CHAIN)",
	    "SAVE", "CHORDS (HOLD: CHAIN)", "STEPS", "PLAY / STOP", "WRITE", "OCTAVE (DRUMS: PART)", "OCTAVE (DRUMS: PART)" },
	  { "SOUND (DRUMS: KIT)", "TRACK 1-4", "PAGE", NULL, NULL, NULL, NULL, "VOLUME" } },
	{ "libcart_fm18p.so", 5, 139, 56, 84, 58,
	  { "VCA + CHORUS", "DCO + MIXER", "FILTER + ENVS", "LFO + CONTROL", "LAST PAGE", "SETTINGS", "PLAY SCREEN",
	    "SAVE", NULL, "SEQUENCER", "PLAY / STOP", "RECORD", "OCTAVE DOWN", "OCTAVE UP" },
	  { "PATCH", "SECTION", "PAGE", NULL, NULL, NULL, NULL, "VOLUME" } },
};
static const FwLabels *fw_labels(const Firmware *f) {
	if (!f || !f->art) return NULL;
	for (size_t i = 0; i < sizeof FW_LABELS / sizeof FW_LABELS[0]; i++) if (!strcmp(FW_LABELS[i].lib, f->art)) return &FW_LABELS[i];
	return NULL;
}
static const char *curBtnDesc[BTN_COUNT], *curEncDesc[ENC_COUNT];
static const Firmware *labelsFor = (const Firmware *)1;   // (whose words the tags show now: none drawn yet)
static void relabel(void) {   // the tags' second lines, for the firmware in the dock
	if (W.fw == labelsFor) return;
	labelsFor = W.fw;
	const FwLabels *L = fw_labels(W.fw);
	for (int b = 0; b < BTN_COUNT; b++) {
		curBtnDesc[b] = L && L->btn[b] ? L->btn[b] : BTN_DESC[b];
		label_draw(lblDescBtn[b], curBtnDesc[b], 0xa9bcc0, 1);
	}
	for (int e = 0; e < ENC_COUNT; e++) {
		curEncDesc[e] = L && L->enc[e] ? L->enc[e] : ENC_DESC[e];
		label_draw(lblDescEnc[e], curEncDesc[e], 0xa9bcc0, 1);
	}
	gfx_tex_update(W.atlasTex, ATLAS_W, ATLAS_H, atlasPx);
	gfx_tex_mipmap(W.atlasTex);
}
static void label_uv(int i, float uv[4]) {
	float x = (float)(i % 4) * CELL_W, y = (float)(i / 4) * CELL_H;
	uv[0] = x / ATLAS_W; uv[1] = y / ATLAS_H; uv[2] = (x + CELL_W) / ATLAS_W; uv[3] = (y + CELL_H) / ATLAS_H;
}
// a label lying flat on the panel (device space), h tall
static void draw_label_flat(int i, V3 p, float h, Col c) {
	float uv[4]; label_uv(i, uv);
	M4 m = mtrs(dev(p), dq(qaxis(v3(1, 0, 0), -(float)M_PI / 2)), v3(h * CELL_W / CELL_H, h, 1));
	gfx_draw(MESH_QUAD, m, c, W.atlasTex, uv, 1.0f);
}
static void draw_label_at(int i, V3 p, Q4 q, float h, Col c) {
	float uv[4]; label_uv(i, uv);
	gfx_draw(MESH_QUAD, mtrs(p, q, v3(h * CELL_W / CELL_H, h, 1)), c, W.atlasTex, uv, 1.0f);
}

// ---------------------------------------------------------------- generated pictures
// the box art (tools/cart_art/make_art.py): each firmware's logo, or its own screen
__asm__(".section .rodata\n.balign 16\n.global g_cart_art\ng_cart_art:\n.incbin \"cart_art.bin\"\n.previous\n");
extern const uint8_t g_cart_art[];
static const uint8_t *cart_art(const char *lib, int *w, int *h) {
	if (!lib || memcmp(g_cart_art, "CART", 4)) return NULL;
	uint32_t n; memcpy(&n, g_cart_art + 4, 4);
	const uint8_t *p = g_cart_art + 8;
	for (uint32_t i = 0; i < n; i++) {
		uint16_t aw, ah; memcpy(&aw, p + 32, 2); memcpy(&ah, p + 34, 2);
		if (!strncmp((const char *)p, lib, 32)) { *w = aw; *h = ah; return p + 36; }
		p += 36 + (size_t)aw * ah * 2;
	}
	return NULL;
}
static unsigned make_cart_label(const Firmware *f, unsigned into) {
	enum { LW = 220, LH = 240 };
	static uint32_t px[LW * LH];
	Canvas c = { px, LW, LH };
	int aw, ah;
	const uint8_t *art = cart_art(f->art, &aw, &ah);
	if (art && aw == LW && ah <= 184 - 22) {   // its own picture under a thin FM-1 band, its name below
		cv_clear(&c, rgb(f->shell));
		cv_rect(&c, 0, 0, LW, 22, rgb(f->accent));
		cv_text(&c, "FM-1", 8, 3, 1, rgb(0x0a1319), 0);
		cv_text(&c, "FIRMWARE", LW - 8, 3, 1, rgb(0x0a1319), 2);
		for (int y = 0; y < ah; y++)
			for (int x = 0; x < aw; x++) {
				const uint8_t *q = art + ((size_t)y * aw + x) * 2;
				uint16_t v = (uint16_t)(q[0] | q[1] << 8);
				uint32_t r = v >> 11 & 31, g = v >> 5 & 63, b = v & 31;
				px[(22 + y) * LW + x] = 0xff000000u | (b << 3 | b >> 2) << 16 | (g << 2 | g >> 4) << 8 | (r << 3 | r >> 2);
			}
		cv_text(&c, f->name, LW / 2, 190, cv_text_w(f->name, 2) <= LW - 8 ? 2 : 1, rgb(0xe9dfc6), 1);
		cv_text(&c, f->tagline, LW / 2, 222, 1, rgb(0x8fa3a8), 1);
		if (into) { gfx_tex_update(into, LW, LH, px); return into; }
		return gfx_tex_create(LW, LH, px, false);
	}
	cv_clear(&c, rgb(0xe9dfc6));
	cv_rect(&c, 0, 0, LW, 64, rgb(f->accent));
	for (int i = 0; i < 5; i++) cv_rect(&c, 0, 70 + i * 7, LW, 3, rgb(f->accent));
	// a small sun and hexagon, as on the boot screen
	cv_disc(&c, LW / 2.0f, 150, 34, rgb(f->accent));
	for (int y = 150; y < 186; y += 6) cv_rect(&c, LW / 2 - 40, y, 80, 3, rgb(0xe9dfc6));
	cv_rect(&c, 0, 184, LW, 56, rgb(f->shell));
	cv_text(&c, "FM-1", 10, 8, 2, rgb(0x0a1319), 0);
	cv_text(&c, "FIRMWARE", LW - 10, 14, 1, rgb(0x0a1319), 2);
	cv_text(&c, f->name, LW / 2, 190, cv_text_w(f->name, 2) <= LW - 8 ? 2 : 1, rgb(0xe9dfc6), 1);
	cv_text(&c, f->tagline, LW / 2, 222, 1, rgb(0x8fa3a8), 1);
	if (into) { gfx_tex_update(into, LW, LH, px); return into; }
	return gfx_tex_create(LW, LH, px, false);
}
// the cartridge's back: who made it and its licence ('|' starts a new line)
static unsigned make_cart_back(const Firmware *f, unsigned into) {
	enum { LW = 220, LH = 240 };
	static uint32_t px[LW * LH];
	Canvas c = { px, LW, LH };
	cv_clear(&c, rgb(0xd8cdb2));
	cv_rect(&c, 0, 0, LW, 40, rgb(f->shell));
	cv_text(&c, f->name, LW / 2, 4, cv_text_w(f->name, 2) <= LW - 8 ? 2 : 1, rgb(0xe9dfc6), 1);
	const char *s = f->credit ? f->credit : "";
	int y = 62;
	while (*s && y < LH - 20) {
		char line[40]; int n = 0;
		while (*s && *s != '|' && n < 26) line[n++] = *s++;
		line[n] = 0;
		if (*s == '|') s++;
		cv_text(&c, line, LW / 2, y, 1, rgb(0x2b2f4a), 1);
		y += 20;
	}
	cv_rect(&c, 0, LH - 30, LW, 30, rgb(f->accent));
	cv_text(&c, "INSERT INTO THE DOCK", LW / 2, LH - 23, 1, rgb(0x0a1319), 1);
	if (into) { gfx_tex_update(into, LW, LH, px); return into; }
	return gfx_tex_create(LW, LH, px, false);
}
static unsigned make_logo(void) {
	enum { LW = 256, LH = 64 };
	static uint32_t px[LW * LH];
	Canvas c = { px, LW, LH };
	cv_clear(&c, 0);
	cv_text(&c, "FM-1", 4, 0, 4, rgb(0xe9dfc6), 0);
	cv_text(&c, "GIANT", 156, 6, 2, rgb(0xf08a5d), 0);
	cv_text(&c, "SYNTHESIZER", 156, 38, 1, rgb(0x8fa3a8), 0);
	return gfx_tex_create(LW, LH, px, false);
}

// ---------------------------------------------------------------- firmware in and out
static void fw_insert(int cartIdx) {
	const Firmware *f = g_firmwares[W.carts[cartIdx].fw];
	f->boot(W.dataDir);
	pthread_mutex_lock(&W.audioLock);
	W.fw = f; W.insertedCart = cartIdx;
	pthread_mutex_unlock(&W.audioLock);
	hub_set_docked(W.carts[cartIdx].fw);
}
static void fw_eject(void) {
	const Firmware *f = W.fw;
	if (!f) return;
	pthread_mutex_lock(&W.audioLock);
	W.fw = NULL; W.insertedCart = -1;
	pthread_mutex_unlock(&W.audioLock);
	f->halt();
	memset(&W.lights, 0, sizeof W.lights);
	hub_set_docked(-1);
}

void world_init(const char *dataDir) {
    cart_filter_init();
    set_fm_size(0);
	memset(&W, 0, sizeof W);
	for (int i = 0; i < NBALLS; i++) { W.balls[i].state = BALL_BOWL; W.balls[i].hand = -1; }
	for (int i = 0; i < NWALKERS; i++) { W.walkers[i].state = WK_TRAY; W.walkers[i].hand = -1; W.walkers[i].dir = 1; }
	for (int h = 0; h < 2; h++) W.hoverDial[h] = W.grabDial[h] = -1;
	set_defaults();
	snprintf(W.dataDir, sizeof W.dataDir, "%s", dataDir ? dataDir : ".");
	pthread_mutex_init(&W.audioLock, NULL);
	DQ = qaxis(v3(1, 0, 0), TILT);
	W.insertedCart = -1;
	W.master = 0.75f;
	for (int h = 0; h < 2; h++) W.hoverEnc[h] = W.grabEnc[h] = W.rayEnc[h] = -1;
	// the hub screen: to the left, clear of the cartridge dock, turned to face where you stand
	shelfPos = v3(-2.00f, 0.0f, -0.05f);
	shelfRot = qaxis(v3(0, 1, 0), atan2f(1.85f, 0.28f));
	hub_init(W.dataDir);   // (before the cartridges: the hub's own takes the firmware it held last)
	// cartridges: one for each firmware (the last the hub's own), in the screen's store until asked for
	W.ncart = g_firmware_count < SHELF_SLOTS ? g_firmware_count : SHELF_SLOTS;
	for (int i = 0; i < W.ncart; i++) {
		Cart *c = &W.carts[i];
		c->fw = i; c->slot = i; c->state = CART_SHELF; c->hand = -1;
		c->pos = hub_port(); c->rot = shelfRot;
		c->labelTex = make_cart_label(g_firmwares[i], 0);
		c->backTex = make_cart_back(g_firmwares[i], 0);
	}
	// labels
	memset(atlasPx, 0, sizeof atlasPx);
	for (int b = 0; b < BTN_COUNT; b++) lblBtn[b] = label_add(BTN_NAME[b], 0xe9dfc6);
	for (int e = 0; e < ENC_COUNT; e++) lblEnc[e] = label_add(ENC_NAME[e], 0x2a2c30);
	lblSlot = label_add("FIRMWARE", 0xf08a5d);
	lblShelf = label_add("FIRMWARE", 0xe9dfc6);
	lblShelfHint = label_add("GRIP TO TAKE ONE", 0x8fa3a8);
	lblEmpty = label_add("EMPTY", 0x22343f);
	// the floating tags over the controls: the panel's name, then what it's for
	for (int b = 0; b < BTN_COUNT; b++) { lblFloatBtn[b] = label_add(BTN_NAME[b], 0xf4ecd8); lblDescBtn[b] = label_add_sc(BTN_DESC[b], 0xa9bcc0, 1); }
	for (int e = 0; e < ENC_COUNT; e++) {
		lblFloatEnc[e] = label_add(ENC_SHORT[e], 0xf4ecd8); lblDescEnc[e] = label_add_sc(ENC_DESC[e], 0xa9bcc0, 1);
	}
	lblFloatDock = label_add("FIRMWARE", 0xf4ecd8); lblDescDock = label_add_sc("PICK ONE ON THE HUB SCREEN", 0xa9bcc0, 1);
	for (int i = 0; i < NMALLETS; i++) lblMallet[i] = label_add(MALLETS[i].name, 0xe9dfc6);
	lblFloatWalk = label_add("WALKERS", 0xf4ecd8); lblDescWalk = label_add_sc("TWIST TO WIND, SET ON KEYS", 0xa9bcc0, 1);
	lblSettings = label_add("SETTINGS", 0x0a1319);
	lblFloatBalls = label_add("BALLS", 0xf4ecd8); lblDescBalls = label_add_sc("DROP ONE ON THE KEYS", 0xa9bcc0, 1);
	lblFloatRack = label_add("CHORD MALLETS", 0xf4ecd8); lblDescRack = label_add_sc("GRIP ONE TO TAKE IT", 0xa9bcc0, 1);
	W.atlasTex = gfx_tex_create(ATLAS_W, ATLAS_H, atlasPx, false);
	W.screenTex = gfx_tex_create(SCREEN_W, SCREEN_H, W.screenPx, true);
	room_init();
	W.logoTex = make_logo();
	robot_load();
	pc_init();
	pb_init();
	LOGI("labels: %d of %d", nlabels, (ATLAS_W / CELL_W) * (ATLAS_H / CELL_H));
}

// Calibrate once per toggle. A fixed offset keeps head and hands in the same space.
static void toggle_height(float eyeY) {
    if(!isfinite(eyeY) || eyeY < .45f || eyeY > 2.5f) return;
    W.raised = !W.raised;
    W.heightStart = W.rigPos.y;
    W.heightTarget = W.raised ? fmaxf(.30f,1.62f-eyeY) : 0;
    W.heightTime = 0;
}
void world_height(float dt, float eyeY, bool pressed) {
    if(pressed && !W.heightPressed) toggle_height(eyeY);
    W.heightPressed = pressed;
    W.heightTime = fminf(1,W.heightTime+fminf(.05f,fmaxf(dt,0))/.55f);
    float u = W.heightTime;
    W.rigPos.y = u>=1 ? W.heightTarget :
        W.heightStart+(W.heightTarget-W.heightStart)*u*u*(3-2*u);
}

void world_rig(V3 *pos, Q4 *rot) { *pos = W.rigPos; *rot = qaxis(v3(0, 1, 0), W.rigYaw); }

static float yaw_of(Q4 q) { V3 f = qrot(q, v3(0, 0, -1)); return atan2f(-f.x, -f.z); }
static void recentre(V3 headStage, Q4 headRotStage) {
	// stand 0.30 m in front of the FM-1's front edge, facing it
	W.rigYaw = -yaw_of(headRotStage);
	V3 target = v3(0.0f, 0.0f, DEV.z + BODY_D / 2 + 0.30f);
	V3 h = qrot(qaxis(v3(0, 1, 0), W.rigYaw), headStage);
	W.rigPos = v3(target.x - h.x, W.rigPos.y, target.z - h.z);
	W.centred = true;
}

// ---------------------------------------------------------------- the hands on the controls
static bool gLogVel;   // (the preview: log strikes and lying mallets)
static void buzz(Haptic *h, float amp, float sec) { if (amp > h->amp) { h->amp = amp; h->sec = sec; } }

static void press_keys(int hand, float dt, Haptic *hap) {   // every head of the hand's mallet
	float radius = W.empty[hand] ? .009f : TIP_R;
	int nh = W.empty[hand] ? 1 : MALLETS[W.mallet[hand]].n;   // (a real hand, empty: its fingertip)
	int hitHead[FM1_KEYS];
	static bool onKeys[2][MAX_HEADS];   // each head on the keys last frame: then rolled or slid onto the next key, it plays it (a glissando)
	bool onNow[MAX_HEADS] = { 0 };
	for (int k = 0; k < FM1_KEYS; k++) hitHead[k] = -1;
	for (int i = 0; i < nh; i++) {
		V3 t = to_dev(W.head[hand][i]);
		for (int k = 0; k < FM1_KEYS; k++) {
			float x0, x1, z0, z1, top; key_rect(k, &x0, &x1, &z0, &z1, &top);
			if (t.x < x0 - .012f*fmSize || t.x > x1 + .012f*fmSize || t.z < z0 - .012f*fmSize || t.z > z1 + .012f*fmSize) continue;
			if (t.y - radius > top + ((W.keyBy[k] & (1 << hand)) ? 0.009f : 0.003f)) continue;
			if (t.y + radius < top - 0.08f) continue;
			if (hitHead[k] < 0) hitHead[k] = i;
			onNow[i] = true;
			break;
		}
	}
	float strongest = 0;
	for (int k = 0; k < FM1_KEYS; k++) {
		uint8_t bit = (uint8_t)(1 << hand);
		bool was = W.keyBy[k] & bit;
		if (hitHead[k] >= 0 && !was) {
			V3 t = to_dev(W.head[hand][hitHead[k]]), p = to_dev(W.prevHead[hand][hitHead[k]]);
			float x0, x1, z0, z1, top; key_rect(k, &x0, &x1, &z0, &z1, &top);
			bool glide = p.y - radius < top - 0.002f;   // (not from above: rolled along the keys from the one before)
			if (glide && !onKeys[hand][hitHead[k]]) continue;   // else it has to come down onto the key from above
			V3 rt = to_dev(W.rawHead[hand][hitHead[k]]), rp = to_dev(W.prevRawHead[hand][hitHead[k]]);
			float idt = 1 / (dt > 0.001f ? dt : 0.001f);
			float speed = (rp.y - rt.y) * idt;   // (the hand's swing, not where the key stopped it)
			int vel = (int)clampf(18 + speed * 55, 1, 127);
			if (glide) vel = (int)clampf(34 + hypotf(rt.x - rp.x, rt.z - rp.z) * idt * 30, 20, 115);   // (as hard as the sweep is fast)
			W.keyVel[k] = (uint8_t)vel;
			W.impact[k] = vel / 127.0f;
			if (gLogVel) LOGI("strike: key %d vel %d (hand %d, dt %.3f)", k, vel, hand, dt);
			bool first = W.keyBy[k] == 0;
			W.keyBy[k] |= bit;
			if (first && W.fw) W.fw->key(k, true, vel);
			if (vel > strongest) strongest = (float)vel;
		} else if (hitHead[k] < 0 && was) {
			W.keyBy[k] &= (uint8_t)~bit;
			if (!W.keyBy[k] && W.fw) W.fw->key(k, false, 0);
		}
	}
	for (int i = 0; i < MAX_HEADS; i++) onKeys[hand][i] = i < nh && onNow[i];
	if (strongest > 0) buzz(hap, fminf(1, 0.13f + 0.76f * strongest / 127.0f + 0.04f * (nh - 1)), 0.012f + 0.022f * strongest / 127.0f);
}
// what a mallet head rests on at (x, z), device space: a key pressed all the way, a button pressed, a knob's top, the
// body; off the FM-1, nothing (-1e9)
static float floor_at(float x, float z) {
	if (fabsf(x) > BODY_W / 2 || fabsf(z) > BODY_D / 2) return -1e9f;
	for (int k = 0; k < FM1_KEYS; k++) {
		float x0, x1, z0, z1, top; key_rect(k, &x0, &x1, &z0, &z1, &top);
		if (x >= x0 && x <= x1 && z >= z0 && z <= z1) return top - KEY_TRAVEL;
	}
	float f = 0;
	for (int b = 0; b < BTN_COUNT; b++) {
		float bx, bz, bw, bd; btn_rect(b, &bx, &bz, &bw, &bd);
		if (fabsf(x - bx) < bw / 2 && fabsf(z - bz) < bd / 2) f = fmaxf(f, BTN_TOP - 0.016f);
	}
	for (int e = 0; e < ENC_COUNT; e++) {
		float dx = x - ENC_POS[e].x, dz = z - ENC_POS[e].z;
		if (dx * dx + dz * dz < ENC_POS[e].r * ENC_POS[e].r) f = fmaxf(f, 0.08f);
	}
	return f;
}
// the keys under a mallet's heads (tip and turn in device space)
static uint32_t keys_under(int kind, V3 tip, Q4 q) {
	uint32_t m = 0;
	for (int i = 0; i < MALLETS[kind].n; i++) {
		V3 t = vadd(tip, qrot(q, v3(head_x(kind, i), 0, 0)));
		for (int k = 0; k < FM1_KEYS; k++) {
			float x0, x1, z0, z1, top; key_rect(k, &x0, &x1, &z0, &z1, &top);
			if (t.x >= x0 - 0.012f && t.x <= x1 + 0.012f && t.z >= z0 - 0.012f && t.z <= z1 + 0.012f) { m |= 1u << k; break; }
		}
	}
	return m;
}
// the mallets left lying on the keys hold them down: keyBy's DROP_KEYBIT follows them (a held key sounds once)
static void drops_sync(void) {
	uint32_t want = 0;
	for (int i = 0; i < W.ndrop; i++) want |= W.drops[i].keys;
	for (int k = 0; k < FM1_KEYS; k++) {
		bool has = W.keyBy[k] & DROP_KEYBIT, w = (want >> k) & 1;
		if (w && !has) {
			bool first = W.keyBy[k] == 0 || W.keyBy[k] == BALL_KEYBIT;
			W.keyBy[k] |= DROP_KEYBIT;
			if (first && W.fw) W.fw->key(k, true, W.keyVel[k] ? W.keyVel[k] : 90);
		} else if (!w && has) {
			W.keyBy[k] &= (uint8_t)~DROP_KEYBIT;
			if (!W.keyBy[k] && W.fw) W.fw->key(k, false, 0);
		}
	}
}
static void hand_keys_up(int h) {
	for (int k = 0; k < FM1_KEYS; k++) if (W.keyBy[k] & (1 << h)) { W.keyBy[k] &= (uint8_t)~(1 << h); if (!W.keyBy[k] && W.fw) W.fw->key(k, false, 0); }
}
static bool hand_on_keys(int h) { for (int k = 0; k < FM1_KEYS; k++) if (W.keyBy[k] & (1 << h)) return true; return false; }
// let go of the mallet resting on the keys: it lies down where it is, its heads on the keys, holding them
static bool drop_mallet(int h) {
	if (W.empty[h] || !hand_on_keys(h) || W.ndrop >= MAX_DROPS) return false;
	Drop *d = &W.drops[W.ndrop++];
	d->kind = W.mallet[h];
	d->tip0 = to_dev(W.tip[h]); d->q0 = qmul(qconj(DQ), W.hands[h].aimRot);
	V3 f = qrot(d->q0, v3(0, 0, -1));
	d->q1 = qaxis(v3(0, 1, 0), f.x * f.x + f.z * f.z > 1e-4f ? atan2f(-f.x, -f.z) : 0);   // flat, the crossbar level
	float y = -1e9f;
	for (int i = 0; i < MALLETS[d->kind].n; i++) {
		V3 hp = vadd(d->tip0, qrot(d->q1, v3(head_x(d->kind, i), 0, 0)));
		y = fmaxf(y, floor_at(hp.x, hp.z) + TIP_R);
	}
	d->tip1 = v3(d->tip0.x, y > -1e8f ? y : d->tip0.y, d->tip0.z);
	d->t = 0;
	d->keys = keys_under(d->kind, d->tip1, d->q1);
	if (gLogVel) LOGI("drop: mallet %d on keys %07x", d->kind, d->keys);
	drops_sync();   // (its keys are down already: no new note)
	hand_keys_up(h);
	W.empty[h] = true;
	for (int i = 0; i < MAX_HEADS; i++) W.head[h][i] = v3(0, 0, 0);
	return true;
}
static void drop_pose(const Drop *d, V3 *tip, Q4 *q) {
	float s = d->t * d->t * (3 - 2 * d->t);
	*tip = vlerp(d->tip0, d->tip1, s); *q = qslerp(d->q0, d->q1, s);
}
// a lying mallet whose shaft is within reach of the hand's grip, or -1
static int drop_near(V3 gripW) {
	int best = -1; float bd = 0.07f;
	for (int i = 0; i < W.ndrop; i++) {
		V3 tip; Q4 q; drop_pose(&W.drops[i], &tip, &q);
		V3 a = dev(tip), b = dev(vadd(tip, qrot(q, v3(0, 0, MALLET_LEN)))), ab = vsub(b, a);
		float t = clampf(vdot(vsub(gripW, a), ab) / vdot(ab, ab), 0, 1);
		float dd = vlen(vsub(gripW, vadd(a, vmul(ab, t))));
		if (dd < bd) { bd = dd; best = i; }
	}
	return best;
}
static void take_drop(int h, int i) {
	if (gLogVel) LOGI("take: hand %d takes the mallet lying on keys %07x", h, W.drops[i].keys);
	hand_keys_up(h);
	W.mallet[h] = W.drops[i].kind; W.empty[h] = false;
	W.drops[i] = W.drops[--W.ndrop];
	drops_sync();
	for (int j = 0; j < MAX_HEADS; j++) W.head[h][j] = v3(0, 0, 0);
}
static void drops_clear(void) { W.ndrop = 0; drops_sync(); }
// a rack mallet within reach of the hand's grip, or -1
static int rack_near(V3 grip) {
	int best = -1; float bd = 0.16f * 0.16f;
	for (int i = 0; i < NMALLETS; i++) {
		V3 d = vsub(grip, vadd(rack_slot(i), v3(0, 0.05f, 0)));
		float dd = vdot(d, d);
		if (dd < bd) { bd = dd; best = i; }
	}
	return best;
}
static void press_buttons(int hand, V3 tipW, V3 prevW, Haptic *hap) {
	V3 t = to_dev(tipW), p = to_dev(prevW);
	uint8_t bit = (uint8_t)(1 << hand);
	for (int b = 0; b < BTN_COUNT; b++) {
		float x, z, w, d; btn_rect(b, &x, &z, &w, &d);
		bool in = fabsf(t.x - x) < w / 2 + .012f*fmSize && fabsf(t.z - z) < d / 2 + .012f*fmSize && t.y - TIP_R < BTN_TOP && t.y + TIP_R > BTN_TOP - 0.08f;
		bool was = W.btnBy[b] & bit;
		if (in && !was) {
			if (p.y - TIP_R < BTN_TOP - 0.002f) continue;
			bool first = W.btnBy[b] == 0;
			W.btnBy[b] |= bit;
			if (first && W.fw) W.fw->button(b, true);
			buzz(hap, 0.5f, 0.025f);
		} else if (!in && was) {
			W.btnBy[b] &= (uint8_t)~bit;
			if (!W.btnBy[b] && W.fw) W.fw->button(b, false);
		}
	}
}
// Quest rotational gestures are reversed independently of vertical drag and locomotion.
#if defined(__ANDROID__) && !defined(PREVIEW) && !defined(GFM_PHONE)
#define DIAL_SIGN (-1)
#else
#define DIAL_SIGN 1
#endif
static void turn(int e, int d, Haptic *hap) {
	W.encAngle[e] -= d * (float)M_PI / 10;   // 18 degrees a detent, clockwise seen from above
	if (e == ENC_MASTER && !(W.fw && W.fw->ownsMaster)) {
		W.master = clampf(W.master + d * 0.05f, 0, 1);
		W.masterShow = 1.2f;
	}
	if (W.fw) W.fw->encoder(e, d);
	buzz(hap, 0.18f, 0.012f);
}
// which knob the hand is near (its grip point or the mallet's head), or -1
// Shared direct touch point, separate from the tracked palm and the mallet.
static V3 finger(const HandIn *h) {
	if (h->tracked) return vlerp(h->joint[10],h->joint[5],.5f*h->trigger);
	return vadd(h->gripPos,qrot(h->aimRot,v3(h==&W.hands[0]?.024f:-.024f,-.013f,-.088f)));
}
static int near_enc(const HandIn *h, V3 tipW) {
	int best = -1; float bd = 1e9f;
	V3 pts[2] = { to_dev(finger(h)), to_dev(tipW) };
	for (int e = 0; e < ENC_COUNT; e++) {
		V3 c = v3(ENC_POS[e].x, 0.05f, ENC_POS[e].z);
		float r = ENC_POS[e].r + 0.06f*fmSize;
		for (int i = 0; i < 2; i++) {
			V3 d = vsub(pts[i], c);
			float horiz = sqrtf(d.x * d.x + d.z * d.z);
			if (horiz < r && d.y > -0.06f && d.y < 0.14f && horiz + fabsf(d.y) * 0.4f + i*.045f < bd) { bd = horiz + fabsf(d.y) * 0.4f + i*.045f; best = e; }
		}
	}
	return best;
}
// the knob the controller points at, from afar (so the back row needs no leaning), or -1
static int ray_enc(const HandIn *h) {
	V3 o = to_dev(h->aimPos), d = qrot(qconj(DQ), qrot(h->aimRot, v3(0, 0, -1)));
	if (d.y > -0.08f) return -1;
	float t = (0.085f - o.y) / d.y;
	if (t < 0.05f || t > 3.0f) return -1;
	V3 p = vadd(o, vmul(d, t));
	int best = -1; float bd = 1e9f;
	for (int e = 0; e < ENC_COUNT; e++) {
		float dx = p.x - ENC_POS[e].x, dz = p.z - ENC_POS[e].z, dd = sqrtf(dx * dx + dz * dz);
		if (dd < ENC_POS[e].r + TIP_R && dd < bd) { bd = dd; best = e; }
	}
	return best;
}

// ---------------------------------------------------------------- cartridges
static V3 slot_pos(void) { return dev(v3(SLOT.x, CART_H / 2 - CART_SINK, SLOT.z)); }
static int cart_near(V3 p) {
	int best = -1; float bd = 1e9f;
	for (int i = 0; i < W.ncart; i++) {
		Cart *c = &W.carts[i];
		if (c->state != CART_INSERTED && c->state != CART_WAIT) continue;
		V3 l = qrot(qconj(c->rot), vsub(p, c->pos));
		float ex = fmaxf(0, fabsf(l.x) - CART_W / 2), ey = fmaxf(0, fabsf(l.y) - CART_H / 2), ez = fmaxf(0, fabsf(l.z) - CART_D / 2);
		float d = sqrtf(ex * ex + ey * ey + ez * ez);
		if (d < 0.12f && d < bd) { bd = d; best = i; }
	}
	return best;
}
static void cart_fly(Cart *c, bool toSlot) {
	c->state = CART_FLYING; c->fromP = c->pos; c->fromR = c->rot; c->t = 0; c->toSlot = toSlot; c->hand = -1;
}
static void carts_update(float dt) {
	for (int i = 0; i < W.ncart; i++) {
		Cart *c = &W.carts[i];
		if (c->state == CART_HELD) {
			const HandIn *h = &W.hands[c->hand];
			Q4 tq = qmul(h->gripRot, c->offR);
			V3 tp = vadd(h->gripPos, qrot(h->gripRot, c->offP));
			if (c->pull > 0) {   // pulled in by the laser: it flies to the hand
				c->pull -= dt / 0.32f;
				float u = c->pull > 0 ? 1 - c->pull : 1, e = 1 - (1 - u) * (1 - u) * (1 - u);
				c->pos = vlerp(c->fromP, tp, e);
				c->rot = qslerp(c->fromR, tq, e);
			} else { c->rot = tq; c->pos = tp; }
		} else if (c->state == CART_FLYING) {
			c->t += dt / (c->toSlot ? .42f : .55f);
			V3 tp; Q4 tq;
			if (c->toSlot) { tp = slot_pos(); tq = DQ; }
			else { tp = vsub(tube_recv(), v3(0, CART_H / 2 + 0.06f, 0)); tq = qident(); }   // back: up under the tube's mouth
			float e = c->t >= 1 ? 1 : c->t*c->t*(3-2*c->t);
			c->pos = vlerp(c->fromP, tp, e);
			c->rot = qslerp(c->fromR, tq, e);
			if (c->t >= 1) {
				c->pos = tp; c->rot = tq;
				if (c->toSlot) { c->state = CART_INSERTED; fw_insert(i); }
				else c->state = CART_WAIT;
			}
		} else if (c->state == CART_WAIT) {   // hanging under the mouth, the tube's draw holding it
			c->pos = vsub(tube_recv(), v3(0, CART_H / 2 + 0.06f - 0.01f * sinf(W.clock * 5.0f), 0));
			c->rot = qaxis(v3(0, 1, 0), 0.15f * sinf(W.clock * 1.3f));
		}
	}
}
static bool try_grab_cart(int hand) {
	const HandIn *h = &W.hands[hand];
	int i = cart_near(finger(h));
	if (i < 0) return false;
	Cart *c = &W.carts[i];
	if (c->state == CART_INSERTED) fw_eject();
	c->state = CART_HELD; c->hand = hand;
	c->offR = qmul(qconj(h->gripRot), c->rot);
	c->offP = qrot(qconj(h->gripRot), vsub(c->pos, h->gripPos));
	return true;
}
static void release_cart(int hand) {
	for (int i = 0; i < W.ncart; i++) {
		Cart *c = &W.carts[i];
		if (c->state != CART_HELD || c->hand != hand) continue;
		V3 mouth = vadd(slot_pos(), qrot(DQ, v3(0, CART_SINK + 0.05f, 0)));
		bool free = W.fw == NULL;
		if (free && vlen(vsub(c->pos, mouth)) < 0.32f) cart_fly(c, true);
		else cart_fly(c, false);
	}
}
static bool holding(int hand) {
	for (int i = 0; i < W.ncart; i++) if (W.carts[i].state == CART_HELD && W.carts[i].hand == hand) return true;
	return false;
}

// ---------------------------------------------------------------- the balls' places
#define BOWL v3(RACK_X, 0.93f, DEV.z + 0.66f)
static V3 ball_home(int i) {
	float a = i * 1.0472f;   // (round the bowl, the big ones a little higher, resting on the rim)
	return vadd(BOWL, v3(cosf(a) * 0.116f, 0.025f + BALL_RAD[i], sinf(a) * 0.116f));
}
// the zone the balls stay in: over the keys (device space)
static void ball_zone(float *x0, float *x1, float *z0, float *z1) {
	*x0 = *z0 = 1e9f; *x1 = *z1 = -1e9f;
	for (int k = 0; k < FM1_KEYS; k++) {
		float a, b, c, d, top; key_rect(k, &a, &b, &c, &d, &top);
		*x0 = fminf(*x0, a); *x1 = fmaxf(*x1, b); *z0 = fminf(*z0, c); *z1 = fmaxf(*z1, d);
	}
	*x0 -= 0.01f; *x1 += 0.01f; *z0 -= 0.01f; *z1 += 0.01f;
}
static int key_at(float x,float z){
	float best=.06f*.06f;
	int key=-1;
	for(int k=0;k<FM1_KEYS;k++){
		float a,b,c,d,y; key_rect(k,&a,&b,&c,&d,&y);
		float dx=x-clampf(x,a,b), dz=z-clampf(z,c,d);
		if(dx*dx+dz*dz<best){key=k;best=dx*dx+dz*dz;}
	}
	return key;
}
static int ball_in(int hand) {   // the ball that hand holds, or -1
	for (int i = 0; i < NBALLS; i++) if (W.balls[i].state == BALL_HELD && W.balls[i].hand == hand) return i;
	return -1;
}
static int ball_near(V3 grip) {
	int best = -1; float bd = 1e9f;
	for (int i = 0; i < NBALLS; i++) {
		if (W.balls[i].state == BALL_HELD) continue;
		float d = vlen(vsub(grip, W.balls[i].p)) - BALL_RAD[i];
		if (d < 0.07f && d < bd) { bd = d; best = i; }
	}
	return best;
}

// ---------------------------------------------------------------- the toys' settings
static float set_tempo(void) { return (float)W.set[SET_TEMPO]; }                    // BPM
static float set_bar(void) { return 240.0f / set_tempo(); }                          // seconds a bar
static float set_bounce(void) { return W.set[SET_BOUNCE] / 100.0f; }
static float set_gravity(void) { return 9.8f * W.set[SET_GRAVITY] / 100.0f; }
static float set_gate(void) { return W.set[SET_GATE] / 100.0f; }
static void set_defaults(void) {
	W.set[SET_TEMPO] = 120; W.set[SET_SYNC] = 0; W.set[SET_SCALE] = 0; W.set[SET_BOUNCE] = 100;
	W.set[SET_GRAVITY] = 100; W.set[SET_GATE] = 15; W.set[SET_WALK] = 2;
	W.panelDirty = true;
}
static void set_text(int i, char *out, int n) {
	switch (i) {
	case SET_TEMPO: snprintf(out, n, "%d", W.set[i]); break;
	case SET_SYNC: snprintf(out, n, "%s", SYNC_NAME[W.set[i]]); break;
	case SET_SCALE: snprintf(out, n, "%s", SCALE_NAME[W.set[i]]); break;
	case SET_BOUNCE: case SET_GRAVITY: snprintf(out, n, "%d%%", W.set[i]); break;
	case SET_GATE: snprintf(out, n, "%d.%02ds", W.set[i] / 100, W.set[i] % 100); break;
	case SET_WALK: snprintf(out, n, "%s", WALK_NAME[W.set[i]]); break;
	default: snprintf(out, n, "ALL HOME"); break;
	}
}
static float set_frac(int i) {   // where the dial's pointer stands, 0..1
	switch (i) {
	case SET_TEMPO: return (W.set[i] - 40) / 200.0f;
	case SET_SYNC: return W.set[i] / 5.0f;
	case SET_SCALE: return W.set[i] / 4.0f;
	case SET_BOUNCE: return (W.set[i] - 50) / 50.0f;
	case SET_GRAVITY: return (W.set[i] - 25) / 175.0f;
	case SET_GATE: return (W.set[i] - 5) / 95.0f;
	case SET_WALK: return W.set[i] / 3.0f;
	default: return 0;
	}
}
static void toys_home(void);
static void dial_turn(int i, int d, Haptic *hap) {
	int *v = &W.set[i];
	switch (i) {
	case SET_TEMPO: *v = (int)clampf(*v + d * 2, 40, 240); break;
	case SET_SYNC: *v = (int)clampf(*v + d, 0, 5); break;
	case SET_SCALE: *v = (int)clampf(*v + d, 0, 4); break;
	case SET_BOUNCE: *v = (int)clampf(*v + d * 5, 50, 100); break;
	case SET_GRAVITY: *v = (int)clampf(*v + d * 5, 25, 200); break;
	case SET_GATE: *v = (int)clampf(*v + d * 5, 5, 100); break;
	case SET_WALK: *v = (int)clampf(*v + d, 0, 3); break;
	default: return;
	}
	W.panelDirty = true;
	buzz(hap, 0.18f, 0.012f);
}
// a key moved onto the scale (the nearest key in it, down first)
static int scale_key(int k) {
	uint16_t m = SCALE_MASK[W.set[SET_SCALE]];
	for (int d = 0; d < 12; d++) {
		int a = k - d, b = k + d;
		if (a >= 0 && (m >> ((a + 5) % 12) & 1)) return a;
		if (b < FM1_KEYS && (m >> ((b + 5) % 12) & 1)) return b;
	}
	return k;
}
// the panel: where it is, and where its dials are on it
#define PANEL_W 0.50f
#define PANEL_H 0.3125f
static void panel_pose(V3 *c, Q4 *q) {
	V3 b = BOWL;
	*c = vadd(b, v3(-0.12f, 0.48f, 0.10f));
	float yaw = atan2f(0.0f - c->x, 0.30f - c->z);   // toward where you stand
	*q = qmul(qaxis(v3(0, 1, 0), yaw), qaxis(v3(1, 0, 0), -0.25f));
}
static V3 dial_local(int i) {
	int c = i % 4, r = i / 4;
	return v3((64 + 128 * c) / 512.0f * PANEL_W - PANEL_W / 2, PANEL_H / 2 - (r ? 216 : 66) / 320.0f * PANEL_H, 0);
}
static V3 dial_world(int i) {
	V3 c; Q4 q; panel_pose(&c, &q);
	return vadd(c, qrot(q, vadd(dial_local(i), v3(0, 0, 0.02f))));
}
static int dial_near(V3 p) {
	if (!W.panelOpen || W.panelAnim < 0.9f) return -1;
	int best = -1; float bd = 0.065f;
	for (int i = 0; i < NSET; i++) { float d = vlen(vsub(p, dial_world(i))); if (d < bd) { bd = d; best = i; } }
	return best;
}
// the settings button, on the front of the bowl's stand
static V3 panel_btn(void) { V3 b = BOWL; return v3(b.x - 0.055f, b.y - 0.12f, b.z + 0.03f); }
static void panel_redraw(void) {
	enum { PW = 512, PH = 320 };
	static uint32_t px[PW * PH];
	Canvas c = { px, PW, PH };
	cv_clear(&c, rgb(0x1b2328));
	cv_frame(&c, 2, 2, PW - 4, PH - 4, rgb(0x5cc9b5));
	for (int i = 0; i < NSET; i++) {
		int x = 64 + 128 * (i % 4), y = i < 4 ? 0 : 150;
		char v[24]; set_text(i, v, sizeof v);
		cv_text(&c, SET_NAME[i], x, y + 8, 2, rgb(i == SET_CLEAR ? 0xf08a5d : 0xe9dfc6), 1);
		cv_text(&c, v, x, y + 104, cv_text_w(v, 2) <= 120 ? 2 : 1, rgb(0xf6c445), 1);
	}
	cv_line(&c, 16, 152, PW - 16, 152, rgb(0x2f3b42));
	if (!W.panelTex) W.panelTex = gfx_tex_create(PW, PH, px, false);
	else gfx_tex_update(W.panelTex, PW, PH, px);
	W.panelDirty = false;
}
// walkers
#define TRAY v3(RACK_X, 0.93f, DEV.z + 0.92f)
static V3 walker_home(int i) { V3 t = TRAY; return vadd(t, v3(0, 0.02f, (i - 1) * 0.075f)); }
static int walker_in(int hand) {
	for (int i = 0; i < NWALKERS; i++) if (W.walkers[i].state == WK_HELD && W.walkers[i].hand == hand) return i;
	return -1;
}
static int walker_near(V3 grip) {
	int best = -1; float bd = 0.10f;
	for (int i = 0; i < NWALKERS; i++) {
		if (W.walkers[i].state == WK_HELD) continue;
		float d = vlen(vsub(grip, W.walkers[i].p));
		if (d < bd) { bd = d; best = i; }
	}
	return best;
}

// ---------------------------------------------------------------- the laser: point, grip to pull a thing in; point and let go to send it
#define LASER_MAX 8.0f
// the ray o + t d into a box (centre c, turn q, half sizes h): the distance in, or -1
static float ray_box(V3 o, V3 d, V3 c, Q4 q, V3 h) {
	Q4 iq = qconj(q);
	V3 lo = qrot(iq, vsub(o, c)), ld = qrot(iq, d);
	float o3[3] = { lo.x, lo.y, lo.z }, d3[3] = { ld.x, ld.y, ld.z }, h3[3] = { h.x, h.y, h.z };
	float t0 = 0, t1 = LASER_MAX;
	for (int a = 0; a < 3; a++) {
		if (fabsf(d3[a]) < 1e-6f) { if (fabsf(o3[a]) > h3[a]) return -1; continue; }
		float ta = (-h3[a] - o3[a]) / d3[a], tb = (h3[a] - o3[a]) / d3[a];
		if (ta > tb) { float x = ta; ta = tb; tb = x; }
		if (ta > t0) t0 = ta;
		if (tb < t1) t1 = tb;
		if (t0 > t1) return -1;
	}
	return t0;
}
// the ray's nearest pass by the segment a-b: its distance along the ray, and how far it passes (*miss)
static float ray_seg(V3 o, V3 d, V3 a, V3 b, float *miss) {
	V3 u = vsub(b, a), w = vsub(o, a);
	float A = vdot(d, d), B = vdot(d, u), C = vdot(u, u), D = vdot(d, w), E = vdot(u, w), den = A * C - B * B;
	float t = den > 1e-8f ? (B * E - C * D) / den : 0, s = den > 1e-8f ? (A * E - B * D) / den : 0;
	s = clampf(s, 0, 1);
	t = vdot(vsub(vadd(a, vmul(u, s)), o), d) / A;
	if (t < 0) t = 0;
	*miss = vlen(vsub(vadd(o, vmul(d, t)), vadd(a, vmul(u, s))));
	return t;
}
static V3 dock_mouth(void) { return vadd(slot_pos(), qrot(DQ, v3(0, CART_SINK + 0.05f, 0))); }
static int moving_hand=-1;
static void laser_update(int h, Haptic *hap) {
	if(moving_hand==h){W.laserKind[h]=LZ_NONE;return;}
	const HandIn *H = &W.hands[h];
	int kind = LZ_NONE, idx = -1; float best = LASER_MAX;
	V3 o = H->aimPos, d = qrot(H->aimRot, v3(0, 0, -1));
	bool held = holding(h);
	if (ball_in(h) >= 0 || walker_in(h) >= 0) {   // carrying a ball or a walker: point at the keyboard to drop it there
		V3 od = to_dev(o), dd = qrot(qconj(DQ), d);
		if (dd.y < -0.05f) {
			float t = (KEY_TOP - od.y) / dd.y, x0, x1, z0, z1; ball_zone(&x0, &x1, &z0, &z1);
			V3 q = vadd(od, vmul(dd, t));
			if (t > 0.05f && t < best && q.x > x0 && q.x < x1 && q.z > z0 && q.z < z1) { best = t; kind = LZ_ZONE; }
		}
	} else if (held) {   // carrying a cartridge: point at the dock or the shelf to send it there
		float t = ray_box(o, d, dock_mouth(), DQ, v3(0.20f, 0.20f, 0.14f));
		if (t >= 0 && t < best) { best = t; kind = LZ_DOCK; }
		t = ray_box(o, d, hub_c(), hub_q(), v3(HUB_HW * shelfScale, (HUB_SH / 2 + 0.06f) * shelfScale, 0.08f));
		if (t >= 0 && t < best) { best = t; kind = LZ_SHELF; }   // (let go: back up the tube)
	} else if (W.hoverEnc[h] < 0 && W.grabEnc[h] < 0 && cart_near(finger(H)) < 0 && rack_near(finger(H)) < 0 && ball_near(finger(H)) < 0
	           && walker_near(finger(H)) < 0 && W.hoverDial[h] < 0 && !W.btnNear[h]) {   // (within reach, the hand wins)
		pc_laser(o, d, &best, &kind, &idx, h);
        float stopT=ray_box(o,d,stop_pos(),hub_q(),vmul(v3(.205f,.068f,.038f),shelfScale));
        if(stopT>=0 && stopT<best){best=stopT;kind=LZ_ROOM_STOP;idx=0;}
		pb_laser(o, d, &best, &kind, &idx);
        int jack=patch_ray(o,d,&best);
        if(jack>=0){kind=LZ_PATCH;idx=jack;}
		{   // the hub screen
			V3 c = hub_c(); Q4 q = hub_q(); V3 n = qrot(q, v3(0, 0, 1));
			float dn = vdot(d, n);
			if (dn < -1e-4f) {
				float t = vdot(vsub(c, o), n) / dn;
				V3 l = qrot(qconj(q), vsub(vadd(o, vmul(d, t)), c));
				float u = l.x / (HUB_SW * shelfScale) + 0.5f, v = 0.5f - l.y / (HUB_SH * shelfScale);
				if (t > 0.05f && t < best && u >= 0 && u <= 1 && v >= 0 && v <= 1) { best = t; kind = LZ_SHELF; idx = (int)(u * 4096) << 12 | (int)(v * 4095); }
			}
		}
		for (int i = 0; i < NWALKERS; i++) {
			if (W.walkers[i].state == WK_HELD) continue;
			float miss, t = ray_seg(o, d, W.walkers[i].p, W.walkers[i].p, &miss);
			if (miss < 0.06f && t > 0.05f && t < best) { best = t; kind = LZ_WALKER; idx = i; }
		}
		{   // the settings button, and the panel's dials
			float miss, t = ray_seg(o, d, panel_btn(), panel_btn(), &miss);
			if (miss < 0.045f && t > 0.05f && t < best) { best = t; kind = LZ_PANELBTN; idx = -1; }
			if (W.panelOpen && W.panelAnim > 0.9f) {
				V3 pc; Q4 pq; panel_pose(&pc, &pq);
				float tp = ray_box(o, d, pc, pq, v3(PANEL_W / 2, PANEL_H / 2, 0.04f));
				if (tp >= 0 && tp < best) {
					V3 hit = vadd(o, vmul(d, tp));
					int di = -1; float dd = 0.06f;
					for (int i = 0; i < NSET; i++) { float q = vlen(vsub(hit, dial_world(i))); if (q < dd) { dd = q; di = i; } }
					if (di >= 0) { best = tp; kind = LZ_DIAL; idx = di; }
				}
			}
		}
		for (int i = 0; i < NBALLS; i++) {
			if (W.balls[i].state == BALL_HELD) continue;
			float miss, t = ray_seg(o, d, W.balls[i].p, W.balls[i].p, &miss);
			if (miss < BALL_RAD[i] + 0.03f && t > 0.05f && t < best) { best = t; kind = LZ_BALL; idx = i; }
		}
		for (int i = 0; i < W.ncart; i++) {
			const Cart *c = &W.carts[i];
			if (c->state != CART_INSERTED && c->state != CART_WAIT) continue;
			float k = 1;
			float t = ray_box(o, d, c->pos, c->rot, v3(CART_W / 2 * k + 0.01f, CART_H / 2 * k + 0.01f, CART_D / 2 * k + 0.03f));
			if (t >= 0 && t < best) { best = t; kind = LZ_CART; idx = i; }
		}
		for (int i = 0; i < NMALLETS; i++) {
			float miss, t = ray_seg(o, d, rack_slot(i), vadd(rack_slot(i), v3(0, 0.05f + MALLET_LEN + TIP_R, 0)), &miss);
			if (miss < 0.06f && t > 0.05f && t < best) { best = t; kind = LZ_MALLET; idx = i; }
		}
	}
	if (kind != LZ_NONE && (kind != W.laserKind[h] || idx != W.laserIdx[h])) buzz(hap, 0.12f, 0.012f);   // a tick on each new target
	W.laserKind[h] = kind; W.laserIdx[h] = idx;
	W.laserFrom[h] = held ? H->gripPos : W.tip[h];
	W.laserHit[h] = vadd(o, vmul(d, best));
}
// grip, pointing at a cartridge: it flies into the hand
static void laser_grab_cart(int hand, int i) {
	const HandIn *h = &W.hands[hand];
	Cart *c = &W.carts[i];
	if (c->state == CART_INSERTED) fw_eject();
	c->state = CART_HELD; c->hand = hand;
	c->fromP = c->pos; c->fromR = c->rot; c->pull = 1;
	Q4 face = qaxis(v3(1, 0, 0), -0.35f);                 // upright before you, the label toward you
	c->offR = qmul(qconj(h->gripRot), qmul(qaxis(v3(0, 1, 0), atan2f(gHeadW.x - h->gripPos.x, gHeadW.z - h->gripPos.z + 1e-4f)), face));
	c->offP = v3(0, 0.02f, -0.09f);
}
// let go, pointing at the dock: in it goes (sending what was in it back to the shelf); at the shelf: back to its place
static bool laser_drop_cart(int hand) {
	int kind = W.laserKind[hand];
	if (kind != LZ_DOCK && kind != LZ_SHELF) return false;
	for (int i = 0; i < W.ncart; i++) {
		Cart *c = &W.carts[i];
		if (c->state != CART_HELD || c->hand != hand) continue;
		if (kind == LZ_DOCK) {
			for (int j = 0; j < W.ncart; j++)
				if (W.carts[j].state == CART_INSERTED || (W.carts[j].state == CART_FLYING && W.carts[j].toSlot)) {
					if (W.carts[j].state == CART_INSERTED) fw_eject();
					cart_fly(&W.carts[j], false);
				}
			cart_fly(c, true);
		} else cart_fly(c, false);
	}
	return true;
}

// ---------------------------------------------------------------- the balls
static V3 ball_anchor(int h){
	const HandIn *H=&W.hands[h];
	return H->tracked ? vlerp(H->joint[5],H->joint[10],.5f) : finger(H);
}
static void ball_grab(int h,int i){
    touch_ball(i);
	Ball *b=&W.balls[i];
	hand_keys_up(h);
	b->state=BALL_HELD; b->hand=h; b->from=b->p;
	b->prevP=ball_anchor(h); b->hv=v3(0,0,0);
	b->t=vlen(vsub(b->p,b->prevP))<.15f?.75f:0;
}
static V3 bounded_speed(V3 v){
	float n=vlen(v);
	return n>7?vmul(v,7/n):v;
}
static void ball_follow(Ball *b,float dt){
	V3 at=ball_anchor(b->hand),d=vsub(at,b->prevP);
	b->prevP=at;
	if(dt<.001f || dt>.07f || vlen(d)>.28f)b->hv=v3(0,0,0);
	else b->hv=vlerp(b->hv,bounded_speed(vmul(d,1/dt)),1-expf(-dt*38));
	b->t=fminf(1,b->t+dt/.21f);
	float u=1-b->t;
	b->p=vlerp(b->from,at,1-u*u*u);
}
static void ball_fly(Ball *b, V3 to, bool toZone) { b->state = BALL_FLY; b->from = b->p; b->to = to; b->t = 0; b->toZone = toZone; b->hand = -1; }
static void ball_bounce(Ball *b, V3 vDev) {
	V3 q = to_dev(b->p);
	b->state = BALL_BOUNCE; b->hand = -1; b->v = vDev; b->land=0;
	b->apex = clampf(q.y - KEY_TOP - BALL_RAD[b - W.balls] + fmaxf(vDev.y, 0) * fmaxf(vDev.y, 0) / (2 * set_gravity()), 0.03f, 0.8f);
}
static void ball_release(int h,float dt){
	int i=ball_in(h);
	if(i<0)return;
	Ball *b=&W.balls[i];
	ball_follow(b,dt);
	b->owner=h; b->immunity=W.clock+.135;
	b->hand=-1; b->rest=0; b->land=0;
	b->hv=bounded_speed(vmul(b->hv,1.18f));
	if(vlen(b->hv)<.55f){
		float x0,x1,z0,z1; ball_zone(&x0,&x1,&z0,&z1);
		V3 q=to_dev(b->p);
		if(q.x>x0&&q.x<x1&&q.z>z0&&q.z<z1&&q.y>KEY_TOP){
			ball_bounce(b,qrot(qconj(DQ),b->hv));return;
		}
		if(W.laserKind[h]==LZ_ZONE){
			V3 hit=to_dev(W.laserHit[h]);
			ball_fly(b,dev(v3(hit.x,KEY_TOP+.32f,hit.z)),true);return;
		}
	}
	b->state=BALL_THROWN;
}
static void toy_key(int k, int vel) {   // a ball or a walker strikes a key (moved onto the scale)
	k = scale_key(k);
	vel = vel < 1 ? 1 : vel > 127 ? 127 : vel;
	if (W.keyBy[k] == BALL_KEYBIT && W.fw) W.fw->key(k, false, 0);   // a toy's note again: strike it anew
	bool first = W.keyBy[k] == 0 || W.keyBy[k] == BALL_KEYBIT;
	W.impact[k] = vel / 127.0f;
	W.keyBy[k] |= BALL_KEYBIT;
	if (first && W.fw) W.fw->key(k, true, vel);
	W.ballKeyT[k] = set_gate();
}
// ball i lands at (x, z) on the keys: the small ones soft and short, the big ones loud and long, on every key under them
static void ball_land(int i, float x, float z, float impact) {
	float f = ball_sz(i), r = BALL_RAD[i];
	int vel = (int)((22 + impact * 38) * powf(f, 0.75f));
	int ks[3] = { key_at(x, z), r > 0.036f ? key_at(x - r * 0.75f, z) : -1, r > 0.036f ? key_at(x + r * 0.75f, z) : -1 };
	for (int j = 0; j < 3; j++) {
		int k = ks[j];
		if(k>=0) k=ks[j]=scale_key(k);
		if (k < 0 || (j == 2 && k == ks[1]) || (j > 0 && k == ks[0])) continue;
		toy_key(k, j ? vel * 3 / 4 : vel);
	}
}
// Keep the keyboard sequencer on its musical clock, independent of frame rate.
static void rebound(Ball *b,double now,float gy){
	float loss=powf(set_bounce(),1.45f+.55f*ball_sz(b-W.balls));
	b->apex=fminf(.78f,b->apex*loss);
	b->grid=SYNC_DIV[W.set[SET_SYNC]]*set_bar();
	b->land=0;
	if(b->grid>0){
		b->apex=fmaxf(.028f,b->apex);
		float natural=2*sqrtf(2*b->apex/gy);
		b->start=now;
		b->land=round((now+natural)/b->grid)*b->grid;
		while(b->land<now+.5*b->grid)b->land+=b->grid;
		float t=b->land-now;
		b->apex=fminf(b->apex,fmaxf(.012f,gy*t*t*.22f));
		b->v.y=4*b->apex/t;
	}else b->v.y=sqrtf(2*b->apex*gy);
}
static void ball_objects(Ball *b,float r);
typedef struct {V3 prev,p,v; float r;} BallContact;
#define CONTACTS (6+MAX_HEADS)
static BallContact contacts[2][CONTACTS];
static void contact_sample(BallContact *c,V3 p,float r,float dt){
	V3 d=vsub(p,c->p);
	c->prev=c->r==r && vlen(d)<.3f && dt<.07f ? c->p:p;
	c->p=p; c->r=r;
	c->v=bounded_speed(vmul(vsub(p,c->prev),1/fmaxf(dt,.001f)));
}
static void sample_hands(float dt){
	for(int h=0;h<2;h++){
		HandIn *hand=&W.hands[h]; BallContact *c=contacts[h];
		int n=0;
		if(hand->valid){
			contact_sample(c+n++,hand->tracked?hand->joint[0]:hand->gripPos,.042f,dt);
			if(hand->tracked)for(int k=5;k<=25;k+=5)contact_sample(c+n++,hand->joint[k],.014f,dt);
			else contact_sample(c+n++,finger(hand),.021f,dt);
			if(!W.empty[h] && !holding(h) && ball_in(h)<0 && walker_in(h)<0 && !pb_carrying(h))
				for(int k=0;k<MALLETS[W.mallet[h]].n;k++)contact_sample(c+n++,W.head[h][k],TIP_R,dt);
		}
		while(n<CONTACTS)c[n++].r=0;
	}
}
static V3 ball_velocity(Ball *b){return b->state==BALL_BOUNCE?qrot(DQ,b->v):b->hv;}
static void ball_impulse(Ball *b,V3 velocity,bool bat){
	velocity=bounded_speed(velocity);
	if(b->state==BALL_BOUNCE && !bat){
		ball_bounce(b,qrot(qconj(DQ),velocity));
	}else{
		b->state=BALL_THROWN; b->hv=velocity; b->rest=0;
	}
}
static void ball_contacts(float u,Haptic *out){
	for(int i=0;i<NBALLS;i++){
		Ball *b=W.balls+i;
		if(b->state==BALL_FLY||b->state==BALL_HELD)continue;
		for(int h=0;h<2;h++){
			if(b->owner==h && W.clock<b->immunity)continue;
			for(int k=0;k<CONTACTS;k++){
				BallContact *c=contacts[h]+k;
				if(!c->r)break;
				V3 delta=vsub(b->p,vlerp(c->prev,c->p,u));
				float rr=BALL_RAD[i]+c->r,len=vlen(delta);
				if(len>=rr || len<.0001f)continue;
				V3 n=vmul(delta,1/len),v=b->state==BALL_BOWL?v3(0,0,0):ball_velocity(b);
				float approach=vdot(vsub(c->v,v),n);
				if(b->state==BALL_BOWL && (approach<.95f || W.squeezeWas[h]))continue;
				b->p=vadd(b->p,vmul(n,rr-len));
				if(approach>.025f){
                    if(approach>.46f)touch_ball(i);
					ball_impulse(b,vadd(v,vmul(n,approach*(1+.63f*set_bounce()))),vdot(c->v,n)>.85f);
					if(approach>.36f)buzz(out+h,fminf(.52f,.14f*approach),.018f);
				}
			}
		}
	}
	for(int i=0;i<NBALLS;i++)for(int j=i+1;j<NBALLS;j++){
		if(mirrored_ball(i)||mirrored_ball(j))continue;
        Ball *a=W.balls+i,*b=W.balls+j;
		if(a->state==BALL_FLY || b->state==BALL_FLY || a->state==BALL_BOWL || b->state==BALL_BOWL)continue;
		bool ah=a->state==BALL_HELD,bh=b->state==BALL_HELD;
		if((ah&&bh)||(ah&&a->t<1)||(bh&&b->t<1))continue;
		V3 d=vsub(b->p,a->p);
		float rr=BALL_RAD[i]+BALL_RAD[j],l=vlen(d);
		if(l>=rr)continue;
		V3 n=l>.0001f?vmul(d,1/l):v3(1,0,0);
		float wa=ah?0:bh?1:BALL_RAD[j]/rr,wb=1-wa;
		a->p=vsub(a->p,vmul(n,wa*(rr-l)));
		b->p=vadd(b->p,vmul(n,wb*(rr-l)));
		V3 va=ball_velocity(a),vb=ball_velocity(b);
		float speed=vdot(vsub(va,vb),n);
		if(speed<.055f)continue;
		float impulse=speed*(1+.84f*set_bounce());
		if(!ah)ball_impulse(a,vsub(va,vmul(n,wa*impulse)),bh&&speed>1);
		if(!bh)ball_impulse(b,vadd(vb,vmul(n,wb*impulse)),ah&&speed>1);
	}
}
static void balls_update(float dt,Haptic *out){
	sample_hands(dt);
	V3 heldFrom[NBALLS],heldTo[NBALLS];
	for(int i=0;i<NBALLS;i++)if(W.balls[i].state==BALL_HELD){
		Ball *b=W.balls+i;
		heldFrom[i]=b->p; ball_follow(b,dt); heldTo[i]=b->p;
	}
	int steps=(int)clampf(ceilf(dt*480),1,48);
	float h=dt/steps;
	float x0,x1,z0,z1; ball_zone(&x0,&x1,&z0,&z1);
	V3 g=qrot(qconj(DQ),v3(0,-set_gravity(),0));
	float gy=-g.y;
	for(int step=1;step<=steps;step++){
		float u=(float)step/steps;
		double now=W.clock-(steps-step)*h;
		for(int i=0;i<NBALLS;i++){
			Ball *b=W.balls+i;
			float R=BALL_RAD[i];
            if(mirrored_ball(i))continue;
			if(b->state==BALL_BOWL)b->p=ball_home(i);
			else if(b->state==BALL_HELD)b->p=vlerp(heldFrom[i],heldTo[i],u);
			else if(b->state==BALL_THROWN){
				V3 p0=b->p;
				b->hv.y-=set_gravity()*h;
				b->hv=vmul(b->hv,1-.08f*h/ball_sz(i));
				b->p=vadd(b->p,vmul(b->hv,h));
                player_contact(b->p,R,&b->hv,-1,NULL);
				V3 q=to_dev(b->p),vd=qrot(qconj(DQ),b->hv);
				if(q.x>x0&&q.x<x1&&q.z>z0&&q.z<z1&&q.y-R<=KEY_TOP&&q.y>KEY_TOP-.012f&&vd.y<0){
					q.y=KEY_TOP+R; b->p=dev(q);
					ball_land(i,q.x,q.z,fminf(-vd.y,4));
					float height=vd.y*vd.y/(2*gy);
					ball_bounce(b,v3(clampf(vd.x,-2,2),0,clampf(vd.z,-2,2)));
					b->apex=clampf(height,.025f,.55f);
					rebound(b,now,gy);continue;
				}
				if(b->p.y<R){
					b->p.y=R; b->hv.y=fabsf(b->hv.y)*set_bounce()*(.88f-.1f*ball_sz(i));
					if(b->hv.y<.19f)b->hv.y=0;
					b->hv.x*=.94f;b->hv.z*=.94f;
				}
				ball_objects(b,R);
				if (b->state == BALL_THROWN && room_box_hits(b->p, qident(), v3(R, R, R), 1)) {
					// into a wall or a table: back to where it was, and off it, axis by axis (whichever way took it in)
					V3 p1 = b->p, np = p0, hb = v3(R, R, R);
					np.x = p1.x; if (room_box_hits(np, qident(), hb, 1)) { np.x = p0.x; b->hv.x = -b->hv.x * 0.8f * set_bounce(); }
					np.z = p1.z; if (room_box_hits(np, qident(), hb, 1)) { np.z = p0.z; b->hv.z = -b->hv.z * 0.8f * set_bounce(); }
					np.y = p1.y; if (room_box_hits(np, qident(), hb, 1)) { np.y = p0.y; b->hv.y = b->hv.y < 0 && b->hv.y > -0.6f ? 0 : -b->hv.y * 0.45f; b->hv.x *= 0.85f; b->hv.z *= 0.85f; }
					b->p = np;
				}
				if (b->state == BALL_THROWN) {
					b->rest = vlen(b->hv) < 0.12f ? b->rest + h : 0;
					if (b->rest > 30 || vlen(vsub(b->p, DEV)) > 14) ball_fly(b, ball_home(i), false);   // (lain still a while, or gone: home)
					else if (b->rest > 0) b->hv = vmul(b->hv, 1 - fminf(1, 3 * h));   // (rolling to a stop)
				}
			} else if (b->state == BALL_FLY) {
				b->t = fminf(1, b->t + h / 0.4f);
				float e = 1 - (1 - b->t) * (1 - b->t) * (1 - b->t);
				b->p = vlerp(b->from, b->to, e);
				b->p.y += sinf(e * (float)M_PI) * 0.12f;
				if (b->t >= 1) { b->p = b->to; if (b->toZone) ball_bounce(b, v3(0, 0, 0)); else b->state = BALL_BOWL; }
			} else if(b->state==BALL_BOUNCE){
				V3 q=to_dev(b->p);
				if(b->grid!=SYNC_DIV[W.set[SET_SYNC]]*set_bar())b->land=0;
				b->v=vadd(b->v,vmul(g,h));
				q=vadd(q,vmul(b->v,h));
				if(b->land>0){
					float t=b->land-b->start,phase=clampf((now-b->start)/t,0,1);
					q.y=KEY_TOP+R+4*b->apex*phase*(1-phase);
					b->v.y=4*b->apex*(1-2*phase)/t;
				}
				// the keyboard's edges hold it in

				if (q.x < x0 + R) { q.x = x0 + R; b->v.x = fabsf(b->v.x) * 0.9f; }
				if (q.x > x1 - R) { q.x = x1 - R; b->v.x = -fabsf(b->v.x) * 0.9f; }
				if (q.z < z0 + R) { q.z = z0 + R; b->v.z = fabsf(b->v.z) * 0.9f; }
				if (q.z > z1 - R) { q.z = z1 - R; b->v.z = -fabsf(b->v.z) * 0.9f; }
				if (q.y > KEY_TOP + 1.2f) { q.y = KEY_TOP + 1.2f; b->v.y = -fabsf(b->v.y); }
				if((b->land>0?now>=b->land:q.y<=KEY_TOP+R)&&b->v.y<=0){
					q.y=KEY_TOP+R;
					b->v.x*=.85f;b->v.z*=.85f;
					if(b->apex<.004f)b->v=v3(0,0,0);
					else{
						ball_land(i,q.x,q.z,-b->v.y);
						rebound(b,now,gy);
					}
				}
				b->p=dev(q);
			}
		}
		ball_contacts(u,out);
	}
	// a ball's strike lets go of its key a moment later
	for (int k = 0; k < FM1_KEYS; k++)
		if (W.keyBy[k] & BALL_KEYBIT) {
			W.ballKeyT[k] -= dt;
			if (W.ballKeyT[k] <= 0) { W.keyBy[k] &= (uint8_t)~BALL_KEYBIT; if (!W.keyBy[k] && W.fw) W.fw->key(k, false, 0); }
		}
}

// shaking the FM-1: dv, a jolt of its speed (device space): the balls on it go on as they were, so to them it's the
// other way; each is flung across, popped up again if it had settled, and bounces on to new keys
static void balls_shake(V3 dv) {
	float g = set_gravity();
	for (int i = 0; i < NBALLS; i++) {
		Ball *b = &W.balls[i];
		if (b->state != BALL_BOUNCE) continue;
		V3 q = to_dev(b->p);
		b->land=0;
		b->v.x = clampf(b->v.x - dv.x * 1.3f, -2.5f, 2.5f);
		b->v.z = clampf(b->v.z - dv.z * 1.3f, -2.5f, 2.5f);
		float pop = -dv.y * 1.3f + sqrtf(dv.x * dv.x + dv.z * dv.z) * 0.7f;
		if (pop > 0) b->v.y = fminf(b->v.y + pop, 3.0f);
		b->apex = clampf(q.y - KEY_TOP - BALL_RAD[i] + fmaxf(b->v.y, 0) * fmaxf(b->v.y, 0) / (2 * g), 0.004f, 0.8f);
	}
}
static bool body_at(V3 p) {   // a grip on the FM-1's body
	V3 q = to_dev(p);
	return fabsf(q.x) < BODY_W / 2 + 0.04f && q.y > -0.22f && q.y < 0.10f && fabsf(q.z) < BODY_D / 2 + 0.04f;
}
static void shake_update(int h, float dt, Haptic *hap) {
	V3 q = to_dev(W.hands[h].gripPos);
	V3 v = vmul(vsub(q, W.shakeP[h]), 1 / fmaxf(dt, 0.004f));
	V3 dv = vsub(v, W.shakeV[h]);
	W.shakeP[h] = q; W.shakeV[h] = v;
	float m = vlen(dv);
	if (m < 0.08f) return;   // (the hand's tremble)
	balls_shake(dv);
	buzz(hap, fminf(1.0f, 0.15f + m * 0.25f), 0.03f);
}
void world_debug_logvel(void) { gLogVel = true; }
void world_debug_shake(float t) {   // (the preview: a shake from side to side, t seconds in)
	V3 dv = v3(cosf(t * 25) * 0.9f, 0, sinf(t * 17) * 0.3f);
	balls_shake(dv);
}

// ---------------------------------------------------------------- the walkers
static void walker_grab(int h, int i) {
	Walker *w = &W.walkers[i];
	hand_keys_up(h);
	w->state = WK_HELD; w->hand = h; w->from = w->p; w->t = 0;
	W.prevUp[h] = qrot(W.hands[h].gripRot, v3(0, 1, 0)); W.twistAcc[h] = 0;
}
static void walker_fly(Walker *w, V3 to, bool toZone) { w->state = WK_FLY; w->from = w->p; w->to = to; w->t = 0; w->toZone = toZone; w->hand = -1; }
static float walk_period(void) { return WALK_DIV[W.set[SET_WALK]] * set_bar(); }
static void walker_place(Walker *w, V3 q, int dir) {   // set down on the keys (device space): onto a row, on a step
	float x0, x1, z0, z1; ball_zone(&x0, &x1, &z0, &z1);
	float zw = (WHITE_Z0 + WHITE_Z1) / 2, zb = (BLACK_Z0 + BLACK_Z1) / 2;
	w->lane = fabsf(q.z - zw) < fabsf(q.z - zb) ? zw : zb;
	float off = w->lane == zw ? 7.5f : 8.0f;   // (white keys sit on half steps, black ones on whole)
	w->cur = clampf((roundf(q.x / WSTEP + off) - off) * WSTEP, x0 + 0.02f, x1 - 0.02f);
	w->dir = dir >= 0 ? 1 : -1;
	w->state = WK_KEYS; w->hand = -1;
	if (w->wind <= 0) w->wind = 12;   // (unwound, it has a little go anyway)
	w->next = w->cur + w->dir * WSTEP;
	w->stepIdx = (long)floor(W.clock / walk_period());
}
static void walker_release(int h) {
	int i = walker_in(h);
	if (i < 0) return;
	Walker *w = &W.walkers[i];
	const HandIn *H = &W.hands[h];
	V3 f = qrot(qconj(DQ), qrot(H->aimRot, v3(0, 0, -1)));
	w->dir = f.x >= 0 ? 1 : -1;
	if (W.laserKind[h] == LZ_ZONE) { V3 hit = to_dev(W.laserHit[h]); walker_fly(w, dev(v3(hit.x, KEY_TOP + 0.03f, hit.z)), true); return; }
	float x0, x1, z0, z1; ball_zone(&x0, &x1, &z0, &z1);
	V3 q = to_dev(w->p);
	if (q.x > x0 && q.x < x1 && q.z > z0 && q.z < z1 && q.y > KEY_TOP - 0.02f && q.y < KEY_TOP + 0.6f) walker_place(w, q, w->dir);
	else walker_fly(w, walker_home(i), false);
}
static void walkers_update(float dt) {
	float x0, x1, z0, z1; ball_zone(&x0, &x1, &z0, &z1);
	float P = walk_period();
	for (int i = 0; i < NWALKERS; i++) {
		Walker *w = &W.walkers[i];
		if (w->state == WK_TRAY) w->p = walker_home(i);
		else if (w->state == WK_HELD) {
			const HandIn *H = &W.hands[w->hand];
			V3 tp = vadd(H->gripPos, qrot(H->gripRot, v3(0, -0.01f, -0.07f)));
			if (w->t < 1) { w->t = fminf(1, w->t + dt / 0.25f); float e = 1 - (1 - w->t) * (1 - w->t) * (1 - w->t); w->p = vlerp(w->from, tp, e); }
			else w->p = tp;
		} else if (w->state == WK_FLY) {
			w->t = fminf(1, w->t + dt / 0.4f);
			float e = 1 - (1 - w->t) * (1 - w->t) * (1 - w->t);
			w->p = vlerp(w->from, w->to, e);
			w->p.y += sinf(e * (float)M_PI) * 0.12f;
			if (w->t >= 1) { w->p = w->to; if (w->toZone) walker_place(w, to_dev(w->p), w->dir); else w->state = WK_TRAY; }
		} else if (w->state == WK_KEYS) {
			long idx = (long)floor(W.clock / P);
			if (idx != w->stepIdx) {   // a step lands: its key sounds, and it picks the next
				w->stepIdx = idx;
				if (w->wind > 0) {
					w->cur = w->next;
					int k = key_at(w->cur, w->lane);
					if (k >= 0) toy_key(k, 78 + (int)(idx % 3) * 8);
					w->wind--;
					float nx = w->cur + w->dir * WSTEP;
					if (nx < x0 + 0.01f || nx > x1 - 0.01f) { w->dir = -w->dir; nx = w->cur + w->dir * WSTEP; }   // the end: turn round
					w->next = w->wind > 0 ? nx : w->cur;
				}
			}
			float fr = (float)(W.clock / P - floor(W.clock / P));
			bool going = w->wind > 0;
			float x = going ? w->cur + (w->next - w->cur) * fr : w->cur;
			float hop = going ? sinf(fr * (float)M_PI) * 0.018f : 0;
			w->p = dev(v3(x, KEY_TOP + hop, w->lane));
			if (going) w->keyAng -= dt * 6;
		}
	}
}
static void toys_home(void) {
	for(int k=0;k<FM1_KEYS;k++)if(W.keyBy[k]&BALL_KEYBIT){
		W.keyBy[k]&=~BALL_KEYBIT; W.ballKeyT[k]=0;
		if(!W.keyBy[k] && W.fw)W.fw->key(k,false,0);
	}
	for (int i = 0; i < NBALLS; i++) if (W.balls[i].state == BALL_BOUNCE || W.balls[i].state == BALL_FLY || W.balls[i].state == BALL_THROWN) ball_fly(&W.balls[i], ball_home(i), false);
	for (int i = 0; i < NWALKERS; i++) if (W.walkers[i].state == WK_KEYS || W.walkers[i].state == WK_FLY) walker_fly(&W.walkers[i], walker_home(i), false);
}

// ---------------------------------------------------------------- the pneumatic tube: from the hub screen's back to over the dock
#define HUB_CART (g_firmware_count - 1)   // (the hub's own cartridge: the last)
static V3 tube_recv(void) { return vadd(dock_mouth(), v3(0, 0.66f, 0)); }
// Keep the whole cage inside the pipe, even at either end of the run.
static float ease(float u);
static float cap_u(void){return (.203f+ease(CAP.s)*(tubeLen-.466f))/tubeLen;}
static void tube_build(void) {
	V3 a = tube_recv(), port = hub_port(), t = vadd(port, vmul(hub_back(), .80f));   // (t: the elbow behind the screen, then straight in)
	// its run overhead: as high as the room lets it (under the ceiling, clear of what hangs there), but over the screen
	float lo = fmaxf(a.y, t.y) + 0.59f, yc = lo; int bestN = 1 << 30;
	float hi = room_get_env() == 0 ? 2.35f : 2.70f;
	for (float y = hi; y >= lo - 1e-3f; y -= 0.10f) {
		V3 m = v3((a.x + t.x) / 2, y, (a.z + t.z) / 2), run = vsub(v3(t.x, y, t.z), v3(a.x, y, a.z));
		float len = vlen(run);
		Q4 q = len > 1e-3f ? qaxis(v3(0, 1, 0), atan2f(run.x, run.z)) : qident();
		int n = room_box_hits(m, q, v3(0.26f, 0.26f, len / 2 + 0.26f), bestN) +
		        room_box_hits(v3(a.x, (a.y + y) / 2 + 0.1f, a.z), qident(), v3(0.2f, (y - a.y) / 2, 0.2f), bestN);
		if (n < bestN) { bestN = n; yc = y; }
		if (n == 0) break;
	}
	V3 P[5] = { a, v3(a.x, yc, a.z), v3(t.x, yc, t.z), t, port };
	V3 raw[80]; int n = 0;
	raw[n++] = P[0];
	for (int i = 1; i < 4; i++) {   // the corners rounded
		V3 in = vsub(P[i], P[i - 1]), out = vsub(P[i + 1], P[i]);
		float li = vlen(in), lo2 = vlen(out), r = fminf(.414f, fminf(i==1?li-.222f:li*.48f, i==3?lo2-.38f:lo2*.48f));
		if (li < 1e-3f || lo2 < 1e-3f) { raw[n++] = P[i]; continue; }
		V3 p0 = vsub(P[i], vmul(in, r / li)), p2 = vadd(P[i], vmul(out, r / lo2));
		// Circular fillet approximated by a tangent-matched cubic.
		float angle=acosf(clampf(vdot(vnorm(in),vnorm(out)),-1,1));
		float arm=r*(4.f/3.f)*tanf(.25f*angle)/fmaxf(.001f,tanf(.5f*angle));
		V3 h0=vadd(p0,vmul(vnorm(in),arm)),h1=vsub(p2,vmul(vnorm(out),arm));
		for(int k=0;k<=20;k++){
			float u=k/20.f,v=1-u;
			raw[n++]=vadd(vadd(vmul(p0,v*v*v),vmul(h0,3*v*v*u)),vadd(vmul(h1,3*v*u*u),vmul(p2,u*u*u)));
		}
	}
	raw[n++] = P[4];
	float L[80]; L[0] = 0;
	for (int i = 1; i < n; i++) L[i] = L[i - 1] + vlen(vsub(raw[i], raw[i - 1]));
	tubeLen = L[n - 1];
	for (int j = 0, i = 1; j < TUBE_N; j++) {   // even steps along it
		float want = tubeLen * j / (TUBE_N - 1);
		while (i < n - 1 && L[i] < want) i++;
		float seg = L[i] - L[i - 1], u = seg > 1e-5f ? (want - L[i - 1]) / seg : 0;
		tubeP[j] = vlerp(raw[i - 1], raw[i], clampf(u, 0, 1));
	}
	tube_mesh();
	LOGI("tube: %.1f m, overhead at %.2f m (%d in the way)", tubeLen, yc, bestN);
}
static int docked_cart(void) {   // in the dock, or on its way in
	for (int i = 0; i < W.ncart; i++) { const Cart *c = &W.carts[i]; if (c->state == CART_INSERTED || (c->state == CART_FLYING && c->toSlot)) return i; }
	return -1;
}
static bool tube_busy(void) {
	if (CAP.state != CAP_IDLE) return true;
	for (int i = 0; i < W.ncart; i++) { const Cart *c = &W.carts[i]; if (c->state == CART_WAIT || c->state == CART_TUBE || (c->state == CART_FLYING && !c->toSlot)) return true; }
	return false;
}
static void send_back(int i) {   // out of the dock, up under the tube's mouth for the capsule
	Cart *c = &W.carts[i];
	if (c->state == CART_INSERTED) fw_eject();
	cart_fly(c, false);
}
static float ease(float u) { u = clampf(u, 0, 1); return u < 0.5f ? 2 * u * u : 1 - 2 * (1 - u) * (1 - u); }
static void tube_update(float dt) {
	if (hub_take_return()) { int d = docked_cart(); if (d >= 0 && W.carts[d].state == CART_INSERTED) send_back(d); }
	int w = hub_take();
	if (w >= 0 && w < W.ncart) wantFw = w;
	if (wantFw >= 0) {
		int d = docked_cart();
		bool fresh = wantFw == HUB_CART && hub_pending();   // (the hub's cartridge, with another firmware for it)
		if (d >= 0 && W.carts[d].fw == wantFw && !fresh) wantFw = -1;    // in already
		else if (d >= 0) { if (W.carts[d].state == CART_INSERTED) send_back(d); }   // what is in goes back first
		else if (!tube_busy() && W.carts[wantFw].state == CART_SHELF) {
			Cart *c = &W.carts[wantFw];
			if (wantFw == HUB_CART && hub_pending()) {
				hub_commit();
				make_cart_label(g_firmwares[HUB_CART], c->labelTex);
				make_cart_back(g_firmwares[HUB_CART], c->backTex);
			}
			c->state = CART_TUBE; c->hand = -1;
			CAP.state = CAP_DOWN; CAP.cart = wantFw; CAP.s = 1;
			wantFw = -1;
		}
	}
	float full = .76f + tubeLen / 2.45f, empty = .62f + tubeLen / 3.1f;   // (seconds along it)
	Cart *c = CAP.cart >= 0 ? &W.carts[CAP.cart] : NULL;
	switch (CAP.state) {
	case CAP_IDLE:
		CAP.s = 1; CAP.cart = -1;
		for (int i = 0; i < W.ncart; i++) if (W.carts[i].state == CART_WAIT) { CAP.state = CAP_FETCH; CAP.cart = i; break; }
		break;
	case CAP_DOWN:   // a cartridge on its way: at the mouth it drops out into the dock
		CAP.s -= dt / full;
		if (CAP.s <= 0) { CAP.s = 0; CAP.state = CAP_OPEN; CAP.wait = 0.45f; if (c) cart_fly(c, true); }
		break;
	case CAP_OPEN:
		CAP.wait -= dt;
		if (CAP.wait <= 0) { CAP.state = CAP_UP_EMPTY; CAP.cart = -1; }
		break;
	case CAP_UP_EMPTY:
		CAP.s += dt / empty;
		if (CAP.s >= 1) { CAP.s = 1; CAP.state = CAP_IDLE; }
		break;
	case CAP_FETCH:   // down empty for one waiting at the mouth, which it draws in
		CAP.s -= dt / empty;
		if (CAP.s <= 0) {
			CAP.s = 0; CAP.state = CAP_UP; CAP.wait = 0.35f;
			if (c && c->state == CART_WAIT) c->state = CART_TUBE;
			else { CAP.cart = -1; CAP.state = CAP_UP_EMPTY; }   // (taken out of the air meanwhile)
		}
		break;
	case CAP_UP:
		if (CAP.wait > 0) CAP.wait -= dt;
		else CAP.s += dt / full;
		if (CAP.s >= 1) {
			CAP.s = 1; CAP.state = CAP_IDLE;
			if (c && c->state == CART_TUBE) { c->state = CART_SHELF; c->pos = hub_port(); c->rot = shelfRot; }
			CAP.cart = -1;
		}
		break;
	}
	if (c && c->state == CART_TUBE) {   // riding in the capsule
		V3 tan, p = tube_at(cap_u(), &tan);
		Q4 q = tube_rotation(cap_u());
		if (CAP.state == CAP_UP && CAP.wait > 0) { c->pos = vlerp(c->pos, p, fminf(1, dt * 10)); c->rot = qslerp(c->rot, q, fminf(1, dt * 10)); }
		else { c->pos = p; c->rot = q; }
	}
}
// a hand at the hub screen: the laser and the trigger, or the mallet's head (or the bare hand) tapped on the glass;
// the stick pages it
static void hub_hand(int h, float dt, Haptic *hap) {
	const HandIn *H = &W.hands[h];
	bool trig = H->trigger > 0.55f, edge = trig && !hubTrigWas[h];
	hubTrigWas[h] = trig;
	bool lz = W.laserKind[h] == LZ_SHELF;
	if (lz) {
		float u = (W.laserIdx[h] >> 12) / 4096.0f, v = (W.laserIdx[h] & 4095) / 4095.0f;
		hub_point(h, u, v, true);
		if (edge) { hub_tap(u, v); buzz(hap, 0.3f, 0.02f); }
		float st = fabsf(H->stickY) > fabsf(H->stickX) ? -H->stickY : H->stickX;
		if (fabsf(st) > 0.6f) {
			hubStick[h] -= dt;
			if (hubStick[h] <= 0) { hub_scroll(st > 0 ? 1 : -1); hubStick[h] = 0.35f; buzz(hap, 0.15f, 0.01f); }
		} else hubStick[h] = 0;
	}
	V3 p = W.empty[h] ? H->gripPos : W.tip[h];
	V3 l = qrot(qconj(hub_q()), vsub(p, hub_c()));
	float u = l.x / (HUB_SW * shelfScale) + 0.5f, v = 0.5f - l.y / (HUB_SH * shelfScale);
	bool over = u >= 0 && u <= 1 && v >= 0 && v <= 1;
	if (over && l.z < 0.03f && l.z > -0.12f) {
		if (pokeArm[h]) { hub_tap(u, v); buzz(hap, 0.5f, 0.03f); pokeArm[h] = false; }
	} else if (!over || l.z > 0.06f) pokeArm[h] = true;
	if (!lz) hub_point(h, u, v, over && l.z < 0.30f && l.z > -0.12f);
}

// moving with real hands (no sticks): an empty hand pointing at the floor, pinched and held, shows where; let go to go there
static bool in_busy(int h); static bool in_near(int h); static void in_init(void); static void in_place(void);
static bool stand_held(int h);
static bool in_grabbed(int h);
static bool trim_input(int h);
static bool trimming[2];
static void in_grab_update(float dt,Haptic *out); static void in_update(float dt, Haptic *out); static void in_draw(void);   // (Meridian, the Loom, the Swarm: instruments.inc)
static struct { float hold; bool on, ok, armed; V3 at; } TELE[2];
// a clear way there at waist height (no wall, no table in between), and not too far
static bool tele_clear(V3 from, V3 to) {
	V3 d = vsub(to, from); d.y = 0;
	float L = vlen(d);
	if (L > 4.5f) return false;
	for (float t = 0.3f; t < L; t += 0.2f) {
		V3 p = vadd(v3(from.x, 0.9f, from.z), vmul(d, t / L));
		if (room_box_hits(p, qident(), v3(0.12f, 0.5f, 0.12f), 1)) return false;
	}
	return !room_box_hits(v3(to.x, 0.9f, to.z), qident(), v3(0.2f, 0.5f, 0.2f), 1);
}
// A palm-up pinch anchors a short analog walking stick in tracking space.
// A downward pinch selects a floor target. Tracking loss cancels both.
static struct {bool walk, blocked, pinch, tracked, started; V3 anchor;} MOVE[2];
static void mallet_away(int h);
static void tele_update(float dt){
	for(int h=0;h<2;h++){
		const HandIn *H=W.hands+h;
		bool tracked=H->valid&&H->tracked;
		bool pinch=tracked&&H->trigger>(MOVE[h].pinch?.37f:.65f);
		bool fresh=pinch&&!MOVE[h].pinch;
		if(tracked&&!MOVE[h].tracked){
			if(!MOVE[h].started&&!W.empty[h])mallet_away(h);
			MOVE[h].started=true;
			MOVE[h].blocked=pinch;
		}
		MOVE[h].tracked=tracked;
		MOVE[h].pinch=pinch;
		if(trimming[h]||!tracked||holding(h)||pb_carrying(h)||ball_in(h)>=0||walker_in(h)>=0||
		   W.grabEnc[h]>=0||W.grabDial[h]>=0||in_busy(h)){
			memset(TELE+h,0,sizeof TELE[h]);
			MOVE[h].walk=false;MOVE[h].blocked=pinch;
			if(moving_hand==h)moving_hand=-1;
			continue;
		}
		if(!pinch)MOVE[h].blocked=false;
		if(!W.empty[h]||MOVE[h].blocked||(moving_hand>=0&&moving_hand!=h))continue;
		V3 palm=qrot(H->gripRot,v3(0,-1,0));
		V3 d=qrot(H->aimRot,v3(0,0,-1));
		bool direct=near_enc(H,finger(H))>=0||ball_near(finger(H))>=0||dial_near(finger(H))>=0||in_near(h)||pb_hover(h)>=0;
		if(fresh&&!direct&&W.laserKind[h]!=LZ_PATCH){
			if(palm.y>.54f){
				MOVE[h].walk=true; moving_hand=h; MOVE[h].anchor=H->joint[0];
			}else if(d.y<-.12f && W.laserKind[h]==LZ_NONE){
				TELE[h].armed=true; moving_hand=h;
			}
		}
		if(MOVE[h].walk){
			if(!pinch||palm.y<.08f){MOVE[h].walk=false;moving_hand=-1;continue;}
			V3 delta=vsub(H->joint[0],MOVE[h].anchor); delta.y=0;
			float len=vlen(delta);
			if(len>.32f){MOVE[h].walk=false;moving_hand=-1;continue;}
			float speed=1.18f*clampf((len-.022f)/.095f,0,1);
			V3 step=vmul(delta,speed*fminf(dt,.045f)/fmaxf(len,.001f));
			V3 here=gHeadW;
			float x=room_step(here,0,step.x); here.x+=x;
			V3 actual=v3(x,0,room_step(here,1,step.z));
			W.rigPos=vadd(W.rigPos,actual);
			MOVE[h].anchor=vadd(MOVE[h].anchor,actual);
			continue;
		}
		if(!TELE[h].armed)continue;
		if(pinch){
			TELE[h].hold+=dt;
			TELE[h].on=TELE[h].hold>.075f;
			float t=H->aimPos.y/fmaxf(-d.y,.05f);
			V3 target=vadd(H->aimPos,vmul(d,fminf(t,4.3f)));
			target.y=0;
			TELE[h].at=TELE[h].hold<=dt?target:vlerp(TELE[h].at,target,1-expf(-dt*22));
			TELE[h].ok=d.y<-.08f&&tele_clear(gHeadW,TELE[h].at);
		}else{
			if(TELE[h].hold>.18f&&TELE[h].ok&&d.y<-.05f&&tele_clear(gHeadW,TELE[h].at))
				W.rigPos=vadd(W.rigPos,v3(TELE[h].at.x-gHeadW.x,0,TELE[h].at.z-gHeadW.z));
			memset(TELE+h,0,sizeof TELE[h]); moving_hand=-1;
		}
	}
}
static void draw_tele(void){
	for(int h=0;h<2;h++){
		if(!TELE[h].on&&!MOVE[h].walk)continue;
		bool walk=MOVE[h].walk;
		Col c=walk||TELE[h].ok?hexcol(0x78e3ca,1):hexcol(0xec7851,1);
		V3 center=walk?vadd(MOVE[h].anchor,v3(0,.041f,0)):vadd(TELE[h].at,v3(0,.025f,0));
		float radius=walk?.105f:.205f;
		V3 point=walk?vadd(W.hands[h].joint[0],v3(0,.041f,0)):W.hands[h].aimPos;
		if(walk)point.y=center.y;
		draw_beam(point,center,c,.005f,.9f);
		V3 p=vadd(center,v3(radius,0,0));
		for(int k=1;k<=32;k++){
			float a=k*.19634954f;
			V3 next=vadd(center,v3(radius*cosf(a),0,radius*sinf(a)));
			draw_beam(p,next,c,walk?.004f:.012f,.95f);p=next;
		}
		gfx_draw(MESH_CYL,mtrs(walk?point:center,qident(),walk?v3(.026f,.006f,.026f):v3(.08f,.005f,.08f)),c,0,NULL,.83f);
	}
}
// a real hand, joint by joint: knuckles and bones
static V3 pulse_cursor(int h,V3 at);
static bool compact_hand(const HandIn *H){
	// Some input providers give only a point. Never put a palm at the tip.
	return vlen(vsub(H->joint[1],H->joint[10]))<.035f &&
	       vlen(vsub(H->joint[6],H->joint[21]))<.015f;
}
static void draw_tracked_hand(const HandIn *H, Col tint) {
	if(compact_hand(H))return;
	Col skin = hexcol(0xe6d6c4, 1);
	static const int chains[5][5] = { { 1, 2, 3, 4, 5 }, { 1, 6, 7, 8, 9 }, { 1, 11, 12, 13, 14 }, { 1, 16, 17, 18, 19 }, { 1, 21, 22, 23, 24 } };
	static const int tipOf[5] = { 5, 10, 15, 20, 25 };
	for (int f = 0; f < 5; f++) {
		for (int k = 1; k < 5; k++) draw_beam(H->joint[chains[f][k - 1]], H->joint[chains[f][k]], skin, k == 1 ? 0.016f : 0.017f, 0.12f);
		draw_beam(H->joint[chains[f][4]], H->joint[tipOf[f]], skin, 0.015f, 0.12f);
		for (int k = 2; k < 5; k++) gfx_draw(MESH_SPHERE, mtrs(H->joint[chains[f][k]], qident(), v3(0.019f, 0.019f, 0.019f)), skin, 0, NULL, 0.12f);
		gfx_draw(MESH_SPHERE, mtrs(H->joint[tipOf[f]], qident(), v3(0.016f, 0.016f, 0.016f)), f == 1 ? tint : skin, 0, NULL, f == 1 ? 0.5f : 0.12f);
	}
	gfx_draw(MESH_BOX, mtrs(H->joint[0], H->gripRot, v3(0.07f, 0.022f, 0.075f)), skin, 0, NULL, 0.12f);   // the palm
	gfx_draw(MESH_SPHERE, mtrs(H->joint[1], qident(), v3(0.04f, 0.03f, 0.04f)), tint, 0, NULL, 0.3f);    // the wrist
}
// put a mallet away (back on the rack): on the keys, it lies down there instead
static void mallet_away(int h) {
	if (W.empty[h]) return;
	if (drop_mallet(h)) return;
	hand_keys_up(h);
	W.empty[h] = true;
	for (int i = 0; i < MAX_HEADS; i++) W.head[h][i] = v3(0, 0, 0);
}
// the palm menu: turn a tracked hand's palm to your face and buttons float over it; poke them with the other hand
static bool sizeRequested;
enum { PM_TURNL, PM_TURNR, PM_ROOM, PM_HOME, PM_MALLETS, PM_HEIGHT, PM_SIZE, PM_N };
static const char *PM_NAME[PM_N] = { "< TURN", "TURN >", "ROOM", "HOME", "MALLETS", "STAND", "SIZE" };
#define PM_BW 0.050f
#define PM_BH 0.036f
static struct { int hand; float show; V3 c; Q4 q; bool in[PM_N]; float lit[PM_N]; unsigned tex; float open[2]; } PM = { -1 };
static V3 pm_poker(int o) { const HandIn *H = &W.hands[o]; return H->tracked ? H->joint[10] : W.tip[o]; }
static void pm_turn(float a) {
	Q4 rq = qaxis(v3(0, 1, 0), a);
	W.rigPos = vadd(gHeadW, qrot(rq, vsub(W.rigPos, gHeadW)));
	W.rigYaw += a;
}
static void palm_update(float dt, V3 headS, Q4 headQS, Haptic *out) {
	int m = -1;
	for (int h = 0; h < 2; h++) {
		const HandIn *H = &W.hands[h];
		if (!H->valid || !H->tracked) continue;
		V3 palmDir = qrot(H->gripRot, v3(0, -1, 0)), toHead = vnorm(vsub(gHeadW, H->joint[0]));
		if ((palmDir.y>.68f || vdot(palmDir,toHead)>(PM.hand==h?.4f:.60f)) && H->squeeze<.62f) { m = h; break; }
	}
	if (m >= 0) PM.hand = m;
	if(moving_hand>=0){PM.hand=-1;PM.show=0;memset(PM.in,0,sizeof PM.in);return;}
	PM.show += ((m >= 0 ? 1.0f : 0.0f) - PM.show) * fminf(1, dt * 10);
	if (PM.show < 0.05f) { PM.hand = -1; memset(PM.in, 0, sizeof PM.in); }
	for (int h = 0; h < 2; h++) {   // an open hand lets go of its mallet (a real hand: there's nothing in it to drop)
		const HandIn *H = &W.hands[h];
		bool open = H->valid && H->tracked && !W.empty[h] && H->squeeze < 0.12f && H->trigger < 0.25f && PM.hand != h;
		PM.open[h] = open ? PM.open[h] + dt : 0;
		if (PM.open[h] > 0.45f) { mallet_away(h); buzz(&out[h], 0.4f, 0.04f); PM.open[h] = 0; }
	}
	for (int i = 0; i < PM_N; i++) PM.lit[i] = fmaxf(0, PM.lit[i] - dt * 3);
	if (PM.hand < 0) return;
	const HandIn *H = &W.hands[PM.hand];
	V3 palm = H->joint[0];
	V3 to = vsub(gHeadW, palm);
	float yaw = atan2f(to.x, to.z), pitch = atan2f(-to.y, sqrtf(to.x * to.x + to.z * to.z));
	PM.q = qmul(qaxis(v3(0, 1, 0), yaw), qaxis(v3(1, 0, 0), pitch * 0.6f));
	PM.c = vadd(palm, vadd(v3(0, 0.11f, 0), vmul(vnorm(to), 0.03f)));
	if (PM.show < 0.8f) return;
	int o = 1 - PM.hand;
	if (!W.hands[o].valid) return;
	V3 l = qrot(qconj(PM.q), vsub(pm_poker(o), PM.c));
	for (int i = 0; i < PM_N; i++) {
		float x = (i - (PM_N - 1) * 0.5f) * (PM_BW + 0.006f);
		bool in = fabsf(l.x - x) < PM_BW / 2 && fabsf(l.y) < PM_BH / 2 && l.z < 0.015f && l.z > -0.03f;
		if (in && !PM.in[i]) {
			PM.lit[i] = 1;
			buzz(&out[o], 0.45f, 0.03f);
			switch (i) {
			case PM_TURNL: pm_turn((float)M_PI / 6); break;
			case PM_TURNR: pm_turn(-(float)M_PI / 6); break;
			case PM_ROOM: shared_next(); break;
			case PM_SIZE: sizeRequested=true; break;
            case PM_HEIGHT: toggle_height(headS.y); break;
            case PM_HOME: recentre(headS, headQS); break;
			case PM_MALLETS:
				if (!W.empty[0] || !W.empty[1]) { mallet_away(0); mallet_away(1); }
				else for (int h = 0; h < 2; h++) { W.empty[h] = false; for (int k = 0; k < MAX_HEADS; k++) W.head[h][k] = v3(0, 0, 0); }
				break;
			}
		}
		PM.in[i] = in;
	}
}
static void draw_palm(void) {
	if (PM.hand < 0 || PM.show < 0.05f) return;
	enum { TW = PM_N*128, TH = 96 };
    static bool showedRaised;
    if (!PM.tex || showedRaised!=W.raised) {
		static uint32_t px[TW * TH];
		Canvas c = { px, TW, TH };
		cv_clear(&c, rgb(0x1b2328));
		for (int i = 0; i < PM_N; i++) {
			cv_frame(&c, i * 128 + 4, 4, 120, TH - 8, rgb(0x5cc9b5));
			cv_text(&c, i==PM_HEIGHT && W.raised ? "SIT" : PM_NAME[i], i * 128 + 64, 36, 2, rgb(0xe9dfc6), 1);
		}
		showedRaised=W.raised;
        if(PM.tex) gfx_tex_update(PM.tex,TW,TH,px);
        else PM.tex = gfx_tex_create(TW, TH, px, false);
	}
	float a = PM.show;
	for (int i = 0; i < PM_N; i++) {
		float x = (i - (PM_N - 1) * 0.5f) * (PM_BW + 0.006f);
		V3 c = vadd(PM.c, qrot(PM.q, v3(x, 0, 0)));
		float uv[4] = { i / (float)PM_N, 0, (i + 1) / (float)PM_N, 1 };
		Col k = PM.lit[i] > 0 ? col(1, 1, 0.6f + 0.4f * (1 - PM.lit[i]), 1) : col(1, 1, 1, 1);
		gfx_draw(MESH_QUAD, mtrs(c, PM.q, v3(PM_BW * a, PM_BH * a, 1)), k, PM.tex, uv, 0.7f + 0.5f * PM.lit[i]);
	}
}
bool world_hand_empty(int hand) { return hand >= 0 && hand < 2 && W.empty[hand]; }

// the stick turns a knob, a dial or a pedal's knob only while that hand grips (at it, or pointing at it); otherwise a
// hand resting by a knob by chance takes nothing: the sticks walk and turn
static bool knob_stick(int h) {
	const HandIn *H = &W.hands[h];
	if (!H->valid || H->squeeze <= 0.6f) return false;
	return W.hoverEnc[h] >= 0 || W.grabEnc[h] >= 0 || W.hoverDial[h] >= 0 || W.grabDial[h] >= 0 || W.laserKind[h] == LZ_DIAL || pb_hover(h) >= 0 || in_busy(h);
}

// ---------------------------------------------------------------- each frame
#include "jam.h"
#include "avatar.inc"
#include "pass_loop.inc"
#include "start_menu.inc"
void world_update(float dt, const HandIn stageHands[2], V3 headPos, Q4 headRot, Haptic out[2]) {
	room_update(dt);
	memset(out, 0, sizeof(Haptic) * 2);
	// Keep physics, transport and audio running. Release playing contacts while
    // the menu owns input so selection cannot strike keys or move the rig.
    static const HandIn neutral[2]={0};
    if(start_update(stageHands,headPos,headRot,out))stageHands=neutral;
    if (!W.centred) recentre(headPos, headRot);
	W.blink += dt;
	// recentre on B / Y; cycle environment on A / X
	for (int h = 0; h < 2; h++) {
		bool u = stageHands[h].valid && stageHands[h].btnUpper;
		if (u && !W.upperWas[h]) recentre(headPos, headRot);
		W.upperWas[h] = u;
		bool lo = stageHands[h].valid && stageHands[h].btnLower;
		if (lo && !W.lowerWas[h]) { shared_next(); buzz(&out[h], 0.55f, 0.06f); }
		W.lowerWas[h] = lo;
	}
	if (room_get_env() != shelfEnv) {
		shelfEnv = room_get_env();
		place_shelf(); place_pc(); place_board(); in_place();
		// A room change can put a player who walked to a far wall outside the new room.
		V3 here = vadd(W.rigPos, qrot(qaxis(v3(0,1,0), W.rigYaw), headPos));
		memset(TELE,0,sizeof TELE);moving_hand=-1;MOVE[0].walk=MOVE[1].walk=false;
		if (!tele_clear(here, here)) recentre(headPos, headRot);
	}
	// move: the left stick, the way you face; turn: the right stick, unless it's turning a knob
	Q4 rig = qaxis(v3(0, 1, 0), W.rigYaw);
	{
		const HandIn *L = &stageHands[0];
		if (L->valid && (fabsf(L->stickX) > 0.15f || fabsf(L->stickY) > 0.15f) && !knob_stick(0) && W.laserKind[0] != LZ_WEB && W.laserKind[0] != LZ_SHELF) {
			float yaw = yaw_of(qmul(rig, headRot));
			V3 fwd = v3(-sinf(yaw), 0, -cosf(yaw)), right = v3(cosf(yaw), 0, -sinf(yaw));
			// Slide along walls with the stick. Physical head tracking is always one-to-one.
			V3 step = vmul(vadd(vmul(fwd, L->stickY), vmul(right, L->stickX)), 1.4f * fminf(dt,.06f));
			V3 here = vadd(W.rigPos, qrot(rig, headPos));
			float dx=room_step(here,0,step.x);
			W.rigPos.x+=dx; here.x+=dx;
			W.rigPos.z+=room_step(here,1,step.z);
		}
		const HandIn *R = &stageHands[1];
		// turning: in steps of 30 degrees, one for each flick of the stick (smooth turning makes people sick)
		float sxr = R->valid ? R->stickX : 0;
		bool free = !knob_stick(1) && W.laserKind[1] != LZ_SHELF && W.laserKind[1] != LZ_WEB;
		bool flick = fabsf(sxr) > 0.7f;
		bool turnOn = flick && !W.snapWas && free;
		if (fabsf(sxr) < 0.3f) W.snapWas = false;
		else if (flick) W.snapWas = true;
		if (turnOn) {
			float a = -(sxr > 0 ? 1 : -1) * (float)M_PI / 6;
			V3 headW = vadd(W.rigPos, qrot(rig, headPos));
			Q4 rq = qaxis(v3(0, 1, 0), a);
			W.rigPos = vadd(headW, qrot(rq, vsub(W.rigPos, headW)));
			W.rigYaw += a;
		}
		rig = qaxis(v3(0, 1, 0), W.rigYaw);
	}
	// the hands, in the world
	for (int h = 0; h < 2; h++) {
		HandIn w = stageHands[h];
		w.gripPos = vadd(W.rigPos, qrot(rig, w.gripPos)); w.gripRot = qmul(rig, w.gripRot);
		w.aimPos = vadd(W.rigPos, qrot(rig, w.aimPos)); w.aimRot = qmul(rig, w.aimRot);
		if (w.tracked) for (int j = 0; j < 26; j++) w.joint[j] = vadd(W.rigPos, qrot(rig, w.joint[j]));
		W.hands[h] = w;
	}
	gHeadW = vadd(W.rigPos, qrot(rig, headPos));
	for(int h=0;h<2;h++)trimming[h]=!in_busy(h)&&ball_in(h)<0&&!holding(h)&&!pb_carrying(h)&&walker_in(h)<0&&trim_input(h);
	tele_update(dt);
	palm_update(dt, headPos, headRot, out);
	rig = qaxis(v3(0, 1, 0), W.rigYaw);
	for (int h = 0; h < 2; h++) {   // (the menu may have turned or moved you: the hands again)
		HandIn w = stageHands[h];
		w.gripPos = vadd(W.rigPos, qrot(rig, w.gripPos)); w.gripRot = qmul(rig, w.gripRot);
		w.aimPos = vadd(W.rigPos, qrot(rig, w.aimPos)); w.aimRot = qmul(rig, w.aimRot);
		if (w.tracked) for (int j = 0; j < 26; j++) w.joint[j] = vadd(W.rigPos, qrot(rig, w.joint[j]));
		W.hands[h] = w;
	}
	if(moving_hand>=0){
		HandIn *moving=&W.hands[moving_hand];
		moving->trigger=moving->squeeze=0;
		W.laserKind[moving_hand]=LZ_NONE;
	}
	gHeadW = vadd(W.rigPos, qrot(rig, headPos));
    jam_track(dt,qmul(rig,headRot));
    pt_update(qmul(rig,headRot));
    scene_before(dt);
	in_grab_update(dt,out);
	for (int h = 0; h < 2; h++) {
		const HandIn *H = &W.hands[h];
		Haptic *hap = &out[h];
		if (!H->valid) {
			W.squeezeWas[h] = false;
			W.tipValid[h] = false;
			// let go of anything it held
			for (int k = 0; k < FM1_KEYS; k++) if (W.keyBy[k] & (1 << h)) { W.keyBy[k] &= (uint8_t)~(1 << h); if (!W.keyBy[k] && W.fw) W.fw->key(k, false, 0); }
			for (int b = 0; b < BTN_COUNT; b++) if (W.btnBy[b] & (1 << h)) { W.btnBy[b] &= (uint8_t)~(1 << h); if (!W.btnBy[b] && W.fw) W.fw->button(b, false); }
			if (holding(h)) release_cart(h);
			{ int bi = ball_in(h); if (bi >= 0) ball_fly(&W.balls[bi], ball_home(bi), false); }
			{ int wi = walker_in(h); if (wi >= 0) walker_fly(&W.walkers[wi], walker_home(wi), false); }
			W.grabDial[h] = W.hoverDial[h] = -1;
			W.shaking[h] = false;
			W.grabEnc[h] = W.hoverEnc[h] = W.rayEnc[h] = -1;
			W.laserKind[h] = LZ_NONE;
			pb_hand_lost(h);
			continue;
		}
		V3 tip = vadd(H->aimPos, qrot(H->aimRot, v3(0, 0, -MALLET_LEN)));
		if (W.empty[h]) tip = H->tracked ? H->joint[10] : finger(H);   // (no mallet: the index fingertip plays, a real one or the glove's)
		// the FM-1 is solid: the heads stop on it (keys pressed all the way), holding the mallet up off the hand's line.
		// (Only from above: a head that came in from the side or below goes on through, as it did.)
		float lift = 0;
		bool fromAbove = W.lifting[h];
		if (!W.empty[h]) for (int i = 0; i < MALLETS[W.mallet[h]].n; i++) {
			V3 d = to_dev(vadd(tip, qrot(H->aimRot, v3(head_x(W.mallet[h], i), 0, 0))));
			float f = floor_at(d.x, d.z);
			if (f > -1e8f) lift = fmaxf(lift, f + TIP_R - d.y);
			if (W.tipValid[h] && W.head[h][i].y != 0) {   // where the hand had it a frame ago: above the surface (off the FM-1: its top)
				V3 dp = to_dev(W.rawHead[h][i]);
				float fp = floor_at(dp.x, dp.z);
				if (dp.y + 0.005f >= (fp > -1e8f ? fp : 0.0f) + TIP_R) fromAbove = true;
			}
		}
		if (!fromAbove) lift = 0;
		W.lifting[h] = lift > 0;
		W.lift[h] = qrot(DQ, v3(0, lift, 0));
		if (!W.tipValid[h]) { W.prevTip[h] = tip; W.tip[h] = tip; W.tipValid[h] = true; }
		W.prevTip[h] = W.tip[h];
		W.tip[h] = vadd(tip, W.lift[h]);
		for (int i = 0; i < (W.empty[h] ? 1 : MALLETS[W.mallet[h]].n); i++) {
			V3 hp = W.empty[h] ? tip : vadd(tip, qrot(H->aimRot, v3(head_x(W.mallet[h], i), 0, 0)));
			W.prevRawHead[h][i] = W.tipValid[h] && W.head[h][i].y != 0 ? W.rawHead[h][i] : hp;
			W.rawHead[h][i] = hp;
			hp = vadd(hp, W.lift[h]);
			W.prevHead[h][i] = W.tipValid[h] && W.head[h][i].y != 0 ? W.head[h][i] : hp;
			W.head[h][i] = hp;
		}
		bool localKnob = W.grabEnc[h]>=0 || near_enc(H,tip)>=0;
		bool sq = H->squeeze > (W.squeezeWas[h]?.39f:.58f) ||
		          ((localKnob || (H->tracked && (ball_in(h)>=0 || ball_near(finger(H))>=0 || W.grabDial[h]>=0 || dial_near(finger(H))>=0))) && H->trigger > ((W.grabEnc[h]>=0||ball_in(h)>=0)?.40f:.72f)), sqEdge = sq && !W.squeezeWas[h], sqUp = !sq && W.squeezeWas[h];
        bool toss=H->toss||(!H->tracked&&H->squeeze>.69f&&H->trigger>.8f);
        bool tossEdge=toss&&!throwPressed[h];throwPressed[h]=toss;
        if(jamState==3&&!startCard.open){
            if(sqEdge&&catch_stick(h)){buzz(hap,.4f,.03f);W.squeezeWas[h]=true;continue;}
            if(tossEdge){launch_prop(h,out);W.squeezeWas[h]=sq;continue;}
        }
		W.squeezeWas[h] = sq;
		bool held = holding(h);
		int wk = walker_in(h);
		if(trimming[h]||stand_held(h)){W.laserKind[h]=LZ_NONE;hub_point(h,0,0,false);continue;}
		if (pb_carrying(h)) {   // carrying a pedal: let go over a slot to set it there
			W.rayEnc[h] = W.hoverEnc[h] = W.grabEnc[h] = W.hoverDial[h] = W.grabDial[h] = -1;
			W.laserKind[h] = LZ_NONE;
			pb_carry_update(h);
			if (sqUp) pb_put_down(h);
		} else if (ball_in(h) >= 0 || wk >= 0) {   // carrying a ball or a walker
			W.rayEnc[h] = W.hoverEnc[h] = W.grabEnc[h] = W.hoverDial[h] = W.grabDial[h] = -1;
			W.btnNear[h] = false;
			laser_update(h, hap);
			if (wk >= 0) {   // twist the wrist (or push the stick) to wind it
				Walker *w = &W.walkers[wk];
				V3 fwd = qrot(H->gripRot, v3(0, 0, -1)), up = qrot(H->gripRot, v3(0, 1, 0));
				float a = atan2f(vdot(vcross(W.prevUp[h], up), fwd), vdot(W.prevUp[h], up));
				W.prevUp[h] = up;
				W.twistAcc[h] += fabsf(a);
				int clicks = 0;
				while (W.twistAcc[h] >= (float)M_PI / 10) { W.twistAcc[h] -= (float)M_PI / 10; clicks++; }
				if (fabsf(H->stickX) > 0.55f) { W.stickRepeat[h] -= dt; if (W.stickRepeat[h] <= 0) { clicks++; W.stickRepeat[h] = 0.1f; } }
				for (; clicks > 0; clicks--) if (w->wind < 64) { w->wind = w->wind < 12 ? 16 : w->wind + 4; w->keyAng += 0.6f; buzz(hap, 0.22f, 0.01f); }
			}
			if (sqUp) { if (wk >= 0) walker_release(h); else ball_release(h, dt); }
		} else if (held) {
			W.rayEnc[h] = -1;
			laser_update(h, hap);
			if (sqUp && !laser_drop_cart(h)) release_cart(h);
		} else {
			W.hoverEnc[h] = W.grabEnc[h] >= 0 ? W.grabEnc[h] : near_enc(H, tip);
			W.hoverDial[h] = W.grabDial[h] >= 0 ? W.grabDial[h] : dial_near(finger(H)) >= 0 ? dial_near(finger(H)) : dial_near(tip);
			if (W.hoverDial[h] >= 0) W.hoverEnc[h] = -1;
			{   // the settings button: a grip at it, or the mallet's head tapping it, opens or shuts the panel
				bool nearG = vlen(vsub(finger(H), panel_btn())) < 0.07f, nearT = vlen(vsub(tip, panel_btn())) < 0.04f;
				if (nearT && !sqEdge && !W.btnNear[h]) { W.panelOpen = !W.panelOpen; buzz(hap, 0.4f, 0.03f); }
				W.btnNear[h] = nearT || nearG;
			}
			laser_update(h, hap);
            if(W.laserKind[h]==LZ_PATCH && !in_grabbed(h) && W.grabDial[h]<0 && pb_hover(h)<0){
                if(patchFresh[h])patch_action(h,W.laserIdx[h],hap);
                sqEdge=false;
            }
            pc_input(h, dt, hap);
            V3 stopLocal=qrot(qconj(hub_q()),vsub(finger(H),stop_pos()));
            bool stopNear=fabsf(stopLocal.x)<.20f*shelfScale && fabsf(stopLocal.y)<.064f*shelfScale && fabsf(stopLocal.z)<.055f;
            bool stopPress=sq||H->trigger>.55f;
            if(!stopDown[h] && stopPress && (W.laserKind[h]==LZ_ROOM_STOP||stopNear)){
                room_stop_toggle();
                buzz(hap,.8f,.06f);
                sqEdge=false;
            }
            stopDown[h]=stopPress;
            W.rayEnc[h] = W.hoverEnc[h] < 0 && W.laserKind[h] == LZ_NONE ? ray_enc(H) : -1;
			if (sqEdge && W.hoverEnc[h]>=0 && !in_busy(h) && W.hoverDial[h]<0) {
				W.grabEnc[h]=W.hoverEnc[h]; W.encMode[h]=0; W.encRoll[h]=0;
				W.encY[h]=finger(H).y; W.prevUp[h]=qrot(H->gripRot,v3(0,1,0));
				W.twistAcc[h]=0; buzz(hap,.23f,.015f);
			} else if (sqEdge && !in_busy(h) && !in_near(h)) {
				int e = W.hoverEnc[h] >= 0 ? W.hoverEnc[h] : W.rayEnc[h];
				int rm = rack_near(finger(H));
				if (rm < 0 && W.laserKind[h] == LZ_MALLET) rm = W.laserIdx[h];
				if (rm >= 0 && rm == W.mallet[h] && !W.empty[h]) rm = 0;   // its own place on the rack: put it back, take the single one
				int bn = ball_near(finger(H));
				if (bn < 0 && W.laserKind[h] == LZ_BALL) bn = W.laserIdx[h];
				int wn = walker_near(finger(H));
				if (wn < 0 && W.laserKind[h] == LZ_WALKER) wn = W.laserIdx[h];
				int dn = W.hoverDial[h] >= 0 ? W.hoverDial[h] : W.laserKind[h] == LZ_DIAL ? W.laserIdx[h] : -1;
				int dr = drop_near(finger(H));
				if (drop_mallet(h)) {   // resting on the keys: let go of the mallet, it stays lying there holding them
					buzz(hap, 0.45f, 0.04f);
				} else if (dr >= 0) {   // a mallet lying on the keys: take it up (the keys go up)
					take_drop(h, dr);
					buzz(hap, 0.5f, 0.05f);
				} else if (pb_grab(h, hap)) {   // a pedal's knob, or a pedal to move
					W.laserKind[h] = LZ_NONE;
				} else if (vlen(vsub(finger(H), panel_btn())) < 0.07f || W.laserKind[h] == LZ_PANELBTN) {   // the settings button
					W.panelOpen = !W.panelOpen;
					buzz(hap, 0.4f, 0.03f);
				} else if (dn >= 0) {   // a dial: hold and twist (CLEAR: sends every ball and walker home)
					if (dn == SET_CLEAR) { toys_home(); drops_clear(); buzz(hap, 0.5f, 0.05f); }
					else { W.grabDial[h] = dn; W.encY[h]=finger(H).y; W.prevUp[h] = qrot(H->gripRot, v3(0, 1, 0)); W.twistAcc[h] = 0; buzz(hap, 0.3f, 0.02f); }
				} else if (wn >= 0 && W.hoverEnc[h] < 0) {   // take a walker
					walker_grab(h, wn);
					W.laserKind[h] = LZ_NONE;
					buzz(hap, 0.35f, 0.03f);
				} else if (bn >= 0 && W.hoverEnc[h] < 0) {   // take a ball
					ball_grab(h, bn);
					W.laserKind[h] = LZ_NONE;
					buzz(hap, 0.35f, 0.03f);
				} else if (W.laserKind[h] == LZ_CART && rm < 0 && W.hoverEnc[h] < 0) {
					laser_grab_cart(h, W.laserIdx[h]);
					W.laserKind[h] = LZ_NONE;
					buzz(hap, 0.4f, 0.04f);
				} else if (rm >= 0 && (rm != W.mallet[h] || W.empty[h]) && !holding(h)) {   // take that mallet (the one in the hand goes back on the rack)
					for (int k = 0; k < FM1_KEYS; k++) if (W.keyBy[k] & (1 << h)) { W.keyBy[k] &= (uint8_t)~(1 << h); if (!W.keyBy[k] && W.fw) W.fw->key(k, false, 0); }
					W.mallet[h] = rm; W.empty[h] = false;
					for (int i = 0; i < MAX_HEADS; i++) W.head[h][i] = v3(0, 0, 0);
					buzz(hap, 0.5f, 0.05f);
				} else if (!try_grab_cart(h) && e >= 0) {
					W.grabEnc[h] = e;
					W.encMode[h]=0; W.encRoll[h]=0; W.encY[h]=finger(H).y;
					W.prevUp[h] = qrot(H->gripRot, v3(0, 1, 0));
					W.twistAcc[h] = 0;
					buzz(hap, 0.3f, 0.02f);
				} else if (!holding(h) && W.grabEnc[h] < 0 && body_at(H->gripPos)) {   // the FM-1's body: hold on and shake it
					W.shaking[h] = true;
					W.shakeP[h] = to_dev(H->gripPos); W.shakeV[h] = v3(0, 0, 0);
					buzz(hap, 0.3f, 0.03f);
				} else if (!W.empty[h] && !H->tracked && W.laserKind[h] == LZ_NONE && !in_near(h)) {   // gripping nothing: put the mallet away
					mallet_away(h);
					buzz(hap, 0.4f, 0.04f);
				}
			}
			if (sqUp) { W.grabEnc[h] = -1; W.grabDial[h] = -1; W.shaking[h] = false; }
			if (W.shaking[h] && sq) shake_update(h, dt, hap);
			if (W.grabDial[h] >= 0 && sq) {   // a settings dial held: the wrist turns it
				V3 fwd = qrot(H->gripRot, v3(0, 0, -1)), up = qrot(H->gripRot, v3(0, 1, 0));
				float a = atan2f(vdot(vcross(W.prevUp[h], up), fwd), vdot(W.prevUp[h], up));
				W.prevUp[h] = up;
				W.twistAcc[h] += DIAL_SIGN*a;
				float dy=finger(H).y-W.encY[h];
				int clicks=(int)(dy/.018f);
				if(clicks){
					dial_turn(W.grabDial[h],(int)clampf(clicks,-6,6),hap);
					W.encY[h]=finger(H).y;W.twistAcc[h]=0;
				}
				const float det = (float)M_PI / 10;
				while (W.twistAcc[h] >= det) { W.twistAcc[h] -= det; dial_turn(W.grabDial[h], 1, hap); }
				while (W.twistAcc[h] <= -det) { W.twistAcc[h] += det; dial_turn(W.grabDial[h], -1, hap); }
			}
			{   // the stick turns a dial you're at (or pointing at)
				int dn = W.hoverDial[h] >= 0 ? W.hoverDial[h] : W.laserKind[h] == LZ_DIAL ? W.laserIdx[h] : -1;
				if (dn >= 0 && W.hoverEnc[h] < 0 && H->squeeze > 0.6f && fabsf(H->stickX) > 0.55f) {
					W.stickRepeat[h] -= dt;
					if (W.stickRepeat[h] <= 0) { dial_turn(dn, DIAL_SIGN*H->stickX > 0 ? 1 : -1, hap); W.stickRepeat[h] = fabsf(H->stickX) > 0.95f ? 0.06f : 0.16f; }
				}
			}
			if (W.grabEnc[h] >= 0) {   // twist the wrist: the roll about the controller's own forward axis
				V3 fwd = qrot(H->gripRot, v3(0, 0, -1)), up = qrot(H->gripRot, v3(0, 1, 0));
				float a = atan2f(vdot(vcross(W.prevUp[h], up), fwd), vdot(W.prevUp[h], up));
				W.prevUp[h] = up;
				// Lock to the first deliberate motion to avoid adding roll during a drag.
				float dy = finger(H).y - W.encY[h];
				W.encRoll[h]+=DIAL_SIGN*a;
				if (!W.encMode[h]) {
					if (fabsf(dy)>.012f) W.encMode[h]=1;
					else if (fabsf(W.encRoll[h])>.14f) W.encMode[h]=2;
				}
				if (W.encMode[h]) {
					W.twistAcc[h] += W.encMode[h]==1 ? dy*25.f : W.encRoll[h];
					W.encY[h]=finger(H).y; W.encRoll[h]=0;
				}
				const float det = (float)M_PI / 10;
				while (W.twistAcc[h] >= det) { W.twistAcc[h] -= det; turn(W.grabEnc[h], 1, hap); }
				while (W.twistAcc[h] <= -det) { W.twistAcc[h] += det; turn(W.grabEnc[h], -1, hap); }
			}
			// the thumbstick turns the knob you're near (or holding)
			int e = W.hoverEnc[h] >= 0 ? W.hoverEnc[h] : W.grabEnc[h];
			if (e >= 0 && H->squeeze > 0.6f && fabsf(H->stickX) > 0.55f) {
				W.stickRepeat[h] -= dt;
				if (W.stickRepeat[h] <= 0) { turn(e, DIAL_SIGN*H->stickX > 0 ? 1 : -1, hap); W.stickRepeat[h] = fabsf(H->stickX) > 0.95f ? 0.06f : 0.16f; }
			} else W.stickRepeat[h] = 0;
			if(W.grabEnc[h]<0 && !in_busy(h)){
				press_keys(h, dt, hap);
				press_buttons(h, tip, W.prevTip[h], hap);
			} else {
				for(int k=0;k<FM1_KEYS;k++) if(W.keyBy[k]&(1<<h)){
					W.keyBy[k]&=~(1<<h); if(!W.keyBy[k] && W.fw)W.fw->key(k,false,0);
				}
				for(int b=0;b<BTN_COUNT;b++) if(W.btnBy[b]&(1<<h)){
					W.btnBy[b]&=~(1<<h); if(!W.btnBy[b] && W.fw)W.fw->button(b,false);
				}
			}
			pb_hand(h, sq, sqUp, dt, hap, W.tip[h]);
			hub_hand(h, dt, hap);
		}
		if (!W.hands[h].valid || holding(h) || ball_in(h) >= 0 || walker_in(h) >= 0) hub_point(h, 0, 0, false);
	}
	in_update(dt,out);
	for (int i = 0; i < W.ndrop; i++) W.drops[i].t = fminf(1, W.drops[i].t + dt / 0.25f);
	drops_sync();
	W.clock += dt;
	carts_update(dt);
	tube_update(dt);
	hub_frame(dt);
	balls_update(dt,out);
    scene_finish(dt,out);
	walkers_update(dt);
	pc_update(dt);
	pb_update(dt);
	W.panelAnim += ((W.panelOpen ? 1.0f : 0.0f) - W.panelAnim) * fminf(1, dt * 12);
	// the firmware's frame, its screen and its lights
	for (int k = 0; k < FM1_KEYS; k++) {
		float rate = W.keyBy[k] ? 42 + 65 * W.impact[k] : 26;
		W.keyAnim[k] += (((W.keyBy[k]||(sharedKeys&(1u<<k))) ? 1.0f : 0.0f) - W.keyAnim[k]) * (1 - expf(-dt * rate));
		W.impact[k] *= expf(-dt * 9);
	}
	for (int b = 0; b < BTN_COUNT; b++) W.btnAnim[b] += (((W.btnBy[b]||(sharedButtons&(1u<<b))) ? 1.0f : 0.0f) - W.btnAnim[b]) * fminf(1, dt * 30);
	Canvas sc = { W.screenPx, SCREEN_W, SCREEN_H };
	if (W.fw) {
		W.fw->update(dt);
		W.fw->draw(W.screenPx);
		memset(&W.lights, 0, sizeof W.lights);
		W.fw->lights(&W.lights);
	} else {
		cv_clear(&sc, rgb(0x05090c));
		cv_text(&sc, "NO FIRMWARE", 120, 80, 2, rgb(0x5cc9b5), 1);
		if (fmodf(W.blink, 1.2f) < 0.8f) cv_text(&sc, "INSERT A CARTRIDGE", 120, 124, 1, rgb(0xe9dfc6), 1);
		cv_text(&sc, "THE HUB SCREEN IS ON", 120, 160, 1, rgb(0x8fa3a8), 1);
		cv_text(&sc, shelfLeft ? "<<<  YOUR LEFT" : "YOUR RIGHT  >>>", 120, 178, 1, rgb(0x8fa3a8), 1);
	}
	if (W.masterShow > 0) {   // MASTER: a bar over the screen for a moment
		W.masterShow -= dt;
		cv_rect(&sc, 30, 196, 180, 34, rgba(0x05090c, 220));
		cv_frame(&sc, 30, 196, 180, 34, rgb(0x5cc9b5));
		cv_text(&sc, "MASTER", 38, 202, 1, rgb(0xe9dfc6), 0);
		cv_rect(&sc, 96, 206, (int)(104 * W.master), 14, rgb(0xf08a5d));
	}
	gfx_tex_update(W.screenTex, SCREEN_W, SCREEN_H, W.screenPx);
}

// the audio thread: the firmware's sound at the world's 32 kHz, at MASTER's level
#define WORLD_RATE 32000
static float masterGain = -1;
#include "pulse.inc"
#include "chop.inc"
// render_audio delivers at most 256 frames. Sum dry sources before looping.
static void route_board(int16_t *out,int frames){
	float dry[512];
	mi_split(out,frames,dry);
	pulse_audio(out,dry,frames);
    cut_audio(out,frames);
	fx_process(out,frames);
	for(int j=0;j<2*frames;j++){
		float x=out[j]+dry[j];
		out[j]=isfinite(x)?(int16_t)clampf(x,-32768,32767):0;
	}
}
#include "avatar_drum.inc"
static void render_audio(int16_t *out,int frames) {
	memset(out,0,frames*2*sizeof *out);
	static int16_t src[(4096 + 2) * 2];
	bool locked=pthread_mutex_trylock(&W.audioLock)==0;
	const Firmware *f = locked?W.fw:NULL;
	if (!f) {   // no cartridge: the room's other instruments still play
		if(locked){ W.rsFw=NULL; pthread_mutex_unlock(&W.audioLock); }
		route_board(out,frames);
		agent_process(out,frames);
		tape_process(out, frames);
		agent_monitor(out,frames);
		return;
	}
	if (W.rsFw != f) { masterGain = -1; W.rsFw = f; W.rsPos = 0; memset(W.rsPrev, 0, sizeof W.rsPrev); }
	int rate = f->rate > 0 ? f->rate : WORLD_RATE;
	if (rate == WORLD_RATE) f->audio(out, frames);
	else {
		// Integer phase keeps the source clock exact across variable AAudio callback sizes.
		// Carry the entire filter history across callback boundaries.
		int done = 0;
		while (done < frames) {
			int n_out = frames - done;
			int cap = (int)(4000LL * WORLD_RATE / rate);
			if (n_out > cap) n_out = cap;
			int end = W.rsPos + n_out * rate, need = end / WORLD_RATE;
			memcpy(src, W.rsPrev, sizeof W.rsPrev);
			if (need) { memset(src+2*CART_TAPS,0,need*4); f->audio(src+2*CART_TAPS,need); }
			for (int i = 0; i < n_out; i++) {
				int phase = W.rsPos + i * rate, j = phase / WORLD_RATE;
				if(rate==44100){
                    cart_filter_frame(src+2*j,phase%WORLD_RATE,out+2*(done+i));
                    continue;
                }
                float a = (phase % WORLD_RATE) / (float)WORLD_RATE;
				for (int ch = 0; ch < 2; ch++) {
					const int16_t *x = src + (CART_TAPS-4+j) * 2 + ch;
					float b = x[2], c = x[4], m = 0.5f * (c - x[0]), n = 0.5f * (x[6] - b);
					float y = b + a * (m + a * (3*(c-b) - 2*m - n + a*(2*(b-c) + m + n)));
					out[(done+i)*2+ch] = (int16_t)clampf(y, -32768, 32767);
				}
			}
			W.rsPos = end % WORLD_RATE;
			memcpy(W.rsPrev, src + need * 2, sizeof W.rsPrev);
			done += n_out;
		}
	}
	bool own=f->ownsMaster;
	pthread_mutex_unlock(&W.audioLock);
	if (!own) {
		float value=atomic_load(&W.master);
		float g = value * value * 1.6f;   // (a rough taper; 0.75 is about unity)
		if (masterGain < 0) masterGain = g;
		for (int i = 0; i < frames; ++i) {
			masterGain += (g - masterGain) * 0.005f;
			float l = out[2*i] * masterGain, r = out[2*i+1] * masterGain;
			// Stereo-linked soft knee leaves quieter signals and the stereo balance intact.
			float peak = fmaxf(fabsf(l), fabsf(r)), scale = 1;
			if (peak > 28000) {
				float excess = peak - 28000;
				scale = (28000 + 4767 * excess / (4767 + excess)) / peak;
			}
			out[2*i] = (int16_t)(l * scale);
			out[2*i+1] = (int16_t)(r * scale);
		}
	}
	route_board(out,frames);
	agent_process(out,frames);
	tape_process(out, frames);
	agent_monitor(out,frames);   // and the tape deck
}

// AAudio can request a short tail or a large callback. Feed the DSP complete
// 32-frame grains, including the last one, and retain unconsumed stereo frames.
void world_audio(int16_t *out,int frames){
    bool liveBus=jamState==3;
    mi_jam_mode(liveBus);
	static OutputGuard guard={.gain=1,.limit=1};
    static OutputGuard cloudGuard={.gain=1,.limit=1};
    static bool previouslyLive;
    if(liveBus&&!previouslyLive)cloudGuard=(OutputGuard){.gain=1,.limit=1};
    previouslyLive=liveBus;
	static int16_t tail[64];
	static int left;
	while(frames>0){
		int n;
		if(left){
			n=frames<left?frames:left;
			memcpy(out,tail+2*(32-left),n*4);
			left-=n;
		}else if(frames<32){
			render_audio(tail,32); left=32; continue;
		}else{
			n=frames>256?256:frames-frames%32;
			render_audio(out,n);
		}
		strike_mix(out,n);
        guard_process(&guard,out,n);
        static float roomGain=1.f;
        bool quiet=atomic_load(&roomQuiet);
        if(quiet||roomGain<1.f)for(int i=0;i<n;i++){
            roomGain=clampf(roomGain+(quiet?-1.f:1.f)/192.f,0,1);
            out[i*2]=(int16_t)(out[i*2]*roomGain);
            out[i*2+1]=(int16_t)(out[i*2+1]*roomGain);
        }
		if(liveBus)pt_mix(out,n);
        jam_audio(out,n,quiet);
        if(liveBus){
            mi_jam_mix(out,n);
            guard_process(&cloudGuard,out,n);
            if(quiet)for(int j=0;j<n*2;j++)out[j]=(int16_t)(roomGain*out[j]);
        }
        out+=n*2; frames-=n;
	}
}

static void mix_file(bool save);
void world_pause(void) {
    jam_stop();
    mix_file(true);
	beat_file(true);
	pb_save();
	// a cartridge's work is kept when the app goes away: halt saves it, boot loads it
	if (W.fw) {
		for (int k = 0; k < FM1_KEYS; k++) if (W.keyBy[k]) { W.keyBy[k] = 0; W.fw->key(k, false, 0); }
		if (W.fw->suspend) {
			pthread_mutex_lock(&W.audioLock);
			W.fw->suspend();
			pthread_mutex_unlock(&W.audioLock);
		} else { W.fw->button(BTN_SAVE, true); W.fw->button(BTN_SAVE, false); }
	}
}

V3 world_target(int kind, int idx) {
	if (kind == TGT_KEY) {
		float x0, x1, z0, z1, top; key_rect(idx, &x0, &x1, &z0, &z1, &top);
		return dev(v3((x0 + x1) / 2, top, (z0 + z1) / 2 + 0.03f));
	}
	if (kind == TGT_BUTTON) { float x, z, w, d; btn_rect(idx, &x, &z, &w, &d); return dev(v3(x, BTN_TOP, z)); }
	if (kind == TGT_ENCODER) return dev(v3(ENC_POS[idx].x, 0.09f, ENC_POS[idx].z));
	if (kind == TGT_SLOT) return vadd(slot_pos(), qrot(DQ, v3(0, CART_SINK + 0.03f, 0)));
	if (kind == TGT_SHELF_CART) return vadd(hub_c(), qrot(hub_q(), v3(0, 0, 0.40f)));   // (before the hub screen, not touching it)
	return W.carts[idx].pos;
}
void world_debug_toys(int walkers, int sync, int openPanel) {   // walkers on the keys, the balls synced, the panel open
	if (sync >= 0) { W.set[SET_SYNC] = sync; W.panelDirty = true; }
	W.panelOpen = openPanel != 0;
	for (int i = 0; i < walkers && i < NWALKERS; i++) {
		float zw = (WHITE_Z0 + WHITE_Z1) / 2, zb = (BLACK_Z0 + BLACK_Z1) / 2;
		W.walkers[i].wind = 64;
		walker_place(&W.walkers[i], v3((i - 1) * 6 * WSTEP, KEY_TOP, i == 1 ? zb : zw), i & 1 ? -1 : 1);
	}
}
void world_debug_balls(int n) {   // drop n balls over the keys at once (-n: straight down, each on one key)
	float x0, x1, z0, z1; ball_zone(&x0, &x1, &z0, &z1);
	bool straight = n < 0; if (straight) n = -n;
	for (int i = 0; i < n && i < NBALLS; i++) {
		Ball *b = &W.balls[i];
		b->p = dev(v3(x0 + (x1 - x0) * (0.12f + 0.15f * i), KEY_TOP + 0.12f + 0.07f * i, (z0 + z1) / 2 + (i & 1 ? 0.03f : -0.03f)));
		ball_bounce(b, straight ? v3(0, 0, 0) : v3(0.15f * (i & 1 ? 1 : -1), 0, 0.05f));
	}
}
int world_debug_laser(int hand) { return W.laserKind[hand] * 100 + W.laserIdx[hand]; }
void world_debug_mallet(int hand, int kind) { if (hand >= 0 && hand < 2 && kind >= 0 && kind < NMALLETS) W.mallet[hand] = kind; }
void world_debug_insert(int cart) { if (cart >= 0 && cart < W.ncart) wantFw = cart; }   // (down the tube, as if chosen on the screen)
const char *world_debug_hub(const char *id) { return hub_debug_pick(id); }
void world_debug_hubtap(float u, float v) { hub_tap(u, v); }

// ---------------------------------------------------------------- drawing
// a box in device space (centre, size, turned by q within the device)
static void dbox(V3 c, Q4 q, V3 s, Col col, float emit) { gfx_draw(MESH_BOX, mtrs(dev(c), dq(q), s), col, 0, NULL, emit); }
static void dcyl(V3 c, Q4 q, V3 s, Col col, float emit) { gfx_draw(MESH_CYL, mtrs(dev(c), dq(q), s), col, 0, NULL, emit); }
static void boxq(V3 c, Q4 q, V3 s, Col col, float emit) { gfx_draw(MESH_BOX, mtrs(c, q, s), col, 0, NULL, emit); }
// a rounded slab, long along z (the FM-1's silicone keys): a box and a half-round at each end
static void dpill(float x, float z, float w, float len, float y0, float h, Col c, float emit) {
	float mid = len - w > 0 ? len - w : 0;
	dbox(v3(x, y0 + h / 2, z), qident(), v3(w, h, mid), c, emit);
	dcyl(v3(x, y0 + h / 2, z - mid / 2), qident(), v3(w, h, w), c, emit);
	dcyl(v3(x, y0 + h / 2, z + mid / 2), qident(), v3(w, h, w), c, emit);
}
// a flat frame (a recess's dark surround) on the panel
static void dplate(float x0, float z0, float x1, float z1, float y, Col c) {
	dbox(v3((x0 + x1) / 2, y, (z0 + z1) / 2), qident(), v3(x1 - x0, 0.006f, z1 - z0), c, 0);
}

// a tag floating over a control (device space p: the control's top), turned to face you, on a thin stem: its name
// over what it's for. Brighter when a hand comes near.
static void draw_float_tag_crop(int iName, const char *name, int iDesc, const char *desc, V3 p, float lift, uint32_t accent, const float *crop);
static void draw_float_tag(int iName, const char *name, int iDesc, const char *desc, V3 p, float lift, uint32_t accent) {
	draw_float_tag_crop(iName, name, iDesc, desc, p, lift, accent, NULL);
}
// crop: x, y, w, h of the firmware's screen (pixels) to show under the name, live, in place of desc
static void draw_float_tag_crop(int iName, const char *name, int iDesc, const char *desc, V3 p, float lift, uint32_t accent, const float *crop) {
	V3 top = dev(p), at = dev(v3(p.x, p.y + lift, p.z));
	V3 d = vsub(gHeadW, at);
	float yaw = atan2f(d.x, d.z), pitch = atan2f(d.y, sqrtf(d.x * d.x + d.z * d.z));
	Q4 q = qmul(qaxis(v3(0, 1, 0), yaw), qaxis(v3(1, 0, 0), -pitch));
	float near = 9;
	for (int h = 0; h < 2; h++) if (W.hands[h].valid) near = fminf(near, vlen(vsub(W.hands[h].aimPos, top)));
	float k = near < 0.25f ? 1.0f : near < 0.6f ? 1.0f - (near - 0.25f) / 0.35f * 0.25f : 0.75f;
	const float h = 0.046f;                                          // a cell's height: the name's capitals are 0.8 of it
	float wn = h * (float)cv_text_w(name, 2) / CELL_H, wd = h * (float)cv_text_w(desc, 1) / CELL_H;
	float ch = 0.075f, cw = crop ? ch * crop[2] / crop[3] : 0;   // (the screen's part: 7.5 cm tall)
	if (crop) wd = cw;
	float bw = fmaxf(wn, wd) + 0.030f, bh = h * 0.8f + (crop ? ch + 0.012f : h * 0.4f) + 0.022f;
	V3 c = at;
	V3 nameAt = vadd(c, qrot(q, v3(0, bh / 2 - 0.006f - h * 0.4f, 0)));   // (the cell is centred on its text)
	V3 descAt = vadd(c, qrot(q, v3(0, -bh / 2 + 0.007f + h * 0.2f - 0.002f, 0)));
	float stem = vlen(vsub(at, top)) - bh / 2;
	if (stem > 0.002f)
		gfx_draw(MESH_CYL, mtrs(vadd(top, vmul(vnorm(vsub(at, top)), stem / 2)), qident(), v3(0.0035f, stem, 0.0035f)), hexcol(0x2a2d33, 1), 0, NULL, 0.1f);
	gfx_draw(MESH_QUAD, mtrs(vadd(c, qrot(q, v3(0, 0, -0.002f))), q, v3(bw, bh, 1)), col(0.055f, 0.06f, 0.07f, 0.93f), 0, NULL, 0.7f);
	Col ac = hexcol(accent, 1);
	gfx_draw(MESH_QUAD, mtrs(vadd(c, qrot(q, v3(-bw / 2 + 0.0035f, 0, -0.001f))), q, v3(0.007f, bh, 1)), col(ac.r, ac.g, ac.b, 1), 0, NULL, 0.6f + 0.4f * k);
	draw_label_at(iName, nameAt, q, h, col(k, k, k, 1));
	if (crop) {
		float uv[4] = { crop[0] / SCREEN_W, crop[1] / SCREEN_H, (crop[0] + crop[2]) / SCREEN_W, (crop[1] + crop[3]) / SCREEN_H };
		V3 at2 = vadd(c, qrot(q, v3(0, -bh / 2 + 0.011f + ch / 2, 0.0005f)));
		gfx_draw(MESH_QUAD, mtrs(at2, q, v3(cw, ch, 1)), col(1, 1, 1, 1), W.screenTex, uv, 1.0f);
	} else draw_label_at(iDesc, descAt, q, h, col(k, k, k, 1));
}
static void draw_float_tags(void) {
	relabel();
	gfx_set_cull(false);
	for (int b = 0; b < BTN_COUNT; b++) {
		float x, z, w, d; btn_rect(b, &x, &z, &w, &d);
		bool close=false;
		for(int h=0;h<2;h++)if(W.hands[h].valid &&
			vlen(vsub(W.tip[h],dev(v3(x,BTN_TOP,z))))<.104f)close=true;
		if(!close)continue;
		uint32_t acc = b == BTN_PLAY ? 0x5cd67a : b == BTN_REC ? 0xe0524a : b >= BTN_OCTDN ? 0x8fa3a8 : 0xf08a5d;
		// the two rows step up so the back row's tags clear the front row's
		draw_float_tag(lblFloatBtn[b], BTN_NAME[b], lblDescBtn[b], curBtnDesc[b] ? curBtnDesc[b] : BTN_DESC[b], v3(x, BTN_TOP, z), b < 6 ? 0.17f : 0.07f, acc);
	}
	const FwLabels *L = fw_labels(W.fw);
	for (int e = 0; e < ENC_COUNT; e++) {
		if(W.hoverEnc[0]!=e && W.hoverEnc[1]!=e && W.rayEnc[0]!=e && W.rayEnc[1]!=e &&
		   W.grabEnc[0]!=e && W.grabEnc[1]!=e)continue;
		float crop[4], *cp = NULL;
		if (L && L->kw && e >= ENC_K1 && e < ENC_K1 + 4) {   // a knob: its part of the firmware's screen, live
			crop[0] = L->kx + (float)(e - ENC_K1) * L->kstep; crop[1] = L->ky; crop[2] = L->kw; crop[3] = L->kh;
			cp = crop;
		}
		draw_float_tag_crop(lblFloatEnc[e], ENC_SHORT[e], lblDescEnc[e], curEncDesc[e] ? curEncDesc[e] : ENC_DESC[e], v3(ENC_POS[e].x, 0.09f, ENC_POS[e].z),
		                    (e == ENC_SELECT || e == ENC_MASTER || e >= ENC_K1 ? 0.20f : 0.07f) + (cp ? 0.04f : 0), 0x5cc9b5, cp);
	}
	draw_float_tag(lblFloatDock, "FIRMWARE", lblDescDock, "PICK ONE ON THE HUB SCREEN", v3(SLOT.x, 0.0f, SLOT.z), W.fw ? 0.44f : 0.30f, 0xf08a5d);
	gfx_set_cull(true);
}

static void draw_fm1(void) {
	Col body = hexcol(0x343c43, 1), frame = hexcol(0x141a20, 1), well = hexcol(0x16191b, 1);
	// A recessed isolator between the plinth and case, above the cable chase.
	boxq(v3(DEV.x,.675f,DEV.z),qident(),v3(BODY_W-.26f,.052f,BODY_D-.30f),hexcol(0x292c2f,1),0);
	// the plinth (world) and the body
	boxq(v3(DEV.x, (DEV.y - 0.25f) / 2, DEV.z), qident(), v3(BODY_W - 0.2f, DEV.y - 0.25f, BODY_D - 0.25f), hexcol(0x14181d, 1), 0);
	dbox(v3(0, -0.10f, 0), qident(), v3(BODY_W, 0.20f, BODY_D), body, 0);
	dbox(v3(0, -0.10f, 0), qident(), v3(BODY_W - 0.06f, 0.204f, BODY_D - 0.06f), body, 0);
	// Walnut end cheeks, a satin front rail and isolating feet.
	for (int side=-1;side<=1;side+=2) {
		dbox(v3(side*(BODY_W/2-.017f),-.092f,0),qident(),v3(.036f,.219f,BODY_D+.008f),hexcol(0x855036,1),0);
		for (int j=-1;j<=1;j++) dcyl(v3(side*(BODY_W/2-.017f),.018f,j*(BODY_D*.5f-.055f)),qident(),v3(.013f,.003f,.013f),hexcol(0x3b3833,1),0);
	}
	dbox(v3(0,-.018f,BODY_D/2+.001f),qident(),v3(BODY_W-.074f,.006f,.003f),hexcol(0xb39a72,1),0);
	// the recesses: under the left knobs' OCT keys, round the screen, the button field, the keyboard
	dplate(PX(303), PZ(178), PX(408), PZ(208), 0.0f, frame);
	dplate(PX(440), PZ(40), PX(578), PZ(193), 0.0f, frame);
	dplate(PX(622), PZ(118), PX(885), PZ(208), 0.0f, frame);
	dplate(PX(285), PZ(230), PX(912), PZ(382), 0.0f, well);
	// the keys: silicone, a light strip down each
	PanelLights *L = &W.lights;
	for (int k = 0; k < FM1_KEYS; k++) {
		bool white = is_white(k);
		float x0, x1, z0, z1, top; key_rect(k, &x0, &x1, &z0, &z1, &top);
		float press = W.keyAnim[k] * KEY_TRAVEL, x = (x0 + x1) / 2, z = (z0 + z1) / 2;
		Col c = white ? hexcol(0xbdb8a9, 1) : hexcol(0x30383f, 1);
		float glow = W.impact[k] + 0.13f * W.keyAnim[k];
		bool amber = (L->keyLit2 & (1u << k)) != 0;
		c.r += glow * (amber ? 0.36f : 0.02f);
		c.g += glow * (amber ? 0.11f : 0.26f);
		c.b += glow * (amber ? 0.04f : 0.22f);
		dpill(x, z, x1 - x0, z1 - z0, -0.01f, top + 0.01f - press, c, 0);
		Col led = hexcol(white?0x656660:0x696f71, 1); float emit = 0;
		if (glow > 0.01f) { led.g += glow * 0.55f; led.b += glow * 0.44f; emit = fminf(glow, 1); }
		if (L->keyLit2 & (1u << k)) { led = hexcol(0xf08a5d, 1); emit = 1.0f; }
		else if (L->keyLit & (1u << k)) { led = hexcol(0x5cc9b5, 1); emit = 0.9f; }
		dbox(v3(x, top - press + 0.001f, z), qident(), v3(0.012f, 0.004f, (z1 - z0) * 0.55f), led, emit);
	}
	// the buttons, their names on them, lit from inside
	for (int b = 0; b < BTN_COUNT; b++) {
		float x, z, w, d; btn_rect(b, &x, &z, &w, &d);
		float press = W.btnAnim[b] * 0.016f;
		bool lit = (L->btnLit >> b) & 1, dim = (L->btnDim >> b) & 1;
		Col c = hexcol(0x43464b, 1); float emit = 0;
		if (lit) {
			c = b == BTN_REC ? hexcol(0xff4a4a, 1) : (b == BTN_PLAY && L->playGreen) ? hexcol(0x59d97a, 1) : hexcol(0xf08a5d, 1);
			emit = 0.75f;
		} else if (dim) { c = hexcol(0x6a5246, 1); emit = 0.25f; }
		dpill(x, z, w * 0.98f, d, -0.01f, BTN_TOP + 0.01f - press, hexcol(0x2b2d31, 1), 0);   // (a rim)
		dbox(v3(x, BTN_TOP - press - 0.004f, z), qident(), v3(w * 0.86f, 0.01f, d * 0.8f), c, emit);
		draw_label_flat(lblBtn[b], v3(x, BTN_TOP - press + 0.002f, z), d * 0.42f, lit ? col(0.05f, 0.05f, 0.05f, 1) : col(1, 1, 1, 1));
	}
	// the knobs: a knurled skirt, a silver cap, a pointer; a ring when a hand is on it
	for (int e = 0; e < ENC_COUNT; e++) {
		const EncPos *p = &ENC_POS[e];
		bool hot = W.hoverEnc[0] == e || W.hoverEnc[1] == e, grab = W.grabEnc[0] == e || W.grabEnc[1] == e;
		bool ray = W.rayEnc[0] == e || W.rayEnc[1] == e;
		dcyl(v3(p->x, 0.004f, p->z), qident(), v3(p->r * 2 + 0.018f, 0.008f, p->r * 2 + 0.018f),
			     grab ? hexcol(0xf08a5d, 1) : hot ? hexcol(0x5cc9b5, 1) : ray ? hexcol(0x2f6e66, 1) : hexcol(0x14171c, 1), grab || hot ? 0.9f : ray ? 0.5f : 0);
		Q4 q = qaxis(v3(0, 1, 0), W.encAngle[e]);
		dcyl(v3(p->x, 0.04f, p->z), q, v3(p->r * 2, 0.08f, p->r * 2), hexcol(0x26282b, 1), 0);
		for (int i = 0; i < 12; i++) {   // knurls
			Q4 qi = qmul(q, qaxis(v3(0, 1, 0), i * (float)M_PI / 6));
			V3 o = qrot(qi, v3(0, 0, -p->r));
			dbox(v3(p->x + o.x, 0.035f, p->z + o.z), qi, v3(0.008f, 0.07f, 0.008f), hexcol(0x1c1e20, 1), 0);
		}
		dcyl(v3(p->x, 0.082f, p->z), q, v3(p->r * 1.7f, 0.006f, p->r * 1.7f), hexcol(0x484d50, 1), 0);
		V3 ptr = qrot(q, v3(0, 0, -p->r * 0.5f));
		dbox(v3(p->x + ptr.x, 0.086f, p->z + ptr.z), q, v3(0.01f, 0.004f, p->r * 0.7f), grab ? hexcol(0xff9554, 1) : hexcol(0xf1dbab, 1), grab ? 1 : 0);
		draw_label_flat(lblEnc[e], v3(p->x, 0.0045f, p->z + p->r + 0.023f*fmSize), 0.039f*fmSize, col(1, 1, 1, 1));
	}
	// the screen, flat in its frame
	dbox(v3(SCR_X, 0.001f, SCR_Z), qident(), v3(SCR_SIZE + 0.03f, 0.004f, SCR_SIZE + 0.03f), hexcol(0x050607, 1), 0);
	gfx_draw(MESH_QUAD, mtrs(dev(v3(SCR_X, 0.0045f, SCR_Z)), dq(qaxis(v3(1, 0, 0), -(float)M_PI / 2)), v3(SCR_SIZE, SCR_SIZE, 1)),
	         col(1, 1, 1, 1), W.screenTex, NULL, 1.0f);
	// the name, on the front
	gfx_draw(MESH_QUAD, mtrs(dev(v3(0.0f, -0.10f, BODY_D / 2 + 0.003f)), DQ, v3(0.56f*fmSize, 0.14f*fmSize, 1)), col(1, 1, 1, 1), W.logoTex, NULL, 1.0f);
	// the firmware dock, on the left (right next to the shelf)
	dbox(v3(SLOT.x, -0.11f, SLOT.z), qident(), v3(0.40f, 0.22f, 0.40f), hexcol(0x2b2f36, 1), 0);
	dbox(v3((-BODY_W / 2 + SLOT.x + 0.20f) / 2, -0.12f, SLOT.z), qident(), v3(-BODY_W / 2 - (SLOT.x + 0.20f) + 0.02f, 0.06f, 0.08f), hexcol(0x14171a, 1), 0);
	dbox(v3(SLOT.x, 0.0f, SLOT.z), qident(), v3(CART_W + 0.05f, 0.012f, CART_D + 0.04f), hexcol(0x3a4047, 1), 0);
	dbox(v3(SLOT.x, 0.003f, SLOT.z), qident(), v3(CART_W + 0.01f, 0.008f, CART_D + 0.008f), hexcol(0x020304, 1), 0);
	draw_label_flat(lblSlot, v3(SLOT.x, 0.002f, SLOT.z + 0.10f), 0.028f, W.fw ? col(0.4f, 0.4f, 0.4f, 1) : col(1, 1, 1, 0.6f + 0.4f * sinf(W.blink * 4)));
}

// the big monitor over the FM-1: the same screen, on a stand behind it
static void draw_monitor(void) {
	Q4 q = qaxis(v3(1, 0, 0), MON_TILT);
	V3 c = MON;
	boxq(v3(c.x, c.y / 2, c.z - 0.12f), qident(), v3(0.10f, c.y, 0.10f), hexcol(0x1a1d21, 1), 0);          // the post
	boxq(v3(c.x, 0.02f, c.z - 0.12f), qident(), v3(0.7f, 0.04f, 0.5f), hexcol(0x1a1d21, 1), 0);            // its foot
	boxq(vadd(c, qrot(q, v3(0, 0, -0.06f))), q, v3(0.40f, 0.30f, 0.08f), hexcol(0x22262b, 1), 0);            // the mount
	boxq(vadd(c, qrot(q, v3(0, -0.05f, -0.015f))), q, v3(MON_SIZE + 0.10f, MON_SIZE + 0.24f, 0.05f), hexcol(0x111417, 1), 0);
	gfx_draw(MESH_QUAD, mtrs(vadd(c, qrot(q, v3(0, 0, 0.012f))), q, v3(MON_SIZE, MON_SIZE, 1)), col(1, 1, 1, 1), W.screenTex, NULL, 1.0f);
	gfx_draw(MESH_QUAD, mtrs(vadd(c, qrot(q, v3(0, -MON_SIZE / 2 - 0.085f, 0.012f))), q, v3(0.40f, 0.10f, 1)), col(1, 1, 1, 1), W.logoTex, NULL, 1.0f);
	boxq(vadd(c, qrot(q, v3(MON_SIZE / 2 - 0.02f, -MON_SIZE / 2 - 0.085f, 0.012f))), q, v3(0.02f, 0.02f, 0.004f),
	     W.fw ? hexcol(0x59d97a, 1) : hexcol(0xf08a5d, 1), 1.0f);                                         // its power light
}

static void draw_cart(const Cart *c) {
	if (c->state == CART_SHELF) return;   // (in the screen's store)
	const Firmware *f = g_firmwares[c->fw];
	float k = 1.0f;
	boxq(c->pos, c->rot, vmul(v3(CART_W, CART_H, CART_D), k), hexcol(f->shell, 1), 0);
	for (int i = 0; i < 4; i++)   // grip ridges at the top
		boxq(vadd(c->pos, qrot(c->rot, vmul(v3(0, CART_H / 2 - 0.02f - i * 0.012f, 0), k))), c->rot, vmul(v3(CART_W + 0.004f, 0.004f, CART_D + 0.004f), k), hexcol(f->shell, 1), 0.08f);
	V3 front = qrot(c->rot, vmul(v3(0, -0.01f, CART_D / 2 + 0.002f), k));
	gfx_draw(MESH_QUAD, mtrs(vadd(c->pos, front), c->rot, v3(0.22f * k, 0.24f * k, 1)), col(1, 1, 1, 1), c->labelTex, NULL, 0.35f);
	V3 back = qrot(c->rot, vmul(v3(0, -0.01f, -CART_D / 2 - 0.002f), k));
	gfx_draw(MESH_QUAD, mtrs(vadd(c->pos, back), qmul(c->rot, qaxis(v3(0, 1, 0), (float)M_PI)), v3(0.22f * k, 0.24f * k, 1)), col(1, 1, 1, 1), c->backTex, NULL, 0.35f);
}

static void draw_hub(void) {
	V3 c = hub_c(); Q4 q = hub_q(); float k = shelfScale;
	Col frame = hexcol(0x1a2026, 1), teal = hexcol(0x5cc9b5, 1), brass = hexcol(0xb08d57, 1);
	boxq(vadd(c, qrot(q, v3(0, 0, -0.026f))), q, v3((HUB_SW + 0.07f) * k, (HUB_SH + 0.07f) * k, 0.045f), frame, 0);
	boxq(vadd(c, qrot(q, v3(0, -(HUB_SH / 2 + 0.035f) * k, 0.001f))), q, v3((HUB_SW + 0.07f) * k, 0.007f, 0.012f), teal, 1.0f);
	gfx_draw(MESH_QUAD, mtrs(vadd(c, qrot(q, v3(0, 0, 0.0f))), q, v3(HUB_SW * k, HUB_SH * k, 1)), col(1, 1, 1, 1), hub_tex(), NULL, 1.0f);
	// Dedicated stop key follows the hub even in open environments.
    static unsigned stopTex[2];
    bool muted=atomic_load(&roomQuiet);
    if(!stopTex[muted]){
        static uint32_t px[512*128];
        Canvas face={px,512,128};
        cv_clear(&face,rgb(muted?0x145948:0x982c23));
        cv_frame(&face,7,7,498,114,rgb(0xffdbac));
        cv_text(&face,muted?"SOUND ON":"ROOM STOP",256,32,4,rgb(0xfff6e6),1);
        stopTex[muted]=gfx_tex_create(512,128,px,false);
    }
    V3 key=stop_pos();
    boxq(key,q,vmul(v3(.42f,.134f,.06f),k),frame,0);
    float glow=W.laserKind[0]==LZ_ROOM_STOP||W.laserKind[1]==LZ_ROOM_STOP?1:.72f;
    gfx_draw(MESH_QUAD,mtrs(vadd(key,qrot(q,v3(0,0,.032f*k))),q,v3(.40f*k,.111f*k,1)),col(1,1,1,1),stopTex[muted],NULL,glow);
    // floating: a small emitter under it, its ring lit, and a faint pool of light on the floor
	V3 pod = vadd(shelfPos, v3(0, 0.62f + 0.012f * sinf(W.clock * 1.7f), 0));
	gfx_draw(MESH_CYL, mtrs(pod, shelfRot, v3(0.22f, 0.05f, 0.22f)), frame, 0, NULL, 0);
	gfx_draw(MESH_CYL, mtrs(vadd(pod, v3(0, 0.028f, 0)), shelfRot, v3(0.20f, 0.008f, 0.20f)), teal, 0, NULL, 1.0f);
	gfx_draw(MESH_CYL, mtrs(vadd(shelfPos, v3(0, 0.004f, 0.06f)), shelfRot, v3(1.10f * k, 0.002f, 0.55f)), hexcol(0x5cc9b5, 0.10f), 0, NULL, 1.0f);
	// the housing on its back, where the cartridges are kept, the tube coming straight into it through a flange
	V3 port = hub_port(), hc = vadd(c, qrot(q, v3(HUB_HOUSE.x * k, HUB_HOUSE.y * k, HUB_HOUSE.z)));
	boxq(hc, q, v3(0.50f, 0.40f, 0.12f), frame, 0);
	boxq(vadd(hc, qrot(q, v3(0, -0.205f, 0))), q, v3(0.40f, 0.008f, 0.08f), teal, 1.0f);
	Q4 along = qarc(v3(0, 1, 0), hub_back());
	Col enamel=hexcol(0x334149,1),seal=hexcol(0x18212a,1),nickel=hexcol(0xa5aaa1,1);
	Col signal=CAP.state==CAP_IDLE?teal:hexcol(0xffb866,1);
	// The loading sleeve masks the handoff at the rear of the cabinet.
	collar(port,along,.22f,.517f,.44f,enamel,.04f);
	collar(port,along,.03f,.58f,.052f,brass,.05f);
	collar(port,along,.392f,.534f,.035f,nickel,.11f);
	collar(port,along,.422f,.526f,.012f,signal,.93f);
	for(float m=.53f;m<tubeLen-.52f;m+=.68f){
		float u=m/tubeLen;V3 p=tube_at(u,NULL);Q4 rot=tube_rotation(u);
		collar(p,rot,0,.493f,.043f,seal,.06f);
		collar(p,rot,0,.507f,.024f,nickel,.10f);
		for(int side=-1;side<=1;side+=2){
			V3 ear=vadd(p,qrot(rot,v3(side*.255f,0,0)));
			boxq(ear,rot,v3(.018f,.055f,.038f),brass,0);
		}
	}
	V3 mouth=tube_recv();
	collar(mouth,qident(),.061f,.505f,.161f,enamel,.05f);
	collar(mouth,qident(),.140f,.518f,.018f,nickel,.12f);
	collar(mouth,qident(),.036f,.516f,.013f,signal,.93f);
	collar(mouth,qident(),-.013f,.552f,.037f,brass,.09f);
	collar(mouth,qident(),-.044f,.485f,.028f,seal,0);
	// A through-bore carriage. All outer edges are inside a 214 mm
	// sphere. The cartridge slides through the open center on both trips.
	float u=cap_u();V3 cp=tube_at(u,NULL);Q4 cq=tube_rotation(u);
	for(int side=-1;side<=1;side+=2){
		collar(cp,cq,side*.108f,.348f,.019f,seal,.10f);
		collar(cp,cq,side*.092f,.341f,.014f,brass,.14f);
		collar(cp,cq,side*.079f,.332f,.008f,signal,.91f);
		boxq(vadd(cp,qrot(cq,v3(.154f*side,0,0))),cq,v3(.012f,.188f,.037f),nickel,.14f);
	}
}
static void draw_tube_glass(void){
	float u=cap_u();
	collar(tube_at(u,NULL),tube_rotation(u),0,.327f,.19f,col(.47f,.71f,.76f,.15f),.17f);
	int mesh=tubeGlass[room_get_env()];
	if(mesh>0){
		gfx_set_spec(.88f);
		gfx_draw(mesh,mident(),col(.45f,.70f,.77f,.235f),0,NULL,.12f);
		gfx_set_spec(1);
	}
}

// a mallet: the shaft from grip to head along q's -z, the crossbar along its x, a head for each
// a hand (no mallet in it): a gloved hand on the controller, palm down, fingers forward; the grip curls the three
// lower fingers, the trigger the first, and a hand carrying something holds it in a fist
static void draw_hand(int h, const HandIn *H, Col tint, bool fist) {
	float sx = h == 0 ? -1 : 1;   // (the thumb on the inside)
	Col glove = hexcol(0x48535b, 1), cuff = hexcol(0x202830,1);
	Q4 q = H->aimRot;   // (the way the controller points: the hand reaches that way)
	V3 o = H->gripPos;
	#define HP(x, y, z) vadd(o, qrot(q, v3(x, y, z)))
	gfx_draw(MESH_BOX, mtrs(HP(0, 0.005f, 0.035f), q, v3(0.082f, 0.030f, 0.090f)), glove, 0, NULL, 0.12f);   // the palm
	gfx_draw(MESH_BOX, mtrs(HP(0, 0.004f, 0.095f), q, v3(0.070f, 0.040f, 0.040f)), cuff, 0, NULL, 0.25f);    // the cuff
	float grip = fist ? 1 : clampf(H->squeeze, 0, 1), trig = fist ? 1 : clampf(H->trigger, 0, 1);
	const float fx[4] = { -0.029f, -0.010f, 0.009f, 0.028f }, fl[4] = { 0.073f, 0.077f, 0.071f, 0.056f };
	for (int f = 0; f < 4; f++) {   // index (by the thumb) .. little
		float x = fx[f] * sx, curl = (f == 0 ? trig : grip) * 1.35f + 0.12f;
		V3 p = HP(x, 0.004f, -0.010f);
		Q4 fq = q;
		for (int seg = 0; seg < 3; seg++) {
			fq = qmul(fq, qaxis(v3(1, 0, 0), -curl * (seg == 0 ? 0.8f : 0.6f)));
			float len = fl[f] * (seg == 0 ? 0.5f : seg == 1 ? 0.32f : 0.26f);
			V3 c = vadd(p, qrot(fq, v3(0, 0, -len / 2)));
			gfx_draw(MESH_BOX, mtrs(c, fq, v3(0.0165f - seg * 0.001f, 0.017f, len + 0.004f)), glove, 0, NULL, 0.12f);
			p = vadd(p, qrot(fq, v3(0, 0, -len)));
		}
	}
	{   // the thumb: out from the palm's inner side, forward, folding in on a fist
		Q4 tq = qmul(q, qmul(qaxis(v3(0, 1, 0), sx * (0.55f - grip * 0.45f)), qaxis(v3(0, 0, 1), -sx * 0.5f)));
		V3 p = HP(-0.040f * sx, -0.002f, 0.030f);
		for (int seg = 0; seg < 2; seg++) {
			float len = seg == 0 ? 0.034f : 0.026f;
			tq = qmul(tq, qaxis(v3(1, 0, 0), -grip * 0.35f));
			V3 c = vadd(p, qrot(tq, v3(0, 0, -len / 2)));
			gfx_draw(MESH_BOX, mtrs(c, tq, v3(0.019f, 0.018f, len + 0.004f)), glove, 0, NULL, 0.12f);
			p = vadd(p, qrot(tq, v3(0, 0, -len)));
		}
	}
	#undef HP
}
static void draw_mallet(int kind, V3 grip, Q4 q, Col tint, float glow) {
	Q4 along = qmul(q, qaxis(v3(1, 0, 0), -(float)M_PI / 2));   // the cylinder's y onto -z
	V3 mid = vadd(grip, qrot(q, v3(0, 0, -MALLET_LEN * 0.45f))), tip = vadd(grip, qrot(q, v3(0, 0, -MALLET_LEN)));
	gfx_draw(MESH_CYL, mtrs(mid, along, v3(0.022f*fmSize, MALLET_LEN * 0.94f, 0.022f*fmSize)), hexcol(0xc8b89a, 1), 0, NULL, 0);
	gfx_draw(MESH_CYL, mtrs(vadd(grip, qrot(q, v3(0, 0, 0.02f))), along, v3(0.04f, 0.11f, 0.04f)), hexcol(0x22262b, 1), 0, NULL, 0);
	const MalletKind *m = &MALLETS[kind];
	if (m->n > 1) {
		float x0 = head_x(kind, 0), x1 = head_x(kind, m->n - 1);
		Q4 across = qmul(q, qaxis(v3(0, 0, 1), (float)M_PI / 2));   // the cylinder's y onto x
		gfx_draw(MESH_CYL, mtrs(vadd(tip, qrot(q, v3((x0 + x1) / 2, 0, 0.012f))), across, v3(0.016f*fmSize, x1 - x0, 0.016f*fmSize)), hexcol(0xc8b89a, 1), 0, NULL, 0);
	}
	for (int i = 0; i < m->n; i++)
		gfx_draw(MESH_SPHERE, mtrs(vadd(tip, qrot(q, v3(head_x(kind, i), 0, 0))), q, v3(TIP_R * 2, TIP_R * 2, TIP_R * 2)), tint, 0, NULL, glow);
}
static void draw_balls(void) {
	V3 bw = BOWL;
	boxq(v3(bw.x, bw.y / 2 - 0.02f, bw.z), qident(), v3(0.09f, bw.y - 0.04f, 0.09f), hexcol(0x3a4047, 1), 0);
	gfx_draw(MESH_CYL, mtrs(v3(bw.x, bw.y, bw.z), qident(), v3(0.348f, 0.05f, 0.348f)), hexcol(0x2a2420, 1), 0, NULL, 0);
	bool any = false;
	for (int i = 0; i < NBALLS; i++) {
		const Ball *b = &W.balls[i];
		bool lit = false;
		for (int h = 0; h < 2; h++) if (W.hands[h].valid && ((W.laserKind[h] == LZ_BALL && W.laserIdx[h] == i) || (ball_in(h) < 0 && !holding(h) && ball_near(finger(&W.hands[h])) == i))) lit = true;
		float d2 = BALL_RAD[i] * 2;
		gfx_draw(MESH_SPHERE, mtrs(b->p, qident(), v3(d2, d2, d2)), hexcol(BALL_COL[i], 1), 0, NULL, lit ? 0.85f : 0.3f);
		if (b->state == BALL_BOUNCE) any = true;
	}
	if (any) {   // the zone's edge, faintly, while balls bounce in it
		float x0, x1, z0, z1; ball_zone(&x0, &x1, &z0, &z1);
		float y = KEY_TOP + 0.004f;
		V3 c[4] = { dev(v3(x0, y, z0)), dev(v3(x1, y, z0)), dev(v3(x1, y, z1)), dev(v3(x0, y, z1)) };
		for (int e = 0; e < 4; e++) draw_beam(c[e], c[(e + 1) % 4], hexcol(0x5cc9b5, 1), 0.004f, 0.6f);
	}
	draw_float_tag(lblFloatBalls, "BALLS", lblDescBalls, "DROP ONE ON THE KEYS", to_dev(vadd(bw, v3(0, 0.12f, 0))), 0.18f, 0xf6c445);
}
// the walkers' model (tools/robot/make_robot.py): "Vintage Toy Robot" by Tom Scudder, CC-BY-4.0
__asm__(".section .rodata\n.balign 16\n.global g_robot\ng_robot:\n.incbin \"robot.bin\"\n.previous\n");
extern const uint8_t g_robot[];
static int robotMesh = -1; static unsigned robotTex;
static void robot_load(void) {
	if (memcmp(g_robot, "ROBO", 4)) return;
	uint32_t h[4]; memcpy(h, g_robot + 4, 16);
	const uint8_t *p = g_robot + 20;
	const GfxVtx *v = (const GfxVtx *)p; p += (size_t)h[0] * sizeof(GfxVtx);
	const uint32_t *ix = (const uint32_t *)p; p += (size_t)h[1] * 4;
	robotMesh = gfx_mesh_create(v, (int)h[0], ix, (int)h[1]);
	robotTex = gfx_tex_create((int)h[2], (int)h[3], (const uint32_t *)p, false);
}
static void draw_walker(const Walker *w, int i, bool lit) {
	Q4 q;
	if (w->state == WK_HELD) {   // upright in the hand, facing where it points
		const HandIn *H = &W.hands[w->hand];
		V3 f = qrot(H->aimRot, v3(0, 0, -1));
		q = qaxis(v3(0, 1, 0), atan2f(f.x, f.z));
	} else if (w->state == WK_KEYS) q = qmul(DQ, qaxis(v3(0, 1, 0), w->dir > 0 ? (float)M_PI / 2 : -(float)M_PI / 2));
	else q = qaxis(v3(0, 1, 0), -(float)M_PI / 2);   // in the tray: facing the FM-1
	float glow = lit ? 0.45f : 0.0f;
	bool going = w->state == WK_KEYS && w->wind > 0;
	float ph = going ? (float)(W.clock / walk_period()) * (float)M_PI : 0;
	Q4 waddle = qmul(qaxis(v3(0, 0, 1), sinf(ph) * 0.18f), qaxis(v3(1, 0, 0), going ? -0.08f : 0));   // rocking foot to foot as it marches
	Q4 qb = qmul(q, waddle);
	uint32_t tc = WALKER_COL[i];   // each a little tinted, so you can tell them apart
	Col tint = col(0.72f + 0.28f * ((tc >> 16) & 255) / 255.0f, 0.72f + 0.28f * ((tc >> 8) & 255) / 255.0f, 0.72f + 0.28f * (tc & 255) / 255.0f, 1);
	if (robotMesh >= 0) {
		gfx_set_cull(false);
		gfx_draw(robotMesh, mtrs(w->p, qb, v3(1, 1, 1)), tint, robotTex, NULL, glow);
		gfx_set_cull(true);
	}
	// the winding key on its back, turning
	V3 base = w->p;
	#define WP(x, y, z) vadd(base, qrot(qb, v3(x, y, z)))
	Q4 kq = qmul(qb, qaxis(v3(0, 0, 1), w->keyAng));
	gfx_draw(MESH_CYL, mtrs(WP(0, 0.06f, -0.024f), qmul(qb, qaxis(v3(1, 0, 0), (float)M_PI / 2)), v3(0.005f, 0.014f, 0.005f)), hexcol(0xc8b89a, 1), 0, NULL, 0);
	boxq(WP(0, 0.06f, -0.032f), kq, v3(0.03f, 0.008f, 0.004f), hexcol(0xc8b89a, 1), 0);
	#undef WP
}
static void draw_toys(void) {
	V3 t = TRAY;
	boxq(v3(t.x, t.y / 2 - 0.02f, t.z), qident(), v3(0.07f, t.y - 0.04f, 0.07f), hexcol(0x3a4047, 1), 0);
	boxq(v3(t.x, t.y + 0.01f, t.z), qident(), v3(0.11f, 0.02f, 0.26f), hexcol(0x2a2420, 1), 0);
	for (int i = 0; i < NWALKERS; i++) {
		bool lit = false;
		for (int h = 0; h < 2; h++) if (W.hands[h].valid && ((W.laserKind[h] == LZ_WALKER && W.laserIdx[h] == i) || (walker_in(h) < 0 && ball_in(h) < 0 && !holding(h) && walker_near(finger(&W.hands[h])) == i))) lit = true;
		draw_walker(&W.walkers[i], i, lit);
	}
	draw_float_tag(lblFloatWalk, "WALKERS", lblDescWalk, "TWIST TO WIND, SET ON KEYS", to_dev(vadd(t, v3(0, 0.12f, 0))), 0.12f, 0xe94f37);
	// the settings button, and the panel over the bowl
	bool btnLit = W.panelOpen;
	for (int h = 0; h < 2; h++) if (W.hands[h].valid && (W.btnNear[h] || W.laserKind[h] == LZ_PANELBTN)) btnLit = true;
	V3 bb = panel_btn();
	Q4 face = qaxis(v3(0, 1, 0), atan2f(0.0f - bb.x, 0.30f - bb.z));
	boxq(bb, face, v3(0.07f, 0.04f, 0.03f), hexcol(0x5cc9b5, 1), btnLit ? 0.8f : 0.2f);
	draw_label_at(lblSettings, vadd(bb, qrot(face, v3(0, 0, 0.016f))), face, 0.02f, col(1, 1, 1, 1));
	if (W.panelAnim > 0.02f) {
		if (W.panelDirty || !W.panelTex) panel_redraw();
		V3 pc; Q4 pq; panel_pose(&pc, &pq);
		float a = W.panelAnim;
		V3 c = vlerp(bb, pc, a);
		boxq(vadd(c, qrot(pq, v3(0, 0, -0.012f))), pq, v3((PANEL_W + 0.02f) * a, (PANEL_H + 0.02f) * a, 0.02f), hexcol(0x2a3036, 1), 0);
		gfx_draw(MESH_QUAD, mtrs(c, pq, v3(PANEL_W * a, PANEL_H * a, 1)), col(1, 1, 1, 1), W.panelTex, NULL, 0.6f);
		if (a > 0.9f)
			for (int i = 0; i < NSET; i++) {
				bool lit = false;
				for (int h = 0; h < 2; h++) if (W.hands[h].valid && (W.hoverDial[h] == i || W.grabDial[h] == i || (W.laserKind[h] == LZ_DIAL && W.laserIdx[h] == i))) lit = true;
				V3 dp = vadd(pc, qrot(pq, dial_local(i)));
				Q4 out = qmul(pq, qaxis(v3(1, 0, 0), (float)M_PI / 2));   // a cylinder's y onto the panel's +z
				if (i == SET_CLEAR) { boxq(vadd(dp, qrot(pq, v3(0, 0, 0.012f))), pq, v3(0.08f, 0.05f, 0.024f), hexcol(0xf08a5d, 1), lit ? 0.8f : 0.25f); continue; }
				gfx_draw(MESH_CYL, mtrs(vadd(dp, qrot(pq, v3(0, 0, 0.015f))), out, v3(0.06f, 0.03f, 0.06f)), hexcol(0xd9d4c7, 1), 0, NULL, lit ? 0.6f : 0.05f);
				float ang = (float)M_PI * 0.75f - set_frac(i) * (float)M_PI * 1.5f;
				Q4 pr = qmul(pq, qaxis(v3(0, 0, 1), ang));
				boxq(vadd(dp, qrot(pq, vadd(v3(0, 0, 0.031f), qrot(qaxis(v3(0, 0, 1), ang), v3(0, 0.015f, 0))))), pr, v3(0.006f, 0.026f, 0.003f), hexcol(0x22262b, 1), 0);
			}
	}
}
static void draw_rack(void) {
	Col metal = hexcol(0x3a4047, 1), wood = hexcol(0x2a2420, 1);
	float z0 = rack_slot(0).z - 0.12f, z1 = rack_slot(NMALLETS - 1).z + 0.12f, zc = (z0 + z1) / 2;
	boxq(v3(RACK_X, 0.02f, zc), qident(), v3(0.30f, 0.04f, z1 - z0), wood, 0);
	boxq(v3(RACK_X, RACK_Y / 2, z0 + 0.03f), qident(), v3(0.04f, RACK_Y, 0.04f), metal, 0);
	boxq(v3(RACK_X, RACK_Y / 2, z1 - 0.03f), qident(), v3(0.04f, RACK_Y, 0.04f), metal, 0);
	boxq(v3(RACK_X, RACK_Y - 0.10f, zc), qident(), v3(0.10f, 0.03f, z1 - z0), wood, 0);
	Q4 up = qaxis(v3(1, 0, 0), (float)M_PI / 2);   // the mallet's -z up
	Q4 face = qaxis(v3(0, 1, 0), -(float)M_PI / 2);   // the names, toward the FM-1's side
	for (int i = 0; i < NMALLETS; i++) {
		bool inHand = (!W.empty[0] && W.mallet[0] == i) || (!W.empty[1] && W.mallet[1] == i);
		bool near = false;
		for (int h = 0; h < 2; h++) if (W.hands[h].valid && !holding(h) && (rack_near(finger(&W.hands[h])) == i || (W.laserKind[h] == LZ_MALLET && W.laserIdx[h] == i))) near = true;
		V3 g = vadd(rack_slot(i), v3(0, 0.05f, 0));
		draw_mallet(i, g, up, inHand ? hexcol(0x6b7378, 1) : hexcol(0xe9dfc6, 1), near ? 0.9f : 0.15f);
		draw_label_at(lblMallet[i], vadd(rack_slot(i), v3(-0.06f, -0.16f, 0)), face, 0.045f, col(1, 1, 1, inHand ? 0.45f : 1));
	}
	V3 top = vadd(rack_slot(NMALLETS / 2), v3(0, MALLET_LEN + 0.10f, -0.085f));
	draw_float_tag(lblFloatRack, "CHORD MALLETS", lblDescRack, "GRIP ONE TO TAKE IT", to_dev(top), 0.0f, 0x5cc9b5);
}
static void draw_beam(V3 from, V3 to, Col c, float r, float glow) {
	V3 d = vsub(to, from);
	float len = vlen(d);
	if (len < 0.02f) return;
	V3 n = vmul(d, 1 / len), y = v3(0, 1, 0), ax = vcross(y, n);
	float ang = acosf(clampf(vdot(y, n), -1, 1));
	Q4 qb = vlen(ax) > 1e-5f ? qaxis(ax, ang) : qident();
	gfx_draw(MESH_CYL, mtrs(vadd(from, vmul(d, 0.5f)), qb, v3(r, len, r)), c, 0, NULL, glow);
}
static void draw_lasers(void) {
	for (int h = 0; h < 2; h++) {
		if (!W.hands[h].valid || W.laserKind[h] == LZ_NONE) continue;
		Col tint = h == 0 ? hexcol(0x599e96, 1) : hexcol(0xc47952, 1);
		draw_beam(W.laserFrom[h], W.laserHit[h], tint, 0.005f, 0.95f);
		gfx_draw(MESH_SPHERE, mtrs(W.laserHit[h], qident(), v3(0.03f, 0.03f, 0.03f)), tint, 0, NULL, 1.0f);
		if (W.laserKind[h] == LZ_CART) {   // a frame round the cartridge pointed at
			const Cart *c = &W.carts[W.laserIdx[h]];
			float k = 1, w = CART_W / 2 * k + 0.012f, hh = CART_H / 2 * k + 0.012f, z = CART_D / 2 * k + 0.004f;
			V3 p[4] = { v3(-w, -hh, z), v3(w, -hh, z), v3(w, hh, z), v3(-w, hh, z) };
			for (int e = 0; e < 4; e++)
				draw_beam(vadd(c->pos, qrot(c->rot, p[e])), vadd(c->pos, qrot(c->rot, p[(e + 1) % 4])), tint, 0.006f, 0.9f);
		} else if (W.laserKind[h] == LZ_DOCK) {
			gfx_draw(MESH_SPHERE, mtrs(dock_mouth(), qident(), v3(0.06f, 0.06f, 0.06f)), tint, 0, NULL, 0.9f);
		}
	}
}
static void draw_hands(void) {
	for (int i = 0; i < W.ndrop; i++) {   // the mallets left lying on the keys (glowing when a hand can take one)
		V3 tip; Q4 q; drop_pose(&W.drops[i], &tip, &q);
		bool near = false;
		for (int h = 0; h < 2; h++) if (W.hands[h].valid && drop_near(finger(&W.hands[h])) == i) near = true;
		draw_mallet(W.drops[i].kind, dev(vadd(tip, qrot(q, v3(0, 0, MALLET_LEN)))), dq(q), hexcol(0xe9dfc6, 1), near ? 0.9f : 0.15f);
	}
	for (int h = 0; h < 2; h++) {
		const HandIn *H = &W.hands[h];
		if (!H->valid) continue;
		Col tint = h == 0 ? hexcol(0x599e96, 1) : hexcol(0xc47952, 1);
		if (H->tracked) draw_tracked_hand(H, tint);   // (your own hand, as it is)
		if (holding(h) || ball_in(h) >= 0 || walker_in(h) >= 0) {   // carrying a cartridge, a ball or a walker: a hand round it
			if (!H->tracked) draw_hand(h, H, tint, true);
			continue;
		}
		if (!W.empty[h] && !in_busy(h) && W.grabEnc[h]<0) draw_mallet(W.mallet[h], vadd(H->aimPos, W.lift[h]), H->aimRot, tint, 0.25f);
		else if (!H->tracked) draw_hand(h, H, tint, false);
		if((H->tracked&&compact_hand(H))||in_near(h)||in_busy(h)||W.hoverEnc[h]>=0||W.grabEnc[h]>=0){
			bool held=in_busy(h)||W.grabEnc[h]>=0;
			gfx_draw(MESH_SPHERE,mtrs(pulse_cursor(h,finger(H)),qident(),v3(.017f,.017f,.017f)),hexcol(held?0xffb36b:0x88dcca,1),0,NULL,.86f);
		}
		// pointing at a far knob: a thin beam from the head to it (grip to take it)
		int e = W.grabEnc[h] >= 0 && W.hoverEnc[h] < 0 ? W.grabEnc[h] : W.rayEnc[h];
		if (e >= 0 && W.hoverEnc[h] < 0) {
			V3 to = dev(v3(ENC_POS[e].x, 0.085f, ENC_POS[e].z)), from = W.tip[h], d = vsub(to, from);
			float len = vlen(d);
			if (len > 0.02f) {
				V3 n = vmul(d, 1 / len), y = v3(0, 1, 0), ax = vcross(y, n);
				float ang = acosf(clampf(vdot(y, n), -1, 1));
				Q4 qb = vlen(ax) > 1e-5f ? qaxis(ax, ang) : qident();
				gfx_draw(MESH_CYL, mtrs(vadd(from, vmul(d, 0.5f)), qb, v3(0.006f, len, 0.006f)), tint, 0, NULL, 0.9f);
			}
		}
	}
}


// ---------------------------------------------------------------- the old PC: a web browser (web.c), for looking up how a firmware works
// It stands on a desk where the room has space for it (on your right if it can), facing where you stand. Its CRT shows
// the browser live: point the laser at it and pull the trigger (or grip) to touch, drag to scroll, the right stick
// scrolls too; or tap the glass with a mallet. Under the screen: BACK, HOME, RELOAD, KEYBOARD. A text box tapped, the
// beige keyboard tapped, or KEYBOARD: a glass keyboard pops up over the desk, played with the laser or the mallets.
// The PC's own frame: from the floor under the desk's middle, +z toward you.
#define PC_DESK_H 0.74f
#define PC_SCR_C v3(-0.05f, 1.105f, 0.172f)     // the screen: its middle, size (4:3)
#define PC_SCR_W 0.50f
#define PC_SCR_H 0.375f
#define PC_BTN_Y 0.835f                          // the bezel's row of buttons under it
#define PC_NBTN 4
#define KB_C v3(-0.05f, 0.97f, 0.47f)            // the glass keyboard
#define KB_TILT (-0.95f)
#define KB_W 0.64f
#define KB_H 0.25f
#define KB_TW 1024
#define KB_TH 400
static V3 pcPos; static Q4 pcRot;
static const char *const PC_BTN_NAME[PC_NBTN] = { "< BACK", "HOME", "RELOAD", "KEYBOARD" };
static unsigned pcStripTex, kbTex;
static uint32_t kbPx[KB_TW * KB_TH];
typedef struct { const char *lab, *out; int code; float x, y, w; } GlassKey;   // code: 1 backspace, 2 enter, 3 shift, 4 hide
#define NKEYS 64
static GlassKey KB[NKEYS]; static int nKB;
static struct {
	bool kbOpen, shift; float kbAnim;
	int toucher, touchMode;      // the hand touching the screen (-1: none); 1 by laser, 2 by a mallet's head
	float tu, tv;                // where it touches
	bool clickWas[2], tipNearBtn[2], tipNearKb[2];
	float tipZ[2], kbTipZ[2], scrollAcc[2];
	int kbHover[2], kbFlash; float kbFlashT; int kbDrawn;   // (what the keyboard's texture shows: redrawn when it changes)
	float btnFlash[PC_NBTN];
} PC = { .toucher = -1, .kbHover = { -1, -1 }, .kbFlash = -1, .kbDrawn = -1 };

static V3 pc_w(V3 l) { return vadd(pcPos, qrot(pcRot, l)); }
static Q4 kb_rot(void) { return qmul(pcRot, qaxis(v3(1, 0, 0), KB_TILT)); }
static V3 pc_btn_l(int i) { return v3(PC_SCR_C.x - PC_SCR_W / 2 + PC_SCR_W * (i + 0.5f) / PC_NBTN, PC_BTN_Y, PC_SCR_C.z + 0.004f); }

// what the PC there would cut into (-1: no place for it)
static int pc_hits(V3 p, float yaw, V3 stand, int stop) {
	Q4 q = qaxis(v3(0, 1, 0), yaw);
	float ax0 = -(BODY_W / 2 + 0.62f), ax1 = BODY_W / 2 + 0.75f, az0 = DEV.z - BODY_D / 2 - 0.35f, az1 = stand.z + 0.25f;
	float px0 = 1e9f, px1 = -1e9f, pz0 = 1e9f, pz1 = -1e9f, sx0 = 1e9f, sx1 = -1e9f, sz0 = 1e9f, sz1 = -1e9f;
	for (int k = 0; k < 4; k++) {   // the desk and room to stand at it; the shelf and room to stand at it
		V3 c = vadd(p, qrot(q, v3(k & 1 ? 0.58f : -0.58f, 0, k & 2 ? 0.95f : -0.36f)));
		px0 = fminf(px0, c.x); px1 = fmaxf(px1, c.x); pz0 = fminf(pz0, c.z); pz1 = fmaxf(pz1, c.z);
		V3 s = vadd(shelfPos, qrot(shelfRot, v3(k & 1 ? (HUB_HW + 0.05f) * shelfScale : -(HUB_HW + 0.05f) * shelfScale, 0, k & 2 ? 0.75f : -0.25f)));
		sx0 = fminf(sx0, s.x); sx1 = fmaxf(sx1, s.x); sz0 = fminf(sz0, s.z); sz1 = fmaxf(sz1, s.z);
	}
	if (px1 > ax0 && px0 < ax1 && pz1 > az0 && pz0 < az1) return -1;
	if (px1 > sx0 && px0 < sx1 && pz1 > sz0 && pz0 < sz1) return -1;
	int n = room_box_hits(vadd(p, qrot(q, v3(0, 0.80f, -0.06f))), q, v3(0.63f, 0.53f, 0.43f), stop) * 4;   // (all of it: the tube's back, the tower, a margin)
	if (n < stop) n += room_box_hits(vadd(p, qrot(q, v3(0, 1.05f, 0.70f))), q, v3(0.45f, 0.80f, 0.30f), stop) * 2;
	if (n < stop) n += sight_hits(stand, vadd(p, qrot(q, v3(0, 1.1f, 0.30f))), stop);
	return n;
}
static void place_pc(void) {
	V3 stand = v3(0.0f, 0.0f, DEV.z + BODY_D / 2 + 0.30f);
	V3 home = v3(2.08f, 0.0f, 0.84f);
	float best = 1e9f; int bestHits = 1 << 30; V3 bp = home; float by = atan2f(stand.x - home.x, stand.z - home.z);
	static const float TURN[5] = { 0, 0.45f, -0.45f, 0.9f, -0.9f };   // facing you, or turned a little (square to a wall)
	for (int r = 0; r < 14; r++)
		for (int a = 0; a < 48; a++)
		for (int ti = 0; ti < 5; ti++) {
			float d = 1.45f + r * 0.20f, ang = a * (6.2831853f / 48);
			V3 p = v3(stand.x + d * sinf(ang), 0.0f, stand.z + d * cosf(ang));
			float yaw = atan2f(stand.x - p.x, stand.z - p.z) + TURN[ti];
			V3 off = vsub(p, home);
			float cost = sqrtf(off.x * off.x + off.z * off.z) + (p.x < 0 ? 0.6f : 0) + (p.z < DEV.z ? 0.8f : 0) + fabsf(TURN[ti]) * 0.4f;
			if (bestHits == 0 && cost >= best) continue;
			int n = pc_hits(p, yaw, stand, bestHits == (1 << 30) ? 1 << 30 : bestHits + 1);
			if (n < 0 || n > bestHits || (n == bestHits && cost >= best)) continue;
			best = cost; bestHits = n; bp = p; by = yaw;
		}
	pcPos = bp; pcRot = qaxis(v3(0, 1, 0), by);
	LOGI("pc: at (%.2f, %.2f) facing %.0f deg, %d in the way", bp.x, bp.z, by * 57.29578f, bestHits);
}

// ---- the glass keyboard
static void kb_layout(void) {
	static const char *const R0[] = { "1", "2", "3", "4", "5", "6", "7", "8", "9", "0", "-" };
	static const char *const R1[] = { "q", "w", "e", "r", "t", "y", "u", "i", "o", "p", "/", ":" };
	static const char *const R2[] = { "a", "s", "d", "f", "g", "h", "j", "k", "l", "'" };
	static const char *const R3[] = { "z", "x", "c", "v", "b", "n", "m", ",", ".", "?" };
	nKB = 0;
#define KEY(L, O, C, X, Y, W) KB[nKB++] = (GlassKey){ L, O, C, X, Y, W }
	float x = 0;
	for (int i = 0; i < 11; i++, x++) KEY(R0[i], R0[i], 0, x, 0, 1);
	KEY("DEL", "", 1, x, 0, 2);
	x = 0.5f; for (int i = 0; i < 12; i++, x++) KEY(R1[i], R1[i], 0, x, 1, 1);
	x = 0.75f; for (int i = 0; i < 10; i++, x++) KEY(R2[i], R2[i], 0, x, 2, 1);
	KEY("ENTER", "", 2, x, 2, 2.25f);
	KEY("SHIFT", "", 3, 0, 3, 1.75f);
	x = 1.75f; for (int i = 0; i < 10; i++, x++) KEY(R3[i], R3[i], 0, x, 3, 1);
	KEY("@", "@", 0, x, 3, 1.25f);
	KEY("HIDE", "", 4, 0, 4, 2);
	KEY(".COM", ".com", 0, 2, 4, 2);
	KEY("SPACE", " ", 0, 4, 4, 5);
	KEY("&", "&", 0, 9, 4, 1); KEY("=", "=", 0, 10, 4, 1); KEY("_", "_", 0, 11, 4, 2);
#undef KEY
}
// a key's rectangle in the keyboard's texture (13 keys across, 5 rows)
static void kb_key_rect(int i, int *x, int *y, int *w, int *h) {
	const float U = (KB_TW - 24) / 13.0f, V = (KB_TH - 24) / 5.0f;
	*x = 12 + (int)(KB[i].x * U) + 4; *y = 12 + (int)(KB[i].y * V) + 4;
	*w = (int)(KB[i].w * U) - 8; *h = (int)V - 8;
}
static void rrect(Canvas *c, int x, int y, int w, int h, int r, uint32_t px) {
	cv_rect(c, x + r, y, w - 2 * r, h, px);
	cv_rect(c, x, y + r, r, h - 2 * r, px); cv_rect(c, x + w - r, y + r, r, h - 2 * r, px);
	cv_disc(c, x + r, y + r, r, px); cv_disc(c, x + w - r - 1, y + r, r, px);
	cv_disc(c, x + r, y + h - r - 1, r, px); cv_disc(c, x + w - r - 1, y + h - r - 1, r, px);
}
static void kb_redraw(void) {
	int state = (PC.kbHover[0] + 1) | (PC.kbHover[1] + 1) << 7 | (PC.kbFlash + 1) << 14 | PC.shift << 21;
	if (state == PC.kbDrawn) return;
	PC.kbDrawn = state;
	Canvas c = { kbPx, KB_TW, KB_TH };
	for (int y = 0; y < KB_TH; y++) {   // the glass: a cool tint, lighter toward the top
		float t = (float)y / KB_TH;
		int r = (int)(150 - 70 * t), g = (int)(178 - 70 * t), b = (int)(210 - 60 * t);
		cv_rect(&c, 0, y, KB_TW, 1, rgb((uint32_t)(r << 16 | g << 8 | b)));
	}
	cv_rect(&c, 0, 0, KB_TW, 3, rgb(0xf4fbff)); cv_rect(&c, 0, KB_TH - 2, KB_TW, 2, rgb(0x6f86a0));
	for (int i = 0; i < nKB; i++) {
		int x, y, w, h; kb_key_rect(i, &x, &y, &w, &h);
		bool hot = PC.kbHover[0] == i || PC.kbHover[1] == i, hit = PC.kbFlash == i, special = KB[i].code || KB[i].lab[1];
		uint32_t face = hit ? 0xffffff : hot ? 0xe6f3ff : special ? 0xa9bed6 : 0xc3d5ea;
		rrect(&c, x + 2, y + 4, w, h, 14, rgb(0x5d7189));                     // a soft shadow under it
		rrect(&c, x, y, w, h, 14, rgb(face));
		rrect(&c, x + 3, y + 3, w - 6, h / 2 - 2, 11, rgb(hit ? 0xffffff : 0xeef6ff));   // the light on its upper half
		rrect(&c, x + 3, y + h / 2, w - 6, h / 2 - 3, 11, rgb(face));
		if (KB[i].code == 3 && PC.shift) rrect(&c, x + 6, y + h - 12, w - 12, 6, 3, rgb(0x5cc9b5));
		char lab[8]; const char *s = KB[i].lab;
		if (PC.shift && !KB[i].code && s[0] >= 'a' && s[0] <= 'z' && !s[1]) { lab[0] = (char)(s[0] - 32); lab[1] = 0; s = lab; }
		int sc = special ? 2 : 3;
		cv_text(&c, s, x + w / 2, y + h / 2 - 8 * sc, sc, rgb(0x1d2b3c), 1);
	}
	gfx_tex_update(kbTex, KB_TW, KB_TH, kbPx);

}
// which key is at (lx, ly), metres across and up the keyboard from its middle (-1: none)
static int kb_key_at(float lx, float ly) {
	if (fabsf(lx) > KB_W / 2 || fabsf(ly) > KB_H / 2) return -1;
	int px = (int)((lx / KB_W + 0.5f) * KB_TW), py = (int)((0.5f - ly / KB_H) * KB_TH);
	for (int i = 0; i < nKB; i++) {
		int x, y, w, h; kb_key_rect(i, &x, &y, &w, &h);
		if (px >= x - 4 && px < x + w + 4 && py >= y - 4 && py < y + h + 4) return i;
	}
	return -1;
}
static void kb_press(int i, Haptic *hap) {
	const GlassKey *k = &KB[i];
	PC.kbFlash = i; PC.kbFlashT = 0.12f;
	buzz(hap, 0.25f, 0.015f);
	switch (k->code) {
	case 1: web_type(NULL, 1); break;
	case 2: web_type(NULL, 2); break;
	case 3: PC.shift = !PC.shift; break;
	case 4: PC.kbOpen = false; break;
	default: {
		char s[8]; snprintf(s, sizeof s, "%s", k->out);
		if (PC.shift && s[0] >= 'a' && s[0] <= 'z' && !s[1]) s[0] = (char)(s[0] - 32);
		web_type(s, 0);
		PC.shift = false;
	}
	}
}
static void pc_button(int i, Haptic *hap) {
	PC.btnFlash[i] = 1;
	buzz(hap, 0.4f, 0.03f);
	if (i == 0) web_back(); else if (i == 1) web_home(); else if (i == 2) web_reload(); else PC.kbOpen = !PC.kbOpen;
}

// the laser: the screen, its buttons, the beige keyboard, the glass keyboard's keys
static void pc_laser(V3 o, V3 d, float *best, int *kind, int *idx, int h) {
	float t = ray_box(o, d, pc_w(PC_SCR_C), pcRot, v3(PC_SCR_W / 2, PC_SCR_H / 2, 0.01f));
	if (t >= 0 && t < *best) { *best = t; *kind = LZ_WEB; *idx = -1; }
	for (int i = 0; i < PC_NBTN; i++) {
		t = ray_box(o, d, pc_w(pc_btn_l(i)), pcRot, v3(PC_SCR_W / PC_NBTN / 2 - 0.004f, 0.026f, 0.015f));
		if (t >= 0 && t < *best) { *best = t; *kind = LZ_PCBTN; *idx = i; }
	}
	t = ray_box(o, d, pc_w(v3(-0.05f, 0.775f, 0.33f)), pcRot, v3(0.24f, 0.03f, 0.09f));
	if (t >= 0 && t < *best) { *best = t; *kind = LZ_PCKB; *idx = -1; }
	PC.kbHover[h] = -1;
	if (PC.kbOpen && PC.kbAnim > 0.9f) {
		Q4 kq = kb_rot();
		t = ray_box(o, d, pc_w(KB_C), kq, v3(KB_W / 2, KB_H / 2, 0.01f));
		if (t >= 0 && t < *best) {
			V3 l = qrot(qconj(kq), vsub(vadd(o, vmul(d, t)), pc_w(KB_C)));
			int k = kb_key_at(l.x, l.y);
			*best = t; *kind = LZ_GLASS; *idx = k;
			PC.kbHover[h] = k;
		}
	}
}
// where on the screen a point is (u, v 0..1 across and down; z: metres in front of the glass)
static void scr_uv(V3 p, float *u, float *v, float *z) {
	V3 l = qrot(qconj(pcRot), vsub(p, pc_w(PC_SCR_C)));
	*u = l.x / PC_SCR_W + 0.5f; *v = 0.5f - l.y / PC_SCR_H; *z = l.z;
}
// a free hand (holding only its mallet), after the laser's found what it points at
static void pc_input(int h, float dt, Haptic *hap) {
	const HandIn *H = &W.hands[h];
	bool clk = H->trigger > 0.55f || H->squeeze > 0.6f, edge = clk && !PC.clickWas[h], up = !clk && PC.clickWas[h];
	PC.clickWas[h] = clk;
	int kind = W.laserKind[h], idx = W.laserIdx[h];
	V3 o = H->aimPos, d = qrot(H->aimRot, v3(0, 0, -1));
	// touching the screen by laser: down, drag, up
	if (PC.toucher == h && PC.touchMode == 1) {
		V3 n = qrot(pcRot, v3(0, 0, 1)), c = pc_w(PC_SCR_C);
		float dn = vdot(d, n);
		if (fabsf(dn) > 1e-4f) {
			float t = vdot(vsub(c, o), n) / dn, u, v, z;
			scr_uv(vadd(o, vmul(d, t)), &u, &v, &z);
			u = clampf(u, 0, 1); v = clampf(v, 0, 1);
			if (fabsf(u - PC.tu) + fabsf(v - PC.tv) > 0.002f) { PC.tu = u; PC.tv = v; web_touch(2, u, v); }
		}
		if (up) { web_touch(1, PC.tu, PC.tv); PC.toucher = -1; }
	} else if (edge && PC.toucher < 0) {
		if (kind == LZ_WEB) {
			float u, v, z; scr_uv(W.laserHit[h], &u, &v, &z);
			PC.tu = clampf(u, 0, 1); PC.tv = clampf(v, 0, 1); PC.toucher = h; PC.touchMode = 1;
			web_touch(0, PC.tu, PC.tv);
			buzz(hap, 0.2f, 0.012f);
		} else if (kind == LZ_PCBTN) pc_button(idx, hap);
		else if (kind == LZ_PCKB) { PC.kbOpen = !PC.kbOpen; buzz(hap, 0.4f, 0.03f); }
		else if (kind == LZ_GLASS && idx >= 0) kb_press(idx, hap);
	}
	// the stick, pointing at the screen: scroll
	if (kind == LZ_WEB && fabsf(H->stickY) > 0.3f) {
		PC.scrollAcc[h] += -H->stickY * 1600 * dt;
		int dy = (int)PC.scrollAcc[h];
		if (dy) { web_scroll(dy); PC.scrollAcc[h] -= (float)dy; }
	} else PC.scrollAcc[h] = 0;
	// the mallet's head on the glass: a touchscreen
	V3 tip = W.tip[h];
	float u, v, z; scr_uv(tip, &u, &v, &z);
	bool inside = u >= 0 && u <= 1 && v >= 0 && v <= 1;
	if (PC.toucher == h && PC.touchMode == 2) {
		if (!inside || z > 0.03f || z < -0.15f) { web_touch(1, PC.tu, PC.tv); PC.toucher = -1; }
		else if (fabsf(u - PC.tu) + fabsf(v - PC.tv) > 0.002f) { PC.tu = u; PC.tv = v; web_touch(2, u, v); }
	} else if (PC.toucher < 0 && inside && z < TIP_R && PC.tipZ[h] >= TIP_R && z > -0.10f) {
		PC.tu = u; PC.tv = v; PC.toucher = h; PC.touchMode = 2;
		web_touch(0, u, v);
		buzz(hap, 0.3f, 0.015f);
	}
	PC.tipZ[h] = z;
	// the mallet's head on a bezel button or the beige keyboard
	int nb = -1;
	for (int i = 0; i < PC_NBTN; i++) if (vlen(vsub(tip, pc_w(pc_btn_l(i)))) < 0.035f) nb = i;
	bool nearKb = vlen(vsub(tip, pc_w(v3(-0.05f, 0.79f, 0.33f)))) < 0.10f && tip.y - pcPos.y < 0.83f;
	if (nb >= 0 && !PC.tipNearBtn[h]) pc_button(nb, hap);
	if (nearKb && !PC.tipNearKb[h]) { PC.kbOpen = !PC.kbOpen; buzz(hap, 0.4f, 0.03f); }
	PC.tipNearBtn[h] = nb >= 0; PC.tipNearKb[h] = nearKb;
	// the mallet's head on the glass keyboard: a key struck as it goes in
	if (PC.kbOpen && PC.kbAnim > 0.9f) {
		Q4 kq = kb_rot();
		V3 l = qrot(qconj(kq), vsub(tip, pc_w(KB_C)));
		if (l.z < TIP_R && PC.kbTipZ[h] >= TIP_R && l.z > -0.06f) { int k = kb_key_at(l.x, l.y); if (k >= 0) kb_press(k, hap); }
		if (fabsf(l.z) < 0.06f && PC.kbHover[h] < 0) PC.kbHover[h] = kb_key_at(l.x, l.y);
		PC.kbTipZ[h] = l.z;
	} else PC.kbTipZ[h] = 1;
}
static void pc_update(float dt) {
	web_frame();
	if (web_take_keys()) PC.kbOpen = true;
	if (PC.toucher >= 0 && !W.hands[PC.toucher].valid) { web_touch(1, PC.tu, PC.tv); PC.toucher = -1; }
	PC.kbAnim += ((PC.kbOpen ? 1.0f : 0.0f) - PC.kbAnim) * fminf(1, dt * 12);
	if (PC.kbFlashT > 0 && (PC.kbFlashT -= dt) <= 0) PC.kbFlash = -1;
	for (int i = 0; i < PC_NBTN; i++) PC.btnFlash[i] = fmaxf(0, PC.btnFlash[i] - dt * 4);
	if (PC.kbAnim > 0.01f) kb_redraw();
}
static unsigned keycapTex,towerTex;
static void pc_details(void){
	static uint32_t keys[960*320],tower[256*576];
	Canvas c={keys,960,320};
	cv_clear(&c,rgb(0x393835));
	static const char *rows[][15]={
		{"ESC","1","2","3","4","5","6","7","8","9","0","-","=","BACK"},
		{"TAB","Q","W","E","R","T","Y","U","I","O","P","[","]"},
		{"CAPS","A","S","D","F","G","H","J","K","L",";","'","ENTER"},
		{"SHIFT","Z","X","C","V","B","N","M",",",".","/","SHIFT"},
		{"CTRL","ALT","","ALT","CTRL","<",">"}};
	for(int j=0;j<5;j++){
		int x=0;
		for(int k=0;k<14&&rows[j][k];k++){
			const char *name=rows[j][k];
			int w=j==4?(k==2?432:k>=5?72:96):!rows[j][k+1]?960-x:k==0?64+j*20:64;
			int y=j*64;
			bool dark=strlen(name)>1;
			cv_rect(&c,x+2,y+2,w-4,61,rgb(0x88877f));
			cv_rect(&c,x+4,y+2,w-8,55,rgb(0xf6efdb));
			cv_rect(&c,x+5,y+5,w-10,51,rgb(j==0&&!k?0xc16b42:dark?0xb2b2a7:0xe2dfce));
			cv_rect(&c,x+8,y+7,w-16,3,rgba(0x524736,38));
			cv_text(&c,name,x+w/2,y+15,2,rgb(0x333736),1);
			x+=w;
		}
	}
	keycapTex=gfx_tex_create(960,320,keys,false);
	c=(Canvas){tower,256,576}; cv_clear(&c,rgb(0xcac9ba));
	cv_frame(&c,3,3,250,570,rgb(0xe6e5d7));
	for(int i=0;i<2;i++){
		int y=26+i*73;
		cv_rect(&c,18,y,220,69,rgb(0x524f48));
		cv_rect(&c,20,y+3,216,64,rgb(0xd9d8cb));
		cv_rect(&c,31,y+13,194,23,rgb(0x3a3c38));
		if(!i)cv_rect(&c,33,y+15,190,18,rgb(0xc5c4ba));
		else cv_rect(&c,33,y+18,190,4,rgb(0x141511));
		cv_text(&c,i?"HD":"CD",40,y+43,1,rgb(0x585858),0);
		cv_rect(&c,187,y+44,28,12,rgb(0x828076));cv_rect(&c,188,y+45,26,8,rgb(0xf3eeda));
		cv_rect(&c,64,y+45,12,5,rgb(0x536252));
	}
	cv_text(&c,"STUDIO",85,231,2,rgb(0x444948),1);
	cv_rect(&c,38,265,46,4,rgb(0xb86d37)); cv_rect(&c,86,265,46,4,rgb(0x67857a));
	cv_text(&c,"486 DX",83,281,1,rgb(0x555751),1);
	for(int i=0;i<17;i++)for(int j=0;j<3;j++){
		cv_rect(&c,24+j*71,366+i*10,64,6,rgb(0xe7e3d8));
		cv_rect(&c,24+j*71,366+i*10,64,4,rgb(0x484943));
	}
	towerTex=gfx_tex_create(256,576,tower,false);
}

static void pc_init(void) {
	pc_details();
	kb_layout();
	memset(kbPx, 0, sizeof kbPx);
	kbTex = gfx_tex_create(KB_TW, KB_TH, kbPx, false);
	static uint32_t sp[512 * 64];
	Canvas c = { sp, 512, 64 };
	cv_clear(&c, rgb(0xaba99f));
	for (int i = 0; i < PC_NBTN; i++) {
		int x = i * 128 + 6, w = 116;
		cv_rect(&c, x, 8, w, 48, rgb(0x9d957f)); cv_rect(&c, x + 2, 10, w - 4, 44, rgb(0xe5e4d8));
		cv_text(&c, PC_BTN_NAME[i], x + w / 2, 24, 1, rgb(0x3a352b), 1);
	}
	pcStripTex = gfx_tex_create(512, 64, sp, false);
}

// ---- drawing
static void pbox(V3 l, V3 s, uint32_t hex, float emit) { gfx_draw(MESH_BOX, mtrs(pc_w(l), pcRot, s), hexcol(hex, 1), 0, NULL, emit); }
static void draw_pc(void) {
	const uint32_t beige = 0xd5d4c6, beige2 = 0xb2b1a6, wood = 0x715039;
	// the desk
	pbox(v3(0, PC_DESK_H - 0.02f, .05f), v3(1.16f, 0.04f, 0.76f), wood, 0);
	pbox(v3(PC_SCR_C.x,.753f,-.04f),v3(.44f,.026f,.39f),beige2,0);
	pbox(v3(0,.62f,-.27f),v3(1.08f,.16f,.034f),0x553a29,0);
	for (int k = 0; k < 4; k++) pbox(v3(k & 1 ? 0.53f : -0.53f, (PC_DESK_H - 0.04f) / 2, k & 2 ? 0.27f : -0.27f), v3(0.05f, PC_DESK_H - 0.04f, 0.05f), 0x4a3320, 0);
	// the CRT: its bezel, its body, the tube's back
	pbox(v3(PC_SCR_C.x, 1.055f, 0.15f), v3(0.591f, 0.58f, 0.04f), beige, 0);
	pbox(v3(PC_SCR_C.x, 1.055f, -0.03f), v3(0.58f, 0.54f, 0.34f), beige2, 0);
	pbox(v3(PC_SCR_C.x, 1.08f, -0.31f), v3(0.40f, 0.36f, 0.24f), beige2, 0);
	pbox(v3(0,.735f,.432f),v3(1.16f,.009f,.006f),0xb08257,0);
	pbox(v3(0,.707f,.432f),v3(1.16f,.009f,.006f),0x402f25,0);
	pbox(v3(-.05f,1.055f,.124f),v3(.587f,.575f,.008f),0x585953,0);
	pbox(v3(-.05f,1.105f,.1705f),v3(.523f,.399f,.001f),0x292e31,0);
	for(int j=-1;j<=1;j+=2){
		pbox(v3(-.05f+j*.271f,1.105f,.175f),v3(.023f,.432f,.014f),beige2,0);
		pbox(v3(-.05f,1.105f+j*.206f,.175f),v3(.522f,.015f,.014f),beige2,0);
		pbox(v3(-.05f+j*.28f,1.105f,.177f),v3(.022f,.429f,.012f),beige,0);
		pbox(v3(-.05f,1.105f+j*.219f,.177f),v3(.582f,.017f,.012f),beige,0);
		for(int i=0;i<14;i++)pbox(v3(-.05f+j*.290f,1.218f,.091f-i*.017f),v3(.002f,.108f,.008f),0x55574f,0);
	}
	for(int i=0;i<8;i++)pbox(v3(-.307f+i*.012f,.785f,.171f),v3(.009f,.004f,.002f),0x585952,0);
	pbox(v3(.216f,.800f,.173f),v3(.033f,.023f,.007f),0x6c6b63,0);
	pbox(v3(.216f,.801f,.177f),v3(.029f,.017f,.005f),0xeae5dc,0);
	// the screen: the browser, live (until it's up: a dark glass and a word)
	unsigned wt = web_tex();
	M4 sm = mtrs(pc_w(PC_SCR_C), pcRot, v3(PC_SCR_W, PC_SCR_H, 1));
	if (wt) { float uv[4] = { 0, 0, 1, 1 }; gfx_draw_ext(MESH_QUAD, sm, wt, uv, col(1, 1, 1, 1), 0.0f); }
	else gfx_draw(MESH_QUAD, sm, hexcol(0x0d1a14, 1), 0, NULL, 1.0f);
	// the buttons under it
	{
		float uv[4] = { 0, 0, 1, 1 };
		gfx_draw(MESH_QUAD, mtrs(pc_w(v3(PC_SCR_C.x, PC_BTN_Y, PC_SCR_C.z + 0.002f)), pcRot, v3(PC_SCR_W, PC_SCR_W / 8, 1)), col(1, 1, 1, 1), pcStripTex, uv, 0.35f);
		for (int i = 0; i < PC_NBTN; i++) {
			bool lit = PC.btnFlash[i] > 0 || (i == 3 && PC.kbOpen);
			for (int h = 0; h < 2; h++) if (W.hands[h].valid && W.laserKind[h] == LZ_PCBTN && W.laserIdx[h] == i) lit = true;
			if (lit) gfx_draw(MESH_QUAD, mtrs(pc_w(vadd(pc_btn_l(i), v3(0, -0.026f, 0.001f))), pcRot, v3(PC_SCR_W / PC_NBTN - 0.02f, 0.006f, 1)), hexcol(0x5cc9b5, 1), 0, NULL, 1.0f);
		}
	}
	pbox(v3(PC_SCR_C.x + 0.233f, 0.80f, 0.172f), v3(.008f,.005f,.004f), web_loading() ? 0xf0b040 : 0x5cd67a, 1.0f);   // the power light
	// Removable front bezel, two drive bays, a recessed switch and status lights.
	pbox(v3(.43f,.97f,-.05f),v3(.20f,.46f,.46f),beige2,0);
	pbox(v3(.43f,.97f,.159f),v3(.202f,.459f,.004f),0x42443e,0);
	pbox(v3(.43f,.97f,.173f),v3(.204f,.46f,.021f),beige,0);
	gfx_draw(MESH_QUAD,mtrs(pc_w(v3(.43f,.97f,.184f)),pcRot,v3(.201f,.456f,1)),col(1,1,1,1),towerTex,NULL,.12f);
	Q4 face=qmul(pcRot,qaxis(v3(1,0,0),1.5707963f));
	for(int i=0;i<2;i++){
		float w=i?.024f:.031f;
		gfx_draw(MESH_CYL,mtrs(pc_w(v3(.482f,.995f,.185f+i*.003f)),face,v3(w,.005f,w)),hexcol(i?0x9e9f97:0x454640,1),0,NULL,.05f);
		pbox(v3(.471f+i*.018f,.96f,.185f),v3(.008f,.005f,.003f),i?0xf1a459:0x89bf78,i&& !web_loading()?.04f:.84f);
	}
	bool lit=PC.kbOpen;
	for(int h=0;h<2;h++)if(W.hands[h].valid&&W.laserKind[h]==LZ_PCKB)lit=true;
	pbox(v3(-.05f,.751f,.33f),v3(.46f,.022f,.16f),lit?0xece8d8:beige,lit?.18f:0);
	pbox(v3(-.05f,.762f,.327f),v3(.436f,.005f,.14f),0x323330,0);
	Q4 top=qmul(pcRot,qaxis(v3(1,0,0),-1.5707963f));
	for(int i=0;i<5;i++){
		float z=.273f+i*.027f,y=.771f-i*.001f;
		pbox(v3(-.05f,y-.004f,z),v3(.43f,.009f,.026f),0x99998f,0);
		float uv[]={0,i*.2f,1,(i+1)*.2f};
		gfx_draw(MESH_QUAD,mtrs(pc_w(v3(-.05f,y+.001f,z)),top,v3(.431f,.027f,1)),col(1,1,1,1),keycapTex,uv,.18f);
	}
	pbox(v3(.325f,.742f,.324f),v3(.218f,.004f,.192f),0x293c40,0);
	gfx_draw(MESH_SPHERE,mtrs(pc_w(v3(.316f,.755f,.335f)),pcRot,v3(.068f,.041f,.110f)),hexcol(beige2,1),0,NULL,.04f);
	for(int j=-1;j<=1;j+=2)
		gfx_draw(MESH_SPHERE,mtrs(pc_w(v3(.316f+j*.015f,.757f,.306f)),pcRot,v3(.029f,.028f,.056f)),hexcol(beige,1),0,NULL,.08f);
	for(int j=0;j<2;j++){
		V3 prev=pc_w(j?v3(.316f,.754f,.29f):v3(-.215f,.753f,.26f));
		for(int i=1;i<=12;i++){
			float u=i/12.f;
			V3 cur=pc_w(v3(j?.315f-.048f*sinf(u*4):-.215f-.16f*sinf(u*2.5f),.747f+.012f*sinf(u*3.14f),.265f-u*.52f));
			draw_beam(prev,cur,hexcol(0x88867e,1),.005f,0);prev=cur;
		}
	}
}
static void draw_glass(void) {   // last: it's see-through
	if (PC.kbAnim < 0.01f) return;
	float a = PC.kbAnim, s = 0.85f + 0.15f * a;
	Q4 kq = kb_rot();
	V3 c = pc_w(vadd(KB_C, v3(0, -0.06f * (1 - a), 0)));
	float uv[4] = { 0, 0, 1, 1 };
	gfx_draw(MESH_QUAD, mtrs(c, kq, v3(KB_W * s, KB_H * s, 1)), col(1, 1, 1, 0.78f * a), kbTex, uv, 0.9f);
	// its bright rim
	V3 ex = qrot(kq, v3(KB_W * s / 2, 0, 0)), ey = qrot(kq, v3(0, KB_H * s / 2, 0));
	Col rim = col(0.85f, 0.95f, 1.0f, 0.8f * a);
	V3 p[4] = { vsub(vsub(c, ex), ey), vsub(vadd(c, ex), ey), vadd(vadd(c, ex), ey), vadd(vsub(c, ex), ey) };
	for (int e = 0; e < 4; e++) draw_beam(p[e], p[(e + 1) % 4], rim, 0.003f, 1.0f);
}
void world_debug_pc(int openKb, const char *type) {
	PC.kbOpen = openKb != 0;
	if (type && *type && strcmp(type, "x")) {   // (tap the page's middle, half way down: Google's search box; then type)
		web_touch(0, 0.5f, 0.52f); web_touch(1, 0.5f, 0.52f);
		web_type(type, 0); web_type(NULL, 2);
	}
}

// ---------------------------------------------------------------- the pedalboard
// A board on a low stand near you, an amp at its end. The FM-1's sound runs out of a jack on its side, along the floor
// into the first pedal, through each pedal in the order they sit (left to right), and on into the amp (fx.c). Grip a
// pedal to lift it; let go over a slot to set it there (onto another pedal: they swap). Grip a pedal's knob and twist
// (or point the stick); strike its footswitch with a mallet to switch it on or off.
#define PB_PITCH 0.17f
#define PED_W 0.15f
#define PED_D 0.27f
#define PED_H 0.06f
#define PB_TILT 0.22f
#define PB_TOPY 0.50f
#define PB_W (FX_SLOTS * PB_PITCH + 0.08f)
#define PB_D 0.36f
#define PB_KNOB_R 0.017f
#define PB_FOOT_Z 0.095f
#define PB_FOOT_R 0.024f
#define DK_W 0.50f
#define DK_D 0.34f
#define DK_H 0.08f
enum { DK_REW, DK_STOP, DK_PLAY, DK_REC, DK_SAVE, DK_ARM0 };
#define DK_BTNS (DK_ARM0 + TAPE_TRACKS)
#define PFACE_W 320
#define PFACE_H 576
typedef struct { int slot; V3 p; Q4 q; V3 from; Q4 fromQ; float t; int carry; float knob[FX_KNOBS]; bool on; } Pedal;
static struct {
	V3 pos; float yaw; Q4 yq, tq; V3 topC;
	int slot[FX_SLOTS];
	Pedal ped[FX_PEDALS];
	int carry[2], knobH[2], knobP[2], hoverP[2], hoverK[2], foot[2];   // per hand: what it carries / twists / is near / presses
	float twist[2], repeat[2]; V3 prevUp[2], prevTip[2]; bool trigWas[2], byTrig[2];
	unsigned faceTex;
	int lblFloat, lblDesc;
	char path[300];
} PB;
static uint32_t pfacePx[2048 * PFACE_H];
static V3 dk_world(V3 l); static V3 dk_knob_local(int t); static void dk_hand(int h, V3 tipW, V3 prevW, Haptic *hap);
static int dk_btn_near(V3 gripW); static void dk_press(int b, Haptic *hap); static V3 dk_btn_local(int b); static void dk_init(void); static void dk_update(float dt);
static void draw_deck(void); static V3 dk_jack(bool out); static float dk_level_get(int t); static void dk_level_set(int t, float v);

static void pb_frame(void) {
	PB.yq = qaxis(v3(0, 1, 0), PB.yaw);
	PB.tq = qmul(PB.yq, qaxis(v3(1, 0, 0), PB_TILT));
	PB.topC = vadd(PB.pos, qrot(PB.yq, v3(0, PB_TOPY, 0)));
}
static void pb_slot_pose(int s, V3 *p, Q4 *q) {
	*p = vadd(PB.topC, qrot(PB.tq, v3((s - (FX_SLOTS - 1) * 0.5f) * PB_PITCH, PED_H / 2, 0)));
	*q = PB.tq;
}
static V3 pb_amp_pos(void) { return vadd(PB.pos, qrot(PB.yq, v3(PB_W / 2 + 0.30f, 0, -0.02f))); }   // (beside the board's right end: behind it, only the cords)
// a pedal's knob k, in the pedal's own frame (x across, z toward you, on its top)
static V3 pb_knob_local(int p, int k) {
	if (FX_INFO[p].nknob == 3) return v3((k - 1) * 0.045f, PED_H / 2, -0.08f);
	return v3(k & 1 ? 0.036f : -0.036f, PED_H / 2, k & 2 ? -0.04f : -0.095f);
}
static V3 pb_world(int p, V3 local) { return vadd(PB.ped[p].p, qrot(PB.ped[p].q, local)); }
static V3 pb_local(int p, V3 w) { return qrot(qconj(PB.ped[p].q), vsub(w, PB.ped[p].p)); }

// what the board there would cut into (-1: no place for it)
static int pb_hits(V3 p, float yaw, V3 stand, int stop) {
	Q4 q = qaxis(v3(0, 1, 0), yaw);
	float ax0 = -(BODY_W / 2 + 0.62f), ax1 = BODY_W / 2 + 0.75f, az0 = DEV.z - BODY_D / 2 - 0.35f, az1 = stand.z + 0.25f;
	float bx0 = 1e9f, bx1 = -1e9f, bz0 = 1e9f, bz1 = -1e9f, sx0 = 1e9f, sx1 = -1e9f, sz0 = 1e9f, sz1 = -1e9f, cx0 = 1e9f, cx1 = -1e9f, cz0 = 1e9f, cz1 = -1e9f;
	for (int k = 0; k < 4; k++) {   // the board and amp themselves; the shelf and the PC with room to stand at them
		V3 c = vadd(p, qrot(q, v3(k & 1 ? PB_W / 2 + 0.58f : -PB_W / 2 - DK_W - 0.13f, 0, k & 2 ? PB_D / 2 + 0.03f : -PB_D / 2 - 0.50f)));
		bx0 = fminf(bx0, c.x); bx1 = fmaxf(bx1, c.x); bz0 = fminf(bz0, c.z); bz1 = fmaxf(bz1, c.z);
		V3 s = vadd(shelfPos, qrot(shelfRot, v3(k & 1 ? (HUB_HW + 0.05f) * shelfScale : -(HUB_HW + 0.05f) * shelfScale, 0, k & 2 ? 0.75f : -0.25f)));
		sx0 = fminf(sx0, s.x); sx1 = fmaxf(sx1, s.x); sz0 = fminf(sz0, s.z); sz1 = fmaxf(sz1, s.z);
		V3 d = vadd(pcPos, qrot(pcRot, v3(k & 1 ? 0.58f : -0.58f, 0, k & 2 ? 0.95f : -0.36f)));
		cx0 = fminf(cx0, d.x); cx1 = fmaxf(cx1, d.x); cz0 = fminf(cz0, d.z); cz1 = fmaxf(cz1, d.z);
	}
	if (bx1 > ax0 && bx0 < ax1 && bz1 > az0 && bz0 < az1) return -1;
	if (bx1 > sx0 && bx0 < sx1 && bz1 > sz0 && bz0 < sz1) return -1;
	if (bx1 > cx0 && bx0 < cx1 && bz1 > cz0 && bz0 < cz1) return -1;
	if (p.z < stand.z + 0.85f) return -1;   // (behind you: never round by the synth or in front of it)
	{ V3 l = qrot(qconj(q), vsub(stand, p)); if (fabsf(l.x) < PB_W / 2 + 0.25f && l.z > -PB_D / 2 - 0.6f && l.z < PB_D / 2 + 0.25f) return -1; }   // (not where you stand)
	float bl = -PB_W / 2 - DK_W - 0.13f, br = PB_W / 2 + 0.58f;   // (the deck, the board, the amp; behind: the cords on the floor)
	int n = room_box_hits(vadd(p, qrot(q, v3((bl + br) / 2, 0.30f, -0.21f))), q, v3((br - bl) / 2, 0.30f, PB_D / 2 + 0.24f), stop) * 4;
	if (n < stop) n += room_box_hits(vadd(p, qrot(q, v3(0, 0.55f, PB_D / 2 + 0.25f))), q, v3(PB_W / 2, 0.45f, 0.22f), stop) * 2;   // (room to stand at it)
	if (n < stop) n += sight_hits(stand, vadd(p, qrot(q, v3(0, 0.80f, PB_D / 2 + 0.10f))), stop);
	return n;
}
static void place_board(void) {
	V3 stand = v3(0.0f, 0.0f, DEV.z + BODY_D / 2 + 0.30f);
	V3 home = v3(stand.x - 0.45f, 0.0f, stand.z + 1.35f);   // (behind you, a step back and a little to the left)
	float best = 1e9f; int bestHits = 1 << 30; V3 bp = home; float by = atan2f(stand.x - home.x, stand.z - home.z);
	static const float TURN[5] = { 0, 0.4f, -0.4f, 0.8f, -0.8f };
	for (int r = 0; r < 22; r++)
		for (int a = 0; a < 48; a++)
		for (int ti = 0; ti < 5; ti++) {
			float d = 1.0f + r * 0.15f, ang = a * (6.2831853f / 48);
			V3 p = v3(stand.x + d * sinf(ang), 0.0f, stand.z + d * cosf(ang));
			float yaw = atan2f(stand.x - p.x, stand.z - p.z) + TURN[ti];
			V3 off = vsub(p, home);
			float cost = sqrtf(off.x * off.x + off.z * off.z) + (p.z < stand.z - 0.3f ? 0.8f : 0) + d * 0.3f + fabsf(TURN[ti]) * 0.3f;
			if (bestHits == 0 && cost >= best) continue;
			int n = pb_hits(p, yaw, stand, bestHits == (1 << 30) ? 1 << 30 : bestHits + 1);
			if (n < 0 || n > bestHits || (n == bestHits && cost >= best)) continue;
			best = cost; bestHits = n; bp = p; by = yaw;
		}
	PB.pos = bp; PB.yaw = by;
	pb_frame();
	for (int p = 0; p < FX_PEDALS; p++) if (PB.ped[p].carry < 0) { pb_slot_pose(PB.ped[p].slot, &PB.ped[p].p, &PB.ped[p].q); PB.ped[p].t = 1; }
	LOGI("pedalboard: at (%.2f, %.2f) facing %.0f deg, %d in the way", bp.x, bp.z, by * 57.29578f, bestHits);
}

static void pb_sync_fx(void) {
	int s[FX_SLOTS];
	for (int i = 0; i < FX_SLOTS; i++) s[i] = PB.slot[i] >= 0 && PB.ped[PB.slot[i]].carry < 0 ? PB.slot[i] : -1;
	fx_order(s);
	for (int p = 0; p < FX_PEDALS; p++) { fx_on(p, PB.ped[p].on); for (int k = 0; k < FX_KNOBS; k++) fx_set(p, k, PB.ped[p].knob[k]); }
}
static void pb_save(void) {
	FILE *f = fopen(PB.path, "wb");
	if (!f) return;
	fwrite("PB1", 1, 3, f);
	fwrite(PB.slot, sizeof PB.slot, 1, f);
	for (int p = 0; p < FX_PEDALS; p++) { uint8_t on = PB.ped[p].on; fwrite(&on, 1, 1, f); fwrite(PB.ped[p].knob, sizeof PB.ped[p].knob, 1, f); }
	fclose(f);
}
static void pb_load(void) {
	FILE *f = fopen(PB.path, "rb");
	if (!f) return;
	char mg[3]; int s[FX_SLOTS]; bool ok = fread(mg, 1, 3, f) == 3 && !memcmp(mg, "PB1", 3) && fread(s, sizeof s, 1, f) == 1;
	if (ok) {   // (each pedal once, in a slot)
		int seen = 0;
		for (int i = 0; i < FX_SLOTS; i++) if (s[i] >= FX_PEDALS || (s[i] >= 0 && (seen >> s[i] & 1))) ok = false; else if (s[i] >= 0) seen |= 1 << s[i];
		if (seen != (1 << FX_PEDALS) - 1) ok = false;
	}
	if (ok) {
		memcpy(PB.slot, s, sizeof s);
		for (int i = 0; i < FX_SLOTS; i++) if (s[i] >= 0) PB.ped[s[i]].slot = i;
		for (int p = 0; p < FX_PEDALS; p++) {
			uint8_t on; float k[FX_KNOBS];
			if (fread(&on, 1, 1, f) != 1 || fread(k, sizeof k, 1, f) != 1) break;
			PB.ped[p].on = on;
			for (int j = 0; j < FX_KNOBS; j++) PB.ped[p].knob[j] = clampf(k[j], 0, 1);
		}
	}
	fclose(f);
}
// the pedals' faces: paint, name, the knobs' names under them
static unsigned cabCloth;
static void pb_faces(void) {
	Canvas c={pfacePx,2048,PFACE_H};
	unsigned seed=971;
	for(int p=0;p<FX_PEDALS;p++){
		const FxInfo *I=FX_INFO+p;
		int x=p*PFACE_W;
		uint32_t paint=I->color,ink=I->ink;
		cv_rect(&c,x,0,320,576,rgb(paint));
		for(int i=0;i<47000;i++){
			seed=seed*1664525u+1013904223u;
			cv_rect(&c,x+((seed>>8)%320),(seed>>17)%576,1,1,rgba(seed&1?0xffffff:0,17));
		}
		cv_frame(&c,x+4,4,312,568,rgba(0xffffff,95));
		cv_frame(&c,x+9,9,302,558,rgba(0,90));
		for(int j=0;j<4;j++){
			int u=x+(j&1?299:21),v=j&2?553:23;
			cv_disc(&c,u,v,9,rgb(0x363432));cv_disc(&c,u,v-1,7,rgb(0xb4afa5));
			cv_line(&c,u-4,v+3,u+4,v-5,rgb(0x3c3834));cv_line(&c,u-4,v-5,u+4,v+3,rgb(0x3c3834));
		}
		for(int k=0;k<I->nknob;k++){
			V3 l=pb_knob_local(p,k);
			int u=x+160+l.x*320/PED_W,v=288+l.z*576/PED_D;
			cv_disc(&c,u,v+4,41,rgba(0,140));
			for(int i=0;i<=10;i++){
				float a=(i-5)*.471239f, r=i%5?44:47;
				cv_line(&c,u+39*sinf(a),v-39*cosf(a),u+r*sinf(a),v-r*cosf(a),rgb(ink));
				if(i%5==0)cv_disc(&c,u+r*sinf(a),v-r*cosf(a),2.5,rgb(ink));
			}
			cv_text(&c,I->knob[k],u,v+40,strlen(I->knob[k])>5?1:2,rgb(ink),1);
		}
		int stripe=I->nknob==4?284:236;
		cv_rect(&c,x+14,stripe,292,64,rgb(ink));
		cv_text(&c,I->name,x+160,stripe+5,4,rgb(paint),1);
		cv_rect(&c,x+14,stripe+69,292,3,rgb(ink));
		char model[28];snprintf(model,sizeof model,"FM  /  FX  0%d",p+1);
		cv_text(&c,model,x+160,stripe+79,1,rgb(ink),1);
		cv_disc(&c,x+160,400,20,rgb(0x15181a));
		cv_disc(&c,x+160,400,16,rgb(0xa6a39a));
		cv_disc(&c,x+160,491,61,rgba(0,110));
		cv_disc(&c,x+160,490,57,rgb(0xbab4a8));
		cv_disc(&c,x+160,490,54,rgb(0x363635));
		cv_text(&c,"IN",x+56,483,2,rgb(ink),1);
		cv_text(&c,"OUT",x+260,483,2,rgb(ink),1);
	}
	PB.faceTex=gfx_tex_create(2048,PFACE_H,pfacePx,false);
	static uint32_t weave[512*320];
	Canvas cloth={weave,512,320};
	for(int y=0;y<320;y++)for(int x=0;x<512;x++){
		int t=(y%7<3?19:0)+((x+y/7*3)%6<3?30:0);
		weave[512*y+x]=rgb(0x312c25+t*0x010101);
	}
	cv_frame(&cloth,4,4,504,312,rgb(0xc0a777));
	cv_rect(&cloth,347,24,136,44,rgb(0x171813));cv_text(&cloth,"FM / 12",415,33,2,rgb(0xe2cd9f),1);
	cabCloth=gfx_tex_create(512,320,weave,false);
}
static void pb_init(void) {
	for (int i = 0; i < FX_SLOTS; i++) PB.slot[i] = i < FX_PEDALS ? i : -1;
	for (int p = 0; p < FX_PEDALS; p++) {
		PB.ped[p].slot = p; PB.ped[p].carry = -1; PB.ped[p].t = 1;
		PB.ped[p].on = p == FX_NEBULA || p == FX_DELAY;   // (the big reverb and the delay on to start)
		for (int k = 0; k < FX_KNOBS; k++) PB.ped[p].knob[k] = FX_INFO[p].def[k];
	}
	for (int h = 0; h < 2; h++) PB.carry[h] = PB.knobH[h] = PB.hoverP[h] = PB.foot[h] = -1;
	snprintf(PB.path, sizeof PB.path, "%s/pedals.save", W.dataDir);
	pb_load();
	fx_init(WORLD_RATE);
	pb_sync_fx();
	pb_faces();
	PB.lblFloat = label_add("PEDALBOARD", 0xf4ecd8); PB.lblDesc = label_add_sc("GRIP A PEDAL TO MOVE IT", 0xa9bcc0, 1);
	dk_init();
	place_board();
	in_init();
	in_place();
}

// the hand's grip at a pedal's knob (or the mallet's head): pedal*8 + knob, or -1
static int pb_knob_near(V3 gripW, V3 tipW) {
	int best = -1; float bd = 0.05f;
	for (int p = 0; p < FX_PEDALS; p++) {
		if (PB.ped[p].carry >= 0) continue;
		for (int k = 0; k < FX_INFO[p].nknob; k++) {
			V3 kw = pb_world(p, vadd(pb_knob_local(p, k), v3(0, 0.012f, 0)));
			float d = fminf(vlen(vsub(gripW, kw)), vlen(vsub(tipW, kw)) + 0.01f);
			if (d < bd) { bd = d; best = p * 8 + k; }
		}
	}
	for (int t = 0; t < TAPE_TRACKS; t++) {   // (the tape deck's level knobs: "pedal" FX_PEDALS)
		V3 kw = dk_world(vadd(dk_knob_local(t), v3(0, 0.012f, 0)));
		float d = fminf(vlen(vsub(gripW, kw)), vlen(vsub(tipW, kw)) + 0.01f);
		if (d < bd) { bd = d; best = FX_PEDALS * 8 + t; }
	}
	return best;
}
static int pb_pedal_near(V3 gripW) {
	int best = -1; float bd = 1e9f;
	for (int p = 0; p < FX_PEDALS; p++) {
		if (PB.ped[p].carry >= 0) continue;
		V3 l = pb_local(p, gripW);
		if (fabsf(l.x) < PED_W / 2 + 0.04f && fabsf(l.z) < PED_D / 2 + 0.04f && l.y > -PED_H / 2 - 0.02f && l.y < PED_H / 2 + 0.07f) {
			float d = l.x * l.x + l.z * l.z;
			if (d < bd) { bd = d; best = p; }
		}
	}
	return best;
}
static bool pb_carrying(int h) { return PB.carry[h] >= 0; }
// squeeze: take a knob or a pedal (true if it did)
// the laser at a pedal: a knob (pedal*8 + knob; the deck's FX_PEDALS*8 + track), a footswitch (100 + pedal), a deck button (200 + b)
#include "loop_bridge.inc"
static int pb_laser_idx[2] = { -1, -1 };
static void pb_laser(V3 o, V3 d, float *best, int *kind, int *idx) {
	V3 l=loop_local(o),dir=qrot(qconj(loop_rot()),d);
	if(dir.z<-.005f){
		float t=-l.z/dir.z;
		int id=loop_pick(vadd(l,vmul(dir,t)));
		if(t>.025f&&t<*best&&id>=0){*best=t;*kind=LZ_PEDAL;*idx=300+id;}
	}
	for (int p = 0; p <= FX_PEDALS; p++) {
		if (p < FX_PEDALS && PB.ped[p].carry >= 0) continue;
		int nk = p < FX_PEDALS ? FX_INFO[p].nknob : TAPE_TRACKS;
		for (int k = 0; k < nk; k++) {
			V3 kw = p < FX_PEDALS ? pb_world(p, vadd(pb_knob_local(p, k), v3(0, 0.012f, 0))) : dk_world(vadd(dk_knob_local(k), v3(0, 0.012f, 0)));
			float miss, t = ray_seg(o, d, kw, kw, &miss);
			if (miss < 0.028f && t > 0.05f && t < *best) { *best = t; *kind = LZ_PEDAL; *idx = p * 8 + k; }
		}
		if (p < FX_PEDALS) {
			V3 fw = pb_world(p, v3(0, PED_H / 2 + 0.008f, PB_FOOT_Z));
			float miss, t = ray_seg(o, d, fw, fw, &miss);
			if (miss < 0.034f && t > 0.05f && t < *best) { *best = t; *kind = LZ_PEDAL; *idx = 100 + p; }
		}
	}
	for (int b = 0; b < DK_BTNS; b++) {
		V3 bw = dk_world(vadd(dk_btn_local(b), v3(0, 0.008f, 0)));
		float miss, t = ray_seg(o, d, bw, bw, &miss);
		if (miss < 0.024f && t > 0.05f && t < *best) { *best = t; *kind = LZ_PEDAL; *idx = 200 + b; }
	}
}
// pull the trigger (or squeeze) with the laser on it: a footswitch or button presses; a knob is held: twist (or the stick)
static bool pb_laser_act(int h, int i, Haptic *hap) {
	if(i>=300){loop_press(i-300,hap);return true;}
	if (i >= 200) { dk_press(i - 200, hap); return true; }
	if (i >= 100) {
		int p = i - 100;
		PB.ped[p].on = !PB.ped[p].on; fx_on(p, PB.ped[p].on);
		buzz(hap, 0.55f, 0.03f); pb_save();
		return true;
	}
	if (i < 0) return false;
	PB.knobH[h] = i; PB.twist[h] = 0; PB.prevUp[h] = qrot(W.hands[h].gripRot, v3(0, 1, 0));
	buzz(hap, 0.3f, 0.02f);
	return true;
}
static int pb_hover(int h) { return PB.hoverP[h]; }
static bool pb_grab(int h, Haptic *hap) {
	const HandIn *H = &W.hands[h];
	if (W.laserKind[h] == LZ_PEDAL) return pb_laser_act(h, W.laserIdx[h], hap);
	int db = dk_btn_near(finger(H));
	if (db >= 0) { dk_press(db, hap); return true; }   // (a deck button, squeezed at)
	int kn = pb_knob_near(finger(H), W.empty[h] ? v3(0, -99, 0) : W.tip[h]);   // (at the hand, or at the mallet's head)
	if (kn >= 0) {
		PB.knobH[h] = kn; PB.twist[h] = 0; PB.prevUp[h] = qrot(H->gripRot, v3(0, 1, 0));
		buzz(hap, 0.3f, 0.02f);
		return true;
	}
	int p = pb_pedal_near(finger(H));
	if (p < 0) return false;
	PB.carry[h] = p; PB.ped[p].carry = h;
	PB.ped[p].from = qrot(qconj(H->gripRot), vsub(PB.ped[p].p, H->gripPos));   // (held where it was taken)
	PB.ped[p].fromQ = qmul(qconj(H->gripRot), PB.ped[p].q);
	pb_sync_fx();   // (lifted out of the chain)
	buzz(hap, 0.4f, 0.04f);
	return true;
}
static void pb_put_down(int h) {
	int p = PB.carry[h];
	if (p < 0) return;
	PB.carry[h] = -1; PB.ped[p].carry = -1;
	int best = -1; float bd = 0.20f;   // the slot nearest where it's let go
	for (int s = 0; s < FX_SLOTS; s++) {
		V3 sp; Q4 sq; pb_slot_pose(s, &sp, &sq);
		float d = vlen(vsub(sp, PB.ped[p].p));
		if (d < bd) { bd = d; best = s; }
	}
	if (best >= 0 && best != PB.ped[p].slot) {
		int other = PB.slot[best], mine = PB.ped[p].slot;
		PB.slot[mine] = other; PB.slot[best] = p;
		PB.ped[p].slot = best;
		if (other >= 0 && PB.ped[other].carry < 0) {
			PB.ped[other].slot = mine;
			PB.ped[other].from = PB.ped[other].p; PB.ped[other].fromQ = PB.ped[other].q; PB.ped[other].t = 0;
		} else if (other >= 0) PB.ped[other].slot = mine;
	}
	PB.ped[p].from = PB.ped[p].p; PB.ped[p].fromQ = PB.ped[p].q; PB.ped[p].t = 0;
	pb_sync_fx();
	pb_save();
}
static void pb_turn(int p, int k, float d, Haptic *hap) {
	if (p == FX_PEDALS) {
		float v = clampf(dk_level_get(k) + d, 0, 1);
		if (v != dk_level_get(k)) { dk_level_set(k, v); buzz(hap, 0.15f, 0.01f); }
		return;
	}
	float v = clampf(PB.ped[p].knob[k] + d, 0, 1);
	if (v == PB.ped[p].knob[k]) return;
	PB.ped[p].knob[k] = v;
	fx_set(p, k, v);
	buzz(hap, 0.15f, 0.01f);
}
// each frame, a hand that isn't carrying anything else: knobs, the stick, footswitches
static void pb_hand(int h, bool sq, bool sqUp, float dt, Haptic *hap, V3 tipW) {
	const HandIn *H = &W.hands[h];
	bool trig = H->trigger > 0.55f, trigEdge = trig && !PB.trigWas[h], trigUp = !trig && PB.trigWas[h];
	PB.trigWas[h] = trig;
	bool lz = W.laserKind[h] == LZ_PEDAL;
	if (trigEdge && lz) { if (pb_laser_act(h, W.laserIdx[h], hap) && W.laserIdx[h] < 100) PB.byTrig[h] = true; }
	bool holdingKnob = PB.byTrig[h] ? trig : sq;
	if (PB.knobH[h] >= 0 && ((PB.byTrig[h] && trigUp) || (!PB.byTrig[h] && sqUp))) { PB.knobH[h] = -1; PB.byTrig[h] = false; pb_save(); }
	int hv = PB.knobH[h] >= 0 ? PB.knobH[h] : pb_knob_near(finger(H), W.empty[h] ? v3(0, -99, 0) : tipW);
	if (hv < 0 && lz && W.laserIdx[h] < 100) hv = W.laserIdx[h];
	PB.hoverP[h] = hv;
	if (PB.knobH[h] >= 0 && holdingKnob) {   // twist the wrist
		V3 fwd = qrot(H->gripRot, v3(0, 0, -1)), up = qrot(H->gripRot, v3(0, 1, 0));
		float a = atan2f(vdot(vcross(PB.prevUp[h], up), fwd), vdot(PB.prevUp[h], up));
		PB.prevUp[h] = up;
		PB.twist[h] += DIAL_SIGN*a;
		const float det = (float)M_PI / 16;
		while (PB.twist[h] >= det) { PB.twist[h] -= det; pb_turn(hv / 8, hv % 8, 0.03f, hap); }
		while (PB.twist[h] <= -det) { PB.twist[h] += det; pb_turn(hv / 8, hv % 8, -0.03f, hap); }
	}
	if (hv >= 0 && H->squeeze > 0.6f && fabsf(H->stickX) > 0.55f) {   // the stick (while you grip: else it's yours to walk and turn)
		PB.repeat[h] -= dt;
		if (PB.repeat[h] <= 0) { pb_turn(hv / 8, hv % 8, DIAL_SIGN*H->stickX > 0 ? 0.03f : -0.03f, hap); PB.repeat[h] = fabsf(H->stickX) > 0.95f ? 0.05f : 0.14f; }
	} else PB.repeat[h] = 0;
	// a footswitch struck from above with the mallet's head
	int in = -1;
	float radius=W.empty[h]?.009f:TIP_R;
	for (int p = 0; p < FX_PEDALS; p++) {
		if (PB.ped[p].carry >= 0) continue;
		V3 l = pb_local(p, tipW), lp = pb_local(p, PB.prevTip[h]);
		float top = PED_H / 2 + 0.014f;
		if (fabsf(l.x) < PB_FOOT_R + 0.018f && fabsf(l.z - PB_FOOT_Z) < PB_FOOT_R + 0.018f && l.y - radius < top && l.y + radius > top - 0.08f) {
			if (PB.foot[h] == p || lp.y - radius >= top - 0.003f) in = p;
		}
	}
	if (in >= 0 && PB.foot[h] != in) {
		PB.ped[in].on = !PB.ped[in].on;
		fx_on(in, PB.ped[in].on);
		buzz(hap, 0.55f, 0.03f);
		pb_save();
	}
	PB.foot[h] = in;
	loop_touch(h,tipW,hap);
	dk_hand(h, tipW, PB.prevTip[h], hap);
	PB.prevTip[h] = tipW;
}
static void pb_carry_update(int h) {
	const HandIn *H = &W.hands[h];
	int p = PB.carry[h];
	PB.ped[p].p = vadd(H->gripPos, qrot(H->gripRot, PB.ped[p].from));
	PB.ped[p].q = qmul(H->gripRot, PB.ped[p].fromQ);
}
static void pb_hand_lost(int h) {
	if (PB.carry[h] >= 0) pb_put_down(h);
	if (PB.knobH[h] >= 0) pb_save();
	PB.knobH[h] = PB.hoverP[h] = PB.foot[h] = -1;
}
static void pb_update(float dt) {
	dk_update(dt);loop_face(dt);
	for (int p = 0; p < FX_PEDALS; p++) {
		Pedal *e = &PB.ped[p];
		if (e->carry >= 0 || e->t >= 1) { if (e->carry < 0) pb_slot_pose(e->slot, &e->p, &e->q); continue; }
		e->t = fminf(1, e->t + dt / 0.28f);
		float s = e->t * e->t * (3 - 2 * e->t);
		V3 sp; Q4 sq; pb_slot_pose(e->slot, &sp, &sq);
		e->p = vadd(vlerp(e->from, sp, s), qrot(PB.yq, v3(0, sinf(s * (float)M_PI) * 0.06f, 0)));
		e->q = qslerp(e->fromQ, sq, s);
	}
}


// ---------------------------------------------------------------- the tape deck (tape.c), at the board's left end
// The pedals' sound runs into it and out to the amp. Strike (or squeeze at) its buttons: ARM picks the tracks to record
// on; REC records (nothing armed: the first empty track), PLAY, STOP (twice: back to the start), REW; SAVE writes WAVs.
// Each track's knob sets its level.
#define DK_BTN_R 0.016f
#define DKFACE_W 512
#define DKFACE_H 348
static struct {
	float level[TAPE_TRACKS], reel, flash[DK_BTNS], redraw, msgT;
	int btn[2];   // per hand: the button it's pressing
	unsigned tex;
} DK;
static uint32_t dkPx[DKFACE_W * DKFACE_H];
static const char *DK_NAMES[DK_ARM0] = { "REW", "STOP", "PLAY", "REC", "SAVE" };

static V3 dk_center(void) { return vadd(PB.topC, qrot(PB.tq, v3(-(PB_W / 2 + 0.05f + DK_W / 2), DK_H / 2, 0))); }
static V3 dk_world(V3 l) { return vadd(dk_center(), qrot(PB.tq, l)); }
static V3 dk_local(V3 w) { return qrot(qconj(PB.tq), vsub(w, dk_center())); }
static float dk_track_x(int t) { return -0.165f + t * 0.11f; }
static V3 dk_btn_local(int b) {
	if (b < DK_ARM0) return v3(-0.18f + b * 0.09f, DK_H / 2, 0.125f);
	return v3(dk_track_x(b - DK_ARM0), DK_H / 2, 0.068f);
}
static V3 dk_knob_local(int t) { return v3(dk_track_x(t), DK_H / 2, 0.012f); }
static int dk_u(float x) { return (int)((x / DK_W + 0.5f) * DKFACE_W); }
static int dk_v(float z) { return (int)((z / DK_D + 0.5f) * DKFACE_H); }

static void dk_press(int b, Haptic *hap) {
	DK.flash[b] = 0.25f;
	if (b == DK_REW) tape_cmd(TAPE_CMD_REW);
	else if (b == DK_STOP) tape_cmd(TAPE_CMD_STOP);
	else if (b == DK_PLAY) tape_cmd(TAPE_CMD_PLAY);
	else if (b == DK_REC) tape_cmd(TAPE_CMD_REC);
	else if (b == DK_SAVE) { DK.msgT = 8; int n = tape_save(); LOGI("tape: save -> %d files (%s)", n, tape_folder()); }
	else { int t = b - DK_ARM0; tape_arm(t, !tape_armed(t)); }
	buzz(hap, 0.5f, 0.03f);
	DK.redraw = 0;
}
// the deck's face: its name, the counter, each track's meter, the controls' names
static void dk_face(void) {
	Canvas c = { dkPx, DKFACE_W, DKFACE_H };
	cv_clear(&c, rgb(0x2a2520));
	cv_frame(&c, 4, 4, DKFACE_W - 8, DKFACE_H - 8, rgb(0x6b5f52));
	// the counter, between the reels
	int lx = dk_u(-0.052f), lw = dk_u(0.052f) - lx, ly = dk_v(-0.155f), lh = dk_v(-0.045f) - ly;
	cv_rect(&c, lx, ly, lw, lh, rgb(0x0b1410));
	int st = tape_state();
	float p = tape_pos();
	char s[48];
	snprintf(s, sizeof s, "%02d:%02d", (int)p / 60, (int)p % 60);
	cv_text(&c, s, lx + lw / 2, ly + 8, 2, rgb(st == TAPE_REC ? 0xff5040 : 0x7dffb0), 1);
	cv_text(&c, st == TAPE_REC ? "REC" : st == TAPE_PLAY ? "PLAY" : "STOP", lx + lw / 2, ly + 44, 1, rgb(st == TAPE_REC ? 0xff5040 : 0x7dffb0), 1);
	float len = tape_len();
	snprintf(s, sizeof s, "OF %02d:%02d", (int)len / 60, (int)len % 60);
	cv_text(&c, s, lx + lw / 2, ly + 62, 1, rgb(0x4f9a70), 1);
	const char *msg = tape_status();   // (what the last save did, in place of its name for a while)
	cv_text(&c, *msg && DK.msgT > 0 ? msg : "FOUR-TRACK", DKFACE_W / 2, dk_v(-0.165f) - 2, 1, rgb(*msg && DK.msgT > 0 ? 0xffc040 : 0xe9dfc6), 1);
	// each track: its number, a meter (and how much is on it), the knob's caption, ARM
	for (int t = 0; t < TAPE_TRACKS; t++) {
		int u = dk_u(dk_track_x(t)), mv = dk_v(-0.030f), mw = 70;
		cv_rect(&c, u - mw / 2, mv, mw, 8, rgb(0x14110e));
		float m = fminf(1, tape_meter(t) * 1.4f);
		cv_rect(&c, u - mw / 2, mv, (int)(mw * m), 8, rgb(m > 0.9f ? 0xff5040 : m > 0.6f ? 0xffc040 : 0x60d080));
		float tl = tape_track_len(t) / TAPE_SECONDS;
		cv_rect(&c, u - mw / 2, mv + 10, (int)(mw * fminf(1, tl)), 3, rgb(0x8a7a66));
		snprintf(s, sizeof s, "%d", t + 1);
		cv_text(&c, s, u, dk_v(-0.020f) + 2, 1, rgb(0xe9dfc6), 1);
		cv_text(&c, "ARM", u, dk_v(0.090f), 1, rgb(0xc9bba4), 1);
	}
	for (int b = 0; b < DK_ARM0; b++) cv_text(&c, DK_NAMES[b], dk_u(dk_btn_local(b).x), dk_v(0.148f), 1, rgb(b == DK_REC ? 0xff7060 : 0xe9dfc6), 1);
	if (!DK.tex) DK.tex = gfx_tex_create(DKFACE_W, DKFACE_H, dkPx, true);
	else gfx_tex_update(DK.tex, DKFACE_W, DKFACE_H, dkPx);
}
static void dk_update(float dt) {
	int st = tape_state();
	if (st != TAPE_STOP) DK.reel += dt * 3.2f;
	for (int b = 0; b < DK_BTNS; b++) DK.flash[b] = fmaxf(0, DK.flash[b] - dt);
	DK.redraw -= dt;
	DK.msgT -= dt;
	if (DK.redraw <= 0) { dk_face(); DK.redraw = 0.1f; }
}
// a mallet's head striking a button from above (or let go of it)
static void dk_hand(int h, V3 tipW, V3 prevW, Haptic *hap) {
	int in = -1;
	if (!W.empty[h]) {
		V3 l = dk_local(tipW), lp = dk_local(prevW);
		float top = DK_H / 2 + 0.012f;
		for (int b = 0; b < DK_BTNS; b++) {
			V3 bl = dk_btn_local(b);
			if (fabsf(l.x - bl.x) < DK_BTN_R + 0.014f && fabsf(l.z - bl.z) < DK_BTN_R + 0.014f && l.y - TIP_R < top && l.y + TIP_R > top - 0.06f)
				if (DK.btn[h] == b || lp.y - TIP_R >= top - 0.003f) in = b;
		}
	}
	if (in >= 0 && DK.btn[h] != in) dk_press(in, hap);
	DK.btn[h] = in;
}
static int dk_btn_near(V3 gripW) {
	int best = -1; float bd = 0.035f;
	for (int b = 0; b < DK_BTNS; b++) {
		float d = vlen(vsub(gripW, dk_world(vadd(dk_btn_local(b), v3(0, 0.01f, 0)))));
		if (d < bd) { bd = d; best = b; }
	}
	return best;
}
static void dk_init(void) {
	for (int t = 0; t < TAPE_TRACKS; t++) DK.level[t] = 0.8f;
	DK.btn[0] = DK.btn[1] = -1;
	agent_init();
	tape_init(WORLD_RATE, W.dataDir);
	dk_face();
}
static void draw_deck(void) {
	Q4 q = PB.tq;
	V3 c = dk_center();
	gfx_draw(MESH_BOX, mtrs(vadd(PB.pos, qrot(PB.yq, v3(-(PB_W / 2 + 0.05f + DK_W / 2), (PB_TOPY - 0.05f) / 2, 0))), PB.yq, v3(DK_W - 0.04f, PB_TOPY - 0.05f, PB_D * 0.82f)), hexcol(0x1c1d20, 1), 0, NULL, 0);
	gfx_draw(MESH_BOX, mtrs(vadd(PB.topC, qrot(q, v3(-(PB_W / 2 + 0.05f + DK_W / 2), -0.016f, 0))), q, v3(DK_W + 0.10f, 0.032f, PB_D)), hexcol(0x2b2a2e, 1), 0, NULL, 0);
	gfx_draw(MESH_BOX, mtrs(c, q, v3(DK_W, DK_H, DK_D)), hexcol(0x3a332c, 1), 0, NULL, 0);
	gfx_draw(MESH_QUAD, mtrs(dk_world(v3(0, DK_H / 2 + 0.0008f, 0)), qmul(q, qaxis(v3(1, 0, 0), -(float)M_PI / 2)), v3(DK_W, DK_D, 1)), col(1, 1, 1, 1), DK.tex, NULL, 0.15f);
	// the reels: the tape wound from the left one onto the right as it runs
	float frac = clampf(tape_pos() / TAPE_SECONDS, 0, 1);
	for (int r = 0; r < 2; r++) {
		V3 rc = v3(r ? 0.12f : -0.12f, DK_H / 2, -0.095f);
		float pack = 0.026f + 0.034f * (r ? frac : 1 - frac);
		gfx_draw(MESH_CYL, mtrs(dk_world(vadd(rc, v3(0, 0.006f, 0))), q, v3(pack * 2, 0.008f, pack * 2)), hexcol(0x4a3426, 1), 0, NULL, 0);
		gfx_draw(MESH_CYL, mtrs(dk_world(vadd(rc, v3(0, 0.0115f, 0))), q, v3(0.13f, 0.002f, 0.13f)), col(0.75f, 0.78f, 0.80f, 0.55f), 0, NULL, 0.05f);
		Q4 sq = qmul(q, qaxis(v3(0, 1, 0), -DK.reel * (r ? 1.0f : 0.8f)));
		for (int k = 0; k < 3; k++) {
			Q4 kq = qmul(sq, qaxis(v3(0, 1, 0), k * 2.0943951f));
			gfx_draw(MESH_BOX, mtrs(vadd(dk_world(vadd(rc, v3(0, 0.0135f, 0))), qrot(kq, v3(0, 0, -0.03f))), kq, v3(0.008f, 0.003f, 0.06f)), hexcol(0xc8ccd0, 1), 0, NULL, 0.05f);
		}
		gfx_draw(MESH_CYL, mtrs(dk_world(vadd(rc, v3(0, 0.014f, 0))), q, v3(0.024f, 0.006f, 0.024f)), hexcol(0xe9dfc6, 1), 0, NULL, 0.05f);
	}
	// the buttons (lit: armed, or the transport doing that)
	int st = tape_state();
	for (int b = 0; b < DK_BTNS; b++) {
		V3 bl = dk_btn_local(b);
		bool pressed = DK.btn[0] == b || DK.btn[1] == b;
		bool lit = (b >= DK_ARM0 && tape_armed(b - DK_ARM0)) || (b == DK_PLAY && st == TAPE_PLAY) || (b == DK_REC && st == TAPE_REC) || (b == DK_STOP && st == TAPE_STOP) || DK.flash[b] > 0;
		uint32_t base = b == DK_REC || b >= DK_ARM0 ? 0x8a2a22 : b == DK_SAVE ? 0x9a7420 : 0x8d8f93;
		uint32_t on = b == DK_REC || b >= DK_ARM0 ? 0xff4434 : b == DK_SAVE ? 0xffc040 : 0x9dffc0;
		gfx_draw(MESH_CYL, mtrs(dk_world(vadd(bl, v3(0, pressed ? 0.003f : 0.006f, 0))), q, v3(DK_BTN_R * 2, 0.012f, DK_BTN_R * 2)), hexcol(lit ? on : base, 1), 0, NULL, lit ? 0.8f : 0.05f);
	}
	// the level knobs
	for (int t = 0; t < TAPE_TRACKS; t++) {
		V3 l = dk_knob_local(t);
		bool kn = PB.hoverP[0] == FX_PEDALS * 8 + t || PB.hoverP[1] == FX_PEDALS * 8 + t;
		gfx_draw(MESH_CYL, mtrs(dk_world(vadd(l, v3(0, 0.011f, 0))), q, v3(PB_KNOB_R * 2, 0.022f, PB_KNOB_R * 2)), kn ? hexcol(0xf4ecd8, 1) : hexcol(0x18181a, 1), 0, NULL, kn ? 0.3f : 0);
		Q4 kq = qmul(q, qaxis(v3(0, 1, 0), -(DK.level[t] - 0.5f) * 1.5f * (float)M_PI));
		V3 tick = vadd(dk_world(vadd(l, v3(0, 0.0225f, 0))), qrot(kq, v3(0, 0, -PB_KNOB_R * 0.55f)));
		gfx_draw(MESH_BOX, mtrs(tick, kq, v3(0.004f, 0.002f, PB_KNOB_R * 0.9f)), kn ? hexcol(0x18181a, 1) : hexcol(0xf4ecd8, 1), 0, NULL, 0.4f);
	}
	for (int j = 0; j < 2; j++) gfx_draw(MESH_BOX, mtrs(dk_world(v3(j ? -DK_W / 2 + 0.06f : DK_W / 2 - 0.06f, 0, -DK_D / 2 - 0.012f)), q, v3(0.016f, 0.016f, 0.026f)), hexcol(0x9a9da2, 1), 0, NULL, 0);
}
static float dk_level_get(int t) { return DK.level[t]; }
static void dk_level_set(int t, float v) { DK.level[t] = v; tape_level(t, v); }
void world_debug_tape(int b) { Haptic h = { 0 }; if (b >= 0 && b < DK_BTNS) dk_press(b, &h); }
static V3 dk_jack(bool out) { return dk_world(v3(out ? -DK_W / 2 + 0.06f : DK_W / 2 - 0.06f, 0, -DK_D / 2 - 0.012f)); }

// ---- drawing
static void pb_seg(V3 a, V3 b, float r, Col c) {   // a cylinder from a to b
	V3 d = vsub(b, a); float len = vlen(d);
	if (len < 1e-4f) return;
	d = vmul(d, 1 / len);
	V3 ax = v3(d.z, 0, -d.x); float s = vlen(ax);
	Q4 q = s < 1e-5f ? (d.y > 0 ? qident() : qaxis(v3(1, 0, 0), (float)M_PI)) : qaxis(vmul(ax, 1 / s), acosf(clampf(d.y, -1, 1)));
	gfx_draw(MESH_CYL, mtrs(vmul(vadd(a, b), 0.5f), q, v3(r * 2, len, r * 2)), c, 0, NULL, 0);
}
static void pb_cord(V3 p0, V3 p1, V3 p2, V3 p3, int segs, Col c) {   // a cubic curve, lying on the floor where it reaches it
	V3 prev = p0;
	for (int i = 1; i <= segs; i++) {
		float t = (float)i / segs, u = 1 - t;
		V3 q = vadd(vadd(vmul(p0, u * u * u), vmul(p1, 3 * u * u * t)), vadd(vmul(p2, 3 * u * t * t), vmul(p3, t * t * t)));
		if (q.y < 0.008f) q.y = 0.008f;
		pb_seg(prev, q, 0.0055f, c);
		prev = q;
	}
}

// a cord as a run of points: off a jack and down to the floor, along the floor (smoothed), in coils, up to a jack
#define CORD_MAXP 400
#define CORD_Y 0.0065f
static V3 cordP[CORD_MAXP]; static int cordN;
static void cord_begin(void) { cordN = 0; }
static void cord_add(V3 p) { if (cordN < CORD_MAXP) cordP[cordN++] = p; }
static void cord_draw(Col c) { for (int i = 1; i < cordN; i++) pb_seg(cordP[i - 1], cordP[i], 0.0055f, c); }
static V3 cord_floor_at(V3 jack, V3 back) {   // where a cord off this jack's back reaches the floor
	V3 f = v3(back.x, 0, back.z); float l = sqrtf(f.x * f.x + f.z * f.z);
	f = l > 1e-4f ? vmul(f, 0.30f / l) : v3(0, 0, 0);
	return v3(jack.x + f.x, CORD_Y, jack.z + f.z);
}
// straight back out of the jack (clearing whatever it's on), then curving down to the floor; up: the same, floor first
static V3 cord_drape(V3 jack, V3 back, bool up) {
	V3 f = cord_floor_at(jack, back);
	V3 p1 = vadd(jack, vmul(back, 0.16f)), p2 = vadd(f, v3(0, fminf(0.30f, (jack.y - f.y) * 0.6f), 0));
	for (int i = 0; i <= 14; i++) {
		float t = (float)(up ? 14 - i : i) / 14, u = 1 - t;
		cord_add(vadd(vadd(vmul(jack, u * u * u), vmul(p1, 3 * u * u * t)), vadd(vmul(p2, 3 * u * t * t), vmul(f, t * t * t))));
	}
	return f;
}
// along the floor through the waypoints (corners rounded off) to end, a little slack in it
static void cord_floor(const V3 *w, int n, V3 end) {
	V3 a[64], b[64]; int na = 0;
	for (int i = 0; i < n && na < 63; i++) a[na++] = w[i];
	a[na++] = end;
	for (int it = 0; it < 3; it++) {   // (Chaikin: each corner cut in quarters)
		int nb = 0;
		b[nb++] = a[0];
		for (int i = 0; i + 1 < na && nb < 62; i++) {
			b[nb++] = vadd(vmul(a[i], 0.75f), vmul(a[i + 1], 0.25f));
			b[nb++] = vadd(vmul(a[i], 0.25f), vmul(a[i + 1], 0.75f));
		}
		b[nb++] = a[na - 1];
		memcpy(a, b, nb * sizeof(V3)); na = nb;
	}
	float run = 0;
	for (int i = 1; i < na; i++) {   // (finer steps, swaying gently from side to side)
		V3 d = vsub(a[i], a[i - 1]); float len = sqrtf(d.x * d.x + d.z * d.z);
		int k = len > 0.06f ? (int)(len / 0.06f) : 1;
		for (int j = 1; j <= k; j++) {
			V3 q = vadd(a[i - 1], vmul(d, (float)j / k));
			run += len / k;
			float sway = len > 1e-4f ? 0.025f * sinf(run * 4.1f) * fminf(1, run * 3) : 0;
			q.x += -d.z / fmaxf(len, 1e-4f) * sway; q.z += d.x / fmaxf(len, 1e-4f) * sway; q.y = CORD_Y;
			cord_add(q);
		}
	}
}
// a few loose loops lying on the floor round c, then off toward next
static void cord_coil(V3 c, V3 next) {
	V3 from = cordN ? cordP[cordN - 1] : next;
	float a0 = atan2f(from.z - c.z, from.x - c.x), turns = 2.3f;
	for (int i = 0; i <= 56; i++) {
		float t = (float)i / 56, a = a0 + t * turns * 6.2831853f, r = 0.11f + 0.025f * sinf(t * 9.0f) + 0.01f * t;
		cord_add(v3(c.x + r * cosf(a), CORD_Y + 0.011f * sinf(t * (float)M_PI) * turns, c.z + r * sinf(a)));
	}
	cord_add(vadd(vmul(c, 0.5f), vmul(next, 0.5f)));
}
// Five captive leads, ordered like the audio sends in mi_split.
static bool direct[5];
static int patchHand[2]={-1,-1};
static V3 patch_point(int k,float z){
	return vadd(PB.pos,qrot(PB.yq,v3((k-2.f)*.111f,.30f,z)));
}
static V3 patch_tip(int k){return patch_point(k,direct[k]?.319f:.267f);}
// Both the colored barrel and its label remain targetable when unplugged.
static int patch_ray(V3 o,V3 d,float *best){
 int hit=-1;
 for(int k=0;k<5;k++){
  float barrel=ray_box(o,d,patch_point(k,.268f),PB.yq,v3(.048f,.040f,.066f));
  V3 label=vadd(patch_point(k,.212f),v3(0,.056f,0));
  float plate=ray_box(o,d,label,PB.yq,v3(.052f,.023f,.014f));
  float t=barrel>.025f&&(plate<=.025f||barrel<plate)?barrel:plate;
  if(t>.025f&&t<*best){*best=t;hit=k;}
 }
 return hit;
}
static void patch_action(int h,int k,Haptic *hap){
 if(k<0||k>=5||patchHand[h]>=0||patchHand[1-h]==k)return;
 patchHand[h]=k;direct[k]=!direct[k];
 if(k!=4)mi_route(k,!direct[k]);
 buzz(hap,.42f,.027f);
}
static Col patch_color(int k){
	static const unsigned colors[]={0xf2b351,0x57cbb3,0x99aafa,0xe97a60,0xd494fb};
	return hexcol(colors[k],1);
}
static V3 pb_jack(int p, bool out) { return pb_world(p, v3(out ? 0.045f : -0.045f, 0.004f, -PED_D / 2 - 0.012f)); }
static void draw_pedalboard(void) {
	draw_looper();
	Col frame = hexcol(0x1c1d20, 1), felt = hexcol(0x2b2a2e, 1);
	// the stand and the board
	gfx_draw(MESH_BOX, mtrs(vadd(PB.pos, qrot(PB.yq, v3(0, (PB_TOPY - 0.05f) / 2, 0))), PB.yq, v3(PB_W - 0.06f, PB_TOPY - 0.05f, PB_D * 0.82f)), frame, 0, NULL, 0);
	gfx_draw(MESH_BOX, mtrs(vadd(PB.topC, qrot(PB.tq, v3(0, -0.016f, 0))), PB.tq, v3(PB_W, 0.032f, PB_D)), felt, 0, NULL, 0);
	gfx_draw(MESH_BOX, mtrs(vadd(PB.topC, qrot(PB.tq, v3(0, -0.012f, PB_D / 2))), PB.tq, v3(PB_W + 0.01f, 0.04f, 0.012f)), hexcol(0x8a8f96, 1), 0, NULL, 0);
	for (int s = 0; s < FX_SLOTS; s++) if (PB.slot[s] < 0 || PB.ped[PB.slot[s]].carry >= 0) {   // an empty slot: its outline
		V3 sp; Q4 sq; pb_slot_pose(s, &sp, &sq);
		V3 c = vadd(sp, qrot(sq, v3(0, -PED_H / 2 + 0.001f, 0)));
		gfx_draw(MESH_BOX, mtrs(c, sq, v3(PED_W, 0.002f, PED_D)), hexcol(0x3a393e, 1), 0, NULL, 0.05f);
	}
	// the pedals
	for (int p = 0; p < FX_PEDALS; p++) {
		Pedal *e = &PB.ped[p];
		const FxInfo *I = &FX_INFO[p];
		bool near = false;
		for (int h = 0; h < 2; h++) if (W.hands[h].valid && (PB.carry[h] == p || (PB.carry[h] < 0 && PB.knobH[h] < 0 && pb_pedal_near(finger(&W.hands[h])) == p))) near = true;
		boxq(pb_world(p,v3(0,-.026f,0)),e->q,v3(.148f,.008f,.268f),hexcol(0x191a1b,1),0);
		boxq(pb_world(p,v3(0,-.020f,0)),e->q,v3(.150f,.003f,.270f),hexcol(0x777369,1),0);
		gfx_draw(MESH_BOX, mtrs(pb_world(p,v3(0,.006f,0)), e->q, v3(PED_W, .048f, PED_D)), hexcol(I->color, 1), 0, NULL, near ? 0.25f : 0);
		float uv[4] = { (float)(p * PFACE_W) / 2048, 0, (float)((p + 1) * PFACE_W) / 2048, 1 };
		gfx_draw(MESH_QUAD, mtrs(pb_world(p, v3(0, PED_H / 2 + 0.0008f, 0)), qmul(e->q, qaxis(v3(1, 0, 0), -(float)M_PI / 2)), v3(PED_W, PED_D, 1)),
		         col(1, 1, 1, 1), PB.faceTex, uv, near ? 0.35f : 0.12f);
		for (int k = 0; k < I->nknob; k++) {
			V3 l = pb_knob_local(p, k);
			bool kn = false;
			for (int h = 0; h < 2; h++) if (PB.hoverP[h] == p * 8 + k) kn = true;
			Col kc = kn ? hexcol(0xf4ecd8, 1) : hexcol(0x18181a, 1);
			gfx_draw(MESH_CYL, mtrs(pb_world(p, vadd(l, v3(0, 0.011f, 0))), e->q, v3(PB_KNOB_R * 2, 0.022f, PB_KNOB_R * 2)), kc, 0, NULL, kn ? 0.3f : 0);
			gfx_draw(MESH_CYL,mtrs(pb_world(p,vadd(l,v3(0,.0218f,0))),e->q,v3(.027f,.0012f,.027f)),hexcol(kn?0xd4cbb9:0x343639,1),0,NULL,.12f);
			Q4 kq = qmul(e->q, qaxis(v3(0, 1, 0), -(e->knob[k] - 0.5f) * 1.5f * (float)M_PI));
			V3 tick = vadd(pb_world(p, vadd(l, v3(0, 0.0225f, 0))), qrot(kq, v3(0, 0, -PB_KNOB_R * 0.55f)));
			gfx_draw(MESH_BOX, mtrs(tick, kq, v3(0.004f, 0.002f, PB_KNOB_R * 0.9f)), kn ? hexcol(0x18181a, 1) : hexcol(0xf4ecd8, 1), 0, NULL, 0.4f);
		}
		bool pressed = false;
		for (int h = 0; h < 2; h++) if (PB.foot[h] == p) pressed = true;
		gfx_draw(MESH_CYL,mtrs(pb_world(p,v3(0,.035f,PB_FOOT_Z)),e->q,v3(.026f,.009f,.026f)),hexcol(0x706f6b,1),0,NULL,0);
		float sy=pressed?.037f:.041f;
		gfx_draw(MESH_CYL,mtrs(pb_world(p,v3(0,sy,PB_FOOT_Z)),e->q,v3(.042f,.006f,.042f)),hexcol(0xc8c5b9,1),0,NULL,.10f);
		gfx_draw(MESH_CYL,mtrs(pb_world(p,v3(0,sy+.003f,PB_FOOT_Z)),e->q,v3(.036f,.002f,.036f)),hexcol(0x93938f,1),0,NULL,.12f);
		gfx_draw(MESH_SPHERE, mtrs(pb_world(p, v3(0, PED_H / 2 + 0.002f, 0.052f)), e->q, v3(0.011f, 0.008f, 0.011f)),
		         e->on ? hexcol(0xff3b2f, 1) : hexcol(0x3a1512, 1), 0, NULL, e->on ? 1.0f : 0);
		for (int j = 0; j < 2; j++) gfx_draw(MESH_BOX, mtrs(pb_jack(p, j), e->q, v3(0.016f, 0.016f, 0.026f)), hexcol(0x9a9da2, 1), 0, NULL, 0);
	}
	// the amp
	V3 ap = pb_amp_pos();
	gfx_draw(MESH_QUAD,mtrs(vadd(ap,qrot(PB.yq,v3(0,.16f,.134f))),PB.yq,v3(.418f,.267f,1)),col(1,1,1,1),cabCloth,NULL,.1f);
	Col tolex = hexcol(0x161616, 1);
	gfx_draw(MESH_BOX, mtrs(vadd(ap, qrot(PB.yq, v3(0, 0.20f, 0))), PB.yq, v3(0.46f, 0.40f, 0.26f)), tolex, 0, NULL, 0);
	gfx_draw(MESH_BOX, mtrs(vadd(ap, qrot(PB.yq, v3(0, 0.16f, 0.131f))), PB.yq, v3(0.42f, 0.27f, 0.004f)), hexcol(0x3b3328, 1), 0, NULL, 0);
	gfx_draw(MESH_BOX, mtrs(vadd(ap, qrot(PB.yq, v3(0, 0.345f, 0.131f))), PB.yq, v3(0.42f, 0.07f, 0.006f)), hexcol(0x2a2c30, 1), 0, NULL, 0.05f);
	for (int i = 0; i < 4; i++) gfx_draw(MESH_CYL, mtrs(vadd(ap, qrot(PB.yq, v3(-0.12f + i * 0.06f, 0.345f, 0.142f))), qmul(PB.yq, qaxis(v3(1, 0, 0), (float)M_PI / 2)), v3(0.026f, 0.018f, 0.026f)), hexcol(0xd8d4c8, 1), 0, NULL, 0);
	gfx_draw(MESH_SPHERE, mtrs(vadd(ap, qrot(PB.yq, v3(0.17f, 0.345f, 0.137f))), PB.yq, v3(0.012f, 0.012f, 0.008f)), hexcol(0xff4a2a, 1), 0, NULL, 1.0f);
	gfx_draw(MESH_BOX, mtrs(vadd(ap, qrot(PB.yq, v3(0, 0.415f, 0))), PB.yq, v3(0.16f, 0.02f, 0.03f)), tolex, 0, NULL, 0);
	V3 ampIn = vadd(ap, qrot(PB.yq, v3(-0.15f, 0.30f, -0.142f))), ampBack = qrot(PB.yq, v3(0, 0, -1));   // (its input round the back)
	gfx_draw(MESH_BOX, mtrs(ampIn, PB.yq, v3(0.016f, 0.016f, 0.026f)), hexcol(0x9a9da2, 1), 0, NULL, 0);
	// the cords. The FM-1's jack is on its back: its cord drops behind the plinth, runs along the floor round the FM-1's
	// corner (clear of the rack and the dock) and round the board's end to behind it, lies there in a loose coil, and
	// rises over the board's back edge into the first pedal. Every other cord drops off the back to the floor too.
	Col cord = hexcol(0x101012, 1);
	float side = to_dev(PB.pos).x < 0 ? -1.0f : 1.0f;
	V3 fmJack = dev(v3(side * (BODY_W / 2 - 0.25f), -0.10f, -BODY_D / 2 - 0.012f)), fmBack = qrot(DQ, v3(0, 0, -1));
	gfx_draw(MESH_BOX, mtrs(fmJack, dq(qident()), v3(0.018f, 0.018f, 0.03f)), hexcol(0x9a9da2, 1), 0, NULL, 0);
	V3 back = qrot(PB.tq, v3(0, 0, -1));
	int lastP = -1;
	for (int s2 = 0; s2 < FX_SLOTS; s2++) { int p = PB.slot[s2]; if (p < 0 || PB.ped[p].carry >= 0) continue; lastP = p; }
	V3 firstIn=patch_tip(3);
	// FM-1 to front patch panel
	cord_begin();
	V3 f0 = cord_drape(fmJack, fmBack, false);
	V3 wp[8]; int nw = 0;
	wp[nw++] = f0;
	V3 rack0 = vadd(DEV, v3(side * (BODY_W / 2 + 0.62f), 0, 0));
	wp[nw++] = v3(rack0.x, 0, f0.z);                                // (out past the FM-1's back corner)
	wp[nw++] = v3(rack0.x, 0, DEV.z + 1.10f);                       // (along its side, past the rack's end)
	{   // round the board's nearer end, to behind it
		V3 l = qrot(qconj(PB.yq), vsub(wp[nw - 1], PB.pos));
		float xe = l.x < 0 ? -PB_W / 2 - 0.05f - DK_W - 0.22f : PB_W / 2 + 0.75f, zb = -PB_D / 2 - 0.40f;
		if (l.z > zb) {
			wp[nw++] = vadd(PB.pos, qrot(PB.yq, v3(xe, 0, fmaxf(l.z, zb))));
			wp[nw++] = vadd(PB.pos, qrot(PB.yq, v3(xe, 0, zb)));
		}
	}
	V3 rise = cord_floor_at(firstIn, vmul(back,-1));
	V3 coilC = vadd(rise, qrot(PB.yq, v3(0.0f, 0, -0.17f)));
	{   // (into the coil at its edge, from the side the cord comes from)
		V3 d = vsub(wp[nw - 1], coilC); float l = sqrtf(d.x * d.x + d.z * d.z);
		V3 entry = l > 1e-3f ? v3(coilC.x + d.x / l * 0.11f, CORD_Y, coilC.z + d.z / l * 0.11f) : coilC;
		cord_floor(wp, nw, entry);
	}
	cord_coil(coilC, rise);
	cord_drape(firstIn, vmul(back,-1), true);
	cord_draw(patch_color(3));
	// pedal to pedal, over the board's back edge
	int prevP = -1;
	for (int s2 = 0; s2 < FX_SLOTS; s2++) {
		int p = PB.slot[s2];
		if (p < 0 || PB.ped[p].carry >= 0) continue;
		if (prevP >= 0) {
			V3 a = pb_jack(prevP, true), b = pb_jack(p, false);
			pb_cord(a, vadd(a, vadd(vmul(back, 0.07f), v3(0, -0.012f, 0))), vadd(b, vadd(vmul(back, 0.07f), v3(0, -0.012f, 0))), b, 10, cord);
		}
		prevP = p;
	}
	// the last pedal -> the deck, and the deck -> the amp: down off the back, along the floor, up again
	V3 dIn = dk_jack(false), dOut = dk_jack(true);
	if (lastP >= 0) {
		cord_begin();
		V3 a = cord_drape(pb_jack(lastP, true), back, false), b = cord_floor_at(dIn, back);
		V3 w2[2] = { a, vadd(vmul(vadd(a, b), 0.5f), qrot(PB.yq, v3(0, 0, -0.06f))) };
		cord_floor(w2, 2, b);
		cord_drape(dIn, back, true);
		cord_draw(cord);
	}
	cord_begin();
	{
		V3 a = cord_drape(dOut, back, false), b = cord_floor_at(ampIn, ampBack);
		V3 w2[2] = { a, vadd(PB.pos, qrot(PB.yq, v3(0.10f, 0, -PB_D / 2 - 0.28f))) };
		cord_floor(w2, 2, b);
		cord_drape(ampIn, ampBack, true);
		cord_draw(cord);
	}
	draw_deck();
	// its tag
	draw_float_tag(PB.lblFloat, "PEDALBOARD", PB.lblDesc, "GRIP A PEDAL TO MOVE IT", to_dev(vadd(PB.topC, qrot(PB.tq, v3(0, 0.02f, -PB_D / 2)))), 0.30f, 0xd8a12a);
}

#include "instruments.inc"
#include "shared_props.inc"
static void room_stop_toggle(void){
    static float readyAt;
    if(W.clock<readyAt)return;
    readyAt=W.clock+.35f;
    bool quiet=!atomic_load(&roomQuiet);
    atomic_store(&roomQuiet,quiet);
    if(!quiet)return;
    rack.run=false;panel.record=false;edited=true;
    for(int i=0;i<8;i++)atomic_store(manual+i,0);
    publish_beat();
    agent_stop_all();cutStop=true;
    tape_cmd(TAPE_CMD_STOP);
    toys_home();
    W.ndrop=0;
    for(int k=0;k<FM1_KEYS;k++){
        if(W.keyBy[k]&&W.fw)W.fw->key(k,false,0);
        W.keyBy[k]=0;
    }
    for(int k=0;k<25;k++)if(IN.keyDown[k]){mi_bed_off(k);IN.keyDown[k]=0;}
    IN.frozen=false;
    web_home();
}
static bool stand_held(int h){return mixHeld[h]>=0||standMove.hand==h||panel.held[h]>=0;}

void world_render(void) {

	room_draw();
	room_contact(pcPos,pcRot,2.05f,1.25f);
	room_contact(PB.pos,PB.yq,PB_W*1.65f,PB_D*2);
	if (IN.placed) for(int i=0;i<IN_N;i++)
		room_contact(IN.pos[i],IN.q[i],i==IN_SWARM?.93f:1.86f,i==IN_LOOM?.78f:1.03f);
	draw_fm1();
	draw_monitor();
	draw_float_tags();
	draw_hub();
	draw_rack();
	draw_pedalboard();
	draw_balls();
	draw_toys();
	for (int i = 0; i < W.ncart; i++) draw_cart(&W.carts[i]);
	draw_pc();
    draw_peer();scene_draw();
	draw_hands();
	in_draw();
	draw_lasers();
	draw_tele();
	draw_palm();
	draw_tube_glass();
	draw_glass();
    if(pt.seed&&!startCard.open){glClear(GL_DEPTH_BUFFER_BIT);pt_draw();}
    if(startCard.open && startCard.anchored){glClear(GL_DEPTH_BUFFER_BIT);draw_start();}
}

// Resolve a sphere against a prop in the prop's own rotated coordinate system.
static void ball_box(Ball *b,float r,V3 center,Q4 rot,V3 size){
	V3 d=vsub(b->p,center);
	float bound=r+.5f*(size.x+size.y+size.z);
	if(vdot(d,d)>bound*bound)return;
	V3 p=qrot(qconj(rot),d),h=vmul(size,.5f);
	V3 near=v3(clampf(p.x,-h.x,h.x),clampf(p.y,-h.y,h.y),clampf(p.z,-h.z,h.z));
	V3 n=vsub(p,near);
	float l=vlen(n);
	if(l>=r)return;
	if(l<.00001f){
		float x=h.x-fabsf(p.x),y=h.y-fabsf(p.y),z=h.z-fabsf(p.z);
		n=x<y&&x<z?v3(p.x<0?-1:1,0,0):y<z?v3(0,p.y<0?-1:1,0):v3(0,0,p.z<0?-1:1);
		l=-fminf(x,fminf(y,z));
	}else n=vmul(n,1/l);
	n=qrot(rot,n);
	b->p=vadd(b->p,vmul(n,r-l));
	float vn=vdot(b->hv,n);
	if(vn>=0)return;
	V3 tangent=vsub(b->hv,vmul(n,vn));
	b->hv=vsub(vmul(tangent,.96f),vmul(n,vn<-.20f?vn*.78f*set_bounce():0));
}
static void ball_objects(Ball *b,float r){
	ball_box(b,r,dev(v3(0,-.10f,0)),DQ,v3(BODY_W,.20f,BODY_D));
	ball_box(b,r,pc_w(v3(0,.72f,.05f)),pcRot,v3(1.16f,.04f,.76f));
	ball_box(b,r,pc_w(v3(-.05f,1.055f,-.028f)),pcRot,v3(.62f,.58f,.40f));
	ball_box(b,r,pc_w(v3(.43f,.97f,-.05f)),pcRot,v3(.20f,.46f,.46f));
	ball_box(b,r,in_w(IN_BED,v3(0,.79f,-.04f)),IN.q[IN_BED],v3(1.12f,.10f,.48f));
	ball_box(b,r,in_w(IN_BED,BED_PANEL_C),qmul(IN.q[IN_BED],bed_panel_q()),v3(1.08f,.05f,.25f));
	ball_box(b,r,loop_at(v3(0,.36f,-.032f)),loop_rot(),v3(.955f,.31f,.062f));
    ball_box(b,r,loop_center(),loop_rot(),v3(.96f,.40f,.06f));
	ball_box(b,r,in_w(IN_CUT,v3(0,.862f,0)),IN.q[IN_CUT],v3(1.24f,.11f,.70f));
    ball_box(b,r,pulse_world(v3(0,-.036f,0)),pulse_rot(),v3(1.16f,.134f,.62f));
	ball_box(b,r,PB.topC,PB.tq,v3(PB_W,.035f,PB_D));
	ball_box(b,r,vadd(pb_amp_pos(),v3(0,.20f,0)),PB.yq,v3(.46f,.4f,.26f));
	for(int p=0;p<FX_PEDALS;p++)ball_box(b,r,PB.ped[p].p,PB.ped[p].q,v3(PED_W,PED_H,PED_D));
	for(int i=0;i<W.ncart;i++)if(W.carts[i].state==CART_HELD)
		ball_box(b,r,W.carts[i].pos,W.carts[i].rot,v3(CART_W,CART_H,CART_D));
}

