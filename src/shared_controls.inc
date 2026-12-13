// Independent field versions let two musicians adjust different controls at once.
static uint16_t snapshot_control(int j){
 if(j<5)return (uint16_t)roundf(clampf(IN.knob[j],0,1)*10000);
 if(j<9)return (uint16_t)roundf(clampf(IN.fader[j-5],0,1)*10000);
 return j==9?IN.engine:IN.octave+2;
}
static void apply_control(int j,int v){
 if(v==snapshot_control(j))return;
 if(j<5){IN.knob[j]=clampf(v*.0001f,0,1);IN.bedDirty=true;}
 else if(j<9){IN.fader[j-5]=clampf(v*.0001f,0,1);IN.loomDirty=true;}
 else if(j==9&&v<MI_BED_ENGINES){IN.engine=v;IN.bedDirty=true;}
 else if(j==10&&v<=4){IN.octave=v-2;IN.bedDirty=true;}
}
static uint16_t beforeControls[11];
static void controls_receive(SceneFrame *incoming,uint32_t *times,int host){
 for(int j=0;j<11;j++){
  if(host){
   for(int s=1;s<8;s++)if(times[s]&&(incoming[s].changes&(1u<<j))&&incoming[s].version[j]==shared.version[j]){
    shared.controls[j]=incoming[s].controls[j];shared.version[j]++;break;
   }
  }else if(times[0]&&(!(shared.changes&(1u<<j))||incoming[0].version[j]!=shared.version[j])){
   shared.controls[j]=incoming[0].controls[j];shared.version[j]=incoming[0].version[j];
   shared.changes&=~(1u<<j);
  }
  apply_control(j,shared.controls[j]);
  beforeControls[j]=snapshot_control(j);
 }
}
static void controls_send(int me){
 for(int j=0;j<11;j++){
  uint16_t v=snapshot_control(j);
  if(v!=beforeControls[j]){
   shared.controls[j]=v;
   if(!me)shared.version[j]++;else shared.changes|=1u<<j;
  }
 }
 shared.bed[me]=shared.loom[me]=shared.pulse[me]=0;
 for(int i=0;i<25;i++)if(IN.keyDown[i]||IN.keyLit[i]>.82f)shared.bed[me]|=1u<<i;
 for(int i=0;i<12;i++)if(IN.amp[i]>.15f)shared.loom[me]|=1u<<i;
 for(int i=0;i<24;i++)if(panel.lit[i]>0)shared.pulse[me]|=1u<<i;
}

