#include <initguid.h>
#define COBJMACROS
#include <mmdeviceapi.h>
#include <audioclient.h>
#include <avrt.h>
static atomic_uint dry,late,worstMix,water,blocks;
static atomic_bool nativeReady;
static HANDLE opened;
static void highwater(atomic_uint *p,unsigned v){if(v>atomic_load(p))atomic_store(p,v);}
// Keep the reserve in the endpoint itself. No second resampler or callback queue.
static HRESULT endpoint(void){
 IMMDeviceEnumerator *enumerator=NULL;
 IMMDevice *dev=NULL;
 IAudioClient *client=NULL;
 IAudioRenderClient *sink=NULL;
 HRESULT hr;
 UINT32 size=0,target=1024;
 WAVEFORMATEX fmt={WAVE_FORMAT_PCM,2,32000,128000,4,16,0};
 LARGE_INTEGER freq,t0,t1,last;
 QueryPerformanceFrequency(&freq);
#define CHECK_AUDIO(call) do{hr=(call);if(FAILED(hr))goto done;}while(0)
 CHECK_AUDIO(CoCreateInstance(&CLSID_MMDeviceEnumerator,NULL,CLSCTX_ALL,&IID_IMMDeviceEnumerator,(void**)&enumerator));
 CHECK_AUDIO(IMMDeviceEnumerator_GetDefaultAudioEndpoint(enumerator,eRender,eConsole,&dev));
 CHECK_AUDIO(IMMDevice_Activate(dev,&IID_IAudioClient,CLSCTX_ALL,NULL,(void**)&client));
 CHECK_AUDIO(IAudioClient_Initialize(client,AUDCLNT_SHAREMODE_SHARED,AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM|AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY|AUDCLNT_STREAMFLAGS_EVENTCALLBACK,800000,0,&fmt,NULL));
 CHECK_AUDIO(IAudioClient_SetEventHandle(client,refill));
 CHECK_AUDIO(IAudioClient_GetBufferSize(client,&size));
 CHECK_AUDIO(IAudioClient_GetService(client,&IID_IAudioRenderClient,(void**)&sink));
 if(size<1024){hr=E_FAIL;goto done;}
 bool started=false;
 while(running){
  UINT32 pad=0;
  CHECK_AUDIO(IAudioClient_GetCurrentPadding(client,&pad));
  QueryPerformanceCounter(&t0);
  if(started){
   highwater(&late,(unsigned)((t0.QuadPart-last.QuadPart)*1000/freq.QuadPart));
   if(!pad){atomic_fetch_add(&dry,1);if(target+256<=size&&target<2048)target+=256;}
  }
  last=t0;
  atomic_store(&water,target);
  while(pad<target&&size-pad>=128){
   int16_t pcm[256];BYTE *dst=NULL;
   QueryPerformanceCounter(&t0);
   mix_audio(pcm,128);
   QueryPerformanceCounter(&t1);
   highwater(&worstMix,(unsigned)((t1.QuadPart-t0.QuadPart)*1000000/freq.QuadPart));
   CHECK_AUDIO(IAudioRenderClient_GetBuffer(sink,128,&dst));
   memcpy(dst,pcm,sizeof pcm);
   CHECK_AUDIO(IAudioRenderClient_ReleaseBuffer(sink,128,0));
   pad+=128;atomic_fetch_add(&blocks,1);
  }
  if(!started){
   CHECK_AUDIO(IAudioClient_Start(client));
   started=true;nativeReady=true;SetEvent(opened);
  }
  WaitForSingleObject(refill,12);
 }
 IAudioClient_Stop(client);
done:
 if(sink)IAudioRenderClient_Release(sink);
 if(client)IAudioClient_Release(client);
 if(dev)IMMDevice_Release(dev);
 if(enumerator)IMMDeviceEnumerator_Release(enumerator);
 return hr;
#undef CHECK_AUDIO
}
static DWORD WINAPI native_audio(void *unused){
 HRESULT init=CoInitializeEx(NULL,COINIT_MULTITHREADED);
 DWORD idx=0;HANDLE priority=AvSetMmThreadCharacteristicsW(L"Pro Audio",&idx);
 if(!priority)SetThreadPriority(GetCurrentThread(),THREAD_PRIORITY_HIGHEST);
 do{
  HRESULT hr=endpoint();
  if(!nativeReady){fprintf(stderr,"Native audio unavailable %08lx\n",hr);SetEvent(opened);break;}
  if(running)WaitForSingleObject(refill,300);
 }while(running);
 if(priority)AvRevertMmThreadCharacteristics(priority);
 if(SUCCEEDED(init))CoUninitialize();
 return 0;
}
static void audio_report(void){
 if(nativeReady)fprintf(stderr,"Device blocks %u, empty wakes %u, max wake %u ms, max render %u us, target %u frames, peak %ld\n",
  atomic_load(&blocks),atomic_load(&dry),atomic_load(&late),atomic_load(&worstMix),atomic_load(&water),peak);
}

