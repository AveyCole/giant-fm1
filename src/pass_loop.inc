// Pass the Loop. Each machine records its own instrument bus, before network return.
// The host announces a fixed roster and an elapsed clock in every scene.
enum { PT_TURN=24000, PT_PREP=16000, PT_FINAL=60000, PT_FRAMES=256000 };
static const char *const prompts[]={
 "Build a groove on one note","Leave every other beat empty",
 "Answer a low note with a high one","Play a tiny melody backwards",
 "Make percussion without Pulse","Repeat a three-note question",
 "Start soft and end loud","Leave a gap for the next player",
 "Play only short notes","Make a sleepy bass line",
 "Play a rhythm in groups of three","Make a sound like falling rain",
 "Echo a phrase one octave higher","Play two notes like a heartbeat",
 "Make a miniature fanfare","End on a long ringing note"
};
static struct {unsigned seed,mask,start,ms;Q4 head;} pt;
static _Atomic uint64_t ptAudio;
static int pt_count(unsigned m){int n=0;for(;m;m>>=1)n+=m&1;return n;}
static int pt_card(unsigned seed,int turn){
 unsigned deck[16];for(unsigned i=0;i<16;i++)deck[i]=i;
 for(int i=15;i>0;i--){
  seed^=seed<<13;seed^=seed>>17;seed^=seed<<5;
  int j=seed%(i+1);unsigned t=deck[i];deck[i]=deck[j];deck[j]=t;
 }
 return deck[turn%16];
}
static unsigned pt_roster(void){
 unsigned mask=1,now=jam_now();
 pthread_mutex_lock(&poseLock);
 for(int i=1;i<8;i++)if(sceneTime[i]&&now-sceneTime[i]<1200&&sceneRx[i].sticks[i]>>8==0x504c31)mask|=1u<<i;
 pthread_mutex_unlock(&poseLock);
 return mask;
}
static bool pt_toggle(void){
 if(!is_room_host()||jamState!=3)return false;
 if(pt.seed){pt.seed=0;return true;}
 unsigned mask=pt_roster();
 if(mask==1)return false;
 pt.mask=mask;pt.start=jam_now();pt.ms=0;
 pt.seed=1+((pt.start*2654435761u)>>16)%65535;
 return true;
}
// The original wire format uses only the low byte for both mallet IDs.
// Reserve upper bits for game metadata so Free Play stays compatible.
static void pt_send(SceneFrame *f,int me){
 if(me){f->sticks[me]=(f->sticks[me]&255)|(0x504c31u<<8);return;}
 f->sticks[0]=(f->sticks[0]&255)|(pt.mask<<8)|(pt.seed<<16);
 f->sticks[1]=(f->sticks[1]&255)|(pt.ms<<8);
 f->sticks[2]=(f->sticks[2]&255)|(0x504c31u<<8);
}
static void pt_update(Q4 head){
 pt.head=head;
 unsigned now=jam_now(),me=is_room_host()?0:roomSeat;
 if(jamState!=3||me>=8)pt.seed=0;
 else if(is_room_host())pt.ms=now-pt.start;
 else{
  pthread_mutex_lock(&poseLock);
  unsigned a=sceneRx[0].sticks[0],b=sceneRx[0].sticks[1],c=sceneRx[0].sticks[2],stamp=sceneTime[0];
  pthread_mutex_unlock(&poseLock);
  pt.seed=stamp&&now-stamp<1500&&c>>8==0x504c31?a>>16:0;
  pt.mask=(a>>8)&255;pt.ms=(b>>8)+(now-stamp);
 }
 if(!(pt.mask&1)||pt.ms>=PT_TURN*pt_count(pt.mask)+PT_FINAL)pt.seed=0;
 unsigned index=(pt.mask&(1u<<me))?pt_count(pt.mask&((1u<<me)-1)):8;
 uint64_t cmd=pt.seed?((uint64_t)pt_count(pt.mask)<<56)|((uint64_t)pt.seed<<40)|((uint64_t)index<<32)|pt.ms:0;
 atomic_store(&ptAudio,cmd);
}
static void pt_mix(int16_t *samples,int frames){
 static int16_t loop[PT_FRAMES*2];
 static int pos,filled,first;
 static unsigned session;
 static float gain=1;
 uint64_t cmd=atomic_load(&ptAudio);
 unsigned seed=(cmd>>40)&65535,index=(cmd>>32)&255;
 if(!seed){session=0;gain=1;return;}
 int target=(int)(uint32_t)cmd*32;
 if(session!=seed){session=seed;pos=target;filled=0;first=PT_FRAMES;}
 // Follow the host on starts and after stalls, never seek inside a playing take.
 int start=(index*PT_TURN+PT_PREP)*32;
 if(pos<start&&abs(target-pos)>3200)pos=target;
 
 // Finale time is encoded by the render thread in the same snapshot.
 int finale=(int)((cmd>>56)&255)*PT_TURN*32;
 for(int j=0;j<frames;j++,pos++){
  int t=pos-start;
  bool record=t>=0&&t<PT_FRAMES&&index<8;
  bool play=t>=PT_FRAMES&&filled>0;
  float live=pos>=finale?.52f:(index<8&&pos>=start-PT_PREP*32&&t<PT_FRAMES)?.88f:0;
  gain+=clampf(live-gain,-.003f,.003f);
  int k=t>=0?t%PT_FRAMES:0;
  float edge=play?clampf(fminf(k,PT_FRAMES-1-k)/192.f,0,1):0;
  for(int c=0;c<2;c++){
   int v=samples[2*j+c];
   if(record)loop[2*k+c]=v;
   float backing=play&&k>=first&&k<filled?loop[2*k+c]*edge*(pos>=finale?.46f:.84f):0;
   samples[2*j+c]=(int16_t)clampf(v*gain+backing,-32760,32760);
  }
  if(record){if(k<first)first=k;filled=k+1;}
 }
}
static void pt_draw(void){
 if(!pt.seed)return;
 static unsigned tex,previous;
 static uint32_t px[640*114];
 int total=pt_count(pt.mask),turn=pt.ms/PT_TURN,within=pt.ms%PT_TURN;
 bool finale=turn>=total,rec=within>=PT_PREP;
 int remaining=finale?total*PT_TURN+PT_FINAL-pt.ms:(rec?PT_TURN:PT_PREP)-within;
 int player=0;
 for(int n=0;player<8;player++)if((pt.mask>>player)&1){if(n++==turn)break;}
 bool mine=player==(is_room_host()?0:roomSeat);
 unsigned key=(pt.seed<<16)|(pt.ms/125<<1)|mine;
 if(!tex||previous!=key){
  previous=key;Canvas c={px,640,114};cv_clear(&c,rgb(0x10232a));
  unsigned accent=rgb(finale?0xffcc76:rec?0xff856e:0x86e7d4);
  char label[80];
  if(finale)snprintf(label,sizeof label,"FINALE  /  EVERYONE PLAY");
  else snprintf(label,sizeof label,"%d/%d   %s %d   /   %s",turn+1,total,mine?"YOU  P":"PLAYER",player+1,rec?"RECORDING":"REHEARSE");
  cv_text(&c,label,18,9,2,accent,0);
  snprintf(label,sizeof label,"%ds",(remaining+999)/1000);
  cv_text(&c,label,620,9,2,accent,2);
  cv_text(&c,finale?"Play over the layers together":prompts[pt_card(pt.seed,turn)],18,53,2,rgb(0xfff1dc),0);
  for(int i=0;i<16;i++)cv_rect(&c,16+38*i,98,34,6,i==(pt.ms/500)%16?accent:rgb(0x39515a));
  if(!tex)tex=gfx_tex_create(640,114,px,false);else gfx_tex_update(tex,640,114,px);
 }
 V3 at=vadd(gHeadW,qrot(pt.head,v3(0,.29f,-1.18f)));
 gfx_draw(MESH_QUAD,mtrs(at,pt.head,v3(.57f,.102f,1)),col(1,1,1,1),tex,NULL,1);
}
