static void pulse_draw(void){
 Beat *b=rack.beat+rack.pattern;Lane *l=b->lane+panel.track;
 int head=atomic_load(&playhead),step=-1,knob=-1;
 for(int h=0;h<2;h++){
  int n=panel.held[h];
  if(n>=0&&n<16&&!panel.pads)step=panel.step[h];
  if(n>=24&&n<32){knob=n-24;if(panel.locked[h]>=0)step=panel.locked[h];}
 }
 uint8_t values[8];memcpy(values,l->p,8);
 if(step>=0)resolve_hit(l,l->step+step,values);
 char msg[112],detail[42];
 if(knob>=0){
  int val=values[knob];
  snprintf(detail,sizeof detail,"%s %d%s",macro[knob],knob>=6?1+val/32:knob==5?(100*val+63)/127:val,knob==5?"%":"");
 }else if(step>=0)snprintf(detail,sizeof detail,"STEP %02d  %s",step+1,l->step[step].mask?"LOCK":"HOLD");
 else snprintf(detail,sizeof detail,"%s %s",panel.record?"REC CHROM":panel.pads?"CHROM":"STEP",rack.chain?"LINK":panel.hasCopy?"COPY":"");
 snprintf(msg,sizeof msg,"%c %d/%d  T%d %-5s  %-14s %3d BPM  SW %d",rack.pattern+'A',panel.page+1,b->pages,panel.track+1,pulse_name(l->machine),detail,rack.bpm,b->swing);
 wav_draw(l->machine);
 if(l->machine>=8&&step<0&&knob<0){
  char label[48];wav_label(label,mi_sample_name(l->machine-8));
  snprintf(msg,sizeof msg,"%c T%d %s %s",rack.pattern+'A',panel.track+1,pulse_name(l->machine),label);
 }
 if(panel.noticeTime>0)snprintf(msg,sizeof msg,"PULSE    %s",panel.notice);
 for(int h=0;h<2;h++)if(panel.held[h]==P_CLEAR&&!panel.used[h])
  snprintf(msg,sizeof msg,"%c   %s",panel.pat[h]+'A',panel.clearTime[h]>=1.2f?"RELEASE TO CLEAR ALL TRACKS":"CLR PAGE   /   HOLD FOR ALL TRACKS");
 enum { TW=1600,TH=880 };
 bool redraw=!panel.tex;
 for(int k=0;k<8;k++){
  if(panel.models[k]!=b->lane[k].machine)redraw=true;
  panel.models[k]=b->lane[k].machine;
 }
 if(redraw){
  static uint32_t pixels[TW*TH];
  Canvas face={pixels,TW,TH};Canvas *c=&face;cv_clear(c,rgb(0x282d32));
  cv_text(c,"PULSE",42,44,5,rgb(0xf0b376),0);
  cv_rect(c,290,26,1272,91,rgb(0x0e1a1d));

  for(int n=0;n<48;n++){
   V3 key=pulse_key(n);char label[14];
   if(n<16)snprintf(label,sizeof label,"%02d",n+1);
   else if(n<24)snprintf(label,sizeof label,"%d %s",n-15,pulse_name(b->lane[n-16].machine));
   else snprintf(label,sizeof label,"%s",n<32?macro[n-24]:actions[n-32]);
   int x=800+key.x*1428,y=440+key.z*1428;
   cv_text(c,label,x,y-(n<16?110:n<24?107:n<32?101:88),2,rgb(n>=24&&n<32?0xeeb573:0xece1c9),1);
  }
  if(!panel.tex)panel.tex=gfx_tex_create(TW,TH,pixels,false);
  else gfx_tex_update(panel.tex,TW,TH,pixels);
 }
 if(!panel.screen||strcmp(panel.status,msg)){
  static uint32_t pixels[1280*88];Canvas c={pixels,1280,88};
  cv_clear(&c,rgb(0x0e1a1d));cv_text(&c,msg,640,26,3,rgb(0x99e7d4),1);
  if(!panel.screen)panel.screen=gfx_tex_create(1280,88,pixels,false);
  else gfx_tex_update(panel.screen,1280,88,pixels);
  strcpy(panel.status,msg);
 }
 Q4 q=pulse_rot();Col metal=hexcol(0x33383c,1);
 for(int i=0;i<4;i++)
  boxq(in_w(IN_DRUM,v3(i&1?.475f:-.475f,i&2?.448f:.41f,i&2?-.205f:.205f)),IN.q[IN_DRUM],v3(.045f,i&2?.896f:.82f,.045f),metal,0);
 boxq(pulse_world(v3(0,-.05f,0)),q,v3(1.13f,.096f,.62f),metal,0);
 for(int j=-1;j<=1;j+=2)
  boxq(pulse_world(v3(.576f*j,-.041f,0)),q,v3(.029f,.111f,.628f),hexcol(0x885333,1),0);
 gfx_draw(MESH_QUAD,mtrs(pulse_world(v3(0,0,0)),qmul(q,qaxis(v3(1,0,0),-M_PI/2)),v3(1.12f,.616f,1)),col(1,1,1,1),panel.tex,NULL,.48f);
 gfx_draw(MESH_QUAD,mtrs(pulse_world(v3(.088f,.002f,-.258f)),qmul(q,qaxis(v3(1,0,0),-M_PI/2)),v3(.89f,.061f,1)),col(1,1,1,1),panel.screen,NULL,.72f);
 for(int n=0;n<48;n++){
  V3 a=pulse_key(n);
  bool down=panel.held[0]==n||panel.held[1]==n||(n>=P_RUN&&n<=P_FAST&&panel.keyFlash[n-P_RUN]>0);
  if(n>=24&&n<32){
   Q4 r=qmul(q,qaxis(v3(0,1,0),(64-values[n-24])*.036f));
   gfx_draw(MESH_CYL,mtrs(pulse_world(a),r,v3(.078f,.062f,.078f)),hexcol(down?0x846047:0x14171a,1),0,NULL,.1f);
   boxq(vadd(pulse_world(a),qrot(r,v3(0,.032f,-.025f))),r,v3(.006f,.002f,.023f),hexcol(0xf6ba74,1),.5f);
   continue;
  }
  int tint=0x444a50;
  if(n<16){
   int pos=panel.page*16+n;Hit *h=l->step+pos;
   if(panel.lit[n]>.7f||(sharedPulse&(1u<<n)))tint=0xffbd67;
   else if(panel.pads)tint=n%12==0?0x478878:(0x54a&(1<<(n%12)))?0x30343b:0xa8acac;
   else if(h->vel)tint=h->mask?0xd494fb:0xf09052;
   if(!panel.pads&&head==64*rack.pattern+pos)tint=0xb8f6e1;
  }else if(n<24){
   int k=n-16;
   tint=rack.mute&(1<<k)?0x843c39:(panel.lit[n]>0||(sharedPulse&(1u<<n)))?0xffba70:k==panel.track?0x67ceae:0x53585c;
   if(head>=0&&rack.beat[head/64].lane[k].step[head%64].vel&&!(rack.mute&(1<<k)))tint=0xa1e4cf;
  }else if((n==P_RUN&&rack.run)||(n==P_CHAIN&&rack.chain)||(n==P_PADS&&!panel.pads))tint=0x5ed5ac;
  else if(n==P_REC)tint=panel.record?0xff5f51:0x893f3b;
  else if(n==P_CLEAR||n==P_FILL)tint=0x856044;
  if(down){a.y-=.006f;tint=0xffe8c4;}
  boxq(pulse_world(a),q,n<16?v3(.059f,.03f,.086f):n<24?v3(.119f,.027f,.069f):v3(.056f,.026f,.05f),hexcol(tint,1),down?.8f:.21f);
 }
}