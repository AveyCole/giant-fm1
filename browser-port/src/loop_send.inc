// Single transfer. The UI queues the snapshot, the mixer pins completed
// layers, and the worker renders stereo PCM and primes the streaming reader.
#include <unistd.h>
static struct {
    atomic_int state;
    int bank,track,pattern,frames;
    bool loadBoard,fromBoard;
    CutList slices;
    int16_t *loaded;
    char folder[400],notice[40];
    float timer;
} sendLoop;
enum { SEND_IDLE,SEND_START,SEND_WAIT,SEND_CANCEL,SEND_INVALID,SEND_ERROR,SEND_READY };
static void *write_loop_sample(void *unused){
    while(sendLoop.state==SEND_START)usleep(1000);
    if(sendLoop.state==SEND_CANCEL){sendLoop.state=SEND_ERROR;return NULL;}
    int16_t *pcm=NULL;
    int n;
    if(sendLoop.fromBoard)n=cut_bounce(sendLoop.bank==3?wallLoop:boardCut.pcm,sendLoop.slices,&pcm);
    else while(!(n=agent_render_snapshot(&pcm)))usleep(2000);
    if(n<0){sendLoop.state=n==-1?SEND_INVALID:SEND_ERROR;return NULL;}
    if(sendLoop.loadBoard){
        sendLoop.frames=n;sendLoop.loaded=pcm;sendLoop.state=SEND_READY;return NULL;
    }
    char path[512];
    snprintf(path,sizeof path,sendLoop.fromBoard?"%s/Chop-%c-XXXXXX.wav":"%s/Agent-%c-XXXXXX.wav",sendLoop.folder,'A'+sendLoop.bank);
    int fd=mkstemps(path,4);
    if(fd<0){free(pcm);sendLoop.state=SEND_ERROR;return NULL;}
    FILE *f=fdopen(fd,"wb");
    // Quest and WAV PCM both use little-endian byte order.
    uint32_t header[]={0x46464952,36+4u*n,0x45564157,0x20746d66,16,0x00020001,
                      AL_RATE,AL_RATE*4,0x00100004,0x61746164,4u*n};
    bool ok=f&&fwrite(header,sizeof header,1,f)==1&&fwrite(pcm,4,n,f)==(size_t)n;
    free(pcm);
    if(f){if(fclose(f))ok=false;}else close(fd);
    if(ok)ok=mi_prepare_hit(path,strrchr(path,'/')+1);
    if(!ok)unlink(path);
    sendLoop.state=ok?SEND_READY:SEND_ERROR;
    return NULL;
}
static int selected_pulse_track(void);
static void assign_loop(int pattern,int track,int slot);
static void send_message(const char *msg){
    snprintf(sendLoop.notice,sizeof sendLoop.notice,"%s",msg);
    sendLoop.timer=3;
}
static void transfer_clip(int bankIndex,bool loadBoard,bool fromBoard,bool whole){
    if(sendLoop.state!=SEND_IDLE)return;
    LoopView v={0};if(!fromBoard)agent_view(bankIndex,&v);
    if(!fromBoard&&v.state!=AL_PLAYING&&v.state!=AL_STOPPED){send_message(v.state==AL_EMPTY?"BANK EMPTY":"FINISH RECORDING FIRST");return;}
    if(!loadBoard&&mi_sample_count()>=192){send_message("PULSE SAMPLE LIBRARY FULL");return;}
    sendLoop.fromBoard=fromBoard;sendLoop.loadBoard=loadBoard;
    if(bankIndex==3)sendLoop.slices=(CutList){.count=1,.part={wallList.part[wallList.selected]}};
    else if(fromBoard)sendLoop.slices=cut_selection(whole);
    sendLoop.bank=bankIndex;sendLoop.track=selected_pulse_track();sendLoop.pattern=rack.pattern;
    snprintf(sendLoop.folder,sizeof sendLoop.folder,"%s/Pulse",W.dataDir);
    pthread_t thread;
    sendLoop.state=SEND_START;
    if(pthread_create(&thread,NULL,write_loop_sample,NULL)){
        sendLoop.state=SEND_IDLE;send_message("SEND FAILED");return;
    }
    pthread_detach(thread);
    sendLoop.state=(fromBoard||agent_snapshot(bankIndex))?SEND_WAIT:SEND_CANCEL;
    send_message(loadBoard?"LOADING BOARD...":"COPYING TO PULSE...");
}
static void poll_loop_send(float dt){
    sendLoop.timer-=dt;
    int state=atomic_load(&sendLoop.state);
    if(state<SEND_INVALID)return;
    if(state==SEND_READY&&sendLoop.loadBoard){
        if(atomic_flag_test_and_set(&cutLock))return;
        audition.list.count=0;audition.pcm=NULL;audition.head=-1;
        atomic_flag_clear(&cutLock);
        free(boardCut.pcm);boardCut.pcm=sendLoop.loaded;
        boardCut.frames=sendLoop.frames;boardCut.bank=sendLoop.bank;
        boardCut.depth=0;cut_reset();
        send_message("BOARD READY");sendLoop.state=SEND_IDLE;return;
    }
    int slot=state==SEND_READY?mi_commit_hit():-1;
    if(slot>=0){
        assign_loop(sendLoop.pattern,sendLoop.track,slot);
        snprintf(sendLoop.notice,sizeof sendLoop.notice,"%c SENT TO PULSE %c / TRACK %d",
                 'A'+sendLoop.bank,'A'+sendLoop.pattern,sendLoop.track+1);
        sendLoop.timer=3;
    }else send_message(state==SEND_INVALID?"FINISH RECORDING FIRST":"SEND FAILED - CHECK STORAGE");
    sendLoop.state=SEND_IDLE;
}
