static uint32_t midiNext;
#ifdef _WIN32
#include <mmsystem.h>
static HANDLE midiExit,midiWorker;
void midi_enable_windows(int enabled){if(enabled)midiEnabled=1;}
static void CALLBACK midi_message(HMIDIIN dev,UINT type,DWORD_PTR cookie,DWORD_PTR data,DWORD_PTR when){
 if(!midiActive||cookie!=(DWORD_PTR)midiActive)return;
 if(type==MIM_DATA||type==MIM_MOREDATA)midi_push(0,data&255,(data>>8)&255,(data>>16)&255);
 if(type==MIM_ERROR||type==MIM_CLOSE)midiOverflow=true;
}
static DWORD WINAPI midi_scan_loop(void *unused){
 HMIDIIN input=NULL;int gen=-1;unsigned current=~0u;
 do{
  int g=midiGeneration;
  MidiPort list[MIDI_LIMIT]={0};int n=0;
  UINT total=midiInGetNumDevs();
  for(UINT i=0;i<total&&n<MIDI_LIMIT;i++){
   MIDIINCAPSW cap={0};char name[MIDI_NAME]={0};
   if(midiInGetDevCapsW(i,&cap,sizeof cap))continue;
   if(!WideCharToMultiByte(CP_UTF8,0,cap.szPname,-1,name,sizeof name,NULL,NULL))continue;
   midi_name(list,n++,name,i);
  }
  int idx=midi_publish(list,n);
  if(g!=midiGeneration)continue;
  if(input&&(g!=gen||!midiEnabled||idx<0||list[idx].id!=current)){
   midiActive=0;midiOverflow=true;
   midiInStop(input);midiInReset(input);midiInClose(input);input=NULL;
  }
  gen=g;
  if(!midiEnabled){midi_status(0);continue;}
  if(idx<0){midi_status(1);continue;}
  if(input)continue;
  current=list[idx].id;midi_status(2);
  HMIDIIN next=NULL;
  if(midiInOpen(&next,current,(DWORD_PTR)midi_message,g+1,CALLBACK_FUNCTION)){
   midi_status(4);continue;
  }
  if(g!=midiGeneration||!midiEnabled||WaitForSingleObject(midiExit,0)!=WAIT_TIMEOUT){
   midiInClose(next);continue;
  }
  midiActive=g+1;
  if(!midiInStart(next)){input=next;midi_status(3);}
  else{midiActive=0;midiInClose(next);midi_status(4);}
 }while(WaitForSingleObject(midiExit,600)==WAIT_TIMEOUT);
 if(input){midiActive=0;midiInStop(input);midiInReset(input);midiInClose(input);}
 return 0;
}
static void midi_poll(void){
 if(midiWorker||(!midiEnabled&&!midiPage))return;
 if(!midiExit)midiExit=CreateEvent(NULL,TRUE,FALSE,NULL);
 if(midiExit)midiWorker=CreateThread(NULL,0,midi_scan_loop,NULL,0,NULL);
}
static void midi_shutdown(void){
 midiActive=0;
 if(midiExit)SetEvent(midiExit);
 if(midiWorker&&WaitForSingleObject(midiWorker,300)==WAIT_OBJECT_0){
  CloseHandle(midiWorker);CloseHandle(midiExit);midiWorker=midiExit=NULL;
 }
 midi_clear();
}
#else
#include <dlfcn.h>
typedef uint32_t MidiRef;
static struct {
 void *lib;
 MidiRef client,port,src[MIDI_PORTS];
 unsigned long (*count)(void);
 MidiRef (*source)(unsigned long);
 int (*connect)(MidiRef,MidiRef,void*);
 int (*disconnect)(MidiRef,MidiRef);
 int (*dispose)(MidiRef);
} midiMac;
typedef struct {unsigned char status,first,have;} MidiParse;
static MidiParse parser[MIDI_PORTS];
static void midi_byte(int i,unsigned char b){
 MidiParse *p=parser+i;
 if(b>=248)return;
 if(b&128){p->status=b<240?b:0;p->have=0;return;}
 if(!p->status||(p->status&224)==192)return;
 if(!p->have){p->first=b;p->have=1;return;}
 midi_push(i,p->status,p->first,b);p->have=0;
}
static void midi_packets(const void *list,void *unused,void *source){
 uint32_t count;memcpy(&count,list,4);
 const unsigned char *p=(const unsigned char*)list+4;
 int i=0;if(!midiActive||(int)(uintptr_t)source!=midiActive)return;
 for(uint32_t j=0;j<count;j++){
  uint16_t len;memcpy(&len,p+8,2);
  for(unsigned k=0;k<len;k++)midi_byte(i,p[10+k]);
  p+=(10u+len+3u)&~3u;
 }
}
static int midi_open_mac(void){
 void *lib=midiMac.lib=dlopen("/System/Library/Frameworks/CoreMIDI.framework/CoreMIDI",RTLD_NOW);
 if(!lib)return 0;
 int (*create)(void*,void*,void*,MidiRef*)=dlsym(lib,"MIDIClientCreate");
 int (*port)(MidiRef,void*,void(*)(const void*,void*,void*),void*,MidiRef*)=dlsym(lib,"MIDIInputPortCreate");
 void *(*string)(void*,const char*,uint32_t)=dlsym(lib,"CFStringCreateWithCString");
 void (*release)(void*)=dlsym(lib,"CFRelease");
 midiMac.count=dlsym(lib,"MIDIGetNumberOfSources");midiMac.source=dlsym(lib,"MIDIGetSource");
 midiMac.connect=dlsym(lib,"MIDIPortConnectSource");midiMac.disconnect=dlsym(lib,"MIDIPortDisconnectSource");
 midiMac.dispose=dlsym(lib,"MIDIClientDispose");
 if(!create||!port||!string||!release||!midiMac.count||!midiMac.source||!midiMac.connect||!midiMac.disconnect||!midiMac.dispose)return 0;
 void *name=string(NULL,"Giant FM-1",0x08000100);
 if(!name)return 0;
 int ok=!create(name,NULL,NULL,&midiMac.client)&&!port(midiMac.client,name,midi_packets,NULL,&midiMac.port);
 release(name);return ok;
}
static void midi_shutdown(void){
 if(midiMac.client)midiMac.dispose(midiMac.client);
 midi_clear();
}
static void midi_poll(void){
 static int gen=-1;
 if(!midiEnabled&&!midiPage&&!midiMac.src[0])return;
 uint32_t now=jam_now();if(gen==midiGeneration&&midiNext&&(int32_t)(now-midiNext)<0)return;
 midiNext=now+900;
 if(!midiMac.lib&&!midi_open_mac()){midi_status(4);return;}
 if(!midiMac.port){midi_status(4);return;}
 int (*getName)(MidiRef,void*,void**)=dlsym(midiMac.lib,"MIDIObjectGetStringProperty");
 void **key=dlsym(midiMac.lib,"kMIDIPropertyDisplayName");
 int (*utf8)(void*,char*,long,unsigned)=dlsym(midiMac.lib,"CFStringGetCString");
 void (*release)(void*)=dlsym(midiMac.lib,"CFRelease");
 MidiPort list[MIDI_LIMIT]={0};int n=0;
 unsigned long count=midiMac.count();
 for(int i=0;i<count&&n<MIDI_LIMIT;i++){
  MidiRef id=midiMac.source(i);if(!id)continue;
  char name[MIDI_NAME]={0};void *value=NULL;
  if(getName&&key&&utf8&&release&&!getName(id,*key,&value)&&value){
   if(!utf8(value,name,sizeof name,0x08000100))name[0]=0;
   release(value);
  }
  if(!name[0])snprintf(name,sizeof name,"MIDI %u",id);
  midi_name(list,n++,name,id);
 }
 int idx=midi_publish(list,n);
 MidiRef want=midiEnabled&&idx>=0?list[idx].id:0;
 if(midiMac.src[0]&&(want!=midiMac.src[0]||gen!=midiGeneration)){
  midiActive=0;midiMac.disconnect(midiMac.port,midiMac.src[0]);midiMac.src[0]=0;
  midi_clear();
 }
 gen=midiGeneration;
 if(!want){midi_status(midiEnabled?1:0);return;}
 if(!midiMac.src[0]){
  parser[0]=(MidiParse){0};
  if(!midiMac.connect(midiMac.port,want,(void*)(uintptr_t)(gen+1))){
   midiMac.src[0]=want;midiActive=gen+1;midi_status(3);
  }else midi_status(4);
 }
}
#endif
static void midi_refresh(void){
 static int generation=-1;
 midi_poll();
 if(!*midiSelected){
  pthread_mutex_lock(&midiConfig);
  if(midiTotal){
   snprintf(midiSelected,sizeof midiSelected,"%s",midiList[0].name);
   midi_changed();
  }
  pthread_mutex_unlock(&midiConfig);
  if(*midiSelected)midi_preferences(true);
 }
 if(generation!=midiGeneration){
  generation=midiGeneration;midi_clear();
  pthread_mutex_lock(&midiLock);midiRead=midiWrite;pthread_mutex_unlock(&midiLock);
 }
}
