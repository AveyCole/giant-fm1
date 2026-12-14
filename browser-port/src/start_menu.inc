#include <emscripten/emscripten.h>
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
#include "chaos_menu.inc"
#if defined(_WIN32) || defined(MAC_DESKTOP)
#define GAMEPAD_PANEL
#include "pad_map.inc"
#include "midi_menu.inc"
#endif
static bool layoutPage,layout_failed;
static int confirmSlot=-1;
static const char *layoutNote="";
static void layout_read(void),layout_auto(void),layout_home(void),layout_before(void);
static const char *layout_action(int key);
static int layout_slot(int env,int index);
static int layout_hit(int x,int y){
 for(int i=0;i<4;i++)if(y>=132+105*i&&y<216+105*i){
  if(i==3)return x>=48&&x<544?6:x>=576&&x<1072?7:-1;
  if(x>=432&&x<738)return 2*i;
  if(x>=754&&x<1072)return 2*i+1;
 }
 return -1;
}
static void layout_draw(Canvas *c){
 int env=room_get_env();
 cv_text(c,"ROOM LAYOUTS",48,32,3,rgb(0xe6efe9),0);
 cv_text(c,room_env_name(env),1068,38,2,rgb(0x84ddc5),2);
 cv_text(c,"SOLO MOVES AUTOSAVE   /   SAVED SLOTS STAY AS YOU LEFT THEM",48,91,1,rgb(0xacbec8),0);
 for(int i=0;i<3;i++){
  int y=132+i*105;
  char lab[48];snprintf(lab,sizeof lab,"SLOT %d   %s",i+1,layout_slot(env,i+1)?"SAVED":"EMPTY");
  cv_text(c,lab,57,y+30,2,rgb(0xded7c9),0);
  room_button(c,i*2,432,y,306,84,confirmSlot==i?"OVERWRITE?":"SAVE");
  room_button(c,i*2+1,754,y,318,84,"LOAD");
 }
 room_button(c,6,48,447,496,84,confirmSlot==3?"RESET ROOM?":"DEFAULT POSITIONS");
 room_button(c,7,576,447,496,84,"BACK");
 cv_text(c,layoutNote,560,561,2,rgb(0xffcf91),1);
}
static bool scalePage,scaleError;
static int scaleTop;
static void scale_file(bool save){
 char path[768];snprintf(path,sizeof path,"%s/scale-v1.txt",W.dataDir);
 FILE *f=fopen(path,save?"w":"r");
 if(save){
  scaleError=!f;
  if(f){
   int ok=fprintf(f,"%d %d %u\n",scaleRoot,scaleIndex,customScale);
   scaleError=fclose(f)!=0||ok<0;
  }
 }else if(f){
  int r,i;unsigned mask;
  if(fscanf(f,"%d %d %u",&r,&i,&mask)==3&&(unsigned)r<12&&(unsigned)i<=SCALE_COUNT&&(mask&1)&&mask<4096){
   scaleRoot=r;scaleIndex=i;customScale=mask;
  }
  fclose(f);
 }
 scale_apply();
}
static void scale_action(int k){
 if(k==23){scalePage=false;startCard.focus=17;return;}
 if(k<2)scaleRoot=(scaleRoot+(k?1:11))%12;
 else if(k<4){scaleTop=(scaleTop+(k==2?4:1))%5;return;}
 else if(k<11){int i=scaleTop*7+k-4;if(i<=SCALE_COUNT)scaleIndex=i;}
 else if(k==11)scaleIndex=0;
 else if(k<23){customScale=scale_bits()^(1u<<(k-11));scaleIndex=SCALE_COUNT;}
 scale_file(true);
}
static int scale_hit(int x,int y){
 if(y>=86&&y<150&&x>=40&&x<1080)return (x-40)/260;
 if(y>=164&&y<396&&x>=40&&x<1080)return 4+2*((y-164)/58)+(x>=560);
 if(y>=432&&y<511&&x>=130&&x<1076)return 12+(x-130)/86;
 if(y>=531&&y<602&&x>=784&&x<1076)return 23;
 return -1;
}
static void scale_draw(Canvas*c){
 char title[100];snprintf(title,sizeof title,"GLOBAL SCALE   /   %s   %s",pitchNames[scaleRoot],scale_name());
 cv_text(c,title,40,32,cv_text_w(title,2)>1030?1:2,rgb(0x9debd6),0);
 const char *nav[]={"ROOT -","ROOT +","PREV PAGE","NEXT PAGE"};
 for(int i=0;i<4;i++)room_button(c,i,40+i*260,86,251,64,nav[i]);
 for(int i=0;i<8;i++){
  int k=scaleTop*7+i;
  int x=40+520*(i%2),y=164+58*(i/2);
  const char *label=i==7?"CHROMATIC RESET":k==SCALE_COUNT?"CUSTOM":scaleTable[k].name;
  int size=cv_text_w(label,2)>467?1:2;
  room_button(c,i+4,x,y,510,53,"");
  if(i<7&&k==scaleIndex)cv_rect(c,x,y,8,53,rgb(0xffaf66));
  cv_text(c,label,x+255,y+(size==1?20:14),size,rgb(0xf3eee7),1);
 }
 snprintf(title,sizeof title,"PAGE %d/5      CUSTOM NOTES   /   ROOT IS FIXED",scaleTop+1);
 cv_text(c,title,40,404,1,rgb(0x9debd6),0);
 for(int i=0;i<12;i++){
  int x=44+i*86;
  if(i)room_button(c,i+11,x,432,78,79,"");
  else cv_rect(c,x,432,78,79,rgb(0x38424e));
  bool enabled=(scale_bits()>>i)&1;
  cv_rect(c,x+6,492,66,7,rgb(enabled?0xf5af62:0x101920));
  cv_text(c,pitchNames[(scaleRoot+i)%12],x+39,452,2,rgb(enabled?0xffda96:0x8b9bab),1);
 }
 cv_text(c,scaleError?"COULD NOT SAVE":"APPLIES TO NEW NOTES   /   SAVED ON THIS DEVICE",44,558,1,rgb(0xb7ccd3),0);
 room_button(c,23,784,531,292,71,"BACK");
}
static bool menuWas;
void world_load_size(void){
    memset(&startCard,0,sizeof startCard);
    menuWas=sizeRequested=false;
#ifdef GAMEPAD_PANEL
    padLoad();midi_preferences(false);
#endif
    startCard.hover[0]=startCard.hover[1]=-1;
    char path[384];snprintf(path,sizeof path,"%s/fm-size.txt",W.dataDir);
    FILE *f=fopen(path,"r");
    if(f){int n=fgetc(f)-'0';if(n>=0&&n<4)startCard.focus=n;fclose(f);}
    jam_preference(false);scale_file(false);
    set_fm_size(startCard.focus);layout_read();
}
static int size_hit(V3 p){
    if(roomPage)return room_hit(p);
    int x=(int)lroundf(p.x*1000+560),y=(int)lroundf(310-p.y*1000);
    bool hostRow=jamState==3&&is_room_host();
    if(scalePage)return scale_hit(x,y);
    if(layoutPage)return layout_hit(x,y);
    if(chaosPage)return chaosHit(x,y);
#ifdef GAMEPAD_PANEL
    if(midiPage)return midi_hit(x,y);
    if(controlsOpen)return controlHit(x,y);
    if(y>=444&&y<508&&x>=44&&x<1076)return x>=906?18:x>=734?14:hostRow&&x>=387?13:12;
#endif
    if(x>=44&&x<1076&&y>=444&&y<508)return hostRow&&x>=560?13:12;
    if(y>=30&&y<142&&x>=44&&x<1076&&(x-44)%208<200){
        int k=(x-44)/208;return k<2?6+k:7+k;
    }
    if(y>=374&&y<434&&x>=44&&x<1076)return x>=734?16:x>=387?17:hostRow?15:-1;
    if(y>=518&&y<606){
        for(int i=0;i<3;i++)if(x>=40+347*i&&x<378+347*i)return i==2?8:4+i;
    }
    for(int i=0;i<4;i++){
        int left=44+260*i;
        if(x<left||x>=left+252)continue;
        if(y>=162&&y<366)return i;
    }
    return -1;
}
static bool main_panel(void){
    if(layoutPage||scalePage)return false;
#ifdef GAMEPAD_PANEL
    if(controlsOpen||midiPage)return false;
#endif
    return !roomPage&&!chaosPage;
}
static void move_start_focus(int dir){
#ifdef GAMEPAD_PANEL
    if(midiPage){int n=startCard.focus+dir;if(n>=0&&n<5)startCard.focus=n;return;}
#endif
    if(scalePage){int n=startCard.focus+dir;if(n>=0&&n<24)startCard.focus=n;return;}
    if(layoutPage){int n=startCard.focus+dir;if(n>=0&&n<8)startCard.focus=n;return;}
    if(!main_panel()){
        int first=roomPage&&jamMode?20:0;
        int count=chaosPage?(toyShelf?9:14):roomPage?23-first:20;
        startCard.focus=first+(startCard.focus-first+dir+count)%count;
        return;
    }
    // Action IDs are stable across layouts. Traverse only the visible rows.
    static const int order[]={
        6,7,9,10,11,
        0,1,2,3,15,17,16,
        12,13,
#ifdef GAMEPAD_PANEL
        14,18,
#endif
        4,5,8
    };
    int n=sizeof order/sizeof order[0],i=0;
    while(i<n&&order[i]!=startCard.focus)i++;
    if(i==n){startCard.focus=order[0];return;}
    i+=dir;
    if(i>=0&&i<n&&(order[i]==13||order[i]==15)&&!(jamState==3&&is_room_host()))i+=dir;
    if(i>=0&&i<n)startCard.focus=order[i];
}
static bool start_update(const HandIn hands[2],V3 eye,Q4 head,Haptic *out){
    bool menu=hands[0].menu;
    bool toggle=sizeRequested||(menu&&!menuWas);
    sizeRequested=false;menuWas=menu;
#ifdef GAMEPAD_PANEL
    if(toggle&&startCard.open&&controlsOpen&&captureSlot>=0){captureSlot=-1;startCard.paint=-1;toggle=false;}
    if(toggle&&!startCard.open){midiPage=controlsOpen=false;captureSlot=-1;}
#endif
    if(toggle&&!startCard.open){
        scalePage=layoutPage=toyShelf=chaosPage=roomPage=roomReveal=false;
        unsigned tex=startCard.tex;
        memset(&startCard,0,sizeof startCard);
        startCard.tex=tex;startCard.paint=-1;startCard.open=true;
        startCard.focus=6;startCard.stick=true;
        for(int h=0;h<2;h++)startCard.held[h]=true;
        PM.hand=-1;PM.show=0;
    }else if(toggle)startCard.closing=true;
    if(!startCard.open)return false;
    if(!startCard.anchored){
        startCard.face=qaxis(v3(0,1,0),yaw_of(head));
        startCard.center=vadd(eye,qrot(startCard.face,v3(0,-.065f,-1.06f)));
        startCard.anchored=true;
    }
    if(main_panel()&&(startCard.focus==13||startCard.focus==15)&&!(jamState==3&&is_room_host()))startCard.focus=12;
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
        if(fabsf(a->stickX)>(startCard.stick?.30f:.65f)){
            if(!startCard.stick&&!stick)move_start_focus(a->stickX>0?1:-1);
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
    if(scalePage&&choice>=0){scale_action(choice);choice=-1;startCard.paint=-1;}
    else if(main_panel()&&choice==17){scalePage=true;scaleTop=scaleIndex/7;startCard.focus=0;choice=-1;startCard.paint=-1;}
    else if(layoutPage&&choice>=0){
        if(choice==7){layoutPage=false;startCard.focus=16;}
        else layoutNote=layout_action(choice);
        choice=-1;startCard.paint=-1;
    }else if(main_panel()&&choice==16){
        layoutPage=true;startCard.focus=0;confirmSlot=-1;layoutNote=layout_failed?"AUTOSAVE FAILED  /  CHECK STORAGE":"";
        startCard.paint=-1;choice=-1;
    }
#ifdef GAMEPAD_PANEL
    if(midiPage&&choice>=0){midi_action(choice);startCard.paint=-1;choice=-1;}
    else if(main_panel()&&choice==18){midiPage=true;startCard.focus=0;startCard.paint=-1;choice=-1;}
    else if(controlsOpen&&choice>=0){controlAction(choice);startCard.paint=-1;choice=-1;}
    else if(!chaosPage&&!roomPage&&choice==14){controlsOpen=true;startCard.focus=0;startCard.paint=-1;choice=-1;}
#endif
    if(chaosPage&&choice>=0){
        selectChaos(choice);
        startCard.paint=-1;choice=-1;
    }else if(choice==12&&!roomPage){chaosPage=true;toyShelf=false;startCard.focus=1;startCard.paint=-1;choice=-1;}
    if(main_panel()&&(choice==4||choice==5||choice==8)){
        emscripten_run_script("document.getElementById('rooms').click()");
        startCard.closing=true;choice=-1;
    }
    if(main_panel()&&choice==8)choice=-1; if(roomPage&&choice>=0){room_action(choice);choice=-1;}
    else if(choice==8||(jamMode>=3&&(choice==4||choice==5))){
        if(jamMode==1||jamMode==2)jam_stop();
        else {roomPage=true;roomReveal=false;roomError=0;startCard.focus=22;}
        startCard.paint=-1;choice=-1;
    }
    if(choice==15){
        if(pcLive)pc_reset();else pc_switch();
        choice=-1;startCard.paint=-1;
    }
    if(choice==13){if(pt_toggle()){beginEvent(0);randomDeck=false;startCard.closing=true;}choice=-1;startCard.paint=-1;}
    if(choice>=6){
        if(choice==6)jamTint=(jamTint+1)%10;
        if(choice==7)jamLook=(jamLook+1)%7;
        if(choice==9)jamFace=(jamFace+1)%10;
        if(choice==11)jamSound=(jamSound+1)%3;
        if(choice==10)jamCoat=(jamCoat+1)%5;
        startCard.paint=-1;
        jam_preference(true);choice=-1;
    }
    if(choice>=4)choice=-1;
    if(choice>=0){
        startCard.focus=choice;startCard.closing=true;
        set_fm_size(choice);layout_auto();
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
    code^=pcLive?0x20000000:0;code+=1000000*roomCount+10000000*lanPending;
    bool gameButton=state==3&&is_room_host();
    bool ready=gameButton&&pt_roster()!=1;
    code+=pt.seed?300000000:ready?200000000:0;
    if(roomPage)code=1000000+startCard.focus+32*(startCard.hover[0]+1)+1024*(startCard.hover[1]+1)+32768*state+262144*mode+2097152*roomCount;
    if(chaosPage)code=-1000000+startCard.focus+16*(startCard.hover[0]+1)+300*(startCard.hover[1]+1)+6000*paintHue+42000*chaos+1600000*randomDeck+3200000*toy+16000000*state+120000000*!!lanPending+240000000*!!mode;
#ifdef GAMEPAD_PANEL
    if(midiPage)code=500000+startCard.focus+8*(startCard.hover[0]+1)+64*(startCard.hover[1]+1)+512*(atomic_load(&midiRevision)%100000);
#endif
    if(!startCard.tex||startCard.paint!=code){
        static uint32_t px[1120*620];
        Canvas c={px,1120,620};cv_clear(&c,rgb(0x101b20));
#ifdef GAMEPAD_PANEL
        if(midiPage)midi_draw(&c);else if(controlsOpen)controlsDraw(&c);else
#endif
        if(scalePage)scale_draw(&c);else if(layoutPage)layout_draw(&c);else if(chaosPage)chaosPanel(&c);else if(roomPage)room_draw_panel(&c);else{
        const char *titles[]={"GEM","WIZARD HAT","CAT STYLE","HAT TRIM","HIT SOUND"};
        const char *values[]={jamNames[jamTint],jamLooks[jamLook],jamFaces[jamFace],jamCoats[jamCoat],jamSounds[jamSound]};
        for(int i=0;i<5;i++){
            int x=44+i*208,k=i<2?6+i:7+i;
            bool hi=startCard.focus==k||startCard.hover[0]==k||startCard.hover[1]==k;
            cv_rect(&c,x,30,200,112,rgb(hi?0x754128:0x203b42));
            cv_rect(&c,x,30,200,5,rgb(jamColors[jamTint]));
            cv_text(&c,titles[i],x+100,50,1,rgb(0xf2e6d8),1);
            cv_text(&c,values[i],x+100,83,i==2&&jamFace==9?1:2,rgb(jamColors[jamTint]),1);
        }
        const char *names[]={"HUGE","LARGE","MEDIUM","COMPACT"};
        for(int i=0;i<4;i++){
            int x=40+i*260,m=x+130;
            bool active=i==startCard.focus,over=i==startCard.hover[0]||i==startCard.hover[1];
            uint32_t accent=rgb(over?0xffb371:active?0x79e4ca:0xaabbbc);
            cv_rect(&c,x+4,162,252,204,rgb(over?0x4a3529:active?0x193e40:0x1e2d35));
            cv_rect(&c,x+4,162,252,5,accent);
            if(fmSize==fmSizes[i])cv_rect(&c,m-32,355,64,5,rgb(0x79e4ca));
            int w=(int)(210*fmSizes[i]),h=w*365/640;
            int a=m-w/2,b=(244)-h/2;
            cv_rect(&c,a,b,w,h,rgb(0x10171a));
            cv_rect(&c,a+4,b+3,w-8,h-6,rgb(0x38464b));
            cv_rect(&c,a+w/4,b+7,w/5,h/3,accent);
            for(int j=0;j<4;j++)cv_rect(&c,a+w/2+j*w/9,b+8,w/16,w/16,rgb(0x13191f));
            for(int j=0;j<16;j++)cv_rect(&c,a+6+j*(w-12)/16,b+h*2/3,(w-12)/16-1,h/4,rgb(0xe8decb));
            
            char line[32];snprintf(line,sizeof line,"%s %.2f M",names[i],2.2*fmSizes[i]);
            cv_text(&c,line,m,319,2,rgb(0xf2e6d8),1);
            
        }
        if(gameButton)room_button(&c,15,44,374,338,60,pcLive?"STOP SHARING PC":"SHARE PC");
        else cv_text(&c,state==3?(pcLive?"PC SHARED":"PC PRIVATE"):"PERFORMANCE",210,393,2,rgb(0x79e4ca),1);
        room_button(&c,17,387,374,338,60,"GLOBAL SCALE");
        room_button(&c,16,734,374,338,60,"LAYOUTS");
#ifdef GAMEPAD_PANEL
        room_button(&c,12,44,444,gameButton?338:683,64,"CHAOS JAM / TOYS");
        if(gameButton)room_button(&c,13,387,444,338,64,pt.seed?"END PASS THE LOOP":ready?"PASS THE LOOP":"WAITING FOR PLAYER");
        room_button(&c,14,734,444,163,64,"CONTROLS");
        room_button(&c,18,906,444,166,64,"MIDI");
#else
        room_button(&c,12,44,444,gameButton?506:1032,64,"CHAOS JAM  /  TOYS");
        if(gameButton)room_button(&c,13,560,444,516,64,pt.seed?"END PASS THE LOOP":ready?"PASS THE LOOP":"WAITING FOR PLAYER");
#endif
        const char *labels[]={"PUBLIC ROOMS","JAM STATUS"};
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
        room_button(&c,8,734,518,338,88,mode>0&&mode<3?"STOP LAN":mode>=3?"MANAGE ROOM":"WEB STUDIO");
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
    Q4 facing=qmul(r,startCard.face);
    Performer model={.seen=true,.style=jamTint|(jamLook<<4)|(jamFace<<12)|(jamCoat<<16)};
    model.at[0]=vadd(SW(startCard.center),qrot(facing,v3(.805,.058,-.12)));
    model.rot[0]=qmul(facing,qaxis(v3(0,1,0),2.55f));
    for(int i=1;i<=2;i++){
        model.rot[i]=model.rot[0];
        model.at[i]=vadd(model.at[0],qrot(model.rot[0],v3(i==1?.146:-.146,-.265,-.16)));
    }
    draw_actor(&model,8);
    #undef SW
}
