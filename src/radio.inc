// "Field Radio - 4096px²" by Mark Peters / https://skfb.ly/pOxVs / CC BY 4.0 / https://creativecommons.org/licenses/by/4.0/ / Converted, texture resized and emission baked, scaled and animated.
#ifdef _WIN32
__asm__(".section .rdata\n.balign 16\n.global g_radio\ng_radio:\n.incbin \"radio.bin\"\n.text\n");
#else
__asm__(".section .rodata\n.balign 16\n.global g_radio\ng_radio:\n.incbin \"radio.bin\"\n.previous\n");
#endif
extern const uint8_t g_radio[];
static void loopRadio(V3 p,Q4 q,float size,float glow){
 static int mesh=-1;static unsigned skin;
 if(!skin){
  uint32_t header[4];memcpy(header,g_radio,sizeof header);
  const GfxVtx *v=(const GfxVtx *)(g_radio+16);
  const uint32_t *ix=(const uint32_t *)(v+header[0]);
  mesh=gfx_mesh_create(v,header[0],ix,header[1]);
  skin=gfx_tex_create(header[2],header[3],ix+header[1],false);
 }
 if(mesh<0)return;

 gfx_set_spec(.32f);
 gfx_draw(mesh,mtrs(p,q,v3(size,size,size)),col(1,1,1,1),skin,NULL,.34f+.16f*glow);
 gfx_set_spec(1);
}
