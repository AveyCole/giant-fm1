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
API int drawWeb(int width,int height,float dt,float dx,float dy,float mx,float my,float u,float v,int bits,float spin){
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
  h[0].stickX=mx;h[0].stickY=my;h[1].btnLower=!!(bits&8);
  bool grip=drag||(bits&2);roll=grip?roll+dt*spin*2.8f:0;desktop_grip(h+1,eye,aim,grip,roll);h[1].toss=!!(bits&16);
 }
 world_height(dt,eye.y,false);world_update(dt,h,eye,look,hp);
 V3 p;Q4 q;world_rig(&p,&q);eye=vadd(p,qrot(q,eye));look=qmul(q,look);
 glViewport(0,0,width,height);glClearColor(.03,.03,.04,1);glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
 gfx_begin_eye(mfrustum(-x,x,-y,y,.035f,100),mview(eye,look),eye);world_render();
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
