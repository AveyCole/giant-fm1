
void monitorView(V3 *eye,Q4 *q){
 *eye=pc_w(vadd(PC_SCR_C,v3(0,.055f,.51f)));
 *q=qmul(pcRot,qaxis(v3(1,0,0),-.105f));
}
#include "locks.inc"
bool sizing(void){return startCard.open;}
static int deskTarget;
int desktop_target(void){return deskTarget;}
static int giantContact;
static void web_reach_hand(HandIn *h,V3 eye,Q4 look,bool press,int side){
 giantContact=-1;deskTarget=0;h->drumTarget=0;
 Q4 rig=qaxis(v3(0,1,0),W.rigYaw);
 V3 o=vadd(W.rigPos,qrot(rig,eye)),d=qrot(qmul(rig,look),v3(0,0,-1));
 h->valid=true;h->aimRot=h->gripRot=look;h->trigger=press;
 h->aimPos=h->gripPos=vadd(eye,vmul(qrot(look,v3(0,0,-1)),.15f));
 if(startCard.open||toy)return;
 float hubDist=ray_box(o,d,hub_c(),hub_q(),v3(.64f*shelfScale,.41f*shelfScale,.03f));
 float pcDist=ray_box(o,d,pc_w(PC_SCR_C),pcRot,v3(.34f,.30f,.025f));
 V3 hit;float best=5.8f;bool onGiant=false;
 // Hit the actual tilted panel or vertical string plane before horizontal keys.
 for(int n=0;n<3;n++){
  int k=n==0?IN_BED:n==1?IN_LOOM:IN_SWARM;
  V3 a=in_l(k,o),b=qrot(qconj(IN.q[k]),d);
  if(k==IN_BED){a=qrot(qconj(bed_panel_q()),vsub(a,BED_PANEL_C));b=qrot(qconj(bed_panel_q()),b);}
  float denom=n?b.z:b.y;if(denom>-.08f)continue;
  float t=-(n?a.z:a.y)/denom;
  if(t<.13f||t>=best)continue;
  V3 p=vadd(a,vmul(b,t));
  if(k==IN_LOOM){
   float octT=(.085f-a.z)/b.z;
   V3 oct=vadd(a,vmul(b,octT));
   if(octT>.13f&&octT<best&&loom_oct_hit(oct)){
    oct.z=press?.085f:.19f;hit=in_w(k,oct);best=octT;deskTarget=1;continue;
   }
   if(fabsf(p.x)>.54f||p.y<LOOM_Y0||p.y>LOOM_Y1)continue;
   p.z=press?-.012f:.089f;
  }else if(k==IN_SWARM){
   if(vlen(vsub(p,v3(0,SW_Y,0)))>SW_R)continue;
   p.z=press?0:.48f;
  }else{
   if(fabsf(p.x)>.51f||fabsf(p.z)>.119f)continue;
   p.y=press?.007f:.107f;p=vadd(BED_PANEL_C,qrot(bed_panel_q(),p));
  }
  hit=in_w(k,p);best=t;deskTarget=1;
 }
 for(int i=-1;i<IN_N;i++){
    if(i==IN_LOOM||i==IN_SWARM)continue;
    Q4 q=i<0?DQ:i==IN_DRUM?pulse_rot():IN.q[i];
    V3 c=i<0?DEV:in_w(i,v3(0,i==IN_DRUM?.93f:i==IN_BED?BED_TOP:.92f,0));
    V3 a=qrot(qconj(q),vsub(o,c)),b=qrot(qconj(q),d);
    if(b.y>-.12f)continue;
    float t=((i<0?KEY_TOP:i==IN_BED?.018f:.035f)-a.y)/b.y;
    V3 p=vadd(a,vmul(b,t));
    if(t<=.16f||t>=best||fabsf(p.x)>(i<0?BODY_W*.5f:.83f)||fabsf(p.z)>(i<0?BODY_D*.5f:.47f))continue;
    if(i==IN_BED){
     // White and black keys have different top planes.
     V3 black=vadd(a,vmul(b,(.030f-a.y)/b.y));
     int bk=bed_under(black);
     if(bk>=0&&bed_black(bk))p=black;
     int k=bed_under(p);if(k<0&&(fabsf(p.x)>.47f||p.z<.015f||p.z>.2f))continue;
     p.y=(k>=0&&bed_black(k)?.030f:.018f)+TIP_R+(press?-.008f:.116f);
    }else p.y=(i<0?floor_at(p.x,p.z):.015f)+TIP_R+(press?-.014f:.12f);
    if(i==IN_DRUM){
      if(fabsf(p.x)>.59f||fabsf(p.z)>.31f)continue;
      int pad=pulse_target(pulse_world(v3(p.x,.034f,p.z)));
      if(pad>=0&&pad<48){V3 center=pulse_key(pad);p.x=center.x;p.z=center.z;}
    }
    onGiant=i<0;best=t;hit=vadd(c,qrot(q,p));deskTarget=1;
 }
 {
   V3 a=loop_local(o),b=qrot(qconj(loop_rot()),d);
   if(b.z<-.08f){
    float t=-a.z/b.z;V3 p=vadd(a,vmul(b,t));
    if(t>.1f&&t<best&&fabsf(p.x)<.484f&&fabsf(p.y)<.21f){
     p.z=press?.01f:.12f;onGiant=false;hit=loop_at(p);best=t;deskTarget=1;
    }
   }
 }
 float limit=best;
 if(hubDist>=0)limit=fminf(limit,hubDist);
 if(pcDist>=0)limit=fminf(limit,pcDist);
 int jack=patch_ray(o,d,&limit);
 int drum=drum_trace(o,d,.026f,&limit);
 if(drum){
  deskTarget=1;h->drumTarget=drum;h->trigger=0;
  return;
 }
 if(jack>=0){deskTarget=1;return;}
 if(hubDist>=0||pcDist>=0)return;
 if(best<5.8f){
   V3 local=to_dev(hit);
   if(press && onGiant){
    float nearest=1e6f;
    for(int k=0;k<FM1_KEYS;k++){
     float l,r,a,b,top;key_rect(k,&l,&r,&a,&b,&top);
     float dist=fabsf(local.x-(l+r)*.5f);
     if(local.z>=a-.008f*fmSize&&local.z<=b+.008f*fmSize&&dist<=WSTEP*.5f&&dist<nearest){
      nearest=dist;giantContact=k;
     }
    }
   }
   // A mallet strike already follows the contact path. Do not also grip
   // whatever the virtual wrist crosses on the way down.
   h->trigger=0;
   if(press&&vlen(vsub(hit,in_w(IN_SWARM,v3(0,SW_Y,0))))<SW_R){
     h->gripPos=h->aimPos=qrot(qconj(rig),vsub(hit,W.rigPos));
     h->trigger=.55f;return;
   }
   if(W.empty[side]){
     hit.y-=TIP_R-.009f;
     h->gripPos=vsub(qrot(qconj(rig),vsub(hit,W.rigPos)),qrot(look,v3(side?-.024f:.024f,-.013f,-.088f)));
     return;
   }
   V3 hand=vsub(hit,vmul(d,MALLET_LEN));
   h->aimPos=h->gripPos=qrot(qconj(rig),vsub(hand,W.rigPos));
 }
}
// B places the virtual fingertips at the first reachable control on the aim ray.
// Keeping the distance on grip permits fader drags, twists and object moves.
void desktop_reach(HandIn *h,V3 eye,Q4 look,bool press){
 web_reach_hand(h,eye,look,press,1);
}
void desktop_grip(HandIn*h,V3 eye,Q4 look,bool grip,float roll){
 static float distance;
 bool carrying=boardCut.hand==1&&(boardCut.button<0||boardCut.button==WALL_TILE);
 bool cutting=boardCut.hand==1&&cut_tool_held();
 bool releasing=cutting||carrying||pwHeld[1]>=0;
 if(!grip&&!releasing){distance=0;return;}
 if(releasing&&!grip)h->trigger=0;
 Q4 rig=qaxis(v3(0,1,0),W.rigYaw);
 V3 o=vadd(W.rigPos,qrot(rig,eye)),d=qrot(qmul(rig,look),v3(0,0,-1));
 V3 a=pw_local(o),b=pw_local(vadd(o,d));
 if(b.z<a.z-.001f){
   float t=(a.z-12)/(a.z-b.z);
   if(t>.05f&&t<4.8f){
    V3 hit=vadd(o,vmul(d,t));int k=pw_target(hit,carrying);
    if((k>=0||pwHeld[1]>=0)&&(carrying||!distance||pwHeld[1]>=0))distance=t;
   }
 }
 if((!distance||carrying)&&d.z>.01f&&wallList.count>1){
  float t=(3.91f-o.z)/d.z;
  if(t>.05f&&t<1.7f&&wall_near(vadd(o,vmul(d,t))))distance=t;
 }
 if(carrying){
  V3 a=pulse_local(o),b=pulse_local(vadd(o,d));
  if(b.y<a.y-.001f){
   float t=(a.y-.035f)/(a.y-b.y);
   if(t>.05f&&t<4.8f&&pulse_target(vadd(o,vmul(d,t)))>=0)distance=t;
  }
 }
 if(!distance&&d.y<-.001f){
  float t=(toolHome.y-o.y)/d.y;
  if(t>0&&t<4.8f&&tool_near(in_l(IN_CUT,vadd(o,vmul(d,t)))))distance=t;
 }
 bool onBoard=false;
 if(cutting){
  distance=.56f;
  if(d.y<-.001f){
   float t=(.94f-o.y)/d.y;
   if(t>0&&t<4.8f&&chop_near(vadd(o,vmul(d,t)))){distance=t;onBoard=true;}
  }
  if(!onBoard&&d.z>.01f&&room_get_env()==ENV_STUDIO){
   float t=(3.91f-o.z)/d.z;
   if(t>.05f&&t<1.6f)distance=t;
  }
 }
 if((carrying||!distance)&&d.y<-.001f){
  float t=(.94f-o.y)/d.y;V3 hit=vadd(o,vmul(d,t));
  if(t>0&&t<4.8f&&chop_near(hit)&&(!distance||pw_target(vadd(o,vmul(d,distance)),true)<0))distance=t;
 }
 if(!distance)for(float t=.12f;t<4.8f;t+=.009f){
   V3 p=vadd(o,vmul(d,t));
   if(pulse_target(p)>=0||mix_target(p)>=0||chop_near(p)||in_target(p)>=0||
      patch_target(p)>=0||stand_target(p)>=0||rack_near(p)>=0||ball_near(p)>=0||
      walker_near(p)>=0||cart_near(p)>=0||near_enc(&W.hands[1],p)>=0||
      pb_pedal_near(p)>=0||pb_knob_near(p,p)>=0||dk_btn_near(p)>=0){
      distance=t+.019f;break;
   }
 }
 // RB / E is positive. FM-1, settings and pedals measure wrist rotation
 // around forward (-Z). Pulse and Meridian already invert it in their handlers.
 bool forward=W.grabEnc[1]>=0||W.grabDial[1]>=0||PB.knobH[1]>=0;
 h->squeeze=grip?1:0;h->gripRot=qmul(look,qaxis(v3(0,0,1),forward?-roll:roll));
 if(distance){
  V3 fingerPos=vadd(eye,vmul(qrot(look,v3(0,0,-1)),distance));
  if(onBoard)fingerPos.y=1.052f-W.rigPos.y;
  h->gripPos=vsub(fingerPos,qrot(look,v3(-.024f,-.013f,-.088f)));
  deskTarget=2;
 }
 if(!grip)distance=0;
}
float station(int k,float eyeY){
 if(k==-1){
    W.rigYaw=0;W.rigPos.x=WSTEP*.5f;W.rigPos.z=DEV.z+BODY_D*.5f+.46f;W.centred=true;
    V3 t=dev(v3(WSTEP*.5f,KEY_TOP,(WHITE_Z0+WHITE_Z1)*.5f));
    return -atan2f(eyeY-t.y,W.rigPos.z-t.z);
 }
 if(!IN.placed||k<0||k>IN_N)return -.75f;
 if(k==IN_N){V3 p=vadd(PB.pos,qrot(PB.yq,v3(0,0,1.04f)));W.rigPos.x=p.x;W.rigPos.z=p.z;W.rigYaw=yaw_of(PB.yq);return -atan2f(eyeY-.985f,1.23f);}
 V3 p=in_w(k,v3(k==IN_DRUM?.034f:0,0,k==IN_BED?.89f:k==IN_DRUM?.94f:1.07f));
 W.rigPos.x=p.x;W.rigPos.z=p.z;W.rigYaw=yaw_of(IN.q[k]);W.centred=true;
 return k==IN_BED?-atan2f(eyeY-.838f,.74f):k==IN_LOOM?-atan2f(eyeY-1.36f,1.07f):k==IN_SWARM?-atan2f(eyeY-1.30f,1.07f):k==IN_DRUM?-atan2f(eyeY-.908f,.717f):-atan2f(eyeY-.938f,1.07f);
}
// In-app regression pass through the same ray, mallet and contact code as RT.
static int test_dial_direction(void){
 set_fm_size(0);
 V3 eye=v3(0,1.38f,0);station(-1,eye.y);
 EncPos knob=ENC_POS[ENC_MASTER];
 V3 d=vnorm(vsub(dev(v3(knob.x,.05f,knob.z)),vadd(eye,W.rigPos)));
 Q4 aim=qmul(qaxis(v3(0,1,0),atan2f(-d.x,-d.z)),qaxis(v3(1,0,0),asinf(d.y)));
 HandIn hands[2]={0};Haptic feedback[2];float before=W.master,right=0;
 for(int i=0;i<=22;i++){
    desktop_reach(hands+1,eye,aim,false);
    desktop_grip(hands+1,eye,aim,i>=1&&i<22,.05f*(i<2?0:i<=11?i-1:21-i));
    world_update(.016f,hands,eye,aim,feedback);
    if(i==11)right=W.master;
 }
 fprintf(stderr,"Master before %.2f right %.2f left %.2f\n",before,right,W.master);
 return !(right>before&&W.master<right);
}
int test_contacts(void){
 int fails=test_dial_direction(),total=0;Haptic out[2];HandIn h[2]={0};
 for(int scale=0;scale<4;scale++)for(int high=0;high<3;high++){
  set_fm_size(scale);
  V3 eye=v3(0,(float[]){1.34f,1.60f,1.94f}[high],0);
  for(int j=0;j<3;j++){
   int count=(int[]){27,25,24}[j],success=0;
   station((int[]){-1,IN_BED,IN_DRUM}[j],eye.y);
   for(int i=0;i<count;i++){
    V3 point;float a,b,c,e,y;
    if(j==0){key_rect(i,&a,&b,&c,&e,&y);point=dev(v3((a+b)/2,y,(c+e)/2));}
    if(j==1){bed_key_rect(i,&a,&b,&c,&e,&y);point=in_w(IN_BED,v3((a+b)/2,y,bed_black(i)?.068f:.148f));}
    if(j==2){V3 p=pulse_key(i);p.y=.035f;point=pulse_world(p);panel.lit[i]=0;}
    V3 dir=vnorm(vsub(qrot(qaxis(v3(0,1,0),-W.rigYaw),vsub(point,W.rigPos)),eye));
    Q4 look=qmul(qaxis(v3(0,1,0),atan2f(-dir.x,-dir.z)),qaxis(v3(1,0,0),asinf(dir.y)));
    bool on=false;
    for(int step=0;step<7;step++){
     desktop_reach(h+1,eye,look,step==2||step==3);
     world_update(.016f,h,eye,look,out);
     if(step==3)on=j==0?W.keyBy[i]!=0:j==1?IN.keyDown[i]!=0:panel.lit[i]>.5f;
    }
    if(on&&(j!=0||!W.keyBy[i])&&(j!=1||!IN.keyDown[i]))success++;
    else {V3 pl=pulse_local(W.head[1][0]);fprintf(stderr,"miss %d/%d/%d/%d (%f %f %f) hit=%d lit=%.2f held=%d grab=%d ",scale,high,j,i,pl.x,pl.y,pl.z,deskTarget,panel.lit[i%24],panel.held[1],IN.grab[1]);}
   }
   total+=count;fails+=count-success;
  }
 }
 fprintf(stderr," contacts=%d failed=%d\n",total,fails);return fails;
}
void desktop_report(void){
 int n=0;for(int i=0;i<25;i++)if(IN.keyDown[i])n++;
 fprintf(stderr,"\nTEST fw=%s held=%d Meridian=%.6f env=%d\n",W.fw?W.fw->name:"none",n,mi_bed_level(),room_get_env());
}
void desktop_patch(int delta){if(W.fw)W.fw->encoder(ENC_PRESETS,delta);}


bool desk_keyboard_near(V3 eye,Q4 look){
 V3 delta=vsub(pc_w(PC_SCR_C),eye);
 return vdot(delta,delta)<2.25f && vdot(delta,qrot(pcRot,v3(0,0,1)))<0 &&
        vdot(vnorm(delta),qrot(look,v3(0,0,-1)))>.58f;
}
bool desk_keyboard_touch(void){return PC.toucher>=0&&(PC.touchMode==1||PC.touchMode==2);}

bool desktop_splice_ray(V3 eye,Q4 aim){
 Q4 rig=qaxis(v3(0,1,0),W.rigYaw);
 V3 o=vadd(W.rigPos,qrot(rig,eye)),d=qrot(qmul(rig,aim),v3(0,0,-1));
 V3 a=pw_local(o),b=pw_local(vadd(o,d));
 if(b.z<a.z-.001f){
  float t=(a.z-12)/(a.z-b.z);
  if(t>.05f&&t<3&&pw_target(vadd(o,vmul(d,t)),false)>=0)return true;
 }
 if(d.z>.01f&&wallList.count>1){
  float t=(3.91f-o.z)/d.z;
  if(t>.05f&&t<1.7f&&wall_near(vadd(o,vmul(d,t))))return true;
 }
 if(d.y>=-.001f)return false;
 float t=(.94f-o.y)/d.y;
 return t>0&&t<3&&chop_near(vadd(o,vmul(d,t)));
}
