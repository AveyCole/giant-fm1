// Desktop Pulse editor. The normal Pulse mailbox, file and sequencer own playback.
static struct {int pos,param;unsigned texture;bool dirty;int lastHead;} locks;
static int lock_index(void){return panel.page*16+locks.pos;}
static Lane *lock_lane(void){return &rack.beat[rack.pattern].lane[panel.track];}
static Hit *lock_hit(void){return &lock_lane()->step[lock_index()];}
static void lock_select(int step,int param){
 int n=16*rack.beat[rack.pattern].pages;
 step=(step%n+n)%n;
 panel.page=step/16;locks.pos=step%16;locks.param=(param+8)%8;locks.dirty=true;
}
static void lock_set(int value){
 Hit *h=lock_hit();int j=locks.param;
 h->p[j]=(uint8_t)clampf(value,0,127);h->mask|=1u<<j;
 if(!h->vel)h->vel=105;
 edited=locks.dirty=true;
}
void lock_edit(int dx,int dy,int track,int delta,int flags,int mx,int my){
 lock_select(lock_index()+dx,locks.param+dy);
 panel.track=(panel.track+track+8)%8;
 if(mx>=0){
  if(my>=92&&my<140&&mx>=32&&mx<992)panel.track=(mx-32)/120;
  if(my>=174&&my<242&&mx>=32&&mx<992)locks.pos=(mx-32)/60;
  if(my>=270&&my<526&&mx>=32&&mx<992){
   int column=(mx-32)/480,x=(mx-32)%480;
   locks.param=4*column+(my-270)/64;
   if(x>=138&&x<=382)lock_set(((x-138)*127+122)/244);
  }
 }
 Lane *l=lock_lane();Hit *h=lock_hit();int j=locks.param;
 if(delta){
  uint8_t values[8];resolve_hit(l,h,values);
  int v=values[j];
  if(j>=6)v=(v/32)*32;
  if(!j&&chromatic_offset(h))v+=chromatic_offset(h);
  lock_set(v+(j>=6?(delta>0?32:-32):delta));
 }
 if(flags&1){h->vel=h->vel?0:105;edited=true;}
 if(flags&2){h->mask&=~(1u<<j);edited=true;}
 if(flags&4){rack.run=!rack.run;if(!rack.run)panel.record=false;edited=true;}
 locks.dirty=true;
}
unsigned lock_draw(void){
 int head=atomic_load(&playhead);
 if(locks.texture&&!locks.dirty&&head==locks.lastHead)return locks.texture;
 locks.dirty=false;locks.lastHead=head;
 static uint32_t pixels[1024*640];Canvas c={pixels,1024,640};
 uint32_t ink=rgb(0xf5edda),mint=rgb(0x85ebd0),dim=rgb(0x9fb5ba),gold=rgb(0xffb16f),bg=rgb(0x10191e),tile=rgb(0x203138);
 char buf[120];Lane*l=lock_lane();Hit*h=lock_hit();
 cv_clear(&c,bg);
 #define TX(x,y,s,t,k,a) cv_text(&c,t,x,y,s,k,a)
 TX(32,22,3,"PULSE",mint,0);TX(172,34,2,"STEP LOCKS",ink,0);
 snprintf(buf,sizeof buf,"%c   PAGE %d/%d   %d BPM   %s",'A'+rack.pattern,panel.page+1,rack.beat[rack.pattern].pages,rack.bpm,rack.run?"PLAYING":"STOPPED");
 TX(990,34,2,buf,rack.run?mint:dim,2);
 for(int i=0;i<8;i++){
  int x=32+120*i;bool chosen=i==panel.track;
  cv_rect(&c,x,92,115,48,chosen?mint:tile);
  snprintf(buf,sizeof buf,"%d %.6s",i+1,pulse_name(rack.beat[rack.pattern].lane[i].machine));
  TX(x+57,108,1,buf,chosen?bg:ink,1);
 }
 for(int i=0;i<16;i++){
  int x=32+60*i,t=panel.page*16+i;Hit*hit=l->step+t;
  bool on=hit->vel!=0;uint32_t fill=on?rgb(0x3d665f):i%4?tile:rgb(0x30434b);
  cv_rect(&c,x,174,54,68,fill);
  if(head==rack.pattern*64+t)cv_rect(&c,x,164,54,5,mint);
  if(i==locks.pos)for(int j=0;j<3;j++)cv_frame(&c,x+j,174+j,54-2*j,68-2*j,gold);
  snprintf(buf,sizeof buf,"%02d",t+1);TX(x+27,184,2,buf,on?ink:dim,1);
  if(hit->mask)cv_rect(&c,x+14,223,26,6,gold);
  else if(on)cv_disc(&c,x+27,226,4,mint);
 }
 uint8_t p[8];resolve_hit(l,h,p);
 for(int j=0;j<8;j++){
  int x=32+480*(j/4),y=270+64*(j%4);bool chosen=j==locks.param,locked=h->mask&(1u<<j);
  cv_rect(&c,x,y,474,58,chosen?rgb(0x344750):tile);
  if(chosen)cv_rect(&c,x,y,5,58,gold);
  TX(x+16,y+14,2,macro[j],locked?gold:ink,0);
  cv_rect(&c,x+138,y+25,244,8,bg);
  cv_rect(&c,x+138,y+25,244*p[j]/127,8,locked?gold:mint);
  cv_rect(&c,x+136+244*l->p[j]/127,y+19,3,20,dim);
  if(!j&&(h->mask&1)&&h->p[0]>=128)snprintf(buf,sizeof buf,"+%dST",chromatic_offset(h));
  else if(j>5)snprintf(buf,sizeof buf,"%dX",1+p[j]/32);
  else snprintf(buf,sizeof buf,"%d",p[j]);
  TX(x+458,y+14,2,buf,locked?gold:ink,2);
 }
 snprintf(buf,sizeof buf,"STEP %02d   %s   /   %s   %s",lock_index()+1,h->vel?"ON":"OFF",macro[locks.param],h->mask&(1<<locks.param)?"LOCKED":"TRACK VALUE");
 TX(32,540,1,buf,gold,0);const char*cmd[]={"HIT ON/OFF","REMOVE LOCK",rack.run?"STOP":"PLAY","CLOSE"};
 for(int i=0;i<4;i++){
  int x=504+i*122;cv_rect(&c,x,531,116,32,i==2?rgb(0x375d57):tile);
  TX(x+58,539,1,cmd[i],i==1?gold:ink,1);
 }
 TX(32,577,1,"D-PAD / ARROWS   STEP & PARAMETER      LT RT / - +   VALUE      LB RB / Q E   TRACK",ink,0);
 TX(32,604,1,"A / ENTER   HIT ON OFF      X / DELETE   REMOVE LOCK      Y / SPACE   PLAY      B / ESC   CLOSE",mint,0);
 #undef TX
 if(!locks.texture)locks.texture=gfx_tex_create(1024,640,pixels,false);
 else gfx_tex_update(locks.texture,1024,640,pixels);
 return locks.texture;
}
int lock_test(void){
 Rack original=rack;int failed=0;
 rack.pattern=2;panel.track=3;rack.beat[2].pages=4;lock_select(31,0);
 Lane *l=lock_lane();l->step[31]=(Hit){0};Hit other=l->step[30];uint8_t defaults[8],p[8];memcpy(defaults,l->p,8);
 beat_file(true);
 for(int j=0;j<8;j++){lock_select(31,j);lock_set(10+j);}
 publish_beat();resolve_hit(l,lock_hit(),p);
 for(int j=0;j<8;j++)failed+=p[j]!=10+j;
 failed+=!lock_hit()->vel||lock_hit()->mask!=255||memcmp(defaults,l->p,8)||memcmp(&other,&l->step[30],sizeof other);
 failed+=mail.beat[2].lane[3].step[31].mask!=255;
 lock_edit(0,0,0,0,2,-1,-1);
 resolve_hit(l,lock_hit(),p);failed+=p[7]!=defaults[7]||lock_hit()->mask!=127;
 lock_edit(1,1,1,0,0,-1,-1);failed+=lock_index()!=32||panel.track!=4||locks.param!=0;
 lock_edit(-1,0,-1,0,0,-1,-1);
 beat_file(true);memset(lock_hit(),0,sizeof(Hit));beat_file(false);
 failed+=lock_hit()->mask!=127||lock_hit()->p[3]!=13;
 rack=original;beat_file(true);panel.track=0;lock_select(0,0);
 fprintf(stderr,"Lock isolation, mailbox, page, track, removal and save reload failures=%d\n",failed);return failed;
}
