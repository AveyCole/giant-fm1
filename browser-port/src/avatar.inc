// Remote performer in room coordinates, rendered once per eye from the same filtered pose.
static const unsigned jamColors[]={0x45dfc0,0xff9554,0x9e99ff,0xec608d,0xf5cd52,0x66baff,0xfff3cf,0x96e55b,0xf279ee,0xf25144};
static const char *jamNames[]={"MINT","EMBER","IRIS","ROSE","GOLD","SKY","PEARL","LIME","ORCHID","CHERRY"};
static const char *jamLooks[]={"STUDIO","CAP","BEANIE","CAT","HALO","BUCKET","WIZARD"};
static const char *jamFaces[]={"CLASSIC","SHADES","SMILE","PIXEL","CYCLOPS"};
static const char *jamCoats[]={"GRAPHITE","DENIM","BOMBER","CREAM","BERRY"};
static const char *jamSounds[]={"DRUM","GONG","BELL"};
static int jamFace,jamCoat,jamSound;
static int jamTint,jamLook;
typedef struct { V3 at[3]; Q4 rot[3]; unsigned style;bool seen; } Performer;
static Performer performers[8];
static void jam_preference(bool save){
 char path[512];snprintf(path,sizeof path,"%s/jam-avatar.txt",W.dataDir);
 FILE *f=fopen(path,save?"w":"r");
 if(!f)return;
 if(save)fprintf(f,"%d %d %d %d %d\n",jamTint,jamLook,jamFace,jamCoat,jamSound);
 else {int a,b,c=0,d=0,e=0;if(fscanf(f,"%d %d %d %d %d",&a,&b,&c,&d,&e)>=2&&a>=0&&a<10&&b>=0&&b<7){jamTint=a;jamLook=b;jamFace=c>=0&&c<5?c:0;jamCoat=d>=0&&d<5?d:0;jamSound=e>=0&&e<3?e:0;}}
 fclose(f);
}
#include "shared_room.inc"
static void jam_track(float dt,Q4 look){
 if(jamState!=3){requestedRoom=-1;memset(performers,0,sizeof performers);return;}
 JamPose mine={0},others[8]={0};uint32_t times[8]={0};
 mine.style=shared_style()|256|jamTint|(jamLook<<4)|(jamFace<<12)|(jamCoat<<16)|((unsigned)jamSound<<26);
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
 if(jamMode>=3||roomCount>=2){memcpy(others,roomPoses,sizeof others);memcpy(times,roomTimes,sizeof times);}
 else{others[0]=poseIn;times[0]=poseTime;}
 pthread_mutex_unlock(&poseLock);
 for(int slot=0;slot<8;slot++){
 Performer *actor=performers+slot;
 if(!times[slot]||jam_now()-times[slot]>600){actor->seen=false;continue;}
 JamPose other=others[slot];
 shared_receive(slot,other.style);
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
 gfx_draw(mesh,mtrs(vadd(origin,qrot(q,vmul(off,miniScale))),q,vmul(size,miniScale)),hexcol(color,1),0,NULL,glow);
}
static V3 actor_offset(Performer *actor,int slot){
 V3 head=actor->at[0];Q4 body=qaxis(v3(0,1,0),yaw_of(actor->rot[0]));
 // Separate coincident players without moving their actual controls.
 float gap=vlen(vsub(head,gHeadW));
 V3 shift=qrot(body,v3((jamMode==1?1:-1)*fmaxf(0,.58f-gap),0,0));
 if((jamMode>=3||roomCount>=2)&&gap<.75f){
  int place=(slot-roomSeat+8)%8;
  float side=(place&1)?1.f:-1.f;
  shift=qrot(body,vmul(v3(side*(.55f+.32f*((place-1)/2)),0,-.38f),1-gap/.75f));
 }
 return shift;
}
static void draw_actor(Performer *actor,int slot){
 if(!actor->seen||jamState!=3)return;
 unsigned tint=jamColors[(actor->style&15)%10],hat=(actor->style>>4&7)%7;
 static const unsigned fabric[]={0x16212c,0x22416a,0x343d2b,0xd6bc98,0x57263f};
 static const unsigned panels[]={0x354455,0x406897,0x616a47,0xf9deb6,0x9d425b};
 unsigned face=(actor->style>>12&15)%5,coat=(actor->style>>16&15)%5;
 unsigned dark=fabric[coat],trim=panels[coat],ivory=0xede4ce;
 float phase=(jam_now()%60000)*.001f+slot*1.7f;
 float blink=fmodf(phase,4.35f)<.105f?.14f:1.f;
 V3 head=actor->at[0];Q4 q=actor->rot[0],body=qaxis(v3(0,1,0),yaw_of(q));
 V3 shift=actor_offset(actor,slot);
 head=vadd(head,shift);
 if(vlen(vsub(head,gHeadW))<.28f)return;
 #define PART(base,rot,x,y,z,w,h,d,c,e) jam_part(base,rot,MESH_SPHERE,v3(x,y,z),v3(w,h,d),c,e)
 PART(head,body,0,-.355f,.025f,.40f,.48f,.235f,dark,.12f);
 PART(head,body,0,-.245f,.02f,.435f,.21f,.265f,trim,.1f);
 PART(head,body,0,-.158f,.01f,.24f,.083f,.212f,tint,.27f);
 jam_part(head,body,MESH_BOX,v3(0,-.33f,-.099f),v3(.008f,.272f,.009f),0x849099,.15f);
 for(int i=0;i<4;i++)jam_part(head,body,MESH_BOX,v3(.057f+.012f*i,-.273f,-.103f),v3(.007f,i==1?.045f:i==2?.032f:.019f,.01f),tint,.65f);
 // Ribbed cuffs, shoulder piping, zipper pull and a stitched badge.
 PART(head,body,0,-.51f,.025f,.315f,.064f,.187f,trim,.13f);
 PART(head,body,0,-.235f,-.121f,.019f,.033f,.012f,ivory,.3f);
 for(int side=-1;side<=1;side+=2){
  PART(head,body,side*.185f,-.26f,.016f,.093f,.178f,.191f,dark,.17f);
  PART(head,body,side*.203f,-.28f,.015f,.061f,.031f,.177f,tint,.3f);
  jam_part(head,body,MESH_BOX,v3(side*.087f,-.411f,-.076f),v3(.087f,.009f,.012f),trim,.15f);
 }
 PART(head,body,-.087f,-.265f,-.103f,.058f,.058f,.017f,ivory,.24f);
 PART(head,body,-.087f,-.265f,-.112f,.041f,.041f,.009f,tint,.5f);
 PART(head,q,0,0,0,.232f,.255f,.223f,ivory,.17f);
 PART(head,q,0,-.007f,-.05f,.218f,.136f,.162f,0x0b1722,.13f);
 for(int s=-1;s<=1;s+=2){
  if(face==0)PART(head,q,s*.041f,0,-.125f,.019f,.042f*blink,.012f,tint,1);
  if(face==1){
   PART(head,q,s*.045f,.001f,-.124f,.086f,.058f,.017f,tint,.75f);
   PART(head,q,s*.045f,.001f,-.132f,.074f,.047f,.013f,0x182f47,.25f);
   PART(head,q,s*.045f-.012f,.01f,-.14f,.026f,.006f,.003f,ivory,.8f);
  }
  if(face==2){
   for(int j=-2;j<=2;j++)PART(head,q,s*.04f+j*.008f,(.02f-fabsf(j)*.006f)*blink,-.126f,.013f,.012f,.012f,tint,.98f);
   for(int j=0;j<4;j++)PART(head,q,s*j*.007f,-.033f+j*j*.001f,-.126f,.01f,.008f,.009f,tint,.98f);
  }
  if(face==3)for(int j=-1;j<=1;j++)jam_part(head,q,MESH_BOX,v3(s*.042f+j*.014f,.002f,-.125f),v3(.01f,(.032f+.014f*sinf(phase*6+j*2))*blink,.011f),tint,1);
  if(face==4&&s==1){
   PART(head,q,0,0,-.127f,.082f,.079f*blink,.018f,tint,.9f);
   PART(head,q,.008f,0,-.136f,.042f,.048f*blink,.012f,0x111928,.18f);
   PART(head,q,0,.01f,-.143f,.014f,.014f*blink,.004f,ivory,1);
  }
  PART(head,q,s*.119f,0,.006f,.063f,.132f,.118f,dark,.19f);
  PART(head,q,s*.143f,0,.006f,.027f,.100f,.093f,tint,.38f);
  PART(head,q,s*.155f,0,.006f,.011f,.062f,.06f,trim,.2f);
 }
 if(hat==6){
  unsigned felt=0x392969,gold=0xffc560;
  PART(head,q,0,.092f,0,.436f,.032f,.408f,0x221844,.26f);
  PART(head,q,0,.099f,0,.421f,.029f,.396f,felt,.34f);
  jam_part(head,q,MESH_CONE,v3(0,.246f,0),v3(.257f,.307f,.257f),felt,.28f);
  jam_part(head,q,MESH_CYL,v3(0,.124f,0),v3(.235f,.035f,.235f),0x241836,.23f);
  jam_part(head,q,MESH_CYL,v3(0,.142f,0),v3(.223f,.006f,.223f),gold,.52f);
  jam_part(head,q,MESH_BOX,v3(0,.123f,-.118f),v3(.046f,.034f,.008f),gold,.58f);
  PART(head,q,0,.124f,-.124f,.028f,.025f,.012f,tint,.96f);
  for(int j=0;j<8;j++){
   float a=j*2.4f,y=.175f+j*.023f,r=(.4f-y)*.417f;
   V3 p=vadd(head,qrot(q,v3(r*sinf(a),y,-r*cosf(a))));
   Q4 axis=qmul(q,qaxis(v3(0,1,0),-a));
   PART(p,axis,0,0,0,.008f,.031f,.012f,gold,.86f);
   PART(p,axis,0,0,0,.024f,.008f,.012f,gold,.86f);
  }
  PART(head,q,0,.399f,0,.026f,.026f,.026f,gold,.92f);
 }else if(hat==3){
  for(int i=-1;i<=1;i+=2){
   jam_part(head,q,MESH_CONE,v3(i*.081f,.126f,0),v3(.089f,.129f,.071f),trim,.31f);
   jam_part(head,q,MESH_CONE,v3(i*.081f,.12f,-.017f),v3(.055f,.087f,.062f),tint,.7f);
  }
 }else if(hat==4){
  for(int i=0;i<16;i++){
   float a=i*.392699f;
   V3 u=v3(cosf(a)*.13f,.177f+.01f*sinf(phase*2),sinf(a)*.13f);
   gfx_draw(MESH_BOX,mtrs(vadd(head,qrot(q,u)),qmul(q,qaxis(v3(0,1,0),-a)),v3(.012f,.009f,.054f)),hexcol(tint,1),0,NULL,.95f);
  }
 }else if(hat==5){
  jam_part(head,q,MESH_CYL,v3(0,.113f,0),v3(.245f,.108f,.24f),trim,.22f);
  jam_part(head,q,MESH_CYL,v3(0,.076f,0),v3(.249f,.026f,.245f),tint,.32f);
  PART(head,q,0,.061f,0,.345f,.027f,.34f,trim,.22f);
 }else if(hat==2){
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
