static void pw_write_audio(PwPad p){
 int n=p.b-p.a;
 if(n<2||!p.pcm){pw_note("EMPTY PAD");return;}
 char path[600],name[90];FILE *f=NULL;
 for(int i=0;i<999;i++){
  snprintf(name,sizeof name,"Pad-%c%02d-%03d.wav",'A'+pwSel/16,1+pwSel%16,i);
  snprintf(path,sizeof path,"%s/Pulse/%s",W.dataDir,name);
  f=fopen(path,"rb");if(f){fclose(f);f=NULL;continue;}f=fopen(path,"wb");break;
 }
 if(!f){pw_note("EXPORT FAILED");return;}
 uint32_t h[]={0x46464952,36+4u*n,0x45564157,0x20746d66,16,0x00020001,32000,128000,0x00100004,0x61746164,4u*n};
 int16_t *pcm=malloc(n*4u);
 if(pcm)for(int i=0;i<n;i++)memcpy(pcm+2*i,p.pcm+2*(p.reverse?p.b-1-i:p.a+i),4);
 bool ok=pcm&&fwrite(h,sizeof h,1,f)==1&&fwrite(pcm,4,n,f)==(size_t)n;
 free(pcm);if(fclose(f)||!ok){remove(path);pw_note("EXPORT FAILED");return;}
 if(sendLoop.state==SEND_IDLE&&mi_prepare_hit(path,name))pwFile=mi_commit_hit();
 pw_note(name);
}
static void pw_apply(void){
 PwPad p=pwPads[pwSel];
 if(pwCapture||pwLoading>=0){pw_note("BUSY");return;}
 pwChanged=true;
 if(pwEdit==EDIT_RECALL){
  if(!pwHistoryMode){
   if(p.n){pw_note("CHOOSE EMPTY PAD");return;}
   if(atomic_flag_test_and_set(&pwHistGuard)){pw_note("TRY AGAIN");return;}
   unsigned n=pwHistorySecs*32000;if(n>pwHistValid)n=pwHistValid;
   unsigned start=(pwHistCursor+PW_HISTORY-n)%PW_HISTORY,first=PW_HISTORY-start;
   if(first>n)first=n;
   memcpy(pwBuffer,pwHistory+start*2,first*4);
   if(n>first)memcpy(pwBuffer+first*2,pwHistory,4*(n-first));
   atomic_flag_clear(&pwHistGuard);
   pwDest=pwSel;pwRecorded=n;pwCapture=3;return;
  }
  int target=pwHistorySeq;
  for(int i=0;i<64;i++)for(int j=0;j<64;j++)if(pwGrid[target][i][j]){pw_note("CHOOSE EMPTY SEQ");return;}
  int tick=480000/pwBpm,count=0;unsigned span=pwHistorySecs*32000;
  if(span>64*tick)span=64*tick;
  pw_enter();
  unsigned first=0;
  for(unsigned j=pwPastCount;j>0;j--){
   PwPast e=pwPast[(pwPastPos-j)%4096];
   if(pwFrameTime-e.time>span)continue;
   if(!count)first=e.time;
   unsigned k=(e.time-first+tick/2)/tick;if(k<64){pwGrid[target][e.pad][k]=e.event;count++;}
  }
  if(count)pwBars[target]=(span-1)/(16*tick);
  pw_exit();pw_note(count?"PAD EVENTS SAVED":"NO RECENT PADS");return;
 }
 if(pwEdit==EDIT_WARP){
  if(pwPads[pwWarpPad].n||pwWarpPad==pwSel){pw_note("CHOOSE EMPTY PAD");return;}
  int span=p.b-p.a,n=span*pwStretch/100;
  if(span<128||n>PW_MAX){pw_note("CHECK LENGTH / MAX 60S");return;}
  int16_t *dst=malloc(n*4u);if(!dst){pw_note("MEMORY FULL");return;}
  // Two Hann-windowed grains per frame. Output time and read pitch are independent.
  float rate=exp2f(pwWarpPitch/12.f);
  for(int i=0;i<n;i++){
   float sum[2]={0};
   for(int k=0;k<2;k++){
    int offset=(i%512)-k*512;
    float t=(i-offset)*100.f/pwStretch+offset*rate;
    t=clampf(t,0,span-1);
    int a=(int)t,b=a+1<span?a+1:a;
    float w=.5f+.5f*cosf(offset*.00613592315f);
    for(int c=0;c<2;c++){
     float x=p.pcm[2*(p.a+a)+c],y=p.pcm[2*(p.a+b)+c];
     sum[c]+=w*(x+(y-x)*(t-a));
    }
   }
   for(int c=0;c<2;c++)dst[2*i+c]=clampf(sum[c],-32767,32767);
  }
  pw_replace(pwWarpPad,(PwPad){.n=n,.b=n,.pcm=dst,.tone=1,.gain=1});
  pw_play(pwWarpPad,108,0);pw_note("STRETCHED TO PAD");return;
 }
 if(pwEdit==EDIT_SONG){
  if(pwSongAction==4){
   int steps=0;
   if(pwSongN){for(int j=0;j<pwSongN;j++)steps+=pw_seq_len(pwSong[j]);}
   else steps=pw_seq_len(pwSeq);
   int n=(int)llround(steps*480000./pwBpm);
   if(n>32000*120){pw_note("MIX LIMIT 120 SEC");return;}
   int16_t *pcm=malloc(n*4u);if(!pcm){pw_note("MEMORY FULL");return;}
   pw_enter();pwBounce=pcm;pwBounceN=0;pwBounceMax=n;pwBounceState=1;
   pwSongMode=pwSongN>0;pwRecord=0;pwStop=1;pwRun=1;pw_exit();return;
  }
  pw_enter();
  if(!pwSongAction&&pwSongN<64){pwSongSlot=pwSongN;pwSong[pwSongN++]=pwSeq;}
  if(pwSongAction==1&&pwSongSlot<pwSongN){pwSongN--;memmove(pwSong+pwSongSlot,pwSong+pwSongSlot+1,(pwSongN-pwSongSlot)*sizeof(int));}
  if(pwSongAction>=2){pwSongMode=pwSongAction==2&&pwSongN;pwSongPos=0;pwRecord=0;pwStop=1;pwRun=1;}
  pw_exit();return;
 }
 if(pwEdit==EDIT_COPY){
  if(!pwCopyAction){
   if(pwCopyTo==pwSel||!p.n||pwPads[pwCopyTo].n){pw_note("USE EMPTY TARGET");return;}
   int16_t *pcm=malloc(p.n*4u);if(!pcm){pw_note("MEMORY FULL");return;}
   memcpy(pcm,p.pcm,p.n*4u);p.pcm=pcm;pw_replace(pwCopyTo,p);
   pw_enter();pwShape[pwCopyTo]=pwShape[pwSel];pw_exit();
  }else{
   if(pwCopyAction==1&&pwCopySeq==pwSeq){pw_note("CHOOSE ANOTHER SEQ");return;}
   if(pwCopyAction==2&&pwBars[pwSeq]>=2){pw_note("MAX FOUR BARS");return;}
   if(pwCopyAction!=2&&pwConfirm!=pwCopyAction+10){pwConfirm=pwCopyAction+10;pw_note("SELECT AGAIN TO REPLACE");return;}
   pwConfirm=0;pw_enter();int n=pw_seq_len(pwSeq);
   for(int i=0;i<64;i++)for(int j=0;j<64;j++){
    if(pwCopyAction==1)pwGrid[pwCopySeq][i][j]=pwBeat[i][j];
    if(pwCopyAction==2&&j<n)pwBeat[i][j+n]=pwBeat[i][j];
    if(pwCopyAction==3)pwBeat[i][j]=0;
   }
   if(pwCopyAction==1)memcpy(pwLanes[pwCopySeq],pwLanes[pwSeq],sizeof pwLanes[0]);
   if(pwCopyAction==2)memcpy(pwLanes[pwSeq]+n,pwLanes[pwSeq],n*sizeof(PwLane));
   if(pwCopyAction==3)memset(pwLanes[pwSeq],0,sizeof pwLanes[0]);
   if(pwCopyAction==1)pwBars[pwCopySeq]=pwBars[pwSeq];
   if(pwCopyAction==2)pwBars[pwSeq]=n/8-1;
   pw_exit();
  }
  pw_note("DONE");return;
 }
 if(pwEdit==EDIT_SLICE){
  if(!boardCut.list.count){pw_note("SHIFT SAMPLE TO SPLICE");return;}
  pwBank=pwSliceBank;pwSel=16*pwBank;pwChopParts=pwSliceCount;pwEqual=pwSliceMode;
  pw_chop();pwChopParts=16;pwEqual=0;return;
 }
 if(pwEdit==EDIT_FILE){
  if(pwFileAction==2){pw_write_audio(p);return;}
  if(pwConfirm!=pwFileAction+1){pwConfirm=pwFileAction+1;pw_note("SELECT AGAIN TO CONFIRM");return;}
  pwConfirm=0;
  if(pwFileAction<2){
   pwRun=pwRecord=0;pwStop=1;
   pwNamed=pwProject+1;pw_store(!pwFileAction);pwNamed=0;pwChanged=true;return;
  }
  if(!p.n||p.b-p.a<2){pw_note("EMPTY PAD");return;}
  if(pwFileAction==3){
   int16_t *copy=malloc(p.n*4u);if(!copy){pw_note("MEMORY FULL");return;}
   memcpy(copy,p.pcm,p.n*4u);pw_normalize(copy+2*p.a,p.b-p.a);p.pcm=copy;pw_replace(pwSel,p);
  }else{
   int n=p.b-p.a;int16_t *copy=malloc(n*4u);if(!copy){pw_note("MEMORY FULL");return;}
   memcpy(copy,p.pcm+2*p.a,n*4u);p.pcm=copy;p.a=0;p.n=p.b=n;pw_replace(pwSel,p);
  }
  pw_note("DONE");return;
 }
 pw_play(pwSel,108,0);
}
