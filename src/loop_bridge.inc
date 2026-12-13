// Sloped transport bridge over the effect rack. Drawing, touch and ray
// selection share one pixel layout in the plane of the front panel.
#include "loop_send.inc"
#define LOOP_W 1024
#define LOOP_H 416
static struct {
    unsigned tex;float refresh,confirm[2],last[2];
    int touch[2],flash;
    float flashT;
} bridge={.touch={-1,-1},.last={-1,-1}};
static V3 loop_center(void){return vadd(PB.pos,qrot(PB.yq,v3(-.04f,.985f,-.188f)));}
static Q4 loop_rot(void){return qmul(PB.yq,qaxis(v3(1,0,0),-.49f));}
static V3 loop_at(V3 l){return vadd(loop_center(),qrot(loop_rot(),l));}
static V3 loop_local(V3 p){return qrot(qconj(loop_rot()),vsub(p,loop_center()));}
static struct {int hand,bank,edge,start,end,frames;bool held[2],ray;} edit={.hand=-1};
static bool trim_input(int h){
	const HandIn *H=W.hands+h;
	bool down=H->valid&&(H->trigger>.48f||H->squeeze>.50f);
	bool fresh=down&&!edit.held[h];edit.held[h]=down;
	if(edit.hand>=0&&edit.hand!=h)return false;
	if(!down){
		if(edit.hand!=h)return false;
		if(H->valid)agent_trim(edit.bank,edit.start,edit.end);
		edit.hand=-1;bridge.refresh=0;return true;
	}
	if(!fresh&&edit.hand!=h)return false;
	V3 l=loop_local(finger(H));
	bool ray=edit.hand>=0?edit.ray:fabsf(l.z)>.094f;
	if(ray){
		V3 o=loop_local(H->aimPos),d=qrot(qconj(loop_rot()),qrot(H->aimRot,v3(0,0,-1)));
		if(d.z>-.07f||o.z<0||-o.z/d.z>LASER_MAX)return edit.hand==h;
		l=vadd(o,vmul(d,-o.z/d.z));
	}
	float x=512+l.x*1100,y=208-l.y*1100;
	if(edit.hand<0){
		int i=y>246;
		if(fabsf(y-122-168*i)>41||x<192||x>883)return false;
		LoopView v;agent_view(i,&v);
		if(!v.layers||!v.frames||(v.state!=AL_PLAYING&&v.state!=AL_STOPPED))return false;
		float a=fabsf(x-217-640.f*v.start/v.frames),b=fabsf(x-217-640.f*v.end/v.frames);
		if(fminf(a,b)>42)return false;
		edit.hand=h;edit.bank=i;edit.edge=b<a;edit.frames=v.frames;
		edit.start=v.start;edit.end=v.end;edit.ray=ray;
		hand_keys_up(h);
	}
	int frame=lroundf(clampf((x-217)/640,0,1)*edit.frames);
	if(edit.edge)edit.end=(int)clampf(frame,edit.start+AL_RATE/20,edit.frames);
	else edit.start=(int)clampf(frame,0,edit.end-AL_RATE/20);
	bridge.refresh=0;
	return true;
}
static int loop_pick(V3 p){
    float x=512+p.x*1100,y=208-p.y*1100;
    if(x<12||x>=1012||y<8||y>=408)return -1;
    if(y<72){
        if(x>=316&&x<380)return 64;
        if(x>=488&&x<552)return 65;
        if(x>=560&&x<674)return AL_CLICK;
        if(x>=680&&x<839)return 32+AL_SOURCE;
        if(x>=844)return 32+AL_LINK;
    }
    int b=y>=244;
    if(x>=885&&y>=105+b*168&&y<164+b*168)return 66+b;
    float yy=y-170-b*168;
    if(yy<0||yy>64)return -1;
    int k=(int)((x-12)/111);
    return k<AL_COUNT?32*b+k:-1;
}
static void loop_press(int id,Haptic *hp){
    int i=id/32,k=id%32;
    if(id<0||id>67)return;
    if(id>=66){
        if(edit.hand>=0)send_message("RELEASE TRIM FIRST");
        else transfer_clip(id-66,false,false,true);
    }else if(id>=64){
        dial_turn(SET_TEMPO,id==64?-1:1,hp);agent_bpm(W.set[SET_TEMPO]);
    }else{
        if(W.clock-bridge.last[i]<.145)return;
        bridge.last[i]=W.clock;
        if(k==AL_CLEAR&&bridge.confirm[i]<=0)bridge.confirm[i]=2;
        else{bridge.confirm[i]=0;agent_cmd(i,k);}
    }
    bridge.flash=id;bridge.flashT=.16f;bridge.refresh=0;
    buzz(hp,.36f,.02f);
}
static void loop_touch(int h,V3 tip,Haptic *hp){
    V3 l=loop_local(tip),old=loop_local(PB.prevTip[h]);
    float r=W.empty[h]?.01f:TIP_R;
    int id=loop_pick(l);
    if(l.z>r+.014f||l.z<-.075f||id<0){bridge.touch[h]=-1;return;}
    if(l.z<=r+.006f&&old.z>r+.006f&&bridge.touch[h]<0&&vlen(vsub(l,old))<.35f){
        bridge.touch[h]=id;loop_press(id,hp);
    }
}
static void loop_pad(Canvas *c,int x,int y,int w,const char *text,int id,bool active,uint32_t tint){
    bool lit=bridge.flashT>0&&bridge.flash==id;
    for(int h=0;h<2;h++)if(W.hands[h].valid&&W.laserKind[h]==LZ_PEDAL&&W.laserIdx[h]==300+id)lit=true;
    cv_rect(c,x,y+4,w,58,rgb(0x0c1114));
    cv_rect(c,x,y,w,57,rgb(active?tint:0x354048));
    cv_rect(c,x,y,w,3,rgba(0xffffff,56));
    if(lit)cv_frame(c,x,y,w,57,rgb(0xffedb8));
    int scale=cv_text_w(text,2)<=w-4?2:1;
    cv_text(c,text,x+w/2,y+(scale==2?13:20),scale,rgb(active?0x151b1c:0xf3eee0),1);
}
static void loop_face(float dt){
    poll_loop_send(dt);
    for(int i=0;i<2;i++)bridge.confirm[i]-=dt;
    bridge.flashT-=dt;
    agent_bpm(W.set[SET_TEMPO]);
    bridge.refresh-=dt;if(bridge.refresh>0)return;
    bridge.refresh=.085f;
    static uint32_t px[LOOP_W*LOOP_H];
    Canvas c={px,LOOP_W,LOOP_H};
    cv_clear(&c,rgb(0x1c2429));
    LoopView v[2];agent_view(0,v);agent_view(1,v+1);
    cv_text(&c,"AGENT LOOPER",18,9,3,rgb(0xe5deca),0);
    cv_text(&c,sendLoop.timer>0?sendLoop.notice:"DUAL BANK    /    STEREO    /    4-4",20,53,1,rgb(0x95aaad),0);
    char msg[64];
    snprintf(msg,sizeof msg,"%d",W.set[SET_TEMPO]);
    cv_text(&c,msg,432,6,3,rgb(0xf4e4c8),1);
    cv_text(&c,"BPM",432,52,1,rgb(0xc9d6d0),1);
    loop_pad(&c,316,10,64,"-",64,false,0);
    loop_pad(&c,488,10,64,"+",65,false,0);
    loop_pad(&c,560,10,114,"CLICK",AL_CLICK,v[0].click,0xfec675);
    const char *src[]={"B LIVE","B FROM A","B LIVE+A"};
    loop_pad(&c,680,10,158,src[v[1].source],32+AL_SOURCE,v[1].source,0xebbc76);
    loop_pad(&c,844,10,168,v[1].link?"ON A LOOP":"START NOW",32+AL_LINK,v[1].link,0xebbc76);
    for(int i=0;i<2;i++){
        LoopView *b=&v[i];
        uint32_t tint=i?0xe9b47b:0x7ed2bb;
        int y=82+i*168;
        cv_rect(&c,12,y,1000,82,rgb(0x0c151a));
        cv_rect(&c,12,y,8,82,rgb(tint));
        cv_text(&c,i?"B":"A",55,y+4,5,rgb(tint),1);
        const char *state[]={"EMPTY","REC","PLAY","DUB","STOP","ARMED"};
        bool rec=b->state==AL_RECORDING||b->state==AL_DUBBING;
        cv_text(&c,state[b->state],96,y+12,2,rgb(rec?0xff856b:tint),0);
        snprintf(msg,sizeof msg,"%d / 8",b->layers);cv_text(&c,msg,96,y+46,2,rgb(0xcad4ce),0);
        int max=800;
        for(int j=0;j<AL_POINTS;j++)if(b->wave[j]>max)max=b->wave[j];
        cv_rect(&c,217,y+40,640,1,rgb(0x355155));
        for(int j=0;j<AL_POINTS;j++){
            int h=32*b->wave[j]/max;
            if(h)cv_rect(&c,217+5*j,y+40-h,4,2*h,rgb(tint));
        }
        if(b->frames>0)cv_rect(&c,217+640*b->pos/b->frames,y+4,3,74,rgb(rec?0xff7654:0xfaf3d7));
        bool editing=edit.hand>=0&&edit.bank==i;
        int start=editing?edit.start:b->start,end=editing?edit.end:b->end;
        if(b->layers&&b->frames){
            int a=217+640*start/b->frames,z=217+640*end/b->frames;
            cv_rect(&c,217,y, a-217,82,rgba(0x030508,193));
            cv_rect(&c,z,y,857-z,82,rgba(0x030508,193));
            for(int j=0;j<2;j++){
                int xx=j?z:a,yy=y+(j?43:2);
                uint32_t color=rgb(editing&&edit.edge==j?0xffffff:tint);
                cv_rect(&c,xx-2,y,4,82,color);
                cv_rect(&c,xx-17,yy,34,37,color);
                cv_text(&c,j?"E":"S",xx,yy+3,2,rgb(0x151b1c),1);
            }
        }
        snprintf(msg,sizeof msg,"%.2fs  %d%%",(end-start)/(double)AL_RATE,10*b->level);
        cv_text(&c,msg,947,y+2,1,rgb(0xe4e9e4),1);
        snprintf(msg,sizeof msg,"PULSE %d",selected_pulse_track()+1);
        loop_pad(&c,885,y+23,127,msg,66+i,b->layers&&!rec&&b->state!=AL_WAIT,tint);
        char bars[12]="FREE";
        if(b->bars)snprintf(bars,sizeof bars,"%d BAR",b->bars);
        const char *labels[]={b->state==AL_RECORDING?"END":"REC",b->state==AL_DUBBING?"END":"DUB",
            b->state==AL_PLAYING||rec?"STOP":b->state==AL_WAIT?"CANCEL":"PLAY","UNDO","AUTO",bars,"VOL -","VOL +",
            bridge.confirm[i]>0?"SURE?":"CLEAR"};
        for(int k=0;k<AL_COUNT;k++){
            bool on=(k==AL_REC&&b->state==AL_RECORDING)||(k==AL_DUB&&b->state==AL_DUBBING)||
                (k==AL_PLAY&&b->state==AL_PLAYING)||(k==AL_AUTO&&b->autoDub)||(k==AL_TIME&&b->bars)||(k==AL_CLEAR&&bridge.confirm[i]>0);
            loop_pad(&c,14+k*111,y+88,107,labels[k],32*i+k,on,k<2||k==AL_CLEAR?0xf57d63:tint);
        }
    }
    if(!bridge.tex)bridge.tex=gfx_tex_create(LOOP_W,LOOP_H,px,false);
    else gfx_tex_update(bridge.tex,LOOP_W,LOOP_H,px);
}
static void draw_looper(void){
    Q4 q=loop_rot();
    boxq(loop_at(v3(0,0,-.034f)),q,v3(.955f,.401f,.061f),hexcol(0x252b30,1),0);
    for(int j=-1;j<=1;j+=2){
        boxq(loop_at(v3(j*.483f,0,-.029f)),q,v3(.019f,.411f,.068f),hexcol(0x77503b,1),0);
        V3 foot=vadd(PB.pos,qrot(PB.yq,v3(-.04f+j*.415f,.51f,-.15f)));
        draw_beam(foot,loop_at(v3(j*.415f,.05f,-.058f)),hexcol(0x434344,1),.029f,0);
    }
    if(bridge.tex)gfx_draw(MESH_QUAD,mtrs(loop_center(),q,v3(LOOP_W/1100.f,LOOP_H/1100.f,1)),col(1,1,1,1),bridge.tex,NULL,.65f);
}
