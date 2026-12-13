// Edits reorder immutable source ranges. Preview and export share the splice envelope.
enum { CUT_MAX=16, CUT_MIN=640, CUT_FADE=96 };
typedef struct { int a,b; } CutRange;
typedef struct { CutRange part[CUT_MAX]; int count,selected; } CutList;
static struct {
    int16_t *pcm;
    int frames,bank,depth,hand,drop,button;
    bool knife,dirty;
    V3 lift;
    CutList list,history[32];
    unsigned texture,keys;
    char status[128];
} boardCut={.hand=-1,.drop=-1,.button=-1,.knife=true};
static struct {
    CutList list;
    const int16_t *pcm;
    int index,pos;
    bool repeat;
    float gain,last[2];
    atomic_int head;
} audition={.head=-1};
static atomic_flag cutLock=ATOMIC_FLAG_INIT;
static atomic_bool cutStop;
static int16_t cut_value(const int16_t *data,CutRange r,int p,int c){
    int edge=p-r.a<r.b-1-p?p-r.a:r.b-1-p;
    return edge>=CUT_FADE?data[2*p+c]:data[2*p+c]*edge/CUT_FADE;
}
static void cut_audio(int16_t *out,int frames){
    if(atomic_flag_test_and_set(&cutLock))return;
    if(atomic_exchange(&cutStop,false))audition.list.count=0;
    for(int i=0;i<frames;i++){
        if(!audition.list.count&&!audition.gain)break;
        bool on=audition.list.count!=0;
        CutRange r=audition.list.part[audition.index];
        audition.gain=clampf(audition.gain+(on?.01f:-.01f),0,1);
        for(int c=0;c<2;c++){
            if(on)audition.last[c]=cut_value(audition.pcm,r,audition.pos,c)*.72f;
            int j=i*2+c;
            out[j]=clampf(out[j]+audition.last[c]*audition.gain,-32768,32767);
        }
        if(on&&++audition.pos>=r.b){
            if(++audition.index>=audition.list.count){
                audition.index=0;
                if(!audition.repeat)audition.list.count=0;
            }
            audition.pos=audition.list.part[audition.index].a;
        }
    }
    atomic_store(&audition.head,audition.list.count?audition.pos:-1);
    atomic_flag_clear(&cutLock);
}
static CutList cut_selection(bool whole){
    CutList l=boardCut.list;
    if(!whole&&l.count){l.part[0]=l.part[l.selected];l.selected=0;l.count=1;}
    return l;
}
static void cut_listen(bool whole){
    if(!boardCut.list.count)return;
    while(atomic_flag_test_and_set(&cutLock)){}
    audition.list=cut_selection(whole);audition.pcm=boardCut.pcm;
    audition.index=0;audition.pos=audition.list.part[0].a;
    audition.repeat=whole;audition.gain=0;cutStop=false;
    atomic_flag_clear(&cutLock);
}
static void cut_remember(void){
    if(boardCut.depth==32){
        memmove(boardCut.history,boardCut.history+1,31*sizeof(CutList));boardCut.depth--;
    }
    boardCut.history[boardCut.depth++]=boardCut.list;
    boardCut.dirty=true;cutStop=true;
}
static void cut_reset(void){
    boardCut.list=(CutList){.count=1,.part={{0,boardCut.frames}}};
    boardCut.dirty=true;boardCut.knife=true;boardCut.hand=-1;
}
static bool cut_split(int i,float fraction){
    CutList *l=&boardCut.list;
    if(i<0||i>=l->count||l->count==CUT_MAX)return false;
    CutRange r=l->part[i];
    int p=r.a+lroundf(fraction*(r.b-r.a));
    if(p-r.a<CUT_MIN||r.b-p<CUT_MIN)return false;
    cut_remember();
    memmove(l->part+i+2,l->part+i+1,(l->count-i-1)*sizeof r);
    l->part[i].b=p;l->part[i+1]=(CutRange){p,r.b};
    l->count++;l->selected=i+1;
    return true;
}
static void cut_move(int to){
    CutList *l=&boardCut.list;int from=l->selected;
    if(to<0||to>=l->count||to==from)return;
    cut_remember();
    CutRange r=l->part[from];
    int dir=to>from?1:-1;
    for(int i=from;i!=to;i+=dir)l->part[i]=l->part[i+dir];
    l->part[to]=r;l->selected=to;
}
static int cut_bounce(const int16_t *src,CutList l,int16_t **dst){
    int n=0;
    for(int i=0;i<l.count;i++)n+=l.part[i].b-l.part[i].a;
    *dst=malloc(n*2*sizeof(int16_t));if(!*dst)return -2;
    int k=0;
    for(int i=0;i<l.count;i++){
        CutRange r=l.part[i];
        for(int p=r.a;p<r.b;p++)for(int c=0;c<2;c++)(*dst)[k++]=cut_value(src,r,p,c);
    }
    return n;
}
