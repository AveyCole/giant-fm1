static int in_target(V3 at);
// Shared swept contacts. Moving along the face of a control turns it.
// Keep fractional travel per tip, never across different controls.
static int pw_brush_target(V3 at){
 V3 p=pw_local(at);
 if(p.z>33&&p.z<68)return pw_target(pw_at(p.x,p.y,25),false);
 return pw_target(at,false);
}
static void brush_control(int id,V3 prev,V3 now,Haptic *hp){
 static int last[32];static float travel[32];
 V3 d=vsub(now,prev),u=to_dev(now),v=to_dev(prev);
 int key=0,k=in_target(now);
 float dx=0;
 if(k>=0){
  V3 a=in_l(k<16?IN_BED:IN_LOOM,prev),b=in_l(k<16?IN_BED:IN_LOOM,now);
  key=100+k;dx=b.x-a.x;
 }else if((k=pw_brush_target(now))>=39&&k<=44){
  key=200+k;V3 a=pw_local(prev),b=pw_local(now);dx=(b.x-a.x+a.y-b.y)*PW_UNIT;
 }else if((k=pulse_target(now))>=24&&k<32){
  key=300+k;V3 a=pulse_local(prev),b=pulse_local(now);dx=b.x-a.x;
 }else if((k=pb_knob_near(now,now))>=0){
  key=400+k;dx=qrot(qconj(PB.yq),d).x;
 }else if((k=dial_near(now))>=0){key=600+k;dx=d.x;}
 else for(int e=0;e<ENC_COUNT;e++){
  if(fabsf(u.y-.05f)<.105f&&hypotf(u.x-ENC_POS[e].x,u.z-ENC_POS[e].z)<ENC_POS[e].r+.042f*fmSize){
   key=700+e;k=e;dx=u.x-v.x;break;
  }
 }
 if(key!=last[id]){last[id]=key;travel[id]=0;return;}
 if(!key||fabsf(dx)<.0001f)return;
 travel[id]+=dx;
 int steps=(int)(travel[id]/.012f);
 if(!steps)return;
 travel[id]-=steps*.012f;steps=clampf(steps,-4,4);
 float change=steps*.046f;
 if(key>=700)turn(k,steps,hp);
 else if(key>=600)dial_turn(k,steps,hp);
 else if(key>=400)pb_turn(k/8,k%8,change,hp);
 else if(key>=300){
  uint8_t *value=rack.beat[rack.pattern].lane[panel.track].p+k-24;
  *value=clampf(*value+steps*6,0,127);edited=true;
 }else if(key>=200)pw_adjust(k-16,clampf(pw_value(k-16)+change,0,1));
 else{
  float *value=k<16?IN.knob+k:IN.fader+k-16;
  *value=clampf(*value+change,0,1);IN.bedDirty=true;in_send();
 }
 buzz(hp,.12f,.011f);
}
static V3 propCloud;
static float propDepth;
static void prop_contact(int id,V3 prev,V3 now,float r,float dt,Haptic *hp){
 V3 a=in_l(IN_CUT,prev),b=in_l(IN_CUT,now);
 bool prop=id>=16;
 if(vlen(vsub(now,prev))>.48f){if(prop)bed_release(id);return;}
 brush_control(id,prev,now,hp);
 V3 cloud=vmul(vsub(in_l(IN_SWARM,now),v3(0,SW_Y,0)),1/SW_R);
 if(1-vlen(cloud)>propDepth){propDepth=1-vlen(cloud);propCloud=cloud;}
 float plane=.94f+r;
 if(a.y>plane&&b.y<=plane&&boardCut.hand<0&&sendLoop.state==SEND_IDLE){
  V3 hit=vlerp(a,b,(a.y-plane)/(a.y-b.y));
  if(fabsf(hit.x)<.56f&&fabsf(hit.z)<.153f&&boardCut.list.count){
   boardCut.list.selected=cut_index(hit.x);cut_listen(false);buzz(hp,.25f,.02f);
  }else if(!prop&&fabsf(hit.x)<.57f&&hit.z>.18f&&hit.z<.315f){
   int key=(int)((hit.x+.57f)/.114f);
   if(key==2)send_message("GRIP CUTTER TO SPLIT");else chop_button(key);
  }
 }
 if(!prop)return;
 bed_sweep(id,in_l(IN_BED,prev),in_l(IN_BED,now),dt,r,hp);
 a=in_l(IN_LOOM,prev);b=in_l(IN_LOOM,now);
 if((a.z>0)!=(b.z>0)|| (fabsf(a.z)<.045f&&fabsf(b.z)<.045f&&fabsf(b.x-a.x)>.15f*dt)){
  for(int i=0;i<12;i++){
   float x=LOOM_X(i),t;
   if((a.z>0)!=(b.z>0))t=a.z/(a.z-b.z);
   else if((a.x>x)!=(b.x>x))t=(a.x-x)/(a.x-b.x);else continue;
   V3 p=vlerp(a,b,t);
   if(fabsf(p.x-x)<.0425f&&p.y>LOOM_Y0&&p.y<LOOM_Y1)loom_strike(i,(p.y-LOOM_Y0)/(LOOM_Y1-LOOM_Y0),.78f,hp);
  }
 }
 a=pulse_local(prev);b=pulse_local(now);plane=.036f+r;
 if(a.y>plane&&b.y<=plane){
  int k=pulse_target(pulse_world(vlerp(a,b,(a.y-plane)/(a.y-b.y))));
  if(k>=0&&k<24&&panel.lit[k]<.7f)pulse_pad(k,clampf(32+42*(a.y-b.y)/dt,32,127));
 }
 a=pw_local(prev);b=pw_local(now);plane=15+r/PW_UNIT;
 if(a.z>plane&&b.z<=plane){
  V3 p=vlerp(a,b,(a.z-plane)/(a.z-b.z));
  int k=pw_target(pw_at(p.x,p.y,14),false);
  if(k>=0&&k<16&&!pwFiles)pw_hit(k,clampf(34+42*(a.z-b.z)*PW_UNIT/dt,34,127));
 }
 a=loop_local(prev);b=loop_local(now);plane=r+.008f;
 if(a.z>plane&&b.z<=plane){
  int k=loop_pick(vlerp(a,b,(a.z-plane)/(a.z-b.z)));
  if(k>=0&&k<64&&k%32!=AL_CLEAR)loop_press(k,hp);
 }
 a=to_dev(prev);b=to_dev(now);plane=KEY_TOP+r;
 if((id>=16+NBALLS||W.balls[id-16].state!=BALL_THROWN)&&a.y>plane&&b.y<=plane){
  V3 p=vlerp(a,b,(a.y-plane)/(a.y-b.y));int k=key_at(p.x,p.z);
  if(k>=0)toy_key(k,96);
 }
}
// Test the incoming path before collision resolution bounces the sphere.
static void thrown_music(int i,V3 prev,V3 now,float dt){
 if(!IN.placed)return;
 Haptic dummy={0};
 prop_contact(16+i,prev,now,BALL_RAD[i],fmaxf(.001f,dt),&dummy);
}
static void contact_update(float dt,Haptic *out){
 static V3 last[NBALLS+NWALKERS];static bool active[NBALLS+NWALKERS];
 dt=fmaxf(.001f,dt);
 for(int h=0;h<2;h++){
  if(in_grabbed(h)||W.grabEnc[h]>=0||W.grabDial[h]>=0||PB.knobH[h]>=0)continue;
  V3 p[MAX_HEADS],pp[MAX_HEADS];int ids[MAX_HEADS],n=in_points(h,p,pp,ids);
  for(int j=0;j<n;j++)prop_contact(ids[j],pp[j],p[j],W.empty[h]?.009f:TIP_R,dt,out+h);
 }
 for(int i=0;i<NBALLS+NWALKERS;i++){
  bool ball=i<NBALLS;
  if(ball&&W.balls[i].state==BALL_THROWN&&!mirrored_ball(i)){active[i]=false;continue;}
  bool live=ball?W.balls[i].state==BALL_HELD:W.walkers[i-NBALLS].state==WK_HELD;
  V3 p=ball?W.balls[i].p:W.walkers[i-NBALLS].p;
  Haptic dummy={0};
  if(live&&active[i])prop_contact(16+i,last[i],p,ball?BALL_RAD[i]:.034f,dt,&dummy);
  else bed_release(16+i);
  last[i]=p;active[i]=live;
 }
}

