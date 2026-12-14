// Six performance spaces. All dimensions in metres. See room.c for the legacy baked scenes.
#include <math.h>
#include <string.h>
#include <stdlib.h>
#include "room.h"
#include "gfx.h"
#include "canvas.h"
#include "vmath.h"
#define PI_F 3.14159265f

static unsigned tFloor, tRug, tWall, tShadow;
static int curEnv = ENV_STUDIO;
static float T;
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

// Woven wool, double border and small stepped diamonds, laid out in metres.
static unsigned make_rug(void){
	static uint32_t px[384][512];
	for(int y=0;y<384;y++)for(int x=0;x<512;x++){
		int a=abs(2*x-511),b=abs(2*y-383);
		int edge=(int)fminf(511-a,383-b);
		float diamond=abs((a%96)-48)+abs((b%96)-48);
		int band=edge<6 || (edge>12&&edge<17) || (edge>37&&edge<42);
		int stitch=edge>=17&&edge<=37&&((a+b)/9)%2;
		uint32_t shade0=band?0xd9c8ab:stitch?0x908372:edge<43?0x413f40:
			diamond<7?0xc6ab8e:fabsf(diamond-48)<3?0x9a9692:diamond<48?0x656366:0x79767a;
		px[y][x]=rgb(shade(shade0,1-.15f*frnd()-.05f*(x%2)));
	}
	return tex(512,384,&px[0][0],false);
}

static unsigned sky[2];
static unsigned make_sky(int cold){
	static uint32_t px[256][16];
	for(int y=0;y<256;y++)for(int x=0;x<16;x++){
		float t=fminf(1,y/200.f);
		uint32_t top=cold?0x386489:0x424675,mid=cold?0x80b4d1:0xb07e91;
		uint32_t c=t<.65f?lerp3(top,mid,t/.65f):lerp3(mid,cold?0xe8e4cf:0xffc28e,(t-.65f)/.35f);
		px[y][x]=rgb(c);
	}
	return tex(16,256,&px[0][0],false);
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

static Q4 FACE_PZ, FACE_NZ, FACE_PX, FACE_NX, FACE_UP, FACE_DN;
static const Col WHITE = { 1, 1, 1, 1 };
static void quad(V3 c, Q4 q, float w, float h, Col col, unsigned t, const float *uv, float emit) { gfx_draw(MESH_QUAD, mtrs(c, q, v3(w, h, 1)), col, t, uv, emit); }
static void shadow(float x, float z, float w, float d, float a)
{
	gfx_draw(MESH_QUAD, mtrs(v3(x, 0.006f, z), FACE_UP, v3(w, d, 1)), col(1, 1, 1, a), tShadow, NULL, 0);
}

typedef struct {
	const char *name;
	float x,z,h; // half width, half depth, ceiling
	uint32_t wall, trim, accent, lamp, fill;
} Venue;
static const Venue rooms[] = {
	{"STUDIO",3.75f,4.1f,3.55f,0x425663,0x202932,0xbd7149,0xffdfae,0xb5dcff},
	{"POOLROOMS",6.15f,5.0f,3.8f,0xb1d4ce,0x195061,0x359a9e,0xe5ffff,0x78e9ff},
	{"LIMINAL",4.65f,7.2f,3.55f,0xd5b986,0x664b34,0xb2713c,0xffedb9,0xffd28d},
	{"LOFT 16",4.6f,4.25f,3.65f,0xb68571,0x252934,0xca6741,0xffcd92,0x83afff},
	{"INTERIOR 20",3.95f,4.1f,3.55f,0xddd3b9,0x563c2c,0x667960,0xffe6ba,0xffcb96},
	{"OLD FACTORY",6.4f,6,5.6f,0x727d81,0x26343c,0xd98b34,0xffbf72,0x91d9ff}
};
static unsigned ceramic, masonry, cement, carpet, ripple;
enum { TILE, BRICK, STONE, WEAVE, WATER };
static unsigned surface(int kind) {
	enum { N=512 };
	static uint32_t px[N*N], variation[64][64];
	for(int i=0;i<64;i++) for(int j=0;j<64;j++) variation[i][j]=rnd()%24;
	for(int y=0;y<N;y++) for(int x=0;x<N;x++) {
		int row=y/32, u=(x+(row&1)*64)%512;
		float g=.95f-.06f*frnd();
		if(kind==TILE) {
			g=1-variation[row][x/32]*.003f-.018f*frnd();
			if(x%32<1 || y%32<1) g=.63f;
			else if(x%32==1 || y%32==1) g=1;
		} else if(kind==BRICK) {
			g=.99f-.13f*frnd()-variation[row][u/128]*.008f;
			if(y%32<3 || u%128<4) g=.58f+.15f*frnd();
		} else if(kind==STONE) {
			g-=.055f*sinf(.024544f*x+1.2f*sinf(y*.049087f))+.03f*sinf(y*.098175f+x*.06136f);
			if(x<2||y<2) g=.53f;
		} else if(kind==WEAVE) {
			g-=.14f*frnd()+.05f*((x+y)&1)+.04f*(x%8<4);
		} else {
			float a=x*(2*PI_F/N), b=y*(2*PI_F/N);
			float f=sinf(7*a+2*sinf(5*b))+cosf(9*b+2*sinf(4*a))+0.5f*cosf(11*a+8*b);
			px[y*N+x]=rgb(lerp3(0x12627a,0x96ede5,.24f+.12f*f+.58f*expf(-12*f*f)));
			continue;
		}
		px[y*N+x]=rgb(shade(0xffffff,g));
	}
	return tex(N,N,px,true);
}

// Static joinery and fixtures share two draw calls per eye, regardless of slat count.
typedef struct { int solid, lit; bool ready; } Stage;
static Stage stages[ENV_COUNT];
static GfxVtx *verts;
static uint32_t *indices;
static int faces, pass;
static void panel(V3 p,V3 a,V3 b,uint32_t colour) {
	if(faces>=16384) return;
	V3 n=vnorm(vcross(a,b));
	Col c=hexcol(colour,1);
	for(int i=0;i<4;i++) {
		V3 w=vadd(p,vadd(vmul(a,i==1||i==2?1:-1),vmul(b,i>=2?1:-1)));
		float k=pass?1:.76f+.24f*fminf(1,fmaxf(0,w.y));
		verts[4*faces+i]=(GfxVtx){{w.x,w.y,w.z},{n.x,n.y,n.z},{0,0},{c.r*k,c.g*k,c.b*k,0}};
	}
	const int order[]={0,1,2,0,2,3};
	for(int i=0;i<6;i++) indices[6*faces+i]=4*faces+order[i];
	faces++;
}
static void part(float x,float y,float z,float w,float h,float d,uint32_t colour,int light){
	if(pass!=light)return;
	V3 p=v3(x,y,z), axis[]={v3(w/2,0,0),v3(0,h/2,0),v3(0,0,d/2)};
	for(int i=0;i<3;i++){
		V3 a=axis[(i+1)%3],b=axis[(i+2)%3];
		panel(vadd(p,axis[i]),a,b,colour);
		panel(vsub(p,axis[i]),b,a,colour);
	}
}
#define block(x,y,z,w,h,d,c) part(x,y,z,w,h,d,c,0)
#define light(x,y,z,w,h,d,c) part(x,y,z,w,h,d,c,1)
// Rear-wall installations. Positive Z faces away from the keyboard.
static void rear(int e,const Venue *r){
	float z=r->z;
	uint32_t dark=r->trim;
	if(e==ENV_STUDIO){
		// Cut brass waveform over black felt, with a warm picture light.
		block(.64f,1.76f,z-.055f,3.44f,1.14f,.11f,0x795439);
		block(.64f,1.76f,z-.12f,3.37f,1.07f,.03f,0x151f2a);
		for(int i=-48;i<=48;i++){
			float t=i/48.f;
			float a=.04f+.76f*(1-t*t)*fabsf(sinf(t*11+1.5f)*cosf(t*20));
			block(.64f+t*1.58f,1.76f,z-.151f,.019f,a,.032f,i%12?0xd49864:0xffdda1);
		}
		block(.64f,2.47f,z-.123f,1.3f,.05f,.246f,dark);
		light(.64f,2.438f,z-.205f,1.25f,.018f,.044f,r->lamp);
	}
	if(e==ENV_POOLROOMS){
		// A hand-set mosaic of three overlapping wave crests.
		for(int x=-19;x<=19;x++) for(int j=0;j<16;j++){
			float v=j+1.7f*sinf(x*.22f)+.6f*cosf(x*.39f);
			uint32_t c=v<3?0x17566a:v<5?0x23878f:v<7?0x54baba:v<8?0xd6ffef:0x9ed8cf;
			if((x-8)*(x-8)+(j-10)*(j-10)<17 && v>8)c=0xffb85e;
			block(.56f+x*.1f,1.13f+j*.1f,z-.014f,.096f,.096f,.028f,shade(c,.9f+.1f*frnd()));
		}
		for(int s=-1;s<=1;s+=2) for(int j=-3;j<=3;j++){
			block(s*(r->x-.046f),1.28f,j*.82f,.09f,2.36f,.78f,dark);
			block(s*(r->x-.10f),1.28f,j*.82f,.04f,2.29f,.73f,j%2?0x5f9d9c:0x7eb4af);
			for(int i=0;i<4;i++)block(s*(r->x-.13f),2.03f+.045f*i,j*.82f,.023f,.017f,.38f,dark);
			block(s*(r->x-.14f),1.19f,j*.82f+.25f,.04f,.16f,.055f,0xc1cfce);
		}
	}
	if(e==ENV_LIMINAL){
		// Closed reception counter and a long strip of amber privacy glass.
		block(.44f,1.54f,z-.06f,5.12f,1.58f,.12f,dark);
		for(int i=-2;i<=2;i++){
			block(.44f+i,1.62f,z-.137f,.94f,1.27f,.04f,0x453b35);
			for(int j=0;j<22;j++) block(.44f+i,2.19f-.047f*j,z-.17f,.94f,.036f,.048f,0xb0a188);
		}
		block(.44f,.52f,z-.25f,5.04f,1.04f,.5f,0x83603a);
		block(.44f,1.055f,z-.33f,5.14f,.065f,.66f,0xe1c594);
		light(.44f,2.51f,z-.07f,1.44f,.065f,.14f,r->lamp);
	}
	if(e==ENV_LOFT){
		// A triptych of relief prints and a long walnut sideboard.
		for(int i=-1;i<=1;i++){
			float x=.58f+i*1.43f;
			block(x,1.91f,z-.06f,1.24f,1.69f,.12f,dark);
			block(x,1.91f,z-.13f,1.17f,1.62f,.024f,0xf6e4bf);
			for(int j=-22;j<=22;j++){
				float t=j/22.f,h=.37f+.16f*sinf(t*3.14f+i*2)+.12f*t;
				block(x+.022f*j,1.25f+h/2,z-.151f,.0221f,h,.02f,i==0?0xbb5136:0x304757);
				float a=.45f*sqrtf(fmaxf(0,1-t*t));
				if(a>.01f)block(x+t*.235f,2.21f,z-.166f,.011f,a,.023f,i==0?0x304757:0xbb5136);
			}
		}
		block(.58f,.43f,z-.29f,4.06f,.61f,.52f,0x75422a);
		for(int j=-2;j<=2;j++){
			block(.58f+j*.8f,.43f,z-.56f,.78f,.57f,.035f,0xa16743);
			block(.58f+j*.8f,.58f,z-.59f,.18f,.02f,.05f,dark);
			block(.58f+j*.8f,.07f,z-.46f,.07f,.14f,.07f,dark);
		}
	}
	if(e==ENV_FACTORY){
		block(.48f,1.87f,z-.18f,4.98f,3.74f,.37f,dark);
		for(int j=0;j<33;j++)block(.48f,.055f+j*.108f,z-.392f,4.52f,.096f,.064f,0x607177);
		block(.48f,3.76f,z-.28f,5.16f,.32f,.56f,r->accent);
		for(int s=-1;s<=1;s+=2){
			block(.48f+s*2.41f,1.82f,z-.42f,.14f,3.64f,.09f,r->accent);
			for(int j=0;j<5;j++)block(.48f+s*2.41f,.12f+j*.24f,z-.47f,.14f,.11f,.02f,dark);
			light(.48f+s*1.46f,3.55f,z-.49f,1.08f,.068f,.09f,r->lamp);
		}
		for(int j=-2;j<=2;j++){
			block(.48f+j*.81f,1.65f,z-.44f,.74f,.43f,.048f,dark);
			light(.48f+j*.81f,1.65f,z-.47f,.68f,.37f,.018f,0x7c9fac);
		}
	}
}
static void joinery(int e){
	const Venue *r=rooms+e;
	float X=r->x,Z=r->z,H=r->h;
	uint32_t trim=r->trim, accent=r->accent, oak=0xa57048;
	rear(e,r);
	for(int s=-1;s<=1;s+=2){
		block(s*(X-.017f),.055f,0,.034f,.11f,2*Z,trim);
		block(0,.055f,s*(Z-.017f),2*X,.11f,.034f,trim);
		block(s*(X-.04f),H-.07f,0,.08f,.14f,2*Z,trim);
		block(0,H-.07f,s*(Z-.04f),2*X,.14f,.08f,trim);
	}
	// Flush door and lever. The same 910 mm leaf gives a scale reference in every room.
	float dx=e==ENV_POOLROOMS?-2.13f:e==ENV_FACTORY?-3.44f:-X+1.1f;
	block(dx,1.06f,Z-.045f,1.04f,2.12f,.09f,trim);
	block(dx,1.025f,Z-.096f,.91f,2.05f,.02f,e==ENV_FACTORY?0x47616b:oak);
	block(dx+.33f,1.01f,Z-.125f,.065f,.21f,.045f,trim);
	block(dx+.28f,1.04f,Z-.17f,.15f,.024f,.06f,0xc5bab0);
	block(dx,1.56f,Z-.114f,.34f,.55f,.018f,trim);
	light(dx,1.56f,Z-.13f,.29f,.5f,.018f,shade(r->lamp,.63f));
	// Slatted bench with recessed frame and two separate upholstered pads.
	float bx=X-.42f;
	if(e!=ENV_LIMINAL){
	for(int s=-1;s<=1;s+=2){
		for(int i=-1;i<=1;i+=2) block(bx+i*.17f,.19f,s*.72f,.046f,.38f,.046f,trim);
		block(bx,.36f,s*.72f,.45f,.06f,.055f,trim);
		if(e!=ENV_POOLROOMS && e!=ENV_FACTORY) {
			block(bx,.43f,s*.451f,.46f,.07f,.884f,accent);
			block(bx+.208f,.64f,s*.451f,.07f,.36f,.88f,accent);
		}
	}
	for(int i=0;i<6;i++) block(bx+(i-2.5f)*.082f,.395f,0,.076f,.036f,1.84f,oak);
	}
	// A pair of nearfield monitor cabinets flanks the giant display.
	for(int s=-1;s<=1;s+=2){
		float x=s*1.24f;
		block(x,.025f,-2.22f,.42f,.05f,.37f,trim);
		block(x,.70f,-2.22f,.072f,1.36f,.072f,trim);
		block(x,1.37f,-2.22f,.32f,.032f,.31f,trim);
		block(x,1.61f,-2.22f,.30f,.45f,.296f,0x171c22);
		block(x,1.61f,-2.069f,.278f,.43f,.012f,0x30353a);
		light(x+.103f,1.427f,-2.06f,.014f,.008f,.008f,0x7ee9c7);
	}
	if(e==ENV_STUDIO){
		// Alternating depths form a timber diffuser around the centre absorbers.
		for(int s=-1;s<=1;s+=2){
			block(s*2.25f,1.57f,-Z+.04f,2.49f,2.32f,.08f,trim);
			for(int j=0;j<31;j++){
				float depth=.04f+.012f*((j*j)%11);
				block(s*(1.05f+j*.080f),1.57f,-Z+.08f+depth/2,.048f,2.28f,depth,
				      lerp3(0x805033,0xc98d59,frnd()));
			}
			for(int j=-2;j<=2;j++){
				block(s*(X-.07f),1.67f,j*1.04f,.14f,1.34f,.88f,trim);
				block(s*(X-.15f),1.67f,j*1.04f,.035f,1.28f,.82f,j==0?accent:0x293c49);
			}
			light(s*1.0f,1.56f,-Z+.19f,.023f,2.3f,.028f,r->lamp);
			block(s*.94f,H-.16f,-.5f,1.52f,.12f,3.55f,trim);
			light(s*.94f,H-.225f,-.5f,.055f,.016f,3.23f,r->lamp);
		}
		// Record storage on the rear wall.
		block(.64f,.434f,Z-.24f,3.5f,.868f,.42f,oak);
		for(int i=0;i<8;i++) for(int j=0;j<2;j++){
			float x=-.85f+i*.425f,y=.228f+j*.408f;
			block(x,y,Z-.455f,.394f,.374f,.026f,0x17191e);
			for(int k=0;k<13;k++) block(x-.177f+k*.025f,y-.014f,Z-.475f,.021f,.32f,.043f,
			    lerp3(0x30485c,k%3?0xd2ad81:0xc74629,frnd()));
		}
	}
	if(e==ENV_POOLROOMS){
		// Twin water channels beyond a dry central deck, with a colonnade on the coping.
		for(int s=-1;s<=1;s+=2){
			for(int j=0;j<2;j++) block(s*(3.56f+j*1.33f),.055f,0,.16f,.11f,2*Z,0xe1e4d8);
			for(int j=-2;j<=2;j++){
				float z=j*2.05f;
				block(s*3.56f,H/2,z,.32f,H,.36f,0xd4e4dd);
				block(s*3.56f,.22f,z,.35f,.44f,.39f,trim);
				block(s*3.56f,H-.32f,z,.48f,.64f,.51f,0xd4e4dd);
				block(0,H-.16f,z,7.14f,.32f,.28f,0xe5ede5);
			}
			for(int i=0;i<3;i++) block(0,.53f+i*.11f,s*(Z-.021f),2*X,.095f,.042f,i==1?trim:accent);
			light(s*4.225f,H-.04f,0,.95f,.06f,2*Z-.3f,0xd6ffff);
		}
		for(int i=-2;i<=2;i++) {
			block(i*1.1f,2.4f,-Z+.04f,.82f,1.85f,.08f,trim);
			light(i*1.1f,2.4f,-Z+.086f,.74f,1.77f,.02f,0xe8ffff);
			block(i*1.1f,2.48f,-Z+.11f,.76f,.04f,.04f,trim);
		}
	}
	if(e==ENV_LIMINAL){
		// Receding bays, suspended 600 mm ceiling grid and alternate dark doorways.
		for(int j=-11;j<=11;j++) block(0,H-.015f,j*.6f,2*X,.03f,.018f,0x96886e);
		for(int j=-7;j<=7;j++) block(j*.6f,H-.016f,0,.018f,.032f,2*Z,0x96886e);
		for(int j=-2;j<=2;j++){
			float z=j*2.4f;
			light(0,H-.045f,z,1.16f,.025f,.56f,j==1?0xe5cf98:r->lamp);
			for(int s=-1;s<=1;s+=2){
				block(s*3.65f,H/2,z,.48f,H,.55f,0xe1c799);
				block(s*3.65f,.083f,z,.51f,.166f,.58f,trim);
				block(s*(X-.055f),1.075f,z+1.2f,.11f,2.15f,1.05f,trim);
				block(s*(X-.12f),1.03f,z+1.2f,.025f,2.06f,.93f,0x886342);
				block(s*(X-.16f),1,z+.85f,.08f,.06f,.06f,0xd8ad63);
				block(s*(X-.14f),1.58f,z+1.2f,.025f,.09f,.18f,0xc7ab72);
			}
		}
		for(int i=-1;i<=1;i++){
			block(i*1.82f,1.15f,-Z+.05f,1.56f,2.3f,.1f,trim);
			for(int s=-1;s<=1;s+=2) block(i*1.82f+s*.35f,1.09f,-Z+.11f,.69f,2.18f,.025f,0x998467);
			light(i*1.82f,2.45f,-Z+.05f,.22f,.065f,.1f,0xffbd65);
		}
	}
	if(e==ENV_LOFT || e==ENV_FACTORY){
		// A full-width opening with deep reveals, structural mullions and a real skyline beyond.
		float sill=e==ENV_FACTORY?2.55f:.77f;
		block(0,sill/2,-Z,2*X,sill,.24f,r->wall);
		block(0,sill,-Z+.05f,2*X,.1f,.48f,trim);
		for(int j=-6;j<=6;j++) block(j*X/6,(sill+H)/2,-Z,.055f,H-sill,.14f,trim);
		for(int j=1;j<4;j++) block(0,sill+(H-sill)*j/4,-Z,2*X,.037f,.08f,trim);
		for(int j=-4;j<=4;j++){
			float z=j*Z/5;
			block(0,H-.16f,z,2*X,.32f,.095f,trim);
			block(0,H-.312f,z,2*X,.04f,.28f,trim);
			for(int s=-1;s<=1;s+=2) block(s*(X-.095f),H/2,z,.19f,H,.19f,trim);
		}
		for(int layer=0;layer<2;layer++) for(int j=-14;j<=14;j++){
			float x=j*2.14f+layer*.85f, z=-Z-6-layer*5;
			float y=frnd()*(layer?5:3)+(layer?.9f:-1)+(e==ENV_FACTORY?2:0);
			uint32_t tone=layer?0x797b97:0x38435b;
			light(x,y-6,z,1.94f,12,1.5f,tone);
			light(x+.18f,y+.17f,z,.8f,.34f,.65f,tone);
			for(int k=0;k<6;k++) for(int m=-1;m<=1;m++)
				if(frnd()<.36f) light(x+m*.48f,y-.42f-k*.61f,z+.77f,.30f,.24f,.05f,
				    frnd()<.45f?0xffd098:0x9bacc6);
		}
		if(e==ENV_FACTORY){
			for(int s=-1;s<=1;s+=2){
				block(s*4.4f,3.28f,0,.32f,.42f,2*Z,accent);
				for(int j=-2;j<=2;j++){
					block(s*4.4f,1.55f,j*2.4f,.26f,3.1f,.28f,trim);
					block(s*4.4f,.4f,j*2.4f,.35f,.8f,.36f,accent);
					block(s*4.4f,.67f,j*2.4f,.36f,.11f,.37f,trim);
				}
				block(s*3.72f,.003f,0,.062f,.006f,2*Z,0xffad3a);
				for(int j=-5;j<=5;j++) block(s*3.54f,.003f,j,.23f,.006f,.078f,0xffad3a);
			}
			block(0,3.54f,-2.4f,9,.28f,.35f,accent);
			for(int j=0;j<4;j++) block(0,1.84f+j*.12f,Z-.12f,2*X,.06f,.16f,trim);
		}
	}
	if(e==ENV_INTERIOR20){
		// Paper screens, timber lattice, a coffered ceiling and a recessed tea shelf.
		for(int i=-3;i<=3;i++){
			block(i*1.04f,H-.075f,0,.08f,.15f,2*Z,trim);
			block(0,H-.075f,i*.96f,2*X,.15f,.08f,trim);
			if(i==0) continue;
			light(i*1.04f,1.57f,-Z+.04f,.98f,2.36f,.08f,i<0?0xffe4b3:0xf6ca94);
			for(int j=-2;j<=2;j++) block(i*1.04f+j*.245f,1.57f,-Z+.1f,.023f,2.4f,.045f,trim);
			for(int j=-5;j<=5;j++) block(i*1.04f,1.57f+j*.235f,-Z+.102f,1,.021f,.046f,trim);
		}
		for(int s=-1;s<=1;s+=2){
			block(s*(X-.05f),.53f,0,.10f,1.06f,2*Z,0x926344);
			for(int j=-20;j<=20;j++) block(s*(X-.114f),.53f,j*.17f,.033f,1.06f,.027f,trim);
			block(s*(X-.08f),1.07f,0,.16f,.054f,2*Z,trim);
		}
		block(.6f,1.23f,Z-.04f,3.3f,2.46f,.08f,accent);
		for(int i=0;i<3;i++) block(.6f,.43f+i*.72f,Z-.24f,3.3f,.055f,.48f,trim);
		for(int i=0;i<2;i++) light(.6f,1.11f+i*.72f,Z-.12f,3.1f,.018f,.04f,r->lamp);
	}
}
static void build_stage(int e){
	Stage *stage=&stages[e];
	if(stage->ready)return;
	verts=malloc(16384*4*sizeof *verts);
	indices=malloc(16384*6*sizeof *indices);
	if(verts && indices){
		for(pass=0;pass<2;pass++){
			seed=719+e;
			faces=0;
			joinery(e);
			int mesh=gfx_mesh_create(verts,faces*4,indices,faces*6);
			if(pass) stage->lit=mesh; else stage->solid=mesh;
		}
		stage->ready=true;
	}
	free(verts); free(indices);
	verts=NULL; indices=NULL;
}
void room_set_env(int e){
	if(e<0||e>=ENV_COUNT)e=0;
	curEnv=e;
	const Venue *r=rooms+e;
	float y=r->h-.3f;
	if(e==ENV_FACTORY)y=3.3f;
	if(e==ENV_LOFT||e==ENV_INTERIOR20)y=3.1f;
	V3 p[]={{-1.65f,y,-1.42f},{1.65f,y,-1.42f},{0,2.25f,-2.75f},{0,2.3f,2.8f}};
	Col key=hexcol(r->lamp,1),fill=hexcol(r->fill,1);
	Col c[]={key,key,fill,fill};
	for(int i=0;i<4;i++){
		float power=i<2?.76f:.68f;
		c[i].r*=power; c[i].g*=power; c[i].b*=power;
	}
	float reach[]={4.3f,4.3f,4,5};
	if(e==ENV_POOLROOMS){p[2]=v3(-3.6f,.6f,0);p[3]=v3(3.6f,.6f,0);}
	gfx_set_lights(4,p,c,reach);
	gfx_set_room(-r->x,r->x,-r->z,r->z,r->h);
}
int room_get_env(void){return curEnv;}
static float transition;
static bool swapped;
static int destination;
bool room_changing(void){return transition>0;}
int room_target(void){return transition>0?destination:curEnv;}
void room_transition_to(int e){
 if(transition>0||e<0||e>=ENV_COUNT||e==curEnv)return;
 destination=e;transition=.32f;swapped=false;
}
void room_next_env(void){room_transition_to((curEnv+1)%ENV_COUNT);}
const char *room_env_name(int e){return rooms[e>=0&&e<ENV_COUNT?e:0].name;}
void room_update(float dt){
	T+=dt;
	if(transition<=0)return;
	transition=fmaxf(0,transition-fminf(dt,.035f));
	if(!swapped && transition<=.2f){
		transition=.2f; swapped=true;
		room_set_env(destination);
	}
	float level=swapped?1-transition/.2f:(transition-.2f)/.12f;
	gfx_scene_gain(level*level*(3-2*level));
}
void room_init(void){
	FACE_PZ=qident(); FACE_NZ=qaxis(v3(0,1,0),PI_F);
	FACE_PX=qaxis(v3(0,1,0),PI_F/2); FACE_NX=qaxis(v3(0,1,0),-PI_F/2);
	FACE_UP=qaxis(v3(1,0,0),-PI_F/2); FACE_DN=qaxis(v3(1,0,0),PI_F/2);
	sky[0]=make_sky(0); sky[1]=make_sky(1);
	tFloor=make_floor(); tRug=make_rug(); tWall=make_wall(); tShadow=make_shadow();
	ceramic=surface(TILE); masonry=surface(BRICK); cement=surface(STONE);
	carpet=surface(WEAVE); ripple=surface(WATER);
	memset(stages,0,sizeof stages);
	transition=0; gfx_scene_gain(1); room_set_env(curEnv);
}
// Conservative footprint tests keep the hub, instruments and pedals on clear, dry floor.
int room_box_hits(V3 c,Q4 q,V3 h,int stop){
	const Venue *r=rooms+curEnv;
	V3 a=qrot(q,v3(h.x,0,0)),b=qrot(q,v3(0,h.y,0)),d=qrot(q,v3(0,0,h.z));
	float x=fabsf(a.x)+fabsf(b.x)+fabsf(d.x),z=fabsf(a.z)+fabsf(b.z)+fabsf(d.z);
	float y=fabsf(a.y)+fabsf(b.y)+fabsf(d.y);
	float edge=curEnv==ENV_POOLROOMS?3.31f:r->x-.2f;
	if(curEnv==ENV_LIMINAL)edge-=.05f;
	int n=(fabsf(c.x)+x>edge || fabsf(c.z)+z>r->z-.2f || c.y+y>r->h-.33f);
	if(curEnv==ENV_LIMINAL||curEnv==ENV_FACTORY){
		float post=curEnv==ENV_FACTORY?4.4f:3.65f;
		if(fabsf(fabsf(c.x)-post)<x+.26f)
			for(int i=-2;i<=2;i++) if(fabsf(c.z-i*2.4f)<z+.30f)n++;
	}
	if(curEnv!=ENV_LIMINAL&&c.x+x>r->x-.7f && fabsf(c.z)<z+.94f && c.y-y<.85f)n++;
	if((curEnv==ENV_FACTORY||curEnv==ENV_LOFT||curEnv==ENV_LIMINAL)&&c.z+z>r->z-.69f&&fabsf(c.x-.48f)<x+2.6f)n++;
	if((curEnv==ENV_STUDIO||curEnv==ENV_INTERIOR20)&&c.z+z>r->z-.52f&&fabsf(c.x-.6f)<x+1.8f)n++;
	if(fabsf(fabsf(c.x)-1.24f)<x+.21f&&fabsf(c.z+2.22f)<z+.19f&&c.y-y<1.86f)n++;
	return n>stop?stop:n;
}
// Constrain virtual locomotion only. A physical step over an edge can
// always be retraced. Stick movement must not carry it farther outside.
float room_step(V3 head,int axis,float delta){
	if(transition>0)return 0;
	const Venue *r=rooms+curEnv;
	float margin=.42f;
	float bound=axis?r->z-margin:(curEnv==ENV_POOLROOMS?3.31f:r->x-.2f)-.22f;
	float v=axis?head.z:head.x;
	if((v+delta>bound&&delta>0)||(v+delta< -bound&&delta<0))return 0;
	V3 p=v3(head.x,.9f,head.z), h=v3(.20f,.5f,.20f);
	V3 next=vadd(p,axis?v3(0,0,delta):v3(delta,0,0));
	return room_box_hits(next,qident(),h,8)>room_box_hits(p,qident(),h,8)?0:delta;
}
void room_contact(V3 pos,Q4 yaw,float width,float depth){
	quad(v3(pos.x,.007f,pos.z),qmul(yaw,FACE_UP),width,depth,col(1,1,1,.64f),tShadow,NULL,0);
}
static void drum(V3 p,Q4 q,float w,float h,uint32_t c,float glow){
	gfx_draw(MESH_CYL,mtrs(p,q,v3(w,h,w)),hexcol(c,1),0,NULL,glow);
}
void room_draw(void){
	int e=curEnv;
	const Venue *r=rooms+e;
	float X=r->x,Z=r->z,H=r->h;
	bool pool=e==ENV_POOLROOMS,loft=e==ENV_LOFT,mill=e==ENV_FACTORY,hall=e==ENV_LIMINAL;
	build_stage(e);
	Stage *stage=stages+e;
	gfx_set_spec(pool?.52f:.08f);
	float unit=pool?1.6f:mill?1.5f:1.2f;
	float uv[]={0,0,2*X/unit,2*Z/unit};
	unsigned floorTex=pool?ceramic:mill?cement:hall?carpet:tFloor;
	quad(v3(0,0,0),FACE_UP,2*X,2*Z,hexcol(pool?0xbce0db:mill?0x91928c:hall?0xb2976c:0xffffff,1),floorTex,uv,0);
	quad(v3(0,H,0),FACE_DN,2*X,2*Z,hexcol(mill?0x66717b:e==0?0x2d3942:0xece6da,1),tWall,uv,.12f);
	unsigned wallTex=pool?ceramic:loft?masonry:mill?cement:hall?carpet:tWall;
	float tile=loft?1.04f:unit;
	float side[]={0,0,2*Z/tile,H/tile},end[]={0,0,2*X/tile,H/tile};
	Col wall=hexcol(r->wall,1);
	quad(v3(-X,H/2,0),FACE_PX,2*Z,H,wall,wallTex,side,.1f);
	quad(v3(X,H/2,0),FACE_NX,2*Z,H,wall,wallTex,side,.1f);
	quad(v3(0,H/2,Z),FACE_NZ,2*X,H,wall,wallTex,end,.1f);
	if(loft||mill){
		quad(v3(0,11,-Z-18),FACE_PZ,120,34,WHITE,sky[mill],NULL,1);
		for(int s=-1;s<=1;s+=2)quad(v3(s*(X+1),11,-Z-9.2f),s<0?FACE_PX:FACE_NX,18.4f,34,WHITE,sky[mill],NULL,1);
		quad(v3(0,27,-Z-9),FACE_DN,2*X+2,18,hexcol(mill?0x94bfd6:0xc68a86,1),0,NULL,1);
	}else quad(v3(0,H/2,-Z),FACE_PZ,2*X,H,wall,wallTex,end,.1f);
	if(stage->ready){
		if(stage->solid>=0)gfx_draw(stage->solid,mident(),WHITE,0,NULL,0);
		if(stage->lit>=0)gfx_draw(stage->lit,mident(),WHITE,0,NULL,1);
	}
	if(!mill&&!pool&&!hall) {
		quad(v3(0,.003f,-.68f),FACE_UP,3.94f,2.86f,hexcol(e==0?0xa0c7d2:loft?0xefab8f:0xc9c697,1),tRug,NULL,0);
	}
	shadow(0,-.95f,3.36f,2.12f,.87f);
	if(!hall)shadow(X-.42f,0,1.15f,2.66f,.67f);
	if(e==0||e==ENV_INTERIOR20)shadow(.62f,Z-.32f,5.4f,1.6f,.7f);
	if(loft||hall||mill)shadow(.48f,Z-.5f,6,1.7f,.75f);
	if(e==ENV_INTERIOR20){
		for(int j=0;j<3;j++)for(int i=0;i<3;i++){
			float x=.6f+(i-1)*1.08f+.1f*sinf(j+i);
			float y=.4575f+j*.72f;
			uint32_t glaze=(i+j)%2?0x3e5753:0xf0dcba;
			float size=.16f+.04f*((j*2+i)%3);
			drum(v3(x,y+.022f,Z-.27f),qident(),size*.64f,.044f,glaze,0);
			gfx_draw(MESH_SPHERE,mtrs(v3(x,y+.04f+size*.44f,Z-.27f),qident(),v3(size,size,size)),hexcol(glaze,1),0,NULL,0);
			drum(v3(x,y+.04f+size*.95f,Z-.27f),qident(),size*.42f,.1f,glaze,0);
			drum(v3(x,y+.092f+size*.95f,Z-.27f),qident(),size*.34f,.004f,0x23221e,0);
		}
	}
	if(pool||hall||mill)for(int i=-2;i<=2;i++)for(int s=-1;s<=1;s+=2)
		shadow(s*(pool?3.56f:mill?4.4f:3.65f),i*(pool?2.05f:2.4f),1.65f,1.7f,.75f);
	for(int s=-1;s<=1;s+=2){
		float x=s*1.24f;
		shadow(x,-2.22f,.81f,.72f,.8f);
		Q4 front=qaxis(v3(1,0,0),PI_F/2);
		drum(v3(x,1.54f,-2.056f),front,.202f,.024f,0x080c11,0);
		drum(v3(x,1.54f,-2.04f),front,.162f,.012f,0x635f54,0);
		drum(v3(x,1.54f,-2.031f),front,.077f,.018f,0x1b2026,0);
		drum(v3(x,1.742f,-2.054f),front,.097f,.022f,0x111319,0);
		drum(v3(x,1.742f,-2.04f),front,.043f,.016f,0x9e9078,0);
		if(pool){
			float t=.024f*T;
			float wave[]={t,0,t+.64f,4.2f};
			quad(v3(s*4.225f,.046f,0),FACE_UP,1.26f,2*Z,WHITE,ripple,wave,.37f);
			float wave2[]={0,-t,1.12f,5.6f-t};
			quad(v3(s*4.225f,.049f,0),FACE_UP,1.26f,2*Z,col(.8f,1,1,.33f),ripple,wave2,.6f);
		}
		if(loft||mill||e==ENV_INTERIOR20){
			float y=mill?3.3f:3.1f;
			x=s*1.65f;
			drum(v3(x,(H+y)/2,-1.42f),qident(),.017f,H-y,r->trim,0);
			drum(v3(x,y+.07f,-1.42f),qident(),.12f,.17f,r->trim,0);
			drum(v3(x,y,-1.42f),qident(),.49f,.148f,r->trim,0);
			drum(v3(x,y-.082f,-1.42f),qident(),.44f,.022f,r->lamp,1);
		}
		if(mill)for(int i=0;i<3;i++) drum(v3(s*(X-.48f-i*.31f),4.6f,0),front,.24f,2*Z,i==1?r->accent:0x79848a,0);
	}
	gfx_set_spec(1);
}
