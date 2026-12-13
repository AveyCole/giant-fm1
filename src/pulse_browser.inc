// A six-row screen. Four sample rows and three footer buttons share the
// same geometry for both drawing and finger contacts.
enum { WAV_ROW=48,WAV_PREV=52,WAV_RESET,WAV_NEXT };
static int wavPage;
static int wav_pages(void){return (mi_sample_count()+3)/4;}
static Q4 wav_rot(void){return qmul(IN.q[IN_DRUM],qaxis(v3(1,0,0),-.29f));}
static V3 wav_point(float x,float y,float z){
 return vadd(in_w(IN_DRUM,v3(-.045f,1.234f,-.302f)),qrot(wav_rot(),v3(x,y,z)));
}
static int wav_target(V3 at){
 V3 p=qrot(qconj(wav_rot()),vsub(at,wav_point(0,0,0)));
 if(fabsf(p.x)>.405f||p.z<-.032f||p.z>.068f||fabsf(p.y)>=.18f)return -1;
 int row=(int)((.18f-p.y)/.06f);
 if(row==5)return p.x<-.135f?WAV_PREV:p.x>.135f?WAV_NEXT:WAV_RESET;
 if(row<1||row>4||4*wavPage+row>mi_sample_count())return -1;
 return WAV_ROW+row-1;
}
static void wav_action(int n,Lane *l){
 int pages=wav_pages();
 if(n==WAV_PREV||n==WAV_NEXT){
  if(pages)wavPage=(wavPage+pages+(n==WAV_NEXT?1:-1))%pages;
  return;
 }
 int slot=4*wavPage+n-WAV_ROW;
 if(n==WAV_RESET)l->machine=panel.track;
 else if(mi_has_sample(slot)){if(l->machine<8)l->p[1]=127;l->machine=8+slot;}
 else return;
 edited=true;
 // Include the chosen voice in the audition, independently of mailbox timing.
 atomic_store(manual+panel.track,((l->machine+1)<<16)|(l->p[0]<<8)|96);
}
static void wav_label(char *out,const char *name){
 size_t n=strlen(name);
 if(n<=38)snprintf(out,48,"%s",name);
 else snprintf(out,48,"%.18s...%s",name,name+n-17);
}
static void wav_draw(int model){
 static unsigned tex;
 static int lastPage=-1,lastTrack=-1,lastModel=-1,lastCount=-1;
 int count=mi_sample_count();
 if(!tex||lastPage!=wavPage||lastTrack!=panel.track||lastModel!=model||lastCount!=count){
  static uint32_t pixels[1080*480];Canvas c={pixels,1080,480};
  char line[96],label[48];
  cv_clear(&c,rgb(0x0d161a));
  snprintf(line,sizeof line,"SAMPLES   /   TRACK %d       %03d WAV   %02d/%02d",panel.track+1,count,count?wavPage+1:0,wav_pages());
  cv_text(&c,line,540,23,3,rgb(0xf3b679),1);
  for(int r=0;r<4;r++){
   int slot=wavPage*4+r,y=80+r*80;
   bool on=model==8+slot&&slot<count;
   cv_rect(&c,8,y+3,1064,74,rgb(on?0x24655f:0x1b2b32));
   if(slot>=count)continue;
   wav_label(label,mi_sample_name(slot));
   snprintf(line,sizeof line,"%s %s",on?"ON":"  ",label);
   cv_text(&c,line,28,y+23,3,rgb(on?0xedfff8:0xc4d2d3),0);
  }
  if(!count){
   cv_text(&c,"Add WAV files to the Pulse folder",540,177,3,rgb(0xc4d2d3),1);
   cv_text(&c,"Restart to scan",540,257,3,rgb(0xc4d2d3),1);
  }
  for(int i=0;i<3;i++){
   cv_rect(&c,8+360*i,405,344,70,rgb(0x33434a));
   cv_text(&c,i==0?"< PREV":i==1?"USE SYNTH":"NEXT >",180+360*i,422,3,rgb(0xeddac1),1);
  }
  if(!tex)tex=gfx_tex_create(1080,480,pixels,false);
  else gfx_tex_update(tex,1080,480,pixels);
  lastPage=wavPage;lastModel=model;lastTrack=panel.track;lastCount=count;
 }
 Q4 q=wav_rot();Col body=hexcol(0x262a2e,1);
 for(int i=-1;i<=1;i+=2)
  draw_beam(pulse_world(v3(i*.30f,0,-.29f)),wav_point(i*.30f,-.14f,-.026f),body,.015f,0);
 boxq(wav_point(0,0,-.023f),q,v3(.84f,.39f,.043f),body,0);
 gfx_draw(MESH_QUAD,mtrs(wav_point(0,0,0),q,v3(.81f,.36f,1)),col(1,1,1,1),tex,NULL,.78f);
}
