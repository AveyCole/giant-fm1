// World coordinates in metres. A complete snapshot fits in one UDP datagram.
// No pointers, game enums or physics structs cross the network.
enum { SJ_STANDS=6, SJ_BALL=6, SJ_STICK=12, SJ_TOTAL=20, SJ_FREE=8 };
typedef struct {float x,y,z,yaw,vx,vy,vz; uint8_t owner,held,kind,revision;} SharedProp;
typedef struct {uint8_t value[6],active,freeze;} CloudGesture;
typedef struct {int16_t x,y,z;int8_t ox,oz;uint8_t oy,kind,seq,erase;} ToyWire;
typedef struct {CloudGesture cloud;uint32_t venue,keys[8],buttons[8],sticks[8];uint32_t bed[8],loom[8],pulse[8];
 uint16_t controls[11],changes;uint32_t version[11];
 SharedProp prop[SJ_TOTAL];ToyWire toy[8];uint8_t event,remaining,serial,count;} SceneFrame;
typedef struct {uint32_t tag,id,seq;SceneFrame frame;} SceneWire;
_Static_assert(sizeof(SceneFrame)<=1024,"room packet");
static SceneFrame sceneTx,sceneRx[8];
static uint32_t sceneTime[8],sceneSeq[8];
static SceneFrame scene_copy(void){
 pthread_mutex_lock(&poseLock);SceneFrame f=sceneTx;pthread_mutex_unlock(&poseLock);return f;
}
static void scene_receive(int slot,const void *data,uint32_t seq,uint32_t now){
 SceneFrame f;memcpy(&f,data,sizeof f);
 if(f.venue<1||f.venue>6)return;
 for(int i=0;i<SJ_TOTAL;i++){
  SharedProp *a=f.prop+i;
  uint32_t bits[7];memcpy(bits,a,sizeof bits);
  for(int j=0;j<7;j++)if((bits[j]&0x7fffffff)>0x42800000)return;
  if(a->owner>SJ_FREE||a->held>3||a->kind>32)return;
 }
 pthread_mutex_lock(&poseLock);
 if(!sceneTime[slot]||now-sceneTime[slot]>700||(int32_t)(seq-sceneSeq[slot])>0){
  sceneRx[slot]=f;sceneTime[slot]=now;sceneSeq[slot]=seq;
 }
 pthread_mutex_unlock(&poseLock);
}

