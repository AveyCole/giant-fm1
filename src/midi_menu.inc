// The render thread owns preferences. Scan results are copied under a short lock.
enum { MIDI_LIMIT=64, MIDI_NAME=160 };
typedef struct { char name[MIDI_NAME]; unsigned id; } MidiPort;
static MidiPort midiList[MIDI_LIMIT];
static pthread_mutex_t midiConfig=PTHREAD_MUTEX_INITIALIZER;
static int midiTotal;
static char midiSelected[MIDI_NAME];
static bool midiPage,midiSaveError;
static atomic_int midiEnabled,midiStatus,midiRevision,midiGeneration,midiActive;
static const char *midiStates[]={"OFF","WAITING FOR DEVICE","CONNECTING","CONNECTED","UNAVAILABLE / RETRYING"};
static void midi_status(int status){
 if(atomic_exchange(&midiStatus,status)!=status)atomic_fetch_add(&midiRevision,1);
}
static void midi_preferences(bool save){
 char path[768];snprintf(path,sizeof path,"%s/midi-input.txt",W.dataDir);
 FILE *f=fopen(path,save?"wb":"rb");
 if(save){
  midiSaveError=!f;
  if(f){
   int ok=fprintf(f,"%d\n%s\n",atomic_load(&midiEnabled),midiSelected);
   midiSaveError=fclose(f)!=0||ok<0;
  }
 }else if(f){
  char state[8];
  if(fgets(state,sizeof state,f)&&fgets(midiSelected,sizeof midiSelected,f)){
   midiSelected[strcspn(midiSelected,"\r\n")]=0;
   midiEnabled=state[0]=='1';
  }
  fclose(f);
 }
}
static void midi_name(MidiPort *list,int n,const char*name,unsigned id){
 char clean[MIDI_NAME];snprintf(clean,sizeof clean,"%.142s",name);
 for(char *c=clean;*c;c++)if((unsigned char)*c<32)*c=' ';
 snprintf(list[n].name,MIDI_NAME,"%s",clean);
 int suffix=1;
 for(int i=0;i<n;i++)if(!strcmp(list[n].name,list[i].name))
  snprintf(list[n].name,MIDI_NAME,"%s (%d)",clean,++suffix);
 list[n].id=id;
}
static int midi_publish(MidiPort *list,int n){
 pthread_mutex_lock(&midiConfig);
 if(n!=midiTotal||memcmp(list,midiList,n*sizeof *list)){
  midiTotal=n;memcpy(midiList,list,n*sizeof *list);atomic_fetch_add(&midiRevision,1);
 }
 int choice=-1;
 for(int i=0;i<n;i++)if(!strcmp(midiSelected,list[i].name)){choice=i;break;}
 pthread_mutex_unlock(&midiConfig);return choice;
}
static int midi_hit(int x,int y){
 if(x<52||x>=1068)return -1;
 if(y>=120&&y<213)return 0;
 if(y>=282&&y<380)return x<210?1:x>=910?2:-1;
 if(y>=500&&y<590)return x<548?3:x>=572?4:-1;
 return -1;
}
static void midi_changed(void){
 midiActive=0;atomic_fetch_add(&midiGeneration,1);
 midi_status(midiEnabled?1:0);atomic_fetch_add(&midiRevision,1);
}
static void midi_action(int k){
 if(k==4){midiPage=false;startCard.focus=18;return;}
 pthread_mutex_lock(&midiConfig);
 if(k==0)midiEnabled=!midiEnabled;
 if((k==1||k==2)&&midiTotal){
  int i=0;while(i<midiTotal&&strcmp(midiList[i].name,midiSelected))i++;
  i=i==midiTotal?(k==1?midiTotal-1:0):(i+midiTotal+(k==1?-1:1))%midiTotal;
  snprintf(midiSelected,sizeof midiSelected,"%s",midiList[i].name);
 }
 if(!*midiSelected&&midiTotal)snprintf(midiSelected,sizeof midiSelected,"%s",midiList[0].name);
 midi_changed();
 pthread_mutex_unlock(&midiConfig);
 midi_preferences(true);
}
static void midi_draw(Canvas *c){
 cv_text(c,"MIDI INPUT",52,32,3,rgb(0x99e6ce),0);
 cv_text(c,"NEW NOTES FOLLOW THE NEAREST INSTRUMENT",52,84,1,rgb(0xbdd2db),0);
 room_button(c,0,52,120,1016,93,midiEnabled?"MIDI ON  /  TURN OFF":"MIDI OFF  /  TURN ON");
 cv_text(c,"INPUT DEVICE",52,242,1,rgb(0xc8d8de),0);
 room_button(c,1,52,282,158,98,"<");
 room_button(c,2,910,282,158,98,">");
 char display[66];snprintf(display,sizeof display,"%.60s",*midiSelected?midiSelected:"NO INPUT FOUND");
 for(char *p=display;*p;p++){if(*p>='a'&&*p<='z')*p-=32;else if((unsigned char)*p>126)*p='?';}
 cv_text(c,display,560,319,cv_text_w(display,2)<680?2:1,rgb(0xffd197),1);
 cv_text(c,midiSaveError?"SAVE FAILED":midiEnabled?midiStates[atomic_load(&midiStatus)]:"OFF",560,411,2,rgb(0x91decf),1);
 cv_text(c,"SAVED ON THIS COMPUTER",560,459,1,rgb(0xacc0c9),1);
 room_button(c,3,52,500,496,90,"RESCAN");
 room_button(c,4,572,500,496,90,"BACK");
}
