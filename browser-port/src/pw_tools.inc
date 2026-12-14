// Encoder pages. The same bounds drive the parameter readout and the three knobs.
enum { EDIT_MIX,EDIT_AMP,EDIT_FILTER,EDIT_FENV,EDIT_PLAY,EDIT_REPEAT,EDIT_SEQ,EDIT_STEP,EDIT_SONG,EDIT_FX,EDIT_BUS,EDIT_INPUT,EDIT_REC,EDIT_COPY,EDIT_SLICE,EDIT_FILE,EDIT_LINK,EDIT_WARP,EDIT_RECALL,EDIT_COUNT };
static int pwHistorySecs=10,pwHistoryMode,pwHistorySeq;
static int pwCopySeq,pwConfirm,pwStretch=100,pwWarpPad,pwWarpPitch;
static int pwEdit=-1,pwEvent,pwSongAction,pwSongSlot,pwCopyTo,pwCopyAction,pwSliceCount=8,pwSliceMode,pwSliceBank,pwFileAction,pwProject,pwChopParts=16,pwEqual;
static int pwGatePad[2]={-1,-1};
static const char *pwTitles[]={"MIX","AMP ENVELOPE","FILTER","FILTER ENV","PLAY","PERFORMANCE","SEQUENCE","STEP EDIT","SONG","KNOB FX","MASTER","INPUT","SAMPLING","COPY","CHOP","PROJECT","PAD LINK","STRETCH","RECALL"};
typedef struct {const char *name;int val,min,max;} PwParam;
static PwParam pw_base_param(int j){
 PwShape a=pwShape[pwSel];PwPad p=pwPads[pwSel];
 int e=pwBeat[pwSel][pw_slot(pwEvent)];
 #define ROW(x,v,l,h,y,w,m,n,z,r,o,q) do{PwParam row[]={{x,v,l,h},{y,w,m,n},{z,r,o,q}};return row[j];}while(0)
 switch(pwEdit){
 case EDIT_MIX:ROW("PAN",a.pan,-100,100,"FINE",a.fine,-100,100,"LEVEL",(int)(100*p.gain),0,160);
 case EDIT_AMP:ROW("ATTACK MS",10*a.attack,0,1000,"DECAY MS",50*a.decay,0,5000,"FIXED VEL",a.vel,0,100);
 case EDIT_FILTER:ROW("FILTER",a.type,0,3,"CUTOFF",100-a.cut,0,100,"RESONANCE",a.res,0,100);
 case EDIT_FENV:ROW("DEPTH",a.env,-100,100,"DECAY MS",10+a.envTime*20,10,2010,"OFFSET %",a.offset,0,99);
 case EDIT_PLAY:ROW("CHOKE",p.choke,0,17,"GATE",a.gate,0,1,"REVERSE",p.reverse,0,1);
 case EDIT_REPEAT:ROW("REPEAT",pwRepeatRate,0,5,"16 LEVELS",pwLevels,0,3,"FULL VEL",pwFull,0,1);
 case EDIT_SEQ:ROW("SEQUENCE",pwSeq+1,1,128,"BARS",pwBars[pwSeq]+1,1,4,"EDIT BAR",pwBar+1,1,pwBars[pwSeq]+1);
 case EDIT_STEP:ROW("STEP",pwEvent+1,1,16,"VELOCITY",e&255,0,127,"PITCH",e?(e>>8)-32:0,-24,24);
 case EDIT_SONG:ROW("POSITION",pwSongSlot+1,1,64,"SEQUENCE",pwSong[pwSongSlot]+1,1,128,"ACTION",pwSongAction,0,4);
 case EDIT_FX:ROW("EFFECT",pwFx,0,16,"RATE",pwSpeed,0,100,"DEPTH",pwDepth,0,100);
 case EDIT_BUS:ROW("FX MIX",pwMix,0,100,"COMPRESS",pwComp,0,100,"CLICK",pwClick,0,2);
 case EDIT_INPUT:ROW("GAIN %",pwInputGain,0,200,"THRESHOLD",pwThreshold,0,99,"MONO",pwMono,0,1);
 case EDIT_REC:ROW("SECONDS",pwRecSecs,1,60,"NORMALIZE",pwNorm,0,1,"SOURCE",pwInputs==128,0,1);
 case EDIT_COPY:ROW("TO PAD",pwCopyTo+1,1,64,"TO SEQ",pwCopySeq+1,1,128,"ACTION",pwCopyAction,0,3);
 case EDIT_SLICE:ROW("SLICES",pwSliceCount,2,16,"BANK",pwSliceBank+1,1,4,"MODE",pwSliceMode,0,1);
 case EDIT_LINK:ROW("LINK PAD",a.link,0,16,"MUTE",p.mute,0,1,"SOLO",pwSolo==pwSel,0,1);
 case EDIT_RECALL:ROW("SECONDS",pwHistorySecs,1,30,"TYPE",pwHistoryMode,0,1,"TO SEQ",pwHistorySeq+1,1,128);
 case EDIT_WARP:ROW("LENGTH %",pwStretch,50,200,"PITCH",pwWarpPitch,-12,12,"TO PAD",pwWarpPad+1,1,64);
 default:ROW("SLOT",pwProject+1,1,16,"ACTION",pwFileAction,0,4,"PAD",pwSel+1,1,64);
 }
 #undef ROW
}
static int pw_lock_key(int j){
 return pwEdit>=EDIT_MIX&&pwEdit<=EDIT_FENV?1+3*pwEdit+j:pwEdit==EDIT_FX?13+j:pwEdit==EDIT_BUS&&j<2?16+j:0;
}
static PwParam pw_param(int j){
 PwParam p=pw_base_param(j);
 int step=pwStep,key=pw_lock_key(j),seq=pwPlayingSeq;
 if(key&&pwRun&&step>=0&&step<64)for(int i=0;i<24;i++){
  PwLockEvent e=pwLanes[seq][step].e[i];
  if(e.key==key&&(key>=13||e.pad==pwSel))p.val=e.value;
 }
 return p;
}
static void pw_param_set(int j,int v){
 PwShape *a=pwShape+pwSel;PwPad *p=pwPads+pwSel;
 pwConfirm=0;pw_enter();
 int key=pw_lock_key(j);
 if(key&&pwRecord&&pwRun&&!pwSongMode&&pwStep>=0&&pwPlayingSeq==pwSeq){
  bool ok=pw_write_lock(pwSeq,pwStep,pwSel,key,v);
  pw_exit();pwDirty=pwChanged=true;
  pw_note(ok?"STEP AUTOMATION":"STEP FULL");return;
 }
 #define SET(x,y,z) do{if(!j){x;}else if(j==1){y;}else{z;}}while(0)
 switch(pwEdit){
 case EDIT_MIX:SET(a->pan=v,a->fine=v,p->gain=v*.01f);break;
 case EDIT_AMP:SET(a->attack=(v+5)/10,a->decay=(v+25)/50,a->vel=v);break;
 case EDIT_FILTER:SET(a->type=v,a->cut=100-v,a->res=v);break;
 case EDIT_FENV:SET(a->env=v,a->envTime=(v-10)/20,a->offset=v);break;
 case EDIT_PLAY:SET(p->choke=v,a->gate=v;if(v)p->loop=0,p->reverse=v);break;
 case EDIT_REPEAT:SET(pwRepeatRate=v;pwRepeatDiv=1<<v,pwLevels=v,pwFull=v);break;
 case EDIT_SEQ:
  SET(pwSeq=v-1;pwBar=0,pwBars[pwSeq]=v-1;if(pwBar>=v)pwBar=v-1,pwBar=v-1);break;
 case EDIT_STEP:{
  int t=pw_slot(pwEvent),e=pwBeat[pwSel][t];
  SET(pwEvent=v-1,pwBeat[pwSel][t]=v?((e?e&~255:8192)|v):0,pwBeat[pwSel][t]=(v+32)*256+(e?e&255:100));break;
 }
 case EDIT_SONG:SET(pwSongSlot=v-1,pwSong[pwSongSlot]=v-1;if(pwSongN<=pwSongSlot)pwSongN=pwSongSlot+1,pwSongAction=v);break;
 case EDIT_FX:SET(pwFx=v,pwSpeed=v,pwDepth=v);break;
 case EDIT_BUS:SET(pwMix=v,pwComp=v,pwClick=v);break;
 case EDIT_INPUT:SET(pwInputGain=v,pwThreshold=v,pwMono=v);break;
 case EDIT_REC:SET(pwRecSecs=v,pwNorm=v,pwInputs=v?128:127);break;
 case EDIT_COPY:SET(pwCopyTo=v-1,pwCopySeq=v-1,pwCopyAction=v);break;
 case EDIT_SLICE:SET(pwSliceCount=v,pwSliceBank=v-1,pwSliceMode=v);break;
 case EDIT_LINK:SET(a->link=v,p->mute=v,pwSolo=v?pwSel:-1);break;
 case EDIT_RECALL:SET(pwHistorySecs=v,pwHistoryMode=v,pwHistorySeq=v-1);break;
 case EDIT_WARP:SET(pwStretch=v,pwWarpPitch=v,pwWarpPad=v-1);break;
 case EDIT_FILE:SET(pwProject=v-1,pwFileAction=v,pwSel=v-1;pwBank=pwSel/16);break;
 }
 #undef SET
 pw_exit();pwDirty=pwChanged=true;
}
static const char *pw_description(int j){
 static const char *filters[]={"OFF","LOW PASS","HIGH PASS","BAND PASS"};
 static const char *levels[]={"PITCH","VELOCITY","START","PAN"};
 static const char *song[]={"APPEND CURRENT","REMOVE","PLAY SONG","PLAY SEQ","EXPORT MIX"};
 static const char *copy[]={"COPY PAD","COPY SEQ","DOUBLE BARS","CLEAR SEQ"};
 static const char *files[]={"SAVE AS","LOAD","EXPORT WAV","NORMALIZE","TRIM TO PAD"};
 static const char *click[]={"OFF","ON","RECORD ONLY"};
 static const char *rate[]={"1/4","1/8","1/16","1/32","1/64","1/128"};
 if(!j){
  if(pwEdit==EDIT_FILTER)return filters[pwShape[pwSel].type];
  if(pwEdit==EDIT_PLAY)return pw_choke_name(pwPads[pwSel].choke);
  if(pwEdit==EDIT_REPEAT)return rate[pwRepeatRate];
  if(pwEdit==EDIT_FX)return pwFXNames[pwFx];
 }
 if(j==1&&pwEdit==EDIT_RECALL)return pwHistoryMode?"PAD EVENTS":"MIX TO PAD";
 if(j==1&&pwEdit==EDIT_REPEAT)return levels[pwLevels];
 if(j==1&&pwEdit==EDIT_FILE)return files[pwFileAction];
 if(j==2){
  if(pwEdit==EDIT_SONG)return song[pwSongAction];
  if(pwEdit==EDIT_COPY)return copy[pwCopyAction];
  if(pwEdit==EDIT_SLICE)return pwSliceMode?"EQUAL":"TRANSIENT";
  if(pwEdit==EDIT_BUS)return click[pwClick];
  if(pwEdit==EDIT_REC)return pwInputs==128?"ROOM MIX":"PATCH IN";
 }
 return NULL;
}
static void pw_tools_screen(Canvas *c){
 char s[80];cv_clear(c,rgb(0x0b1422));
 cv_rect(c,0,0,512,52,rgb(0x244555));
 snprintf(s,sizeof s,"%02d  %s    %c%02d",pwEdit+1,pwTitles[pwEdit],65+pwSel/16,1+pwSel%16);
 cv_text(c,s,14,9,2,rgb(0xffdc91),0);
 for(int j=0;j<3;j++){
  PwParam p=pw_param(j);const char *name=pw_description(j);
  snprintf(s,sizeof s,"K%d  %-10s",j+1,p.name);cv_text(c,s,14,68+56*j,2,rgb(0xd3efee),0);
  if(name)snprintf(s,sizeof s,"%s",name);else snprintf(s,sizeof s,"%d",p.val);
  cv_text(c,s,240,68+56*j,cv_text_w(s,2)>265?1:2,rgb(0xffbc69),0);
  cv_rect(c,12,102+j*56,486,4,rgb(0x26374a));
  cv_rect(c,12,102+j*56,(p.val-p.min)*486/(p.max>p.min?p.max-p.min:1),4,rgb(0x67d6c3));
 }
 if(pwBounceState)snprintf(s,sizeof s,"EXPORTING / STOP TO END");
 else if(pwEdit==EDIT_SONG&&!pwConfirm)snprintf(s,sizeof s,"SONG %d/%d   SEQ %d",pwSongPos+1,pwSongN,pwPlayingSeq+1);
 else snprintf(s,sizeof s,"%s",pwNote);
 cv_text(c,s,12,240,cv_text_w(s,2)>490?1:2,rgb(0xffc388),0);
 cv_text(c,"+/- PAGE   SELECT APPLY",12,282,2,rgb(0x9cdace),0);
 cv_text(c,"TAP DISPLAY TO EXIT",12,319,2,rgb(0x9cdace),0);
}
