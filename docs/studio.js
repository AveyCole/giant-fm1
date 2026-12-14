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
  let response=await fetch(name+'.model.json');if(!response.ok)throw Error(name+' missing')
  const bytes=Uint8Array.from(atob(await response.json()),ch=>ch.charCodeAt(0));let data=await new Response(new Blob([bytes]).stream().pipeThrough(new DecompressionStream('gzip'))).arrayBuffer();await core;Module.HEAPU8.set(new Uint8Array(data),Module._asset(i));go.textContent='Loading '+(++loaded)+' / 5'
 }))
 const fs=Module.FS;fs.mkdir('/save')
 try{fs.mount(Module.IDBFS,{autoPersist:true},'/save');await new Promise(resolve=>fs.syncfs(true,resolve))}catch(e){console.warn(e)}
 go.disabled=false;go.textContent='Enter studio  →';msg.textContent=touch?'Tap to enable audio. Landscape gives you more room to play.':'Click to enable audio. Use WASD to walk and right-drag to look.'
}
let lastClick=false,pending=0,down=false,right=false,ux=0,uy=0,dx=0,dy=0,prev=0,keys=new Set(),held=new Set(),ctx,device,ready=false
const notes='z x cv b njk',key=k=>+keys.has(k)

const touch=matchMedia('(any-pointer:coarse)').matches||navigator.maxTouchPoints>0
const axis={walk:[0,0],look:[0,0]},contacts=new Map()
let owner=null
function cancelTouches(){
 for(const release of [...contacts.values()])release()
 owner=null;down=right=false;pending=dx=dy=0;lastClick=false
}
function bindPad(el,update){
 el.onpointerdown=e=>{
  if(!ready||el.classList.contains('pressed'))return
  e.preventDefault();el.setPointerCapture(e.pointerId);el.classList.add('pressed')
  const stop=()=>{contacts.delete(e.pointerId);el.classList.remove('pressed');el.onpointermove=null;update(null)}
  contacts.set(e.pointerId,stop)
  el.onpointermove=m=>{if(m.pointerId===e.pointerId)update(m)}
  el.onpointerup=el.onpointercancel=el.onlostpointercapture=m=>{if(m.pointerId===e.pointerId&&contacts.has(m.pointerId))stop()}
  update(e)
 }
}
if(touch){
 document.documentElement.classList.add('touch')
 const nav=document.querySelector('nav')
 for(const id of ['room','mute','wav','save','help','full'])$(id).classList.add('extra')
 if(!document.fullscreenEnabled)$('full').hidden=true
 $('more').onclick=()=>$('more').setAttribute('aria-expanded',nav.classList.toggle('expanded'))
 nav.addEventListener('click',e=>{if(e.target.id!=='more'){nav.classList.remove('expanded');$('more').setAttribute('aria-expanded','false')}})
 document.querySelector('#guide p').textContent='Move with the left stick and look with the right. Tap or drag on instruments. Aim the center dot and hold Grip to pick up objects. Hold either curved arrow to turn a knob. Tap Keys for an eight-note keyboard. Hold several notes to play chords.'
 for(const id of ['walk','look'])bindPad($(id),e=>{
  const rect=$(id).getBoundingClientRect(),r=rect.width/2
  let x=e?e.clientX-rect.left-r:0,y=e?e.clientY-rect.top-r:0
  const len=Math.hypot(x,y),scale=len<4?0:1/Math.max(len,r*.73)
  axis[id]=[x*scale,y*scale]
  $(id).firstElementChild.style.transform='translate('+x*scale*r*.55+'px,'+y*scale*r*.55+'px)'
 })
 for(const id of ['grip','toss','leftTurn','rightTurn'])bindPad($(id),e=>{if(e&&e.type==='pointerdown')pending|=id==='toss'?16:2})
 $('showKeys').onclick=()=>{cancelTouches();$('keys').hidden=!$('keys').hidden;$('showKeys').setAttribute('aria-expanded',!$('keys').hidden)}
 for(let j=0;j<8;j++){
  const button=document.createElement('button');button.textContent=j+1;$('keys').append(button)
  bindPad(button,e=>{if(!e||e.type==='pointerdown')Module._note([7,9,11,12,14,16,18,19][j],e?1:0)})
 }
 addEventListener('resize',cancelTouches)
 document.addEventListener('visibilitychange',()=>{if(document.hidden)window.onblur()})
 $('guide').addEventListener('close',cancelTouches)
}
const pressing=id=>+$(id).classList.contains('pressed')
function jump(){if(touch)cancelTouches();if(ready)Module._jump(+$('place').value)}
$('place').onchange=jump;$('home').onclick=jump;$('room').onclick=()=>pending|=8;$('menu').onclick=()=>pending|=4
$('help').onclick=()=>$('guide').showModal();$('closeHelp').onclick=()=>$('guide').close()
$('full').onclick=()=>document.fullscreenElement?document.exitFullscreen():document.documentElement.requestFullscreen()
$('mute').onclick=async()=>{if(ctx.state==='running')await ctx.suspend();else await ctx.resume();$('mute').textContent=ctx.state==='running'?'Mute':'Unmute'}
function coords(e){ux=e.clientX/innerWidth*2-1;uy=1-e.clientY/innerHeight*2}
canvas.oncontextmenu=e=>e.preventDefault()
canvas.onpointerdown=e=>{if(owner!==null)return;owner=e.pointerId;canvas.setPointerCapture(e.pointerId);coords(e);if(e.button===2)right=true;else {down=true;pending|=1}}
canvas.onpointermove=e=>{if(owner!==e.pointerId&&!(owner===null&&e.pointerType==='mouse'))return;coords(e);if(right){dx+=e.movementX*.003;dy+=e.movementY*.003}}
canvas.onpointerup=canvas.onpointercancel=canvas.onlostpointercapture=e=>{if(owner===e.pointerId){owner=null;down=right=false}}
onkeydown=e=>{
 if(!ready||e.repeat||$('guide').open||e.altKey||e.ctrlKey||e.metaKey)return
 const k=e.key.toLowerCase();keys.add(k)
 if(k==='m')pending|=4;if(k==='r')pending|=8
 if(/^[0-6]$/.test(k)){$('place').value=Number(k)-1;jump()}
 const i=notes.indexOf(k);if(i>=0&&k!==' '){Module._note(i+7,1);held.add(k)}
 if(k===' ')e.preventDefault()
}
onkeyup=e=>{let k=e.key.toLowerCase();keys.delete(k);if(held.delete(k))Module._note(notes.indexOf(k)+7,0)}
onblur=()=>{cancelTouches();for(const k of held)Module._note(notes.indexOf(k)+7,0);held.clear();if(ready)Module._releaseNotes();keys.clear();down=right=false;pending=0}
function frame(t){
 const ratio=Math.min(1,1440/innerWidth),w=Math.round(innerWidth*ratio),h=Math.round(innerHeight*ratio)
 if(canvas.width!==w||canvas.height!==h){canvas.width=w;canvas.height=h}
 const dt=Math.min(.05,(t-prev)/1000);prev=t
 const pad=navigator.getGamepads?.().find(x=>x?.mapping==='standard'),btn=i=>pad?.buttons[i]?.pressed,ax=i=>Math.abs(pad?.axes[i])>.18?pad.axes[i]:0
 let click=down||pending&1||lastClick
 const turn=pressing('rightTurn')-pressing('leftTurn')
 let bits=pending|(turn||pressing('grip')?2:0)|(pressing('toss')?16:0)|(down||key(' ')||btn(0)||btn(7)?1:0)|(key('f')||btn(1)?2:0)|(btn(9)?4:0)|(btn(2)?8:0)|(key('t')?16:0)
 canvas.dataset.fm=Module._drawWeb(w,h,dt,dx+dt*(axis.look[0]+ax(2)+key('arrowright')-key('arrowleft'))*2,dy+dt*(axis.look[1]+ax(3)+key('arrowdown')-key('arrowup'))*2,key('d')-key('a')+ax(0)+axis.walk[0],key('w')-key('s')-ax(1)-axis.walk[1],click?ux:0,click?uy:0,bits,turn+key('e')-key('q')+Number(!!btn(5))-Number(!!btn(4)))
 lastClick=down;pending=dx=dy=0;requestAnimationFrame(frame)
}
go.onclick=async()=>{
 go.disabled=true;go.textContent='Starting audio…'
 ctx=new AudioContext({sampleRate:32000,latencyHint:'interactive'});await ctx.resume();await ctx.audioWorklet.addModule('sound.js')
 const offset=Module._launch();if(!offset)throw Error('Unable to start WebGL 2 or audio.')
 device=new AudioWorkletNode(ctx,'stereo',{numberOfInputs:0,outputChannelCount:[2],processorOptions:{buffer:Module.HEAPU8.buffer,offset}})
 device.onprocessorerror=()=>fail('Audio worklet stopped');device.connect(ctx.destination)
 ready=true;$('wav').disabled=false;$('hands').hidden=!touch;$('cover').hidden=true;requestAnimationFrame(frame);setTimeout(()=>{if(!contacts.size&&owner===null)jump()},300)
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



$('wav').onclick=()=>{document.exitPointerLock?.();$('wavFiles').click()}
let wavTimer
$('wavFiles').onchange=async e=>{
 const list=Array.from(e.target.files),fs=Module.FS
 e.target.value='';$('wav').disabled=true
 const status=$('wavStatus')
 clearTimeout(wavTimer)
 function report(s){status.style.padding=s?'8px 14px':'';status.textContent=s}
 let count=0
 try{
  for(const file of list){
   report('Reading '+file.name)
   if(!/\.wav$/i.test(file.name)||file.size>96*1024*1024)continue
   const base=file.name.slice(0,-4).replace(/[^a-z0-9 _.-]/gi,'_').replace(/^\.+/,'').slice(0,90)||'sample'
   let name=base+'.wav',suffix=1
   while(fs.analyzePath('/save/Pulse/'+name).exists)name=base+' '+(++suffix)+'.wav'
   const path='/save/Pulse/'+name
   const bytes=new Uint8Array(await file.arrayBuffer())
   fs.writeFile(path,bytes)
   Module.HEAPU8.set(new TextEncoder().encode(name+'\0'),Module._wavName())
   const slot=Module._wavAdd()
   if(slot<0){fs.unlink(path);if(slot===-2)break;continue}
   count++
  }
  await new Promise((ok,no)=>fs.syncfs(false,e=>e?no(e):ok()))
  report(count+' of '+list.length+' WAVs added · '+(count?'Pulse / Patchwork FILES':'Check file type, length or free slots'))
 }catch(err){report('Import error · '+err.message)}
 finally{$('wav').disabled=false;wavTimer=setTimeout(()=>report(''),6000)}
}
