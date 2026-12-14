// The same millimetre grid drives rendering, desktop rays and tracked hands.
#ifdef _WIN32
#include <windows.h>
#endif
static void pw_save_exit(void);
static int pwBank,pwSel,pwHover=-1,pwMode,pwHeld[2]={-1,-1},pwDest;
static float pwFlash[64],pwRepeatTime[2],pwFrom[4],pwBase[2];
static bool pwRepeat,pwShift,pwSelect,pwDirty=true,pwChanged;
static unsigned pwFace,pwLCD;
static char pwNote[40]="TAP SCREEN TO EDIT";
static void pw_note(const char *s){snprintf(pwNote,sizeof pwNote,"%s",s);pwDirty=true;}
static const char *pw_choke_name(int n){
 static const char *names[]={"POLY","SELF","GRP 1","GRP 2","GRP 3","GRP 4","GRP 5","GRP 6","GRP 7","GRP 8","GRP 9","GRP 10","GRP 11","GRP 12","GRP 13","GRP 14","GRP 15","GRP 16"};
 return names[n];
}
static int pwNamed;
#include "pw_project.inc"
#include "pw_tools.inc"
static void pw_store(bool save){
 char path[512],tmp[530];snprintf(path,sizeof path,"%s/patchwork.kit",W.dataDir);
 if(pwNamed)snprintf(path,sizeof path,"%s/patchwork-%02d.kit",W.dataDir,pwNamed);
 snprintf(tmp,sizeof tmp,"%s.tmp",path);
 FILE *f=fopen(save?tmp:path,save?"wb":"rb");if(!f){if(save||pwNamed)pw_note(save?"SAVE FAILED":"SLOT EMPTY");return;}
 int header[]={0x50573131,pwBpm,pwSwing,pwVolume,pwDry};
 #define PW_IO(x,n) do{if((save?fwrite(x,1,n,f):fread(x,1,n,f))!=(size_t)(n))goto fail;}while(0)
 PW_IO(header,sizeof header);
 if(header[0]!=0x50573131||header[1]<45||header[1]>220||header[2]<0||header[2]>35||header[3]<0||header[3]>100)goto fail;
 pwBpm=header[1];pwSwing=header[2];pwVolume=header[3];pwDry=!!header[4];
 for(int i=0;i<64;i++){
  PwPad p=pwPads[i];
  int data[25]={p.n,p.a,p.b,p.tune*100,p.tone*1000,p.gain*1000,p.loop+2*p.choke,p.reverse,p.mute};
  for(int j=0;j<16;j++)data[j+9]=pwBeat[i][j];
  PW_IO(data,sizeof data);
  if(data[0]<0||data[0]>PW_MAX||data[1]<0||data[2]>data[0]||data[2]<data[1]||(data[0]&&data[2]==data[1]))goto fail;
  if(save){if(p.n)PW_IO(p.pcm,p.n*4);}
  else{
   p=(PwPad){.n=data[0],.a=data[1],.b=data[2],.tune=clampf(data[3]/100.f,-24,24),.tone=clampf(data[4]/1000.f,.01f,1),
     .gain=clampf(data[5]/1000.f,0,2),.loop=data[6]&1,.choke=(unsigned)data[6]<36?data[6]/2:0,.reverse=!!data[7],.mute=!!data[8]};
   if(p.n){
    p.pcm=malloc(p.n*4u);if(!p.pcm)goto fail;
    if(fread(p.pcm,4,p.n,f)!=(size_t)p.n){free(p.pcm);goto fail;}
   }
   pw_replace(i,p);
   for(int j=0;j<16;j++)pwBeat[i][j]=data[j+9]>0&&data[j+9]<16384?data[j+9]:0;
  }
 }
 if(!pw_extra(f,save))goto fail;
 if(fclose(f)) {pw_note("FILE ERROR");return;}
 if(save){
#ifdef _WIN32
  if(!MoveFileExA(tmp,path,MOVEFILE_REPLACE_EXISTING)){pw_note("SAVE FAILED");return;}
#else
  if(rename(tmp,path)){pw_note("SAVE FAILED");return;}
#endif
 }
 pwChanged=false;pw_note(save?"KIT SAVED":"KIT RESTORED");return;
fail:
 fclose(f);pw_note("KIT FILE ERROR");
 #undef PW_IO
}
static void pw_save_exit(void){if(pwChanged)pw_store(true);}
static Q4 pwAngle(void){return qaxis(v3(1,0,0),-.39f);}
static V3 pwCenter(void){return v3(-.136f,1.444f,-.302f);}
#define PW_UNIT .00152f
static V3 pw_at(float x,float y,float z){
 return in_w(IN_CUT,vadd(pwCenter(),qrot(pwAngle(),vmul(v3(x-200,230-y,z),PW_UNIT))));
}
static V3 pw_local(V3 at){
 V3 p=vmul(qrot(qconj(pwAngle()),vsub(in_l(IN_CUT,at),pwCenter())),1/PW_UNIT);
 return v3(200+p.x,230-p.y,p.z);
}
typedef struct{int x,y,w,h;const char *s;int color;} PwKey;
static const PwKey pwKeys[]={
 {38,145,32,16,"SAMPLE",0},{78,145,32,16,"SEQ",0},{38,170,32,16,"PAD FX",1},{78,170,32,16,"KNOB FX",1},
 {38,205,32,22,"SHIFT",0},{78,205,32,18,"BANK",0},{38,365,32,19,"ERASE",0},{78,365,32,19,"REPEAT",0},
 {322,145,32,16,"CHOP",2},{362,145,32,16,"MUTE",2},{322,170,32,16,"LOOP",2},{362,170,32,16,"16 LVL",2},
 {322,205,32,18,"SELECT",0},{362,205,32,18,"TEMPO",0},{322,300,32,17,"-",0},{362,300,32,17,"+",0},
 {322,334,32,18,"SMP REC",3},{362,334,32,18,"SEQ REC",3},{322,365,32,22,"STOP",0},{362,365,32,22,"PLAY",4},
 {165,22,27,12,"TRIM",0},{200,22,27,12,"TUNE",0},{235,22,27,12,"FILES",0},
 {55,70,46,46,"MAIN",5},{128,157,38,38,"K1",5},{200,157,38,38,"K2",5},{272,157,38,38,"K3",5},
 {342,257,51,51,"DATA",5},{56,283,32,94,"LEVEL",6}
};
#define PW_NKEY (sizeof pwKeys/sizeof *pwKeys)
static int pw_target(V3 at,bool drop){
 V3 p=pw_local(at);
 if(!drop&&p.x>416&&p.x<528&&p.y>=64&&p.y<424&&p.z>-14&&p.z<34)return 60+(int)((p.y-64)/36);
 if(p.z<(drop?-42:-15)||p.z>(drop?76:33))return -1;
 if(p.x>=100&&p.x<300&&p.y>=190&&p.y<390)
  return (3-(int)((p.y-190)/50))*4+(int)((p.x-100)/50);
 if(!drop&&fabsf(p.x-200)<53&&fabsf(p.y-76)<39)return 45;
 if(!drop)for(int i=0;i<PW_NKEY;i++){
  PwKey k=pwKeys[i];if(fabsf(p.x-k.x)<k.w*.5f+3&&fabsf(p.y-k.y)<k.h*.5f+4)return 16+i;
 }
 return -1;
}
static void pw_play(int i,int vel,int pitch){
 if(!pwPads[i].n){pw_note("EMPTY - DROP SLICE");return;}
 pw_queue(i,(pitch+32)*256+vel);
 if(pwRecord)pwChanged=true;
}
static bool pwFiles;
static int pwFile,pwLoading=-1;
static void pw_hit(int pad,int vel){
 int i=pwBank*16+pad;
 if(pwBounceState)return;
 if(pwFiles){pwSel=i;pwDirty=true;return;}
 if(pwFull)vel=127;
 if(pwSelect){pwSel=i;pwSelect=false;pwDirty=true;pw_note("SELECTED");return;}
 if(pwMode==5){pw_enter();pwFx=pwFx==pad+1?0:pad+1;pw_exit();pw_note(pwFXNames[pwFx]);pwChanged=true;return;}
 if(pwMode==6){pw_enter();pwSolo=pwSolo==i?-1:i;pw_exit();pw_note(pwSolo<0?"SOLO OFF":"SOLO");return;}
 if(pwMode==1){
  if(pwLevels<2)pw_play(pwSel,pwLevels?7+8*pad:vel,pwLevels?0:pad-4);
  else pw_queue(pwSel,((pad+(pwLevels==2?1:17))<<14)+8192+vel);
  return;
 }
 if(pwMode==2){pwEvent=pad;int step=pw_slot(pad);pwBeat[pwSel][step]=pwBeat[pwSel][step]?0:8292;pwChanged=pwDirty=true;return;}
 pwSel=i;pwDirty=true;PwPad *p=pwPads+i;

 if(pwMode==3){pw_enter();p->mute=!p->mute;pw_exit();pwChanged=true;pw_note(p->mute?"MUTED":"UNMUTED");return;}
 if(pwMode==4){pw_replace(i,(PwPad){0});for(int j=0;j<64;j++)pwBeat[i][j]=0;pwMode=0;pwChanged=true;pw_note("PAD ERASED");return;}
 pw_note(p->loop?"LOOP":"ONE SHOT");pw_play(i,vel,0);
}
static void pw_source_drop(int pad,const int16_t *pcm,CutRange r){
 int i=pwBank*16+pad;
 if(pwLoading==i||pwCapture){pw_note("PAD BUSY");return;}
 pwFiles=false;
 int group=pwPads[i].choke;
 if(!pw_copy(i,pcm+2*r.a,r.b-r.a)){pw_note("COPY FAILED / MAX 60S");return;}
 pw_enter();pwPads[i].choke=group;pw_exit();
 pwSel=i;pwMode=0;pwSelect=false;pwChanged=true;cutStop=true;pw_note("SLICE COPIED");pw_play(i,108,0);
}
static void pw_drop(int pad){
 pw_source_drop(pad,boardCut.pcm,boardCut.list.part[boardCut.list.selected]);
}
static int pwPage;
static void pw_adjust(int k,float x){
 if(pwFiles){
  if(k==27){pwFile=(int)roundf(x*fmaxf(0,mi_sample_count()-1));pwDirty=true;}
  return;
 }
 PwPad *p=pwPads+pwSel;
 if(pwBounceState||pwCapture)return;
 if(pwEdit>=0&&k>=24&&k<=27){
  if(k==27){pwEdit=(int)roundf(x*(EDIT_COUNT-1));pwConfirm=0;pwDirty=true;return;}
  PwParam p=pw_param(k-24);pw_param_set(k-24,p.min+(int)roundf(x*(p.max-p.min)));return;
 }
 if(!pwPage&&(k==24||k==25)){
  if(!p->n)return;
  if(k==24)p->a=(int)(x*(p->b-1));
  else p->b=p->a+1+(int)(x*(p->n-p->a-1));
  pw_publish_trim(pwSel);pwChanged=pwDirty=true;return;
 }
 pw_enter();
 if(k==23)pwVolume=roundf(x*100);
 if(k==28)p->gain=x*1.6f;
 if(k==27)pwBpm=45+roundf(x*175);
 if(k>=24&&k<=26){
  if(pwPage==0){
   if(k==26)p->gain=x*1.6f;
  }else{
   if(k==24)p->tune=roundf(x*48)-24;
   if(k==25)p->tone=.015f+.985f*x*x;
   if(k==26)pwSwing=roundf(x*35);
  }
 }
 pw_exit();pwChanged=pwDirty=true;
}
static float pw_value(int k){
 PwPad p=pwPads[pwSel];
 if(k==23)return pwVolume*.01f;
 if(k==28)return p.gain/1.6f;
 if(pwEdit>=0&&k>=24&&k<=27){
  if(k==27)return pwEdit/(float)(EDIT_COUNT-1);
  PwParam a=pw_param(k-24);return (a.val-a.min)/fmaxf(1,a.max-a.min);
 }
 if(pwFiles&&k==27)return pwFile/fmaxf(1,mi_sample_count()-1);
 if(k==27)return (pwBpm-45)/175.f;
 if(!pwPage)return k==24?p.a/fmaxf(1,p.b-1):k==25?(p.b-p.a-1)/fmaxf(1,p.n-p.a-1):p.gain/1.6f;
 return k==24?(p.tune+24)/48:k==25?sqrtf(fmaxf(0,(p.tone-.015f)/.985f)):pwSwing/35.f;
}
static void pw_chop(void){
 if(!boardCut.list.count||boardCut.hand>=0){pw_note("LOAD SPLICE FIRST");return;}
 CutList l=boardCut.list;
 if(l.count==1){
  CutRange r=l.part[0];int n=cut_length(r),parts=n/CUT_MIN;if(parts>pwChopParts)parts=pwChopParts;
  if(!parts)return;
  int last=r.a;
  for(int i=1;i<=parts;i++){
   int pos=r.a+(int)((long long)n*i/parts);
   if(i!=parts&&!pwEqual){
    int window=n/(parts*5),best=0,at=pos;
    for(int j=pos-window;j<pos+window;j+=16){
     int score=0;
     for(int c=0;c<2;c++)score+=abs(boardCut.pcm[2*j+c])-abs(boardCut.pcm[2*(j-32)+c]);
     if(score>best+256){at=j;best=score;}
    }
    pos=at;
   }
   l.part[i-1]=(CutRange){last,pos};last=pos;
  }
  l.count=parts;
 }
 int done=0;
 for(int j=0;j<16&&j<l.count;j++){
  CutRange r=l.part[j];int i=pwBank*16+j;
  if(!pwPads[i].n&&pw_copy(i,boardCut.pcm+2*r.a,cut_length(r)))done++;
 }
 if(done)pwChanged=true;
 pw_note(done?"CHOPPED TO EMPTY PADS":"BANK FULL / TRY BANK");
}
#include "pw_actions.inc"
static void pw_key(int k){
 PwPad *p=pwPads+pwSel;pwDirty=true;
 if(pwBounceState&&k!=18)return;
 if(pwFiles){
  int n=mi_sample_count();
  if(k==22||k==18){pwFiles=false;pw_note("READY");if(k==18){pwRun=pwRecord=0;pwStop=1;}}
  else if(k==5){pwBank=(pwBank+1)%4;pwSel=pwBank*16+pwSel%16;}
  else if(n&&(k==14||k==15)){pwFile=(pwFile+n+(k==15?1:-1))%n;pw_note("SELECT TO LOAD");}
  else if(n&&k==12&&pwLoading<0){
   int ok=mi_import_start(pwFile,PW_MAX);
   if(ok>0){pwLoading=pwSel;pw_note("LOADING WAV");}
   else pw_note(ok<0?"TOO LONG / MAX 60S":"LOAD FAILED");
  }
  return;
 }
 if(pwLoading>=0&&k!=18)return;
 if(k==29||(pwShift&&k==3)){pwEdit=pwEdit>=0?-1:0;pwShift=false;pwConfirm=0;pw_note(pwEdit<0?"PLAY":"K1 K2 K3 TO EDIT");return;}
 if(pwEdit>=0){
  if(k==14||k==15){pwEdit=(pwEdit+EDIT_COUNT+(k==15?1:-1))%EDIT_COUNT;pwConfirm=0;pw_note("K1 K2 K3 TO EDIT");return;}
  if(k==6&&pw_lock_key(0)){
   if(pwConfirm!=99){pwConfirm=99;pw_note("ERASE AGAIN: PAGE AUTO");return;}
   pw_enter();
   for(int s=0;s<64;s++)for(int i=0;i<24;i++){
    PwLockEvent *e=pwLanes[pwSeq][s].e+i;
    if(e->key&&(e->key>=13||e->pad==pwSel))for(int j=0;j<3;j++)if(e->key==pw_lock_key(j))*e=(PwLockEvent){0};
   }
   pw_exit();pwConfirm=0;pwChanged=true;pw_note("AUTOMATION CLEARED");return;
  }
  if(k==12){pw_apply();return;}
  if(k!=18&&k!=19){pwEdit=-1;pwConfirm=0;}
 }
 if(k==4){pwShift=!pwShift;pw_note(pwShift?"SHIFT   MUTE = CHOKE":"READY");return;}
 switch(k){
 case 0:
  if(pwShift&&p->n&&boardCut.hand<0&&sendLoop.state==SEND_IDLE){
   int n=p->b-p->a;int16_t *src=malloc(n*4u);
   if(!src){pw_note("OUT OF MEMORY");break;}
   memcpy(src,p->pcm+2*p->a,n*4u);
   while(atomic_flag_test_and_set(&cutLock)){}
   audition.list.count=0;audition.pcm=NULL;audition.head=-1;
   free(boardCut.pcm);boardCut.pcm=src;boardCut.frames=n;boardCut.bank=2;
   boardCut.depth=0;cut_reset();atomic_flag_clear(&cutLock);
   pw_note("SENT TO SPLICE");
  }else{pwMode=0;pw_note("PLAY PADS");}
  break;
 case 1:if(pwShift){pwEdit=EDIT_STEP;pwMode=2;break;}pwMode=pwMode==2?0:2;pw_note(pwMode?"EDIT STEPS":"PLAY PADS");break;
 case 2:
  if(pwShift){pwDry=!pwDry;pwChanged=true;pw_note(pwDry?"BYPASS PEDALS":"PEDALS ON");}
  else{pwMode=pwMode==5?0:5;pw_note(pwMode?"PAD FX / TAP TO LATCH":"PLAY PADS");}break;
 case 3:pwEdit=EDIT_FX;break;
 case 5:if(pwShift){pwMode=pwMode==6?0:6;pw_note(pwMode?"TAP TO SOLO":"PLAY PADS");break;}pwBank=(pwBank+1)%4;pwSel=pwBank*16;pwMode=0;pw_note("BANK SELECT");break;
 case 6:
  if(pwShift){for(int j=0;j<16;j++)pwBeat[pwSel][pw_slot(j)]=0;pwChanged=true;pw_note("STEPS CLEARED");}
  else{pwMode=pwMode==4?0:4;pw_note(pwMode?"ERASE - TAP PAD":"READY");}break;
 case 7:pwRepeat=!pwRepeat;pw_note(pwRepeat?"REPEAT ON":"REPEAT OFF");break;
 case 8:pw_chop();break;
 case 9:
  if(pwShift){
   pw_enter();p->choke=(p->choke+1)%18;pw_exit();pwChanged=true;
   char msg[28];snprintf(msg,sizeof msg,"CHOKE  %s",pw_choke_name(p->choke));pw_note(msg);break;
  }
  pwMode=pwMode==3?0:3;pw_note(pwMode?"TAP TO MUTE":"PLAY PADS");break;
 case 10:pw_enter();if(!pwShift)pwShape[pwSel].gate=0;if(pwShift)p->reverse=!p->reverse;else p->loop=!p->loop;pw_exit();pwChanged=true;
  pw_note(pwShift?(p->reverse?"REVERSE":"FORWARD"):(p->loop?"LOOP ON":"LOOP OFF"));break;
 case 11:pwMode=pwMode==1?0:1;pw_note(pwMode?"CHROMATIC":"PLAY PADS");break;
 case 12:if(pwShift)pw_store(true);else{pwSelect=true;pw_note("CHOOSE PAD");}break;
 case 13:{if(pwShift){pw_enter();pwClick=(pwClick+1)%3;pw_exit();pwChanged=true;pw_note(!pwClick?"CLICK OFF":pwClick==1?"CLICK ON":"CLICK RECORD");break;}static double last;double now=W.clock;if(now-last>.27&&now-last<1.34)pwBpm=clampf(roundf(60/(now-last)),45,220);last=now;pwChanged=true;break;}
 case 14:case 15:pwBpm=clampf(pwBpm+(k==15?1:-1),45,220);pwChanged=true;break;
 case 16:
  if(pwCapture==1)pwCapture=2;
  else if(!pwCapture&&pwInputs){pwDest=pwSel;pwRecorded=0;pwCapture=1;pw_note("RECORDING");}
  else if(!pwInputs)pw_note("PATCH INPUT FIRST");break;
 case 17:pwRecord=!pwRecord;pwRun=1;pw_note(pwRecord?"OVERDUB":"PLAY");break;
 case 18:if(pwCapture==1)pwCapture=2;pwRun=pwRecord=0;pwStop=1;pw_note("STOP");break;
 case 19:pwRun=!pwRun;if(!pwRun)pwRecord=0;pw_note(pwRun?"PLAY":"PAUSE");break;
 case 20:pwPage=0;break;
 case 21:pwPage=1;break;
 case 22:
  if(pwCapture||pwRecord){pw_note("STOP REC FIRST");break;}
  pwFiles=true;pwSelect=false;pwMode=0;pw_note("SELECT TO LOAD");break;
 }
 pwShift=false;
}
static bool pw_grip(int h,bool down,bool fresh,V3 at,Haptic *hp){
 int t=pwHeld[h];V3 p=pw_local(at);
 if(t>=0){
  if(!down){if(pwGatePad[h]>=0){pwGateOff[pwGatePad[h]]=1;pwGatePad[h]=-1;}pwHeld[h]=-1;return true;}
  if(t>=39&&t<=44)pw_adjust(t-16,clampf(t==44?(330-p.y)/94:pwBase[h]+(pwFrom[h]-p.y+p.x-pwFrom[2+h])/110,0,1));
  return true;
 }
 if(!fresh||boardCut.hand==h||standMove.hand>=0)return false;
 t=pw_target(at,false);if(t<0)return false;
 pwHeld[h]=t;pwRepeatTime[h]=0;
 if(t>=60){
  int j=t-60;
  if(pwCapture)pw_note("STOP REC TO PATCH");
  else{
   pwInputs=j==9?0:j==8?127:j==7?128:(pwInputs&127)^(1u<<j);
   pw_note(pwInputs==128?"ROOM MIX":pwInputs?"DIRECT INPUTS":"INPUT OFF");
  }
 }else if(t==45)pw_key(29);
 else if(t<16){
  if(!pwFiles&&!pwSelect&&pwMode<=1)pwGatePad[h]=pwMode==1?pwSel:pwBank*16+t;
  pw_hit(t,112);
 }
 else if(t<39)pw_key(t-16);
 else{pwFrom[h]=p.y;pwFrom[h+2]=p.x;pwBase[h]=pw_value(t-16);if(t==44)pw_adjust(28,clampf((330-p.y)/94,0,1));}
 buzz(hp,.35f,.019f);return true;
}
static void pw_update(float dt,Haptic *hp){
 static bool init;
 if(pwBounceState==3){
  PwPad mix={.pcm=pwBounce,.b=pwBounceN,.n=pwBounceN};
  pw_write_audio(mix);free(pwBounce);pwBounce=NULL;pwBounceState=0;
 }
 if(!init){init=true;pw_store(false);}
 if(pwLoading>=0){
  int16_t *pcm=NULL;int n=mi_import_poll(&pcm);
  if(n){
   int i=pwLoading;pwLoading=-1;
   if(n<0)pw_note("READ FAILED");
   else{
    pw_replace(i,(PwPad){.pcm=pcm,.n=n,.b=n,.tone=1,.gain=1,.choke=pwPads[i].choke});
    pwBank=i/16;pwSel=i;pwChanged=true;pwFiles=false;pw_note("WAV LOADED");pw_play(i,108,0);
   }
  }
 }
 static int prev=-1,counter;
 if(pwStep!=prev){prev=pwStep;pwDirty=true;}
 if((pwCapture||pwRun)&&++counter%5==0)pwDirty=true;
 if(pwCapture==3){
  pwSel=pwDest;pwBank=pwSel/16;
  if(pwNorm)pw_normalize(pwBuffer,pwRecorded);
  if(pw_copy(pwSel,pwBuffer,pwRecorded)){pwChanged=true;pw_note("REC SAVED");}
  else pw_note("NO RECORDING");
  pwCapture=0;
 }
 for(int i=0;i<64;i++)pwFlash[i]=atomic_exchange(pwGlow+i,0)?.115f:fmaxf(0,pwFlash[i]-dt);
 for(int h=0;h<2;h++){
  if(pwHeld[h]>=0){
   if(pwHeld[h]<16&&pwRepeat&&(pwRepeatTime[h]+=dt)>60.f/(pwBpm*pwRepeatDiv)){
    pwRepeatTime[h]=0;if(!pwFiles&&!pwSelect&&pwMode<=1)pw_hit(pwHeld[h],108);
   }
   continue;
  }
  if(boardCut.hand==h||IN.pressed[h])continue;
  V3 p[MAX_HEADS],pp[MAX_HEADS];int id[MAX_HEADS],n=in_points(h,p,pp,id);
  for(int j=0;j<n;j++){
   V3 a=pw_local(pp[j]),b=pw_local(p[j]);
   float plane=14+(W.empty[h]?.009f:TIP_R)/PW_UNIT;
   if(a.z<=plane||b.z>plane||vlen(vsub(p[j],pp[j]))>.48f)continue;
   V3 u=vlerp(a,b,(a.z-plane)/(a.z-b.z));V3 hit=pw_at(u.x,u.y,14);
   int t=pw_target(hit,false);
   if(t>=0&&t<16){
    pw_hit(t,clampf(25+(a.z-b.z)*PW_UNIT*43/fmaxf(dt,.001f),32,127));buzz(hp+h,.4f,.018f);
   }else if(j==0&&!W.empty[h]&&((t>=16&&t<39)||t==45||t>=60)){
    static double last[2];
    if(W.clock-last[h]>.12&&pw_grip(h,true,true,hit,hp+h)){
     pw_grip(h,false,false,hit,hp+h);last[h]=W.clock;
    }
   }
  }
 }
}
static void pw_face(void){
 static uint32_t pixels[1600*1536];
 Canvas c={pixels,1600,1536};
 cv_clear(&c,rgb(0xd4d0c4));
 #define PW_RECT(x,y,w,h,t) cv_rect(&c,(x)*3,(y)*3,(w)*3,(h)*3,rgb(t))
 #define PW_TEXT(s,x,y,k,t) cv_text(&c,s,3*(x),3*(y),k,rgb(t),1)
 PW_RECT(6,6,388,116,0x13141a);
 PW_RECT(99,188,202,204,0x111419);
 PW_RECT(11,395,378,60,0x555155);
 PW_TEXT("PW",47,10,4,0xea303a);
 PW_TEXT("STUDIO",47,30,1,0xf55a52);
 PW_TEXT("PATCHWORK",328,12,4,0xf24542);
 PW_TEXT("MAIN VOLUME",55,98,2,0xf0eee2);
 for(int j=0;j<17;j++)for(int i=0;i<20;i++)cv_disc(&c,911+i*12+(j%2)*5,125+j*12,4,rgb(0x353539));
 PW_RECT(43,235,26,98,0xb1aca6);PW_RECT(51,237,10,94,0x27272d);
 PW_TEXT("MODE",58,126,1,0x19191b);PW_TEXT("PAD PLAY",342,126,1,0x19191b);
 PW_TEXT("SAVE KIT",322,217,1,0x333335);PW_TEXT("REVERSE",322,181,1,0x333335);
 PW_TEXT("TAP SCREEN FOR EDIT",200,118,1,0x19191b);
 PW_TEXT("K1",128,178,1,0x19191b);PW_TEXT("K2",200,178,1,0x19191b);PW_TEXT("K3",272,178,1,0x19191b);
 for(int i=0;i<PW_NKEY;i++){
  PwKey k=pwKeys[i];if(k.color>=5)continue;
  int x=k.x-k.w/2,y=k.y-k.h/2;
  PW_RECT(x-1,y-1,k.w+2,k.h+2,0x151619);
  PW_RECT(x,y,k.w,k.h,k.color==2?0x1479a7:k.color==1?0xd34b1d:0x35353a);
  PW_TEXT(k.s,k.x,k.y-3,1,0xffffff);
 }
 for(int i=0;i<16;i++){
  char s[8];snprintf(s,sizeof s,"%02d",i+1);
  PW_TEXT(s,125+i%4*50,384-i/4*50,1,0xddd7c4);
 }
 PW_RECT(412,28,118,407,0x24252b);
 PW_TEXT("PATCH IN",471,40,3,0xeebc78);
 const char *labels[]={"FM-1","MERIDIAN","LOOM","SWARM","PULSE","SPLICE","LOOPER","ROOM MIX","ALL DIRECT","NONE"};
 for(int j=0;j<10;j++){
  PW_RECT(418,64+36*j,106,33,j==7?0x645035:0x32363b);
  PW_TEXT(labels[j],483,76+36*j,2,0xf1eadc);
 }
 pwFace=gfx_tex_create(1600,1536,pixels,false);
 #undef PW_RECT
 #undef PW_TEXT
}
static void pw_screen(void){
 static uint32_t buf[512*360];Canvas c={buf,512,360};char s[64];
 PwPad p=pwPads[pwSel];cv_clear(&c,rgb(0x091323));
 cv_rect(&c,0,0,512,48,rgb(0x29415a));
 snprintf(s,sizeof s,"%c%02d  %3d BPM  %s  %s",65+pwSel/16,1+pwSel%16,pwBpm,pw_choke_name(p.choke),pwRecord?"OVERDUB":pwRun?"PLAY":"STOP");
 cv_text(&c,s,16,7,2,rgb(0xffeee3),0);
 if(p.n){
  for(int x=0;x<500;x++){
   int a=x*p.n/500,b=(x+1)*p.n/500,m=0,step=(b-a)/48+1;
   for(int j=a;j<b;j+=step)for(int i=0;i<2;i++)if(abs(p.pcm[2*j+i])>m)m=abs(p.pcm[2*j+i]);
   int y=clampf(m/230,1,66);
   cv_rect(&c,6+x,121-y,1,y*2,rgb(a<p.a||a>=p.b?0x514939:0xffbd3a));
  }
 }else cv_text(&c,"DROP SLICE",256,96,3,rgb(0xf1b457),1);
 if(pwCapture)snprintf(s,sizeof s,"REC  %.2f / %d SEC",pwRecorded/32000.,pwRecSecs);
 else snprintf(s,sizeof s,"%.2fs  %+d ST  %s%s",(p.b-p.a)/32000.,(int)p.tune,p.loop?"LOOP ":"",p.reverse?"REV":"");
 cv_text(&c,s,14,193,2,rgb(0x83dceb),0);
 for(int j=0;j<16;j++)cv_rect(&c,8+j*31,236,27,18,rgb(pwStep==pw_slot(j)?0xffffdb:pwBeat[pwSel][pw_slot(j)]?0xeb7751:0x324760));
 cv_text(&c,pwNote,12,264,2,rgb(0xffc477),0);
 cv_text(&c,pwPage?"PITCH    FILTER    SWING":"START     END      LEVEL",12,312,2,rgb(0xecf0fd),0);
 if(pwFiles){
  int n=mi_sample_count();
  cv_clear(&c,rgb(0x091323));
  snprintf(s,sizeof s,"FILES %d/%d    PAD %c%02d",n?pwFile+1:0,n,'A'+pwSel/16,pwSel%16+1);
  cv_text(&c,s,12,10,2,rgb(0xffc477),0);
  for(int j=-1;j<=1;j++){
   if(pwFile+j<0||pwFile+j>=n)continue;
   snprintf(s,sizeof s,"%.29s",mi_sample_name(pwFile+j));
   if(!j)cv_rect(&c,0,99,512,52,rgb(0x33536c));
   cv_text(&c,s,12,110+j*52,2,rgb(j?0x99bccc:0xfff6da),0);
  }
  if(!n)cv_text(&c,"ADD WAV TO PULSE / RESTART",12,103,2,rgb(0xffcc87),0);
  cv_text(&c,"DATA OR +/-   PAD TO TARGET",12,210,2,rgb(0x83dceb),0);
  cv_text(&c,pwNote,12,260,2,rgb(0xffc477),0);
  cv_text(&c,"FILES TO EXIT",12,306,2,rgb(0xeeeeee),0);
 }
 if(pwEdit>=0)pw_tools_screen(&c);
 if(!pwLCD)pwLCD=gfx_tex_create(512,360,buf,false);else gfx_tex_update(pwLCD,512,360,buf);
 pwDirty=false;
}
static void pw_draw(void){
 if(!pwFace)pw_face();
 if(pwDirty||!pwLCD)pw_screen();
 Q4 q=qmul(IN.q[IN_CUT],pwAngle()),cyl=qmul(q,qaxis(v3(1,0,0),M_PI/2));
 #define PBOX(x,y,z,w,h,d,t,e) boxq(pw_at(x,y,z),q,vmul(v3(w,h,d),PW_UNIT),hexcol(t,1),e)
 #define PCYL(x,y,z,w,h,t,e) gfx_draw(MESH_CYL,mtrs(pw_at(x,y,z),cyl,vmul(v3(w,h,w),PW_UNIT)),hexcol(t,1),0,NULL,e)
 #define PSURF(x,y,z,w,h,u,v) do{float uv[]={3.f*(u)/1600,3.f*(v)/1536,3.f*((u)+(w))/1600,3.f*((v)+(h))/1536};gfx_draw(MESH_QUAD,mtrs(pw_at(x,y,z),q,vmul(v3(w,h,1),PW_UNIT)),col(1,1,1,1),pwFace,uv,.56f);}while(0)
 PBOX(200,230,-28,399,459,39,0x27272a,.08f);
 PBOX(200,230,-9,402,461,18,0xd4cdbd,.22f);
 PSURF(200,230,.45f,400,460,0,0);
 PBOX(200,425,5,385,60,12,0x454548,.19f);
 PBOX(200,425,11,380,55,4,0x545357,.24f);
 for(int j=0;j<4;j++)PCYL(j%2?392:8,j<2?5:455,1,4,1,0x555456,.2f);
 // Rear rail clamps, stainless posts and pivot brackets, all in the Splice frame.
 Q4 rail=IN.q[IN_CUT],bolt=qmul(rail,qaxis(v3(1,0,0),M_PI/2));
 for(int side=-1;side<=1;side+=2){
  float x=-.136f+side*.222f;
  #define PW_MOUNT(y,z,w,h,d,t) boxq(in_w(IN_CUT,v3(x,y,z)),rail,v3(w,h,d),hexcol(t,1),.19f)
  PW_MOUNT(.884f,-.348f,.096f,.096f,.039f,0x24282e);
  PW_MOUNT(.926f,-.321f,.092f,.019f,.088f,0x545a60);
  PW_MOUNT(.842f,-.316f,.092f,.019f,.098f,0x45484d);
  PW_MOUNT(.957f,-.332f,.063f,.064f,.06f,0x383b40);
  PW_MOUNT(.968f,-.332f,.067f,.009f,.064f,0xa6aaac);
  PW_MOUNT(1.111f,-.332f,.038f,.282f,.039f,0x9ca5ab);
  PW_MOUNT(1.111f,-.311f,.024f,.275f,.004f,0xc5cacf);
  PW_MOUNT(1.233f,-.332f,.059f,.09f,.06f,0x454a4e);
  PW_MOUNT(1.238f,-.291f,.057f,.055f,.122f,0x676d73);
  PW_MOUNT(1.236f,-.244f,.087f,.098f,.024f,0x24272b);
  for(int j=-1;j<=1;j+=2)gfx_draw(MESH_CYL,mtrs(in_w(IN_CUT,v3(x+.031f*j,.936f,-.296f)),rail,v3(.014f,.006f,.014f)),hexcol(0xa6aaad,1),0,NULL,.33f);
  gfx_draw(MESH_CYL,mtrs(in_w(IN_CUT,v3(x,.954f,-.299f)),bolt,v3(.021f,.013f,.021f)),hexcol(0xbcbfc5,1),0,NULL,.2f);
  #undef PW_MOUNT
 }
 PBOX(200,76,3,114,88,6,0x040508,.1f);
 gfx_draw(MESH_QUAD,mtrs(pw_at(200,76,6.5f),q,vmul(v3(106,78,1),PW_UNIT)),col(1,1,1,1),pwLCD,NULL,1);
 for(int i=0;i<4;i++)PBOX(105,51+15*i,1,13,5,1,i==pwBank?0x4befc4:0x404246,.95f);
 for(int i=0;i<10;i++)PBOX(278,110-7*i,1,15,4,1,pwFlash[pwSel]*90>i?(i>7?0xff5934:0x61ff77):0x283431,.9f);
 for(int i=0;i<16;i++){
  int id=pwBank*16+i,x=125+i%4*50,y=365-i/4*50;
  bool lit=pwFlash[id]>0,over=pwHover==i&&boardCut.hand>=0;
  unsigned color=over?0x60ffc6:lit?0xffd37d:pwMode==2?(pwBeat[pwSel][pw_slot(i)]?0xff6634:0x353945):pwPads[id].mute?0xc43f36:id==pwSel?0xffac42:pwPads[id].n?0x36ddca:0x296cb4;
  PBOX(x,y-2,3,46,45,6,color,1);
  PBOX(x,y-2,lit?6:9,43,42,9,over?0x5ac5a4:lit?0xcdb592:0x73737b,.28f);
  PBOX(x,y-2,lit?11:14,40,39,2,over?0x92ffde:lit?0xf8cd81:0x959397,.26f);
 }
 for(int i=0;i<PW_NKEY;i++){
  PwKey k=pwKeys[i];int x=k.x,y=k.y;
  if(k.color==5){
   PCYL(x,y,2,k.w,3,0x252526,.1f);
   PCYL(x,y,12,k.w-6,20,0x9d9b98,.23f);
   PCYL(x,y,23,k.w-8,3,0xe3e0d5,.36f);
   float a=(pw_value(i)-.5f)*4.9f;
   for(int j=4;j<k.w/2-4;j+=2)PBOX(x+sinf(a)*j,y-cosf(a)*j,25,3,3,1,0x333338,.32f);
  }else if(k.color==6){
   float ty=330-pw_value(28)*94;
   PBOX(x,ty,10,23,30,18,0xbdbab3,.22f);PBOX(x,ty,20,22,3,2,0x15151a,.2f);
  }else{
   float z=pwHeld[0]==i+16||pwHeld[1]==i+16?3:7;
   PBOX(x,y,z*.5f,k.w,k.h,z,0x242629,.15f);
   PSURF(x,y,z+.4f,k.w,k.h,x-k.w/2,y-k.h/2);
   if(i>=16&&i<=19)PBOX(x,y+6,z+1,21,2,1,i==16&&pwCapture?0xff3b26:i==17&&pwRecord?0xff3b26:i==19&&pwRun?0x55ff8a:0x67676b,1);
  }
 }
 PBOX(471,231,-20,122,412,40,0x292932,.1f);
 PBOX(405,231,-25,24,330,10,0x17171e,.1f);
 PSURF(471,231,1,118,406,412,28);
 for(int i=0;i<10;i++){
  int y=82+36*i;bool on=i<8?(pwInputs&(1<<i))!=0:i==8?pwInputs==127:!pwInputs;
  PCYL(432,y,4,24,7,0xb9b6ac,.3f);PCYL(432,y,9,18,6,on?0x5df1cd:0x101318,on?1:.1f);
  PCYL(432,y,13,10,3,on?0x1c7360:0x09090b,.2f);
 }
 #undef PCYL
 #undef PBOX
 #undef PSURF
}
