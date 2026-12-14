// Cocoa overlay and in-world monitor. All WebKit and GL work is on the main thread.
#include "SDL.h"
#include "SDL_syswm.h"
#include "web.h"
#include "gfx.h"
#include "canvas.h"
#include <dlfcn.h>
#include <stdlib.h>
#include <string.h>
typedef struct { double x,y,w,h; } R;
extern id objc_getClass(const char*);
extern Class objc_allocateClassPair(Class,const char*,size_t);
extern void objc_registerClassPair(Class);
extern signed char class_addMethod(Class,SEL,void(*)(void),const char*);
extern void *CGColorSpaceCreateDeviceRGB(void);
extern void CGColorSpaceRelease(void*);
extern void *CGBitmapContextCreate(void*,size_t,size_t,size_t,size_t,void*,unsigned);
extern void CGContextDrawImage(void*,R,void*);
extern void CGContextRelease(void*);
@interface FMNative
+(id)alloc;
-(id)init;
-(id)initWithFrame:(R)r;
-(void)setFrame:(R)r;
-(void)addSubview:(id)v;
-(void)setHidden:(signed char)b;
-(void)setAutoresizingMask:(unsigned long)m;
-(void)setTitle:(id)t;
-(void)setTarget:(id)t;
-(void)setAction:(SEL)s;
-(void)setStringValue:(id)t;
-(id)stringValue;
-(const char*)UTF8String;
+(id)stringWithUTF8String:(const char*)s;
+(id)URLWithString:(id)t;
+(id)requestWithURL:(id)u;
-(id)loadRequest:(id)r;
-(id)URL;
-(id)absoluteString;
-(id)contentView;
-(R)bounds;
-(signed char)makeFirstResponder:(id)v;
-(id)goBack;
-(id)reload;
-(signed char)isLoading;
+(id)numberWithDouble:(double)d;
-(void)setSnapshotWidth:(id)n;
-(void)setAfterScreenUpdates:(signed char)b;
-(void)takeSnapshotWithConfiguration:(id)c completionHandler:(void(^)(id,id))fn;
-(void*)CGImageForProposedRect:(R*)r context:(id)c hints:(id)h;
-(void)evaluateJavaScript:(id)script completionHandler:(id)fn;
-(void)go:(id)s;
-(void)leave:(id)s;
-(void)back:(id)s;
-(void)home:(id)s;
-(void)refresh:(id)s;
@end
#define C(x) objc_getClass(x)
static id window,root,panel,browser,field,actions;
static int active,inFlight,dirty;
static unsigned texture;
static uint32_t screen[800*600];
static id str(const char*t){return [C("NSString") stringWithUTF8String:t];}
static void navigate(const char*url){
 if(!url||!*url)return;
 char buf[4096];
 if(strncasecmp(url,"https://",8)&&strncasecmp(url,"http://",7)){
  if(strchr(url,':'))return;
  snprintf(buf,sizeof buf,"https://%s",url);url=buf;
 }
 id text=str(url),u=[C("NSURL") URLWithString:text];
 if(u){[field setStringValue:text];[browser loadRequest:[C("NSURLRequest") requestWithURL:u]];[window makeFirstResponder:browser];}
}
void web_home(void){navigate("https://www.youtube.com/");}
void web_reload(void){[browser reload];}
void web_back(void){[browser goBack];}
static void buttonAction(id self,SEL sel,id sender){
 if(sel==@selector(leave:)){
  active=0;[panel setHidden:1];[window makeFirstResponder:root];return;
 }
 if(sel==@selector(back:))web_back();
 if(sel==@selector(home:))web_home();
 if(sel==@selector(refresh:))web_reload();
 if(sel==@selector(go:))navigate([[field stringValue] UTF8String]);
}
static void button(const char*label,SEL action,double x,double w){
 id b=[[C("NSButton") alloc] initWithFrame:(R){x,[root bounds].h-41,w,34}];
 [b setTitle:str(label)];[b setAutoresizingMask:8];[b setTarget:actions];[b setAction:action];[panel addSubview:b];
}
void studioWindow(SDL_Window*w){
 SDL_SysWMinfo info;SDL_VERSION(&info.version);
 if(SDL_GetWindowWMInfo(w,&info)&&info.subsystem==SDL_SYSWM_COCOA){
  window=(id)info.info.cocoa.window;root=[window contentView];
 }
}
bool studioActive(void){return active!=0;}
void studioToggle(void){
 if(active){buttonAction(actions,@selector(leave:),0);return;}
 if(!root)return;
 if(!browser){
  if(!dlopen("/System/Library/Frameworks/WebKit.framework/WebKit",RTLD_NOW|RTLD_LOCAL))return;
  Class k=objc_allocateClassPair((Class)C("NSObject"),"GiantFMStudioActions",0);
  if(!k)return;
  SEL sels[]={@selector(leave:),@selector(go:),@selector(refresh:),@selector(home:),@selector(back:)};
  for(int i=0;i<5;i++)class_addMethod(k,sels[i],(void(*)(void))buttonAction,"v@:@");
  objc_registerClassPair(k);actions=[[(id)k alloc] init];
  R box=[root bounds];
  panel=[[C("NSView") alloc] initWithFrame:box];[panel setAutoresizingMask:18];
  browser=[[C("WKWebView") alloc] initWithFrame:(R){0,0,box.w,box.h-48}];
  if(!browser)return;
  [browser setAutoresizingMask:18];[panel addSubview:browser];
  button("Return to room",@selector(leave:),6,145);button("Back",@selector(back:),154,70);
  button("Home",@selector(home:),226,70);button("Reload",@selector(refresh:),298,80);
  field=[[C("NSTextField") alloc] initWithFrame:(R){386,box.h-37,box.w-398,27}];
  [field setAutoresizingMask:10];[field setTarget:actions];[field setAction:@selector(go:)];
  [panel addSubview:field];[root addSubview:panel];
  web_home();
 }
 active=1;[panel setHidden:0];[window makeFirstResponder:browser];
}
void web_frame(void){
 static Uint32 last;
 if(!texture){
  Canvas c={screen,800,600};cv_clear(&c,rgb(0x101a24));
  cv_text(&c,"STUDIO BROWSER",400,195,4,rgb(0x84ead5),1);
  cv_text(&c,"CLICK TO OPEN   /   TAB",400,315,3,rgb(0xffdbac),1);
  texture=gfx_tex_create(800,600,screen,false);
 }
 if(dirty){dirty=0;gfx_tex_update(texture,800,600,screen);}
 // The foreground WKWebView is already composited by Cocoa.
 if(!browser||inFlight||studio_guest()||(active&&!studio_sharing()))return;
 if(SDL_GetTicks()-last<(active?50u:33u))return;
 static id config;
 if(!config){
  config=[[C("WKSnapshotConfiguration") alloc] init];
  [config setSnapshotWidth:[C("NSNumber") numberWithDouble:800]];
  [config setAfterScreenUpdates:0];
 }
 last=SDL_GetTicks();inFlight=1;
 [browser takeSnapshotWithConfiguration:config completionHandler:^(id image,id error){
  inFlight=0;if(!image)return;
  void*cg=[image CGImageForProposedRect:NULL context:0 hints:0];if(!cg)return;
  static void *ctx;
  if(!ctx){
   void*cs=CGColorSpaceCreateDeviceRGB();if(!cs)return;
   ctx=CGBitmapContextCreate(screen,800,600,8,3200,cs,1);
   CGColorSpaceRelease(cs);
  }
  if(ctx){CGContextDrawImage(ctx,(R){0,0,800,600},cg);dirty=1;}
 }];
}
unsigned web_tex(void){return texture;}
void web_bind(void*a,void*b){}
int web_w(void){return 800;}int web_h(void){return 600;}
int browser_pixels(uint32_t *dst){
 if(!browser)return 0;
 for(int y=0;y<240;y++)for(int x=0;x<320;x++)*dst++=screen[(y*5/2+1)*800+x*5/2+1];
 return 1;
}
static void pageCommand(const char *s){
 if(browser)[browser evaluateJavaScript:str(s) completionHandler:0];
}
void web_touch(int a,float x,float y){
 if(a)return;
 if(!browser){studioToggle();return;}
 char command[320];
 snprintf(command,sizeof command,"(()=>{const e=document.elementFromPoint(innerWidth*%d/10000,innerHeight*%d/10000);if(e){e.focus();e.click()}})()",(int)(x*10000),(int)(y*10000));
 pageCommand(command);
}
void web_scroll(int d){
 char command[64];snprintf(command,sizeof command,"window.scrollBy(0,%d)",d);pageCommand(command);
}
void web_type(const char*t,int k){
 if(k==1)pageCommand("document.execCommand('delete')");
 else if(k==2)pageCommand("document.activeElement.form?.requestSubmit()");
 else if(t)while(*t){
  char command[120];snprintf(command,sizeof command,"document.execCommand('insertText',false,String.fromCharCode(%u))",(unsigned char)*t++);
  pageCommand(command);
 }
}
bool web_take_keys(void){return false;}
bool web_loading(void){return [browser isLoading];}

