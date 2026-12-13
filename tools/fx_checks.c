// Build with src/fx.c and -lm. Run with the same math flags as the app.
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include "fx.h"

int main(void) {
    const int slots[FX_SLOTS]={0,1,2,3,4,5,-1};
    int16_t io[512];
    fx_init(32000);
    fx_order(slots);
    for(int mode=0;mode<3;mode++){
        fx_on(FX_NEBULA,mode!=0);
        if(mode==2)for(int k=0;k<4;k++)fx_set(FX_NEBULA,k,1);
        for(int i=0;i<15000;i++){
            for(int j=0;j<512;j++)io[j]=0;
            fx_process(io,256);
            for(int j=0;j<512;j++)assert(io[j]==0);
        }
    }
    puts("360 seconds silent input passed, including bypass and maximum decay");
    int peak=0;
    for(int i=0;i<15000;i++){
        if(i%211==0)fx_set(FX_NEBULA,2,(i/211)%2);
        for(int j=0;j<256;j++){
            float s=i<12500?2800*sinf(.0432f*(i*256+j)):0;
            io[2*j]=io[2*j+1]=(int16_t)s;
        }
        fx_process(io,256);
        for(int j=0;j<512;j++){
            int a=abs(io[j]);if(a>peak)peak=a;
            if(i>=14750)assert(a<=1);
        }
    }
    printf("Driven reverb peak %d, tail cleared\n",peak);
    assert(peak>200&&peak<12000);
}
