// Independent reader. Only the UI starts and collects jobs, never the mixer.
static std::atomic<int> importState;
static UserHit importFile;
static int16_t *importPCM;
static int importFrames;
static void *import_worker(void*){
 const UserHit &s=importFile;
 FILE *f=fopen(s.path,"rb");
 float *buf=(float*)malloc(SAMPLES*sizeof(float));
 int16_t *pcm=(int16_t*)malloc(importFrames*4u);
 bool ok=f&&buf&&pcm;
 int bank=(int)ceilf(8*log2f(fmaxf(1,s.rate/32000.f))),last=-1;
 for(int i=0;ok&&i<importFrames;i++){
  int64_t pos=(int64_t)i*s.rate;
  int at=pos/32000,block=at/CHUNK;
  if(block!=last){last=block;if(!read_chunk(f,s,block,buf)){ok=false;break;}}
  const float *w=kernels[bank][(pos%32000)*128/32000];
  const float *v=buf+2*(at%CHUNK+PAD-15);
  float l=0,r=0;
  for(int j=0;j<TAPS;j++){l+=v[2*j]*w[j];r+=v[2*j+1]*w[j];}
  pcm[2*i]=(int16_t)(32767*fminf(1,fmaxf(-1,l)));
  pcm[2*i+1]=(int16_t)(32767*fminf(1,fmaxf(-1,r)));
 }
 if(f)fclose(f);
 free(buf);
 if(!ok)free(pcm);
 importPCM=ok?pcm:nullptr;
 importState.store(ok?2:-1);
 return nullptr;
}
extern "C" int mi_import_start(int slot,int maxFrames){
 if(importState.load()||!mi_has_sample(slot))return 0;
 importFile=userHits[slot];
 importFrames=(int)(((int64_t)importFile.count*32000+importFile.rate-1)/importFile.rate);
 if(importFrames>maxFrames)return -1;
 importState.store(1);
 pthread_t job;
 if(pthread_create(&job,nullptr,import_worker,nullptr)){importState.store(0);return 0;}
 pthread_detach(job);return 1;
}
extern "C" int mi_import_poll(int16_t **pcm){
 int state=importState.load();
 if(state==0||state==1)return 0;
 *pcm=importPCM;importPCM=nullptr;importState.store(0);
 return state<0?-1:importFrames;
}
