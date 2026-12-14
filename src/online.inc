// Private 8-player room. One host mixes a different return for every player.
// Never forward LAN discovery port 39741. Online mode uses only UDP 39742.
#include "monocypher/monocypher.h"
#ifdef _WIN32
#include <bcrypt.h>
static int room_random(void *p,int n){return BCryptGenRandom(NULL,p,n,BCRYPT_USE_SYSTEM_PREFERRED_RNG)==0;}
#elif defined(__APPLE__)
#include <stdlib.h>
static int room_random(void *p,int n){arc4random_buf(p,n);return 1;}
#else
#include <sys/random.h>
static int room_random(void *p,int n){return getrandom(p,n,0)==n;}
#endif
#include <stdio.h>
#define ROOM_PORT 39742
enum { ROOM_HELLO=1,ROOM_OFFER,ROOM_CONFIRM,ROOM_READY,ROOM_SOUND,ROOM_MOVE,ROOM_EXIT,ROOM_SCENE,ROOM_PC };
static char roomIP[16],roomPass[33];
static const char roomHex[]="0123456789ABCDEF";
static atomic_int roomCount,roomSeat;
static JamPose roomPoses[8];
static uint32_t roomTimes[8];
typedef struct {
 struct sockaddr_in addr;
 uint8_t local[16],remote[16];
 uint64_t sent,received;
 uint32_t last;
 uint32_t lanID,modern;
 int active; JamCursor cursor;
 JamRing queue;
} RoomLink;
typedef struct {uint8_t nonce[24],mac[16],body[1041];} RoomWire;
static int room_generate(void){
 uint8_t raw[16];
 if(!room_random(raw,16))return 0;
 for(int i=0;i<16;i++){roomPass[2*i]=roomHex[raw[i]>>4];roomPass[2*i+1]=roomHex[raw[i]&15];}
 roomPass[32]=0;crypto_wipe(raw,16);return 1;
}
static void room_send(JamSocket fd,RoomLink *l,uint8_t *key,int kind,const void *data,int n){
 RoomWire w;uint8_t plain[1041];
 if(n<0||n>1024)return;
 memcpy(w.nonce,l->local,16);l->sent++;memcpy(w.nonce+16,&l->sent,8);
 memcpy(plain,l->remote,16);plain[16]=kind;
 if(n)memcpy(plain+17,data,n);
 crypto_aead_lock(w.body,w.mac,key,w.nonce,NULL,0,plain,n+17);
 sendto(fd,(char*)&w,57+n,0,(struct sockaddr*)&l->addr,sizeof l->addr);
}
static int room_valid_pose(const JamPose *p){
 if(!(p->style&256))return 0;
 for(int i=0;i<3;i++){
  const JamJoint *j=&p->joint[i];float norm=0;
  for(int k=0;k<4;k++){
   uint32_t bits;memcpy(&bits,&j->rot[k],4);
   if((bits&0x7fffffff)>0x3f810000)return 0;
   norm+=j->rot[k]*j->rot[k];
  }
  if(norm<.9f||norm>1.1f)return 0;
  for(int k=0;k<3;k++){
   uint32_t bits;memcpy(&bits,&j->pos[k],4);
   if((bits&0x7fffffff)>0x42480000)return 0;
  }
 }
 return 1;
}
static void room_mix(JamSocket fd,RoomLink *links,uint8_t *key,JamPacket *own,int count){
 JamPacket source[8]={{0}},mix={0};
 int sum[512];
 source[0]=*own;
 for(int j=0;j<512;j++)sum[j]=own->pcm[j];
 for(int i=1;i<8;i++)if(links[i].active){
  RoomLink *l=links+i;
  jam_block(&l->queue,&l->cursor,source+i);
  for(int j=0;j<512;j++)sum[j]+=source[i].pcm[j];
 }
 for(int i=0;i<8;i++)if(!i||links[i].active){
  for(int j=0;j<512;j++)mix.pcm[j]=(sum[j]-source[i].pcm[j])/(count>1?count-1:1);
  if(i&&!key){
   mix.tag=J_AUDIO;mix.id=links[i].lanID;mix.seq=++links[i].sent;
   sendto(fd,(char*)&mix,sizeof mix,0,(struct sockaddr*)&links[i].addr,sizeof links[i].addr);
  }else if(i)room_send(fd,links+i,key,ROOM_SOUND,mix.pcm,1024);
  else {mix.seq=0;jam_put(&jamRx,&mix);}
 }
}
static void *room_worker(void *arg){
 int host=(intptr_t)arg==3;
#ifdef _WIN32
 WSADATA wd;
 if(WSAStartup(MAKEWORD(2,2),&wd)){jamState=4;return NULL;}
#endif
 RoomLink links[8]={0};RoomLink *server=links;
 JamSocket fd=socket(AF_INET,SOCK_DGRAM,0);
 uint8_t key[32];crypto_blake2b(key,32,(const uint8_t*)roomPass,32);
 struct sockaddr_in addr={0};addr.sin_family=AF_INET;addr.sin_port=htons(host?ROOM_PORT:0);
 if(fd==(JamSocket)-1||bind(fd,(struct sockaddr*)&addr,sizeof addr)){jamState=4;goto end;}
 if(!host){
  server->addr.sin_family=AF_INET;server->addr.sin_port=htons(ROOM_PORT);
  if(inet_pton(AF_INET,roomIP,&server->addr.sin_addr)!=1||!room_random(server->local,16)){jamState=4;goto end;}
 }else {roomSeat=0;roomCount=1;jamState=3;}
 uint32_t start=jam_now(),hello=start-500,poseSent=0;
 int offered=0;
 while(jamMode){
  uint32_t now=jam_now();
  if(host){
   int count=1;
   for(int i=1;i<8;i++){
    RoomLink *l=links+i;
    if(l->addr.sin_port&&now-l->last>4500){memset(l,0,sizeof *l);pthread_mutex_lock(&poseLock);roomTimes[i]=0;pthread_mutex_unlock(&poseLock);}
    if(l->active)count++;
   }
   roomCount=count;
  }else if(!server->active){
   if(now-start>12000){jamState=6;break;}
   if(now-hello>=350){
    room_send(fd,server,key,offered?ROOM_CONFIRM:ROOM_HELLO,NULL,0);hello=now;
   }
  }else if(now-server->last>4500){jamState=5;break;}
  if(jamState==3){
   JamPacket audio;
   while(jam_get(&jamTx,&audio)){
    if(host)room_mix(fd,links,key,&audio,roomCount);
    else room_send(fd,server,key,ROOM_SOUND,audio.pcm,1024);
   }
   if(host){
    PcSlice slice;
    if(pcLive&&roomCount>1)for(int b=0;b<(roomCount<=2?4:roomCount<=4?3:2)&&pc_slice(&slice,now,b);b++)for(int i=1;i<8;i++)
     if(links[i].active)room_send(fd,links+i,key,ROOM_PC,&slice,sizeof slice);
   }else{
    PcEvent ev;
    for(int k=0;k<8&&pc_pop(&ev);k++)room_send(fd,server,key,ROOM_PC,&ev,sizeof ev);
   }
   if(now-poseSent>=32){
    poseSent=now;
    SceneFrame scene=scene_copy();
    if(scene.venue){
     if(host){for(int i=1;i<8;i++)if(links[i].active)room_send(fd,links+i,key,ROOM_SCENE,&scene,sizeof scene);}
     else room_send(fd,server,key,ROOM_SCENE,&scene,sizeof scene);
    }
    pthread_mutex_lock(&poseLock);
    JamPose mine=poseOut;
    pthread_mutex_unlock(&poseLock);
    if(host){
     JamPose all[8]={0};all[0]=mine;
     pthread_mutex_lock(&poseLock);
     for(int i=1;i<8;i++)if(links[i].active&&now-roomTimes[i]<600)all[i]=roomPoses[i];
     pthread_mutex_unlock(&poseLock);
     uint8_t batch[1+sizeof all];batch[0]=roomCount;memcpy(batch+1,all,sizeof all);
     for(int i=1;i<8;i++)if(links[i].active)room_send(fd,links+i,key,ROOM_MOVE,batch,sizeof batch);
    }else room_send(fd,server,key,ROOM_MOVE,&mine,sizeof mine);
   }
  }
  fd_set set;FD_ZERO(&set);FD_SET(fd,&set);struct timeval tv={0,1000};
  if(select((int)fd+1,&set,NULL,NULL,&tv)<=0)continue;
  struct sockaddr_in from={0};socklen_t len=sizeof from;
  RoomWire w;uint8_t plain[1041];
  int n=recvfrom(fd,(char*)&w,sizeof w,0,(struct sockaddr*)&from,&len);
  if(n<57||n>1081)continue;
  if(!host&&(from.sin_addr.s_addr!=server->addr.sin_addr.s_addr||from.sin_port!=server->addr.sin_port))continue;
  if(crypto_aead_unlock(plain,w.mac,key,w.nonce,NULL,0,w.body,n-40))continue;
  n-=57;int kind=plain[16];uint8_t *data=plain+17;
  uint64_t seq;memcpy(&seq,w.nonce+16,8);
  int seat=0;
  if(host){
   int vacant=0;
   for(int i=1;i<8;i++){
    if(!links[i].addr.sin_port){vacant=i;continue;}
    if(links[i].addr.sin_port==from.sin_port&&links[i].addr.sin_addr.s_addr==from.sin_addr.s_addr&&!memcmp(w.nonce,links[i].remote,16)){seat=i;break;}
   }
   if(kind==ROOM_HELLO&&n==0){
    if(!seat){
     if(!vacant||!room_random(links[vacant].local,16))continue;
     seat=vacant;links[seat].addr=from;links[seat].last=now;memcpy(links[seat].remote,w.nonce,16);
    }
    if(!links[seat].active&&seq>links[seat].received){
     links[seat].received=seq;room_send(fd,links+seat,key,ROOM_OFFER,NULL,0);
    }
    continue;
   }
   if(!seat)continue;
  }
  RoomLink *l=links+seat;
  if(memcmp(plain,l->local,16)||seq<=l->received)continue;
  if(!host&&!offered&&kind==ROOM_OFFER&&!n){
   memcpy(l->remote,w.nonce,16);offered=1;hello=now-500;l->received=seq;continue;
  }
  if(memcmp(w.nonce,l->remote,16))continue;
  l->received=seq;l->last=now;
  if(host&&kind==ROOM_CONFIRM&&!n){
   l->active=1;uint8_t slot=seat;room_send(fd,l,key,ROOM_READY,&slot,1);continue;
  }
  if(!host&&offered&&kind==ROOM_READY&&n==1&&data[0]>=1&&data[0]<8){
   roomSeat=data[0];l->active=1;jamState=3;continue;
  }
  if(!l->active)continue;
  if(kind==ROOM_EXIT){
   if(!host){jamState=5;break;}
   memset(l,0,sizeof *l);continue;
  }
  if(kind==ROOM_PC){
   if(host&&n==sizeof(PcEvent))pc_net_input(seat,data);
   if(!host&&n==sizeof(PcSlice))pc_receive(data,now);
   continue;
  }
  if(kind==ROOM_SCENE&&n==sizeof(SceneFrame))scene_receive(seat,data,(uint32_t)seq,now);
  if(kind==ROOM_SOUND&&n==1024){
   JamPacket a={0};memcpy(a.pcm,data,1024);
   jam_put(host?&l->queue:&jamRx,&a);
  }
  if(kind==ROOM_MOVE){
   pthread_mutex_lock(&poseLock);
   if(host&&n==sizeof(JamPose)){
    JamPose v;memcpy(&v,data,sizeof v);
    if(room_valid_pose(&v)){roomPoses[seat]=v;roomTimes[seat]=now;}
   }else if(!host&&n==1+sizeof roomPoses&&data[0]>=1&&data[0]<=8){
    roomCount=data[0];
    for(int i=0;i<8;i++){
     JamPose v;memcpy(&v,data+1+i*sizeof v,sizeof v);
     if(i!=roomSeat&&room_valid_pose(&v)){roomPoses[i]=v;roomTimes[i]=now;}
     else roomTimes[i]=0;
    }
   }
   pthread_mutex_unlock(&poseLock);
  }
 }
 for(int i=0;i<8;i++)if(links[i].active)room_send(fd,links+i,key,ROOM_EXIT,NULL,0);
end:
 crypto_wipe(key,sizeof key);
 if(fd!=(JamSocket)-1)jam_close(fd);
#ifdef _WIN32
 WSACleanup();
#endif
 return NULL;
}

