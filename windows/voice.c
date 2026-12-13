#include "firmware.h"
#include "canvas.h"
#include <math.h>
#include <stdatomic.h>
#include <stdio.h>
#include <time.h>
#include <fcntl.h>
#include <io.h>
#include <stdlib.h>
#include <string.h>
struct tm* localtime_r(const time_t*t, struct tm*r){return localtime_s(r,t)?NULL:r;}
int mkstemps(char *path,int n){
 char *x=strstr(path,"XXXXXX");if(!x)return -1;
 for(int i=0;i<100;i++){
 char id[7];sprintf(id,"%06u",((unsigned)rand()*32768+rand())%1000000);memcpy(x,id,6);
 int fd=_open(path,_O_CREAT|_O_EXCL|_O_RDWR|_O_BINARY,0600);if(fd>=0)return fd;
 }return -1;
}
static atomic_uint notes;static atomic_int patch,oct,bright=50;
static const char *labels[]={"GLASS FM","DUSK KEYS","SOFT BRASS","NIGHT BELL"};
static void halt(void){notes=0;}
static bool boot(const char*d){halt();return true;}
static void update(float dt){}
static void key(int k,bool on,int v){if(on)notes|=1u<<k;else notes&=~(1u<<k);}
static void btn(int b,bool on){if(on){if(b==BTN_OCTUP&&oct<2)oct++;else if(b==BTN_OCTDN&&oct>-2)oct--;else if(b==BTN_HOME)oct=patch=0;else if(b==BTN_FX)patch=(patch+1)%4;}}
static void enc(int e,int d){if(e==ENC_PRESETS||e==ENC_ALGORITHM)patch=(patch+d%4+4)%4;else bright=fmax(0,fmin(100,bright+d*3));}
static void lights(PanelLights *l){*l=(PanelLights){.keyLit=notes};}
static void draw(uint32_t *px){
 Canvas c={px,240,240};cv_clear(&c,rgb(0x112127));cv_text(&c,"FM-1    /    DESKTOP",12,14,1,rgb(0x89e5cd),0);
 cv_text(&c,labels[patch],120,68,2,rgb(0xffe8c8),1);
 for(int i=0;i<212;i++)cv_rect(&c,14+i,135+23*sin(i*.058+sin(i*.058*(patch+1))*bright*.024),1,3,rgb(0x89e5cd));
 char s[40];sprintf(s,"OCT %+d   COLOR %d",oct,bright);cv_text(&c,s,120,205,1,rgb(0xffbd82),1);
}
static void audio(int16_t*out,int n){
 static double ph[27];static float env[27];unsigned mask=notes;int p=patch;
 float ratio[]={2,1,3,4},index[]={1.1,.45,1.6,1.3},step[27];float depth=index[p]*bright*.02f;
 for(int k=0;k<27;k++)step[k]=6.2831853f*440/32000*exp2f((k-16)/12.f+oct);
 for(int i=0;i<n;i++){float x=0;for(int k=0;k<27;k++){
 bool on=(mask>>k)&1;env[k]+=((float)on-env[k])*(on?.004f:.00036f);
 if(env[k]<.00001f)continue;
 ph[k]+=step[k];if(ph[k]>6.283185307)ph[k]-=6.283185307;
 x+=env[k]*sinf(ph[k]+depth*sinf(ratio[p]*ph[k]));
 }out[i*2]=out[i*2+1]=16000*tanhf(x*.34f);}
}
Firmware FW_HUB={"Desktop FM","Four voices","Giant FM-1",NULL,0x29393c,0x84ebc4,32000,false,boot,halt,update,key,btn,enc,draw,lights,audio};
const Firmware*const g_firmwares[]={&FW_HUB,&FW_HUB};const int g_firmware_count=2;
float fw_hub_speed(void){return 0;}bool fw_hub_halted(char*s,int n){return false;}
bool fw_hub_ready(void){return false;}
void fw_hub_set(const char*a,const char*b,const char*c,const char*d,const char*e,uint32_t f,uint32_t g){}

