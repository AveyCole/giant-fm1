static bool roomPage,roomReveal,roomField;
static int roomError;
static int room_hit(V3 p){
 int x=(int)(p.x*1000+560),y=(int)(310-p.y*1000);
 if(x<40||x>=1080)return -1;
 if(y>=510&&y<600)return 20+(x-40)/347;
 if(jamMode)return -1;
 if(y>=248&&y<492)return ((y-248)/61)*5+(x-40)/208;
 if(y>=85&&y<155)return 23;
 if(y>=160&&y<232)return 24;
 return -1;
}
static void room_action(int k){
 roomError=0;startCard.paint=-1;
 if(k==22){roomPage=false;roomReveal=false;startCard.focus=8;return;}
 if(jamMode){
  if(k==20){jam_stop();roomReveal=false;startCard.focus=20;}
  else if(k==21)roomReveal=!roomReveal;
  return;
 }
 char *str=roomField?roomPass:roomIP;int n=strlen(str);
 if(k==23||k==24)roomField=k==24;
 else if(k==18)roomField=!roomField;
 else if(k==19)roomReveal=!roomReveal;
 else if(k==17&&n)str[n-1]=0;
 else if(k>=0&&k<=16){
  if(roomField&&k<16&&n<32){str[n]=roomHex[k];str[n+1]=0;}
  if(!roomField&&(k<10||k==16)&&n<15){str[n]=k==16?'.':roomHex[k];str[n+1]=0;}
 }else if(k==20){
  if(!room_generate()){roomError=2;return;}
  jam_choose(3);roomReveal=false;startCard.focus=22;
 }else if(k==21){
  int a,b,c,d;char extra;
  if(sscanf(roomIP,"%3d.%3d.%3d.%3d%c",&a,&b,&c,&d,&extra)!=4||a<1||a>=224||
     b<0||b>255||c<0||c>255||d<0||d>255||strlen(roomPass)!=32){roomError=1;return;}
  jam_choose(4);roomReveal=false;startCard.focus=22;
 }
}
static void room_button(Canvas *c,int k,int x,int y,int w,int h,const char *text){
 bool over=startCard.hover[0]==k||startCard.hover[1]==k;
 bool focus=startCard.focus==k;
 cv_rect(c,x,y,w,h,rgb(over?0x804628:focus?0x285653:0x203039));
 cv_rect(c,x,y,w,3,rgb(over?0xffad66:focus?0x81e9ce:0x40545a));
 cv_text(c,text,x+w/2,y+h/2-11,2,rgb(over?0xffd59b:0xeef7f0),1);
}
static void room_draw_panel(Canvas *c){
 int mode=jamMode,state=jamState;
 char label[88];
 cv_text(c,"PRIVATE JAM",40,22,3,rgb(0xffe8cf),0);
 snprintf(label,sizeof label,"UDP 39742    /    %d OF 8",roomCount);
 cv_text(c,label,1080,30,2,rgb(0x81e9ce),2);
 room_button(c,23,40,85,1040,68,mode==3?"YOU ARE HOSTING   /   SHARE YOUR IPV4 ADDRESS":roomIP[0]?roomIP:"HOST IPV4 ADDRESS");
 char key[48]={0};int j=0;
 for(int i=0;roomPass[i];i++){if(i&&!(i%4))key[j++]=' ';key[j++]=roomReveal?roomPass[i]:'*';}
 room_button(c,24,40,160,1040,68,key[0]?key:"ROOM PASSWORD");
 if(!mode){
  cv_rect(c,40,roomField?160:85,7,68,rgb(0xffaa65));
  for(int i=0;i<20;i++){
   char digit[2]={i<16?roomHex[i]:'.',0};
   room_button(c,i,40+i%5*208,248+i/5*61,201,55,i==17?"DELETE":i==18?"FIELD":i==19?(roomReveal?"HIDE":"SHOW"):digit);
  }
  if(roomError)cv_text(c,roomError==1?"CHECK IPV4 AND 32 PASSWORD DIGITS":"RANDOM SOURCE UNAVAILABLE",560,493,1,rgb(0xff9966),1);
 }else{
  const char *status=state==1?"CONNECTING":state==4?"CANNOT OPEN PORT":state==5?"DISCONNECTED":state==6?"CHECK ADDRESS, PASSWORD OR ROUTER":mode==3&&roomCount==1?"WAITING FOR PLAYERS":"LIVE";
  cv_text(c,status,560,292,3,rgb(0xffbd85),1);
  cv_text(c,mode==3?"REVEAL YOUR PASSWORD TO SHARE IT PRIVATELY":"USE THE SAME ROOM PASSWORD AS YOUR HOST",560,368,2,rgb(0xb6cdc9),1);
#ifdef _WIN32
  if(mode==3&&roomReveal)cv_text(c,"CTRL+C COPIES THE PASSWORD",560,457,2,rgb(0x81e9ce),1);
#endif
  cv_text(c,"BACK KEEPS THE JAM RUNNING",560,417,2,rgb(0xb6cdc9),1);
 }
 room_button(c,20,40,510,338,90,mode?(mode==3?"END ROOM":"LEAVE"):"HOST ONLINE");
 room_button(c,21,387,510,338,90,mode?(roomReveal?"HIDE":"SHOW PASSWORD"):"JOIN ONLINE");
 room_button(c,22,734,510,338,90,"BACK");
}

#ifdef _WIN32
bool room_key(int c){
 if(!startCard.open||!roomPage)return false;
 if(c==3&&jamMode==3&&roomReveal){
  HWND window=GetActiveWindow();
  if(window&&OpenClipboard(window)){
   HGLOBAL h=GlobalAlloc(GMEM_MOVEABLE,33);
   char *p=h?GlobalLock(h):NULL;
   if(p){
    memcpy(p,roomPass,33);GlobalUnlock(h);
    if(EmptyClipboard()&&SetClipboardData(CF_TEXT,h))h=NULL;
   }
   if(h)GlobalFree(h);
   CloseClipboard();
  }
  return true;
 }
 if(jamMode)return false;
 if(c==22&&roomField){
  if(OpenClipboard(NULL)){
   HANDLE h=GetClipboardData(CF_TEXT);
   const char *s=h?GlobalLock(h):NULL;
   if(s){
    char tmp[33]={0};int n=0,ok=0;
    SIZE_T limit=GlobalSize(h);
    for(SIZE_T i=0;i<limit&&i<80;i++){
     int ch=(unsigned char)s[i];
     if(!ch){ok=n==32;break;}
     if(ch==' '||ch=='-'||ch==10||ch==13)continue;
     if(ch>='a'&&ch<='f')ch-=32;
     if(n>=32||!strchr(roomHex,ch))break;
     tmp[n++]=ch;
    }
    if(ok){memcpy(roomPass,tmp,33);roomError=0;startCard.paint=-1;}
    crypto_wipe(tmp,sizeof tmp);GlobalUnlock(h);
   }
   CloseClipboard();
  }
  return true;
 }
 if(c==8){room_action(17);return true;}
 if(c==9){room_action(18);return true;}
 if(c=='.'){room_action(16);return true;}
 if(c>='a'&&c<='f')c-=32;
 if(c>0&&c<128){
  const char *digit=strchr(roomHex,c);
  if(digit){room_action((int)(digit-roomHex));return true;}
 }
 return false;
}
#endif

