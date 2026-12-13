// Immutable during playback. Up to four seconds per slot, downmixed to mono.
#include <stdio.h>
#include <sys/stat.h>
struct UserHit {float pcm[192000];int count,rate;};
static UserHit userHits[8];
static unsigned wav16(const unsigned char *p){return p[0]+256u*p[1];}
static unsigned wav32(const unsigned char *p){return wav16(p)+(wav16(p+2)<<16);}
static void load_hit(FILE *f,UserHit &s){
    unsigned char b[16];
    if(fread(b,1,12,f)!=12||memcmp(b,"RIFF",4)||memcmp(b+8,"WAVE",4))return;
    unsigned channels=0,rate=0;
    for(int i=0;i<128&&fread(b,1,8,f)==8;i++){
        unsigned size=wav32(b+4);
        if(size>0x10000000)return;
        long next=ftell(f)+size+(size&1);
        if(!memcmp(b,"fmt ",4)){
            if(size<16||fread(b,1,16,f)!=16||wav16(b)!=1||wav16(b+14)!=16)return;
            channels=wav16(b+2);rate=wav32(b+4);
            if(channels<1||channels>2||rate<8000||rate>48000||wav16(b+12)!=channels*2)return;
        }else if(!memcmp(b,"data",4)&&channels){
            unsigned n=size/(channels*2);
            if(n<16||n>rate*4||size!=n*channels*2)return;
            int16_t raw[2048];
            for(unsigned j=0;j<n;){
                unsigned m=n-j>1024?1024:n-j;
                if(fread(raw,channels*2,m,f)!=m)return;
                for(unsigned k=0;k<m;k++,j++){
                    float a=channels==1?raw[k]:(raw[2*k]+raw[2*k+1])*.5f;
                    s.pcm[j]=a/32768.f*fminf(1.f,(n-1-j)/96.f);
                }
            }
            s.rate=rate;s.count=n;return;
        }
        if(fseek(f,next,SEEK_SET))return;
    }
}
extern "C" void mi_samples(const char *dir){
    char path[512];snprintf(path,sizeof path,"%s/Pulse",dir);mkdir(path,0755);
    for(int k=0;k<8;k++){
        userHits[k].count=0;
        snprintf(path,sizeof path,"%s/Pulse/%d.wav",dir,k+1);
        FILE *f=fopen(path,"rb");
        if(f){load_hit(f,userHits[k]);fclose(f);}
    }
}
extern "C" int mi_has_sample(int slot){return (unsigned)slot<8&&userHits[slot].count>0;}
