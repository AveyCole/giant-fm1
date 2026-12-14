// "Hot Potato" by NaelBachmann / https://skfb.ly/ptroB / CC BY 4.0 / https://creativecommons.org/licenses/by/4.0/ / Converted, resized, reoriented, texture resampled and timer replaced with live toss counter.
#ifdef _WIN32
__asm__(".section .rdata\n.balign 16\n.global g_potato\ng_potato:\n.incbin \"potato.bin\"\n.text\n");
#else
__asm__(".section .rodata\n.balign 16\n.global g_potato\ng_potato:\n.incbin \"potato.bin\"\n.previous\n");
#endif
extern const uint8_t g_potato[];
static void drawPotato(V3 p,bool lit){
 static int mesh=-1;static unsigned skin;
 if(!skin){
  uint32_t header[4];memcpy(header,g_potato,sizeof header);
  const GfxVtx *v=(const GfxVtx *)(g_potato+16);
  const uint32_t *ix=(const uint32_t *)(v+header[0]);
  mesh=gfx_mesh_create(v,header[0],ix,header[1]);
  skin=gfx_tex_create(header[2],header[3],ix+header[1],false);
 }
 if(mesh<0)return;


 // Atlas runs down the texture from left to right across the physical display.
 static int shown=-1;
 if(shown!=hotTotal){
  static uint32_t panel[192*88];
  static const unsigned mask[]={63,6,91,79,102,109,125,7,127,111};
  for(int y=0;y<192;y++)for(int x=0;x<88;x++){
   int digit=(hotTotal/(y<64?100:y<128?10:1))%10;
   int u=y%64,v=x;
   unsigned seg=0;
   if(u>=11&&u<=52)seg=v>=4&&v<=12?1:v>=40&&v<=48?64:v>=76&&v<=84?8:0;
   if(v>=10&&v<=42)seg|=u>=7&&u<=15?32:u>=48&&u<=56?2:0;
   if(v>=46&&v<=78)seg|=u>=7&&u<=15?16:u>=48&&u<=56?4:0;
   panel[y*88+x]=(mask[digit]&seg)?0xff326bff:0xff190f13;
  }
  gfx_tex_sub(skin,800,466,88,192,panel);
  gfx_tex_mipmap(skin);shown=hotTotal;
 }
 float tilt=.49f+.09f*sinf(W.clock*4);
 gfx_draw(mesh,mtrs(p,qmul(qaxis(v3(0,1,0),hotWaiting?hotYaw:0),qaxis(v3(1,0,0),tilt)),v3(.88f,.88f,.88f)),col(1,1,1,1),skin,NULL,lit?.87f:.63f);
}
