// Single mixer thread -> AAudio. The callback never enters firmware or takes a lock.
#pragma once
#include <stdatomic.h>
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
enum { AUDIO_CAP=4096, AUDIO_BATCH=128 };
typedef struct {
    int16_t pcm[2*AUDIO_CAP];
    atomic_uint read,write,gaps;
    atomic_bool stop;
    atomic_uint target;
    int16_t last[2];
    int fade;
    bool ready;
} AudioQueue;

static void queue_init(AudioQueue *q,int burst){
    atomic_init(&q->read,0); atomic_init(&q->write,0);
    atomic_init(&q->stop,false); atomic_init(&q->gaps,0);
    atomic_init(&q->target,burst<128?256:burst>1024?2048:2*burst);
    q->ready=false; q->fade=0;
    q->last[0]=q->last[1]=0;
}
static bool queue_fill(AudioQueue *q,void (*render)(int16_t*,int)){
    unsigned w=atomic_load_explicit(&q->write,memory_order_relaxed);
    if(w-atomic_load_explicit(&q->read,memory_order_acquire)>=q->target)return false;
    render(q->pcm+2*(w%AUDIO_CAP),AUDIO_BATCH);
    atomic_store_explicit(&q->write,w+AUDIO_BATCH,memory_order_release);
    return true;
}
static void queue_read(AudioQueue *q,int16_t *dst,int frames){
    unsigned r=atomic_load_explicit(&q->read,memory_order_relaxed);
    unsigned have=atomic_load_explicit(&q->write,memory_order_acquire)-r;
    if(!q->ready && have>=q->target){q->ready=true;q->fade=0;}
    for(int i=0;i<frames;i++){
        if(q->ready && !have){q->ready=false;atomic_fetch_add(&q->gaps,1);
            unsigned target=atomic_load(&q->target);
            #ifdef _WIN32
            if(target<2048)atomic_store(&q->target,target+256);
#else
            if(target<1024)atomic_store(&q->target,target+AUDIO_BATCH);
#endif
        }
        if(q->ready){
            if(q->fade<64)q->fade++;
            for(int c=0;c<2;c++)q->last[c]=q->pcm[2*(r%AUDIO_CAP)+c];
            r++;have--;
        }else if(q->fade>0)q->fade--;
        for(int c=0;c<2;c++)*dst++=q->last[c]*q->fade/64;
    }
    atomic_store_explicit(&q->read,r,memory_order_release);
}
