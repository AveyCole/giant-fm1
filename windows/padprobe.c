#define SDL_MAIN_HANDLED
#include <stdbool.h>
#include <stdio.h>
#include "desktop_pad.h"
int main(){
 SDL_SetMainReady();
 SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS,"1");
 if(SDL_Init(SDL_INIT_GAMECONTROLLER)<0)return 1;
 SDL_VirtualJoystickDesc d={0};d.version=SDL_VIRTUAL_JOYSTICK_DESC_VERSION;
 d.type=SDL_JOYSTICK_TYPE_GAMECONTROLLER;d.naxes=6;d.nbuttons=15;
 d.vendor_id=0x054c;d.product_id=0x0ce6;d.name="DualSense Wireless Controller";
 d.button_mask=32767;d.axis_mask=63;
 int id=SDL_JoystickAttachVirtualEx(&d);if(id<0)return 2;
 SDL_Joystick*j=SDL_JoystickOpen(id);if(!j)return 3;
 SDL_PumpEvents();gamePadState(true);
 SDL_JoystickSetVirtualButton(j,0,1);SDL_JoystickSetVirtualButton(j,6,1);
 SDL_JoystickSetVirtualAxis(j,5,32767);
 SDL_PumpEvents();DesktopState v=gamePadState(true);
 printf("type %d input %u R2 %d\n",sourceKind,v.bits,v.a[5]);
 printf("%s\n",SDL_GameControllerMapping(devicePad));for(int q=0;q<6;q++) printf("%d raw %d mapped %d\n",q,SDL_JoystickGetAxis(j,q),v.a[q]);
 int ok=sourceKind==2&&(v.bits&4096)&&(v.bits&16)&&v.a[5]>30000;
 SDL_JoystickClose(j);SDL_JoystickDetachVirtual(id);SDL_PumpEvents();
 v=gamePadState(true);releasePad();SDL_Quit();
 return ok&&!v.bits?0:4;
}
