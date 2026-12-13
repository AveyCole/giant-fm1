// Pose announcements are repeated, so one lost packet cannot strand a guest.
static int requestedRoom=-1;
static uint32_t requestTime;
static bool is_room_host(void){return jamMode==1||jamMode==3;}
static void shared_next(void){
 if(jamState!=3||is_room_host()){room_next_env();return;}
 if(!room_changing()){
  requestedRoom=(room_get_env()+1)%ENV_COUNT;
  requestTime=jam_now();
 }
}
static unsigned shared_style(void){
 if(is_room_host())return (unsigned)(room_target()+1)<<20;
 if(jam_now()-requestTime>1800)requestedRoom=-1;
 return (unsigned)(requestedRoom+1)<<23;
}
static void shared_receive(int slot,unsigned style){
 if(is_room_host()){
  int request=(int)((style>>23)&7)-1;
  if(!room_changing()&&request==(room_get_env()+1)%ENV_COUNT)room_next_env();
 }else if(!slot){
  int target=(int)((style>>20)&7)-1;
  if(target<0||target>=ENV_COUNT)return;
  if(requestedRoom==target||target!=room_target())requestedRoom=-1;
  if(!room_changing()&&target!=room_get_env())room_transition_to(target);
 }
}

