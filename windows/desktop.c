#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <xinput.h>
#include <mmsystem.h>
#include <GL/gl.h>
#include <stdio.h>
#include "world.h"
#define SDL_MAIN_HANDLED
#include "desktop_pad.h"
#include "gfx.h"
#include "room.h"
extern int loadGL(void);
extern void monitorView(V3*,Q4*);
extern bool sizing(void);
extern void desktop_patch(int);
extern void desktop_reach(HandIn*,V3,Q4,bool);
#include "web.h"
extern bool monitorFocus,monitorFailed;
#include "hub.h"
extern float station(int,float);
extern int test_contacts(void),desktop_target(void);
extern bool desktop_splice_ray(V3,Q4);
extern void desktop_grip(HandIn*,V3,Q4,bool,float);
extern void desktop_report(void);
static bool catalog,lockOpen;
static int wheelLocks;
extern int lock_test(void);
extern void lock_edit(int,int,int,int,int,int,int);
extern unsigned lock_draw(void);
static int pages;
extern void panelDraw(int,int,float,float,unsigned),monitorChar(int),monitorClose(void);
extern int monitorSerial(void);
static volatile LONG running=1;
static volatile LONG peak;
extern void midi_enable_windows(int);
#include "audio_queue.h"
static AudioQueue playback;
static HANDLE refill;
static SDL_AudioDeviceID output;
static atomic_uint callbacks;
static void pull_audio(void *unused,Uint8 *data,int bytes){
 queue_read(&playback,(int16_t*)data,bytes/4);
 atomic_fetch_add_explicit(&callbacks,1,memory_order_relaxed);
 SetEvent(refill);
}
static void mix_audio(int16_t *pcm,int frames){
 world_audio(pcm,frames);
 int m=0;
 for(int k=0;k<2*frames;k++)if(abs(pcm[k])>m)m=abs(pcm[k]);
 if(m>peak)peak=m;
}
#include "endpoint.inc"
static DWORD WINAPI sound(void *p){
 SetThreadPriority(GetCurrentThread(),THREAD_PRIORITY_HIGHEST);
 while(running&&queue_fill(&playback,mix_audio)){}
 SDL_PauseAudioDevice(output,0);
 while(running){
  if(!queue_fill(&playback,mix_audio))WaitForSingleObject(refill,10);
 }
 return 0;
}
static HANDLE open_audio(void){
 SDL_AudioSpec spec={0},got={0};
 spec.freq=32000;spec.format=AUDIO_S16SYS;spec.channels=2;
 spec.samples=256;spec.callback=pull_audio;
 refill=CreateEvent(NULL,FALSE,FALSE,NULL);
 if(!refill)return NULL;
 opened=CreateEvent(NULL,TRUE,FALSE,NULL);
 HANDLE native=opened?CreateThread(NULL,0,native_audio,NULL,0,NULL):NULL;
 if(native){
  WaitForSingleObject(opened,INFINITE);
  if(nativeReady){fprintf(stderr,"Native WASAPI active\n");return native;}
  WaitForSingleObject(native,INFINITE);CloseHandle(native);
 }
 if(opened)CloseHandle(opened);
 // Prefer shared-mode WASAPI. Keep SDL's fallback for legacy endpoints.
 const char *drivers[]={"wasapi","directsound","winmm"};
 for(int i=0;i<3&&!output;i++){
  SDL_SetHintWithPriority(SDL_HINT_AUDIODRIVER,drivers[i],SDL_HINT_OVERRIDE);
  if(SDL_InitSubSystem(SDL_INIT_AUDIO))continue;
  output=SDL_OpenAudioDevice(NULL,0,&spec,&got,0);
  if(!output)SDL_QuitSubSystem(SDL_INIT_AUDIO);
 }
 if(!output){fprintf(stderr,"Audio unavailable: %s\n",SDL_GetError());CloseHandle(refill);return NULL;}
 queue_init(&playback,512);
 fprintf(stderr,"Audio %s, %d Hz, %d frames, 32 ms reserve\n",SDL_GetCurrentAudioDriver(),got.freq,got.samples);
 HANDLE worker=CreateThread(NULL,0,sound,NULL,0,NULL);
 if(!worker){SDL_CloseAudioDevice(output);SDL_QuitSubSystem(SDL_INIT_AUDIO);CloseHandle(refill);}
 return worker;
}
static void close_audio(HANDLE worker){
 running=0;
 if(!worker)return;
 SetEvent(refill);WaitForSingleObject(worker,INFINITE);
 if(nativeReady){audio_report();CloseHandle(worker);CloseHandle(opened);CloseHandle(refill);return;}
 SDL_CloseAudioDevice(output);
 fprintf(stderr,"Audio callbacks %u, mixer underruns %u, final reserve %u frames\n",
         atomic_load(&callbacks),atomic_load(&playback.gaps),atomic_load(&playback.target));
 CloseHandle(worker);CloseHandle(refill);SDL_QuitSubSystem(SDL_INIT_AUDIO);
}
static void fullscreen(HWND w){
 static WINDOWPLACEMENT saved={sizeof saved};
 static DWORD style;
 if(!style){
  MONITORINFO info={sizeof info};
  if(!GetWindowPlacement(w,&saved)||!GetMonitorInfo(MonitorFromWindow(w,MONITOR_DEFAULTTONEAREST),&info))return;
  style=GetWindowLong(w,GWL_STYLE)&~WS_VISIBLE;
  SetWindowLong(w,GWL_STYLE,GetWindowLong(w,GWL_STYLE)&~WS_OVERLAPPEDWINDOW);
  RECT r=info.rcMonitor;SetWindowPos(w,HWND_TOP,r.left,r.top,r.right-r.left,r.bottom-r.top,SWP_FRAMECHANGED|SWP_NOOWNERZORDER);
 }else{
  SetWindowLong(w,GWL_STYLE,style|(GetWindowLong(w,GWL_STYLE)&WS_VISIBLE));style=0;
  SetWindowPlacement(w,&saved);
  SetWindowPos(w,NULL,0,0,0,0,SWP_FRAMECHANGED|SWP_NOMOVE|SWP_NOSIZE|SWP_NOZORDER|SWP_NOACTIVATE);
 }
}
extern bool room_key(int);
extern bool desk_keyboard_near(V3,Q4),desk_keyboard_touch(void);
static bool deskTyping,deskNear,escapeConsumed;
static void desk_focus(HWND win,bool on){
 if(on==deskTyping)return;
 deskTyping=on;
 SetWindowTextA(win,on?"Studio PC   |   Keyboard active   |   Esc to walk":"Giant FM-1   |   Click the PC to type   |   Tab browser   |   M menu");
}
static bool game_key(int k){
 return !deskTyping||k==VK_LBUTTON||k==VK_RBUTTON||k==VK_TAB||k==VK_ESCAPE;
}
static LRESULT CALLBACK proc(HWND w,UINT m,WPARAM a,LPARAM b){
 if(m==WM_KILLFOCUS){desk_focus(w,false);escapeConsumed=false;}
 if(m==WM_KEYUP&&a==VK_ESCAPE)escapeConsumed=false;
 if(m==WM_KEYDOWN&&a==VK_ESCAPE&&deskTyping){desk_focus(w,false);escapeConsumed=true;return 0;}
 if(m==WM_KEYDOWN&&a==VK_F8&&deskNear&&!(b&(1L<<30))){desk_focus(w,!deskTyping);return 0;}
 if(m==WM_CHAR&&deskTyping&&(a<32&&a!=8&&a!=13))return 0;
 if(m==WM_CHAR&&!deskTyping&&room_key((int)a))return 0;
 if(m==WM_SYSKEYDOWN&&a==VK_RETURN&&(b&(1L<<29))){if(!(b&(1L<<30)))fullscreen(w);return 0;}
 if(m==WM_SYSCHAR&&a==VK_RETURN)return 0;
 if(catalog&&m==WM_MOUSEWHEEL){pages+=GET_WHEEL_DELTA_WPARAM(a)>0?-1:1;return 0;}
 if(lockOpen&&m==WM_MOUSEWHEEL){wheelLocks+=GET_WHEEL_DELTA_WPARAM(a)/120;return 0;}
 if((monitorFocus||deskTyping)&&m==WM_CHAR){if(studio_guest()){char t[2]={(char)a,0};if(a>=32&&a<=126)studio_type(t,0);else if(a==8||a==13)studio_type(NULL,a==8?1:2);}else monitorChar((int)a);return 0;}
 if((monitorFocus||deskTyping)&&m==WM_MOUSEWHEEL){studio_scroll(-GET_WHEEL_DELTA_WPARAM(a));return 0;}
 if(m==WM_CLOSE){running=0;return 0;}return DefWindowProc(w,m,a,b);
}
static float axis(int v){float x=v/32768.f;return fabsf(x)<.17f?0:copysignf(powf((fabsf(x)-.17f)/.83f,1.5f),x);}
#define KEY(k) (active&&game_key(k)&&(GetAsyncKeyState(k)&0x8000)!=0)
#include "lock_input.inc"
static void dot(int x,int y,int w,int h,float c){
 glScissor(x,y,w,h);glClearColor(c,c,.92f*c,1);glClear(GL_COLOR_BUFFER_BIT);
}
int WINAPI WinMain(HINSTANCE inst,HINSTANCE prev,LPSTR cmd,int show){
 SetDefaultDllDirectories(LOAD_LIBRARY_SEARCH_SYSTEM32|LOAD_LIBRARY_SEARCH_APPLICATION_DIR);
 bool verify=strstr(cmd,"--verify")!=0;
 bool checks=strstr(cmd,"--contacts")!=NULL;
 bool demo=strstr(cmd,"--locks")!=NULL;
 bool test=demo||checks||verify||strstr(cmd,"--test")!=0;
 char dir[512];snprintf(dir,sizeof dir,"%s/GiantFM1%s",getenv("LOCALAPPDATA"),test?"-Test":"");
 CreateDirectoryA(dir,NULL);SetCurrentDirectoryA(dir);freopen("desktop.log","w",stderr);setbuf(stderr,NULL);
 SetProcessDPIAware();
 WNDCLASS wc={.style=CS_OWNDC,.lpfnWndProc=proc,.hInstance=inst,.hIcon=LoadIcon(inst,MAKEINTRESOURCE(101)),.hCursor=LoadCursor(NULL,IDC_ARROW),.lpszClassName="GiantFM1"};
 RegisterClass(&wc);
 HWND win=CreateWindow(wc.lpszClassName,"Giant FM-1    |    P Pulse locks    G Hub    Tab browser    LS walk    RS look    RT play    X room    Y home    Menu size    LB / RB patch",WS_OVERLAPPEDWINDOW,CW_USEDEFAULT,CW_USEDEFAULT,1200,730,NULL,NULL,inst,NULL);
 HDC dc=GetDC(win);PIXELFORMATDESCRIPTOR pf={.nSize=sizeof pf,.nVersion=1,.dwFlags=PFD_DRAW_TO_WINDOW|PFD_SUPPORT_OPENGL|PFD_DOUBLEBUFFER,.iPixelType=PFD_TYPE_RGBA,.cColorBits=32,.cDepthBits=24};
 SetPixelFormat(dc,ChoosePixelFormat(dc,&pf),&pf);
 HGLRC gl=wglCreateContext(dc);wglMakeCurrent(dc,gl);
 fprintf(stderr,"GL %s\n",glGetString(GL_VERSION));
 if(!loadGL()||!gfx_init()){if(!test)MessageBox(win,"OpenGL 3.3 required. See desktop.log in LocalAppData/GiantFM1.","Giant FM-1",MB_OK);return 2;}
 BOOL (WINAPI *sync)(int)=(void*)wglGetProcAddress("wglSwapIntervalEXT");if(sync)sync(!test);
 gfx_set_encode(true);world_init(".");if(test)remove("fm-size.txt");world_load_size();
 if(checks){
  HandIn input[2]={0};Haptic feedback[2];world_update(.016f,input,v3(0,1.4f,0),qident(),feedback);
  int misses=test_contacts()+lock_test();monitorClose();return misses?3:0;
 }
 SDL_SetMainReady();
 midi_enable_windows(strstr(cmd,"--midi")!=NULL);
 world_debug_insert(0);
 HANDLE thread=open_audio();
 if(!thread){if(!test)MessageBoxA(win,"Unable to open Windows audio output.","Giant FM-1",MB_OK);return 3;}
 if(!test)ShowWindow(win,SW_SHOW);
 if(verify){
  RECT before,after;GetWindowRect(win,&before);
  SendMessage(win,WM_SYSKEYDOWN,VK_RETURN,1L<<29);
  bool full=(GetWindowLong(win,GWL_STYLE)&WS_CAPTION)==0;
  SendMessage(win,WM_SYSKEYDOWN,VK_RETURN,1L<<29);GetWindowRect(win,&after);
  fprintf(stderr,"fullscreen=%d restore=%d\n",full,EqualRect(&before,&after));
 }

 SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS,"1");
 SDL_InitSubSystem(SDL_INIT_GAMECONTROLLER);
 DWORD last=GetTickCount();float yaw=0,pitch=-.7f,eyeY=1.38f,roll=0;bool high=false;int old=0;
 for(int frame=0;running;frame++){
  if(frame%600==599)audio_report();
  MSG msg;while(PeekMessage(&msg,NULL,0,0,PM_REMOVE)){TranslateMessage(&msg);DispatchMessage(&msg);}
  bool active=GetForegroundWindow()==win&&!test;
  DWORD now=GetTickCount();float dt=test?.025f:clampf((now-last)*.001f,.001f,.05f);last=now;
  SDL_PumpEvents();SDL_FlushEvents(SDL_FIRSTEVENT,SDL_LASTEVENT);
  DesktopState pad=gamePadState(active);
  int kind=sourceKind;
  if(active&&!kind)for(int i=0;i<4;i++){
    XINPUT_STATE state={0};if(XInputGetState(i,&state))continue;
    XINPUT_GAMEPAD x=state.Gamepad;kind=1;pad.bits=x.wButtons;
    pad.a[0]=x.sThumbLX;pad.a[1]=-x.sThumbLY;pad.a[2]=x.sThumbRX;pad.a[3]=-x.sThumbRY;
    pad.a[4]=x.bLeftTrigger*128;pad.a[5]=x.bRightTrigger*128;break;
  }
  mapDesktopPad(kind,&pad.bits,pad.a);
  XINPUT_GAMEPAD g={.wButtons=pad.bits,.sThumbLX=pad.a[0],.sThumbLY=clampf(-pad.a[1],-32767,32767),
    .sThumbRX=pad.a[2],.sThumbRY=clampf(-pad.a[3],-32767,32767),.bLeftTrigger=pad.a[4]/128,.bRightTrigger=pad.a[5]/128};
  int b=g.wButtons|(KEY('M')?16:0)|(KEY('R')?16384:0)|(KEY('H')?32768:0)|(KEY(VK_RETURN)&&!KEY(VK_MENU)?4096:0)|(KEY('Q')?256:0)|(KEY('E')?512:0)|(KEY('C')?64:0);
  bool editing=edit_locks(win,g,active,dt,demo,frame);
  if(editing){active=false;b=0;memset(&g,0,sizeof g);}
  static bool tabWas,mouseDown;static float mx=.5f,my=.5f;
  bool tab=!catalog&&(KEY(VK_TAB)||(b&32));
  static bool hubWas,hubClick;static float ux=.51f,uy=.47f;
  bool openHub=!monitorFocus&&!sizing()&&(KEY('G')||(b&4));
  if(verify&&(frame==170||frame==219))openHub=true;
  if(openHub&&!hubWas){catalog=!catalog;hubClick=false;}
  hubWas=openHub;
  if(catalog){
    static POINT before;POINT p;GetCursorPos(&p);ScreenToClient(win,&p);RECT r;GetClientRect(win,&r);
    int scale=min(r.right/8,r.bottom/5);
    if(active&&scale>0&&(p.x!=before.x||p.y!=before.y)){
     ux=.5f+(p.x-r.right*.5f)/(scale*8);uy=.5f+(p.y-r.bottom*.5f)/(scale*5);
    }
    before=p;
    ux=clampf(ux+axis(g.sThumbLX)*dt*.66f,0,.999f);uy=clampf(uy-axis(g.sThumbLY)*dt,0,.999f);
    bool click=KEY(VK_LBUTTON)||KEY(VK_RETURN)||(b&4096)||g.bRightTrigger>60;
    if(click&&!hubClick)hub_tap(ux,uy);hubClick=click;
    static int bump;int page=KEY(VK_PRIOR)||(b&256)?-1:KEY(VK_NEXT)||(b&512)?1:0;
    if(page&&!bump)pages=page;bump=page;
    if(pages){hub_scroll(pages>0?1:-1);pages=0;}
    if(b&8192)catalog=false;
    b=0;active=false;memset(&g,0,sizeof g);
  }
  if((tab&&!tabWas&&!sizing())||(test&&!verify&&(frame==200||frame==318))){
    if(mouseDown)studio_touch(1,mx,my);mouseDown=false;
    desk_focus(win,false);monitorFocus=!monitorFocus;
    SetWindowTextA(win,monitorFocus?"Studio browser   |   Tab / View to exit    F5 home    F6 back    F7 refresh    Mouse or stick to aim":"Giant FM-1    |    Tab / View browser    Menu size    X room    Y home");
  }
  tabWas=tab;
  if(monitorFocus){
   static POINT oldMouse;
   POINT p;GetCursorPos(&p);ScreenToClient(win,&p);
   RECT rc;GetClientRect(win,&rc);int z=min(rc.right/4,rc.bottom/3);
   if(!test&&z>0&&(oldMouse.x!=p.x||oldMouse.y!=p.y)){mx=.5f+(p.x-rc.right*.5f)/(4*z);my=.5f+(p.y-rc.bottom*.5f)/(3*z);}oldMouse=p;
   mx=clampf(mx+axis(g.sThumbLX)*dt*.72f,0,1);my=clampf(my-axis(g.sThumbLY)*dt*.96f,0,1);
   if(fabsf(axis(g.sThumbRY))>.05f)studio_scroll((int)(-axis(g.sThumbRY)*dt*1150));
   bool click=KEY(VK_LBUTTON)||(b&4096)||g.bRightTrigger>60;
   if(test){mx=.33f;my=.419f;click=frame==240;if(frame==247){for(const char *c="FM1 monitor test";*c;c++)proc(win,WM_CHAR,*c,0);}}
   if(click!=mouseDown)studio_touch(click?0:1,mx,my);
   else if(click)studio_touch(2,mx,my);
   mouseDown=click;
   static int cmdOld;int cmd=KEY(VK_F5)?1:KEY(VK_F6)||(b&8192)?2:KEY(VK_F7)?3:0;
   if(cmd!=cmdOld){if(cmd==1)studio_home();if(cmd==2)studio_back();if(cmd==3)studio_reload();}cmdOld=cmd;
   active=false;b=0;memset(&g,0,sizeof g);
   if(monitorFailed)SetWindowTextA(win,"Browser unavailable - check FM1Monitor.exe and WebView2 Runtime. Tab to leave.");
  }
  if(test&&!verify&&!demo){if(frame==200)g.sThumbLX=24000;if(frame==150)b=16;if(frame==158)b=8;if(frame==163)b=4096;if(frame==185)b=16384;if(frame>=343&&frame%24==0)b=16384;}
  if(verify){
    if(frame==222)b=8;
    if(frame==286)b=32768;
    if(frame==810)peak=0;
    if(frame==315)fprintf(stderr,"\nHub request [%s]\n",world_debug_hub("fadedsignal"));
    if(frame>248&&frame<268)g.sThumbRX=11800;
  }
  int edge=b&~old;old=b;
  static bool escWas;bool esc=KEY(VK_ESCAPE);bool closeEdge=esc&&!escWas&&!escapeConsumed;escWas=esc;if(closeEdge){if(sizing())b|=16;else break;}
  bool menu=sizing();
  float speed=(g.bLeftTrigger>35||KEY(VK_SHIFT))?.56f:2.1f;
  float rx=axis(g.sThumbRX)+KEY(VK_RIGHT)-KEY(VK_LEFT),ry=axis(g.sThumbRY)+KEY(VK_UP)-KEY(VK_DOWN);
  if(active&&(KEY(VK_RBUTTON))&&!menu){static POINT before;static int then=-1;POINT cur;GetCursorPos(&cur);if(then==frame-1){yaw-=(cur.x-before.x)*.003f;pitch-=(cur.y-before.y)*.003f;}before=cur;then=frame;}
  if(!menu){yaw-=rx*speed*dt;pitch=clampf(pitch+ry*speed*dt,-1.48f,1.36f);}
  if(!menu&&(edge&192))high=!high;
  eyeY+=((high?1.61f:1.38f)-eyeY)*fminf(1,dt*8);
  if(!menu&&((edge&32768)||frame==1)){yaw=0;pitch=station(-1,eyeY);}
  if(!menu&&g.bRightTrigger<=60&&!(b&8192)&&!KEY('F')&&(edge&768))desktop_patch((edge&512)?1:-1);
  static int jumpWas=-1,cycle;
  int jump=KEY('1')||(b&8)?0:KEY('2')?1:KEY('3')?2:KEY('4')||(b&1)?3:KEY('5')?4:KEY('6')?5:(b&2)?6:-1;
  if(!menu&&!catalog&&!monitorFocus&&jump>=0&&jumpWas!=jump){
    int n=jump==6?(int[]){1,2,4,5}[cycle++%4]:jump;
    pitch=station(n,eyeY);yaw=0;
  }
  jumpWas=jump;
  V3 eye=v3(0,eyeY,0);Q4 look=qmul(qaxis(v3(0,1,0),yaw),qaxis(v3(1,0,0),pitch));
  HandIn hands[2]={0};Haptic hp[2];
  bool play=g.bRightTrigger>60||KEY(VK_SPACE)||KEY(VK_LBUTTON)||(!menu&&(b&4096))||(test&&frame>=136&&frame<149)||(verify&&((frame>=237&&frame<274)||(frame>=824&&frame<888)));
  Q4 aim=look;
  static bool mouseSlice;
  if((KEY(VK_LBUTTON)||mouseSlice)&&!menu){
    POINT p;GetCursorPos(&p);ScreenToClient(win,&p);RECT r;GetClientRect(win,&r);
    if(r.right>0&&r.bottom>0){
     float f=tanf(.84f),dx=f*(2*p.x-r.right)/r.right,dy=f*(r.bottom-2*p.y)/r.right;
     V3 dir=vnorm(qrot(look,v3(dx,dy,-1)));
     aim=qmul(qaxis(v3(0,1,0),atan2f(-dir.x,-dir.z)),qaxis(v3(1,0,0),asinf(dir.y)));
    }
  }
  desktop_reach(hands+1,eye,aim,play);hands[1].tap=play;
  HandIn*l=hands;l->menu=(b&16)||(menu&&(b&8192));
  HandIn*r=hands+1;r->btnLower=menu?((b&4096)!=0||play):(b&16384)!=0;r->btnUpper=false;
  if(menu){
    // A/Enter confirms focus. Mouse presses use the same card ray as a VR trigger.
    bool mouse=KEY(VK_LBUTTON);
    POINT point={0};RECT bounds={0};
    GetClientRect(win,&bounds);GetCursorPos(&point);ScreenToClient(win,&point);
    static POINT lastPoint;static bool pointer;
    int step=(!!(b&10)||KEY(VK_RIGHT)||KEY(VK_DOWN))-(!!(b&5)||KEY(VK_LEFT)||KEY(VK_UP));
    float move=step?step:axis(g.sThumbLX);
    if(mouse||point.x!=lastPoint.x||point.y!=lastPoint.y)pointer=true;
    if(fabsf(move)>.65f||(b&4096))pointer=false;
    lastPoint=point;
    r->valid=true;r->stickX=move;
    r->btnLower=(b&4096)||g.bRightTrigger>60||KEY(VK_SPACE);
    r->trigger=mouse?1.f:0.f;
    r->aimPos=eye;r->aimRot=qaxis(v3(1,0,0),1.8f);
    if(pointer&&active&&PtInRect(&bounds,point)&&bounds.right>0){
      float scale=tanf(.84f)/bounds.right;
      V3 ray=v3((2*point.x-bounds.right)*scale,(bounds.bottom-2*point.y)*scale,-1);
      Q4 view=qmul(qaxis(v3(0,1,0),yaw),qaxis(v3(1,0,0),-.06f));
      V3 dir=vnorm(qrot(view,ray));
      r->aimRot=qmul(qaxis(v3(0,1,0),atan2f(-dir.x,-dir.z)),qaxis(v3(1,0,0),asinf(dir.y)));
    }
  }
  else if(!l->menu){
    l->valid=true;l->gripRot=l->aimRot=qident();l->gripPos=l->aimPos=v3(0,-5,0);
    l->stickX=axis(g.sThumbLX)+KEY('D')-KEY('A');l->stickY=axis(g.sThumbLY)+KEY('W')-KEY('S');
    if(!KEY(VK_LBUTTON))mouseSlice=false;
    else if(!mouseSlice&&desktop_splice_ray(eye,aim))mouseSlice=true;
    bool grip=(b&8192)||KEY('F')||mouseSlice;
    static bool wasGripping;
    roll=grip&&wasGripping?roll+dt*2.8f*(!!(b&512)-!!(b&256)):0;
    wasGripping=grip;
    desktop_grip(r,eye,aim,grip,roll);
    r->toss=KEY('T')||((b&512)&&g.bRightTrigger>60);
  }
  if(editing||monitorFocus||catalog)memset(hands,0,sizeof hands);
  world_height(dt,eye.y,false);world_update(dt,hands,eye,look,hp);
  if(catalog)hub_point(1,ux,uy,true);
  if(verify&&(frame==149||frame==254||frame==275||frame==561||frame==635||frame==852))desktop_report();
  V3 pos;Q4 rot;world_rig(&pos,&rot);eye=vadd(pos,qrot(rot,eye));look=qmul(rot,look);
  deskNear=active&&!sizing()&&!catalog&&!monitorFocus&&!editing&&desk_keyboard_near(eye,look);
  static bool deskClickWas;
  bool deskClick=KEY(VK_LBUTTON)||g.bRightTrigger>60||(g.wButtons&4096);
  if(!deskNear)desk_focus(win,false);
  else if(deskClick&&!deskClickWas)desk_focus(win,desk_keyboard_touch());
  deskClickWas=deskClick;
  if(test&&frame==335){
   V3 e;Q4 q;monitorView(&e,&q);
   bool nearby=desk_keyboard_near(e,q),away=desk_keyboard_near(e,qmul(q,qaxis(v3(0,1,0),3.14159f)));
   deskNear=nearby;proc(win,WM_KEYDOWN,VK_F8,0);
   bool blocked=deskTyping&&!game_key('W')&&!game_key('M')&&!game_key(VK_RETURN)&&game_key(VK_LBUTTON);
   proc(win,WM_KEYDOWN,VK_ESCAPE,0);
   fprintf(stderr,"Desk keyboard near %d away %d blocked %d released %d\n",nearby,away,blocked,!deskTyping&&escapeConsumed);
   proc(win,WM_KEYUP,VK_ESCAPE,0);
  }
  if(sizing())look=qmul(qaxis(v3(0,1,0),atan2f(-qrot(look,v3(0,0,-1)).x,-qrot(look,v3(0,0,-1)).z)),qaxis(v3(1,0,0),-.06f));
  RECT rect;GetClientRect(win,&rect);int w=rect.right,h=rect.bottom;
  if(w<1||h<1){Sleep(50);continue;}
  if(test&&!verify&&frame==335)monitorView(&eye,&look);
  glViewport(0,0,w,h);glClearColor(.03,.03,.04,1);glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
  float x=.84f,y=atanf(tanf(x)*h/w);gfx_begin_eye(mfrustum(-x,x,-y,y,.035f,100),mview(eye,look),eye);
  world_render();
  if(lockOpen)panelDraw(w,h,-1,-1,lock_draw());else if(catalog)panelDraw(w,h,ux,uy,hub_tex());else if(monitorFocus)panelDraw(w,h,mx,my,0);
  else if(!sizing()){glEnable(GL_SCISSOR_TEST);dot(w/2-4,h/2-4,9,9,.08f);if(desktop_target()){glScissor(w/2-3,h/2-3,7,7);glClearColor(.31f,1,.76f,1);glClear(GL_COLOR_BUFFER_BIT);}
    else dot(w/2-2,h/2-2,5,5,1);glDisable(GL_SCISSOR_TEST);}
  if(test&&(frame==56||frame==202||frame==254||frame==855||frame==633||frame==310||frame==335||frame==145||frame==156||frame==180||frame==259)){
   char file[40];sprintf(file,"shot%d.ppm",frame);FILE*f=fopen(file,"wb");fprintf(f,"P6\n%d %d\n255\n",w,h);char*buf=malloc(w*h*3);glPixelStorei(GL_PACK_ALIGNMENT,1);glReadPixels(0,0,w,h,GL_RGB,GL_UNSIGNED_BYTE,buf);for(int j=h-1;j>=0;j--)fwrite(buf+j*w*3,3,w,f);free(buf);fclose(f);fprintf(stderr,"frame %d peak %ld menu %d GL %d\n",frame,peak,sizing(),glGetError());}
  SwapBuffers(dc);if(test&&frame==(demo?64:verify?915:367))break;if(!test)Sleep(active?1:30);else if(verify)Sleep(13);else if(frame>=200&&frame<318)Sleep(20);
 }
 fprintf(stderr,"monitor frames %d\n",monitorSerial());releasePad();close_audio(thread);SDL_Quit();monitorClose();world_pause();fprintf(stderr,"done peak %ld\n",peak);return 0;
}
