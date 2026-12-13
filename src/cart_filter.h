#pragma once
#include <math.h>
#include <stdint.h>
// 44.1 -> 32 kHz has 320 distinct fractional positions. Low-pass before
// decimation so upper harmonics cannot fold back into the audible band.
enum { CART_TAPS=64, CART_PHASES=320 };
static float cartFilter[CART_PHASES][CART_TAPS];
static void cart_filter_init(void){
    const double cut=2.*14300./44100.;
    for(int row=0;row<CART_PHASES;row++){
        double sum=0;
        for(int j=0;j<CART_TAPS;j++){
            double x=j-CART_TAPS/2+1-row/(double)CART_PHASES;
            double a=M_PI*x/(CART_TAPS/2);
            double window=.42+.50*cos(a)+.08*cos(2*a);
            double value=window*(x==0?cut:sin(M_PI*cut*x)/(M_PI*x));
            cartFilter[row][j]=value;sum+=value;
        }
        for(int j=0;j<CART_TAPS;j++)cartFilter[row][j]/=sum;
    }
}
static inline void cart_filter_frame(const int16_t *src,int phase,int16_t *dst){
    const float *w=cartFilter[phase/100];
    float l=0,r=0;
    for(int j=0;j<CART_TAPS;j++){l+=src[2*j]*w[j];r+=src[2*j+1]*w[j];}
    dst[0]=(int16_t)clampf(l,-32768,32767);
    dst[1]=(int16_t)clampf(r,-32768,32767);
}
