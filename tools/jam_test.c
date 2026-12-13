#include "jam.h"
#include <stdio.h>
int main(int argc,char **argv){
 int seen=0,first=0;
 int host=argc==1,good=0,live=0;
#ifdef _WIN32
 timeBeginPeriod(1);
#endif
 jam_choose(host?1:2);
 uint32_t start=jam_now(); for(int i=0;i<1250;i++){
  if(jamState==2)jam_choose(1);
  if(jamState==3){
   live++;
   pthread_mutex_lock(&poseLock);
   poseOut.style=256+(host?1:2);
   for(int k=0;k<3;k++){
    poseOut.joint[k].rot[3]=1;
    poseOut.joint[k].pos[0]=live*.001f;
   }
   if(poseIn.style==256+(host?2:1)&&poseIn.joint[2].pos[0]>0)seen++;
   pthread_mutex_unlock(&poseLock);
  }
  int16_t b[512];for(int j=0;j<512;j++)b[j]=host?1000:-1000;
  jam_audio(b,256,0);
  if(b[511]>=-15&&b[511]<=15){good++;if(!first)first=live;}
  if(live>340||jamState>3)break;
  while(jam_now()-start<(i+1)*8u){}
 }
 printf("state %d live %d mixed %d\n",(int)jamState,live,good);
 printf("pose frames %d first mix block %d\n",seen,first);
 jam_stop();return good<250||seen<250;
}


