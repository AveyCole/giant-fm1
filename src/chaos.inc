// Room events run on the host. Each player owns their sound sources.
enum { REST=0, FLOATING=1, POTATO=2, CLOUDSTORM=4, TINY=8, TILES=16 };
enum { HANDS, CHICKEN, ORB, BRUSH, SPRAY };
static const char *const modes[]={"FREE PLAY","GRAVITY FAILURE","HOT POTATO","SWARMAGEDDON","TINY TROUBLE","THE FLOOR IS MIDI"};
static const char *const toolsFX[]={"HANDS","RUBBER CHICKEN","LOOP GRENADE","RIBBON BRUSH","STEP SPRAY"};
static int toy,chaos,chaosSec,paintHue,paintVoice,toolSeat;
static bool toyVisible,chaosPage,randomDeck,wasDrawing;
static uint32_t chaosEnd;
static unsigned roundSerial,paintID,orbID;
static V3 toyTip,toyBase,orbPos,orbVelocity;
static Q4 toyAim;
static bool orbActive,orbFlying,toyDown,toyArmed;
static float orbAge,paintDelay,tileWait;
static int tileID=-1;
static unsigned lastStep;
static const unsigned palette[]={0x70e6cf,0xff9a50,0xda84ff,0xff577f,0x7eabff,0xffe583};
typedef struct {V3 at;uint8_t color,start,voice;} DotFX;
typedef struct {DotFX dot[60];int n;uint8_t seq,erase,mode;float wait;} Ink;
static Ink art[8];
static ToyWire props[8];
static atomic_int toyNotes[8],squeak,loopCmd,loopPan,loopGain;
static atomic_uint arpCmd;
enum { HOT_BALL=NBALLS-1 };
static int hotCount,hotTotal,hotPrev;
static float hotFlight;
static float hotTime;
static int scaleNote(int n){
 static const int pent[]={0,3,5,7,10};n=n<0?0:n;
 return pitchMask==4095?48+(n/5)*12+pent[n%5]:degree_note(48+scaleRoot,n);
}
static void toyNote(int n){int key=scaleNote(n%15);atomic_store(toyNotes+(n%8),key);}
static void paintNote(int note,int voice){
 int n=(int)clampf(note,0,17);
 atomic_store(toyNotes+n%8,scaleNote(n)|((voice%6)<<8));
}
static atomic_int loopPeaks[32],loopRead;
static float radioLanded,radioYaw;
static void chaosAudio(int16_t *io,int frames){
 enum{LEN=128000};
 static int16_t history[2*LEN],take[2*LEN];
 static int cursor,playing,read,copyLeft,copyAt,arpLeft,arpNext,arpIndex;
 static int timbre[8];static float pos[8],amp[8],on[8],hz[8],slide,level,phase,pan,gain;
 unsigned arp=atomic_exchange(&arpCmd,0);
 if(arp){arpLeft=arp;arpNext=arpIndex=0;}
 int cmd=atomic_exchange(&loopCmd,0);
 if(cmd==1){for(int i=0;i<32;i++)atomic_store(loopPeaks+i,0);copyLeft=LEN;copyAt=cursor;playing=0;read=0;}
 if(cmd==2){copyLeft=playing=0;}
 if(cmd==3){copyLeft=playing=cursor=arpLeft=0;gain=0;level=0;memset(amp,0,sizeof amp);}
 // Copy the oldest audio before it is overwritten, in small bounded chunks.
 for(int k=0;k<frames*8&&copyLeft;k++){
  int dst=LEN-copyLeft--;
  static int peak;
  if(dst%4000==0)peak=0;
  int mag=abs((int)history[copyAt*2])+abs((int)history[copyAt*2+1]);
  if(mag>peak)peak=mag;
  if(dst%4000==3999)atomic_store(loopPeaks+dst/4000,peak);
  take[dst*2]=history[copyAt*2];take[dst*2+1]=history[copyAt*2+1];
  copyAt=(copyAt+1)%LEN;if(!copyLeft)playing=1;
 }
 int pitch=atomic_load(&squeak);
 float freq=pitch?440*exp2f((pitch*.01f-69)/12):0;
 for(int k=0;k<8;k++){
  int key=atomic_exchange(toyNotes+k,0);
  if(key){timbre[k]=(key>>8)%6;key&=255;hz[k]=440*exp2f((key-69)/12.f);amp[k]=1;on[k]=0;pos[k]=0;}
 }
 float targetPan=atomic_load(&loopPan)*.001f,targetGain=atomic_load(&loopGain)*.001f;
 for(int j=0;j<frames;j++){
  if(arpLeft&&arpNext--<=0){toyNote((arpIndex++*2)%14);arpLeft--;arpNext=4000;}
  float v=0;
  for(int k=0;k<8;k++)if(amp[k]>.001f){
   pos[k]+=.00019634954f*hz[k];if(!timbre[k]&&pos[k]>6.283185f)pos[k]-=6.283185f;
   int voice=timbre[k];
   float p=pos[k],a=amp[k],wave;
   static const float decay[]={.99974f,.99988f,.99941f,.99979f,.99984f,.99991f};
   on[k]=fminf(1,on[k]+(voice==4?.0006f:.009f));
   switch(voice){
    case 1:wave=.78f*sinf(p)+.31f*a*sinf(2.73f*p);break;
    case 2:wave=sinf(p+.72f*a*sinf(2*p))+.13f*a*sinf(3*p);break;
    case 3:wave=.88f*sinf(.5f*p)+.24f*sinf(p);break;
    case 4:wave=.85f*sinf(p+.08f*sinf(p*.014f))+.085f*sinf(p*2);break;
    case 5:wave=.63f*sinf(p)+.24f*a*sinf(p*4.1f)+.14f*sinf(2*p);break;
    default:wave=sinf(p)+.25f*sinf(p*2);
   }
   v+=wave*a*on[k]*2450;
   amp[k]*=decay[voice];
  }
  if(pitch)slide=slide<1?freq:slide+.003f*(freq-slide);
  level+=((pitch?1.f:0)-level)*.003f;
  phase+=slide*.00019634954f;if(phase>6.283185f)phase-=6.283185f;
  v+=level*3100*(sinf(phase+.72f*sinf(phase*2))+.23f*sinf(phase*3));
  gain+=((playing?targetGain:0)-gain)*.002f;pan+=(targetPan-pan)*.002f;
  float edge=fminf(1,fminf(read,LEN-1-read)/384.f);
  for(int c=0;c<2;c++){
   int j2=2*j+c;
   float live=clampf(io[j2]+v,-31000,31000);
   history[2*cursor+c]=(int16_t)live;
   float echo=playing?take[2*read+c]*edge*gain*(1+(c?pan:-pan)*.65f):0;
   io[j2]=(int16_t)clampf(live+echo,-31000,31000);
  }
  cursor=(cursor+1)%LEN;if(playing)read=(read+1)%LEN;
 }
 atomic_store(&loopRead,read);
}
static bool radioRelease,hotWaiting;
static V3 hotPlace;
static float hotYaw;
static uint8_t eventRequest,requestSeq,lastRequest[8];
static uint32_t requestUntil;
static const char *eventLabel(void){
 if(!chaos)return modes[0];
 for(int i=0;i<5;i++)if(chaos==(1<<i))return modes[i+1];
 return "MIXED EVENTS";
}
static void beginEvent(int mask){
 if((chaos^mask)&POTATO)roundSerial++;
 chaos=mask;chaosEnd=jam_now()+30000;chaosSec=randomDeck&&mask?30:0;
 if(!(mask&POTATO))hotWaiting=false;
}
static void chooseEffects(int k){
 if(k==6){
  randomDeck=!randomDeck;
  if(randomDeck){
   int bit=1<<(jam_now()%5);
   if(bit==chaos)bit=bit==TILES?1:bit<<1;
   beginEvent(bit);
  }else chaosSec=0;
 }else{
  randomDeck=false;
  beginEvent(k?chaos^(1<<(k-1)):0);
 }
}
static void toyReset(void){
 toy=0;toyArmed=toyDown=orbActive=orbFlying=false;
 memset(art,0,sizeof art);memset(props,0,sizeof props);
 paintID++;atomic_store(&squeak,0);atomic_store(&loopCmd,3);
 atomic_store(&arpCmd,0);for(int i=0;i<8;i++)atomic_store(toyNotes+i,0);
}
static void chaosChoice(int k){
 if(k<=6){
  if(pt.seed)return;
  if(jamState==3&&!is_room_host()){
   eventRequest=k+1;if(!++requestSeq)requestSeq=1;requestUntil=jam_now()+550;
  }else chooseEffects(k);
 }else if(k<=10){
  toy=k-6;if(toy==ORB)mallet_away(1);toyArmed=toyDown=false;atomic_store(&squeak,0);
 }else if(k==12){paintHue=(paintHue+1)%6;return;}
 else if(k==13){paintID++;memset(art+toolSeat,0,sizeof(Ink));}
 else if(k==14){orbActive=orbFlying=false;atomic_store(&loopCmd,2);}
 else if(k==11){toy=0;toyArmed=toyDown=false;atomic_store(&squeak,0);}
}
static void addInk(Ink *ink,V3 p,int color,bool start,int mode,int voice){
 if(ink->n==60){memmove(ink->dot,ink->dot+1,59*sizeof(DotFX));ink->n--;}
 ink->dot[ink->n++]=(DotFX){p,color,(start?1:0)|(mode==SPRAY?2:0),voice%6};
 ink->seq++;
}
static V3 toyAt(ToyWire m){return v3(m.x*.001f,m.y*.001f,m.z*.001f);}
static V3 loopAt(ToyWire m){return v3(m.ox*.08f,m.oy*.04f,m.oz*.08f);}
static void readToy(int i,ToyWire m){
 Ink *ink=art+i;
 if(ink->erase!=(m.erase&31)){memset(ink,0,sizeof *ink);ink->erase=m.erase&31;}
 int id=m.kind&7;
 if((id==BRUSH||id==SPRAY)&&ink->seq!=m.seq){
  V3 p=toyAt(m);
  addInk(ink,p,((m.kind>>3)&7)%6,(m.kind&64)||!ink->n||vlen(vsub(ink->dot[ink->n-1].at,p))>.56f,id,m.erase>>5);
 }
 ink->seq=m.seq;props[i]=m;
}
static void chaosNet(SceneFrame *frame,SceneFrame *rx,uint32_t *times,bool host){
 if(!host&&times[0]){
  chaos=rx[0].event&31;randomDeck=(rx[0].event&32)!=0;chaosSec=rx[0].remaining;
  roundSerial=rx[0].serial;hotTotal=rx[0].count;
 }
 if(!host&&!times[0]){chaos=0;randomDeck=false;}
 if(host)for(int i=1;i<8;i++){
  if(!times[i]){lastRequest[i]=0;continue;}
  if(!(rx[i].event&128))continue;
  int cmd=rx[i].event&127;
  if(cmd<1||cmd>7||lastRequest[i]==rx[i].serial)continue;
  lastRequest[i]=rx[i].serial;
  if(!pt.seed)chooseEffects(cmd-1);
 }
 for(int i=0;i<8;i++)if(i!=toolSeat){
  ToyWire m=host?(times[i]?rx[i].toy[i]:(ToyWire){0}):(times[0]?rx[0].toy[i]:(ToyWire){0});
  readToy(i,m);
 }
 (void)frame;
}
static void chaosSend(SceneFrame *f){
 memcpy(f->toy,props,sizeof props);f->event=chaos|(randomDeck?32:0);f->remaining=chaosSec;f->serial=roundSerial;f->count=hotTotal;
 if(!is_room_host()){
  f->event=eventRequest&&(int32_t)(requestUntil-jam_now())>0?128|eventRequest:0;
  f->serial=requestSeq;
 }
}
static void chaosClock(float dt){
 static int lastEnv=-1,lastMode=-1;
 int me=jamState==3&&!is_room_host()?roomSeat:0;
 if(me<0||me>7)me=0;
 int mode=jamState==3?jamMode:0;
 if(lastMode!=mode||toolSeat!=me||lastEnv!=room_get_env()){
  if(lastMode>=0)toyReset();
  if((lastMode!=mode||toolSeat!=me)&&!(mode&&is_room_host()&&lastMode==0)){randomDeck=false;chaos=0;hotWaiting=false;eventRequest=0;memset(lastRequest,0,sizeof lastRequest);}
  toolSeat=me;lastMode=mode;lastEnv=room_get_env();tileID=-1;
 }
 if(randomDeck&&(!mode||is_room_host())){
  int left=(int32_t)(chaosEnd-jam_now());
  if(chaos&&left<=0){int next=1<<(jam_now()%5);beginEvent(next==chaos?(next==TILES?1:next<<1):next);}
  else chaosSec=chaos?(left+999)/1000:0;
 }
 float dest=(chaos&TINY)?.55f:1;
 miniScale+=clampf(dest-miniScale,-dt*.37f,dt*.37f);
 lowGravity=(chaos&FLOATING);
}
static int tileIndex(V3 p){
 int x=(int)floorf(p.x/.65f)+6,z=(int)floorf(p.z/.65f)+6;
 return x>=0&&x<12&&z>=0&&z<12?x+12*z:-1;
}
static int tileNote(int idx){return (idx%12+3*(idx/12))%15;}
static void chaosTick(float dt,HandIn raw,Q4 view,Haptic *out){
 dt=clampf(dt,0,.06f);
 int me=toolSeat;toyVisible=raw.valid;
 if((chaos&TILES)){
  int idx=tileIndex(gHeadW);tileWait-=dt;
  if(idx>=0&&idx!=tileID&&tileWait<=0){tileID=idx;toyNote(tileNote(idx));tileWait=.13f;}
 }else tileID=-1;
 static int lastChaos;
 if((chaos&FLOATING)&&!(lastChaos&FLOATING)&&!me){
  for(int i=0;i<NBALLS;i++){
   Ball *b=W.balls+i;
   if(b->state!=BALL_BOWL||(i==HOT_BALL&&(chaos&POTATO)))continue;
   b->state=BALL_THROWN;b->p=ball_home(i);b->hand=-1;b->rest=0;
   b->hv=v3(-.48f+.19f*i,1.02f+.08f*i,.39f+.14f*sinf(i*2));
  }
 }
 static unsigned hotRound;
 if(!me&&(!(chaos&POTATO)||!(lastChaos&POTATO)||hotRound!=roundSerial)){
  hotWaiting=false;
  if((chaos&POTATO)&&W.balls[HOT_BALL].state!=BALL_HELD&&!mirrored_ball(HOT_BALL)){
   V3 fwd=qrot(view,v3(0,0,-1));float len=hypotf(fwd.x,fwd.z);
   if(len<.01f){fwd=v3(0,0,-1);len=1;}
   hotYaw=atan2f(-fwd.x,-fwd.z);
   hotPlace=vadd(gHeadW,v3(fwd.x*.43f/len,-.135f,fwd.z*.43f/len));
   hotPlace.y=fmaxf(.32f,hotPlace.y);
   touch_ball(HOT_BALL);hotWaiting=true;
  }
  hotRound=roundSerial;hotCount=hotTotal=0;hotPrev=-1;hotTime=hotFlight=0;
 }
 if((chaos&POTATO)&&!me){
  int state=W.balls[HOT_BALL].state;
  int owner=state==BALL_HELD?0:-1;
  bool flying=state==BALL_THROWN;
  if(jamState==3){
   SharedProp ball=sceneTx.prop[SJ_BALL+HOT_BALL];
   owner=ball.held==1&&ball.owner<8?ball.owner:-1;
   flying=ball.held==2;
  }
  if(hotWaiting){
   Ball *b=W.balls+HOT_BALL;
   if(owner>=0||state==BALL_HELD||mirrored_ball(HOT_BALL))hotWaiting=false;
   else{
    hotPlace.y=fmaxf(.32f,gHeadW.y-.135f);
    V3 at=hotPlace,local=to_dev(at);
    if(fabsf(local.x)<BODY_W*.5f+.08f&&fabsf(local.z)<BODY_D*.5f+.08f&&local.y<.16f){
     at.x=gHeadW.x-.20f*sinf(hotYaw);at.z=gHeadW.z-.20f*cosf(hotYaw);at.y=gHeadW.y-.048f;
    }
    b->state=BALL_THROWN;b->hand=-1;b->p=at;b->hv=v3(0,0,0);b->rest=0;
   }
  }
  if(owner>=0){
   if(hotPrev>=0&&hotFlight>=.06f&&hotFlight<=3.f){
    if(hotTotal<255)hotTotal++;
    hotCount++;toyNote((hotCount*2)%14);hotTime=4;
   }
   hotPrev=owner;hotFlight=0;
  }else if(flying)hotFlight+=dt;
  else{hotPrev=-1;hotFlight=0;}
  if(hotCount&&((hotTime-=dt)<=0||hotCount>=5)){
   atomic_store(&arpCmd,hotCount+3);hotCount=0;
  }
 }
 lastChaos=chaos;
 Ink *ink=art+me;
 V3 dir=qrot(raw.aimRot,v3(0,0,-1));
 bool down=raw.valid&&(raw.trigger>(toyDown?.34f:.63f)||raw.tap);
 if(raw.valid&&!down)toyArmed=true;
 down=down&&toyArmed;
 if(raw.valid){
  toyBase=raw.aimPos;toyAim=raw.aimRot;
  toyTip=vadd(toyBase,vmul(dir,toy==BRUSH?.57f:.34f));
 }
 if(toy==CHICKEN&&down){
  float pitch=clampf(63+dir.y*18+8*(toyBase.y-gHeadW.y),38,87);
  if(pitchMask!=4095)pitch=tuned((int)roundf(pitch));
  atomic_store(&squeak,(int)(pitch*100));
 }else atomic_store(&squeak,0);
 if(toy==ORB&&down&&!toyDown){
  atomic_store(&loopCmd,1);orbActive=orbFlying=true;orbAge=0;orbPos=toyTip;radioYaw=atan2f(-dir.x,-dir.z)-.39f;
  orbVelocity=vadd(vmul(dir,4.3f),v3(0,1.75f,0));orbID++;toy=HANDS;radioRelease=true;
  buzz(out+1,.5f,.04f);
 }
 if(orbActive){
  if(orbFlying){
   orbAge+=dt;orbVelocity.y-=dt*6.8f;
   V3 next=vadd(orbPos,vmul(orbVelocity,dt));
   if(next.y<.29f||orbAge>1.45f||room_box_hits(next,qident(),v3(.09f,.09f,.09f),1)){
    radioLanded=W.clock;orbFlying=false;orbPos.y=fmaxf(.29f,orbPos.y);
   }else orbPos=next;
  }
  V3 relative=qrot(qconj(view),vsub(orbPos,gHeadW));
  float len=vlen(relative);
  atomic_store(&loopPan,(int)(1000*relative.x/fmaxf(len,.1f)));
  atomic_store(&loopGain,(int)(620/(1+.16f*len)));
 }
 paintDelay-=dt;
 bool painting=down&&(toy==BRUSH||toy==SPRAY);
 if(painting){
  if(toy==SPRAY){
   float dist=.5f;
   for(;dist<5.5f;dist+=.095f)if(room_box_hits(vadd(toyBase,vmul(dir,dist)),qident(),v3(.04f,.04f,.04f),1))break;
   toyTip=vadd(toyBase,vmul(dir,dist-.09f));toyTip.y=clampf(toyTip.y,.12f,2.9f);
  }
  if(paintDelay<=0&&(!wasDrawing||!ink->n||vlen(vsub(ink->dot[ink->n-1].at,toyTip))>(toy==BRUSH?.044f:.14f))){
   int height=(int)clampf(toyTip.y*4,0,12);
   bool changed=!wasDrawing||!ink->n||height!=(int)clampf(ink->dot[ink->n-1].at.y*4,0,12);
   addInk(ink,toyTip,paintHue,!wasDrawing,toy,paintVoice);paintDelay=toy==BRUSH?.067f:.14f;
   if(toy==BRUSH&&changed)paintNote(height+paintHue,paintVoice);
  }
 }
 wasDrawing=painting;toyDown=down;
 unsigned step=(unsigned)(W.clock*6);
 if(step!=lastStep){
  lastStep=step;int notes=0;
  for(int j=0;j<ink->n;j++)if(ink->dot[j].start&2)notes++;
  if(notes){
   int pick=step%notes;
   for(int j=0;j<ink->n;j++)if((ink->dot[j].start&2)&&!pick--){
    paintNote((int)(ink->dot[j].at.y*4)+ink->dot[j].color,ink->dot[j].voice);break;
   }
  }
 }
 static float chordRest;
 chordRest-=dt;
 if(chordRest<=0)for(int i=0;i<8&&chordRest<=0;i++){
  Ink *r=art+i;
  for(int j=0;j<r->n&&chordRest<=0;j++){
   DotFX pt=r->dot[j];if(pt.start&2)continue;
   for(int hand=0;hand<2;hand++)if(W.hands[hand].valid){
    V3 tip=W.empty[hand]?finger(W.hands+hand):W.tip[hand];
    if(vlen(vsub(pt.at,tip))<.085f&&vlen(vsub(W.tip[hand],W.prevTip[hand]))>.004f){
     paintNote((int)clampf(pt.at.y*4,0,12)+pt.color,pt.voice);chordRest=.14f;buzz(out+hand,.18f,.02f);break;
    }
   }
  }
 }
 ToyWire m={0};
 V3 pt=(toy>=BRUSH&&ink->n)?ink->dot[ink->n-1].at:toyTip;
 m.x=clampf(pt.x,-16,16)*1000;m.y=clampf(pt.y,-16,16)*1000;m.z=clampf(pt.z,-16,16)*1000;
 m.seq=ink->seq;m.erase=(paintID&31)|(paintVoice<<5);
 m.kind=toy|(paintHue<<3)|(toyDown?128:0);
 if(toy>=BRUSH&&ink->n&&(ink->dot[ink->n-1].start&1))m.kind|=64;
 if(orbActive){m.ox=clampf(orbPos.x*12.5f,-127,127);m.oz=clampf(orbPos.z*12.5f,-127,127);m.oy=clampf(orbPos.y*25,1,255);}
 props[me]=m;
}
static void toyBall(V3 p,float r,unsigned c){
 gfx_draw(MESH_SPHERE,mtrs(p,qident(),v3(r,r,r)),hexcol(c,1),0,NULL,.64f);
}
#include "chicken.inc"
// One dynamic batch shared by both eyes. Taper each mote near the viewer.
static void stormDraw(void){
 enum { COUNT=1080 };
 static GfxVtx v[COUNT*6];
 static uint32_t idx[COUNT*24];
 static int mesh=-1;
 static float last=-1;
 if(mesh<0||last!=W.clock){
  const unsigned tri[]={0,2,3,0,3,4,0,4,5,0,5,2,1,3,2,1,4,3,1,5,4,1,2,5};
  for(int i=0;i<COUNT;i++){
   float f=i*.618034f; f-=floorf(f);
   float t=W.clock, phase=i*1.78343f;
   float a=phase+t*(.31f+.24f*f)+.25f*sinf(t+i);
   float x=cosf(a),z=sinf(a),r=.18f+3.65f*sqrtf(f)+.29f*sinf(i*1.72f+t);
   float y=1.49f+1.27f*sinf(i*2.7239f+t*.76f+.42f*sinf(3*a));
   V3 p=v3(r*x,y,r*z);
   float size=(.011f+.012f*(.5f+.5f*cosf(i*2.17f+t*3)))*clampf((vlen(vsub(p,gHeadW))-.48f)*1.7f,0,1);
   Col c=hexcol(palette[i%6],1);
   V3 axis[]={v3(-z,.17f*cosf(i*2.7239f+t*.76f),x),v3(x,0,z),v3(0,1,0)};
   for(int k=0;k<6;k++){
    V3 n=vmul(axis[k/2],(k&1)?-1:1);
    V3 q=vadd(p,vmul(n,size*(k==1?4:k==0?1.4f:1)));
    float b=k==1?.23f:1;
    v[i*6+k]=(GfxVtx){{q.x,q.y,q.z},{n.x,n.y,n.z},{0,0},{c.r*b,c.g*b,c.b*b,0}};
   }
   if(mesh<0)for(int j=0;j<24;j++)idx[i*24+j]=6*i+tri[j];
  }
  if(mesh<0)mesh=gfx_mesh_create(v,COUNT*6,idx,COUNT*24);
  else gfx_mesh_sub(mesh,0,v,COUNT*6);
  last=W.clock;
 }
 if(mesh>=0)gfx_draw(mesh,mtrs(v3(0,0,0),qident(),v3(1,1,1)),col(1,1,1,1),0,NULL,.97f);
}
#include "radio.inc"
#include "potato.inc"
static void chaosDraw(void){
 if((chaos&CLOUDSTORM))stormDraw();
 if((chaos&TILES))for(int i=0;i<144;i++){
  V3 p=v3((i%12-5.5f)*.65f,.012f,(i/12-5.5f)*.65f);
  if(vlen(vsub(p,gHeadW))>4.5f)continue;
  Col c=hexcol(palette[tileNote(i)%6],1);
  gfx_draw(MESH_BOX,mtrs(p,qident(),v3(.61f,.012f,.61f)),c,0,NULL,i==tileID?.95f:.09f);
 }
 for(int i=0;i<8;i++){
  ToyWire m=props[i];int id=m.kind&7;V3 p=toyAt(m);
  if(m.oy){
   V3 orb=i==toolSeat?orbPos:loopAt(m);
   bool mine=i==toolSeat;
   float f=mine?(orbFlying?0:clampf((W.clock-radioLanded)*2.8f,0,1)):1;
   float spin=mine?orbAge*6.f*(1-f)*(1-f):0;
   float level=mine?fminf(1,atomic_load(loopPeaks+atomic_load(&loopRead)/4000)/6800.f):.35f;
   Q4 turn=qmul(qaxis(v3(0,1,0),(mine?radioYaw:0)+spin),qaxis(v3(1,0,0),-.36f));
   loopRadio(orb,turn,1.42f+1.07f*f*f*(3-2*f),level);
  }
  Ink *ink=art+i;
  for(int j=0;j<ink->n;j++){
   DotFX dot=ink->dot[j];unsigned color=palette[dot.color%6];
   if(!j||dot.start)toyBall(dot.at,(dot.start&2)?.061f:.032f,color);
   else draw_beam(ink->dot[j-1].at,dot.at,hexcol(color,1),.018f,.86f);
  }
  if(!id||id>SPRAY)continue;
  if(i==toolSeat){p=toyTip;if(!toyVisible)continue;}
  Q4 q=i==toolSeat?toyAim:performers[i].rot[2];
  if(id==CHICKEN)musicBird(p,q,m.kind&128);
  if(id==ORB&&!m.oy)loopRadio(p,qmul(q,qaxis(v3(0,1,0),-.42f)),1.42f,0);
  if(i==toolSeat&&id>=BRUSH){
   V3 handle=vadd(toyBase,qrot(q,v3(0,0,-.16f)));
   draw_beam(handle,vadd(handle,qrot(q,v3(0,0,-.18f))),hexcol(0xd5ad72,1),.024f,.4f);
   draw_beam(vadd(handle,qrot(q,v3(0,0,-.18f))),p,hexcol(palette[paintHue],1),.005f,.7f);
   toyBall(p,.049f,palette[paintHue]);
  }
 }
}
static void chaosBanner(void){
 if(!chaos&&(!toy||toy==CHICKEN)&&!randomDeck)return;
 static unsigned tex;static char prev[100];char line[100];
 if(toy==CHICKEN){
  if(randomDeck)snprintf(line,sizeof line,"%s  %02d",eventLabel(),chaosSec);
  else snprintf(line,sizeof line,"%s",eventLabel());
 }
 else if(randomDeck)snprintf(line,sizeof line,"%s  %02d   /   %s",eventLabel(),chaosSec,toolsFX[toy]);
 else snprintf(line,sizeof line,"%s   /   %s",eventLabel(),toolsFX[toy]);
 if(!tex||strcmp(prev,line)){
  strcpy(prev,line);static uint32_t px[640*52];Canvas c={px,640,52};cv_clear(&c,rgb(0x11222a));
  cv_text(&c,line,320,11,2,rgb(0x82f1ce),1);
  if(!tex)tex=gfx_tex_create(640,52,px,false);else gfx_tex_update(tex,640,52,px);
 }
 V3 p=vadd(gHeadW,qrot(pt.head,v3(0,.29f,-1.16f)));
 gfx_draw(MESH_QUAD,mtrs(p,pt.head,v3(.6f,.049f,1)),col(1,1,1,1),tex,NULL,1);
}

