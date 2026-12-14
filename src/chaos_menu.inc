// Selector rows are shared by controller, hand ray and mouse hit tests.
static int modePick=6;
static bool toyShelf;
static const char *const inkNames[]={"MINT","APRICOT","LILAC","ROSE","SKY","HONEY"};
static const char *const inkVoices[]={"KEYS","BELL","PLUCK","BASS","FLUTE","CHIME"};
static int chaosHit(int x,int y){
 if(toyShelf){
  if(x<92||x>=1028||y<94||y>=574)return -1;
  int i=(y-94)/160*3+(x-92)/312;
  return (x-92)%312<296&&(y-94)%160<140?i:-1;
 }
 if(y>=64&&y<400){
  int row=(y-64)/112;
  if((y-64)%112<106){
   if(x>=42&&x<305)return row*3;
   if(x>=321&&x<799)return row*3+1;
   if(x>=815&&x<1078)return row*3+2;
  }
 }
 if(y>=410&&y<491&&x>=321&&x<799)return 9;
 if(y>=4&&y<63&&x>=845&&x<1076)return 10;
 if(y>=512&&y<602&&x>=44&&x<1076&&(x-44)%347<338)return 11+(x-44)/347;
 return -1;
}
static void selectChaos(int i){
 if(toyShelf){
  int k=(int[]){7,8,11,9,10,13,14,0,15}[i];
  if(k==15){toyShelf=false;startCard.focus=10;}
  else{chaosChoice(k);if(k>=7&&k<=11)startCard.closing=true;}
  return;
 }
 if(i==0||i==2)modePick=(modePick+(i==0?6:1))%7;
 else if(i==1)chaosChoice(modePick);
 else if(i>=3&&i<=5)paintHue=(paintHue+(i==3?5:1))%6;
 else if(i>=6&&i<=8){
  paintVoice=(paintVoice+(i==6?5:1))%6;
 }else if(i==9)paintNote(4,paintVoice);
 else if(i==10){toyShelf=true;startCard.focus=0;}
 else if(i==11||i==12)jam_choose(i-10);
 else if(i==13)startCard.closing=true;
}
static void selectorIcon(Canvas*c,int row,int y,unsigned color){
 int x=363;uint32_t fg=rgb(color),bg=rgb(0x101a1e);
 if(row==2){
  cv_rect(c,x-23,y-18,47,37,fg);
  for(int j=-1;j<=1;j++){cv_rect(c,x+12*j-1,y-18,2,37,bg);cv_rect(c,x+12*j-3,y-18,6,22,bg);}
 }else if(row==1){
  for(int j=-4;j<=4;j++)cv_line(c,x+j-6,y-7,x+j+15,y+20,fg);
  for(int j=-11;j<=11;j++)cv_line(c,x-15+j,y-14-j,x-3+j,y+1-j,fg);
  for(int j=-1;j<=1;j++)cv_line(c,x-12,y+9+j,x+7,y-10+j,bg);
 }else{
  for(int j=-2;j<=2;j++)for(int d=-1;d<=1;d+=2){
   cv_line(c,x-21,y+d*13+j,x-10,y+d*13+j,fg);
   cv_line(c,x-10,y+d*13+j,x+11,y-d*13+j,fg);
   cv_line(c,x+11,y-d*13+j,x+21,y-d*13+j,fg);
   cv_line(c,x+15,y-d*13+7+j,x+22,y-d*13+j,fg);
   cv_line(c,x+15,y-d*13-7+j,x+22,y-d*13+j,fg);
  }
 }
}
static void chaosPanel(Canvas *c){
 cv_text(c,"GIANT FM-1",44,20,2,rgb(0xf6bf86),0);
 cv_text(c,toyShelf?"TOYS":"CHAOS JAM",560,12,3,rgb(0xf7eedc),1);
 if(!toyShelf)room_button(c,10,845,4,231,58,"TOYS  >");
 if(toyShelf){
  const char *labs[]={"CHICKEN","LOOP GRENADE","HANDS","RIBBON BRUSH","STEP SPRAY","CLEAR PAINT","STOP LOOP","CLEAR EVENTS","BACK"};
  for(int i=0;i<9;i++)room_button(c,i,92+312*(i%3),94+160*(i/3),296,140,labs[i]);
  return;
 }
 const char *labels[]={"MODE","BRUSH COLOR","INSTRUMENT"};
 const char *values[]={modePick==6?"SHUFFLE":modes[modePick],inkNames[paintHue],inkVoices[paintVoice]};
 const unsigned colors[]={0xffbd76,palette[paintHue],0xffebc8};
 for(int i=0;i<3;i++){
  int y=64+112*i;
  for(int side=0;side<2;side++){
   int n=i?6:7,k=((i==0?modePick:i==1?paintHue:paintVoice)+(side?1:n-1))%n;
   const char *title=i==0?(k==6?"SHUFFLE":modes[k]):i==1?inkNames[k]:inkVoices[k];
   int x=side?815:42,id=3*i+side*2;
   bool hover=startCard.focus==id||startCard.hover[0]==id||startCard.hover[1]==id;
   cv_rect(c,x,y+14,263,78,rgb(hover?0x3f4f54:0x182226));
   cv_frame(c,x,y+14,263,78,rgb(hover?0xffc58b:0x445358));
   char word[42];snprintf(word,sizeof word,side?"%s  >":"<  %s",title);
   int scale=cv_text_w(word,2)>248?1:2;
   cv_text(c,word,x+131,y+53-8*scale+(i==1?8:0),scale,rgb(hover?0xffdfac:0x98a9ab),1);
   if(i==1)cv_rect(c,x+106,y+24,50,9,rgb(palette[k]));
  }
  room_button(c,3*i+1,321,y,478,106,"");
  cv_rect(c,326,y+5,468,96,rgb(0x101a1e));
  selectorIcon(c,i,y+52,colors[i]);
  cv_text(c,labels[i],576,y+5,2,rgb(0xb4c3c5),1);
  cv_text(c,values[i],576,y+34,cv_text_w(values[i],3)>386?2:3,rgb(colors[i]),1);
  if(!i){
   bool enabled=modePick==6?randomDeck:modePick?!!(chaos&(1<<(modePick-1))):!chaos;
   cv_text(c,modePick?(enabled?"ON   /   PRESS TO DISABLE":"PRESS TO ENABLE"):"PRESS TO CLEAR EVENTS",560,y+80,1,rgb(enabled?0x80eed2:0xffca92),1);
  }else if(i==1)for(int j=0;j<6;j++){
   if(j==paintHue)cv_disc(c,480+32*j,y+83,10,rgb(0xffffff));
   cv_disc(c,480+32*j,y+83,7,rgb(palette[j]));
  }else cv_text(c,"RIBBON + STEP SPRAY",560,y+80,1,rgb(0x9bc8bd),1);
 }
 room_button(c,9,321,410,478,81,"PREVIEW");
 cv_text(c,pt.seed?"PASS THE LOOP":eventLabel(),172,438,2,rgb(0x80e4d0),1);
 cv_text(c,toolsFX[toy],946,438,2,rgb(0x80e4d0),1);
 room_button(c,11,44,512,338,90,jamMode?(lanPending&&jamMode==1?"ACCEPT":"LEAVE"):"HOST LAN");
 room_button(c,12,391,512,338,90,jamMode?"DISCONNECT":"JOIN LAN");
 room_button(c,13,738,512,338,90,"DONE");
}
