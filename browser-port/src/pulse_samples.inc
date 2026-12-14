// Keep attacks resident. The disk worker supplies overlapping source blocks;
// the mixer only claims ready blocks and never waits for I/O.
#include <stdio.h>
#include <sys/stat.h>
#include <dirent.h>
#include <stdlib.h>
#include <strings.h>
#include <pthread.h>
#include <unistd.h>
enum { CHUNK=16384, PAD=256, TAPS=32, RING=8, SAMPLES=(CHUNK+2*PAD)*2 };
struct UserHit {
    float *pcm;
    int count,rate,channels,bytes,format;
    long offset;
    char name[256],path[600];
};
static UserHit userHits[224];
static std::atomic<int> availableHits;
static int totalHits;
static unsigned wav16(const unsigned char *p){return p[0]+256u*p[1];}
static unsigned wav32(const unsigned char *p){return wav16(p)+(wav16(p+2)<<16);}
static float wav_value(const unsigned char *p,const UserHit &s){
    if(s.bytes==2)return (int16_t)wav16(p)/32768.f;
    if(s.bytes==3)return (int32_t)((wav16(p)<<8)|((unsigned)p[2]<<24))/2147483648.f;
    unsigned u=wav32(p);
    if(s.format==1)return (int32_t)u/2147483648.f;
    if((u&0x7fffffff)>=0x7f800000)return 0; // also under fast-math
    float x;memcpy(&x,&u,4);return fminf(1,fmaxf(-1,x));
}
static bool read_chunk(FILE *f,const UserHit &s,int block,float *dst){
    int base=block*CHUNK-PAD,first=base<0?0:base,end=base+CHUNK+2*PAD;
    if(end>s.count)end=s.count;
    int stride=s.bytes*s.channels;
    if(first>=end||fseek(f,s.offset+(long)first*stride,SEEK_SET))return false;
    memset(dst,0,SAMPLES*sizeof(float));
    unsigned char buf[8192];
    for(int j=first;j<end;){
        int n=end-j>1024?1024:end-j;
        if(fread(buf,stride,n,f)!=(size_t)n)return false;
        for(int i=0;i<n;i++,j++){
            const unsigned char *p=buf+i*stride;
            float fade=fminf(1.f,(s.count-1-j)*500.f/s.rate);
            dst[2*(j-base)]=wav_value(p,s)*fade;
            dst[2*(j-base)+1]=wav_value(p+stride-s.bytes,s)*fade;
        }
    }
    return true;
}
static void load_hit(FILE *f,UserHit &s){
    unsigned char b[40];
    if(fread(b,1,12,f)!=12||memcmp(b,"RIFF",4)||memcmp(b+8,"WAVE",4))return;
    for(int i=0;i<128&&fread(b,1,8,f)==8;i++){
        unsigned size=wav32(b+4);
        if(size>0x10000000)return;
        long next=ftell(f)+size+(size&1);
        if(!memcmp(b,"fmt ",4)){
            if(size<16||fread(b,1,size>=40?40:16,f)!=(size>=40?40:16))return;
            s.format=wav16(b);s.channels=wav16(b+2);s.rate=wav32(b+4);
            if(s.format==65534&&size>=40&&wav16(b+16)>=22)s.format=wav16(b+24);
            int bits=wav16(b+14);s.bytes=bits/8;
            if(s.format==1?(bits!=16&&bits!=24&&bits!=32):(s.format!=3||bits!=32))return;
            if(s.channels<1||s.channels>2||s.rate<8000||s.rate>96000||wav16(b+12)!=s.channels*s.bytes)return;
        }else if(!memcmp(b,"data",4)&&s.channels){
            int stride=s.channels*s.bytes,n=size/stride;
            s.offset=ftell(f);
            if(n<16||n>s.rate*120||size%stride||fseek(f,0,SEEK_END)||ftell(f)<s.offset+size)return;
            s.pcm=(float*)malloc(SAMPLES*sizeof(float));if(!s.pcm)return;
            s.count=n;
            if(!read_chunk(f,s,0,s.pcm))s.count=0;
            return;
        }
        if(fseek(f,next,SEEK_SET))return;
    }
}
// Positive keys identify ready chunks. Negative keys reserve a buffer.
struct StreamPage { std::atomic<int> key;float data[SAMPLES]; };
static StreamPage pages[8][RING];
static std::atomic<int> wanted[8];
static std::atomic<bool> reading;
static pthread_t reader;
static int page_key(int slot,int block){return ((slot+1)<<12)|block;}
static void *read_ahead(void *){
    while(reading.load()){
        bool filled=false;
        for(int k=0;k<8;k++){
            int key=wanted[k].load();if(!key)continue;
            int slot=(key>>12)-1,start=key&4095;
            const UserHit &s=userHits[slot];
            for(int j=start;j<start+RING&&j*CHUNK<s.count;j++){
                StreamPage &p=pages[k][j%RING];
                int old=p.key.load(),goal=page_key(slot,j);
                if(old<0||old==goal||!p.key.compare_exchange_strong(old,-1))continue;
                FILE *f=fopen(s.path,"rb");
                bool ok=f&&read_chunk(f,s,j,p.data);
                if(f)fclose(f);
                if(!ok)memset(p.data,0,sizeof p.data);
                p.key.store(goal);filled=true;break;
            }
        }
        if(!filled)usleep(4000);
    }
    return nullptr;
}
// Windowed sinc interpolation with rate-dependent anti-alias filtering.
static float kernels[40][128][TAPS];
static void prepare_filters(){
    for(int b=0;b<40;b++)for(int phase=0;phase<128;phase++){
        float cut=.96f*exp2f(-b/8.f),sum=0,*w=kernels[b][phase];
        for(int j=0;j<TAPS;j++){
            float x=j-15-phase/128.f;
            w[j]=(x==0?cut:sinf(M_PI*x*cut)/(M_PI*x))*(.5f+.5f*cosf(M_PI*x/16));
            sum+=w[j];
        }
        for(int j=0;j<TAPS;j++)w[j]/=sum;
    }
}
static int wav_entry(const struct dirent *d){
    const char *ext=strrchr(d->d_name,'.');
    return d->d_name[0]!='.'&&ext&&!strcasecmp(ext,".wav");
}
static int wav_order(const struct dirent **a,const struct dirent **b){
    int n=strcasecmp((*a)->d_name,(*b)->d_name);
    return n?n:strcmp((*a)->d_name,(*b)->d_name);
}
extern "C" void mi_samples(const char *dir){
    if(reading.exchange(false))pthread_join(reader,nullptr);
    for(int k=0;k<8;k++){
        wanted[k].store(0);
        for(auto &p:pages[k])p.key.store(0);
    }
    for(auto &voice:drum)voice={};
    prepare_filters();
    for(auto &h:userHits){free(h.pcm);h={};}
    availableHits=totalHits=0;
    char folder[320],path[600];snprintf(folder,sizeof folder,"%s/Pulse",dir);mkdir(folder,0755);
    struct dirent **entries=nullptr;
    int count=scandir(folder,&entries,wav_entry,wav_order);
    for(int i=0;i<count;i++){
        if(availableHits<192){
            UserHit &s=userHits[availableHits];
            snprintf(path,sizeof path,"%s/%s",folder,entries[i]->d_name);
            struct stat st;
            FILE *f=(!stat(path,&st)&&S_ISREG(st.st_mode))?fopen(path,"rb"):nullptr;
            if(f){load_hit(f,s);fclose(f);}
            if(s.count){
                strcpy(s.path,path);strcpy(s.name,entries[i]->d_name);
                availableHits++;
            }else{free(s.pcm);s={};}
        }
        free(entries[i]);
    }
    free(entries);totalHits=192; // Reserve the last 32 slots for missing file identities.
    {
        reading.store(true);
        if(pthread_create(&reader,nullptr,read_ahead,nullptr))reading.store(false);
    }
}
extern "C" int mi_sample_count(void){return availableHits;}
extern "C" int mi_has_sample(int slot){return slot>=0&&slot<availableHits;}
extern "C" const char *mi_sample_name(int slot){
    return slot>=0&&slot<totalHits?userHits[slot].name:"";
}
// Called only during pattern restore. Missing files keep their identities.
extern "C" int mi_restore_sample(const char *name){
    if(!*name)return -1;
    for(int i=0;i<totalHits;i++)if(!strcmp(name,userHits[i].name))return i;
    if(totalHits>=224||!*name||strlen(name)>255)return -1;
    strcpy(userHits[totalHits].name,name);
    return totalHits++;
}

// One background producer prepares the resident attack. The control thread
// publishes the immutable slot only after the file and attack are complete.
static UserHit staged;
extern "C" bool mi_prepare_hit(const char *path,const char *name){
    if(!reading.load()||availableHits.load()>=192||staged.pcm)return false;
    FILE *f=fopen(path,"rb");if(!f)return false;
    load_hit(f,staged);fclose(f);
    if(!staged.count){free(staged.pcm);staged={};return false;}
    snprintf(staged.name,sizeof staged.name,"%s",name);
    snprintf(staged.path,sizeof staged.path,"%s",path);
    return true;
}
extern "C" int mi_commit_hit(void){
    int slot=availableHits.load();
    if(!staged.count||slot>=192)return -1;
    userHits[slot]=staged;staged={};
    availableHits.store(slot+1);
    return slot;
}
#include "pw_import.inc"
