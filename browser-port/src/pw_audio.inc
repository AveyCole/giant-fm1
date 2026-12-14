// Patchwork. UI owns sample edits. Audio holds the lock only during a render;
// the UI swaps prepared allocations, never loads files while holding it.
enum { PW_MAX=32000*60, PW_CAPTURE=32000*60 };
typedef struct {int16_t *pcm; int n,a,b; float tune,tone,gain; int loop,reverse,mute,choke;} PwPad;
typedef struct {int id,a,b,reverse,release,age,pan; double pos; float amp,rate,lp[2],band[2];} PwVoice;
static PwPad pwPads[64];
static PwVoice pwVoices[32];
// Trim is published as one coherent pair. Never seek a sounding voice on a UI tick.
static _Atomic(uint64_t) pwBounds[64];
static void pw_publish_trim(int i){
 const PwPad *p=pwPads+i;
 atomic_store(&pwBounds[i],((uint64_t)p->a<<32)|(uint32_t)p->b);
}
static void pw_begin_pass(PwVoice *v){
 uint64_t bounds=atomic_load(&pwBounds[v->id]);
 v->a=(int)(bounds>>32);v->b=(int)(uint32_t)bounds;
 v->reverse=pwPads[v->id].reverse;
}
static unsigned pwNext;
static atomic_uint pwInputs=128;
static int16_t pwBefore[512];
static float pwSplice[512],pwLoops[512];
extern const float *mi_sampler_bus(int);
static void pw_before(const int16_t *out,int n){if(n<=256)memcpy(pwBefore,out,n*4);}
static void pw_after(const int16_t *out,int n,float *bus){for(int i=0;i<2*n;i++)bus[i]=out[i]-pwBefore[i];}
static atomic_flag pwLock=ATOMIC_FLAG_INIT;
static atomic_int pwTrig[64],pwGlow[64],pwStep=-1,pwBpm=100,pwSwing,pwRecord,pwRun,pwStop,pwDry,pwVolume=78;
#include "pw_fx.inc"
typedef struct {int pan,fine,attack,decay,vel,gate,cut,res,type,env,envTime,offset,link;} PwShape;
static PwShape pwShape[64];
static atomic_int pwGrid[128][64][64],pwSeq,pwBar,pwCapture,pwRecorded,pwSongPos,pwPlayingSeq;
static int pwBars[128],pwSong[64],pwSongN,pwSongMode,pwInputGain=100,pwThreshold,pwMono,pwNorm,pwRecSecs=12;
static atomic_int pwGateOff[64],pwBounceState;
static int16_t *pwBounce;
static int pwBounceN,pwBounceMax;
static atomic_uint pwSerial,pwOrder[64];
static void pw_queue(int i,int event){
 pwOrder[i]=++pwSerial;
 pwTrig[i]=event;
}
// Automation is separate from the base kit. Rebuild playback parameters each step.
typedef struct {unsigned char pad,key;int16_t value;} PwLockEvent;
typedef struct {PwLockEvent e[24];} PwLane;
static PwLane pwLanes[128][64];
static PwShape pwLive[64];
static float pwLiveGain[64];
static int pwLivePan[64];
static bool pw_valid_lock(int k,int v){
 static const int lo[]={0,-100,-100,0,0,0,0,0,0,0,-100,10,0,0,0,0,0,0};
 static const int hi[]={0,100,100,160,1000,5000,100,3,100,100,100,2010,99,16,100,100,100,100};
 return k>=0&&k<18&&v>=lo[k]&&v<=hi[k];
}
static bool pw_write_lock(int seq,int step,int pad,int key,int value){
 if(!pw_valid_lock(key,value)||!key)return false;
 PwLockEvent *row=pwLanes[seq][step].e,*slot=NULL;
 if(key>=13)pad=0;
 for(int j=0;j<24;j++){
  if(!row[j].key&&!slot)slot=row+j;
  if(row[j].key==key&&row[j].pad==pad){slot=row+j;break;}
 }
 if(!slot)return false;
 *slot=(PwLockEvent){pad,key,value};return true;
}
static void pw_locks(int seq,int step){
 memcpy(pwLive,pwShape,sizeof pwLive);pwBusMask=0;
 for(int i=0;i<64;i++){pwLiveGain[i]=pwPads[i].gain;pwLivePan[i]=101;}
 if(step<0||step>=64)return;
 for(int j=0;j<24;j++){
  PwLockEvent e=pwLanes[seq][step].e[j];int v=e.value;
  PwShape *a=pwLive+e.pad;
  switch(e.key){
   case 0:break;
   case 1:pwLivePan[e.pad]=a->pan=v;break;case 2:a->fine=v;break;case 3:pwLiveGain[e.pad]=v*.01f;break;
   case 4:a->attack=(v+5)/10;break;case 5:a->decay=(v+25)/50;break;case 6:a->vel=v;break;
   case 7:a->type=v;break;case 8:a->cut=100-v;break;case 9:a->res=v;break;
   case 10:a->env=v;break;case 11:a->envTime=(v-10)/20;break;case 12:a->offset=v;break;
   default:pwBusMask|=1<<(e.key-13);pwBusLock[e.key-13]=v;break;
  }
 }
}
#define pwBeat pwGrid[pwSeq]
static int pw_slot(int j){return pwBar*16+j;}
static int pw_seq_len(int i){return 16*(pwBars[i]+1);}

static int pwRepeatRate=2;
static int16_t pwBuffer[2*PW_CAPTURE];
static void pw_enter(void){while(atomic_flag_test_and_set(&pwLock)){}}
static void pw_exit(void){atomic_flag_clear(&pwLock);}
static void pw_replace(int i,PwPad p){
 pw_enter();
 int16_t *old=pwPads[i].pcm;
 for(int j=0;j<32;j++)if(pwVoices[j].id==i)pwVoices[j].amp=0;
 if(!p.n)pwShape[i]=(PwShape){0};
 pwTrig[i]=0;pwPads[i]=p;pw_publish_trim(i);
 pw_exit();free(old);
}
static bool pw_copy(int i,const int16_t *src,int n){
 if(i<0||i>=64||!src||n<2||n>PW_MAX)return false;
 int16_t *copy=malloc(n*4u);if(!copy)return false;
 memcpy(copy,src,n*4u);
 pw_replace(i,(PwPad){.pcm=copy,.n=n,.b=n,.tone=1,.gain=1});
 return true;
}
static void pw_single(int i,int event){
 PwPad *p=pwPads+i;
 if(!p->pcm||p->mute||(pwSolo>=0&&pwSolo!=i))return;
 bool stop=false;
 for(int j=0;j<32;j++){
  PwVoice *v=pwVoices+j;
  if(!v->amp||v->release)continue;
  if(v->id==i&&p->loop){v->release=64;stop=true;}
  else if(p->choke&&(v->id==i||(p->choke>=2&&pwPads[v->id].choke==p->choke)))v->release=64;
 }
 if(stop)return;
 PwShape sh=pwRun?pwLive[i]:pwShape[i];
 int j=pwNext++%32;
 for(int k=0;k<32;k++)if(!pwVoices[k].amp){j=k;break;}
 pwVoices[j]=(PwVoice){.id=i,.amp=(event&255)/127.f,.rate=exp2f((p->tune+((event>>8)&63)-32)/12.f)};
 pw_begin_pass(&pwVoices[j]);
 int level=event>>14;
 if(level>=1&&level<=16)sh.offset=(level-1)*6;
 pwVoices[j].pan=level>=17?(level-17)*200/15-100:sh.pan;
 pwVoices[j].pos=(pwVoices[j].b-pwVoices[j].a)*sh.offset*.01;
 pwVoices[j].rate*=exp2f(sh.fine/1200.f);
 pwVoices[j].amp+= (1-pwVoices[j].amp)*sh.vel*.01f;
 pwGlow[i]=1;
}
static void pw_fire(int i,int event){
 pw_single(i,event);
 int link=pwShape[i].link;
 if(link>0&&link<=16&&link!=i%16+1)pw_single(i/16*16+link-1,event);
}
enum {PW_HISTORY=32000*30};
static int16_t pwHistory[PW_HISTORY*2];
static unsigned pwHistCursor,pwHistValid;
static atomic_flag pwHistGuard=ATOMIC_FLAG_INIT;
typedef struct {unsigned time,pad,event;} PwPast;
static PwPast pwPast[4096];
static unsigned pwPastPos,pwPastCount,pwFrameTime;
static void pw_audio(int16_t *out,float *dry,int n){
 if(atomic_flag_test_and_set(&pwLock))return;
 pw_locks(pwPlayingSeq,pwRun?pwStep:-1);
 static double until;
 static unsigned tick;static int lastSeq=-1;
 static float tail[2],last[2];
 static bool stopping;
 if(atomic_exchange(&pwStop,0)){
  if(pwBounceState==2)pwBounceState=3;
  else if(pwBounceState==1)pwBounceState=2;
  memset(pwVoices,0,sizeof pwVoices);tick=0;until=0;pwStep=-1;pwSongPos=0;pwClickLeft=0;
  for(int i=0;i<64;i++)pwTrig[i]=0;
  stopping=true;
 }
 int hits[64],ids[64],count=0;
 for(int i=0;i<64;i++){
  int e=atomic_exchange(&pwTrig[i],0);if(!e)continue;
  int j=count++;
  while(j&&pwOrder[ids[j-1]]>pwOrder[i]){ids[j]=ids[j-1];hits[j]=hits[j-1];j--;}
  hits[j]=e;ids[j]=i;
 }
 for(int z=0;z<count;z++){
  int i=ids[z],e=hits[z];
  if(e){
   pwPast[pwPastPos++%4096]=(PwPast){pwFrameTime,i,e};
   if(pwPastCount<4096)pwPastCount++;
   pw_fire(i,e);if(pwRecord&&pwRun&&!pwSongMode){int len=pw_seq_len(pwSeq);pwBeat[i][(tick+len-(until>240000./pwBpm))%len]=e;}}
 }
 for(int i=0;i<64;i++)if(atomic_exchange(&pwGateOff[i],0)&&pwShape[i].gate){
  int other=i/16*16+pwShape[i].link-1;
  for(int j=0;j<32;j++)if((pwVoices[j].id==i||(pwShape[i].link&&pwVoices[j].id==other))&&!pwVoices[j].release)pwVoices[j].release=64;
 }
 pwFrameTime+=n;
 float gain=pwVolume*.006f;int bypass=pwDry;
 for(int f=0;f<n;f++){
  if(pwRun&&until--<=0){
   int song=pwSongMode&&pwSongN;
   if(!song&&lastSeq!=pwSeq){tick=0;lastSeq=pwSeq;}
   int seq=song?pwSong[pwSongPos%pwSongN]:pwSeq;
   if(tick>=pw_seq_len(seq)){
    tick=0;
    if(song){pwSongPos=(pwSongPos+1)%pwSongN;seq=pwSong[pwSongPos];}
   }
   pwPlayingSeq=seq;
   int s=tick++;pwStep=s;pw_locks(seq,s);
   if(!pwBounceState&&pwClick&&s%4==0&&(pwClick==1||pwRecord))pwClickLeft=s%16?340:540;
   for(int i=0;i<64;i++){int e=pwGrid[seq][i][s];if(e)pw_fire(i,e);}
   until+=480000./pwBpm*(1+(s%2?-1:1)*pwSwing*.01);
  }
  float mix[2]={0};
  for(int j=0;j<32;j++){
   PwVoice *v=pwVoices+j;if(!v->amp)continue;
   PwPad *p=pwPads+v->id;int len=v->b-v->a;
   if(v->pos>=len||p->mute||(pwSolo>=0&&v->id!=pwSolo)){v->amp=0;continue;}
   PwShape *sh=&pwLive[v->id];
   int t=(int)v->pos,k=v->reverse?v->b-1-t:v->a+t;
   int next=t+1<len?k+(v->reverse?-1:1):k;
   float env=fminf(1,fminf(t,len-1-t)/64.f);
   if(sh->attack)env*=fminf(1,v->age/(sh->attack*320.f));
   if(sh->decay)env*=fmaxf(0,1-fmaxf(0,v->age-sh->attack*320.f)/(sh->decay*1600.f));
   if(sh->decay&&env<=0&&v->age>sh->attack*320+sh->decay*1600){v->amp=0;continue;}
   v->age++;
   float fc=clampf(1-sh->cut*.01f+sh->env*.01f*fmaxf(0,1-v->age/(320.f+sh->envTime*640.f)),.01f,1);
   fc=.007f+.76f*fc*fc;
   for(int c=0;c<2;c++){
    float x=p->pcm[2*k+c],y=p->pcm[2*next+c];
    float in=x+(y-x)*(v->pos-t),sig;
    if(!sh->type){v->lp[c]+=p->tone*(in-v->lp[c]);sig=v->lp[c];}
    else{
     v->lp[c]+=fc*v->band[c];
     float hi=in-v->lp[c]-(1.4f-sh->res*.012f)*v->band[c];v->band[c]+=fc*hi;
     sig=sh->type==1?v->lp[c]:sh->type==2?hi:v->band[c];
    }
    mix[c]+=sig*env*v->amp*pwLiveGain[v->id]*clampf(1+(c?1:-1)*(pwLivePan[v->id]==101?v->pan:pwLivePan[v->id])*.01f,0,1);
   }
   if(v->release){v->amp*=((float)v->release-1)/v->release;v->release--;}
   v->pos+=v->rate;
   if(v->pos>=len){if(p->loop){
     v->pos-=len;pw_begin_pass(v);
     v->age=0;int span=v->b-v->a;
     if(span<=0)v->amp=0;
     else if(v->pos>=span)v->pos=fmod(v->pos,span);
    }else v->amp=0;}
  }
  pw_bus(mix,pwBpm);
  for(int c=0;c<2;c++){
   int k=2*f+c;
   float x=mix[c]*gain;
   if(stopping)tail[c]=last[c]-x;
   tail[c]*=.94f;last[c]=x+tail[c];
   if(bypass)dry[k]+=last[c];else out[k]=clampf(out[k]+last[c],-32767,32767);
  }
  if(pwBounceState==2){
   for(int c=0;c<2;c++)pwBounce[2*pwBounceN+c]=clampf(last[c],-32767,32767);
   if(++pwBounceN>=pwBounceMax){pwBounceState=3;pwRun=0;pwStop=1;}
  }
  stopping=false;
 }
 pw_exit();
}
static void pw_sample_bus(const int16_t *out,int n){
 if(n>0&&n<=PW_HISTORY&&!atomic_flag_test_and_set(&pwHistGuard)){
  unsigned first=PW_HISTORY-pwHistCursor;if(first>n)first=n;
  memcpy(pwHistory+pwHistCursor*2,out,first*4);
  if(n>first)memcpy(pwHistory,out+first*2,(n-first)*4);
  pwHistCursor=(pwHistCursor+n)%PW_HISTORY;pwHistValid+=n;
  if(pwHistValid>PW_HISTORY)pwHistValid=PW_HISTORY;
  atomic_flag_clear(&pwHistGuard);
 }
 if(pwCapture==2){pwCapture=3;return;}
 if(pwCapture!=1)return;
 int at=pwRecorded;
 int limit=pwRecSecs*32000;
 if(n>limit-at)n=limit-at;
 unsigned mask=pwInputs;
 if(mask&128)memcpy(pwBuffer+2*at,out,n*4u);
 else {
  const float *buses[]={mi_sampler_bus(0),mi_sampler_bus(1),mi_sampler_bus(2),mi_sampler_bus(3),pwPulseBus,pwSplice,pwLoops};
  for(int i=0;i<n*2;i++){
   float x=0;for(int j=0;j<7;j++)if(mask&(1<<j))x+=buses[j][i];
   pwBuffer[2*at+i]=clampf(x,-32767,32767);
  }
 }
 int peak=0;
 for(int i=0;i<n;i++){
  int16_t *v=pwBuffer+2*(at+i);
  if(pwMono)v[0]=v[1]=(v[0]+v[1])/2;
  for(int c=0;c<2;c++){
   v[c]=clampf(v[c]*pwInputGain*.01f,-32767,32767);
   if(abs(v[c])>peak)peak=abs(v[c]);
  }
 }
 if(!at&&pwThreshold&&peak<pwThreshold*327)return;
 pwRecorded=at+n;
 if(at+n==limit||pwCapture==2)pwCapture=3;
}
