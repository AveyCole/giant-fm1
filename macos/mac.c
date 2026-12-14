#define SDL_MAIN_HANDLED
#include "SDL.h"
#include "SDL_opengl.h"
#include "world.h"
#include "gfx.h"
#include "web.h"
#include "canvas.h"
#include "room.h"
#include "hub.h"
#include <dlfcn.h>
#include <unistd.h>
#include <spawn.h>
#include <sys/wait.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
extern char **environ;
extern bool sizing(void),room_key(int);
extern bool desktop_splice_ray(V3,Q4);
extern void desktop_reach(HandIn*,V3,Q4,bool),desktop_grip(HandIn*,V3,Q4,bool,float),desktop_patch(int);
extern int desktop_target(void),test_contacts(void),lock_test(void);
extern float station(int,float);
extern void lock_edit(int,int,int,int,int,int,int);
extern unsigned lock_draw(void);
static char base[2048];
void *mac_cart(const char *name,int flags){
 char file[2304];snprintf(file,sizeof file,"%s../Frameworks/%s",base,name);
 return dlopen(file,flags);
}
bool desktop_fetch(const char *url,const char *path,char *err,int cap){
 if(strncmp(url,"https://thefirmwarehub.com/",27)&&strncmp(url,"https://github.com/",19)){
  snprintf(err,cap,"Unsupported Hub URL");return false;
 }
 char tmp[1024];snprintf(tmp,sizeof tmp,"%s.part",path);
 char *args[]={"curl","-q","-fsSL","--proto","=https","--proto-redir","=https","--max-filesize","67108864","--max-time","70","-o",tmp,"--",(char*)url,NULL};
 int status=0;pid_t pid;
 if(!posix_spawn(&pid,"/usr/bin/curl",NULL,NULL,args,environ)){
  int r;do r=waitpid(pid,&status,0);while(r<0&&errno==EINTR);
  if(r==pid&&status==0&&!rename(tmp,path))return true;
 }
 unlink(tmp);snprintf(err,cap,"Hub download failed");return false;
}
#include "desktop_pad.h"
#ifdef __APPLE__
extern void studioWindow(SDL_Window*);
extern void studioToggle(void);
extern bool studioActive(void);
#else
static void studioWindow(SDL_Window*w){}
static void studioToggle(void){}
static bool studioActive(void){return false;}
#endif
static void sound(void *p,Uint8*buf,int n){world_audio((int16_t*)buf,n/4);}
static DesktopState input;
static float axis(int a){
 float x=input.a[a]/32768.f;
 return fabsf(x)<.17f?0:copysignf(powf((fabsf(x)-.17f)/.83f,1.5f),x);
}
static int fail(const char*why){fprintf(stderr,"%s: %s\n",why,SDL_GetError());SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR,"Giant FM-1",why,NULL);return 1;}
#define KEY(k) keys[SDL_SCANCODE_##k]
#define BTN(b) !!(input.bits&(b))
int main(int argc,char**argv){
 bool test=argc>1&&!strcmp(argv[1],"--test");
 SDL_SetMainReady();SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS,"0");
 if(SDL_Init(SDL_INIT_VIDEO|SDL_INIT_AUDIO|SDL_INIT_GAMECONTROLLER))return fail("SDL initialization failed");
 char *folder=SDL_GetPrefPath("AveyCole","GiantFM1"),*path=SDL_GetBasePath();
 if(!folder||!path||chdir(folder))return fail("Cannot open Application Support folder");
 snprintf(base,sizeof base,"%s",path);SDL_free(path);SDL_free(folder);
 if(!test)freopen("desktop.log","w",stderr);
 SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION,4);SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION,1);
 SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK,SDL_GL_CONTEXT_PROFILE_CORE);
 SDL_GL_SetAttribute(SDL_GL_CONTEXT_FLAGS,SDL_GL_CONTEXT_FORWARD_COMPATIBLE_FLAG);
 SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE,24);SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER,1);
 SDL_Window*w=SDL_CreateWindow("Giant FM-1  /  Chaos Jam",SDL_WINDOWPOS_CENTERED,SDL_WINDOWPOS_CENTERED,1280,720,SDL_WINDOW_OPENGL|SDL_WINDOW_RESIZABLE|(test?SDL_WINDOW_HIDDEN:0));
 if(!w||!SDL_GL_CreateContext(w))return fail("Cannot create OpenGL 4.1 context");
 SDL_GL_SetSwapInterval(test?0:1);
 if(!gfx_init())return fail("Graphics initialization failed. Check desktop.log.");
 gfx_set_encode(true);world_init(".");world_load_size();
 if(test){
  Haptic hp[2]={0}; HandIn h[2]={0};world_update(.016,h,v3(0,1.4,0),qident(),hp);
  int misses=test_contacts()+lock_test();fprintf(stderr,"Contact/lock failures %d\n",misses);
  if(misses)return 3;
 }
 world_debug_insert(0);
 SDL_AudioSpec spec={0};spec.freq=32000;spec.format=AUDIO_S16SYS;spec.channels=2;spec.samples=256;spec.callback=sound;
 SDL_AudioDeviceID dev=SDL_OpenAudioDevice(NULL,0,&spec,NULL,0);
 if(!dev)return fail("Cannot start stereo audio");
 SDL_PauseAudioDevice(dev,0);
 studioWindow(w);SDL_SetWindowMinimumSize(w,720,460);unsigned lastPad=0;float cy=.47f,cx=.5f;bool raised=false;float eyeY=1.38f;bool sharedView=false,pressed=false;bool quit=false,overlay=false,locks=false,old=false,fullscreen=false,wasGrip=false;
 float yaw=0,pitch=station(-1,1.38f),roll=0;
 Uint64 last=SDL_GetPerformanceCounter();int frame=0;
 while(!quit){
  Uint64 now=SDL_GetPerformanceCounter();float dt=fminf(.055f,(now-last)/(float)SDL_GetPerformanceFrequency());last=now;
  SDL_Event e;int wheel=0;bool menuKey=false,cycle=false;int jump=-9;
  if(studio_guest()&&studioActive())studioToggle();
  if(sharedView&&!studio_guest()){sharedView=false;pressed=false;SDL_StopTextInput();}
  while(SDL_PollEvent(&e)){
   if(e.type==SDL_QUIT)quit=true;
   if(sharedView){
    if(e.type==SDL_TEXTINPUT)studio_type(e.text.text,0);
    if(e.type==SDL_MOUSEWHEEL)studio_scroll(-120*e.wheel.y);
    if(e.type==SDL_KEYDOWN){
     int c=e.key.keysym.sym;
     if(c==SDLK_ESCAPE||c==SDLK_TAB){sharedView=false;SDL_StopTextInput();}
     if(c==SDLK_BACKSPACE||c==SDLK_RETURN)studio_type(NULL,c==SDLK_BACKSPACE?1:2);
     if(c==SDLK_F5)studio_home();
     if(c==SDLK_F6)studio_back();
     if(c==SDLK_F7)studio_reload();
    }
    continue;
   }
   if(studioActive()){
    if(e.type==SDL_KEYDOWN&&!e.key.repeat&&e.key.keysym.sym==SDLK_ESCAPE)studioToggle();
    continue;
   }
   if(e.type==SDL_MOUSEWHEEL)wheel+=e.wheel.y;
   if(e.type==SDL_MOUSEMOTION&&(e.motion.state&SDL_BUTTON_RMASK)&&!sizing()&&!overlay&&!locks){yaw-=e.motion.xrel*.004f;pitch-=e.motion.yrel*.004f;}
   if(e.type!=SDL_KEYDOWN||e.key.repeat)continue;
   int k=e.key.keysym.sym;int mod=e.key.keysym.mod;
   if((mod&KMOD_GUI)&&k==SDLK_q){quit=true;continue;}
   if(k==SDLK_RETURN&&(mod&(KMOD_GUI|KMOD_ALT))){fullscreen=!fullscreen;SDL_SetWindowFullscreen(w,fullscreen?SDL_WINDOW_FULLSCREEN_DESKTOP:0);continue;}
   if(sizing()&&room_key((mod&(KMOD_CTRL|KMOD_GUI))&&k==SDLK_v?22:(mod&(KMOD_CTRL|KMOD_GUI))&&k==SDLK_c?3:k))continue;
   if(k==SDLK_ESCAPE){if(overlay||locks)overlay=locks=false;else if(sizing())menuKey=true;else quit=true;continue;}
   if(k==SDLK_m)menuKey=true;
   if(sizing())continue;
   if(k==SDLK_TAB){overlay=locks=false;
    if(studio_guest()){sharedView=!sharedView;if(sharedView)SDL_StartTextInput();else SDL_StopTextInput();}
    else studioToggle();continue;}
   if(k==SDLK_h){overlay=!overlay;locks=false;}
   if(k==SDLK_l){locks=!locks;overlay=false;}
   if(locks){
    lock_edit((k==SDLK_RIGHT)-(k==SDLK_LEFT),(k==SDLK_DOWN)-(k==SDLK_UP),k==SDLK_TAB,(k==SDLK_EQUALS)-(k==SDLK_MINUS),(k==SDLK_SPACE)+2*(k==SDLK_BACKSPACE)+4*(k==SDLK_RETURN),-1,-1);
    continue;
   }
   if(k==SDLK_c)cycle=true;
   if(k>=SDLK_1&&k<=SDLK_6)jump=k-SDLK_1;
   if(k==SDLK_0)jump=-1;
   if(k==SDLK_LEFTBRACKET||k==SDLK_RIGHTBRACKET)desktop_patch(k==SDLK_RIGHTBRACKET?1:-1);
  }
  input=gamePadState(!!(SDL_GetWindowFlags(w)&SDL_WINDOW_INPUT_FOCUS));
  mapDesktopPad(sourceKind,&input.bits,input.a);
  unsigned edge=input.bits&~lastPad;lastPad=input.bits;
  if(edge&32&&!sizing()){overlay=locks=false;
    if(studio_guest()){sharedView=!sharedView;if(sharedView)SDL_StartTextInput();else SDL_StopTextInput();}
    else studioToggle();}
  if(studioActive()){
   HandIn empty[2]={0};Haptic feedback[2];world_update(dt,empty,v3(0,eyeY,0),qmul(qaxis(v3(0,1,0),yaw),qaxis(v3(1,0,0),pitch)),feedback);
   SDL_Delay(12);continue;
  }
  if(sharedView){
   int x,y,w0,h0;SDL_GetWindowSize(w,&w0,&h0);int mouse=SDL_GetMouseState(&x,&y);
   static int px,py;
   if(w0&&h0&&(px!=x||py!=y)){cx=x/(float)w0;cy=y/(float)h0;px=x;py=y;}
   cx=clampf(cx+axis(0)*dt*.7f,0,1);cy=clampf(cy+axis(1)*dt*.9f,0,1);
   bool use=(mouse&SDL_BUTTON_LMASK)||BTN(4096)||input.a[5]>8000;
   if(use||pressed)studio_touch(use?(pressed?2:0):1,cx,cy);pressed=use;
   HandIn none[2]={0};Haptic hp0[2];world_update(dt,none,v3(0,eyeY,0),qident(),hp0);
   SDL_GL_GetDrawableSize(w,&w0,&h0);glViewport(0,0,w0,h0);glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
   M4 id=mtrs(v3(0,0,0),qident(),v3(1,1,1));gfx_begin_eye(id,id,v3(0,0,1));
   gfx_draw(MESH_QUAD,mtrs(v3(0,0,0),qident(),v3(2,2,1)),col(1,1,1,1),studio_texture(),NULL,1);
   glEnable(GL_SCISSOR_TEST);glScissor(cx*w0-3,(1-cy)*h0-3,6,6);glClearColor(.35f,1,.78f,1);glClear(GL_COLOR_BUFFER_BIT);glDisable(GL_SCISSOR_TEST);
   SDL_GL_SwapWindow(w);continue;
  }
  if(edge&16)menuKey=true;
  if(menuKey)overlay=locks=false;
  if(!sizing()&&!menuKey){
   if(!locks&&(edge&4)){overlay=!overlay;locks=false;}
   if(!overlay&&(edge&1)&&input.a[4]>8000)locks=!locks;
   else if(locks){
    if(edge&8192)locks=false;
    else lock_edit(!!(edge&8)-!!(edge&4),!!(edge&2)-!!(edge&1),!!(edge&512)-!!(edge&256),0,!!(edge&4096)+2*!!(edge&16384)+4*!!(edge&32768),-1,-1);
   }else if(!overlay){
    if(edge&16384)cycle=true;
    if(edge&32768)jump=-1;
    if(edge&192)raised=!raised;
    if(edge&8)jump=0;
    if(edge&1)jump=3;
    if(edge&2){static int next; jump=(int[]){1,2,4,5}[next++%4];}
    if(!BTN(8192)&&input.a[5]<8000&&(edge&768))desktop_patch(edge&512?1:-1);
   }
  }
  eyeY+=((raised?1.61f:1.38f)-eyeY)*fminf(1,dt*8);
  int width,height,x,y;SDL_GetWindowSize(w,&width,&height);
  if(!width||!height){SDL_Delay(25);continue;}
  Uint32 mb=SDL_GetMouseState(&x,&y);
  const Uint8*keys=SDL_GetKeyboardState(NULL);bool menu=sizing();
  bool click=(mb&SDL_BUTTON_LMASK)!=0,grip=KEY(F)||BTN(8192);
  bool play=click||KEY(SPACE)||BTN(4096)||axis(SDL_CONTROLLER_AXIS_TRIGGERRIGHT)>.15f;
  if(jump!=-9&&!menu){pitch=station(jump,eyeY);yaw=0;}
  if(!menu&&!overlay&&!locks){
   float speed=input.a[4]>8000?.3f:1; yaw-=dt*speed*2*(axis(2)+KEY(RIGHT)-KEY(LEFT));pitch-=dt*speed*1.6f*(axis(3)+KEY(DOWN)-KEY(UP));
  }
  pitch=fminf(1.44f,fmaxf(-1.52f,pitch));
  V3 eye=v3(0,eyeY,0);Q4 look=qmul(qaxis(v3(0,1,0),yaw),qaxis(v3(1,0,0),menu?-.06f:pitch));
  float u=(float)x/width,v=(float)y/height;
  Q4 aim=look;
  static bool mouseSlice;
  if(click||menu||mouseSlice){
   V3 ray=v3((2*u-1)*tanf(.84f),(1-2*v)*tanf(.84f)*height/width,-1);
   V3 d=vnorm(qrot(look,ray));
   aim=qmul(qaxis(v3(0,1,0),atan2f(-d.x,-d.z)),qaxis(v3(1,0,0),asinf(d.y)));
  }
  HandIn hands[2]={0};Haptic hp[2];HandIn*l=hands,*r=hands+1;
  if(!overlay&&!locks){
   if(!click||menu)mouseSlice=false;
   else if(!mouseSlice&&desktop_splice_ray(eye,aim))mouseSlice=true;
   grip=grip||mouseSlice;
   desktop_reach(r,eye,aim,play);r->tap=play;
   l->menu=menuKey;
   if(menu){
    static int lastX,lastY;static bool pointer;
    int step=(BTN(8)||BTN(2)||KEY(RIGHT)||KEY(DOWN))-(BTN(4)||BTN(1)||KEY(LEFT)||KEY(UP));
    r->stickX=step?step:axis(0);
    if(click||x!=lastX||y!=lastY)pointer=true;
    if(!click&&(fabsf(r->stickX)>.65f||play||KEY(RETURN)))pointer=false;
    lastX=x;lastY=y;
    r->aimPos=eye;r->aimRot=pointer?aim:qaxis(v3(1,0,0),1.8f);
    r->btnLower=!click&&(play||KEY(RETURN));r->trigger=click;
   }else{
    l->valid=true;l->aimRot=l->gripRot=qident();l->aimPos=l->gripPos=v3(0,-5,0);
    l->stickX=axis(0)+KEY(D)-KEY(A);l->stickY=-axis(1)+KEY(W)-KEY(S);
    roll=grip&&wasGrip?roll+dt*2.8f*(KEY(E)-KEY(Q)+BTN(512)-BTN(256))+wheel*.12f:0;wasGrip=grip;
    desktop_grip(r,eye,aim,grip,roll);r->toss=KEY(T)||(BTN(512)&&play);
   }
  }else if(overlay){
   if(click){cx=u;cy=v;}else{cx=clampf(cx+axis(0)*dt*.7f,0,.999f);cy=clampf(cy+axis(1)*dt,0,.999f);}
   if(play&&!old)hub_tap(cx,cy);if(wheel||edge&768)hub_scroll(wheel?wheel>0?1:-1:edge&512?1:-1);
   if(edge&8192)overlay=false;
  }else if(click||wheel)lock_edit(0,0,0,wheel,0,click?u*1024:-1,v*640);
  old=play;if(cycle&&!menu)room_next_env();
  world_height(dt,eye.y,false);world_update(dt,hands,eye,look,hp);
  if(overlay)hub_point(1,cx,cy,true);
  V3 pos;Q4 rot;world_rig(&pos,&rot);eye=vadd(pos,qrot(rot,eye));look=qmul(rot,look);
  SDL_GL_GetDrawableSize(w,&width,&height);if(width<=0||height<=0)continue;
  glViewport(0,0,width,height);glClearColor(.03,.03,.04,1);glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
  float f=.84f,h=atanf(tanf(f)*height/width);
  gfx_begin_eye(mfrustum(-f,f,-h,h,.035f,100),mview(eye,look),eye);world_render();
  if(overlay||locks){
   M4 id=mtrs(v3(0,0,0),qident(),v3(1,1,1));gfx_begin_eye(id,id,v3(0,0,1));glClear(GL_DEPTH_BUFFER_BIT);
   gfx_draw(MESH_QUAD,mtrs(v3(0,0,0),qident(),v3(2,2,1)),col(1,1,1,1),locks?lock_draw():hub_tex(),NULL,1);
  }else if(!menu){
   glEnable(GL_SCISSOR_TEST);glScissor(width/2-2,height/2-2,5,5);glClearColor(.35f,1,.78f,1);glClear(GL_COLOR_BUFFER_BIT);glDisable(GL_SCISSOR_TEST);
  }
  SDL_GL_SwapWindow(w);
  if(test&&++frame==40){fprintf(stderr,"40 frames GL error %d\n",glGetError());quit=true;}
 }
 SDL_CloseAudioDevice(dev);world_pause();releasePad();SDL_Quit();return 0;
}
