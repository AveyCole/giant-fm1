// Host publishes only the browser surface. No desktop capture or OS input.
enum { PC_W=320,PC_H=240,PC_TILE=480,PC_N=160 };
typedef struct {uint32_t epoch,frame,tile;uint16_t pixels[PC_TILE];} PcSlice;
typedef struct {uint32_t epoch,seq;int32_t kind,a,b;} PcEvent;
static pthread_mutex_t pcLock=PTHREAD_MUTEX_INITIALIZER;
static struct {
 uint32_t epoch,frame,received,last,sendTick,tile,seq,seen[8],tileFrame[PC_N];
 unsigned read,write,captureTick,refreshTick;
 uint8_t changed[PC_N];
 PcEvent events[128];
 uint16_t tx[PC_W*PC_H],rx[PC_W*PC_H];
 int dirty,busy;
} linkPC;
static atomic_int pcLive;
static void pc_reset(void){
 pthread_mutex_lock(&pcLock);
 memset(&linkPC,0,sizeof linkPC);pcLive=0;
 pthread_mutex_unlock(&pcLock);
}
static void pc_switch(void){
 pc_reset();
 if(jamState!=3||!(jamMode==1||jamMode==3))return;
 pthread_mutex_lock(&pcLock);
 linkPC.epoch=jam_now()|1;pcLive=1;
 pthread_mutex_unlock(&pcLock);
}
// Pace small groups between audio packets. Limit total fan-out as players join.
static int pc_slice(PcSlice *s,uint32_t now,int batch){
 int ok=0;
 pthread_mutex_lock(&pcLock);
 if(pcLive&&linkPC.busy&&(batch||now-linkPC.sendTick>=2)){
  while(linkPC.tile<PC_N-1&&!linkPC.changed[linkPC.tile]&&linkPC.frame>1)linkPC.tile++;
  linkPC.sendTick=now;s->epoch=linkPC.epoch;s->frame=linkPC.frame;s->tile=linkPC.tile++;
  memcpy(s->pixels,linkPC.tx+s->tile*PC_TILE,sizeof s->pixels);
  if(linkPC.tile==PC_N)linkPC.busy=0;
  ok=1;
 }
 pthread_mutex_unlock(&pcLock);return ok;
}
static void pc_receive(const void *bytes,uint32_t now){
 PcSlice s;memcpy(&s,bytes,sizeof s);
 if(!s.epoch||!s.frame||s.tile>=PC_N)return;
 pthread_mutex_lock(&pcLock);
 if(linkPC.epoch!=s.epoch){
  if(linkPC.epoch&&(int32_t)(s.epoch-linkPC.epoch)<=0)goto done;
  memset(&linkPC,0,sizeof linkPC);linkPC.epoch=s.epoch;
 }
 if(s.frame>linkPC.tileFrame[s.tile]){
  if(linkPC.received&&s.frame>linkPC.received)linkPC.dirty=1;
  if(s.frame>linkPC.received)linkPC.received=s.frame;
  linkPC.tileFrame[s.tile]=s.frame;
  memcpy(linkPC.rx+s.tile*PC_TILE,s.pixels,sizeof s.pixels);
  linkPC.last=now;if(s.tile==PC_N-1)linkPC.dirty=1;pcLive=1;
 }
done:pthread_mutex_unlock(&pcLock);
}
static int pc_pop(PcEvent *e){
 int ok=0;pthread_mutex_lock(&pcLock);
 if(pcLive&&linkPC.read!=linkPC.write){*e=linkPC.events[linkPC.read++%128];ok=1;}
 pthread_mutex_unlock(&pcLock);return ok;
}
static void pc_net_input(int seat,const void *bytes){
 PcEvent e;memcpy(&e,bytes,sizeof e);
 if(seat<1||seat>7||e.kind<0||e.kind>7)return;
 if(e.kind<=2&&(e.a<0||e.a>10000||e.b<0||e.b>10000))return;
 if(e.kind==3&&(e.a< -1200||e.a>1200))return;
 if(e.kind==4&&e.a!=8&&e.a!=13&&(e.a<32||e.a>126))return;
 pthread_mutex_lock(&pcLock);
 if(pcLive&&e.epoch==linkPC.epoch&&e.seq>linkPC.seen[seat]&&linkPC.write-linkPC.read<128){
  linkPC.seen[seat]=e.seq;linkPC.events[linkPC.write++%128]=e;
 }
 pthread_mutex_unlock(&pcLock);
}
static void pc_lan_send(JamSocket fd,struct sockaddr_in *addr,uint32_t id,const void *data,int n){
 JamPacket p={J_PC,id,0};memcpy(p.pcm,data,n);
 sendto(fd,(char*)&p,12+n,0,(struct sockaddr*)addr,sizeof *addr);
}
