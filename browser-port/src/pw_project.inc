// Extends the original kit without moving the sample records. A legacy kit ends before this chunk.
typedef struct {
 uint32_t tag;
 PwShape shape[64];
 int bars[128],song[64],cfg[24];
 uint32_t grid[128][64][64];
} PwExtra;
static bool pw_lane_file(FILE *f,bool save){
 uint32_t magic=0x314d5441;
 if(save)return fwrite(&magic,4,1,f)==1&&fwrite(pwLanes,sizeof pwLanes,1,f)==1;
 PwLane *a=calloc(1,sizeof pwLanes);if(!a)return false;
 uint32_t tag;size_t got=fread(&tag,1,4,f);
 bool ok=(!got&&feof(f))||(got==4&&tag==magic&&fread(a,sizeof pwLanes,1,f)==1);
 for(int i=0;ok&&i<8192;i++)for(int j=0;j<24;j++){
  PwLockEvent e=a[i].e[j];if(e.pad>=64||!pw_valid_lock(e.key,e.value)){ok=false;break;}
 }
 if(ok){pw_enter();memcpy(pwLanes,a,sizeof pwLanes);pw_exit();}
 free(a);return ok;
}
static bool pw_extra(FILE *f,bool save){
 PwExtra *x=calloc(1,sizeof *x);if(!x)return false;
 if(save){
  x->tag=0x32585057;
  memcpy(x->shape,pwShape,sizeof pwShape);memcpy(x->bars,pwBars,sizeof pwBars);memcpy(x->song,pwSong,sizeof pwSong);
  int cfg[]={pwSeq,pwSongN,pwFx,pwMix,pwSpeed,pwDepth,pwComp,pwClick,pwInputGain,pwThreshold,pwMono,pwNorm,pwRecSecs,pwFull,pwLevels,pwRepeatRate};
  memcpy(x->cfg,cfg,sizeof cfg);
  for(int i=0;i<128;i++)for(int k=0;k<64;k++)for(int j=0;j<64;j++)x->grid[i][k][j]=pwGrid[i][k][j];
  bool ok=fwrite(x,sizeof *x,1,f)==1;free(x);return ok&&pw_lane_file(f,true);
 }
 size_t got=fread(x,1,sizeof *x,f);
 if(!got){free(x);return feof(f)&&pw_lane_file(f,false);}
 if(got!=sizeof *x||x->tag!=0x32585057){free(x);return false;}
 for(int i=0;i<64;i++){
  PwShape a=x->shape[i];
  if((unsigned)a.link>16||(unsigned)a.type>3||(unsigned)a.offset>99||(unsigned)a.cut>100||(unsigned)a.res>100||
   (unsigned)a.attack>100||(unsigned)a.decay>100||(unsigned)a.vel>100||(unsigned)a.envTime>100||
   a.fine< -100||a.fine>100||a.pan< -100||a.pan>100||a.env< -100||a.env>100){free(x);return false;}
 }
 int *v=x->cfg;
 int max[]={127,64,16,100,100,100,100,2,200,99,1,1,60,1,3,5};
 for(int j=0;j<16;j++)if((unsigned)v[j]>max[j]||(!v[j]&&j==12)){free(x);return false;}
 pw_enter();
 memcpy(pwShape,x->shape,sizeof pwShape);
 for(int i=0;i<128;i++)pwBars[i]=x->bars[i]&3;
 for(int i=0;i<64;i++)pwSong[i]=x->song[i]&127;
 pwSeq=v[0];pwBar=0;pwSongN=v[1];pwSongMode=pwSongPos=0;pwFx=v[2];pwMix=v[3];pwSpeed=v[4];pwDepth=v[5];pwComp=v[6];pwClick=v[7];pwInputGain=v[8];pwThreshold=v[9];pwMono=v[10];pwNorm=v[11];pwRecSecs=v[12];pwFull=v[13];pwLevels=v[14];pwRepeatRate=v[15];pwRepeatDiv=1<<pwRepeatRate;
 pw_exit();
 for(int i=0;i<128;i++)for(int k=0;k<64;k++)for(int j=0;j<64;j++){
  int e=x->grid[i][k][j];pwGrid[i][k][j]=e>0&&e<540672&&(e&255)<=127?e:0;
 }
 free(x);return pw_lane_file(f,false);
}
static void pw_normalize(int16_t *pcm,int n){
 int peak=0;
 for(int k=0;k<2*n;k++)if(abs(pcm[k])>peak)peak=abs(pcm[k]);
 if(peak)for(int k=0;k<2*n;k++)pcm[k]=(int16_t)(pcm[k]*31000/peak);
}
