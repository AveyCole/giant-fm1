// Same fixed-width little-endian records on ARM64 Quest/Mac and x64 Windows.
// Slot zero is the working copy. Numbered snapshots change only on explicit save.
typedef struct {
 uint32_t valid,size;
 float pose[MOVE_COUNT+2][3],scale;
 int32_t order[FX_SLOTS];
} RoomLayout;
typedef struct {
 uint32_t magic,home;
 RoomLayout room[ENV_COUNT][4];
 uint32_t checksum;
} LayoutFile;
_Static_assert(sizeof(RoomLayout)==136,"layout record changed");
static LayoutFile layouts;
static bool layout_guest;
static int layout_slot(int e,int s){return layouts.room[e][s].valid;}
static uint32_t layout_hash(const LayoutFile *f){
 const unsigned char *bytes=(const unsigned char*)f;uint32_t h=2166136261u;
 for(size_t i=0;i<sizeof(*f)-4;i++)h=(h^bytes[i])*16777619u;
 return h;
}
static bool layout_valid(const RoomLayout *r){
 if(!r->valid)return true;
 if(r->valid!=1||r->size>=4||!(r->scale>.1f&&r->scale<=2))return false;
 unsigned seen=0;
 for(int i=0;i<FX_SLOTS;i++){
  int n=r->order[i];if(n< -1||n>=FX_PEDALS)return false;
  if(n>=0){if(seen&(1u<<n))return false;seen|=1u<<n;}
 }
 for(int i=0;i<MOVE_COUNT+2;i++)for(int j=0;j<3;j++)
  if(!(fabsf(r->pose[i][j])<=(j==2?6.29f:12.f)))return false;
 return seen==(1u<<FX_PEDALS)-1;
}
static void layout_read(void){
 layouts=(LayoutFile){.magic=0x314c4d46};layout_failed=layout_guest=false;
 char path[768];snprintf(path,sizeof path,"%s/layouts-v1.fm1",W.dataDir);
 FILE *f=fopen(path,"rb");if(!f)return;
 LayoutFile data;
 bool ok=fread(&data,sizeof data,1,f)==1&&fgetc(f)==EOF;fclose(f);
 if(!ok||data.magic!=layouts.magic||data.home>=ENV_COUNT||layout_hash(&data)!=data.checksum)return;
 for(int e=0;e<ENV_COUNT;e++)for(int s=0;s<4;s++)if(!layout_valid(&data.room[e][s]))return;
 layouts=data;room_set_env(data.home);shelfEnv=-1;
 if(layout_slot(data.home,0))set_fm_size(data.room[data.home][0].size);
}
static bool layout_write(void){
 char path[768],tmp[800];snprintf(path,sizeof path,"%s/layouts-v1.fm1",W.dataDir);
 snprintf(tmp,sizeof tmp,"%s.tmp",path);
 layouts.checksum=layout_hash(&layouts);
 FILE *f=fopen(tmp,"wb");if(!f)return false;
 bool ok=fwrite(&layouts,sizeof layouts,1,f)==1;
 if(fclose(f))ok=false;
#ifdef _WIN32
 if(ok)ok=MoveFileExA(tmp,path,MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)!=0;
#else
 if(ok)ok=rename(tmp,path)==0;
#endif
 if(!ok)remove(tmp);
 return ok;
}
static RoomLayout layout_capture(void){
 RoomLayout r={.valid=1,.scale=shelfScale};
 for(int s=0;s<4;s++)if(fmSize==fmSizes[s])r.size=s;
 for(int i=0;i<MOVE_COUNT+2;i++){
  V3 p=i<MOVE_COUNT?stand_pos(i):i==MOVE_COUNT?pcPos:shelfPos;
  r.pose[i][0]=p.x;r.pose[i][1]=p.z;
  r.pose[i][2]=remainderf(i<MOVE_COUNT?stand_yaw(i):yaw_of(i==MOVE_COUNT?pcRot:shelfRot),6.283185307f);
 }
 for(int i=0;i<FX_SLOTS;i++)r.order[i]=PB.slot[i];
 return r;
}
static bool layout_busy(void){
 if(standMove.hand>=0||pb_carrying(0)||pb_carrying(1)||room_changing())return true;
 if(jamState==3&&multiReady)for(int i=0;i<MOVE_COUNT;i++)if(shared.prop[i].held)return true;
 return false;
}
static void layout_auto(void){
 if(jamMode||layout_guest||shelfEnv!=room_get_env()||layout_busy())return;
 RoomLayout r=layout_capture();
 if(!layout_valid(&r))return;
 layouts.home=shelfEnv;layouts.room[shelfEnv][0]=r;layout_failed=!layout_write();
}
static void layout_apply(const RoomLayout *r){
 int e=room_get_env();
 set_fm_size(r->size);
 for(int i=0;i<FX_SLOTS;i++){
  int n=PB.slot[i]=r->order[i];if(n>=0)PB.ped[n].slot=i;
 }
 pb_sync_fx();
 for(int i=0;i<MOVE_COUNT+2;i++){
  V3 at=v3(r->pose[i][0],0,r->pose[i][1]);float yaw=r->pose[i][2];
  if(i==MOVE_COUNT){pcPos=at;pcRot=qaxis(v3(0,1,0),yaw);continue;}
  if(i==MOVE_COUNT+1){shelfPos=at;shelfRot=qaxis(v3(0,1,0),yaw);shelfScale=r->scale;align_shelf();continue;}
  stand_turn(i,yaw);stand_set(i,at);
  standMove.custom[e][i]=true;standMove.savedYaw[e][i]=yaw;standMove.saved[e][i]=at;
 }
}
static void layout_home(void){
 int e=room_get_env();
 if(layout_slot(e,0))layout_apply(&layouts.room[e][0]);
}
static void layout_before(void){
 bool guest=jamState==3&&!is_room_host();
 if(layout_guest&&!guest){
  memset(standMove.custom,0,sizeof standMove.custom);
  shelfEnv=-1;
 }
 layout_guest=guest;
}
static const char *layout_action(int key){
 int e=room_get_env(),s=key/2+1;
 int pending=confirmSlot;confirmSlot=-1;
 if(layout_busy()||shelfEnv!=e)return "RELEASE ITEMS AND WAIT FOR THE ROOM";
 if((key&1||key==6)&&jamMode&&!is_room_host())return "ONLY THE HOST CAN CHANGE THE ROOM";
 LayoutFile before=layouts;
 RoomLayout *work=&layouts.room[e][0];
 if(key==6){
  if(pending!=3){confirmSlot=3;return "CONFIRM RESET  /  SAVED SLOTS ARE KEPT";}
  *work=(RoomLayout){0};
 }else if(key&1){
  if(!layout_slot(e,s))return "THIS SLOT IS EMPTY";
  *work=layouts.room[e][s];
 }else{
  if(layout_slot(e,s)&&pending!=s-1){confirmSlot=s-1;return "SELECT OVERWRITE AGAIN TO REPLACE THIS SLOT";}
  RoomLayout r=layout_capture();if(!layout_valid(&r))return "ROOM NOT READY";
  *work=layouts.room[e][s]=r;
 }
 layouts.home=e;
 if(!layout_write()){layouts=before;layout_failed=true;return "COULD NOT WRITE LAYOUT FILE";}
 layout_failed=false;
 if(key==6){
  memset(standMove.custom[e],0,sizeof standMove.custom[e]);
  place_shelf();place_pc();place_board();in_place();
 }else if(key&1)layout_apply(work);
 if((key==6||key&1)&&jamState==3&&is_room_host()&&multiReady){
  for(int i=0;i<MOVE_COUNT;i++){
   SharedProp *p=&shared.prop[i];prop_move(p,stand_pos(i),v3(0,0,0));
   p->yaw=stand_yaw(i);p->owner=SJ_FREE;p->held=0;p->revision++;claim[i]=false;
  }
 }
 return key==6?"DEFAULT POSITIONS RESTORED":key&1?"LOADED  /  SET FOR STARTUP":"SAVED  /  SET FOR STARTUP";
}
