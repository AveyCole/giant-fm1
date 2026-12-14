// Remote performer in room coordinates, rendered once per eye from the same filtered pose.
static const unsigned jamColors[]={0x45dfc0,0xff9554,0x9e99ff,0xec608d,0xf5cd52,0x66baff,0xfff3cf,0x96e55b,0xf279ee,0xf25144};
static const char *jamNames[]={"MINT","EMBER","IRIS","ROSE","GOLD","SKY","PEARL","LIME","ORCHID","CHERRY"};
static const char *jamLooks[]={"PHONES","CAP","BEANIE","BARE","HALO","BUCKET","WIZARD"};
static const char *jamFaces[]={"CHEDDAR BUTT","GINGER","SIAMESE","TUXEDO","CALICO","BLUE","SNOW","MIDNIGHT","CAPTAIN","MALLORY GRAPES"};
static const char *jamCoats[]={"GRAPHITE","DENIM","BOMBER","CREAM","BERRY"};
static const char *jamSounds[]={"DRUM","GONG","BELL"};
static int jamFace,jamCoat,jamSound;
static int jamTint,jamLook=6;
typedef struct { V3 at[3]; Q4 rot[3]; unsigned style;bool seen; } Performer;
static Performer performers[8];
static void jam_preference(bool save){
 char path[512];snprintf(path,sizeof path,"%s/jam-avatar.txt",W.dataDir);
 FILE *f=fopen(path,save?"w":"r");
 if(!f)return;
 if(save)fprintf(f,"%d %d %d %d %d\n",jamTint,jamLook,jamFace,jamCoat,jamSound);
 else {int a,b,c=0,d=0,e=0;if(fscanf(f,"%d %d %d %d %d",&a,&b,&c,&d,&e)>=2&&a>=0&&a<10&&b>=0&&b<7){jamTint=a;jamLook=b;jamFace=c>=0&&c<10?c:0;jamCoat=d>=0&&d<5?d:0;jamSound=e>=0&&e<3?e:0;}}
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
static float catSq(float t){return t*t;}
static int catSurface(int f,unsigned base,unsigned chest,int kind){
 enum {N=84,H=54};
 static int ids[10][3];
 if(ids[f][kind])return ids[f][kind];
 GfxVtx *v=calloc((N+1)*(H+1),sizeof(*v));
 uint32_t *ix=malloc(N*H*6*sizeof(*ix));
 if(!ix||!v){free(ix);free(v);return -1;}
 int count=0;
 for(int j=0;j<=H;j++)for(int i=0;i<=N;i++){
  int k=j*(N+1)+i;
  float a=(i*2.f/N-1)*M_PI,b=(j*1.f/H-.5f)*M_PI;
  float x=sinf(a)*cosf(b),y=sinf(b),z=-cosf(a)*cosf(b),u=fabsf(x);
  float t=sinf(31*x+5*sinf(7*y)+6*z)+.5f*cosf(67*y+42*x)+.4f*sinf(177*x-75*y);
  float noise=.5f+.5f*sinf(381*x+261*y+53*z);
  unsigned c=base;
  bool longhair=f==0||f==6||f==8;
  float hair=longhair?.015f:.006f;
  float X=x*(.135f+.013f*y),Y=.12f*y,Z=.116f*z;
  if(z<0){
   float nose=expf(-catSq(x*3.7f)-catSq((y+.26f)*2.95f));
   float muzzle=expf(-catSq((u-.18f)*4.6f)-catSq((y+.44f)*4.4f));
   float socket=expf(-catSq((u-.39f)*5)-catSq((y-.085f)*6));
   Z+=-.046f*nose-.038f*muzzle+.012f*socket;
   hair*=.22f+.78f*u*u;
   float blaze=(f==9?.085f:.154f)-.19f*y+.47f*fmaxf(0,-y-.14f)+.021f*t;
   if(f==9)c=u<.82f&&y<.76f+.05f*t?0x685f61:0xc6b8ab;
   if(f==2&&x*x+catSq(y+.08f)<.57f+.08f*t)c=0x533932;
   if((f==9||f==0||f==3||f==4)&&(fabsf(x+.04f*y)<blaze||y<-.64f+.05f*t))c=chest;
   if(f==4&&c!=chest)c=x<-.11f+.09f*t?0x372e31:0xdb833c;
   if((f==1||f==5)&&((y>.29f&&cosf(34*x+3*y)>.38f&&u<.46f)||(u>.58f&&cosf(34*y-7*u)>.45f)))c=f==1?0x994721:0x445466;
   if(f==1&&y<-.37f&&u<.48f)c=chest;
  }
  if(kind==1){X=x*(.108f+.026f*y);Y=.124f*y;Z=.085f*z;c=chest;hair*=1.08f;}
  if(kind==2){
   float r=(1-y)*.5f;
   X=x*(.014f+.069f*r);Y=.065f*y;Z=z*.033f;
   if(f==9||f==2)c=0x50464a;
   if(z<-.66f&&y>-.49f)c=0xab7773;
   hair=.004f;
  }
  if(f==8&&kind!=2){
   float m=sinf(12*x+3*y+z)*cosf(11*y-5*x)+t*.43f;
   if(!kind&&z<0&&u<.44f&&y<.22f)m-=1.3f;
   if(!kind&&x>.12f&&x<.36f&&y>.24f&&y<.61f)m+=1;
   if(kind==1&&u<.21f)m+=.85f;
   if(m>.32f)c=m>1.13f?0xc48f56:m>.79f?0x986038:0x5b4336;
  }
  Col C=hexcol(c,1);float shade=.81f+.27f*noise+.055f*t+.08f*y;
  v[k]=(GfxVtx){{X,Y,Z},{x,y,z},{0,0},{C.r*shade,C.g*shade,C.b*shade,hair*(.9f+.2f*noise)}};
  if(i&&j){ix[count++]=k-N-2;ix[count++]=k-1;ix[count++]=k;ix[count++]=k;ix[count++]=k-N-1;ix[count++]=k-N-2;}
 }
 int id=gfx_mesh_create(v,(N+1)*(H+1),ix,count);
 free(v);free(ix);return ids[f][kind]=id;
}
static void catFur(int f,unsigned base,unsigned bib,int kind,V3 p,Q4 q){
 int mesh=catSurface(f,base,bib,kind);
 if(mesh>=0)gfx_draw_fur(mesh,mtrs(p,q,v3(miniScale,miniScale,miniScale)),vlen(vsub(p,gHeadW))<1.9f?7:2,7,v3(0,-.35,.12),.16,.19);
}

static void draw_actor(Performer *actor,int slot){
 if(!actor->seen||(slot!=8&&jamState!=3))return;
 unsigned tint=jamColors[(actor->style&15)%10],hat=(actor->style>>4&7)%7;
 static const unsigned fabric[]={0x16212c,0x22416a,0x343d2b,0xd6bc98,0x57263f};
 static const unsigned panels[]={0x354455,0x406897,0x616a47,0xf9deb6,0x9d425b};
 unsigned face=(actor->style>>12&15)%10,coat=(actor->style>>16&15)%5;
 unsigned dark=fabric[coat],trim=panels[coat],ivory=0xede4ce;
 float phase=(jam_now()%60000)*.001f+slot*1.7f;
 float blink=fmodf(phase,4.35f)<.105f?.14f:1.f;
 V3 head=actor->at[0];Q4 q=actor->rot[0],body=qaxis(v3(0,1,0),yaw_of(q));
 V3 shift=slot==8?v3(0,0,0):actor_offset(actor,slot);
 head=vadd(head,shift);
 if(vlen(vsub(head,gHeadW))<.28f)return;
 #define PART(base,rot,x,y,z,w,h,d,c,e) jam_part(base,rot,MESH_SPHERE,v3(x,y,z),v3(w,h,d),c,e)

 static const unsigned fur[]={0x655f67,0xe78b39,0xeacfa9,0x292633,0xfff0d8,0x78879f,0xfff7ec,0x252238,0x302729,0xcabeb1};
 static const unsigned iris[]={0xb9d478,0x93ddbc,0x66ceff,0xffbe4c,0x96cc77,0xffac45,0x70cff6,0xd4ed69,0xa6ed82,0x93b9cc};
 const unsigned milk=0xfff8eb,ink=0x181323,F=fur[face],point=0x533932;
 unsigned bib=face==2?0xdcb993:face==5||(face==7||face==8)?F:milk;
 unsigned toe=face==2?point:bib;
 
 // A loose jacket over a tapered chest, with a ruff spilling over the neckline.
 PART(head,body,0,-.33,.025,.35,.45,.24,dark,.19);
 PART(head,body,0,-.234,.02,.386,.20,.255,trim,.19);
 catFur(face,F,bib,1,vadd(head,qrot(body,vmul(v3(0,-.196,-.043),miniScale))),body);
 PART(head,body,0,-.167,0,.295,.041,.257,tint,.35);
 PART(head,body,0,-.199,-.129,.049,.049,.014,0xeaa646,.45);
 PART(head,body,0,-.196,-.138,.024,.024,.008,tint,.64);
 catFur(face,F,bib,0,head,q);
 for(int side=-1;side<=1;side+=2){
  float x=side;
  PART(head,body,x*.163,-.272,.019,.103,.187,.164,trim,.16);
  PART(head,body,x*.166,-.318,.018,.099,.04,.163,tint,.28);
  bool brim=hat==6||hat==5;
  Q4 ear=qmul(q,qaxis(v3(0,0,1),-x*((brim?1.1f:.44f)+.055f*sinf(phase*3+x))));
  V3 root=vadd(head,qrot(q,vmul(v3(x*(brim?.132:.096),brim?.032:.103,-.008),miniScale)));
  catFur(face,F,bib,2,root,ear);
  unsigned eye=face==6&&side<0?0xffc467:iris[face];
  V3 socket=vadd(head,qrot(q,vmul(v3(x*.052,.012,-.104),miniScale)));
  Q4 lid=qmul(q,qaxis(v3(0,0,1),x*.18));
  float open=blink*(face==9?.81f:1);
  PART(socket,lid,0,0,0,.053,.042*open,.031,ink,.2);
  PART(socket,lid,0,0,-.004,.046,.035*open,.031,eye,.38);
  PART(socket,lid,0,0,-.018,face==8?.009:.017,.034*open,.009,ink,.15);
  PART(socket,lid,-.006,.008*open,-.022,.006,.006*open,.003,0xffffff,.96);
  PART(head,q,x*.010,-.034,-.174,.006,.004,.004,0x42252d,.27);
  PART(head,q,x*.017,-.064,-.152,.032,.002,.003,0x584444,.18);
  for(int k=-1;k<=1;k++){
   Q4 w=qmul(q,qaxis(v3(0,0,1),x*(.20f*k-.09f)));
   PART(head,w,x*.119,-.051,-.136,.148,.0018,.002,face==8?0x95837a:0xfff4dc,.66);
  }
  if(!hat){
   PART(head,q,x*.154,0,.01,.054,.141,.127,dark,.23);
   PART(head,q,x*.176,0,.01,.026,.107,.097,tint,.42);
  }
 }
 PART(head,q,0,-.032,-.168,.034,.020,.014,face==2||face==7||face==8?ink:0xe88d92,.31);
 if(face==0)PART(head,q,-.004,-.031,-.175,.009,.008,.004,0x492c37,.23);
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
 }
 for(int i=1;i<=2;i++){
  V3 hand=vadd(actor->at[i],shift);Q4 r=actor->rot[i];
  if(vlen(vsub(hand,gHeadW))<.21f)continue;
  bool held=actor->style&(1u<<(9+i));

  PART(hand,r,0,0,0,.101,.083,.122,toe,.29);
  PART(hand,r,0,0,.051,.10,.084,.052,F,.24);
  PART(hand,r,0,-.038,0,.055,.014,.053,0xe39495,.32);
  for(int k=-1;k<=1;k++){
   PART(hand,r,k*.031,0,-.047,.04,.062,held?.045:.074,toe,.32);
   PART(hand,r,k*.031,-.029,-.053,.021,.011,.024,0xe39495,.34);
  }
 }
 #undef PART
}


static void draw_peer(void){for(int i=0;i<8;i++)draw_actor(performers+i,i);}


