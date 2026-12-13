// Remote performer in room coordinates, rendered once per eye from the same filtered pose.
static const unsigned jamColors[]={0x45dfc0,0xff9554,0x9e99ff,0xec608d,0xf5cd52,0x66baff};
static const char *jamNames[]={"MINT","EMBER","IRIS","ROSE","GOLD","SKY"};
static const char *jamLooks[]={"STUDIO","CAP","BEANIE"};
static int jamTint,jamLook;
typedef struct { V3 at[3]; Q4 rot[3]; unsigned style;bool seen; } Performer;
static Performer performers[8];
static void jam_preference(bool save){
 char path[512];snprintf(path,sizeof path,"%s/jam-avatar.txt",W.dataDir);
 FILE *f=fopen(path,save?"w":"r");
 if(!f)return;
 if(save)fprintf(f,"%d %d\n",jamTint,jamLook);
 else {int a,b;if(fscanf(f,"%d %d",&a,&b)==2&&a>=0&&a<6&&b>=0&&b<3){jamTint=a;jamLook=b;}}
 fclose(f);
}
static void jam_track(float dt,Q4 look){
 if(jamState!=3){memset(performers,0,sizeof performers);return;}
 JamPose mine={0},others[8]={0};uint32_t times[8]={0};
 mine.style=256|jamTint|(jamLook<<4);
 for(int i=0;i<3;i++){
  V3 v=gHeadW;Q4 q=look;
  if(i){
   HandIn *hand=W.hands+i-1;
   v=hand->gripPos;q=hand->gripRot;
   if(!hand->valid||v.y<0||vlen(vsub(v,gHeadW))<.19f){
    v=vadd(gHeadW,qrot(qaxis(v3(0,1,0),yaw_of(look)),v3(i==1?-.22f:.22f,-.42f,-.29f)));
    q=look;
   }
   if(hand->trigger>.5f||hand->squeeze>.5f)mine.style|=1u<<(9+i);
  }
  q=qnorm(q);
  mine.joint[i]=(JamJoint){{v.x,v.y,v.z},{q.x,q.y,q.z,q.w}};
 }
 pthread_mutex_lock(&poseLock);
 poseOut=mine;
 if(jamMode>=3){memcpy(others,roomPoses,sizeof others);memcpy(times,roomTimes,sizeof times);}
 else{others[0]=poseIn;times[0]=poseTime;}
 pthread_mutex_unlock(&poseLock);
 for(int slot=0;slot<8;slot++){
 Performer *actor=performers+slot;
 if(!times[slot]||jam_now()-times[slot]>600){actor->seen=false;continue;}
 JamPose other=others[slot];
 float t=1-expf(-dt*32);
 for(int i=0;i<3;i++){
  JamJoint j=other.joint[i];
  V3 v=v3(j.pos[0],j.pos[1],j.pos[2]);
  Q4 q=qnorm(q4(j.rot[0],j.rot[1],j.rot[2],j.rot[3]));
  float k=(!actor->seen||vlen(vsub(v,actor->at[i]))>1.4f)?1:t;
  actor->at[i]=vlerp(actor->at[i],v,k);actor->rot[i]=qslerp(actor->rot[i],q,k);
 }
 actor->style=other.style;actor->seen=true;
 }
}
static void jam_part(V3 origin,Q4 q,int mesh,V3 off,V3 size,unsigned color,float glow){
 gfx_draw(mesh,mtrs(vadd(origin,qrot(q,off)),q,size),hexcol(color,1),0,NULL,glow);
}
static void draw_actor(Performer *actor,int slot){
 if(!actor->seen||jamState!=3)return;
 unsigned tint=jamColors[(actor->style&15)%6],hat=(actor->style>>4&3)%3;
 unsigned dark=0x16212c,trim=0x354455,ivory=0xede4ce;
 V3 head=actor->at[0];Q4 q=actor->rot[0],body=qaxis(v3(0,1,0),yaw_of(q));
 // Separate coincident players without moving their actual controls.
 float gap=vlen(vsub(head,gHeadW));
 V3 shift=qrot(body,v3((jamMode==1?1:-1)*fmaxf(0,.58f-gap),0,0));
 if(jamMode>=3&&gap<.75f){
  int place=(slot-roomSeat+8)%8;
  float side=(place&1)?1.f:-1.f;
  shift=qrot(body,vmul(v3(side*(.55f+.32f*((place-1)/2)),0,-.38f),1-gap/.75f));
 }
 head=vadd(head,shift);
 if(vlen(vsub(head,gHeadW))<.28f)return;
 #define PART(base,rot,x,y,z,w,h,d,c,e) jam_part(base,rot,MESH_SPHERE,v3(x,y,z),v3(w,h,d),c,e)
 PART(head,body,0,-.355f,.025f,.40f,.48f,.235f,dark,.12f);
 PART(head,body,0,-.245f,.02f,.435f,.21f,.265f,trim,.1f);
 PART(head,body,0,-.158f,.01f,.24f,.083f,.212f,tint,.27f);
 jam_part(head,body,MESH_BOX,v3(0,-.33f,-.099f),v3(.008f,.272f,.009f),0x849099,.15f);
 for(int i=0;i<4;i++)jam_part(head,body,MESH_BOX,v3(.057f+.012f*i,-.273f,-.103f),v3(.007f,i==1?.045f:i==2?.032f:.019f,.01f),tint,.65f);
 PART(head,q,0,0,0,.232f,.255f,.223f,ivory,.17f);
 PART(head,q,0,-.007f,-.05f,.218f,.136f,.162f,0x0b1722,.13f);
 for(int s=-1;s<=1;s+=2){
  PART(head,q,s*.041f,0,-.125f,.019f,.042f,.012f,tint,1);
  PART(head,q,s*.119f,0,.006f,.063f,.132f,.118f,dark,.19f);
  PART(head,q,s*.143f,0,.006f,.027f,.100f,.093f,tint,.38f);
  PART(head,q,s*.155f,0,.006f,.011f,.062f,.06f,trim,.2f);
 }
 if(hat==2){
  PART(head,q,0,.104f,.01f,.247f,.172f,.239f,tint,.2f);
  PART(head,q,0,.073f,0,.265f,.07f,.251f,tint,.33f);
  PART(head,q,0,.195f,.022f,.065f,.062f,.065f,ivory,.2f);
 }else if(hat==1){
  PART(head,q,0,.085f,0,.253f,.137f,.241f,tint,.25f);
  PART(head,q,0,.061f,-.117f,.227f,.022f,.167f,tint,.25f);
 }else PART(head,q,0,.065f,.01f,.26f,.165f,.072f,trim,.2f);
 for(int i=1;i<=2;i++){
  V3 hand=vadd(actor->at[i],shift);Q4 r=actor->rot[i];
  if(vlen(vsub(hand,gHeadW))<.21f)continue;
  bool held=actor->style&(1u<<(9+i));
  PART(hand,r,0,0,0,.092f,.076f,.129f,trim,.2f);
  PART(hand,r,0,0,.05f,.094f,.08f,.051f,tint,.35f);
  PART(hand,r,i==1?.042f:-.042f,0,-.022f,.038f,.043f,.073f,ivory,.25f);
  for(int k=0;k<4;k++)PART(hand,r,(k-1.5f)*.021f,0,-.054f,.02f,.04f,held?.033f:.078f,held?tint:ivory,.32f);
 }
 #undef PART
}


static void draw_peer(void){for(int i=0;i<8;i++)draw_actor(performers+i,i);}
