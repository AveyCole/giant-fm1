#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <winhttp.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
int pulse_replace(const char *tmp,const char *path){
 return MoveFileExA(tmp,path,MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)?0:-1;
}
bool desktop_fetch(const char* url,const char* path,char* err,int cap){
 const char *host=NULL;
 if(!strncmp(url,"https://thefirmwarehub.com/",27))host="thefirmwarehub.com";
 if(!strncmp(url,"https://github.com/",19))host="github.com";
 if(!host){snprintf(err,cap,"Unsupported Hub link");return false;}
 WCHAR domain[64],route[512];
 MultiByteToWideChar(CP_UTF8,0,host,-1,domain,64);
 if(!MultiByteToWideChar(CP_UTF8,0,url+8+strlen(host),-1,route,512))return false;
 HINTERNET s=WinHttpOpen(L"GiantFM1 (Windows)",WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,NULL,NULL,0),c=NULL,r=NULL;
 FILE *f=NULL;bool ok=false;DWORD status=0,n=sizeof(status),size=0;
 char tmp[600];snprintf(tmp,sizeof tmp,"%s.part",path);
 if(!s)goto cleanup;
 WinHttpSetTimeouts(s,12000,15000,15000,30000);
 c=WinHttpConnect(s,domain,443,0);if(!c)goto cleanup;
 r=WinHttpOpenRequest(c,L"GET",route,NULL,NULL,NULL,WINHTTP_FLAG_SECURE);
 if(!r||!WinHttpSendRequest(r,NULL,0,NULL,0,0,0)||!WinHttpReceiveResponse(r,NULL))goto cleanup;
 if(!WinHttpQueryHeaders(r,WINHTTP_QUERY_STATUS_CODE|WINHTTP_QUERY_FLAG_NUMBER,NULL,&status,&n,NULL)||status!=200)goto cleanup;
 f=fopen(tmp,"wb");if(!f)goto cleanup;
 for(;;){
  char data[16384];DWORD got;
  if(!WinHttpReadData(r,data,sizeof data,&got))goto cleanup;
  if(!got)break;
  size+=got;if(size>32*1024*1024||fwrite(data,1,got,f)!=got)goto cleanup;
 }
 int e=fclose(f);f=NULL;
 if(!e&&size)ok=MoveFileExA(tmp,path,MOVEFILE_REPLACE_EXISTING);
cleanup:
 if(!ok){if(status&&status!=200)snprintf(err,cap,"HTTP %lu",status);else snprintf(err,cap,"Download failed (%lu)",GetLastError());}
 if(f)fclose(f);if(!ok)remove(tmp);
 if(r)WinHttpCloseHandle(r);if(c)WinHttpCloseHandle(c);if(s)WinHttpCloseHandle(s);return ok;
}
void *cart_load(const char* name){
 char file[MAX_PATH];GetModuleFileNameA(NULL,file,sizeof file);
 char *p=strrchr(file,'\\');if(!p||p-file>MAX_PATH-80||strncmp(name,"libcart_",8)||strpbrk(name,"/\\:"))return NULL;
 snprintf(p+1,75,"cartridges\\%.*s.dll",(int)strlen(name)-3,name);
 return LoadLibraryExA(file,NULL,LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR|LOAD_LIBRARY_SEARCH_SYSTEM32);
}
void *cart_lookup(void *h,const char *name){return (void*)GetProcAddress(h,name);}

