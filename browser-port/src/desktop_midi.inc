// OS callbacks only enqueue events. All instrument state belongs to the game thread.
enum { MIDI_FM=IN_N, MIDI_PORTS=8, MIDI_HELD=16 };
typedef struct {unsigned char port,status,note,vel;} MidiMsg;
static MidiMsg midiQueue[512];
static unsigned midiRead,midiWrite;
static pthread_mutex_t midiLock=PTHREAD_MUTEX_INITIALIZER;
static atomic_bool midiOverflow;
static unsigned char midiHeld[MIDI_PORTS][16][128];
static unsigned midiRefs[FM1_KEYS],bedRefs[128],cloudRefs[128];
static const Firmware *midiFirmware;
static int midiRoom=-1;
static void midi_push(unsigned port,int status,int note,int vel){
 int type=status&240;
 if(port>=MIDI_PORTS||note<0||note>127||vel<0||vel>127)return;
 if(type!=128&&type!=144&&!(type==176&&(note==120||note==123)))return;
 pthread_mutex_lock(&midiLock);
 if(midiWrite-midiRead<512)midiQueue[midiWrite++%512]=(MidiMsg){port,status,note,vel};
 else midiOverflow=true;
 pthread_mutex_unlock(&midiLock);
}
static int midi_fold(int note,int low,int high){
 while(note<low)note+=12;
 while(note>high)note-=12;
 return note-low;
}
static int midi_nearest(V3 eye){
 int target=MIDI_FM;float best=1e9f;
 for(int i=0;i<=MIDI_FM;i++){
  if(i==IN_CUT&&fabsf(in_l(i,eye).z)>1.55f)continue;
  V3 p=i==MIDI_FM?vsub(eye,DEV):in_l(i,eye);
  float half=i==MIDI_FM?BODY_W*.5f:i==IN_SWARM?.24f:i==IN_DRUM?.4f:.48f;
  float dx=fmaxf(fabsf(p.x)-half,0),dz=p.z-(i==MIDI_FM?BODY_D*.30f:i==IN_BED?.10f:0);
  float dist=dx*dx+dz*dz;
  if(dist<best){best=dist;target=i;}
 }
 return target;
}
static void midi_off(unsigned char *held,int note){
 int id=*held;*held=0;
 if(!id)return;
 if(id>=160&&id<224){pwGateOff[id-160]=1;return;}
 if(id<=FM1_KEYS){
  int k=id-1;
  if(midiRefs[k]&&!--midiRefs[k]){
   W.keyBy[k]&=~MIDI_HELD;
   if(!W.keyBy[k]&&W.fw&&W.fw==midiFirmware)scaled_key(k,false,0);
  }
 }else if(id==128){
  if(cloudRefs[note]&&!--cloudRefs[note]&&midiCloudNote==note){
   midiCloudNote=-1;
   for(int n=0;n<128;n++)if(cloudRefs[n])midiCloudNote=n;
  }
 }else if(bedRefs[note]&&!--bedRefs[note]){
  mi_bed_off(128+note);
  if(id<64)midiBedLights&=~(1u<<(id-32));
 }
}
static void midi_release(int port,int ch){
 for(int i=0;i<128;i++)midi_off(&midiHeld[port][ch][i],i);
}
static void midi_clear(void){
 for(int p=0;p<MIDI_PORTS;p++)for(int c=0;c<16;c++)midi_release(p,c);
}
static void midi_event(MidiMsg m,int target){
 int c=m.status&15,n=m.note,v=m.vel;
 if((m.status&240)==176){midi_release(m.port,c);return;}
 unsigned char *held=&midiHeld[m.port][c][n];
 midi_off(held,n);
 if((m.status&240)!=144||!v||roomQuiet)return;
 float vel=v/127.f;
 if(target==IN_CUT){int pad=(n+12)%16;int i=pwMode==1?pwSel:pwBank*16+pad;*held=160+i;pw_play(i,pwFull?127:v,pwMode==1?pad-4:0);return;}
 else if(target==MIDI_FM&&W.fw){
  int k=midi_fold(n,53,79);*held=k+1;
  if(!midiRefs[k]++&&!W.keyBy[k])scaled_key(k,true,v);
  W.keyBy[k]|=MIDI_HELD;W.keyVel[k]=v;
 }else if(target==IN_BED){
  int k=n-48;
  if(!bedRefs[n]++)mi_bed_note(128+n,tuned(n+12*IN.octave),vel);
  *held=64;
  if(k>=0&&k<25){*held=32+k;midiBedLights|=1u<<k;IN.keyLit[k]=1;}
 }else if(target==IN_LOOM){
  mi_loom_strike(tuned(n+12*IN.loomOct),.48f,vel);
  int k=0;for(int i=1;i<12;i++)if(abs(n-LOOM_NOTES[i])<abs(n-LOOM_NOTES[k]))k=i;
  IN.amp[k]=.35f+.65f*vel;IN.hitPos[k]=.48f;
 }else if(target==IN_DRUM){
  if(c==9){int track=panel.track;pulse_pad(16+(n+4)%8,v);panel.track=track;}
  else pulse_pad(midi_fold(n,60,75),v);
 }else if(target==IN_SWARM){
  *held=128;cloudRefs[n]++;midiCloudNote=n;midiCloudDepth=.1f+.4f*vel;
 }
}
static void midi_update(void){
 MidiMsg batch[512];int count=0;
 pthread_mutex_lock(&midiLock);
 while(midiRead!=midiWrite)batch[count++]=midiQueue[midiRead++%512];
 pthread_mutex_unlock(&midiLock);
 if(atomic_exchange(&midiOverflow,false)){midi_clear();return;}
 if(midiRoom!=room_get_env()||midiFirmware!=W.fw||roomQuiet){
  midi_clear();midiRoom=room_get_env();midiFirmware=W.fw;
 }
 if(count){
  int target=midi_nearest(gHeadW);
  for(int i=0;i<count;i++)midi_event(batch[i],target);
 }
}
