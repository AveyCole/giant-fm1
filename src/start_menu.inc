#include <GLES3/gl3.h>
// In-session size panel. Input is in stage
// space and the card stays anchored in front of the original head pose.
static struct {
    bool open,anchored,held[2],stick,closing,visible[2];
    int focus,hover[2],paint;
    V3 center,origin[2],cursor[2];
    Q4 face;
    unsigned tex;
} startCard;
#include "room_panel.inc"
static bool menuWas;
void world_load_size(void){
    memset(&startCard,0,sizeof startCard);
    menuWas=sizeRequested=false;
    startCard.hover[0]=startCard.hover[1]=-1;
    char path[384];snprintf(path,sizeof path,"%s/fm-size.txt",W.dataDir);
    FILE *f=fopen(path,"r");
    if(f){int n=fgetc(f)-'0';if(n>=0&&n<4)startCard.focus=n;fclose(f);}
    jam_preference(false);
    set_fm_size(startCard.focus);
}
static int size_hit(V3 p){
    if(roomPage)return room_hit(p);
    int x=(int)lroundf(p.x*1000+560),y=(int)lroundf(310-p.y*1000);
    bool hostRow=jamState==3&&is_room_host();
    if(hostRow&&x>=44&&x<1076&&y>=444&&y<508)return 12;
    if(y>=30&&y<142&&x>=44&&x<1076&&(x-44)%208<200){
        int k=(x-44)/208;return k<2?6+k:7+k;
    }
    if(y>=518&&y<606){
        for(int i=0;i<3;i++)if(x>=40+347*i&&x<378+347*i)return i==2?8:4+i;
    }
    for(int i=0;i<4;i++){
        int left=44+260*i;
        if(x<left||x>=left+252)continue;
        if(y>=162&&y<(hostRow?432:510))return i;
    }
    return -1;
}
static bool start_update(const HandIn hands[2],V3 eye,Q4 head,Haptic *out){
    bool menu=hands[0].menu;
    bool toggle=sizeRequested||(menu&&!menuWas);
    sizeRequested=false;menuWas=menu;
    if(toggle&&!startCard.open){
        roomPage=roomReveal=false;
        unsigned tex=startCard.tex;
        memset(&startCard,0,sizeof startCard);
        startCard.tex=tex;startCard.paint=-1;startCard.open=true;
        for(int i=0;i<4;i++)if(fmSizes[i]==fmSize)startCard.focus=i;
        for(int h=0;h<2;h++)startCard.held[h]=true;
        PM.hand=-1;PM.show=0;
    }else if(toggle)startCard.closing=true;
    if(!startCard.open)return false;
    if(!startCard.anchored){
        startCard.face=qaxis(v3(0,1,0),yaw_of(head));
        startCard.center=vadd(eye,qrot(startCard.face,v3(0,-.065f,-1.06f)));
        startCard.anchored=true;
    }
    bool stick=false,down=false;
    int choice=-1;
    for(int h=0;h<2;h++){
        const HandIn *a=hands+h;
        startCard.hover[h]=-1;startCard.visible[h]=false;
        if(!a->valid){startCard.held[h]=false;continue;}
        V3 origin=a->aimPos,dir=qrot(a->aimRot,v3(0,0,-1));
        Q4 inv=qconj(startCard.face);
        V3 o=qrot(inv,vsub(origin,startCard.center)),d=qrot(inv,dir);
        if(d.z<-.02f&&o.z>0){
            V3 p=vadd(o,vmul(d,-o.z/d.z));
            startCard.hover[h]=size_hit(p);
            startCard.visible[h]=true;
            startCard.origin[h]=origin;
            p.x=clampf(p.x,-.554f,.554f);p.y=clampf(p.y,-.302f,.302f);p.z=.012f;
            startCard.cursor[h]=vadd(startCard.center,qrot(startCard.face,p));
        }
        if(fabsf(a->stickX)>.65f){
            if(!startCard.stick&&!stick){
                int first=roomPage&&jamMode?20:0, count=roomPage?23-first:(jamState==3&&is_room_host()?13:12);
                startCard.focus=first+(startCard.focus-first+(a->stickX>0?1:count-1))%count;
            }
            stick=true;
        }
        bool press=a->trigger>(startCard.held[h]?.32f:.63f)||a->btnLower;
        if(press&&!startCard.held[h]&&!startCard.closing){
            int k=a->btnLower?startCard.focus:startCard.hover[h];
            if(k>=0){choice=k;buzz(out+h,.42f,.035f);}
        }
        down|=press;startCard.held[h]=press;
    }
    startCard.stick=stick;
    if(roomPage&&choice>=0){room_action(choice);choice=-1;}
    else if(choice==8||(jamMode>=3&&(choice==4||choice==5))){
        if(jamMode==1||jamMode==2)jam_stop();
        else {roomPage=true;roomReveal=false;roomError=0;startCard.focus=22;}
        startCard.paint=-1;choice=-1;
    }
    if(choice==12){if(pt_toggle())startCard.closing=true;choice=-1;startCard.paint=-1;}
    if(choice>=6){
        if(choice==6)jamTint=(jamTint+1)%10;
        if(choice==7)jamLook=(jamLook+1)%6;
        if(choice==9)jamFace=(jamFace+1)%5;
        if(choice==11)jamSound=(jamSound+1)%3;
        if(choice==10)jamCoat=(jamCoat+1)%5;
        startCard.paint=-1;
        jam_preference(true);choice=-1;
    }
    if(choice>=4){jam_choose(choice-3);choice=-1;}
    if(choice>=0){
        startCard.focus=choice;startCard.closing=true;
        set_fm_size(choice);
        char path[384];snprintf(path,sizeof path,"%s/fm-size.txt",W.dataDir);
        FILE *f=fopen(path,"w");if(f){fputc('0'+choice,f);fclose(f);}
    }
    if(startCard.closing&&!down&&!stick){
        startCard.open=false;return true;
    }
    return true;
}
static void draw_start(void){
    int state=jamState,mode=jamMode;
    int code=startCard.focus+8*(startCard.hover[0]+1)+80*(startCard.hover[1]+1)+800*state+6400*mode+25600*(jamTint+6*jamLook);
    code+=1000000*roomCount+10000000*lanPending;
    bool gameButton=state==3&&is_room_host();
    bool ready=gameButton&&pt_roster()!=1;
    code+=pt.seed?300000000:ready?200000000:0;
    if(roomPage)code=1000000+startCard.focus+32*(startCard.hover[0]+1)+1024*(startCard.hover[1]+1)+32768*state+262144*mode+2097152*roomCount;
    if(startCard.paint!=code){
        static uint32_t px[1120*620];
        Canvas c={px,1120,620};cv_clear(&c,rgb(0x101b20));
        if(roomPage)room_draw_panel(&c);else{
        const char *titles[]={"AVATAR COLOR","HEADWEAR","FACE","JACKET","HIT SOUND"};
        const char *values[]={jamNames[jamTint],jamLooks[jamLook],jamFaces[jamFace],jamCoats[jamCoat],jamSounds[jamSound]};
        for(int i=0;i<5;i++){
            int x=44+i*208,k=i<2?6+i:7+i;
            bool hi=startCard.focus==k||startCard.hover[0]==k||startCard.hover[1]==k;
            cv_rect(&c,x,30,200,112,rgb(hi?0x754128:0x203b42));
            cv_rect(&c,x,30,200,5,rgb(jamColors[jamTint]));
            cv_text(&c,titles[i],x+100,50,1,rgb(0xf2e6d8),1);
            cv_text(&c,values[i],x+100,83,2,rgb(jamColors[jamTint]),1);
        }
        const char *names[]={"HUGE","LARGE","MEDIUM","COMPACT"};
        for(int i=0;i<4;i++){
            int x=40+i*260,m=x+130;
            bool active=i==startCard.focus,over=i==startCard.hover[0]||i==startCard.hover[1];
            uint32_t accent=rgb(over?0xffb371:active?0x79e4ca:0xaabbbc);
            cv_rect(&c,x+4,162,252,gameButton?270:348,rgb(over?0x4a3529:active?0x193e40:0x1e2d35));
            cv_rect(&c,x+4,162,252,5,accent);
            int w=(int)(210*fmSizes[i]),h=w*365/640;
            int a=m-w/2,b=(gameButton?244:277)-h/2;
            cv_rect(&c,a,b,w,h,rgb(0x10171a));
            cv_rect(&c,a+4,b+3,w-8,h-6,rgb(0x38464b));
            cv_rect(&c,a+w/4,b+7,w/5,h/3,accent);
            for(int j=0;j<4;j++)cv_rect(&c,a+w/2+j*w/9,b+8,w/16,w/16,rgb(0x13191f));
            for(int j=0;j<16;j++)cv_rect(&c,a+6+j*(w-12)/16,b+h*2/3,(w-12)/16-1,h/4,rgb(0xe8decb));
            cv_text(&c,names[i],m,gameButton?316:364,3,accent,1);
            char line[32];snprintf(line,sizeof line,"%.2f M",2.2*fmSizes[i]);
            cv_text(&c,line,m,gameButton?378:426,2,rgb(0xf2e6d8),1);
            if(active&&!gameButton)cv_text(&c,"A / X",m,476,1,accent,1);
        }
        if(gameButton)room_button(&c,12,44,444,1032,64,pt.seed?"END PASS THE LOOP  /  FREE PLAY":ready?"PASS THE LOOP   /   DRAW CHALLENGE CARDS":"PASS THE LOOP   /   WAITING FOR AN UPDATED PLAYER");
        const char *labels[]={"HOST LAN JAM","JOIN LAN JAM"};
        if(mode){
            labels[0]=state==2?"ACCEPT PLAYER":state==3?"LIVE  /  LEAVE":state==4?"ERROR  /  CLOSE":state==5?"LOST  /  CLOSE":mode==1?"WAITING  /  STOP":"SEARCHING  /  STOP";
            labels[1]=state==3?"DISCONNECT":"CANCEL JAM";
        }
        char liveLabel[24];
        if(mode<=2&&mode&&state==3){
            snprintf(liveLabel,sizeof liveLabel,"LIVE %d/8  LEAVE",roomCount?roomCount:2);
            labels[0]=mode==1&&lanPending?"ACCEPT PLAYER":liveLabel;
            labels[1]=mode==1?"END JAM":"DISCONNECT";
        }
        if(mode>=3){labels[0]="PRIVATE JAM";labels[1]=state==3?"ROOM LIVE":"ROOM STATUS";}
        room_button(&c,4,40,518,338,88,mode==1&&state==1?"WAIT / STOP":mode==2&&state==1?"FIND / STOP":labels[0]);
        room_button(&c,5,387,518,338,88,labels[1]);
        room_button(&c,8,734,518,338,88,mode>0&&mode<3?"STOP LAN":mode>=3?"MANAGE ROOM":"ONLINE JAM");
        }
        if(!startCard.tex)startCard.tex=gfx_tex_create(1120,620,px,false);
        else gfx_tex_update(startCard.tex,1120,620,px);
        startCard.paint=code;
    }
    Q4 r=qaxis(v3(0,1,0),W.rigYaw);
    #define SW(p) vadd(W.rigPos,qrot(r,p))
    gfx_draw(MESH_QUAD,mtrs(SW(startCard.center),qmul(r,startCard.face),v3(1.12f,.62f,1)),col(1,1,1,1),startCard.tex,NULL,1);
    for(int h=0;h<2;h++)if(startCard.visible[h]){
        Col tint=hexcol(h?0xffb574:0x80ead6,1);
        V3 tip=SW(startCard.cursor[h]);
        draw_beam(SW(startCard.origin[h]),tip,tint,.002f,.91f);
        gfx_draw(MESH_SPHERE,mtrs(tip,qident(),v3(.014f,.014f,.014f)),tint,0,NULL,1);
    }
    #undef SW
}
