#include "audio_queue.h"
#include "cart_api.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <time.h>
static int value;
static void source(int16_t *out,int frames){
    for(int i=0;i<frames;i++,value++)out[2*i]=out[2*i+1]=1000+value%8000;
}
int main(void){
    AudioQueue q={0}; int16_t buf[1024];queue_init(&q,128);
    unsigned pos=0;
    for(int i=0;i<5000;i++){
        while(queue_fill(&q,source)){}
        int n=1+(i*137)%313;
        queue_read(&q,buf,n);
        for(int j=0;j<n;j++,pos++)if(pos>=64)assert(buf[2*j]==1000+pos%8000 && buf[2*j+1]==buf[2*j]);
    }
    assert(!atomic_load(&q.gaps));
    queue_read(&q,buf,512);queue_read(&q,buf,512);
    assert(atomic_load(&q.gaps)==1 && !buf[1023]);
    while(queue_fill(&q,source)){}
    queue_read(&q,buf,128);assert(buf[0]<150 && buf[254]>=1000);
    puts("Queue order, wrap, variable reads, fade and recovery passed");
    cart_boot(NULL);cart_master(760);
    int peak=0,clips=0;
    for(int i=0;i<1250;i++){
        if(i%100==0)cart_keys((i/100)%2?0x10811:0);
        cart_render(buf,176);
        for(int j=0;j<352;j++){int a=abs(buf[j]);if(a>peak)peak=a;if(a>=32767)clips++;}
        usleep(4000);
    }
    printf("OberVave peak %d, clipped samples %d\n",peak,clips);
    assert(peak>100);
}
