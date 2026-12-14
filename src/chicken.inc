// "Funny Rubber Chicken - Lowpoly" by Vyacheslav, CC BY 4.0.
// https://skfb.ly/pFzKX  https://creativecommons.org/licenses/by/4.0/
// Converted to the game's mesh format, resized, reoriented and animated.
#ifdef _WIN32
__asm__(".section .rdata\n.balign 16\n.global g_chicken\ng_chicken:\n.incbin \"chicken.bin\"\n.text\n");
#else
__asm__(".section .rodata\n.balign 16\n.global g_chicken\ng_chicken:\n.incbin \"chicken.bin\"\n.previous\n");
#endif
extern const uint8_t g_chicken[];
static void musicBird(V3 p,Q4 aim,bool play){
 static int mesh=-1;static unsigned skin;
 if(!skin){
  uint32_t header[4];memcpy(header,g_chicken,sizeof header);
  const GfxVtx *v=(const GfxVtx *)(g_chicken+16);
  const uint32_t *ix=(const uint32_t *)(v+header[0]);
  mesh=gfx_mesh_create(v,header[0],ix,header[1]);
  skin=gfx_tex_create(header[2],header[3],ix+header[1],false);
 }
 if(mesh<0)return;
 float squeeze=play?.115f+.045f*sinf(W.clock*24):0;
 Q4 q=qmul(aim,qmul(qaxis(v3(0,1,0),-.44f),qaxis(v3(0,0,1),.055f*sinf(W.clock*(play?19:2)))));
 p=vadd(p,qrot(aim,v3(0,-.022f,-.112f)));
 gfx_set_spec(.42f);
 gfx_draw(mesh,mtrs(p,q,v3(1-squeeze,1+.34f*squeeze,1-.66f*squeeze)),col(1,1,1,1),skin,NULL,.37f);
 gfx_set_spec(1);
}
