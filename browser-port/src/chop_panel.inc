// All hit tests and drawing use the same local tabletop coordinates.
// A captive tape cutter returns to its cradle on release or tracking loss.
enum { CUT_TOOL=11,WALL_TILE=12 };
static const V3 toolHome={.504f,1.052f,-.238f};
static V3 toolPoint;
static bool toolLatched,wallTouch,wallFired;
static V3 wallStart,wallCarry;
static int wallOffset;
static bool wall_near(V3 v){
 return room_get_env()==ENV_STUDIO&&fabsf(v.z-3.949f)<.154f&&fabsf(v.x-.64f)<1.58f&&fabsf(v.y-1.76f)<.49f;
}
static int wall_frame(float x){return (int)clampf((2.22f-x)*WALL_N/3.16f,0,WALL_N-1);}
static int wall_index(int frame){
 int i=0;
 while(i+1<wallList.count&&frame>=cut_length(wallList.part[i]))frame-=cut_length(wallList.part[i++]);
 return i;
}
#include "wall_peaks.inc"
static void wall_draw(void){
 if(room_get_env()!=ENV_STUDIO)return;
 int i=0,start=0;
 bool carry=boardCut.hand>=0&&boardCut.button==WALL_TILE;
 for(int j=0;j<256;j++){
  int frame=(2*j+1)*WALL_N/512;
  while(i+1<wallList.count&&frame>=start+cut_length(wallList.part[i])){
   start+=cut_length(wallList.part[i++]);
   boxq(v3(2.22f-start*3.16f/WALL_N,1.76f,3.925f),qident(),v3(.006f,.98f,.006f),hexcol(0xffcb80,1),.7f);
  }
  int bin=(wallList.part[i].a+frame-start)*256/WALL_N;
  float a=.006f+.94f*wallPeak[bin]/32768.f;
  boxq(v3(.64f+(127.5f-j)*3.16f/256,1.76f,3.949f),qident(),v3(.009f,a,.032f),hexcol(carry&&i==wallList.selected?0x513929:j%12?0xd49864:0xffdda1,1),.1f);
 }
 if(carry){
  CutRange r=wallList.part[wallList.selected];
  Q4 q=qaxis(v3(0,1,0),W.rigYaw);
  boxq(wallCarry,q,v3(.126f,.064f,.012f),hexcol(0x67472a,1),.3f);
  for(int k=0;k<24;k++){
   int j=(r.a+cut_length(r)*k/24)*256/WALL_N;
   boxq(vadd(wallCarry,qrot(q,v3((k-11.5f)*.005f,0,.008f))),q,v3(.003f,.002f+.055f*wallPeak[j]/32768.f,.002f),hexcol(0xffcb80,1),.8f);
  }
 }
}
static bool cut_tool_held(void){return boardCut.hand>=0&&boardCut.button==CUT_TOOL;}
static bool tool_near(V3 p){
    return fabsf(p.x-toolHome.x)<.087f&&fabsf(p.y-toolHome.y)<.073f&&fabsf(p.z-toolHome.z)<.107f;
}
static bool tool_over(V3 p){
    return fabsf(p.x)<.56f&&fabsf(p.z)<.153f;
}
static void tool_update(V3 p,Haptic *hp){
    V3 edge=in_w(IN_CUT,p);edge.y-=.064f;
    if(cut_tool_held()&&wall_near(edge)){
        if(!wallTouch){wallStart=edge;wallTouch=true;}
        if(!wallFired&&hypotf(edge.x-wallStart.x,edge.y-wallStart.y)>.085f){
            int frame=wall_frame(wallStart.x);
            if(range_split(&wallList,wall_index(frame),frame)){
                wall_listen(wallList.selected);buzz(hp,.5f,.035f);
            }
            wallFired=true;
        }
    }else wallTouch=wallFired=false;
    toolPoint=p;
    // The wheel contacts the tile 112 mm below the grip. One cut per press.
    if(!tool_over(p)||p.y>1.09f)toolLatched=false;
    if(!cut_tool_held()||sendLoop.state!=SEND_IDLE||!tool_over(p)||!boardCut.list.count)return;
    toolPoint.y=fmaxf(1.051f,p.y);
    if(p.y>1.056f||toolLatched)return;
    toolLatched=true;
    int i=cut_index(p.x);
    if(cut_split(i,cut_frame(p.x))){
        cut_listen(false);buzz(hp,.65f,.037f);
    }else send_message(boardCut.list.count==CUT_MAX?"128 SLICE LIMIT":"CUT FURTHER FROM EDGE");
}
static void draw_cutter(void){
    Q4 q=IN.q[IN_CUT],side=qmul(q,qaxis(v3(0,0,1),M_PI/2));
    bool held=cut_tool_held();
    V3 p=held?toolPoint:toolHome;
    #define CT(x,y,z) in_w(IN_CUT,vadd(p,v3(x,y,z)))
    #define TOOLBOX(x,y,z,w,h,d,color) boxq(CT(x,y,z),q,v3(w,h,d),hexcol(color,1),.18f)
    boxq(in_w(IN_CUT,v3(toolHome.x,.923f,toolHome.z)),q,v3(.142f,.012f,.175f),hexcol(0x11191b,1),.12f);
    for(int s=-1;s<=1;s+=2){
        boxq(in_w(IN_CUT,v3(toolHome.x+s*.034f,.941f,toolHome.z)),q,v3(.012f,.034f,.152f),hexcol(0xc38745,1),.28f);
        boxq(in_w(IN_CUT,v3(toolHome.x+s*.059f,.931f,toolHome.z)),q,v3(.005f,.006f,.135f),hexcol(0xffb551,1),.8f);
    }
    for(int j=0;j<3;j++){
        float d=j==0?.096f:j==1?.08f:.028f;
        gfx_draw(MESH_CYL,mtrs(CT(0,-.064f,0),side,v3(d,.009f+j*.005f,d)),
                 hexcol(j==0?0xe0e2df:j==1?0x414e54:0xffae46,1),0,NULL,.32f);
    }
    for(int s=-1;s<=1;s+=2){
        TOOLBOX(s*.014f,-.042f,0,.009f,.057f,.020f,0x94633c);
        gfx_draw(MESH_CYL,mtrs(CT(s*.019f,-.064f,0),side,v3(.017f,.005f,.017f)),hexcol(0xd0c2a4,1),0,NULL,.23f);
    }
    TOOLBOX(0,-.018f,0,.044f,.019f,.122f,0x293438);
    TOOLBOX(0,0,0,.055f,.034f,.15f,0xe97622);
    TOOLBOX(0,.018f,0,.041f,.006f,.117f,0x283137);
    for(int j=-3;j<=3;j++)TOOLBOX(0,.022f,j*.014f,.034f,.003f,.004f,0x60696b);
    if(held&&tool_over(p))
        boxq(in_w(IN_CUT,v3(p.x,.942f,0)),q,v3(.003f,.003f,.308f),hexcol(toolLatched?0x83e2bd:0xff8553,1),1);
    #undef TOOLBOX
    #undef CT
}
static bool chop_near(V3 at){
    V3 p=in_l(IN_CUT,at);
    return tool_near(p)||(fabsf(p.x)<.59f&&fabsf(p.z)<.315f&&fabsf(p.y-.926f)<.078f);
}
static void chop_button(int key){
    if(key==7){cutStop=true;return;}
    if(sendLoop.state!=SEND_IDLE){send_message("TRANSFER IN PROGRESS");return;}
    if(key<2){transfer_clip(key,true,false,true);return;}
    if(!boardCut.list.count){send_message("LOAD A OR B FIRST");return;}
    switch(key){
    case 3:send_message("GRAB TILE TO MOVE");break;
    case 4:if(boardCut.depth){
        boardCut.list=boardCut.history[--boardCut.depth];boardCut.dirty=true;cutStop=true;
    }break;
    case 5:cut_remember();cut_reset();break;
    case 6:cut_listen(true);break;
    case 8:case 9:transfer_clip(boardCut.bank,false,true,key==9);break;
    }
}
static bool chop_grip(int h,bool down,bool fresh,V3 at,Haptic *hp){
    V3 p=in_l(IN_CUT,at);
    CutList *l=&boardCut.list;
    if(boardCut.hand==h&&boardCut.button==WALL_TILE){
        wallCarry=at;pwHover=pw_target(at,true);
        if(!down||room_get_env()!=ENV_STUDIO){
            if(W.hands[h].valid&&room_get_env()==ENV_STUDIO){
                int n=pulse_target(at);
                if(pwHover>=0)pw_source_drop(pwHover,wallLoop,wallList.part[wallList.selected]);
                else if(n>=0&&n<24){if(n>=16)panel.track=n-16;transfer_clip(3,false,true,false);}
                else if(wall_near(at)){
                    int to=clampf(wall_frame(at.x)-wallOffset,0,WALL_N-cut_length(wallList.part[wallList.selected]));
                    range_move(&wallList,to);
                }
            }
            boardCut.button=boardCut.hand=pwHover=-1;
        }
        return true;
    }
    if(fresh&&wallList.count>1&&wall_near(at)&&standMove.hand<0&&boardCut.hand<0){
        int frame=wall_frame(at.x);
        wallList.selected=wall_index(frame);wallOffset=frame-cut_start(&wallList,wallList.selected);
        wallCarry=at;boardCut.hand=h;boardCut.button=WALL_TILE;wall_listen(wallList.selected);
        buzz(hp,.35f,.022f);return true;
    }
    if(boardCut.hand==h){
        if(boardCut.button==CUT_TOOL&&down)tool_update(p,hp);
        if(boardCut.button<0){
            int start=cut_target(p.x);
            pwHover=W.hands[h].valid?pw_target(at,true):-1;
            boardCut.lift=v3((cut_x(start)+cut_x(start+cut_length(l->part[l->selected])))*.5f,fmaxf(.976f,p.y),p.z);
            boardCut.drop=fabsf(p.x)<.61f&&fabsf(p.z)<.25f&&p.y<1.05f?start:-1;
            if(p.y>1.035f)boardCut.lift=p;
            if(!down&&W.hands[h].valid){
                if(pwHover>=0){pw_drop(pwHover);buzz(hp,.77f,.042f);}
                else if(pulse_target(at)>=0&&pulse_target(at)<24){
                    int n=pulse_target(at);if(n>=16)panel.track=n-16;
                    transfer_clip(boardCut.bank,false,true,false);
                }else if(cut_move(boardCut.drop))buzz(hp,.27f,.02f);
                else if(boardCut.drop>=0)send_message("SLICE LIMIT - UNDO OR RESET");
            }
        }
        if(!down){if(cut_tool_held()){toolLatched=false;send_message("GRAB TILE TO MOVE");}pwHover=-1;boardCut.hand=-1;boardCut.button=-1;}
        return true;
    }
    if(!fresh||!chop_near(at)||standMove.hand>=0||boardCut.hand>=0)return false;
    if(tool_near(p)||(p.z>.18f&&p.x>=-.342f&&p.x<-.228f)){
        boardCut.button=CUT_TOOL;
        toolPoint=p;wallTouch=wallFired=toolLatched=false;send_message("PRESS WHEEL ON TILE");
    }else if(p.z>.18f){
        int key=(int)clampf(floorf((p.x+.57f)/.114f),0,9);
        chop_button(key);boardCut.button=key;
    }else if(fabsf(p.z)<.163f&&l->count&&sendLoop.state==SEND_IDLE){
        int i=cut_index(p.x);
            l->selected=i;cut_listen(false);boardCut.button=-1;
            boardCut.grabOffset=cut_frame(p.x)-cut_start(l,i);
            boardCut.drop=cut_start(l,i);
            boardCut.lift=v3((cut_x(boardCut.drop)+cut_x(boardCut.drop+cut_length(l->part[i])))*.5f,fmaxf(.976f,p.y),p.z);
    }else return false;
    boardCut.hand=h;buzz(hp,.44f,.024f);return true;
}
static void cut_waveform(void){
    static uint32_t pixels[1536*240];
    Canvas c={pixels,1536,240};
    cv_clear(&c,rgb(0x132124));
    CutList *l=&boardCut.list;
    if(!l->count)cv_text(&c,"RECORD A LOOP   /   LOAD A OR B",768,90,4,rgb(0x91cdbf),1);
    for(int i=0;i<l->count;i++){
        CutRange r=l->part[i];
        int start=cut_start(l,i);
        int a=(int)((int64_t)start*1536/boardCut.frames);
        int b=(int)((int64_t)(start+cut_length(r))*1536/boardCut.frames);
        if(b<=a)continue;
        static const unsigned shades[]={0x72e0c6,0xffb978,0xa7bafa,0xe5a7c2,0xe4d386};
        uint32_t tint=rgb(shades[(r.a*17u/128u)%5]);
        cv_rect(&c,a,119,b-a,2,rgb(0x426261));
        for(int x=a;x<b;x++){
            int begin=r.a+(int)((int64_t)(x-a)*(r.b-r.a)/(b-a));
            int end=r.a+(int)((int64_t)(x+1-a)*(r.b-r.a)/(b-a));
            int peak=0;
            for(int j=begin;j<end;j++)for(int ch=0;ch<2;ch++){
                int v=abs(boardCut.pcm[2*j+ch]);if(v>peak)peak=v;
            }
            int h=1+(int)(86*sqrtf(peak/32768.f));
            cv_rect(&c,x,120-h,1,2*h,tint);
        }
        for(int x=a+8;x<b-4;x+=16)cv_rect(&c,x,218,2,(x-a-8)%64?6:13,tint);
        char num[12];snprintf(num,sizeof num,"%02d",i+1);
        if(b-a>=64)cv_text(&c,num,a+10,3,2,rgb(0xf1e6d0),0);
    }
    if(!boardCut.texture)boardCut.texture=gfx_tex_create(1536,240,pixels,false);
    else gfx_tex_update(boardCut.texture,1536,240,pixels);
    boardCut.dirty=false;
}
static void chop_draw(void){
    wall_draw();
    CutList *l=&boardCut.list;
    Q4 q=IN.q[IN_CUT],flat=qmul(q,qaxis(v3(1,0,0),-M_PI/2));
    #define CW(x,y,z) in_w(IN_CUT,v3(x,y,z))
    #define CB(x,y,z,w,h,d,t,e) boxq(CW(x,y,z),q,v3(w,h,d),hexcol(t,1),e)
    for(int j=-1;j<=1;j+=2){
        for(int a=-1;a<=1;a+=2){
            CB(j*.523f,.412f,a*.256f,.046f,.818f,.046f,0x293037,0);
            CB(j*.523f,.017f,a*.256f,.058f,.034f,.058f,0x15171c,0);
        }
        CB(j*.523f,.182f,0,.046f,.038f,.52f,0x33393b,0);
        CB(j*.35f,.795f,.282f,.225f,.07f,.037f,0x32383a,0);
    }
    CB(0,.18f,-.23f,1.04f,.046f,.043f,0x2a3033,0);
    CB(0,.831f,0,1.19f,.052f,.65f,0x202326,0);
    CB(0,.88f,0,1.236f,.06f,.69f,0x77452c,0);
    CB(0,.909f,0,1.175f,.012f,.646f,0x242d2f,.08f);
    for(int j=-1;j<=1;j+=2)CB(j*.599f,.907f,0,.026f,.021f,.678f,0xbc8755,.04f);
    CB(0,.916f,0,1.14f,.006f,.335f,0x0c1011,0);
    if(!boardCut.texture||boardCut.dirty)cut_waveform();
    int head=atomic_load(&audition.head);
    int count=l->count?l->count:1;
    int start=0;
    if(boardCut.hand>=0&&boardCut.button<0&&boardCut.drop>=0&&l->count){
        float a=cut_x(boardCut.drop),b=cut_x(boardCut.drop+cut_length(l->part[l->selected]));
        CB((a+b)*.5f,.942f,0,b-a,.002f,.322f,0xffac53,.9f);
    }
    for(int i=0;i<count;i++){
        bool picked=boardCut.hand>=0&&boardCut.button<0;
        bool lift=picked&&i==l->selected;
        CutRange r=l->part[i];
        int end=start+cut_length(r);
        float a=l->count?cut_x(start):-.56f,b=l->count?cut_x(end):.56f;
        float span=b-a,gap=fminf(.003f,span*.10f);
        V3 p=v3((a+b)*.5f,.929f,0);
        if(lift)p=boardCut.lift;
        if(lift&&p.y>1.035f){
            float u[]={start/(float)boardCut.frames,0,end/(float)boardCut.frames,1};
            Q4 tilt=qmul(q,pwAngle());
            V3 tile=vadd(CW(p.x,p.y,p.z),qrot(tilt,v3(0,.056f,.042f)));
            boxq(tile,tilt,v3(.088f,.056f,.009f),hexcol(0xe68d36,1),.6f);
            gfx_draw(MESH_QUAD,mtrs(vadd(tile,qrot(tilt,v3(0,0,.005f))),tilt,v3(.082f,.05f,1)),col(1,1,1,1),boardCut.texture,u,.9f);
            start=end;continue;
        }
        bool mark=l->count&&i==l->selected;
        CB(p.x,p.y,p.z,span-gap,.019f,.305f,mark?0xdca164:0x586365,.18f);
        float uv[]={l->count?start/(float)boardCut.frames:0,0,l->count?end/(float)boardCut.frames:1,1};
        gfx_draw(MESH_QUAD,mtrs(CW(p.x,p.y+.010f,p.z),flat,v3(span-gap,.291f,1)),col(1,1,1,1),boardCut.texture,uv,.75f);
        if(head>=r.a&&head<r.b){
            float x=cut_x(start+head-r.a)+(lift?p.x-(a+b)*.5f:0);
            CB(x,p.y+.012f,p.z,.004f,.002f,.29f,0xfff3cc,1);
        }
        start=end;
    }
    draw_cutter();
    char status[128];
    snprintf(status,sizeof status,"%s   /   %c   %.2fs   /   %02d SLICES    > PULSE %d    %s",
        cut_tool_held()?"CUT":"MOVE",l->count?boardCut.bank==2?'P':'A'+boardCut.bank:'-',boardCut.frames/32000.,l->count,
        panel.track+1,sendLoop.timer>0?sendLoop.notice:cut_tool_held()?"PRESS WHEEL":"LIFT AND DROP");
    if(!boardCut.keys||strcmp(status,boardCut.status)){
        static uint32_t pixels[1600*256];Canvas c={pixels,1600,256};
        cv_clear(&c,rgb(0x182126));
        cv_text(&c,"SPLICE",28,36,3,rgb(0xffbf79),0);
        cv_text(&c,status,215,44,cv_text_w(status,2)>1110?1:2,rgb(0xbde8dc),0);
        const char *labels[]={"LOAD A","LOAD B","HOLD CUT","MOVE","UNDO","RESET","LOOP","STOP","SEND 1","SEND ALL"};
        for(int i=0;i<10;i++){
            cv_rect(&c,i*160,128,160,128,rgb(i>=8?0x21594f:i==7?0x753b31:((i==2&&cut_tool_held())||(i==3&&!cut_tool_held()))?0x985625:0x39464b));
            cv_text(&c,labels[i],80+i*160,168,2,rgb(0xfff3d7),1);
        }
        if(!boardCut.keys)boardCut.keys=gfx_tex_create(1600,256,pixels,false);
        else gfx_tex_update(boardCut.keys,1600,256,pixels);
        strcpy(boardCut.status,status);
    }
    float top[]={0,0,.84f,.5f};
    gfx_draw(MESH_QUAD,mtrs(CW(-.09f,.917f,-.244f),flat,v3(.96f,.104f,1)),col(1,1,1,1),boardCut.keys,top,.84f);
    for(int i=0;i<10;i++){
        float x=(i-4.5f)*.114f,y=boardCut.button==i?.921f:.929f;
        CB(x,y,.244f,.106f,.016f,.098f,0x1a2126,.1f);
        float uv[]={i*.1f,.5f,(i+1)*.1f,1};
        gfx_draw(MESH_QUAD,mtrs(CW(x,y+.009f,.244f),flat,v3(.104f,.092f,1)),col(1,1,1,1),boardCut.keys,uv,.76f);
    }
    #undef CB
    #undef CW
}
