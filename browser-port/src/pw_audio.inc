// Patchwork. UI owns sample edits. Audio holds the lock only during a render;
// the UI swaps prepared allocations, never loads files while holding it.
enum { PW_MAX=32000*60, PW_CAPTURE=32000*12 };
typedef struct {int16_t *pcm; int n,a,b; float tune,tone,gain; int loop,reverse,mute,choke;} PwPad;
typedef struct {int id,a,b,reverse,release; double pos; float amp,rate,lp[2];} PwVoice;
static PwPad pwPads[64];
static PwVoice pwVoices[24];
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
static atomic_int pwBeat[64][16],pwCapture,pwRecorded;
static int16_t pwBuffer[2*PW_CAPTURE];
static void pw_enter(void){while(atomic_flag_test_and_set(&pwLock)){}}
static void pw_exit(void){atomic_flag_clear(&pwLock);}
static void pw_replace(int i,PwPad p){
 pw_enter();
 int16_t *old=pwPads[i].pcm;
 for(int j=0;j<24;j++)if(pwVoices[j].id==i)pwVoices[j].amp=0;
 if(p.n&&!p.choke)p.choke=pwPads[i].choke;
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
static void pw_fire(int i,int event){
 PwPad *p=pwPads+i;
 if(!p->pcm||p->mute)return;
 bool stop=false;
 for(int j=0;j<24;j++){
  PwVoice *v=pwVoices+j;
  if(!v->amp||v->release)continue;
  if(v->id==i&&p->loop){v->release=64;stop=true;}
  else if(p->choke&&(v->id==i||(p->choke>=2&&pwPads[v->id].choke==p->choke)))v->release=64;
 }
 if(stop)return;
 int j=pwNext++%24;
 for(int k=0;k<24;k++)if(!pwVoices[k].amp){j=k;break;}
 pwVoices[j]=(PwVoice){.id=i,.amp=(event&255)/127.f,.rate=exp2f((p->tune+(event>>8)-32)/12.f)};
 pw_begin_pass(&pwVoices[j]);
 pwGlow[i]=1;
}
static void pw_audio(int16_t *out,float *dry,int n){
 if(atomic_flag_test_and_set(&pwLock))return;
 static double until;
 static unsigned tick;
 static float tail[2],last[2];
 static bool stopping;
 if(atomic_exchange(&pwStop,0)){
  memset(pwVoices,0,sizeof pwVoices);tick=0;until=0;pwStep=-1;
  for(int i=0;i<64;i++)pwTrig[i]=0;
  stopping=true;
 }
 for(int i=0;i<64;i++){
  int e=atomic_exchange(&pwTrig[i],0);
  if(e){pw_fire(i,e);if(pwRecord&&pwRun)pwBeat[i][(tick-(until>240000./pwBpm)+16)%16]=e;}
 }
 float gain=pwVolume*.006f;int bypass=pwDry;
 for(int f=0;f<n;f++){
  if(pwRun&&until--<=0){
   int s=tick++%16;pwStep=s;
   for(int i=0;i<64;i++){int e=pwBeat[i][s];if(e)pw_fire(i,e);}
   until+=480000./pwBpm*(1+(s%2?-1:1)*pwSwing*.01);
  }
  float mix[2]={0};
  for(int j=0;j<24;j++){
   PwVoice *v=pwVoices+j;if(!v->amp)continue;
   PwPad *p=pwPads+v->id;int len=v->b-v->a;
   if(v->pos>=len||p->mute){v->amp=0;continue;}
   int t=(int)v->pos,k=v->reverse?v->b-1-t:v->a+t;
   int next=t+1<len?k+(v->reverse?-1:1):k;
   float env=fminf(1,fminf(t,len-1-t)/64.f);
   for(int c=0;c<2;c++){
    float x=p->pcm[2*k+c],y=p->pcm[2*next+c];
    v->lp[c]+=p->tone*(x+(y-x)*(v->pos-t)-v->lp[c]);
    mix[c]+=v->lp[c]*env*v->amp*p->gain;
   }
   if(v->release){v->amp*=((float)v->release-1)/v->release;v->release--;}
   v->pos+=v->rate;
   if(v->pos>=len){if(p->loop){
     v->pos-=len;pw_begin_pass(v);
     int span=v->b-v->a;
     if(span<=0)v->amp=0;
     else if(v->pos>=span)v->pos=fmod(v->pos,span);
    }else v->amp=0;}
  }
  for(int c=0;c<2;c++){
   int k=2*f+c;
   float x=mix[c]*gain;
   if(stopping)tail[c]=last[c]-x;
   tail[c]*=.94f;last[c]=x+tail[c];
   if(bypass)dry[k]+=last[c];else out[k]=clampf(out[k]+last[c],-32767,32767);
  }
  stopping=false;
 }
 pw_exit();
}
static void pw_sample_bus(const int16_t *out,int n){
 if(pwCapture==2){pwCapture=3;return;}
 if(pwCapture!=1)return;
 int at=pwRecorded;
 if(n>PW_CAPTURE-at)n=PW_CAPTURE-at;
 unsigned mask=pwInputs;
 if(mask&128)memcpy(pwBuffer+2*at,out,n*4u);
 else {
  const float *buses[]={mi_sampler_bus(0),mi_sampler_bus(1),mi_sampler_bus(2),mi_sampler_bus(3),pwPulseBus,pwSplice,pwLoops};
  for(int i=0;i<n*2;i++){
   float x=0;for(int j=0;j<7;j++)if(mask&(1<<j))x+=buses[j][i];
   pwBuffer[2*at+i]=clampf(x,-32767,32767);
  }
 }
 pwRecorded=at+n;
 if(at+n==PW_CAPTURE||pwCapture==2)pwCapture=3;
}
