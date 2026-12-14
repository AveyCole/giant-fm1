static unsigned guestPC;
static uint32_t pcImage[PC_W*PC_H];
int studio_sharing(void){return pcLive&&jamState==3&&(jamMode==1||jamMode==3);}
int studio_guest(void){return pcLive&&jamState==3&&(jamMode==2||jamMode==4);}
unsigned studio_texture(void){return studio_guest()?guestPC:0;}
static int guest_event(int kind,int a,int b){
 if(!studio_guest())return 0;
 pthread_mutex_lock(&pcLock);
 if(linkPC.write-linkPC.read<128){
  PcEvent e={linkPC.epoch,++linkPC.seq,kind,a,b};
  linkPC.events[linkPC.write++%128]=e;
 }
 pthread_mutex_unlock(&pcLock);return 1;
}
void studio_touch(int action,float u,float v){
 if(!guest_event(action,clampf(u,0,1)*10000,clampf(v,0,1)*10000))web_touch(action,u,v);
}
void studio_scroll(int d){if(!guest_event(3,clampf(d,-1200,1200),0))web_scroll(d);}
void studio_type(const char *text,int key){
 if(!studio_guest()){web_type(text,key);return;}
 if(key)guest_event(4,key==1?8:13,0);
 else if(text)while(*text)guest_event(4,(unsigned char)*text++,0);
}
void studio_home(void){if(!guest_event(5,0,0))web_home();}
void studio_back(void){if(!guest_event(6,0,0))web_back();}
void studio_reload(void){if(!guest_event(7,0,0))web_reload();}
static void pc_sync(void){
 if(!pcLive)return;
 if(jamState!=3){pc_reset();return;}
 uint32_t now=jam_now();
 if(studio_guest()){
  pthread_mutex_lock(&pcLock);
  if(now-linkPC.last>1800){pthread_mutex_unlock(&pcLock);pc_reset();return;}
  int dirty=linkPC.dirty;
  if(dirty){
   for(int i=0;i<PC_W*PC_H;i++){
    unsigned c=linkPC.rx[i];
    pcImage[i]=0xff000000u|((c>>8)&248)|((c&2016)<<5)|((c&31)<<19);
   }
   linkPC.dirty=0;
  }
  pthread_mutex_unlock(&pcLock);
  if(dirty){
   if(!guestPC)guestPC=gfx_tex_create(PC_W,PC_H,pcImage,false);
   else gfx_tex_update(guestPC,PC_W,PC_H,pcImage);
  }
  return;
 }
 PcEvent e;
 for(int i=0;i<32&&pc_pop(&e);i++){
  if(e.kind<=2)web_touch(e.kind,e.a*.0001f,e.b*.0001f);
  if(e.kind==3)web_scroll(e.a);
  if(e.kind==4){char t[2]={(char)e.a,0};web_type(e.a<32?NULL:t,e.a==8?1:e.a==13?2:0);}
  if(e.kind==5)web_home();
  if(e.kind==6)web_back();
  if(e.kind==7)web_reload();
 }
 pthread_mutex_lock(&pcLock);int busy=linkPC.busy||now-linkPC.captureTick<50;pthread_mutex_unlock(&pcLock);
 if(busy||roomCount<2||!web_tex())return;
#if defined(__ANDROID__) || defined(_WIN32) || defined(MAC_DESKTOP)
 extern int browser_pixels(uint32_t*);
 if(!browser_pixels(pcImage))return;
 pthread_mutex_lock(&pcLock);
 linkPC.captureTick=now;
 int refresh=!linkPC.frame||now-linkPC.refreshTick>=950;
 if(refresh)linkPC.refreshTick=now;
 memset(linkPC.changed,refresh,sizeof linkPC.changed);
 for(int i=0;i<PC_W*PC_H;i++){
  unsigned c=pcImage[i];
  uint16_t pixel=((c&248)<<8)|((c>>5)&2016)|((c>>19)&31);
  if(linkPC.tx[i]!=pixel)linkPC.changed[i/PC_TILE]=1;
  linkPC.tx[i]=pixel;
 }
 linkPC.frame++;linkPC.tile=0;linkPC.busy=1;
 pthread_mutex_unlock(&pcLock);
#endif
}
