// Logical slots follow the original desktop mask. The two reserved bits carry triggers.
static bool controlsOpen,controlArmed,controlWait,controlSaved=true;
static int captureSlot=-1,padKind,axisFlags;
static unsigned char keySlots[16];
static const char *const actionsPad[]={"PULSE / LOCKS","STATIONS","FIRMWARE HUB","STATION 1","MAIN MENU",
"BROWSER",
"HEIGHT","HEIGHT","PREV / TURN -","NEXT / TURN +","PRECISION","PLAY / STRIKE","TAP","GRIP","CHANGE ROOM","FM-1 HOME"};
static const char *const xboxKeys[]={"UP","DOWN","LEFT","RIGHT","MENU","VIEW","LS","RS","LB","RB","LT","RT","A","B","X","Y"};
static const char *const sonyKeys[]={"UP","DOWN","LEFT","RIGHT","OPTIONS","CREATE","L3","R3","L1","R1","L2","R2","CROSS","CIRCLE","SQUARE","TRIANGLE"};
static void padDefaults(void){for(int i=0;i<16;i++)keySlots[i]=i;axisFlags=0;}
static void padLoad(void){
 padDefaults();FILE*f=fopen("controls-v1.bin","rb");if(!f)return;
 unsigned char b[17];int n=fread(b,1,17,f);fclose(f);
 if(n!=17||b[16]>3)return;
 unsigned seen=0;for(int k=0;k<16;k++){if(b[k]>15||seen&(1u<<b[k]))return;seen|=1u<<b[k];}
 memcpy(keySlots,b,16);axisFlags=b[16];
}
static void padSave(void){
 FILE*f=fopen("controls-v1.bin","wb");controlSaved=false;
 if(f){int n=fwrite(keySlots,1,16,f);int m=fputc(axisFlags,f);controlSaved=fclose(f)==0&&n==16&&m!=EOF;}
 startCard.paint=-1;
}
void mapDesktopPad(int type,unsigned *bits,int axes[6]){
 if(type!=padKind){padKind=type;startCard.paint=-1;if(!type)captureSlot=-1;}
 unsigned raw=*bits;
 if(axes[4]>12000)raw|=1024;if(axes[5]>12000)raw|=2048;
 if(controlsOpen&&captureSlot>=0){
  if(!raw)controlArmed=true;
  else if(controlArmed&&!(raw&(raw-1))){
   int k=0;while(!(raw&(1u<<keySlots[k])))k++;
   int tmp=keySlots[k];keySlots[k]=keySlots[captureSlot];keySlots[captureSlot]=tmp;
   captureSlot=-1;controlWait=true;padSave();
  }
  *bits=0;memset(axes,0,6*sizeof(int));return;
 }
 if(controlWait){controlWait=raw!=0;*bits=0;memset(axes,0,6*sizeof(int));return;}
 if(startCard.open)return; // physical menu navigation remains available after any remap
 unsigned mapped=0;int triggers[2]={0};
 for(int i=0;i<16;i++){
  int k=keySlots[i],value=k==10||k==11?axes[k-6]:(raw&(1u<<k)?32767:0);
  if(i==10||i==11)triggers[i-10]=value;else if(value>12000)mapped|=1u<<i;
 }
 *bits=mapped;axes[4]=triggers[0];axes[5]=triggers[1];
 if(axisFlags&1)for(int j=0;j<2;j++){int t=axes[j];axes[j]=axes[j+2];axes[j+2]=t;}
 if(axisFlags&2)axes[3]=-axes[3];
}
static int controlHit(int x,int y){
 if(x<36||x>=1084)return -1;
 if(y>=82&&y<490){int k=(x-36)/524;return (x-36)%524<512&&(y-82)%51<47?8*k+(y-82)/51:-1;}
 if(y>=506&&y<595&&(x-36)%262<251)return 16+(x-36)/262;
 return -1;
}
static void controlAction(int k){
 if(captureSlot>=0){captureSlot=-1;return;}
 if(k<16){if(padKind){captureSlot=k;controlArmed=false;}return;}
 if(k==19){controlsOpen=false;startCard.focus=14;return;}
 if(k==18)padDefaults();else axisFlags^=1<<(k-16);
 padSave();
}
static void controlsDraw(Canvas*c){
 cv_text(c,padKind==2?"DUALSENSE":padKind?"CONTROLLER":"CONNECT A CONTROLLER",36,23,2,rgb(0x87e9ca),0);
 cv_text(c,captureSlot>=0?"PRESS A BUTTON   /   ESC CANCEL":!controlSaved?"SAVE FAILED":"SELECT AN ACTION TO SWAP",1080,23,2,rgb(0xf2bc80),2);
 for(int i=0;i<16;i++){
  int x=36+524*(i/8),y=82+51*(i%8);
  room_button(c,i,x,y,512,47,"");
  cv_text(c,actionsPad[i],x+12,y+8,2,rgb(0xffeacd),0);
  cv_text(c,captureSlot==i?"...":(padKind==2?sonyKeys:xboxKeys)[keySlots[i]],x+496,y+8,2,rgb(0x81ede1),2);
 }
 room_button(c,16,36,506,251,89,axisFlags&1?"STICKS SWAPPED":"SWAP STICKS");
 room_button(c,17,298,506,251,89,axisFlags&2?"Y INVERTED":"INVERT Y");
 room_button(c,18,560,506,251,89,"DEFAULTS");
 room_button(c,19,822,506,251,89,captureSlot>=0?"CANCEL":"BACK");
}
