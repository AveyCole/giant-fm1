// A host grants a single mover per prop. Playing contacts stay independent.
_Static_assert(MOVE_COUNT==SJ_STANDS&&NBALLS==6,"scene layout");
static SceneFrame shared;
static bool remoteBall[NBALLS],claim[SJ_TOTAL],multiReady;

static float hitWait[8][3],claimLife[SJ_TOTAL],stickAge[8];
static int previousVenue=-1,localSeat;
#ifdef _WIN32
static bool grabPending[2];
#endif
static V3 handSpeed[2],lastGrip[2];
static int heldStand=-1;
static V3 prop_pos(SharedProp p){return v3(p.x,p.y,p.z);}
static V3 prop_vel(SharedProp p){return v3(p.vx,p.vy,p.vz);}
static void prop_move(SharedProp *a,V3 p,V3 v){
 a->x=p.x;a->y=p.y;a->z=p.z;a->vx=v.x;a->vy=v.y;a->vz=v.z;
}
static void grab_prop(int i){
 SharedProp *p=shared.prop+i;
 if(!localSeat&&p->owner>0&&p->owner<SJ_FREE)p->revision++;
 p->owner=localSeat;claim[i]=true;claimLife[i]=.45f;
}
static void touch_ball(int i){
 if(!multiReady)return;
 grab_prop(i+SJ_BALL);remoteBall[i]=false;
}
static bool mirrored_ball(int i){return multiReady&&remoteBall[i];}
static bool stand_taken(int i){
 if(!multiReady||i<0||i>=SJ_STANDS)return false;
 SharedProp p=shared.prop[i];
 return p.held&&p.owner!=localSeat;
}
#include "shared_controls.inc"
static void scene_init(int env){
 memset(&shared,0,sizeof shared);shared.venue=env+1;
 memset(claim,0,sizeof claim);memset(remoteBall,0,sizeof remoteBall);
 memset(hitWait,0,sizeof hitWait);memset(handSpeed,0,sizeof handSpeed);
 for(int i=0;i<SJ_TOTAL;i++){
  SharedProp *p=shared.prop+i;p->owner=SJ_FREE;
  if(i<SJ_STANDS){prop_move(p,stand_pos(i),v3(0,0,0));p->yaw=stand_yaw(i);}
  else if(i<SJ_STICK)prop_move(p,W.balls[i-SJ_BALL].p,v3(0,0,0));
 }
 for(int i=0;i<11;i++)shared.controls[i]=snapshot_control(i);
 heldStand=-1;previousVenue=env;multiReady=true;
 for(int h=0;h<2;h++)lastGrip[h]=W.hands[h].gripPos;
}
static void scene_before(float dt){
 memset(&partnerCloud,0,sizeof partnerCloud);
 sharedKeys=sharedButtons=sharedBed=sharedLoom=sharedPulse=0;
 if(jamState!=3){
  if(multiReady)for(int i=0;i<NBALLS;i++)if(remoteBall[i])ball_fly(W.balls+i,ball_home(i),false);
  multiReady=false;return;
 }
 int env=room_get_env();bool host=is_room_host();
 int seat=host?0:roomSeat;
 if(!host&&!seat){multiReady=false;return;}
 if(!multiReady||env!=previousVenue||localSeat!=seat){localSeat=seat;scene_init(env);}
 SceneFrame incoming[8];uint32_t times[8];
 pthread_mutex_lock(&poseLock);
 memcpy(incoming,sceneRx,sizeof incoming);memcpy(times,sceneTime,sizeof times);
 pthread_mutex_unlock(&poseLock);
 uint32_t now=jam_now();
 for(int s=0;s<8;s++){
  if(!times[s]||now-times[s]>650||incoming[s].venue!=shared.venue)times[s]=0;
  for(int k=0;k<3;k++)hitWait[s][k]=fmaxf(0,hitWait[s][k]-dt);
 }
 if(!host){
  if(times[0])partnerCloud=incoming[0].cloud;
 }else{
  for(int i=1;i<8;i++)if(times[i]&&incoming[i].cloud.active){
   CloudGesture g=incoming[i].cloud;
   if(!partnerCloud.active||g.value[5]>partnerCloud.value[5])partnerCloud=g;
  }
 }
 controls_receive(incoming,times,host);
 if(!host&&times[0]){
  memcpy(shared.bed,incoming[0].bed,sizeof shared.bed);
  memcpy(shared.loom,incoming[0].loom,sizeof shared.loom);
  memcpy(shared.pulse,incoming[0].pulse,sizeof shared.pulse);
  memcpy(shared.keys,incoming[0].keys,sizeof shared.keys);
  memcpy(shared.buttons,incoming[0].buttons,sizeof shared.buttons);
  memcpy(shared.sticks,incoming[0].sticks,sizeof shared.sticks);
 }
 for(int s=0;s<8;s++)if(s!=seat){
  if(host){
   shared.bed[s]=times[s]?incoming[s].bed[s]:0;
   shared.loom[s]=times[s]?incoming[s].loom[s]:0;
   shared.pulse[s]=times[s]?incoming[s].pulse[s]:0;
   shared.keys[s]=times[s]?incoming[s].keys[s]:0;
   shared.buttons[s]=times[s]?incoming[s].buttons[s]:0;
   shared.sticks[s]=times[s]?incoming[s].sticks[s]:0;
  }
  sharedBed|=shared.bed[s];sharedLoom|=shared.loom[s];sharedPulse|=shared.pulse[s];
  sharedKeys|=shared.keys[s];sharedButtons|=shared.buttons[s];
 }
 for(int i=0;i<SJ_TOTAL;i++){
  SharedProp *p=shared.prop+i;
  claimLife[i]-=dt;
  if(host){
   if(p->owner>0&&p->owner<8&&!times[p->owner]){
    p->owner=SJ_FREE;p->held=0;p->revision++;
    if(i>=SJ_BALL&&i<SJ_STICK){int b=i-SJ_BALL;remoteBall[b]=false;ball_fly(W.balls+b,ball_home(b),false);}
    if(i<SJ_BALL)p->y=0;
   }
   int incumbent=p->owner;
   for(int offset=1;offset<=7;offset++){
    int s=incumbent>0&&incumbent<8?1+(incumbent-1+offset)%7:offset;
    if(!times[s])continue;
    SharedProp a=incoming[s].prop[i];
    if(a.owner!=s||a.revision!=p->revision)continue;
    if(p->owner!=s){
     if(p->held==1||!a.held)continue;
     if(i>=SJ_STICK&&i!=SJ_STICK+s&&a.held!=3)continue;
    }
    if(p->owner==0&&i>=SJ_BALL&&i<SJ_STICK&&W.balls[i-SJ_BALL].state==BALL_HELD)continue;
    if(incumbent!=s&&incumbent!=SJ_FREE&&a.held!=3)a.revision++;
    *p=a;
    if(!p->held||p->held==3){p->owner=SJ_FREE;p->held=0;p->revision++;}
    break;
   }
  }else if(times[0]){
   SharedProp a=incoming[0].prop[i];
   if(a.owner==seat){
    p->revision=a.revision;claim[i]=false;
   }else if(!claim[i]||claimLife[i]<=0||a.revision!=p->revision||a.held==1){
    if(i<SJ_BALL&&standMove.hand>=0&&standMove.kind==i&&p->owner==seat)standMove.hand=-1;
    if(i>=SJ_BALL&&i<SJ_STICK&&p->owner==seat&&a.owner==SJ_FREE&&W.balls[i-SJ_BALL].state==BALL_HELD)ball_fly(W.balls+i-SJ_BALL,ball_home(i-SJ_BALL),false);
    *p=a;claim[i]=false;
   }
  }
  if(p->owner==seat)continue;
  if(i<SJ_BALL){
   V3 to=prop_pos(*p);
   if(fabsf(to.x)>12||fabsf(to.z)>12||to.y<-.01f||to.y>.35f)continue;
   float t=p->held?1-expf(-36*dt):1;
   float diff=p->yaw-stand_yaw(i);
   stand_turn(i,stand_yaw(i)+atan2f(sinf(diff),cosf(diff))*t);
   stand_set(i,vlerp(stand_pos(i),to,t));
   if(!p->held){standMove.savedYaw[env][i]=p->yaw;standMove.saved[env][i]=to;standMove.custom[env][i]=true;}
  }else if(i<SJ_STICK){
   int k=i-SJ_BALL;Ball *b=W.balls+k;
   if(p->owner==SJ_FREE){
    if(remoteBall[k]){b->state=BALL_BOWL;b->hand=-1;b->p=ball_home(k);}
    remoteBall[k]=false;continue;
   }
   remoteBall[k]=true;b->hand=-1;b->state=BALL_THROWN;b->hv=bounded_speed(prop_vel(*p));
   V3 dst=prop_pos(*p);
   b->p=vlerp(b->p,dst,vlen(vsub(b->p,dst))>1?1:1-expf(-60*dt));
  }
 }
}
static V3 drum_center(Performer *a,int n){
 return n==0?a->at[0]:n==1?vadd(a->at[0],v3(0,-.33f,0)):a->at[n-1];
}
static float drum_radius(int n){return n==0?.16f:n==1?.235f:.086f;}
static void drum_hit(int s,int zone,float speed,int hand,Haptic *out){
 if(hitWait[s][zone]>0)return;
 unsigned profile=(performers[s].style>>26)&3;
 if(profile>2)profile=0;
 atomic_store(strikeAmp+profile*3+zone,(int)clampf(speed*2600,4800,9500));
 hitWait[s][zone]=.105f;
 if(hand>=0)buzz(out+hand,.35f,.025f);
}
// Find the first avatar surface along a desktop sight line or a tracked swing.
static int drum_trace(V3 origin,V3 dir,float radius,float *limit){
 if(!multiReady||jamState!=3)return 0;
 int code=0;
 for(int s=0;s<8;s++){
  Performer *a=performers+s;if(!a->seen)continue;
  V3 offset=actor_offset(a,s);
  for(int n=0;n<4;n++){
   V3 v=vsub(vadd(offset,drum_center(a,n)),origin);
   float r=radius+drum_radius(n),along=vdot(v,dir);
   float disc=along*along+r*r-vdot(v,v);
   if(along<=0||disc<0)continue;
   float t=fmaxf(0,along-sqrtf(disc));
   if(t>=*limit)continue;
   *limit=t;code=1+3*s+(n>2?2:n);
  }
 }
 return code;
}
static bool drum_swing(V3 from,V3 to,float radius,float dt,int h,Haptic *out){
 V3 delta=vsub(to,from);float len=vlen(delta);
 if(len<.001f||len>.75f)return false;
 float speed=len/fmaxf(.004f,dt);
 if(speed<.22f)return false;
 float limit=len;
 int hit=drum_trace(from,vmul(delta,1/len),radius,&limit);
 if(!hit)return false;
 drum_hit((hit-1)/3,(hit-1)%3,speed,h,out);
 return true;
}
static bool player_contact(V3 at,float radius,V3 *velocity,int hand,Haptic *out){
 if(!multiReady)return false;
 for(int s=0;s<8;s++){
  Performer *a=performers+s;if(!a->seen)continue;
  V3 offset=actor_offset(a,s);
  for(int n=0;n<4;n++){
   int zone=n<2?n:2;
   V3 center=vadd(offset,drum_center(a,n));
   V3 delta=vsub(at,center);float d=vlen(delta);
   float reach=radius+drum_radius(n);
   if(d>reach||d<.0001f)continue;
   V3 normal=vmul(delta,1/d);
   float speed=-vdot(normal,*velocity);
   if(speed<.26f)continue;
   drum_hit(s,zone,speed,hand,out);
   *velocity=vadd(*velocity,vmul(normal,1.68f*speed));return true;
  }
 }
 return false;
}
static bool catch_stick(int h){
 if(!multiReady||ball_in(h)>=0||holding(h))return false;
 V3 hand=finger(W.hands+h);
 for(int i=SJ_STICK;i<SJ_TOTAL;i++){
  SharedProp *p=shared.prop+i;
  if(p->held!=2||p->kind>=NMALLETS)continue;
  V3 at=prop_pos(*p);
  float d=vlen(vsub(hand,at));
#ifdef _WIN32
  V3 ray=qrot(W.hands[h].aimRot,v3(0,0,-1));
  V3 delta=vsub(at,gHeadW);
  if(vdot(delta,ray)>0&&vlen(delta)<2.8f)d=fminf(d,vlen(vcross(ray,delta)));
#endif
  if(d>.25f)continue;
  hand_keys_up(h);W.mallet[h]=p->kind;W.empty[h]=false;
  grab_prop(i);p->held=3;return true;
 }
 return false;
}
static void launch_prop(int h,Haptic *out){
 HandIn *hand=W.hands+h;
 if(!multiReady||!hand->valid||in_busy(h)||holding(h)||pb_carrying(h)||walker_in(h)>=0)return;
 V3 dir=qrot(hand->aimRot,v3(0,0,-1));
 V3 v=bounded_speed(vadd(vmul(handSpeed[h],.55f),vadd(vmul(dir,5.4f),v3(0,1.7f,0))));
 V3 at=vadd(hand->aimPos,vmul(dir,.24f));
#ifdef _WIN32
 at=vadd(gHeadW,vmul(dir,.48f));
 v=vadd(vmul(dir,6.f),v3(0,1.6f,0));
#endif
 int b=ball_in(h);
 if(b>=0){
  Ball *ball=W.balls+b;touch_ball(b);ball->state=BALL_THROWN;ball->hand=-1;ball->hv=v;ball->p=at;
  ball->rest=0;ball->owner=h;ball->immunity=W.clock+.18;
 }else{
  if(W.empty[h]||W.grabEnc[h]>=0||W.grabDial[h]>=0)return;
  int i=SJ_STICK+localSeat;SharedProp *p=shared.prop+i;
  if(p->held)return;
  grab_prop(i);p->kind=W.mallet[h];p->held=2;p->yaw=yaw_of(hand->aimRot);
  prop_move(p,at,v);stickAge[localSeat]=0;mallet_away(h);
 }
 buzz(out+h,.34f,.025f);
}
static void scene_finish(float dt,Haptic *out){
 if(!multiReady||jamState!=3)return;
 int me=localSeat;
 int moving=standMove.hand>=0?standMove.kind:-1;
 if(moving>=0&&moving!=heldStand)grab_prop(moving);
 heldStand=moving;
 shared.cloud=localCloud;
 if(is_room_host()&&partnerCloud.active){
  if(!localCloud.active)shared.cloud=partnerCloud;
  else{
   for(int i=0;i<5;i++)shared.cloud.value[i]=(localCloud.value[i]+partnerCloud.value[i])/2;
   if(partnerCloud.value[5]>shared.cloud.value[5])shared.cloud.value[5]=partnerCloud.value[5];
   shared.cloud.freeze|=partnerCloud.freeze;
  }
 }
 controls_send(me);
 shared.keys[me]=shared.buttons[me]=shared.sticks[me]=0;
 for(int k=0;k<FM1_KEYS;k++)if(W.keyBy[k])shared.keys[me]|=1u<<k;
 for(int k=0;k<BTN_COUNT;k++)if(W.btnBy[k])shared.buttons[me]|=1u<<k;
 for(int h=0;h<2;h++){
  HandIn *hand=W.hands+h;
  V3 dv=vmul(vsub(hand->gripPos,lastGrip[h]),1/fmaxf(dt,.004f));
  handSpeed[h]=vlerp(handSpeed[h],bounded_speed(dv),.42f);lastGrip[h]=hand->gripPos;
#ifdef _WIN32
  bool tap=hand->valid&&hand->tap;
  bool edge=tap&&!grabPending[h];grabPending[h]=tap;
  if(edge&&hand->drumTarget&&!holding(h)&&!in_busy(h)&&ball_in(h)<0){
   int hit=hand->drumTarget-1;
   if(hit<24&&performers[hit/3].seen)drum_hit(hit/3,hit%3,3.2f,h,out);
  }
#endif
  bool available=hand->valid&&hand->gripPos.y>=0&&!holding(h)&&!in_busy(h)&&ball_in(h)<0;
#ifndef _WIN32
  static V3 palmBefore[2];
  static bool palmValid[2];
  if(!available)palmValid[h]=false;
#endif
  if(!available)continue;
  if(!W.empty[h])shared.sticks[me]|=(W.mallet[h]+1)<<(h*4);
#ifndef _WIN32
  V3 palm=hand->tracked?hand->joint[0]:hand->gripPos;
  bool fist=W.empty[h]&&palmValid[h]&&drum_swing(palmBefore[h],palm,.071f,dt,h,out);
  palmBefore[h]=palm;palmValid[h]=W.empty[h];
  for(int j=0;!fist&&j<(W.empty[h]?1:MALLETS[W.mallet[h]].n);j++)
   if(drum_swing(W.prevHead[h][j],W.head[h][j],W.empty[h]?.045f:TIP_R,dt,h,out))break;
#endif
 }
 for(int i=0;i<SJ_TOTAL;i++){
  SharedProp *p=shared.prop+i;
  if(i>=SJ_BALL&&i<SJ_STICK&&p->owner==SJ_FREE&&W.balls[i-SJ_BALL].state!=BALL_BOWL)grab_prop(i);
  if(p->owner!=me)continue;
  if(i<SJ_BALL){
   prop_move(p,stand_pos(i),v3(0,0,0));p->yaw=remainderf(stand_yaw(i),6.2831853f);p->held=i==moving;
  }else if(i<SJ_STICK){
   int n=i-SJ_BALL;Ball *b=W.balls+n;
   p->held=b->state==BALL_HELD?1:b->state==BALL_BOWL?0:2;
   if(b->state==BALL_HELD||b->state==BALL_BOUNCE)
    drum_swing(prop_pos(*p),b->p,BALL_RAD[n],dt,-1,out);
   prop_move(p,b->p,bounded_speed(ball_velocity(b)));
  }else if(p->held==2){
   V3 at=prop_pos(*p),v=prop_vel(*p);
   float step=fminf(dt,.05f);stickAge[me]+=step;
   for(int sub=0;sub<4;sub++){
    v.y-=9.81f*step/4;
    V3 next=vadd(at,vmul(v,step/4));
    if(next.y<.045f){next.y=.045f;v.y=fabsf(v.y)*.45f;v.x*=.84f;v.z*=.84f;}
    if(room_box_hits(next,qident(),v3(.028f,.028f,.028f),1)){next=at;v=vmul(v,-.48f);}
    at=next;
    player_contact(at,.057f,&v,-1,out);
    V3 key=to_dev(at);
    if(v.y<-.1f&&key.y<KEY_TOP+.04f&&key.y>KEY_TOP-.01f&&fabsf(key.x)<BODY_W*.5f&&fabsf(key.z)<BODY_D*.5f){
     ball_land(0,key.x,key.z,fminf(4,-v.y));v.y=fabsf(v.y)*.47f;at.y+=.03f;
    }
   }
   prop_move(p,at,v);
   if(stickAge[me]>7||vlen(at)>18)p->held=0;
  }
  if(is_room_host()&&(!p->held||p->held==3)){p->owner=SJ_FREE;p->held=0;p->revision++;}
 }
 pt_send(&shared,me);
 pthread_mutex_lock(&poseLock);sceneTx=shared;pthread_mutex_unlock(&poseLock);
}
static void scene_draw(void){
 if(!multiReady||jamState!=3)return;
 for(int i=0;i<8;i++){
  SharedProp a=shared.prop[SJ_STICK+i];
  if(a.held==2&&a.kind<NMALLETS){
   V3 pos=prop_pos(a);
   Q4 q=qmul(qaxis(v3(0,1,0),a.yaw),qaxis(v3(1,0,0),clampf(a.y*2,-1,1)));
   draw_mallet(a.kind,vadd(pos,qrot(q,v3(0,0,MALLET_LEN*.5f))),q,hexcol(0xeec282,1),.34f);
  }
  if(!performers[i].seen)continue;
  for(int h=0;h<2;h++){
   int k=((shared.sticks[i]>>(4*h))&15)-1;
   if(k>=0&&k<NMALLETS)draw_mallet(k,vadd(actor_offset(performers+i,i),performers[i].at[h+1]),performers[i].rot[h+1],hexcol(0xe5d4ae,1),.26f);
  }
 }
}

