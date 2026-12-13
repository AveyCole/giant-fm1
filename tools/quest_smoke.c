// Offscreen Quest checks. Link against the arm64 app library, EGL, GLESv3 and libm. No audio device is opened.
#include <EGL/egl.h>
#include <GLES3/gl3.h>
#include <stdio.h>
#include "gfx.h"
#include "room.h"
#include "world.h"
#include "mi.h"
#include "output_guard.h"
#include <assert.h>
#include <stdlib.h>
// Test-only translation unit can inspect individual contacts without exporting a debug API.
#include "../src/world.c"
static void ball_tick(float t){
	Haptic hap[2]={0}; W.clock+=t; balls_update(t,hap);
}
static void interactions(void){
	Haptic hap[2]={0};
	memset(W.hands,0,sizeof W.hands);
	HandIn *h=W.hands;
	h->valid=true;h->aimRot=h->gripRot=qident(); h->gripPos=v3(0,1.25f,.45f);
	Ball *b=W.balls; b->p=finger(h);
	ball_grab(0,0);
	for(int i=0;i<6;i++){h->gripPos.x+=.025f;ball_tick(.0125f);}
	W.laserKind[0]=LZ_ZONE;
	ball_release(0,.0125f);assert(b->state==BALL_THROWN&&b->hv.x>.9f);
	ball_grab(0,0);ball_release(0,.0125f);assert(b->state==BALL_FLY&&b->toZone);
	W.laserKind[0]=LZ_NONE; ball_grab(0,0);ball_release(0,.0125f);assert(b->state==BALL_THROWN);
	h->valid=false;ball_tick(.0125f);
	for(int mode=0;mode<3;mode++){
		h->gripPos=v3(0,0,0);h->valid=true;h->tracked=mode==1;W.empty[0]=mode!=2;
		V3 at=v3(.25f,1.44f,.34f);
		*b=(Ball){.state=BALL_THROWN,.p=at};
		for(int j=0;j<5;j++){
			V3 pt=vadd(at,v3(-.105f+.025f*j,0,0));
			if(mode==0)h->gripPos=pt;
			if(mode==1)h->joint[10]=pt;
			if(mode==2)W.head[0][0]=pt;
			ball_tick(.0125f);
		}
		printf("contact %d speed %f\n",mode,b->hv.x);assert(b->hv.x>1);
		h->valid=false;ball_tick(.0125f);
	}
	*b=(Ball){.state=BALL_THROWN,.p={0,1.2f,.35f},.hv={4,0,0}};
	b[1]=(Ball){.state=BALL_THROWN,.p={.08f,1.2f,.35f}};
	ball_tick(1.f/36);assert(b[1].hv.x>2);
	b[1]=(Ball){0};
	*b=(Ball){.state=BALL_THROWN,.p=pc_w(v3(.1f,.78f,.32f)),.hv={0,-2,0}};
	ball_tick(.02f);assert(b->hv.y>0);
	puts("Throw, aim, drop, palm, fingertip, mallet, ball pair and desk passed");
	for(int sc=0;sc<5;sc++){
		W.set[SET_SCALE]=sc;
		for(int k=0;k<FM1_KEYS;k++){
			int m=scale_key(k);assert(m>=0&&m<FM1_KEYS&&(SCALE_MASK[sc]&(1<<((m+5)%12))));
		}
	}
	set_defaults();
	for(int gate=5;gate<=100;gate+=95){
		W.set[SET_GATE]=gate;
		toy_key(5,87);assert(fabsf(W.ballKeyT[5]-gate*.01f)<.0001f);
		toys_home();assert(!(W.keyBy[5]&BALL_KEYBIT));
	}
	for(int sy=1;sy<=5;sy++)for(int t=40;t<=240;t+=100)for(int g=25;g<=200;g+=175){
		W.set[SET_SYNC]=sy;W.set[SET_TEMPO]=t;W.set[SET_GRAVITY]=g;
		world_debug_balls(-1);
		for(int i=0;i<80&&!b->land;i++)ball_tick(1.f/72);
		assert(b->land>W.clock);
		double due=b->land,grid=SYNC_DIV[sy]*set_bar();
		assert(fabs(due/grid-round(due/grid))<.0001);
		while(W.clock<due){
			assert(b->land==due && to_dev(b->p).y<KEY_TOP+1.01f);
			ball_tick(1.f/72);
		}
		assert(b->land>due);
	}
	set_defaults();
	for(int decay=50;decay<=100;decay+=50){
		W.set[SET_BOUNCE]=decay;world_debug_balls(-1);
		for(int j=0;j<360;j++)ball_tick(1.f/72);
		assert((b->apex<.004f)==(decay==50));
	}
	toys_home();
	puts("Scale, gate, clear, bounce and 30 clock/gravity cases passed");

	for(int pass=0;pass<2;pass++){
		memset(IN.keyLit,0,sizeof IN.keyLit);
		float r=pass?TIP_R:.008f;
		V3 a=v3(-.42f,BED_TOP+.016f+r,.15f);
		bed_sweep(0,vadd(a,v3(0,.08f,0)),a,.0125f,r,hap);
		for(int j=0;j<4;j++){
			V3 next=vadd(a,v3(.21f,0,0));
			bed_sweep(0,a,next,.0125f,r,hap);a=next;
		}
		for(int i=0;i<25;i++)if(!bed_black(i))assert(IN.keyLit[i]>0);
		bed_sweep(8,a,a,.0125f,r,hap+1);
		bed_release(0);assert(IN.keyDown[24]);
		bed_sweep(8,a,vadd(a,v3(0,.12f,0)),.0125f,r,hap+1);
		for(int i=0;i<25;i++)assert(!IN.keyDown[i]);
	}
	puts("Meridian full sweep and overlapping two-hand release passed");
}
static HandIn hands[2];
static Haptic buzzes[2];
static V3 head={0,1.6f,0};
static void tick(void){world_update(1.f/80,hands,head,qident(),buzzes);}
static void reach(V3 target,float amount,int pinch){
	V3 pos; Q4 q;world_rig(&pos,&q);
	HandIn *h=hands;
	h->valid=true; h->tracked=pinch; h->gripRot=h->aimRot=qident();
	V3 at=qrot(qconj(q),vsub(target,pos));
	h->aimPos=h->gripPos=vsub(at,v3(.024f,-.013f,-.088f));
	for(int j=0;j<26;j++)h->joint[j]=at;
	h->trigger=amount;tick();
}
static void short_note(void){
	int16_t audio[2048]={0};
	mi_bed_params(0,.5,.5,.5,.5,.5);
	mi_bed_note(12,60,1);mi_bed_off(12);world_audio(audio,1024);
	int peak=0;
	for(int i=0;i<2048;i++)if(abs(audio[i])>peak)peak=abs(audio[i]);
	printf("Single-callback glissando peak %d\n",peak);assert(peak>100&&peak<=16384);
}
static void move_checks(void){
	memset(hands,0,sizeof hands);
	tick();recentre(head,qident());
	HandIn *h=hands;
	h->valid=h->tracked=true;
	h->gripRot=qaxis(v3(0,0,1),M_PI); h->aimRot=qident();
	h->aimPos=h->gripPos=v3(-.30f,1.27f,-.26f);
	for(int j=0;j<26;j++)h->joint[j]=h->gripPos;
	for(int i=0;i<24;i++)tick();
	assert(PM.hand==0 && PM.show>.8f);
	V3 origin=W.rigPos;
	h->trigger=1;tick();assert(MOVE[0].walk);
	h->joint[0].x+=.11f;
	for(int i=0;i<20;i++)tick();
	assert(W.rigPos.x-origin.x>.18f);
	h->trigger=0;tick();assert(!MOVE[0].walk);
	origin=W.rigPos;tick();assert(vlen(vsub(W.rigPos,origin))<.001f);
	h->gripRot=qident();h->aimRot=qmul(qaxis(v3(0,1,0),1.57f),qaxis(v3(1,0,0),-.86f));
	tick();
	h->trigger=1;
	for(int i=0;i<20;i++)tick();
	assert(TELE[0].on&&TELE[0].ok);
	h->valid=false;tick();assert(vlen(vsub(W.rigPos,origin))<.001f);
	h->trigger=0;h->valid=true;tick();h->trigger=1;
	for(int i=0;i<20;i++)tick();
	h->trigger=0;tick();assert(W.rigPos.x-origin.x<-.8f);
	h->gripRot=qaxis(v3(0,0,1),M_PI);
	for(int i=0;i<22;i++)tick();
	V3 pt=vadd(PM.c,qrot(PM.q,v3((PM_TURNL-(PM_N-1)*.5f)*(PM_BW+.006f),0,0)));
	hands[1]=*h;hands[1].gripRot=qident();hands[1].joint[10]=vsub(pt,W.rigPos);
	float old=W.rigYaw;tick();assert(fabsf(W.rigYaw-old)>.5f);
	memset(hands,0,sizeof hands);tick();recentre(head,qident());
	puts("Hand-only walk, stop, teleport, tracking loss cancel and palm turn passed");
}
static void tube_checks(void){
	assert(tubeGlass[room_get_env()]>0&&sleeve>0);
	float worst=1;
	for(int i=0;i<=600;i++){
		float u=(.203f+(tubeLen-.466f)*i/600.f)/tubeLen;
		V3 p=tube_at(u,NULL);
		Q4 q=tube_rotation(u);
		if(i==0)assert(qrot(q,v3(0,1,0)).y>.99f);
		// Check the full cartridge including its label, and the two rubber seals.
		for(int j=0;j<40;j++){
			float ang=j*6.2831853f/16;
			V3 local=j<8?v3(j&1?.132f:-.132f,j&2?.16f:-.16f,j&4?.029f:-.029f):
			             v3(.174f*cosf(ang),j<24?.1175f:-.1175f,.174f*sinf(ang));
			V3 pt=vadd(p,qrot(q,local));
			float near=10;
			for(int k=1;k<TUBE_N;k++){
				V3 a=tubeP[k-1],d=vsub(tubeP[k],a);
				float phase=clampf(vdot(vsub(pt,a),d)/vdot(d,d),0,1);
				near=fminf(near,vlen(vsub(pt,vadd(a,vmul(d,phase)))));
			}
			worst=fminf(worst,TUBE_R*cosf(M_PI/SIDES)-near);
		}
	}
	printf("Room %d swept cartridge and seal clearance %.1f mm\n",room_get_env(),1000*worst);
	assert(worst>.010f);
}
// A temporary stereo fixture with opposite polarities would cancel on downmix.
#include <unistd.h>
static void wav_copy(const char *src,const char *dst){
    FILE *in=fopen(src,"rb"),*out=fopen(dst,"wb");assert(in&&out);
    char buf[1024];size_t n;
    while((n=fread(buf,1,sizeof buf,in)))assert(fwrite(buf,1,n,out)==n);
    fclose(in);fclose(out);
}
static void wav_checks(void){
    char dir[]="/data/local/tmp/gfm_wav_XXXXXX";assert(mkdtemp(dir));
    mi_samples(dir);
    char path[160];snprintf(path,sizeof path,"%s/Pulse/1.wav",dir);
    const unsigned char header[44]={
        'R','I','F','F',36,32,0,0,'W','A','V','E','f','m','t',' ',16,0,0,0,
        1,0,2,0,0,125,0,0,0,244,1,0,4,0,16,0,'d','a','t','a',0,32,0,0};
    FILE *f=fopen(path,"wb");assert(f);
    fwrite(header,1,44,f);fflush(f);
    mi_samples(dir);assert(!mi_has_sample(0)); // truncated
    for(int i=0;i<2048;i++){
        int16_t pair[2]={12000*sinf(i*.09817477f),0};
        fwrite(pair,sizeof pair,1,f);
    }
    fclose(f);mi_samples(dir);assert(mi_has_sample(0)&&!mi_has_sample(1));
    uint8_t param[8]={64,127,48,53,127,127};
    float out[32];
    for(int pass=0;pass<3;pass++){
        mix_set(4,pass==2?-40:0);
        for(int j=0;j<12000;j++)mi_drum_block(out);
        param[0]=pass==1?96:64;
        mi_drum_hit(0,8,param,1);
        int crosses=0;float last=0,peak=0;
        for(int j=0;j<48;j++){
            mi_drum_block(out);
            for(int n=0;n<32;n+=2){
                if(last<=0&&out[n]>0)crosses++;
                assert(fabsf(out[n+1])<.01f);last=out[n];peak=fmaxf(peak,fabsf(last));
            }
        }
        if(pass==2)assert(peak==0);
        else {assert(peak>3000&&peak<4000);assert(abs(crosses-(pass?24:12))<=2);}
    }
    mix_set(4,5);
    char extra[160],saved[sizeof W.dataDir];strcpy(saved,W.dataDir);strcpy(W.dataDir,dir);
    const char *files[]={"Brick.WAV","Dusty Rim.wav","Fuzz.wav","Wood hit.wav","Amber.wav"};
    for(int i=0;i<4;i++){
        snprintf(extra,sizeof extra,"%s/Pulse/%s",dir,files[i]);wav_copy(path,extra);
    }
    mi_samples(dir);assert(mi_sample_count()==5);
    rack.pattern=panel.track=wavPage=0;panel.held[0]=panel.held[1]=-1;
    Haptic hp={0};
    V3 taps[]={wav_point(.27f,-.15f,.01f),wav_point(0,.09f,.01f)};
    for(int i=0;i<2;i++){
        assert(pulse_grip(0,true,true,taps[i],&hp));
        assert(pulse_grip(0,false,false,taps[i],&hp));
    }
    Lane *lane=rack.beat[0].lane;
    assert(!strcmp(mi_sample_name(lane->machine-8),"Wood hit.wav"));
    assert((atomic_load(manual)>>16)==lane->machine+1);
    lane[1].machine=9;beat_file(true);
    snprintf(extra,sizeof extra,"%s/Pulse/%s",dir,files[4]);wav_copy(path,extra);
    mi_samples(dir);beat_file(false);
    assert(!strcmp(mi_sample_name(lane->machine-8),"Wood hit.wav"));
    assert(!strcmp(mi_sample_name(lane[1].machine-8),"Brick.WAV"));
    wav_action(WAV_RESET,lane);assert(lane->machine==0);
    for(int i=0;i<5;i++){
        snprintf(extra,sizeof extra,"%s/Pulse/%s",dir,files[i]);unlink(extra);
    }
    mi_samples(dir);beat_file(false);
    assert(!mi_has_sample(lane->machine-8)&&!strcmp(mi_sample_name(lane->machine-8),"Wood hit.wav"));
    snprintf(extra,sizeof extra,"%s/pulse-v2.bin",dir);unlink(extra);
    // Eight voices at real-time speed, 6 seconds of stereo 24-bit / 96k.
    unsigned char hdr[44];memcpy(hdr,header,44);
    uint32_t bytes=96000*6*6,riff=36+bytes,rate=96000,bps=rate*6;
    memcpy(hdr+4,&riff,4);memcpy(hdr+24,&rate,4);memcpy(hdr+28,&bps,4);
    hdr[32]=6;hdr[34]=24;memcpy(hdr+40,&bytes,4);
    f=fopen(path,"wb");assert(f);fwrite(hdr,1,44,f);
    unsigned char data[960*6];
    for(int i=0;i<960;i++){
        int x=4000000*sinf(i*2*M_PI/96),y=-x;
        memcpy(data+i*6,&x,3);memcpy(data+i*6+3,&y,3);
    }
    for(int i=0;i<600;i++)fwrite(data,1,sizeof data,f);
    fclose(f);mi_samples(dir);assert(mi_has_sample(0));
    param[0]=64;mix_set(4,0);
    for(int i=0;i<8;i++)mi_drum_hit(i,8,param,.1f);
    for(int t=0;t<610;t++){
        float peak=0;
        for(int j=0;j<20;j++){
            mi_drum_block(out);
            for(int a=0;a<32;a+=2){
                assert(fabsf(out[a]+out[a+1])<.1f);
                peak=fmaxf(peak,fabsf(out[a]));
            }
        }
        if(t>5&&t<599)assert(peak>3400&&peak<4000);
        if(t>601)assert(!peak);
        usleep(10000);
    }
    puts("Eight 96 kHz 24-bit stereo voices reached six seconds and ended cleanly");
    strcpy(W.dataDir,saved);mi_samples(W.dataDir);
    puts("Pulse file pages, preview, independent tracks, reorder, synth reset and missing WAV passed");
    unlink(path);snprintf(path,sizeof path,"%s/Pulse",dir);rmdir(path);rmdir(dir);
    puts("Pulse WAV truncation, stereo, octave and mute passed");
}
static void pulse_checks(void){
 Haptic hp={0};int16_t io[512];float dry[512];int peak=0;
 assert(panel.pads);
 panel.track=5;
 for(int i=0;i<16;i++){
  V3 key=pulse_world(pulse_key(i));
  assert(pulse_grip(0,true,true,key,&hp));
  pulse_grip(0,false,false,key,&hp);
  assert(panel.track==5 && (atomic_exchange(manual+5,0)>>8)==128+i);
 }
 panel.track=0;pulse_action(0,P_PADS,&hp);assert(!panel.pads);
 V3 step=pulse_world(pulse_key(3)),dial=pulse_world(pulse_key(24));
 pulse_grip(0,true,true,step,&hp);pulse_grip(1,true,true,dial,&hp);
 pulse_grip(1,true,false,pulse_world(vadd(pulse_key(24),v3(.05f,0,0))),&hp);
 pulse_grip(1,false,false,dial,&hp);pulse_grip(0,false,false,step,&hp);
 Lane *l=rack.beat[0].lane;
 assert(l->step[3].mask==1&&l->step[3].p[0]>64&&l->step[3].vel&&l->p[0]==64);
 pulse_grip(0,true,true,step,&hp);pulse_action(1,P_CLEAR,&hp);pulse_grip(0,false,false,step,&hp);
 assert(!l->step[3].mask&&l->step[3].vel);
 l->step[3].vel=0;
 rack.run=true;rack.chain=true;edited=true;publish_beat();
 for(int i=0;i<256;i++){
  memset(io,0,sizeof io);memset(dry,0,sizeof dry);
  pulse_audio(io,dry,256);
  for(int j=0;j<512;j++)if(abs(io[j])>peak)peak=abs(io[j]);
 }
 printf("Pulse locked step, clear, pattern chain, peak %d head %d\n",peak,atomic_load(&playhead));
 assert(peak>500&&atomic_load(&playhead)==64);
 rack.run=false;rack.chain=false;rack.dry=true;edited=true;publish_beat();
 for(int k=0;k<8;k++){
  pulse_pad(k+16,116);float max=0;
  for(int j=0;j<100;j++){
   memset(io,0,sizeof io);memset(dry,0,sizeof dry);pulse_audio(io,dry,256);
   for(int a=0;a<512;a++){max=fmaxf(max,fabsf(dry[a]));if(j>2)assert(!io[a]);}
  }
  assert(max>100);
 }
 rack.dry=false;edited=true;publish_beat();puts("Pulse pads and independent FX bypass passed");
}
static void equipment_checks(void){
	for(int k=0;k<5;k++)for(int mode=0;mode<2;mode++){
		V3 plug=patch_tip(k);
		reach(plug,0,mode);reach(plug,1,mode);reach(plug,1,mode);
		assert(direct[k]==!mode && standMove.hand<0);
		reach(plug,0,mode);
	}
	puts("All five patch connections and release passed");
	memset(hands,0,sizeof hands);tick();
	V3 start=IN.pos[IN_SWARM];
	for(int k=0;k<MOVE_COUNT;k++){
		if(k==IN_SWARM)continue;
		V3 orig=stand_pos(k),offset=v3(0,0,0);
		for(int axis=0;axis<4;axis++){
			offset=qrot(stand_rot(k),v3(axis<2?(axis?-.24f:.24f):0,0,axis>=2?(axis==2?.24f:-.24f):0));
			if(stand_fits(k,vadd(orig,offset)))break;
		}
		printf("Stand %d fit %d at %.2f %.2f heading %.2f\n",k,stand_fits(k,orig),orig.x,orig.z,stand_yaw(k));fflush(stdout);
        assert(stand_fits(k,vadd(orig,offset)));
		V3 grip=k==0?v3(.33f,.724f,.223f):k==1?v3(.56f,.69f,0):k==IN_CUT?v3(.35f,.763f,.325f):k==IN_DRUM?v3(.35f,.786f,.30f):v3(.35f,.365f,.185f);
		V3 pt=vadd(orig,qrot(stand_rot(k),grip));
		reach(pt,0,1);reach(pt,1,1);assert(standMove.hand==0&&standMove.kind==k);
		for(int j=0;j<14;j++)reach(vadd(pt,offset),1,1);
		reach(vadd(pt,offset),0,1);assert(vlen(vsub(stand_pos(k),vadd(orig,offset)))<.01f);
		stand_set(k,orig);standMove.custom[0][k]=false;
	}
	for(int k=0;k<MOVE_COUNT;k++){
        float yaw=stand_yaw(k);V3 startP=stand_pos(k),target=startP;
        V3 local=k==IN_CUT?v3(.35f,.763f,.325f):k==IN_DRUM?v3(.35f,.786f,.30f):k==IN_LOOM?v3(.56f,.69f,0):k==IN_BED?v3(.33f,.724f,.223f):k==IN_SWARM?v3(.13f,.05f,0):v3(.35f,.365f,.185f);
        V3 pt=vadd(startP,qrot(stand_rot(k),local));
        bool valid=false;float angle=.34f;
        for(int j=0;j<96&&!valid;j++){
            angle=j%2?.34f:-.34f;stand_turn(k,yaw+angle);
            target=vadd(startP,v3((j/24)*.13f*cosf((j/2)*.524f),0,(j/24)*.13f*sinf((j/2)*.524f)));
            valid=stand_fits(k,target);
        }
        stand_turn(k,yaw);assert(valid);
        reach(pt,0,1);reach(pt,1,1);assert(standMove.hand==0);
        Q4 delta=qaxis(v3(0,1,0),angle);
        W.hands[0].gripRot=qmul(delta,standMove.gripStart);
        V3 dest=vsub(target,qrot(delta,standMove.offset));
        move_stand(0,dest,true,.016f,buzzes);
        assert(standMove.valid&&fabsf(stand_yaw(k)-yaw-angle)<.001f);
        move_stand(0,v3(100,0,100),true,.016f,buzzes);
        assert(!standMove.valid);move_stand(0,dest,false,.016f,buzzes);
        assert(vlen(vsub(stand_pos(k),target))<.002f&&fabsf(stand_yaw(k)-yaw-angle)<.001f);
        stand_turn(k,yaw);stand_set(k,startP);standMove.custom[room_get_env()][k]=false;
        reach(pt,0,1);printf("Pivot and invalid release passed on stand %d\n",k);
    }
    puts("Meridian, Loom and pedalboard relocation passed");
	for(int mode=0;mode<2;mode++){
		V3 base=IN.pos[IN_SWARM],at=vadd(base,v3(.13f,mode?.84f:.05f,0));
		reach(at,0,mode);reach(at,1,mode);
		assert(standMove.hand==0);
		at.x+=mode?-.37f:.37f;at.y+=.10f;
		for(int i=0;i<16;i++)reach(at,1,mode);
		assert(IN.pos[IN_SWARM].y>.06f);
		reach(at,0,mode);
		assert(standMove.hand==-1&&IN.pos[IN_SWARM].y==0);
		assert(fabsf(IN.pos[IN_SWARM].x-base.x)>.30f);
	}
	assert(vlen(vsub(start,IN.pos[IN_SWARM]))<.02f);
	V3 at=vadd(start,v3(.17f,.05f,0));
	reach(at,0,1);reach(at,1,1);at.x+=9;reach(at,1,1);
	assert(!standMove.valid);reach(at,0,1);
	assert(vlen(vsub(start,IN.pos[IN_SWARM]))<.02f);
	memset(hands,0,sizeof hands);tick();
	for(int b=0;b<2;b++)for(int k=0;k<AL_COUNT;k++){
		V3 on=v3((67+111*k-512)/1100.f,(208-200-168*b)/1100.f,0);
		assert(loop_pick(on)==b*32+k);
		int kind=0,id=-1;float best=2;
		pb_laser(loop_at(vadd(on,v3(0,0,.5f))),qrot(loop_rot(),v3(0,0,-1)),&best,&kind,&id);
		assert(kind==LZ_PEDAL&&id==300+b*32+k);
	}
	int16_t mix[512]={0};LoopView v;
	V3 pt=v3(-445.f/1100,8.f/1100,0);
	W.empty[0]=true;
	PB.prevTip[0]=loop_at(vadd(pt,v3(0,0,.1f)));
	loop_touch(0,loop_at(pt),buzzes);
	agent_process(mix,256);agent_view(0,&v);assert(v.state==AL_RECORDING);
	for(int i=0;i<60;i++)agent_process(mix,256);
	agent_cmd(0,AL_REC);agent_process(mix,256);
	V3 handle=loop_at(v3((217-512)/1100.f,86/1100.f,.012f));
	reach(handle,0,1);reach(handle,1,1);assert(edit.hand==0);
	handle=vadd(handle,qrot(loop_rot(),v3(.15f,0,0)));
	reach(handle,1,1);reach(handle,0,1);agent_process(mix,256);agent_view(0,&v);
	assert(v.start>3000&&v.start<5000&&v.end==v.frames);
	agent_cmd(0,AL_CLEAR);agent_process(mix,256);
	W.panelOpen=true;
	for(int j=0;j<25;j++)tick();
	V3 dial=dial_world(SET_TEMPO);
	reach(dial,0,1);reach(dial,1,1);
	assert(W.grabDial[0]==SET_TEMPO);
	dial.y+=.045f;reach(dial,1,1);assert(W.set[SET_TEMPO]>120);
	reach(dial,0,1);W.panelOpen=false;set_defaults();
	memset(hands,0,sizeof hands);tick();
	puts("Swarm base, rim, invalid drop, looper panel, toy dial passed");
}
static void test_delivery(void){
	// The first bundled cartridge is Faded Signal, loaded from the test library path.
	world_debug_insert(0);
	for(int j=0;j<520;j++){tick();if(CAP.state==CAP_IDLE&&W.fw)break;}
	assert(W.fw&&W.insertedCart==0&&CAP.state==CAP_IDLE);
	int16_t pcm[800];int peak=0;
	for(int j=0;j<160;j++){
		if(j==60)toy_key(13,110);
		tick();world_audio(pcm,400);
		if(j>=60)for(int k=0;k<800;k++)if(abs(pcm[k])>peak)peak=abs(pcm[k]);
	}
	printf("Docked Faded Signal toy note peak %d\n",peak);assert(peak>1000&&peak<=16384);
	send_back(0);
	for(int j=0;j<620;j++){tick();if(CAP.state==CAP_IDLE&&W.carts[0].state==CART_SHELF)break;}
	assert(!W.fw&&CAP.state==CAP_IDLE&&W.carts[0].state==CART_SHELF);
	puts("Delivery, playback, return and stow passed");
}
static void stress(void){
	static int16_t pcm[16384];
	OutputGuard g={.gain=1,.limit=1};
	int peak=0;
	for(int i=0;i<16000;i++)pcm[i]=(i&2)?32767:-32768;
	guard_process(&g,pcm,8000);
	for(int i=0;i<16000;i++)if(abs(pcm[i])>peak)peak=abs(pcm[i]);
	printf("Alternating full scale burst peak %d\n",peak);assert(peak<2000);
	for(int i=0;i<16000;i++)pcm[i]=rand()%65536-32768;
	guard_process(&g,pcm,8000);
	for(int i=0;i<16000;i++)assert(abs(pcm[i])<=16384);
	OutputGuard clean={.gain=1,.limit=1};
	for(int i=0;i<8000;i++)pcm[i*2]=pcm[i*2+1]=3000*sinf(i*.11f);
	guard_process(&clean,pcm,8000);
	for(int i=64;i<8000;i++)assert(pcm[2*i]==(int16_t)(3000*sinf((i-64)*.11f)));
	peak=0;
	for(int j=0;j<240;j++){
		mi_bed_params(j%24,.48,.53,.4,.56,.4);mi_loom_params(j%6,.65,.58,.7,4);
		mi_bed_note(j%25,45+j%25,1);
		mi_loom_strike(42+j%17,.46,1);
		int n=1+rand()%4096;
		pcm[n*2]=12345;
		world_audio(pcm,n);assert(pcm[2*n]==12345);
		for(int i=0;i<2*n;i++)if(abs(pcm[i])>peak)peak=abs(pcm[i]);
		mi_bed_off(j%25);
	}
	printf("Mixed instruments peak %d\n",peak);assert(peak>0&&peak<=16384);
}
static void chop_checks(void){
    int16_t raw[512];
    for(int i=0;i<2;i++){
        assert(agent_cmd(i,AL_REC));
        for(int k=0;k<200;k++){
            for(int j=0;j<256;j++){
                float t=(k*256+j)/32000.f;
                raw[2*j]=17000*sinf(6.283185f*220*t)*expf(-8*fmodf(t,.2f));
                raw[2*j+1]=-raw[2*j];
            }
            agent_process(raw,256);
        }
        agent_cmd(i,AL_REC);agent_process(raw,256);
        agent_trim(i,1600,49600);agent_process(raw,256);
        panel.track=4+i;transfer_clip(i,false,false,true);agent_process(raw,256);
        for(int j=0;j<2000&&sendLoop.state;j++){usleep(1000);poll_loop_send(.001f);}
        assert(mi_has_sample(rack.beat[0].lane[4+i].machine-8));
        chop_button(i);agent_process(raw,256);
        for(int j=0;j<2000&&sendLoop.state;j++){usleep(1000);poll_loop_send(.001f);}
        assert(boardCut.frames==48000&&boardCut.bank==i);
        agent_cmd(i,AL_CLEAR);agent_process(raw,256);
    }
    Haptic toolBuzz={0};V3 grip=in_w(IN_CUT,toolHome);
    assert(chop_grip(0,true,true,grip,&toolBuzz));
    V3 contact=in_w(IN_CUT,v3(0,1.05f,0));
    for(int k=0;k<5;k++)assert(chop_grip(0,true,false,contact,&toolBuzz));
    assert(boardCut.list.count==2&&boardCut.list.part[0].b==24000);
    chop_grip(0,false,false,contact,&toolBuzz);assert(boardCut.hand==-1);
    assert(cut_split(0,.5f));assert(cut_split(2,.5f));
    chop_button(3);Haptic hp={0};W.hands[0].valid=true;
    V3 p=in_w(IN_CUT,v3(-.4f,.94f,0)),q=in_w(IN_CUT,v3(.4f,.94f,0));
    assert(chop_grip(0,true,true,p,&hp));
    assert(chop_grip(0,true,false,q,&hp));assert(chop_grip(0,false,false,q,&hp));
    assert(boardCut.list.part[3].a==0);
    chop_button(4);assert(boardCut.list.part[0].a==0);
    cut_move(2);chop_button(6);memset(raw,0,sizeof raw);cut_audio(raw,256);
    assert(audition.head==12256&&raw[400]!=0);
    chop_button(7);cut_audio(raw,256);assert(audition.head==-1);
    for(int key=8;key<=9;key++){
        int prev=mi_sample_count();chop_button(key);
        for(int j=0;j<2000&&sendLoop.state;j++){usleep(1000);poll_loop_send(.001f);}
        assert(mi_sample_count()==prev+1);
        assert(rack.beat[0].lane[5].machine==8+prev);
    }
    V3 eye=in_w(IN_CUT,v3(0,1.86f,.72f));
    Q4 view=qmul(IN.q[IN_CUT],qaxis(v3(1,0,0),-.927f));
    glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
    gfx_begin_eye(mfrustum(-.62,.62,-.3875,.3875,.025,65),mview(eye,view),eye);
    room_draw();chop_draw();draw_grips();
    static unsigned char pix[800*500*4];glReadPixels(0,0,800,500,GL_RGBA,GL_UNSIGNED_BYTE,pix);
    FILE *proof=fopen("/data/local/tmp/splice/check.rgba","wb");if(proof){fwrite(pix,sizeof pix,1,proof);fclose(proof);}
    puts("Bank A/B, trim, load, split, lift, reorder, undo, loop, stop and both Pulse exports passed");
}
int main(){
 setbuf(stdout,NULL);
 EGLDisplay d=eglGetDisplay(EGL_DEFAULT_DISPLAY);eglInitialize(d,0,0);
 EGLint a[]={EGL_SURFACE_TYPE,EGL_PBUFFER_BIT,EGL_RENDERABLE_TYPE,EGL_OPENGL_ES3_BIT,EGL_RED_SIZE,8,EGL_DEPTH_SIZE,24,EGL_NONE},n;
 EGLConfig cfg;eglChooseConfig(d,a,&cfg,1,&n);
 EGLint b[]={EGL_WIDTH,800,EGL_HEIGHT,500,EGL_NONE},c[]={EGL_CONTEXT_CLIENT_VERSION,3,EGL_NONE};
 EGLSurface s=eglCreatePbufferSurface(d,cfg,b);
 EGLContext ctx=eglCreateContext(d,cfg,EGL_NO_CONTEXT,c);
 if(!eglMakeCurrent(d,s,s,ctx)||!gfx_init())return 1;
 glViewport(0,0,800,500);gfx_set_encode(1);world_init("/data/local/tmp/gfm_scene");

 tick();
 if(getenv("SPLICE_TEST")){chop_checks();return 0;}
	mi_route(3,0);
	int16_t check[256];float dry[256];
	int prev=8000;
	for(int i=0;i<4;i++){
		for(int j=0;j<256;j++)check[j]=8000;
		mi_split(check,128,dry);
		for(int j=0;j<256;j+=2){
			assert(abs(check[j]-prev)<30 && fabsf(dry[j]+check[j]-8000)<2);
			prev=check[j];
		}
	}
	assert(prev==0);mi_route(3,1);
	puts("FX send fade and dry sum passed");
 for(int i=0;i<2;i++){
	V3 knob=world_target(TGT_ENCODER,0);
	reach(knob,0,i);reach(knob,1,i);assert(buzzes[0].amp>0);
	reach(vadd(knob,v3(0,.045f,0)),1,i);assert(buzzes[0].amp>0);
	reach(knob,0,i);
	V3 thread=v3(2.38f,1.35f,2.26f+.0425f);
	reach(thread,0,i);reach(thread,1,i);assert(buzzes[0].amp>0);
	thread.x-=.07f;reach(thread,1,i);reach(thread,0,i);assert(buzzes[0].amp>0);
	V3 slider=v3(2.295f,.822f,2.26f-.375f);
	reach(slider,0,i);reach(slider,1,i);assert(buzzes[0].amp>0);
	slider.z+=.066f;reach(slider,1,i);assert(buzzes[0].amp>0);reach(slider,0,i);
	V3 bed=v3(-2.03f,.91f,1.89f);
	reach(bed,0,i);reach(bed,1,i);assert(buzzes[0].amp>0);
	bed.y+=.05f;reach(bed,1,i);assert(buzzes[0].amp>0);reach(bed,0,i);
	printf("Interaction checks passed, pinch %d\n",i);
 }
 memset(hands,0,sizeof hands);
 test_delivery();
 short_note();
 for(int i=0;i<9;i++){
    int k=mix_channel(i),old=mixDB[k];
    V3 from=mix_point(i,0,mix_y(k),.024f),to=mix_point(i,0,-.108f,.024f);
    reach(from,0,i%2);reach(from,1,i%2);assert(mixHeld[0]==i);
    reach(to,1,i%2);assert(mixDB[k]==-40);
    reach(to,0,i%2);assert(mixHeld[0]<0);mix_set(k,old);
 }
 printf("Mixer: all five bus faders and four local mirrors passed\n");
 move_checks();
 equipment_checks();
 interactions();
 stress();
 pulse_checks();
 for(int e=0;e<6;e++){
	room_set_env(e);tick();assert(stand_fits(IN_CUT,IN.pos[IN_CUT]));tube_checks();assert(!stand_overlap(IN_DRUM,IN.pos[IN_DRUM],IN_BED));
	for(int j=0;j<64;j++){
		V3 at=v3(0,1.6f,0);
		for(int t=0;t<260;t++){
			at.x+=room_step(at,0,.04f*cosf(j*.09817477f));
			at.z+=room_step(at,1,.04f*sinf(j*.09817477f));
		}
		assert(!room_box_hits(v3(at.x,.9f,at.z),qident(),v3(.2f,.5f,.2f),1));
	}
	head=v3(e%2?-8:8,1.6,8);
	room_next_env();room_next_env();
	for(int j=0;j<36;j++)tick();
	assert(room_get_env()==(e+1)%6);
	V3 origin; Q4 rot;world_rig(&origin,&rot);
	V3 here=vadd(origin,qrot(rot,head));
	assert(fabsf(here.x)<.1f&&fabsf(here.z)<.1f);
	printf("Bounds + switch passed %d\n",e);
 }
 wav_checks();
 puts("PASS"); return 0;
}
