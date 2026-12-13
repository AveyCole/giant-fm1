// XInput masks and keyboard equivalents share one edge detector.
static bool edit_locks(HWND win,XINPUT_GAMEPAD g,bool active,float dt,bool demo,int frame){
 static unsigned prev;
 static bool chordWas,swallow,armed;
 static int lastDelta;
 static float repeat;
 bool chord=(KEY('P')||((g.wButtons&1)&&g.bLeftTrigger>65))&&!monitorFocus&&!catalog&&!sizing();
 if(demo)chord=frame==4;
 bool opened=chord&&!chordWas;
 chordWas=chord;
 if(opened){
   lockOpen=!lockOpen;armed=false;swallow=true;lastDelta=0;prev=0;
   if(lockOpen)lock_edit(0,0,0,0,0,-1,-1);
 }
 if(!lockOpen){
  if(!swallow)return false;
  if(!chord&&!g.wButtons&&g.bLeftTrigger<40&&g.bRightTrigger<40&&!KEY(VK_ESCAPE)&&!KEY(VK_LBUTTON)&&!KEY(VK_RETURN)&&!KEY(VK_SPACE))swallow=false;
  return true;
 }
 if(!active&&!demo)return true;
 if(!armed){
  armed=!chord&&!(g.wButtons&1)&&g.bLeftTrigger<40&&g.bRightTrigger<40;
  return true;
 }
 unsigned now=g.wButtons|(KEY(VK_LEFT)?4:0)|(KEY(VK_RIGHT)?8:0)|(KEY(VK_DOWN)?2:0)|(KEY(VK_UP)?1:0)
    |(KEY('Q')?256:0)|(KEY('E')?512:0)|(KEY(VK_RETURN)&&!KEY(VK_MENU)?4096:0)
    |(KEY(VK_DELETE)?16384:0)|(KEY(VK_SPACE)?32768:0)|(KEY(VK_ESCAPE)?8192:0)|(KEY(VK_LBUTTON)?65536:0);
 if(demo){if(frame==10||frame==20)now=2;if(frame==30)now=8;if(frame==40)now=32768;}
 unsigned edge=now&~prev;prev=now;
 if(edge&8192){lockOpen=false;swallow=true;return true;}
 int dx=!!(edge&8)-!!(edge&4),dy=!!(edge&2)-!!(edge&1),tr=!!(edge&512)-!!(edge&256);
 int dir=(g.bRightTrigger>50||KEY(VK_OEM_PLUS)||KEY(VK_ADD))-(g.bLeftTrigger>50||KEY(VK_OEM_MINUS)||KEY(VK_SUBTRACT));
 if(demo&&((frame>=12&&frame<20)||(frame>21&&frame<29)||(frame>31&&frame<40)))dir=1;
 int delta=wheelLocks;wheelLocks=0;
 if(dir!=lastDelta){lastDelta=dir;delta+=dir;repeat=.32f;}
 else if(dir&&(repeat-=dt)<=0){delta+=dir*(max(g.bRightTrigger,g.bLeftTrigger)>210||KEY(VK_SHIFT)?4:1);repeat=.055f;}
 int flags=!!(edge&4096)+2*!!(edge&16384)+4*!!(edge&32768);
 static int drag=-1,dragY;
 int mx=-1,my=-1;
 if(now&65536){
  RECT r;POINT p;GetClientRect(win,&r);GetCursorPos(&p);ScreenToClient(win,&p);
  int z=min(r.right/8,r.bottom/5);
  if(z>0){
   int x=(p.x-(r.right-8*z)/2)*128/z,y=(p.y-(r.bottom-5*z)/2)*128/z;
   if(edge&65536){
    mx=x;my=y;dragY=y;drag=-1;
    if(x>=504&&x<992&&y>=531&&y<563){
      int cmd=(x-504)/122;
      if(cmd==3){lockOpen=false;swallow=true;return true;}
      flags|=1<<cmd;
    }
    if(x>=32&&x<992&&y>=270&&y<526&&((x-32)%480)>=138&&((x-32)%480)<=382)drag=32+480*((x-32)/480)+138;
   }
   if(drag>=0){mx=max(drag,min(drag+244,x));my=dragY;}
  }
 }else drag=-1;
 if(dx||dy||tr||delta||flags||mx>=0)lock_edit(dx,dy,tr,delta,flags,mx,my);
 return true;
}
