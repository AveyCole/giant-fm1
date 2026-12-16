#include <emscripten/threading.h>
#include <emscripten.h>
#include <emscripten/html5.h>
#include <GLES3/gl3.h>
#define API EMSCRIPTEN_KEEPALIVE
void web_frame(void){} unsigned web_tex(void){return 0;}
int web_w(void){return 800;}int web_h(void){return 600;}
void web_touch(int a,float x,float y){}void web_scroll(int x){}void web_type(const char*t,int k){}
void web_back(void){}void web_home(void){}void web_reload(void){}
bool web_take_keys(void){return false;}bool web_loading(void){return false;}
static struct{atomic_uint r,w;int16_t data[16384];} ringWeb;
static void *websound(void *z){
 for(;;){
  unsigned w=ringWeb.w;
  if(w-ringWeb.r>=1536){emscripten_thread_sleep(2);continue;}
  world_audio(ringWeb.data+2*(w%8192),128);ringWeb.w=w+128;
 }
 return NULL;
}
static float az,el=-.35f,webHeight=1.38f;
API void *asset(int i){void *a[]={g_cart_art,g_robot,g_chicken,g_radio,g_potato};return a[i];}
API int launch(void){
 EmscriptenWebGLContextAttributes a;emscripten_webgl_init_context_attributes(&a);a.majorVersion=2;a.alpha=false;a.antialias=false;
 int id=emscripten_webgl_create_context("#stage",&a);
 if(id<=0||emscripten_webgl_make_context_current(id)||!gfx_init())return 0;
 gfx_set_encode(true);world_init("/save");world_load_size();world_debug_insert(0);
 pthread_t th;if(pthread_create(&th,NULL,websound,NULL))return 0;
 return (int)&ringWeb;
}
API void jump(int i){az=0;el=station(i,webHeight);if(i==IN_CUT){W.rigPos=in_w(IN_CUT,v3(0,0,1.34f));el=-.16f;}}
API void note(int i,int on){if(i>=0&&i<27)midi_push(1,on?144:128,i+53,on?99:0);}
API void webmidi(int s,int n,int v){midi_push(0,s,n,v);}
API void releaseNotes(void){midi_clear();}
API void saveKit(void){pw_save_exit();beat_file(true);mix_file(true);layout_auto();}
static float localPose[22],incoming[22];
static Performer guests[4];
API float *jamWeb(int slot){
 if(slot<0)return localPose;
 if(slot>=4)return incoming;
 Performer *a=guests+slot;
 a->seen=incoming[0]>=0;
 if(a->seen){
 a->style=(unsigned)incoming[0]&0xfffff;
 for(int i=0;i<3;i++){
 float *p=incoming+1+i*7;
 a->at[i]=v3(p[0],p[1],p[2]);a->rot[i]=qnorm(((Q4){p[3],p[4],p[5],p[6]}));
 }}
 return incoming;
}
static void roomActors(V3 eye,Q4 look){
 localPose[0]=256|jamTint|(jamLook<<4)|(jamFace<<12)|(jamCoat<<16);
 for(int i=0;i<3;i++){
 V3 v=eye;Q4 q=look;
 if(i){
 HandIn *h=W.hands+i-1;
 if(h->valid&&h->gripPos.y>0){v=h->gripPos;q=h->gripRot;}
 else v=vadd(eye,qrot(look,v3(i==1?-.23f:.23f,-.38f,-.34f)));
 }
 float *p=localPose+1+i*7;
 p[0]=v.x;p[1]=v.y;p[2]=v.z;p[3]=q.x;p[4]=q.y;p[5]=q.z;p[6]=q.w;
 }
 for(int j=0;j<4;j++)if(guests[j].seen){
 Performer a=guests[j];
 float gap=vlen(vsub(eye,a.at[0]));
 V3 shift=qrot(qaxis(v3(0,1,0),yaw_of(look)),vmul(v3((j%2?1:-1)*(.54f+.32f*(j/2)),0,-.44f),fmaxf(0,1-gap/.75f)));
 for(int i=0;i<3;i++)a.at[i]=vadd(a.at[i],shift);
 draw_actor(&a,8);
 }
}
// Browser fingers have no measured approach velocity. Track the union of
// pressed keys so overlapping touches never silence each other or MIDI.
static unsigned webTouchMask;
API int webTouchKey(float u,float v,float aspect){
 if(sizing()||toy||!W.fw)return -1;
 float sx=clampf(1.32f*aspect,.64f,1.115f);
 Q4 look=qmul(qaxis(v3(0,1,0),az),qaxis(v3(1,0,0),el));
 V3 dir=vnorm(qrot(look,v3(u*sx,v*sx/aspect,-1)));
 Q4 aim=qmul(qaxis(v3(0,1,0),atan2f(-dir.x,-dir.z)),qaxis(v3(1,0,0),asinf(clampf(dir.y,-1,1))));
 HandIn probe={0};int old=deskTarget;
 web_reach_hand(&probe,v3(0,webHeight,0),aim,true,1);
 deskTarget=old;
 return giantContact;
}
API void webTouchKeys(unsigned mask){
 enum { SCREEN_HELD=32 };
 if(sizing()||!W.fw)mask=0;
 unsigned diff=webTouchMask^mask;
 for(int k=0;k<FM1_KEYS;k++)if(diff&(1u<<k)){
  if(mask&(1u<<k)){
   if(!W.keyBy[k])scaled_key(k,true,105);
   W.keyBy[k]|=SCREEN_HELD;W.keyVel[k]=105;W.impact[k]=.83f;
  }else{
   W.keyBy[k]&=~SCREEN_HELD;
   if(!W.keyBy[k])scaled_key(k,false,0);
  }
 }
 webTouchMask=mask;
}
API unsigned webPressed(void){
 unsigned keys=0;
 for(int k=0;k<FM1_KEYS;k++)if(W.keyBy[k])keys|=1u<<k;
 return keys;
}
API int drawWeb(int width,int height,float dt,float dx,float dy,float mx,float my,float u,float v,int bits,float spin,float u2,float v2,int second){
 dt=clampf(dt,.001f,.05f);az-=dx;el=clampf(el-dy,-1.49f,1.45f);
 V3 eye=v3(0,webHeight,0);Q4 look=qmul(qaxis(v3(0,1,0),az),qaxis(v3(1,0,0),el));
 if(sizing())look=qmul(qaxis(v3(0,1,0),az),qaxis(v3(1,0,0),-.06f));
 float aspect=(float)width/height;
 float x=atanf(clampf(1.32f*aspect,.64f,1.115f)),y=atanf(tanf(x)/aspect);
 V3 dir=vnorm(qrot(look,v3(u*tanf(x),v*tanf(y),-1)));
 Q4 aim=qmul(qaxis(v3(0,1,0),atan2f(-dir.x,-dir.z)),qaxis(v3(1,0,0),asinf(dir.y)));
 HandIn h[2]={0};Haptic hp[2]={0};bool play=bits&1;
 static bool drag;static float roll;
 if(!play)drag=false;else if(!drag&&!sizing()&&desktop_splice_ray(eye,aim))drag=true;
 desktop_reach(h+1,eye,aim,play);h[1].tap=play;h[0].menu=!!(bits&4);
 if(sizing()){h[1].aimPos=eye;h[1].aimRot=aim;h[1].trigger=play;}
 else{
  h[0].valid=true;h[0].aimRot=h[0].gripRot=qident();h[0].aimPos=h[0].gripPos=v3(0,-5,0);
  // The second contact is the left hand. Keep the movement axes and primary target intact.
  if(second){
   V3 d2=vnorm(qrot(look,v3(u2*tanf(x),v2*tanf(y),-1)));
   Q4 aim2=qmul(qaxis(v3(0,1,0),atan2f(-d2.x,-d2.z)),qaxis(v3(1,0,0),asinf(clampf(d2.y,-1,1))));
   int target=deskTarget;
   web_reach_hand(h,eye,aim2,second==1,0);
   h[0].tap=second==1;
   deskTarget=target;
  }
  h[0].stickX=mx;h[0].stickY=my;h[1].btnLower=!!(bits&8);
  bool grip=drag||(bits&2);roll=grip?roll+dt*spin*2.8f:0;desktop_grip(h+1,eye,aim,grip,roll);h[1].toss=!!(bits&16);
 }
 world_height(dt,eye.y,false);world_update(dt,h,eye,look,hp);
 V3 p;Q4 q;world_rig(&p,&q);eye=vadd(p,qrot(q,eye));look=qmul(q,look);
 glViewport(0,0,width,height);glClearColor(.03,.03,.04,1);glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
 gfx_begin_eye(mfrustum(-x,x,-y,y,.035f,100),mview(eye,look),eye);world_render();roomActors(eye,look);
 return !!W.fw;
}

static char wavPath[256];
API char *wavName(void){return wavPath;}
API int wavAdd(void){
 if(sendLoop.state!=SEND_IDLE||mi_sample_count()>=192)return -2;
 char path[300];snprintf(path,sizeof path,"/save/Pulse/%s",wavPath);
 if(!mi_prepare_hit(path,wavPath))return -1;
 int slot=mi_commit_hit();
 if(slot>=0){pwFile=slot;pwDirty=true;pw_note("WAV ADDED / FILES");}
 return slot;
}





API int pwWeb(int k,int value){
 if(k==0)return pwSel;
 if(k==1)return pwFiles?pwFile:-1;
 if(k==2)return pwEdit;
 if(k==3)return pwPads[pwSel].n;
 if(k==4)return pwPads[pwSel].choke;
 if(k==5)return pwPads[pwSel].loop;
 if(k==6)return pwMode;
 if(k==7)return pwStep;
 if(k==8)return pwShift;
 if(k==9)return pwBank;
 if(k==10)return pwRun;
 if(k==11)return pwLoading;
 if(k==12)return mi_sample_count();
 if(k==13)return pwBpm;
 if(k==14)return pwBounceState;
 if(k==15)return pwSelect;
 if(k==16)return pwRecord;
 if(k==17)return pwCapture;
 if(k==18)return pwSeq;
 if(k==19)return pwBar;
 if(k==20)return pwPage;
 if(k==21)return pwRepeat;
 if(k==22)return pwVolume;
 if(k==23)return pwFiles;
 if(k==24)return pwSongN;
 if(k==25)return pwSongPos;
 if(k==26)return pwPlayingSeq;
 if(k==27)return pwSolo;
 if(k==28)return pwFx;
 if(k==29)return pwEdit>=0?EDIT_COUNT:0;
 if(k==30&&value>=0&&value<16)return pwMode==2?pwBeat[pwSel][pw_slot(value)]!=0:pwPads[pwBank*16+value].n>0;
 if(k==31&&value>=0&&value<16)return pwFlash[pwBank*16+value]>0;
 if(k==32&&value>=0&&value<16)pw_hit(value,110);
 if(k==33&&value>=0&&value<64)pwGateOff[value]=1;
 if(k==34&&value>=0&&(value<=22||value==29))pw_key(value);
 if(k==35&&value>=0&&value<EDIT_COUNT&&!pwFiles&&!pwBounceState){pwEdit=value;pwConfirm=0;pwDirty=true;pwShift=false;}
 if(k==36&&value>=0&&value<3)return (int)roundf(1000*pw_value(24+value));
 if(k>=37&&k<=39&&!pwBounceState)pw_adjust(k-13,clampf(value*.001f,0,1));
 if(k==40&&pwFiles&&mi_has_sample(value)){pwFile=value;pwDirty=true;}
 return 0;
}
API const char *pwLabel(int k){
 static char label[128];
 if(k==0)return pwNote;
 if(k==1)return pw_choke_name(pwPads[pwSel].choke);
 if(k==2)return pwFXNames[pwFx];
 if(k>=10&&k<10+EDIT_COUNT)return pwTitles[k-10];
 if(k>=100&&k<292)return mi_sample_name(k-100);
 if(k>=3&&k<6){
  int j=k-3;
  if(pwEdit<0){
   const char *names[]={"Start","End","Level","Pitch","Filter","Swing"};
   snprintf(label,sizeof label,"%s  %d%%",names[j+3*pwPage],(int)roundf(100*pw_value(j+24)));
  }else{
   PwParam p=pw_param(j);const char *name=pw_description(j);
   if(name)snprintf(label,sizeof label,"%s  %s",p.name,name);
   else snprintf(label,sizeof label,"%s  %d",p.name,p.val);
  }
  return label;
 }
 return "";
}
