// Stereo performance bus. Fixed storage and no allocations in the render loop.
static const char *pwFXNames[]={"OFF","HALF SPEED","STUTTER","REVERSE","GATE","LOW PASS","HIGH PASS","BAND PASS","CRUSH","DRIVE","DELAY","ROOM","CHORUS","FLANGER","TREMOLO","PAN","TAPE"};
static int pwFx,pwMix=55,pwDepth=48,pwSpeed=35,pwComp,pwClick,pwSolo=-1,pwRepeatDiv=4,pwLevels,pwFull;
static int pwClickLeft;
static float pwRing[65536][2],pwEcho[65536][2],pwLow[2],pwBand[2],pwHold[2],pwDetector,pwSmooth;
static unsigned pwWrite;
static int pwFxLast;
static double pwPhase;
static int pwBusLock[6],pwBusMask;
static void pw_bus(float *m,int bpm){
 int target=pwFx,speedVal=pwSpeed,depthVal=pwDepth,mixVal=pwMix,compVal=pwComp;
 int pwFx=pwBusMask&1?pwBusLock[0]:target,pwSpeed=pwBusMask&2?pwBusLock[1]:speedVal;
 int pwDepth=pwBusMask&4?pwBusLock[2]:depthVal,pwMix=pwBusMask&8?pwBusLock[3]:mixVal;
 int pwComp=pwBusMask&16?pwBusLock[4]:compVal;
 int fx=pwFx;
 float depth=pwDepth*.01f,speed=pwSpeed*.01f;
 int beats=1<<(pwSpeed*5/101);
 int period=1920000/bpm;
 int span=period/beats;
 float ph=(pwWrite%span)/(float)span;
 pwPhase+=(.08+speed*8)/32000.;if(pwPhase>=1)pwPhase-=1;
 float lfo=sinf(6.2831853f*pwPhase);
 if(fx!=pwFxLast){if(pwSmooth>.001f)fx=pwFxLast;else pwFxLast=fx;}
 pwSmooth+=((fx&&fx==pwFx?pwMix*.01f:0)-pwSmooth)*.018f;
 float peak=fmaxf(fabsf(m[0]),fabsf(m[1]))/32768;
 pwDetector+=(peak-pwDetector)*(peak>pwDetector?.012f:.0004f);
 float gain=1/(1+fmaxf(0,pwDetector-.18f)*pwComp*.045f);
 for(int c=0;c<2;c++){
  float x=m[c]*gain,y=x;
  pwRing[pwWrite&65535][c]=x;
  float f=.01f+.78f*speed*speed;
  pwLow[c]+=f*pwBand[c];
  float hi=x-pwLow[c]-(1.45f-depth*1.25f)*pwBand[c];pwBand[c]+=f*hi;
  unsigned delay=span;
  if(fx==11)delay=1109+c*393+pwSpeed*23;
  float echo=pwEcho[(pwWrite-delay)&65535][c];
  pwEcho[pwWrite&65535][c]=x+echo*(fx==10||fx==11?.84f*depth:0);
  switch(fx){
   case 1:case 2:case 3:{
    int t=pwWrite%span;
    unsigned back=fx==1?t/2:fx==2?t%span+span-t%(span/2):2*t;
    float wet=fminf(1,fminf(t,span-t)*.015625f);
    y=x+(pwRing[(pwWrite-back)&65535][c]-x)*wet;break;
   }
   case 4:y=x*clampf((.94f-depth*.88f-ph)*80,0,1)*fminf(1,ph*80);break;
   case 5:y=pwLow[c];break;
   case 6:y=hi;break;
   case 7:y=pwBand[c]*.6f;break;
   case 8:if(!(pwWrite%(1+pwSpeed/5))){float q=1+(int)(depth*depth*4096);pwHold[c]=roundf(x/q)*q;}y=pwHold[c];break;
   case 9:y=tanhf(x*(1+depth*12)/32768.f)*22500;break;
   case 10:case 11:y=x*.68f+echo*.55f;break;
   case 12:case 13:case 16:{
    float d=(fx==12?420:fx==13?38:120)*(1+.85f*depth*(c&&fx==12?-lfo:lfo));
    int i=d;float a=pwRing[(pwWrite-i)&65535][c],b=pwRing[(pwWrite-i-1)&65535][c];
    y=a+(b-a)*(d-i);if(fx!=16)y=(y+x)*.5f;break;
   }
   case 14:y=x*(1-depth*(.5f+.5f*lfo));break;
   case 15:y=x*(1-depth*(.5f+(c?.5f:-.5f)*lfo));break;
  }
  m[c]=x+(y-x)*pwSmooth;
  if(pwClickLeft)m[c]+=sinf(.23f*pwClickLeft)*pwClickLeft*9;
 }
 if(pwClickLeft)pwClickLeft--;
 pwWrite++;
}
