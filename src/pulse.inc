// Pulse: control thread owns the edit copy. A nonblocking mailbox publishes
// complete pattern changes to the mixer, which owns timing and voice state.
typedef struct { uint8_t vel,mask,p[8]; } Hit;
typedef struct { uint8_t p[8],machine; Hit step[64]; } Lane;
typedef struct { Lane lane[8]; uint8_t pages,swing; } Beat;
typedef struct { Beat beat[4]; int bpm,pattern; unsigned mute; bool run,chain,dry; } Rack;
static Rack rack,mail,seq;
static atomic_flag mailBusy=ATOMIC_FLAG_INIT;
static atomic_bool mailReady;
static atomic_int playhead=-1,manual[8];
static bool edited;
static void publish_beat(void){
	if(edited&&!atomic_flag_test_and_set(&mailBusy)){
		mail=rack;edited=false;atomic_store(&mailReady,true);
		atomic_flag_clear(&mailBusy);
	}
}
static void beat_file(bool save){
	char path[360];snprintf(path,sizeof path,"%s/pulse-v1.bin",W.dataDir);
	if(save){
		char tmp[380];snprintf(tmp,sizeof tmp,"%s.tmp",path);
		FILE *f=fopen(tmp,"wb");if(!f)return;
		bool ok=fwrite(rack.beat,sizeof rack.beat,1,f)==1;
		if(fclose(f)==0&&ok)rename(tmp,path);
		return;
	}
	FILE *f=fopen(path,"rb");if(!f)return;
	Beat b[4];bool ok=fread(b,sizeof b,1,f)==1;fclose(f);
	if(!ok)return;
	for(int i=0;i<4;i++){
		if(!b[i].pages||b[i].pages>4||b[i].swing>30)return;
		for(int k=0;k<8;k++){
			Lane *l=&b[i].lane[k];if(l->machine>15)return;
			for(int j=0;j<8;j++)if(l->p[j]>127)return;
			for(int t=0;t<64;t++){
				if(l->step[t].vel>127)return;
				for(int j=0;j<8;j++)if(l->step[t].p[j]>127)return;
			}
		}
	}
	memcpy(rack.beat,b,sizeof b);
}
static void pulse_init(void){
    mi_samples(W.dataDir);
	rack=(Rack){.bpm=120};
	for(int i=0;i<4;i++){
		Beat *b=rack.beat+i;b->pages=1;
		static const uint8_t decay[]={61,42,13,67,44,66,60,88};
		for(int k=0;k<8;k++)b->lane[k]=(Lane){.machine=k,.p={64,decay[k],48,53,95,127,0,0}};
	}
	// A starter rhythm on A. B through D are blank.
	for(int i=0;i<16;i++){
		Beat *b=rack.beat;
		if(i%4==0)b->lane[0].step[i].vel=116;
		if(i%8==4)b->lane[1].step[i].vel=104;
		if(i%2==0)b->lane[2].step[i].vel=i%4?96:56;
	}
	beat_file(false);edited=true;publish_beat();
}
static void resolve_hit(Lane *l,Hit *h,uint8_t *p){
	for(int j=0;j<8;j++)p[j]=(h->mask&(1<<j))?h->p[j]:l->p[j];
}
static void pulse_audio(int16_t *io,float *dry,int frames){
	static int pos=-1,pat,cycle;
	static double remaining;
	static float send=1;
	static unsigned seed=124389;
	static struct { int left,machine; double next,interval; float vel; uint8_t p[8]; } rpt[8];
	if(atomic_load(&mailReady)&&!atomic_flag_test_and_set(&mailBusy)){
		if(mail.pattern!=seq.pattern||mail.run!=seq.run||(seq.chain&&!mail.chain)){pos=-1;remaining=0;cycle=0;pat=mail.pattern;memset(rpt,0,sizeof rpt);}
		seq=mail;atomic_store(&mailReady,false);atomic_flag_clear(&mailBusy);
	}
	if(!seq.run)atomic_store(&playhead,-1);
	for(int i=0;i<frames;i+=16){
		bool tick=seq.run&&remaining<=0;
		double period=0;
		if(tick){
			if(++pos>=16*seq.beat[pat].pages){
				pos=0;cycle++;
				if(seq.chain)pat=(pat+1)%4;
			}
			period=480000.0/seq.bpm*(1+(pos%2?-1:1)*seq.beat[pat].swing*.01);
			remaining+=period;
			atomic_store(&playhead,pat*64+pos);
		}
		for(int k=0;k<8;k++){
			Lane *l=&seq.beat[pat].lane[k];
			if(tick){
				Hit *h=l->step+pos;
				rpt[k].left=0;
				if(h->vel&&!(seq.mute&(1<<k))){
					uint8_t *p=rpt[k].p;resolve_hit(l,h,p);
					seed=1664525u*seed+1013904223u;
					if((seed>>8)%127<p[5] && cycle%(1+p[7]/32)==0){
						rpt[k].left=1+p[6]/32;rpt[k].interval=period/rpt[k].left;
						rpt[k].next=0;rpt[k].vel=h->vel/127.f;rpt[k].machine=l->machine;
					}
				}
			}
			if(rpt[k].left&&rpt[k].next<=0){
				if(!(seq.mute&(1<<k)))mi_drum_hit(k,rpt[k].machine,rpt[k].p,rpt[k].vel);
				rpt[k].left--;rpt[k].next+=rpt[k].interval;
			}
			if(rpt[k].left)rpt[k].next-=16;
			int v=atomic_exchange(manual+k,0);
			if(v){
				Lane *m=&seq.beat[seq.pattern].lane[k];
				uint8_t p[8];memcpy(p,m->p,8);p[0]=(v>>8)&127;
				mi_drum_hit(k,m->machine,p,(v&127)/127.f);
			}
		}
		if(seq.run)remaining-=16;
		float mix[32];mi_drum_block(mix);
		for(int j=0;j<32;j++){
			if(!(j&1))send=clampf(send+(seq.dry?-1:1)/320.f,0,1);
			int n=2*i+j;
			io[n]=(int16_t)clampf(io[n]+mix[j]*send,-32768,32767);
			dry[n]+=mix[j]*(1-send);
		}
	}
}
