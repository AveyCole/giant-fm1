#include "agent_looper.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
static int16_t pcm[512];
static void run(int frames,int feed){
    while(frames>0){
        int n=frames>256?256:frames;
        for(int j=0;j<2*n;j++)pcm[j]=feed;
        agent_process(pcm,n);frames-=n;
    }
}
static LoopView see(int i){LoopView v;agent_view(i,&v);return v;}
static void cmd(int i,int act){assert(agent_cmd(i,act));}
int main(void){
    agent_init();agent_bpm(120);
    cmd(0,AL_TIME);cmd(0,AL_REC);cmd(1,AL_REC);run(64000,2000);
    assert(see(0).layers==1&&see(0).frames==64000&&see(0).pos==0);
    assert(see(1).state==AL_RECORDING);
    run(16000,2000);cmd(1,AL_REC);run(256,0);
    assert(see(1).frames==80000&&pcm[510]==3200);
    cmd(1,AL_CLEAR);cmd(1,AL_SOURCE);cmd(1,AL_LINK);cmd(1,AL_REC);
    run(64000-see(0).pos,0);assert(see(1).state==AL_WAIT);
    run(64000,0);cmd(1,AL_REC);run(256,0);
    assert(see(1).layers==1&&see(1).frames==64000&&pcm[510]==2880);
    cmd(0,AL_PLAY);run(256,0);assert(pcm[510]==1280);
    puts("Dual free / sync, phase-locked A to B, no self-feedback passed");
    cmd(1,AL_CLEAR);cmd(0,AL_PLAY);cmd(0,AL_AUTO);cmd(0,AL_DUB);
    run(64000*2,1000);
    assert(see(0).layers==3&&see(0).state==AL_DUBBING);
    cmd(0,AL_DUB);run(256,0);assert(pcm[510]==3200);
    cmd(0,AL_UNDO);run(256,0);assert(pcm[510]==2400);
    cmd(0,AL_CLEAR);run(256,0);assert(!pcm[510]);
    cmd(0,AL_AUTO);cmd(0,AL_CLICK);cmd(0,AL_REC);run(256,0);
    for(int i=0;i<512;i++)assert(!pcm[i]);
    agent_monitor(pcm,256);assert(pcm[2]!=0);
    run(64000,0);assert(!pcm[510]);assert(see(0).wave[0]==0);
    cmd(0,AL_CLEAR);agent_bpm(40);
    for(int i=0;i<3;i++)cmd(0,AL_TIME);
    cmd(0,AL_REC);run(48*AL_RATE,100);assert(see(0).frames==48*AL_RATE&&see(0).layers==1);
    cmd(0,AL_AUTO);cmd(0,AL_DUB);run(48*AL_RATE*7,2000);
    assert(see(0).layers==AL_LAYERS&&see(0).state==AL_PLAYING);
    puts("Auto overdub, undo, clear, click isolation, 48 second cycle and layer cap passed");
    cmd(0,AL_CLEAR);cmd(0,AL_AUTO);cmd(0,AL_TIME);
    cmd(0,AL_REC);run(3200,1000);run(3200,3000);run(3200,5000);cmd(0,AL_REC);run(256,0);
    assert(agent_trim(0,3200,6400));run(3200,0);
    assert(see(0).pos==3200&&pcm[0]==2400);
    cmd(0,AL_DUB);run(3200,1000);assert(see(0).layers==2);
    assert(agent_trim(0,0,9600));run(256,0);assert(pcm[510]==3200);
    run(3200,0);assert(pcm[510]==4000);
    run(3200,0);assert(pcm[510]==800);
    assert(!agent_trim(0,2100,2000));
    cmd(0,AL_UNDO);run(3200,0);assert(pcm[510]==2400);
    puts("Trim, overdub window, widening, original audio and undo passed");
    agent_stop_all();run(256,0);assert(see(0).state==AL_STOPPED&&see(0).layers>0);
    cmd(0,AL_PLAY);run(256,0);assert(see(0).state==AL_PLAYING);
    puts("Room stop and preserved loop passed");
    return 0;
}
