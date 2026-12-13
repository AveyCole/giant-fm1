// Player impacts are rendered by the striking client only, before the output guard.
static atomic_int strikeAmp[9];
static void strike_mix(int16_t *out,int frames){
 static struct {float energy,phase,attack;} drum[3];
 // Separate metallic resonances per profile and contact zone. Keep phase
 // continuous across retriggers to avoid hard waveform discontinuities.
 static struct {float energy,phase[4];} metal[6];
 static const float ratios[2][4]={{1,1.46f,2.13f,3.04f},{1,2.006f,2.75f,4.09f}};
 static const float pitches[2][3]={{174.61f,110,220},{659.25f,440,880}};
 for(int k=0;k<6;k++){
  int hit=atomic_exchange(strikeAmp+3+k,0);
  int type=k/3;
  float e=metal[k].energy,goal=hit*.0001f;
  if(!hit&&e<.0002f)continue;
  float step=.00019634954f*pitches[type][k%3];
  for(int i=0;i<frames;i++){
   if(hit&&goal>e)e+=(goal-e)*.085f;
   float sum=0;
   for(int j=0;j<4;j++){
    float p=metal[k].phase[j]+step*ratios[type][j]*(type?1:1+.027f*e);
    if(p>6.2831853f)p-=6.2831853f;
    metal[k].phase[j]=p;
    sum+=sinf(p)*(j==0?.53f:j==1?.23f:j==2?.16f*e:.08f*e);
   }
   for(int c=0;c<2;c++)out[2*i+c]=(int16_t)clampf(out[2*i+c]+sum*e*7900,-32000,32000);
   e*=type?.99984f:.99990f;
  }
  metal[k].energy=e;
 }
 static uint32_t noise=17;
 for(int k=0;k<3;k++){
  int hit=atomic_exchange(strikeAmp+k,0);
  if(hit){drum[k].energy=hit*.0001f;drum[k].attack=0;}
  if(drum[k].energy<.0001f)continue;
  for(int i=0;i<frames;i++){
   float e=drum[k].energy;
   float f=k==0?265+115*e:k==1?78+95*e:610;
   drum[k].phase+=.00019634954f*f;
   if(drum[k].phase>6.2831853f)drum[k].phase-=6.2831853f;
   float phase=drum[k].phase;
   noise=noise*1664525u+1013904223u;
   float n=(noise>>9)/4194304.f-1;
   float wave=k==0?.7f*sinf(phase)+.3f*sinf(3*phase):k==1?sinf(phase):.66f*sinf(phase)+.34f*n;
   drum[k].attack=fminf(1,drum[k].attack+.014f);
   float x=wave*e*drum[k].attack*8200;
   for(int c=0;c<2;c++)out[i*2+c]=(int16_t)clampf(out[i*2+c]+x,-32000,32000);
   drum[k].energy*=k==0?.99955f:k==1?.99968f:.9988f;
  }
 }
}

