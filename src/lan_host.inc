// Keep listening while playing. Each endpoint gets its own sequence and audio queue.
typedef struct {uint32_t tag,id,seq,count,seat; JamPose poses[8];} LanRoster;
static atomic_int lanPending;
static void lan_host(JamSocket fd){
 RoomLink slots[8]={0};
 uint32_t ping=jam_now()-500,poseSent=0,poseSeq=0;
 int pending=0;
 roomSeat=0;
 while(jamMode){
  uint32_t now=jam_now();int count=1;
  for(int i=1;i<8;i++){
   RoomLink *l=slots+i;
   if(l->addr.sin_port&&now-l->last>3500){
    if(i==pending){pending=0;jamAccept=0;}
    memset(l,0,sizeof *l);
    pthread_mutex_lock(&poseLock);roomTimes[i]=0;pthread_mutex_unlock(&poseLock);
   }
   if(l->active)count++;
  }
  if(pending&&atomic_exchange(&jamAccept,0)){
   slots[pending].active=1;slots[pending].last=now;pending=0;count++;ping=now-500;
  }
  roomCount=count;lanPending=pending;
  jamState=count>1?3:pending?2:1;
  if(now-ping>=400){
   ping=now;
   for(int i=1;i<8;i++)if(slots[i].active){
    uint32_t ack[3]={J_OK,slots[i].lanID,0};
    sendto(fd,(char*)ack,12,0,(struct sockaddr*)&slots[i].addr,sizeof slots[i].addr);
   }
  }
  JamPacket a;
  while(jam_get(&jamTx,&a))if(count>1)room_mix(fd,slots,NULL,&a,count);
  PcSlice slice;
  if(count>1&&pcLive)for(int b=0;b<(count<=2?4:count<=4?3:2)&&pc_slice(&slice,now,b);b++)
   for(int i=1;i<8;i++)if(slots[i].active&&slots[i].modern)
    pc_lan_send(fd,&slots[i].addr,slots[i].lanID,&slice,sizeof slice);
  if(count>1&&now-poseSent>=32){
   poseSent=now;LanRoster roster={J_ROSTER,0,++poseSeq,count};
   pthread_mutex_lock(&poseLock);
   roster.poses[0]=poseOut;
   for(int i=1;i<8;i++)if(slots[i].active&&now-roomTimes[i]<600)roster.poses[i]=roomPoses[i];
   pthread_mutex_unlock(&poseLock);
   for(int i=1;i<8;i++)if(slots[i].active){
    RoomLink *l=slots+i;roster.id=l->lanID;roster.seat=i;
    SceneWire wire={J_SCENE,l->lanID,poseSeq,scene_copy()};
    if(l->modern&&wire.frame.venue)sendto(fd,(char*)&wire,sizeof wire,0,(struct sockaddr*)&l->addr,sizeof l->addr);
    if(l->modern)sendto(fd,(char*)&roster,sizeof roster,0,(struct sockaddr*)&l->addr,sizeof l->addr);
    else {
     JamMotion m={J_POSE,l->lanID,poseSeq,roster.poses[0]};
     sendto(fd,(char*)&m,sizeof m,0,(struct sockaddr*)&l->addr,sizeof l->addr);
    }
   }
  }
  fd_set set;FD_ZERO(&set);FD_SET(fd,&set);struct timeval tv={0,1000};
  if(select((int)fd+1,&set,NULL,NULL,&tv)<=0)continue;
  struct sockaddr_in from={0};socklen_t len=sizeof from;
  int n=recvfrom(fd,(char*)&a,sizeof a,0,(struct sockaddr*)&from,&len);
  if(n<12)continue;
  int seat=0,freeSlot=0;
  for(int i=1;i<8;i++){
   RoomLink *l=slots+i;
   if(!l->addr.sin_port){if(!freeSlot)freeSlot=i;continue;}
   if(l->addr.sin_addr.s_addr==from.sin_addr.s_addr&&l->addr.sin_port==from.sin_port&&a.id==l->lanID){seat=i;break;}
  }
  if(!seat&&a.tag==J_HELLO&&n==12&&!pending&&freeSlot){
   seat=pending=freeSlot;slots[seat].addr=from;slots[seat].lanID=a.id;slots[seat].modern=a.seq==J_ROSTER;
  }
  if(!seat)continue;
  RoomLink *l=slots+seat;
  if(a.tag==J_HELLO&&n==12){l->last=now;continue;}
  if(!l->active)continue;
  if(a.tag==J_BYE){l->last=now-4000;continue;}
  if(a.tag==J_PC&&n==12+sizeof(PcEvent))pc_net_input(seat,a.pcm);
  if(a.tag==J_SCENE&&n==sizeof(SceneWire))scene_receive(seat,a.pcm,a.seq,now);
  if(a.tag==J_AUDIO&&n==sizeof a&&(int32_t)(a.seq-l->received)>0){
   l->last=now;l->received=a.seq;jam_put(&l->queue,&a);
  }
  if(a.tag==J_POSE&&n==sizeof(JamMotion)){
   JamMotion m;memcpy(&m,&a,sizeof m);
   if(room_valid_pose(&m.pose)){
    pthread_mutex_lock(&poseLock);roomTimes[seat]=now;roomPoses[seat]=m.pose;pthread_mutex_unlock(&poseLock);
   }
  }
 }
 for(int i=1;i<8;i++)if(slots[i].active){
  uint32_t bye[3]={J_BYE,slots[i].lanID,0};
  sendto(fd,(char*)bye,12,0,(struct sockaddr*)&slots[i].addr,sizeof slots[i].addr);
 }
 lanPending=0;
}

