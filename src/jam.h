// Multiplayer LAN audio. Only the network worker touches sockets.
// Each bounded SPSC queue has one writer and one reader.
#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#undef IN
#undef near
#undef far
#define jam_close closesocket
typedef SOCKET JamSocket;
#else
#include <arpa/inet.h>
#include <sys/socket.h>
#include <unistd.h>
#define jam_close close
typedef int JamSocket;
#endif
#include <time.h>
#include <stdatomic.h>
#include <stdint.h>
#include <pthread.h>
#include <string.h>
typedef struct { uint32_t tag,id,seq; int16_t pcm[512]; } JamPacket;
typedef struct { atomic_uint w,r; JamPacket data[8]; } JamRing;
static JamRing jamTx,jamRx;
static atomic_int jamMode,jamState,jamAccept;
// Head and both hands. Separate datagrams keep audio compatible with audio-only peers.
typedef struct {float pos[3],rot[4];} JamJoint;
typedef struct {JamJoint joint[3];uint32_t style;} JamPose;
typedef struct {uint32_t tag,id,seq;JamPose pose;} JamMotion;
static pthread_mutex_t poseLock=PTHREAD_MUTEX_INITIALIZER;
static JamPose poseIn,poseOut;
static uint32_t poseTime;
static unsigned jam_count(JamRing *q){return atomic_load(&q->w)-atomic_load(&q->r);}
static void jam_put(JamRing *q,JamPacket *p){
 unsigned w=q->w;
 if(w-q->r>=8)return;
 q->data[w%8]=*p;q->w=w+1;
}
static int jam_get(JamRing *q,JamPacket *p){
 unsigned r=q->r;
 if(r==q->w)return 0;
 *p=q->data[r%8];q->r=r+1;return 1;
}
// One playback cursor per incoming stream. Preserve continuous PCM untouched.
typedef struct {int ready,reserve,steady;uint32_t previous;int tail[2];} JamCursor;
static void jam_block(JamRing *q,JamCursor *cursor,JamPacket *b){
 int restart=!cursor->ready;
 if(jam_count(q)>=2+cursor->reserve)cursor->ready=1;
 while(jam_count(q)>5){jam_get(q,b);restart=1;}
 if(!cursor->ready||!jam_get(q,b)){
  if(cursor->ready){cursor->reserve=1;cursor->steady=0;}
  cursor->ready=0;
  for(int j=0;j<512;j++){
   int *v=cursor->tail+(j&1);*v=*v*47/48;b->pcm[j]=*v;
  }
  return;
 }
 if(cursor->reserve&&++cursor->steady>=625)cursor->reserve=cursor->steady=0;
 if(b->seq&&cursor->previous&&b->seq!=cursor->previous+1)restart=1;
 cursor->previous=b->seq;
 if(restart)for(int i=0;i<96;i++)for(int c=0;c<2;c++){
  int k=i*2+c;b->pcm[k]=(cursor->tail[c]*(96-i)+b->pcm[k]*i)/96;
 }
 cursor->tail[0]=b->pcm[510];cursor->tail[1]=b->pcm[511];
}
static void jam_audio(int16_t *buf,int n,int mute){
 static JamPacket a,b;
 static int at;static JamCursor cursor;
 static float wet[2],blend;
 if(jamState!=3){
  at=0;memset(&cursor,0,sizeof cursor);jamRx.r=jamRx.w;
  if(!blend)return;
 }
 for(int i=0;i<n;i++){
  int live=jamState==3;
  if(!at&&live)jam_block(&jamRx,&cursor,&b);
  blend+=((live?1.f:0.f)-blend)*.012f;
  if(!live&&blend<.0001f)blend=0;
  for(int c=0;c<2;c++){
   int j=at*2+c,k=i*2+c;
   a.pcm[j]=buf[k];
   if(live&&!mute)wet[c]=b.pcm[j];
   else wet[c]*=.94f;
   buf[k]=(int16_t)(buf[k]*(1-.5f*blend)+wet[c]*.49f*blend);
  }
  if(live&&++at==256){jam_put(&jamTx,&a);at=0;}
 }
}
static uint32_t jam_now(void){
 struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);
 return (uint32_t)(t.tv_sec*1000ULL+t.tv_nsec/1000000);
}
enum { J_HELLO=0x314d4647,J_OK,J_AUDIO,J_BYE,J_POSE,J_ROSTER,J_SCENE };
#include "scene_wire.inc"
#include "online.inc"
#include "lan_host.inc"
static void *jam_worker(void *arg){
 int host=(intptr_t)arg==1;
#ifdef _WIN32
 WSADATA wd;
 if(WSAStartup(MAKEWORD(2,2),&wd)){jamState=4;return NULL;}
#endif
 JamSocket fd=socket(AF_INET,SOCK_DGRAM,0);
 struct sockaddr_in addr={0},peer={0},from={0};
 addr.sin_family=AF_INET;addr.sin_port=htons(host?39741:0);
 int yes=1;
 if(fd==(JamSocket)-1||bind(fd,(struct sockaddr*)&addr,sizeof addr)||
 (!host&&setsockopt(fd,SOL_SOCKET,SO_BROADCAST,(char*)&yes,sizeof yes))){
  jamState=4;goto end;
 }
 if(host){lan_host(fd);goto end;}
 addr.sin_addr.s_addr=INADDR_BROADCAST;addr.sin_port=htons(39741);
 uint32_t id=jam_now()|1,last=0,ping=jam_now()-1000,seq=0,prev=0;
 int linked=0;
 JamPacket p={0};
 uint32_t poseSent=0,poseSeq=0,posePrev=0;
 while(jamMode){
  uint32_t now=jam_now();
  if(!host&&!linked&&now-ping>=400){
   ping=now;p.tag=J_HELLO;p.id=id;p.seq=J_ROSTER;
   sendto(fd,(char*)&p,12,0,(struct sockaddr*)&addr,sizeof addr);
  }
 
  if(linked&&now-last>3000){jamState=5;break;}
  if(linked){
   while(jam_get(&jamTx,&p)){
    p.tag=J_AUDIO;p.id=id;p.seq=++seq;
    sendto(fd,(char*)&p,sizeof p,0,(struct sockaddr*)&peer,sizeof peer);
   }
   if(now-poseSent>=32){
    JamMotion motion={J_POSE,id,++poseSeq};
    pthread_mutex_lock(&poseLock);motion.pose=poseOut;pthread_mutex_unlock(&poseLock);
    if(motion.pose.style&256)sendto(fd,(char*)&motion,sizeof motion,0,(struct sockaddr*)&peer,sizeof peer);
    SceneWire wire={J_SCENE,id,poseSeq,scene_copy()};
    if(wire.frame.venue)sendto(fd,(char*)&wire,sizeof wire,0,(struct sockaddr*)&peer,sizeof peer);
    poseSent=now;
   }
  }
  fd_set set;FD_ZERO(&set);FD_SET(fd,&set);
  struct timeval tv={0,1000};
  if(select((int)fd+1,&set,NULL,NULL,&tv)<=0)continue;
  socklen_t len=sizeof from;
  int size=recvfrom(fd,(char*)&p,sizeof p,0,(struct sockaddr*)&from,&len);
  if(size<12)continue;
  if(!linked){
   if(size!=12)continue;
   if(p.tag==J_OK&&p.id==id&&from.sin_port==addr.sin_port){
    peer=from;linked=1;last=now;jamState=3;
   }
   continue;
  }
  if(from.sin_addr.s_addr!=peer.sin_addr.s_addr||from.sin_port!=peer.sin_port||p.id!=id)continue;
  if(p.tag==J_BYE){jamState=5;break;}

  if(!linked)continue;
  if(p.tag==J_OK&&!host){last=now;continue;}
  if(size==sizeof(SceneWire)&&p.tag==J_SCENE){
   scene_receive(0,p.pcm,p.seq,now);continue;
  }
  if(size==sizeof(LanRoster)&&p.tag==J_ROSTER&&(int32_t)(p.seq-posePrev)>0){
   LanRoster roster;memcpy(&roster,&p,sizeof roster);
   if(roster.seat<1||roster.seat>7||roster.count>8||roster.count<2)continue;
   posePrev=p.seq;roomSeat=roster.seat;
   pthread_mutex_lock(&poseLock);
   for(int i=0;i<8;i++){
    if(i!=roomSeat&&room_valid_pose(&roster.poses[i])){
     roomTimes[i]=now;roomPoses[i]=roster.poses[i];
    }else roomTimes[i]=0;
   }
   roomCount=roster.count;
   pthread_mutex_unlock(&poseLock);
   continue;
  }
  if(size==sizeof(JamMotion)&&p.tag==J_POSE&&(int32_t)(p.seq-posePrev)>0){
   JamMotion motion;memcpy(&motion,&p,sizeof motion);
   int valid=1;
   for(int i=0;i<3;i++){
    JamJoint *j=&motion.pose.joint[i];
    for(int k=0;k<3;k++)if(!(j->pos[k]>=-50&&j->pos[k]<=50))valid=0;
    float norm=0;for(int k=0;k<4;k++)norm+=j->rot[k]*j->rot[k];
    if(!(norm>.9f&&norm<1.1f))valid=0;
   }
   if(valid){
    posePrev=p.seq;
    pthread_mutex_lock(&poseLock);poseIn=motion.pose;poseTime=now;pthread_mutex_unlock(&poseLock);
   }
   continue;
  }
  if(size==sizeof p&&p.tag==J_AUDIO&&(int32_t)(p.seq-prev)>0){
   last=now;prev=p.seq;jam_put(&jamRx,&p);
  }
 }
 if(linked){p.tag=J_BYE;p.id=id;sendto(fd,(char*)&p,12,0,(struct sockaddr*)&peer,sizeof peer);}
end:
 if(fd!=(JamSocket)-1)jam_close(fd);
#ifdef _WIN32
 WSACleanup();
#endif
 return NULL;
}

static pthread_t jamThread;
static int jamStarted;
static void jam_stop(void){
 jamMode=0;
 if(jamStarted)pthread_join(jamThread,NULL);
 jamState=jamStarted=jamAccept=roomCount=0;
 crypto_wipe(roomPass,sizeof roomPass);
}
static void jam_choose(int mode){
 if(jamMode){
  if(jamMode==1&&lanPending&&mode==1)jamAccept=1;
  else jam_stop();
  return;
 }
 pthread_mutex_lock(&poseLock);poseTime=0;poseOut.style=0;memset(roomTimes,0,sizeof roomTimes);memset(sceneTime,0,sizeof sceneTime);memset(&sceneTx,0,sizeof sceneTx);pthread_mutex_unlock(&poseLock);
 jamTx.r=jamTx.w;jamMode=mode;jamState=1;
 jamStarted=!pthread_create(&jamThread,NULL,mode>=3?room_worker:jam_worker,(void*)(intptr_t)mode);
 if(!jamStarted)jamState=4;
}


