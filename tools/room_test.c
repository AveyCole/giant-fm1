#include "jam.h"
#include <stdlib.h>
int main(int argc,char **argv){
 int id=atoi(argv[1]),good=0,poses=0,peak=0;
 strcpy(roomIP,"127.0.0.1");
 strcpy(roomPass,id==8?"00000000000000000000000000000000":"00112233445566778899AABBCCDDEEFF");
#ifdef _WIN32
 timeBeginPeriod(1);
#endif
 jam_choose(id?4:3);
 uint32_t start=jam_now();
 int duration=id?4900:6100;
 for(int tick=0;tick*8<duration;tick++){
  int16_t b[512];for(int j=0;j<512;j++)b[j]=id*1000;
  jam_audio(b,256,0);
  pthread_mutex_lock(&poseLock);
  poseOut.style=256+id;
  int seen=0;
  for(int i=0;i<3;i++)poseOut.joint[i].rot[3]=1;
  for(int i=0;i<8;i++)if(roomTimes[i]&&roomPoses[i].style!=poseOut.style)seen++;
  if(seen>poses)poses=seen;
  pthread_mutex_unlock(&poseLock);
  if(roomCount>peak)peak=roomCount;
  int expect=500*id+490*(28-id)/7;
  if(roomCount==8&&abs(b[511]-expect)<10)good++;
  while(jam_now()-start<(tick+1)*8u){
   struct timespec t={0,1000000};nanosleep(&t,NULL);
  }
 }
 int state=jamState;jam_stop();
 printf("player %d state %d peak %d poses %d correct mixes %d\n",id,state,peak,poses,good);
 return id==8?state==3:good<100||poses!=7;
}
