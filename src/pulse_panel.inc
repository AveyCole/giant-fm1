// The contact IDs follow the panel rows from front to back.
enum { P_RUN=32,P_REC,P_PADS,P_PAGE,P_LEN,P_PATTERN,P_CHAIN,P_MUTE,P_MODEL,
 P_CLEAR,P_COPY,P_PASTE,P_SWING,P_FILL,P_SLOW,P_FAST };
static const char *machines[]={"KICK","SNARE","HAT","OPEN","TOM","METAL","FM","CHORD"};
static const char *macro[]={"PITCH","DECAY","COLOR","SHAPE","LEVEL","CHANCE","RATCHET","EVERY"};
static const char *actions[]={"RUN","REC","STEP","PAGE","LEN","PTN","LINK","MUTE","VOICE","CLR","COPY","PASTE","SWG","FILL","BPM-","BPM+"};
static const char *pulse_name(int m){return m<8?machines[m]:mi_has_sample(m-8)?"WAV":"MISS";}
static struct {
 int track,page,held[2],locked[2],initial[2],lane[2],pat[2],step[2];
 bool used[2],pads,record,hasCopy;
 Beat copy;
 V3 start[2],up[2];
 float keyFlash[16],buttonCooldown[2];
 bool buttonDown[2];
 float lit[24],clearTime[2],noticeTime;
 char notice[40];
 unsigned tex,screen;uint8_t models[8];
 char status[112];
} panel={.pads=true,.held={-1,-1}};
static Q4 pulse_rot(void){return qmul(IN.q[IN_DRUM],qaxis(v3(1,0,0),.23f));}
static V3 pulse_world(V3 l){return vadd(in_w(IN_DRUM,v3(0,.93f,0)),qrot(pulse_rot(),l));}
static V3 pulse_local(V3 w){return qrot(qconj(pulse_rot()),vsub(w,pulse_world(v3(0,0,0))));}
static V3 pulse_key(int n){
 if(n<16)return v3((n-7.5f)*.068f,.015f,.225f);
 if(n<24)return v3((n-19.5f)*.136f,.013f,.103f);
 if(n<32)return v3((n-27.5f)*.136f,.032f,-.025f);
 return v3((n-39.5f)*.068f,.012f,-.156f);
}
#include "pulse_browser.inc"
static int pulse_target(V3 w){
 int browser=wav_target(w);if(browser>=0)return browser;
 V3 p=pulse_local(w);
 if(fabsf(p.x)>.57f||p.y<-.036f||p.y>.102f)return -1;
 for(int n=0;n<48;n++){
  V3 d=vsub(p,pulse_key(n));
  if(fabsf(d.x)<(n>=16&&n<24?.06f:n>=24&&n<32?.048f:.034f)&&fabsf(d.z)<(n<16?.05f:.045f))return n;
 }
 return -1;
}
// Keep the contact marker on the face of the actual held control.
static V3 pulse_cursor(int h,V3 at){
 if(!IN.placed)return at;
 int n=panel.held[h];
 bool held=n>=0;
 if(!held)n=pulse_target(at);
 if(n<0||n>=WAV_ROW)return at;
 V3 a=pulse_key(n);
 if(n>=24&&n<32)a.y=.074f;
 else a.y+=(n<16?.015f:n<24?.0135f:.013f)+.010f-(held?.006f:0);
 if(!held&&pulse_local(at).y>a.y)return at;
 return pulse_world(a);
}
static void pulse_pad(int n,int v){
 int k=n<16?panel.track:n-16;
 int pitch=n<16?128+n:rack.beat[rack.pattern].lane[k].p[0];
 panel.track=k;panel.lit[n]=1;
 int head=atomic_load(&playhead);
 if(panel.record&&rack.run&&head>=0){
  Hit *h=&rack.beat[head/64].lane[k].step[head%64];
  h->vel=v;
  if(n<16){h->mask|=1;h->p[0]=pitch;}
  edited=true;
 }
 atomic_store(manual+k,(pitch<<8)|v);
}
static void pulse_notice(const char *msg){
 snprintf(panel.notice,sizeof panel.notice,"%s",msg);
 panel.noticeTime=1.2f;
}
static int selected_pulse_track(void){return panel.track;}
static void assign_loop(int pattern,int track,int slot){
 Lane *l=&rack.beat[pattern].lane[track];
 l->machine=8+slot;l->p[0]=64;l->p[1]=127;
 if(pattern==rack.pattern&&panel.track==track)wavPage=slot/4;
 edited=true;
 pulse_notice("LOOP LOADED");
}
static void pulse_clear(int h){
 Beat *b=&rack.beat[panel.pat[h]];
 if(panel.clearTime[h]>=1.2f){
  for(int k=0;k<8;k++)memset(b->lane[k].step,0,sizeof b->lane[k].step);
  pulse_notice("PATTERN CLEARED");
 }else{
  Hit *page=b->lane[panel.lane[h]].step+panel.step[h];
  memset(page,0,16*sizeof *page);
  pulse_notice("TRACK PAGE CLEARED");
 }
 edited=true;
}
static void pulse_action(int h,int n,Haptic *hp){
 int other=1-h,held=panel.held[other];
 bool onStep=held>=0&&held<16&&!panel.pads;
 Beat *b=&rack.beat[rack.pattern];Lane *l=&b->lane[panel.track];
 if(onStep){
  panel.used[other]=true;
  if(n==P_CLEAR){
   Hit *hit=&rack.beat[panel.pat[other]].lane[panel.lane[other]].step[panel.step[other]];
   hit->mask=0;panel.used[h]=true;pulse_notice("LOCKS CLEARED");edited=true;
  }
  return;
 }
 if(n>=WAV_ROW){wav_action(n,l);return;}
 switch(n){
 case P_CLEAR:
    panel.step[h]=16*panel.page;
    panel.clearTime[h]=0;
    return;
 case P_RUN:rack.run=!rack.run;if(!rack.run)panel.record=false;break;
 case P_REC:panel.record=!panel.record;if(panel.record){rack.run=true;panel.pads=true;}break;
 case P_PADS:panel.pads=!panel.pads;panel.record=false;pulse_notice(panel.pads?"CHROMATIC":"STEP EDIT");break;
 case P_PAGE:panel.page=(panel.page+1)%b->pages;break;
 case P_LEN:b->pages=b->pages%4+1;panel.page%=b->pages;break;
 case P_PATTERN:rack.pattern=(rack.pattern+1)%4;panel.page=0;break;
 case P_CHAIN:rack.chain=!rack.chain;break;
 case P_MUTE:break;
 case P_MODEL:
    l->machine=l->machine>=8?panel.track:(l->machine+1)%8;
    break;
 case P_COPY:panel.copy=*b;panel.hasCopy=true;break;
 case P_PASTE:if(panel.hasCopy){*b=panel.copy;panel.page=0;}break;
 case P_SWING:b->swing=(b->swing+5)%35;break;
 case P_FILL:{
  // Rotate a Euclidean fill on this lane and page only. Preserve existing hits.
  static unsigned rotation;
  for(int j=0;j<16;j++){
   Hit *hit=&l->step[16*panel.page+j];
   if(!hit->vel&&(j*5+rotation)%16<5)hit->vel=j%4?67:104;
  }
  rotation+=3;break;
 }
 case P_SLOW:case P_FAST:dial_turn(SET_TEMPO,n==P_FAST?1:-1,hp);agent_bpm(W.set[SET_TEMPO]);break;
 }
 edited=true;
}
static bool pulse_grip(int h,bool g,bool fresh,V3 at,Haptic *hp){
 int n=panel.held[h],o=1-h;
 if(n<0){
  if(!fresh||standMove.hand>=0||(n=pulse_target(at))<0)return false;
  if(panel.held[o]==n)return true;
  if(n>=16&&n<24&&panel.held[o]>=0&&panel.held[o]<16&&!panel.pads)return true;
  panel.held[h]=n;panel.used[h]=false;panel.start[h]=at;
  panel.up[h]=qrot(W.hands[h].gripRot,v3(0,1,0));
  panel.lane[h]=panel.track;panel.pat[h]=rack.pattern;panel.step[h]=16*panel.page+n;
  panel.locked[h]=-1;buzz(hp,.29f,.016f);
  if(n<16){
   if(panel.held[o]==P_CLEAR){panel.used[o]=true;pulse_notice("STEP CLEARED");rack.beat[rack.pattern].lane[panel.track].step[panel.step[h]]=(Hit){0};panel.used[h]=true;edited=true;}
   else if(panel.pads){pulse_pad(n,105);panel.used[h]=true;}
  }else if(n<24){
   panel.track=n-16;
   int voice=rack.beat[rack.pattern].lane[panel.track].machine;
   if(mi_has_sample(voice-8))wavPage=(voice-8)/4;
   if(panel.held[o]==P_MUTE){panel.used[o]=true;rack.mute^=1u<<panel.track;}
   else pulse_pad(n,96);
   edited=true;
  }else if(n<32){
   int held=panel.held[o];
   if(held>=0&&held<16&&!panel.pads){
    panel.used[o]=true;panel.locked[h]=panel.step[o];
    panel.lane[h]=panel.lane[o];panel.pat[h]=panel.pat[o];
   }
   Lane *l=&rack.beat[panel.pat[h]].lane[panel.lane[h]];
   uint8_t p[8];memcpy(p,l->p,8);
   if(panel.locked[h]>=0)resolve_hit(l,l->step+panel.locked[h],p);
   panel.initial[h]=p[n-24];
  }else pulse_action(h,n,hp);
  return true;
 }
 if(!g){
  if(n==P_CLEAR&&!panel.used[h]&&W.hands[h].valid&&standMove.hand<0){
   pulse_clear(h);
   buzz(hp,.54f,.04f);
  }
  if(n==P_MUTE&&!panel.used[h]&&W.hands[h].valid){rack.mute^=1u<<panel.track;edited=true;}
  if(n<16&&!panel.used[h]&&W.hands[h].valid){
   Hit *hit=&rack.beat[panel.pat[h]].lane[panel.lane[h]].step[panel.step[h]];
   hit->vel=hit->vel?0:105;edited=true;
  }
  panel.held[h]=-1;return true;
 }
 if(n>=24&&n<32){
  int j=n-24;
  Lane *l=&rack.beat[panel.pat[h]].lane[panel.lane[h]];
  V3 delta=vsub(pulse_local(at),pulse_local(panel.start[h]));
  V3 up=qrot(W.hands[h].gripRot,v3(0,1,0));
  float turn=DIAL_SIGN*vdot(vcross(panel.up[h],up),qrot(pulse_rot(),v3(0,1,0)));
  float move=fabsf(delta.x)>fabsf(delta.z)?delta.x:-delta.z;
  int v=clampf(roundf(panel.initial[h]+(fabsf(turn)*.12f>fabsf(move)?-turn*74:move*650)),0,127);
  if(v!=panel.initial[h]||panel.used[h]){
   uint8_t *value=l->p+j;
   if(panel.locked[h]>=0){
    Hit *hit=l->step+panel.locked[h];hit->mask|=1<<j;
    if(!hit->vel)hit->vel=105;
    value=hit->p+j;
   }
   if(*value!=v||!panel.used[h]){*value=v;edited=true;}
   panel.used[h]=true;
  }
 }
 return true;
}
static void pulse_update(float dt,Haptic *out){
 for(int k=0;k<16;k++)panel.keyFlash[k]=fmaxf(0,panel.keyFlash[k]-dt);
 for(int h=0;h<2;h++)panel.buttonCooldown[h]=fmaxf(0,panel.buttonCooldown[h]-dt);
 panel.noticeTime=fmaxf(0,panel.noticeTime-dt);
 for(int h=0;h<2;h++)if(panel.held[h]==P_CLEAR&&!panel.used[h])panel.clearTime[h]+=dt;
 for(int i=0;i<24;i++)panel.lit[i]=fmaxf(0,panel.lit[i]-dt*6);
 if(rack.bpm!=W.set[SET_TEMPO]){rack.bpm=W.set[SET_TEMPO];edited=true;}
 if(rack.dry!=direct[4]){rack.dry=direct[4];edited=true;}
 for(int h=0;h<2;h++){
  if(panel.held[h]>=0||IN.grab[h]>=0)continue;
  V3 p[MAX_HEADS],pp[MAX_HEADS];int ids[MAX_HEADS];
  int count=in_points(h,p,pp,ids);
  // Use only the first head of a chord mallet for commands. A tap
  // follows the same press/release path as a grip, never a long hold.
  if(count && !W.empty[h]){
   V3 a=pulse_local(pp[0]),b=pulse_local(p[0]);
   float plane=.025f+TIP_R;
   if(b.y>plane+.014f)panel.buttonDown[h]=false;
   if(!panel.buttonDown[h]&&a.y>plane&&b.y<=plane){
    V3 contact=vlerp(a,b,(a.y-plane)/(a.y-b.y));
    V3 hit=pulse_world(contact);
    int key=pulse_target(hit);
    if(key>=P_RUN&&key<=P_FAST&&fabsf(contact.z-pulse_key(key).z)<.032f){
     panel.buttonDown[h]=true;
     if(panel.buttonCooldown[h]<=0 && panel.keyFlash[key-P_RUN]<=0 &&
        pulse_grip(h,true,true,hit,out+h)&&panel.held[h]==key){
      pulse_grip(h,false,false,hit,out+h);
      panel.keyFlash[key-P_RUN]=.10f;
      panel.buttonCooldown[h]=.10f;
     }
     continue;
    }
   }
  }else panel.buttonDown[h]=false;
  for(int i=0;i<count;i++){
   V3 a=pulse_local(pp[i]),b=pulse_local(p[i]);
   // Sweep the lower edge of each head through the tilted pad face.
   // Mallets play the front row even when fingers are editing steps.
   float radius=W.empty[h]?.010f:TIP_R;
   int n=-1;
   for(int row=0;row<2;row++){
    float plane=(row?.0265f:.030f)+radius;
    if(a.y<=plane||b.y>plane)continue;
    V3 contact=vlerp(a,b,(a.y-plane)/(a.y-b.y));
    int key=pulse_target(pulse_world(contact));
    if(key>=0&&key<24&&((key>=16)==row)){n=key;break;}
   }
   if(n<0||(n<16&&W.empty[h]&&!panel.pads))continue;
   int pad=n;
   if(panel.lit[pad]>.7f)continue;
   pulse_pad(pad,clampf(35+(a.y-b.y)*45/fmaxf(dt,.001f),35,127));
   buzz(out+h,.32f,.015f);
  }
 }
 publish_beat();
}
