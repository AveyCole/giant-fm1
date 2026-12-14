#pragma once
#include <SDL.h>
extern void mapDesktopPad(int,unsigned*,int*);
typedef struct {unsigned bits;int a[6];} DesktopState;
static SDL_GameController*devicePad;
static int sourceKind;
static Uint32 pollNext;
static void releasePad(void){if(devicePad)SDL_GameControllerClose(devicePad);devicePad=NULL;sourceKind=0;}
static DesktopState gamePadState(bool active){
 DesktopState s={0};
 SDL_GameControllerUpdate();
 if(devicePad&&!SDL_GameControllerGetAttached(devicePad)){releasePad();pollNext=0;}
 Uint32 now=SDL_GetTicks();
 if((Sint32)(now-pollNext)>=0){
  pollNext=now+750;
  if(sourceKind!=2)for(int i=0;i<SDL_NumJoysticks();i++){
   if(!SDL_IsGameController(i))continue;
   bool ps=SDL_GameControllerTypeForIndex(i)==SDL_CONTROLLER_TYPE_PS5||SDL_JoystickGetDeviceVendor(i)==0x054c;
   if(devicePad&&!ps)continue;
   SDL_GameController *next=SDL_GameControllerOpen(i);if(!next)continue;
   releasePad();devicePad=next;sourceKind=ps?2:1;if(ps)break;
  }
 }
 if(active&&devicePad){
  const int buttons[]={11,12,13,14,6,4,7,8,9,10,-1,-1,0,1,2,3};
  for(int j=0;j<16;j++)if(buttons[j]>=0&&SDL_GameControllerGetButton(devicePad,buttons[j]))s.bits|=1u<<j;
  for(int j=0;j<6;j++)s.a[j]=SDL_GameControllerGetAxis(devicePad,j);
 }
 return s;
}
