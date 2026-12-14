// Preset intervals from Sequence Genie synth/scales.json, followed by custom intervals.
static const struct {const char *name;unsigned bits;} scaleTable[]={
 {"CHROMATIC",0xfff},
 {"MAJOR (IONIAN)",0xab5},
 {"MINOR (AEOLIAN)",0x5ad},
 {"DORIAN",0x6ad},
 {"PHRYGIAN",0x5ab},
 {"MAJOR PENTATONIC",0x295},
 {"MINOR PENTATONIC",0x4a9},
 {"LYDIAN",0xad5},
 {"MIXOLYDIAN",0x6b5},
 {"LOCRIAN",0x56b},
 {"MINOR BLUES",0x4e9},
 {"BEBOP MINOR (BEBOP DORIAN)",0x6bd},
 {"HARMONIC MINOR",0x9ad},
 {"MELODIC MINOR",0xaad},
 {"MAJOR BLUES",0x29d},
 {"BEBOP MAJOR",0xbb5},
 {"ALTERED",0x55b},
 {"WHOLE TONE",0x555},
 {"DIMINISHED WHOLE-HALF",0xb6d},
 {"DIMINISHED HALF-WHOLE",0x6db},
 {"GYPSY MINOR (HUNGARIAN MINOR)",0x9cd},
 {"ROMANIAN MINOR (UKRAINIAN DORIAN)",0x6cd},
 {"SPANISH 8 NOTES",0x57b},
 {"BHAIRAV THAAT (MAYAMALAVAGOWLA)",0x9b3},
 {"MARVA THAAT (GAMANASRAMA)",0xad3},
 {"PURVI THAAT (KAMAVARDANI)",0x9d3},
 {"TODI THAAT (SHUBHAPANTUVARALI)",0x9cb},
 {"ARABIC",0x575},
 {"EGYPTIAN",0x4a5},
 {"CHINESE",0x8d1},
 {"PELOG",0x18b},
 {"HIRAJOSHI",0x18d},
 {"MIYAKOBUSHI",0x1a3},
 {"RYUKYU",0x8b1},
};
enum{ SCALE_COUNT=sizeof scaleTable/sizeof scaleTable[0] };
static int scaleRoot,scaleIndex;
static unsigned customScale=0xab5;
static atomic_uint pitchMask=4095;
static const char *pitchNames[]={"C","C#","D","D#","E","F","F#","G","G#","A","A#","B"};
static const char *scale_name(void){return scaleIndex==SCALE_COUNT?"CUSTOM":scaleTable[scaleIndex].name;}
static unsigned scale_bits(void){return scaleIndex==SCALE_COUNT?customScale:scaleTable[scaleIndex].bits;}
static void scale_apply(void){
 unsigned b=scale_bits();
 pitchMask=((b<<scaleRoot)|(b>>(12-scaleRoot)))&4095;
}
static int pitch_in(int n,int lo,int hi){
 unsigned mask=atomic_load(&pitchMask);
 if(n<lo)n=lo;
 if(n>hi)n=hi;
 for(int d=0;d<12;d++){
  if(n-d>=lo&&(mask&(1u<<((n-d)%12))))return n-d;
  if(n+d<=hi&&(mask&(1u<<((n+d)%12))))return n+d;
 }
 return n;
}
static int tuned(int n){return pitch_in(n,0,127);}
static int tuned_step(int n){return pitch_in(60+n,60,75)-60;}
static int degree_note(int start,int degree){
 unsigned mask=atomic_load(&pitchMask);
 int n=start;
 int count=0;for(int i=0;i<12;i++)count+=(mask>>i)&1;
 if(count&&degree/count>=(128-start)/12)degree%=count*((128-start)/12);
 for(;n<127;n++)if((mask&(1u<<(n%12)))&&degree--==0)break;
 return tuned(n);
}
static int loom_pitch(int index,int base,int octave){
 if(pitchMask==4095)return base+12*octave;
 return degree_note(36+scaleRoot+12*octave,index);
}
// Remember the mapped destination until release, including across scale edits.
static unsigned char fmMap[FM1_KEYS],fmUsers[FM1_KEYS];
static void scaled_key(int k,bool on,int velocity){
 if(!W.fw||(unsigned)k>=FM1_KEYS)return;
 if(on){
  if(fmMap[k])return;
  int j=pitch_in(53+k,53,79)-53;
  fmMap[k]=j+1;if(!fmUsers[j]++)W.fw->key(j,true,velocity);
 }else if(fmMap[k]){
  int j=fmMap[k]-1;fmMap[k]=0;
  if(!--fmUsers[j])W.fw->key(j,false,0);
 }
}
