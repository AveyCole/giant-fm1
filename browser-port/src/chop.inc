// Edits reorder immutable source ranges. Preview and export share the splice envelope.
enum { CUT_MAX=128, CUT_MIN=640, CUT_FADE=96 };
typedef struct { int a,b; } CutRange;
typedef struct { CutRange part[CUT_MAX]; int count,selected; } CutList;
static struct {
    int16_t *pcm;
    int frames,bank,depth,hand,drop,button,grabOffset;
    bool dirty;
    V3 lift;
    CutList list,history[32];
    unsigned texture,keys;
    char status[128];
} boardCut={.hand=-1,.drop=-1,.button=-1};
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
// All coordinates are integer stereo frames on the edited timeline.
static int cut_length(CutRange r){return r.b-r.a;}
static int cut_start(const CutList *l,int i){
    int t=0;
    for(int j=0;j<i;j++)t+=cut_length(l->part[j]);
    return t;
}
static int cut_frame(float x){
    return (int)llround(((double)x+.56)/1.12*boardCut.frames);
}
static float cut_x(int frame){
    return boardCut.frames?(float)(1.12*frame/boardCut.frames-.56):0;
}
static int cut_index(float x){
    int t=cut_frame(x);
    for(int i=0;i<boardCut.list.count;i++){
        t-=cut_length(boardCut.list.part[i]);
        if(t<0)return i;
    }
    return boardCut.list.count-1;
}
static int cut_target(float x){
    int t=cut_frame(x)-boardCut.grabOffset;
    int last=boardCut.frames-cut_length(boardCut.list.part[boardCut.list.selected]);
    return t<0?0:t>last?last:t;
}
static int16_t cut_value(const int16_t *data,const CutList *l,int i,int p,int c){
    CutRange r=l->part[i];
    // A cut without a reorder is sample-continuous. Fade only actual jumps.
    int left=i&&l->part[i-1].b==r.a?CUT_FADE:p-r.a;
    int right=i+1<l->count&&l->part[i+1].a==r.b?CUT_FADE:r.b-1-p;
    int edge=left<right?left:right;
    return edge>=CUT_FADE?data[2*p+c]:data[2*p+c]*edge/CUT_FADE;
}
#include "wall_pcm.inc"
enum { WALL_N=sizeof wallLoop/4 };
static CutList wallList={.count=1,.part={{0,WALL_N}}};
static void wall_listen(int i){
 while(atomic_flag_test_and_set(&cutLock)){}
 audition.list=(CutList){.count=1,.part={wallList.part[i]}};
 audition.pcm=wallLoop;audition.index=0;audition.pos=wallList.part[i].a;
 audition.repeat=false;audition.gain=1;cutStop=false;audition.head=-1;
 atomic_flag_clear(&cutLock);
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
            if(on)audition.last[c]=cut_value(audition.pcm,&audition.list,audition.index,audition.pos,c)*.72f;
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
    atomic_store(&audition.head,audition.list.count&&audition.pcm!=wallLoop?audition.pos:-1);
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
    audition.repeat=whole;audition.gain=1;cutStop=false;audition.head=audition.pos;
    atomic_flag_clear(&cutLock);
}
static void cut_remember(void){
    if(boardCut.depth==32){
        memmove(boardCut.history,boardCut.history+1,31*sizeof(CutList));boardCut.depth--;
    }
    boardCut.history[boardCut.depth++]=boardCut.list;
    boardCut.dirty=true;cutStop=true;audition.head=-1;
}
static void cut_reset(void){
    boardCut.list=(CutList){.count=1,.part={{0,boardCut.frames}}};
    boardCut.dirty=true;boardCut.hand=-1;
}
static bool range_split(CutList *l,int i,int frame){
    if(i<0||i>=l->count||l->count==CUT_MAX)return false;
    CutRange r=l->part[i];
    int p=r.a+frame-cut_start(l,i);
    if(p-r.a<CUT_MIN||r.b-p<CUT_MIN)return false;
    if(l==&boardCut.list)cut_remember();
    memmove(l->part+i+2,l->part+i+1,(l->count-i-1)*sizeof r);
    l->part[i].b=p;l->part[i+1]=(CutRange){p,r.b};
    l->count++;l->selected=i+1;
    return true;
}
// Remove the selected range, then insert at its exact final start time.
static bool range_move(CutList *l,int to){
    int from=l->selected;
    if(to<0||from<0||from>=l->count)return false;
    CutRange held=l->part[from];
    if(to>(l==&wallList?WALL_N:boardCut.frames)-cut_length(held))return false;
    if(to==cut_start(l,from))return true;
    CutList next={0};int at=0;bool placed=false;
    for(int i=0;i<l->count;i++){
        if(i==from)continue;
        CutRange r=l->part[i];int end=at+cut_length(r);
        if(!placed&&to<=end){
            int split=r.a+to-at;
            if(split>r.a&&split<r.b&&l->count==CUT_MAX)return false;
            if(split>r.a)next.part[next.count++]=(CutRange){r.a,split};
            next.selected=next.count;next.part[next.count++]=held;
            placed=true;r.a=split;
        }
        if(r.a<r.b)next.part[next.count++]=r;
        at=end;
    }
    if(!placed)return false;
    if(l==&boardCut.list)cut_remember();*l=next;
    return true;
}
static int cut_bounce(const int16_t *src,CutList l,int16_t **dst){
    int n=0;
    for(int i=0;i<l.count;i++)n+=l.part[i].b-l.part[i].a;
    *dst=malloc(n*2*sizeof(int16_t));if(!*dst)return -2;
    int k=0;
    for(int i=0;i<l.count;i++){
        CutRange r=l.part[i];
        for(int p=r.a;p<r.b;p++)for(int c=0;c<2;c++)(*dst)[k++]=cut_value(src,&l,i,p,c);
    }
    return n;
}

static bool cut_move(int to){return range_move(&boardCut.list,to);}
static bool cut_split(int i,int frame){return range_split(&boardCut.list,i,frame);}
