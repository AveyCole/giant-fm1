// Agent Looper for Giant FM-1. The audio thread owns all loop data.
// Two independent banks, each with non-destructive, phase-aligned layers.
#include "agent_looper.h"
#include <math.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>

#define CAP (AL_RATE*AL_SECONDS)
#define FADE 96
typedef struct {
    int16_t *pcm;
    int start,end,lo[AL_LAYERS],hi[AL_LAYERS];
    int count, length, pos, written, target, bars, level, source, wait;
    bool playing, recording, autoDub, link;
    float gain, last[2], tail[2];
    int transition;
    int peak[AL_LAYERS][AL_POINTS];
    int span;
} Bank;
static Bank bank[2];
typedef struct {
    atomic_int start,end,state,layers,frames,pos,bars,level,source,autoDub,link,click;
    atomic_int wave[AL_POINTS];
} Display;
static Display meter[2];
typedef struct {int cmd,start,end;} Action;
static Action actions[32];
static atomic_uint rd,wr;
static atomic_int tempo=120;
static bool click;
static int16_t monitor[256];
static int beatPos,beatLen;
static int16_t sample16(float x){return (int16_t)fmaxf(-32768,fminf(32767,x));}
static void publish(int i){
    Bank *b=&bank[i];Display *v=&meter[i];
    v->start=b->count?b->start:0;v->end=b->count?b->end:b->written;
    v->state=b->wait?AL_WAIT:b->recording?(b->count?AL_DUBBING:AL_RECORDING):
              b->playing?AL_PLAYING:b->count?AL_STOPPED:AL_EMPTY;
    v->layers=b->count;v->frames=b->length?b->length:b->written;
    v->pos=b->count?b->pos:b->written;v->bars=b->bars;v->level=b->level;
    v->autoDub=b->autoDub;v->source=b->source;v->link=b->link;v->click=click;
}
void agent_view(int i,LoopView *v){
    Display *m=&meter[i];
    v->start=m->start;v->end=m->end;
    v->state=m->state;v->layers=m->layers;v->frames=m->frames;v->pos=m->pos;
    v->bars=m->bars;v->level=m->level;v->autoDub=m->autoDub;
    v->source=m->source;v->link=m->link;v->click=m->click;
    for(int k=0;k<AL_POINTS;k++)v->wave[k]=atomic_load_explicit(&m->wave[k],memory_order_relaxed);
}
void agent_init(void){
    for(int i=0;i<2;i++){
        Bank *b=&bank[i];
        if(!b->pcm)b->pcm=calloc((size_t)AL_LAYERS*CAP*2,sizeof(int16_t));
        b->level=8;b->gain=.8f;publish(i);
    }
}
void agent_bpm(int bpm){tempo=bpm<40?40:bpm>240?240:bpm;}
static bool queue(int i,int action,int start,int end){
    if(i<0||i>1||!bank[i].pcm||action<0||action>AL_CLICK+2)return false;
    unsigned w=atomic_load_explicit(&wr,memory_order_relaxed);
    if(w-atomic_load_explicit(&rd,memory_order_acquire)>=32)return false;
    actions[w&31]=(Action){i*32+action,start,end};
    atomic_store_explicit(&wr,w+1,memory_order_release);return true;
}
bool agent_cmd(int i,int action){return action<=AL_CLICK&&queue(i,action,0,0);}
bool agent_trim(int i,int start,int end){
    return start>=0&&end<=CAP&&end-start>=AL_RATE/20&&queue(i,AL_CLICK+1,start,end);
}
// The mixer publishes immutable layer ranges. Only a new take can overwrite PCM.
static atomic_int pinned=-1;
static Bank frozen;
static atomic_int exportState;
enum { EXPORT_IDLE, EXPORT_REQUEST, EXPORT_READY, EXPORT_INVALID };
bool agent_snapshot(int i){
    int idle=EXPORT_IDLE;
    if(!atomic_compare_exchange_strong(&exportState,&idle,EXPORT_REQUEST))return false;
    if(queue(i,AL_CLICK+2,0,0))return true;
    exportState=EXPORT_IDLE;
    return false;
}
static void freeze_loop(int i){
    Bank *b=&bank[i];
    if(!b->count||b->recording||b->wait){exportState=EXPORT_INVALID;return;}
    pinned=i;
    frozen.pcm=b->pcm;frozen.count=b->count;frozen.start=b->start;frozen.end=b->end;
    memcpy(frozen.lo,b->lo,sizeof b->lo);
    memcpy(frozen.hi,b->hi,sizeof b->hi);
    exportState=EXPORT_READY;
}
// One consumer on the file worker. Zero means the mixer has not responded yet.
int agent_render_snapshot(int16_t **pcm){
    int state=atomic_load(&exportState);
    if(state==EXPORT_REQUEST)return 0;
    if(state!=EXPORT_READY){exportState=EXPORT_IDLE;return -1;}
    int n=frozen.end-frozen.start;
    int16_t *dst=malloc(2*n*sizeof *dst);
    if(dst){
        int peak=32767;
        for(int j=0;j<n;j++)for(int c=0;c<2;c++){
            int pos=j+frozen.start,sum=0;
            for(int l=0;l<frozen.count;l++)
                if(pos>=frozen.lo[l]&&pos<frozen.hi[l])sum+=frozen.pcm[2*(l*CAP+pos)+c];
            if(abs(sum)>peak)peak=abs(sum);
        }
        float gain=32000.f/peak;
        for(int j=0;j<n;j++){
            int pos=j+frozen.start;
            float edge=fminf(1.f,fminf(j,n-1-j)/FADE);
            for(int c=0;c<2;c++){
                int sum=0;
                for(int l=0;l<frozen.count;l++)
                    if(pos>=frozen.lo[l]&&pos<frozen.hi[l])sum+=frozen.pcm[2*(l*CAP+pos)+c];
                dst[2*j+c]=sample16(sum*gain*edge);
            }
        }
    }
    pinned=-1;exportState=EXPORT_IDLE;
    *pcm=dst;
    return dst?n:-2;
}
static void fade(Bank *b){
    b->transition=FADE;
    memcpy(b->tail,b->last,sizeof b->last);
}
static void begin(Bank *b){
    if(b->count>=AL_LAYERS||atomic_load(&pinned)==b-bank)return;
    b->recording=true;b->playing=b->count!=0;
    b->target=b->count?b->end-b->start:b->bars?(int)llround(240.*AL_RATE*b->bars/atomic_load(&tempo)):CAP;
    b->written=0;b->span=(!b->count&&!b->bars)?4096:b->count?b->length:b->target;
    memset(b->peak[b->count],0,sizeof b->peak[0]);
    if(!b->count && !bank[1-(b-bank)].recording)beatPos=0;
}
static void waveform(Bank *b){
    Display *m=&meter[b-bank];
    for(int k=0;k<AL_POINTS;k++){
        int pk=0;
        for(int l=0;l<b->count;l++)pk+=b->peak[l][k];
        atomic_store_explicit(&m->wave[k],pk,memory_order_relaxed);
    }
}
static void finish(Bank *b,bool another){
    b->recording=false;
    if(!b->count){
        if(b->written<AL_RATE/20){b->written=0;return;}
        b->end=b->length=b->written;b->start=b->pos=0;b->playing=true;
        // Condense a free take's running envelope into the display width.
        int *peaks=b->peak[0],used=1+(b->written-1)*AL_POINTS/b->span;
        for(int k=AL_POINTS-1;k>=0;k--)peaks[k]=peaks[k*used/AL_POINTS];
    }else if(b->written!=b->target){
        b->written=0;waveform(b);return;
    }
    b->lo[b->count]=b->start;b->hi[b->count]=b->end;
    b->count++;b->written=0;fade(b);waveform(b);
    if(another&&b->autoDub)begin(b);
}
static void transport(int i,int action,bool boundary){
    Bank *b=&bank[i];
    if(action==AL_CLICK){click=!click;return;}
    if(action==AL_AUTO){b->autoDub=!b->autoDub;return;}
    if(action==AL_UP||action==AL_DOWN){
        b->level+=action==AL_UP?1:-1;
        if(b->level<0)b->level=0;
        if(b->level>10)b->level=10;
        return;
    }
    if(action==AL_TIME){
        if(!b->recording&&!b->wait&&!b->count)b->bars=b->bars==8?0:b->bars?b->bars*2:1;
        return;
    }
    if(action==AL_CLEAR){
        fade(b);b->wait=b->count=b->length=b->written=b->pos=0;
        b->playing=b->recording=false;waveform(b);
        if(!i)bank[1].wait=0;
        return;
    }
    if(b->wait){b->wait=0;return;}
    if(action==AL_LINK){if(i&&!b->recording)b->link=!b->link;return;}
    if(action==AL_SOURCE){if(i&&!b->recording)b->source=(b->source+1)%3;return;}
    if(action==AL_UNDO){
        if(b->recording){b->recording=false;b->written=0;waveform(b);return;}
        if(b->count){fade(b);if(!--b->count){b->length=b->pos=0;b->playing=false;if(!i)bank[1].wait=0;}waveform(b);}
        return;
    }
    if(b->recording){
        finish(b,action==AL_REC&&!b->count);
        if(action==AL_PLAY){fade(b);b->playing=false;b->pos=b->start;}
        return;
    }
    if(action==AL_PLAY&&b->playing){fade(b);b->playing=false;b->pos=b->start;return;}
    if((action==AL_PLAY||action==AL_DUB)&&!b->count)return;
    if(action==AL_REC&&b->count)action=AL_DUB;
    if(action==AL_DUB&&b->count>=AL_LAYERS)return;
    if(i&&action!=AL_PLAY&&b->source&&!bank[0].count)return;
    if(i&&b->link&&!boundary&&bank[0].count){b->wait=action+1;return;}
    if(action==AL_PLAY){b->pos=b->start;b->playing=true;fade(b);return;}
    begin(b);
}
// The playback bus is read before capture. B can sample A but neither
// recorder ever sees its own output, tape playback or the monitor click.
static void run_bank(Bank *b,const float *input,float *bus){
    b->gain+=(b->level*.1f-b->gain)*.008f;
    if(b->playing&&b->pos==b->start&&!b->transition)fade(b);
    int pos=b->count?b->pos:b->written;
    for(int c=0;c<2;c++){
        float sum=0;
        if(b->playing)for(int l=0;l<b->count;l++)if(pos>=b->lo[l]&&pos<b->hi[l])sum+=b->pcm[2*(l*CAP+pos)+c];
        sum*=b->gain;
        if(b->transition)sum+=(b->tail[c]-sum)*(b->transition/(float)FADE);
        b->last[c]=bus[c]=sum;
    }
    if(b->transition)b->transition--;
    if(b->recording){
        int16_t *pair=b->pcm+2*(b->count*CAP+pos);
        pair[0]=sample16(input[0]);pair[1]=sample16(input[1]);
        int pk=abs(pair[0]);if(abs(pair[1])>pk)pk=abs(pair[1]);
        int *wave=b->peak[b->count];
        if(pos>=b->span){
            for(int k=0;k<AL_POINTS/2;k++)wave[k]=wave[k*2]>wave[k*2+1]?wave[k*2]:wave[k*2+1];
            memset(wave+AL_POINTS/2,0,sizeof b->peak[0]/2);b->span*=2;
        }
        int bin=pos*AL_POINTS/b->span;
        if(pk>wave[bin])wave[bin]=pk;
        b->written++;
    }
    if(b->playing&&++b->pos==b->end)b->pos=b->start;
    if(b->recording&&b->written==b->target)finish(b,true);
}
static atomic_bool stopAll;
void agent_stop_all(void){atomic_store(&stopAll,true);}
void agent_process(int16_t *io,int n){
    unsigned r=atomic_load_explicit(&rd,memory_order_relaxed),w=atomic_load_explicit(&wr,memory_order_acquire);
    for(;r!=w;r++){
        Action a=actions[r&31];int i=a.cmd/32;
        if(a.cmd%32==AL_CLICK+2)freeze_loop(i);
        else if(a.cmd%32==AL_CLICK+1){
            Bank *b=&bank[i];
            if(b->count&&!b->recording&&!b->wait&&a.end<=b->length){
                fade(b);b->start=a.start;b->end=a.end;
                if(!b->playing||b->pos<b->start||b->pos>=b->end)b->pos=b->start;
            }
        }else transport(i,a.cmd%32,false);
    }
    atomic_store_explicit(&rd,r,memory_order_release);
    if(atomic_exchange(&stopAll,false)){
        for(int i=0;i<2;i++){
            Bank *b=bank+i;
            b->wait=0;
            if(b->recording)finish(b,false);
            b->playing=false;b->pos=b->start;
        }
    }
    beatLen=AL_RATE*60/atomic_load(&tempo);
    for(int j=0;j<n;j++){
        Bank *b=&bank[1];
        if(b->wait&&bank[0].playing&&bank[0].pos==bank[0].start){
            int action=b->wait-1;b->wait=0;transport(1,action,true);
        }
        float live[2]={io[2*j],io[2*j+1]},a[2],other[2],src[2];
        run_bank(bank,live,a);
        for(int c=0;c<2;c++)src[c]=b->source==0?live[c]:b->source==1?a[c]:.5f*(live[c]+a[c]);
        run_bank(b,src,other);
        for(int c=0;c<2;c++)io[j*2+c]=sample16(live[c]+a[c]+other[c]);
        if(j<256)monitor[j]=click&&(bank[0].recording||b->recording)&&beatPos<480?
            (int16_t)(1350*sinf(.197f*beatPos)*(1-beatPos/480.f)):0;
        if(++beatPos>=beatLen)beatPos=0;
    }
    for(int i=0;i<2;i++){
        Bank *b=&bank[i];publish(i);
        if(b->recording){
            for(int k=0;k<AL_POINTS;k++){
                int pk=b->peak[b->count][k];
                for(int l=0;l<b->count;l++)pk+=b->peak[l][k];
                atomic_store_explicit(&meter[i].wave[k],pk,memory_order_relaxed);
            }
        }
    }
}
void agent_monitor(int16_t *io,int n){
    for(int j=0;j<n&&j<256;j++)if(monitor[j])for(int c=0;c<2;c++)io[2*j+c]=sample16(io[2*j+c]+monitor[j]);
}
