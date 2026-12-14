#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <GL/gl.h>
#include <GL/glext.h>
#include <stdio.h>
#include <string.h>
#include "web.h"
#include <stdint.h>
enum{BW=800,BH=600,SZ=BW*BH*4};
static volatile LONG *shared;
static GLuint tex;
static int serial;
static HANDLE proc,map;
bool monitorFocus=false;
bool monitorFailed=false;
int web_w(void){return BW;}int web_h(void){return BH;}
unsigned web_tex(void){return tex;}
bool web_loading(void){return !tex;}
bool web_take_keys(void){return false;}
void web_bind(void *vm,void *activity){}
static void launch(void){
 char name[96];DWORD id=GetCurrentProcessId();
 sprintf(name,"Local\\GiantMonitor%lu",id);
 map=CreateFileMappingA(INVALID_HANDLE_VALUE,NULL,PAGE_READWRITE,0,4096+SZ*2,name);
 if(!map)return;
 shared=MapViewOfFile(map,FILE_MAP_ALL_ACCESS,0,0,0);
 if(!shared)return;
 char path[MAX_PATH],cmd[MAX_PATH+64];GetModuleFileNameA(NULL,path,MAX_PATH);
 char *end=strrchr(path,'\\');if(!end||end-path>MAX_PATH-25)return;
 strcpy(end+1,"FM1Monitor.exe");sprintf(cmd,"\"%s\" %lu",path,id);
 STARTUPINFOA si={.cb=sizeof si};PROCESS_INFORMATION pi;
 if(CreateProcessA(path,cmd,NULL,NULL,FALSE,0,NULL,NULL,&si,&pi)){proc=pi.hProcess;CloseHandle(pi.hThread);}
}
void web_frame(void){
 static bool tried;
 if(!tried){tried=true;launch();}
 if(!proc||WaitForSingleObject(proc,0)==WAIT_OBJECT_0){monitorFailed=true;return;}
 shared[4]=monitorFocus||studio_sharing();
 int n=shared[0];if(!n||serial==n)return;serial=n;
 if(!tex){glGenTextures(1,&tex);glBindTexture(GL_TEXTURE_2D,tex);
 glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
 glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,BW,BH,0,GL_BGRA,GL_UNSIGNED_BYTE,NULL);}
 glBindTexture(GL_TEXTURE_2D,tex);glTexSubImage2D(GL_TEXTURE_2D,0,0,0,BW,BH,GL_BGRA,GL_UNSIGNED_BYTE,(const char*)shared+4096+(n%2)*SZ);
}
static void send_input(int k,int a,int b){
 if(!shared)return;
 LONG w=shared[1];if(w-shared[2]>=128)return;
 int i=16+(w%128)*4;shared[i]=k;shared[i+1]=a;shared[i+2]=b;InterlockedExchange(shared+1,w+1);
}
void web_touch(int act,float x,float y){send_input(act,x*799,y*599);}
void web_scroll(int d){send_input(3,d,0);}
void web_type(const char*t,int key){if(key)send_input(8,key==1?8:13,0);else if(t)while(*t)send_input(7,(unsigned char)*t++,0);}
void monitorChar(int k){if(k==8||k==13)send_input(8,k,0);else if(k>=32)send_input(7,k,0);}
void web_home(void){send_input(4,0,0);}
void web_back(void){send_input(5,0,0);}
void web_reload(void){send_input(6,0,0);}
void monitorClose(void){if(shared)shared[3]=1;if(map)CloseHandle(map);}
int monitorSerial(void){return serial;}
void panelDraw(int w,int h,float x,float y,unsigned image){
 bool hub=image!=0;if(!image)image=studio_guest()?studio_texture():tex;
 if(!image)return;
 ((PFNGLUSEPROGRAMPROC)wglGetProcAddress("glUseProgram"))(0);
 glDisable(GL_CULL_FACE);glDisable(GL_DEPTH_TEST);glDisable(GL_BLEND);
 glClearColor(.035,.055,.069,1);glClear(GL_COLOR_BUFFER_BIT);
 int a=hub?8:4,b=hub?5:3,z=min(w/a,h/b);glViewport((w-z*a)/2,(h-z*b)/2,a*z,b*z);
 if(hub)glEnable(GL_FRAMEBUFFER_SRGB);
 glEnable(GL_TEXTURE_2D);glBindTexture(GL_TEXTURE_2D,image);glColor3f(1,1,1);
 glBegin(GL_QUADS);
 glTexCoord2f(0,1);glVertex2f(-1,-1);glTexCoord2f(1,1);glVertex2f(1,-1);
 glTexCoord2f(1,0);glVertex2f(1,1);glTexCoord2f(0,0);glVertex2f(-1,1);glEnd();
 glDisable(GL_TEXTURE_2D);if(hub)glDisable(GL_FRAMEBUFFER_SRGB);
 if(x>=0){glPointSize(13);glColor3f(.1,.16,.18);glBegin(GL_POINTS);glVertex2f(2*x-1,1-2*y);glEnd();glPointSize(8);glColor3f(.3,1,.8);glBegin(GL_POINTS);glVertex2f(2*x-1,1-2*y);glEnd();}
 glEnable(GL_DEPTH_TEST);glEnable(GL_CULL_FACE);glViewport(0,0,w,h);
}

int browser_pixels(uint32_t *dst){
 if(!shared||!serial)return 0;
 const unsigned char *src=(const unsigned char*)shared+4096+(serial%2)*SZ;
 for(int y=0;y<240;y++)for(int x=0;x<320;x++){
  const unsigned char *v=src+4*((y*5/2+1)*800+x*5/2+1);
  *dst++=v[2]|(v[1]<<8)|(v[0]<<16);
 }
 return 1;
}
