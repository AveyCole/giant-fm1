const $=s=>document.getElementById(s),canvas=$('stage'),go=$('go'),msg=$('status')
function fail(e){console.error(e);$('error').textContent=String(e?.message||e).slice(0,250)}
onerror=(m,s,l,c,e)=>fail(e||m);onunhandledrejection=e=>fail(e.reason)
var Module={canvas,onAbort:fail}
async function boot(){
 if(!crossOriginIsolated){
  if(!navigator.serviceWorker)throw Error('Open in a secure, standalone tab in Chrome or Edge.')
  await navigator.serviceWorker.register('./isolate.js')
  await navigator.serviceWorker.ready
  if(sessionStorage.jwreload)throw Error('Browser isolation unavailable. Open the page directly in a new tab with service workers enabled.')
  sessionStorage.jwreload='1';location.reload();return
 }
 delete sessionStorage.jwreload
 const core=new Promise((ok,no)=>{Module.onRuntimeInitialized=ok;let s=document.createElement('script');s.src='game.js';s.onerror=no;document.head.append(s)})
 const names=['cart_art','robot','chicken','radio','potato']
 let loaded=0
 await Promise.all(names.map(async(name,i)=>{
  let response=await fetch(name+'.bin');if(!response.ok)throw Error(name+' missing')
  let data=await response.arrayBuffer();await core;Module.HEAPU8.set(new Uint8Array(data),Module._asset(i));go.textContent='Loading '+(++loaded)+' / 5'
 }))
 const fs=Module.FS;fs.mkdir('/save')
 try{fs.mount(Module.IDBFS,{autoPersist:true},'/save');await new Promise(resolve=>fs.syncfs(true,resolve))}catch(e){console.warn(e)}
 go.disabled=false;go.textContent='Enter studio  →';msg.textContent='Click to enable audio. Use WASD to walk and right-drag to look.'
}
let lastClick=false,pending=0,down=false,right=false,ux=0,uy=0,dx=0,dy=0,prev=0,keys=new Set(),held=new Set(),ctx,device,ready=false
const notes='z x cv b njk',key=k=>+keys.has(k)
function jump(){if(ready)Module._jump(+$('place').value)}
$('place').onchange=jump;$('home').onclick=jump;$('room').onclick=()=>pending|=8;$('menu').onclick=()=>pending|=4
$('help').onclick=()=>$('guide').showModal();$('closeHelp').onclick=()=>$('guide').close()
$('full').onclick=()=>document.fullscreenElement?document.exitFullscreen():document.documentElement.requestFullscreen()
$('mute').onclick=async()=>{if(ctx.state==='running')await ctx.suspend();else await ctx.resume();$('mute').textContent=ctx.state==='running'?'Mute':'Unmute'}
function coords(e){ux=e.clientX/innerWidth*2-1;uy=1-e.clientY/innerHeight*2}
canvas.oncontextmenu=e=>e.preventDefault()
canvas.onpointerdown=e=>{canvas.setPointerCapture(e.pointerId);coords(e);if(e.button===2)right=true;else {down=true;pending|=1}}
canvas.onpointermove=e=>{coords(e);if(right){dx+=e.movementX*.003;dy+=e.movementY*.003}}
canvas.onpointerup=canvas.onpointercancel=()=>{down=right=false}
onkeydown=e=>{
 if(!ready||e.repeat||$('guide').open||e.altKey||e.ctrlKey||e.metaKey)return
 const k=e.key.toLowerCase();keys.add(k)
 if(k==='m')pending|=4;if(k==='r')pending|=8
 if(/^[0-6]$/.test(k)){$('place').value=Number(k)-1;jump()}
 const i=notes.indexOf(k);if(i>=0&&k!==' '){Module._note(i+7,1);held.add(k)}
 if(k===' ')e.preventDefault()
}
onkeyup=e=>{let k=e.key.toLowerCase();keys.delete(k);if(held.delete(k))Module._note(notes.indexOf(k)+7,0)}
onblur=()=>{for(const k of held)Module._note(notes.indexOf(k)+7,0);held.clear();if(ready)Module._releaseNotes();keys.clear();down=right=false;pending=0}
function frame(t){
 const ratio=Math.min(1,1440/innerWidth),w=Math.round(innerWidth*ratio),h=Math.round(innerHeight*ratio)
 if(canvas.width!==w||canvas.height!==h){canvas.width=w;canvas.height=h}
 const dt=Math.min(.05,(t-prev)/1000);prev=t
 const pad=navigator.getGamepads?.().find(x=>x?.mapping==='standard'),btn=i=>pad?.buttons[i]?.pressed,ax=i=>Math.abs(pad?.axes[i])>.18?pad.axes[i]:0
 let click=down||pending&1||lastClick
 let bits=pending|(down||key(' ')||btn(0)||btn(7)?1:0)|(key('f')||btn(1)?2:0)|(btn(9)?4:0)|(btn(2)?8:0)|(key('t')?16:0)
 canvas.dataset.fm=Module._drawWeb(w,h,dt,dx+dt*(ax(2)+key('arrowright')-key('arrowleft'))*2,dy+dt*(ax(3)+key('arrowdown')-key('arrowup'))*2,key('d')-key('a')+ax(0),key('w')-key('s')-ax(1),click?ux:0,click?uy:0,bits,key('e')-key('q')+Number(!!btn(5))-Number(!!btn(4)))
 lastClick=down;pending=dx=dy=0;requestAnimationFrame(frame)
}
go.onclick=async()=>{
 go.disabled=true;go.textContent='Starting audio…'
 ctx=new AudioContext({sampleRate:32000,latencyHint:'interactive'});await ctx.resume();await ctx.audioWorklet.addModule('sound.js')
 const offset=Module._launch();if(!offset)throw Error('Unable to start WebGL 2 or audio.')
 device=new AudioWorkletNode(ctx,'stereo',{numberOfInputs:0,outputChannelCount:[2],processorOptions:{buffer:Module.HEAPU8.buffer,offset}})
 device.onprocessorerror=()=>fail('Audio worklet stopped');device.connect(ctx.destination)
 ready=true;$('cover').hidden=true;requestAnimationFrame(frame);setTimeout(jump,300)
}
boot().catch(fail)
$('save').onclick=()=>{
 Module._saveKit();$('save').textContent='Saving…'
 Module.FS.syncfs(false,e=>{$('save').textContent=e?'Save failed':'Saved';setTimeout(()=>{$('save').textContent='Save'},2000)})
}
let midi,input
const ports=$('ports')
function selectPort(){
 if(input){input.onmidimessage=null;input.close();Module._releaseNotes()}
 input=midi.inputs.get(ports.value)
 if(input)input.onmidimessage=e=>{if(e.data.length===3)Module._webmidi(...e.data)}
 localStorage.jwInput=input?.name||''
}
ports.onchange=selectPort
$('midi').onclick=async()=>{
 try{
 if(!navigator.requestMIDIAccess)throw Error('Web MIDI unavailable in this browser.')
 midi=await navigator.requestMIDIAccess({sysex:false})
 const refresh=()=>{
  let preferred=localStorage.jwInput
  ports.replaceChildren(new Option('Off',''))
  for(const [id,device] of midi.inputs)ports.add(new Option(device.name,id,false,device.name===preferred))
  ports.hidden=false
  if(input?.id!==ports.value)selectPort()
 }
 midi.onstatechange=refresh;refresh();$('midi').textContent='Refresh MIDI'
 }catch(e){$('midistatus').textContent=e.message}
}
if(!crossOriginIsolated){$('go').textContent='Preparing audio…'}
