const $=s=>document.getElementById(s),canvas=$('stage'),go=$('go'),msg=$('status')
function fail(e){console.error(e);$('error').textContent=String(e?.message||e).slice(0,250)}
onerror=(m,s,l,c,e)=>fail(e||m);onunhandledrejection=e=>fail(e.reason)
var Module={canvas,locateFile:(f,base)=>base+f+(f.endsWith(".wasm")?"?v=chord142":""),onAbort:fail}
async function boot(){
 if(!crossOriginIsolated){
  if(!navigator.serviceWorker)throw Error('Open in a secure, standalone tab in Chrome or Edge.')
  await navigator.serviceWorker.register('./isolate.js')
  await navigator.serviceWorker.ready
  if(sessionStorage.jwreload)throw Error('Browser isolation unavailable. Open the page directly in a new tab with service workers enabled.')
  sessionStorage.jwreload='1';location.reload();return
 }
 delete sessionStorage.jwreload
 const core=new Promise((ok,no)=>{Module.onRuntimeInitialized=ok;let s=document.createElement('script');s.src='game.js?v=chord142';s.onerror=no;document.head.append(s)})
 const names=['cart_art','robot','chicken','radio','potato']
 let loaded=0
 await Promise.all(names.map(async(name,i)=>{
  let response=await fetch(name+'.model.json');if(!response.ok)throw Error(name+' missing')
  const bytes=Uint8Array.from(atob(await response.json()),ch=>ch.charCodeAt(0));let data=await new Response(new Blob([bytes]).stream().pipeThrough(new DecompressionStream('gzip'))).arrayBuffer();await core;Module.HEAPU8.set(new Uint8Array(data),Module._asset(i));go.textContent='Loading '+(++loaded)+' / 5'
 }))
 const fs=Module.FS;fs.mkdir('/save')
 try{fs.mount(Module.IDBFS,{autoPersist:true},'/save');await new Promise(resolve=>fs.syncfs(true,resolve))}catch(e){console.warn(e)}
 go.disabled=false;go.textContent='Play solo';msg.textContent=touch?'Tap to enable audio. Landscape gives you more room to play.':'Click to enable audio. Use WASD to walk and right-drag to look.'
}
let lastClick=false,pending=0,down=false,right=false,ux=0,uy=0,dx=0,dy=0,prev=0,keys=new Set(),held=new Set(),ctx,device,ready=false
const notes='z x cv b njk',key=k=>+keys.has(k)

const touch=matchMedia('(any-pointer:coarse)').matches||navigator.maxTouchPoints>0
const axis={walk:[0,0],look:[0,0]},contacts=new Map()
let owner=null
function cancelTouches(){
 resetStage()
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
 for(const id of ['room','mute','patch','wav','save','help','full'])$(id).classList.add('extra')
 if(!document.fullscreenEnabled)$('full').hidden=true
 $('more').onclick=()=>$('more').setAttribute('aria-expanded',nav.classList.toggle('expanded'))
 nav.addEventListener('click',e=>{if(e.target.id!=='more'){nav.classList.remove('expanded');$('more').setAttribute('aria-expanded','false')}})
 document.querySelector('#guide p').textContent='Move with the left stick and look with the right. Hold several Giant keys for chords or slide across the keys. Aim the center dot and hold Grip to pick up objects. Hold either curved arrow to turn a knob. Tap Keys for an eight-note keyboard. Hold several notes to play chords.'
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
// Keep each pointer on the same hand until it lifts, even if fingers cross.
let other=null,x2=0,y2=0,tap2=false,was2=false
const giantFingers=new Map()
function giantKey(e){
 const r=canvas.getBoundingClientRect()
 return Module._webTouchKey(2*(e.clientX-r.left)/r.width-1,1-2*(e.clientY-r.top)/r.height,r.width/r.height)
}
function updateGiant(){
 let mask=0
 for(const k of giantFingers.values())if(k>=0)mask|=1<<k
 Module._webTouchKeys(mask)
}
function resetStage(){
 if(giantFingers.size){giantFingers.clear();updateGiant()}
 owner=other=null
 down=right=lastClick=tap2=was2=false
 pending=dx=dy=0
}
function coords(e){
 const r=canvas.getBoundingClientRect()
 const x=(e.clientX-r.left)*2/r.width-1,y=1-(e.clientY-r.top)*2/r.height
 if(other===e.pointerId){x2=x;y2=y}else{ux=x;uy=y}
}
canvas.oncontextmenu=e=>e.preventDefault()
canvas.onpointerdown=e=>{
 if(!ready)return
 if(e.pointerType==='touch'&&!(pending&2)&&!key('f')){
  const k=giantKey(e)
  if(k>=0){
   e.preventDefault();canvas.setPointerCapture(e.pointerId)
   giantFingers.set(e.pointerId,k);updateGiant();return
  }
 }
 if(owner===null){
  owner=e.pointerId
  if(e.button===2)right=true
  else{down=true;pending|=1}
 }else if(other===null&&e.pointerId!==owner&&e.pointerType!=='mouse'){
  other=e.pointerId;tap2=true
 }else return
 e.preventDefault();canvas.setPointerCapture(e.pointerId);coords(e)
}
canvas.onpointermove=e=>{
 if(giantFingers.has(e.pointerId)){
  const k=giantKey(e)
  if(k!==giantFingers.get(e.pointerId)){giantFingers.set(e.pointerId,k);updateGiant()}
  return
 }
 if(e.pointerId===other){coords(e);return}
 if(e.pointerId!==owner&&!(owner===null&&e.pointerType==='mouse'))return
 coords(e)
 if(right){dx+=e.movementX*.003;dy+=e.movementY*.003}
}
canvas.onpointerup=canvas.onpointercancel=canvas.onlostpointercapture=e=>{
 if(giantFingers.delete(e.pointerId)){updateGiant();return}
 if(e.pointerId===owner){owner=null;down=right=false;if(e.type!=='pointerup')pending&=~1}
 if(e.pointerId===other){other=null;if(e.type!=='pointerup')tap2=false}
}
document.addEventListener('visibilitychange',()=>{if(document.hidden)resetStage()})
onkeydown=e=>{
 if(!ready||e.repeat||$('jamPanel').open||$('sampler').open||$('guide').open||e.altKey||e.ctrlKey||e.metaKey)return
 const k=e.key.toLowerCase();keys.add(k)
 if(k==='m')pending|=4;if(k==='r')pending|=8
 if(/^[0-6]$/.test(k)){$('place').value=Number(k)-1;jump()}
 const i=notes.indexOf(k);if(i>=0&&k!==' '){Module._note(i+7,1);held.add(k)}
 if(k===' ')e.preventDefault()
}
onkeyup=e=>{let k=e.key.toLowerCase();keys.delete(k);if(held.delete(k))Module._note(notes.indexOf(k)+7,0)}
onblur=()=>{resetStage();cancelTouches();for(const k of held)Module._note(notes.indexOf(k)+7,0);held.clear();if(ready)Module._releaseNotes();keys.clear();down=right=false;pending=0}
function frame(t){
 const ratio=Math.min(1,1440/innerWidth),w=Math.round(innerWidth*ratio),h=Math.round(innerHeight*ratio)
 if(canvas.width!==w||canvas.height!==h){canvas.width=w;canvas.height=h}
 const dt=Math.min(.05,(t-prev)/1000);prev=t
 const pad=document.querySelector('dialog[open]')?null:navigator.getGamepads?.().find(x=>x?.mapping==='standard'),btn=i=>pad?.buttons[i]?.pressed,ax=i=>Math.abs(pad?.axes[i])>.18?pad.axes[i]:0
 const click=down||pending&1||lastClick,second=other!==null||tap2?1:was2?2:0
 const turn=pressing('rightTurn')-pressing('leftTurn')
 let bits=pending|(turn||btn(4)||btn(5)||btn(6)||key('q')||key('e')||pressing('grip')?2:0)|(pressing('toss')?16:0)|(down||key(' ')||btn(0)||btn(7)?1:0)|(key('f')||btn(1)?2:0)|(btn(9)?4:0)|(btn(2)?8:0)|(key('t')||btn(3)?16:0)
 canvas.dataset.fm=Module._drawWeb(w,h,dt,dx+dt*(axis.look[0]+ax(2)+key('arrowright')-key('arrowleft'))*2,dy+dt*(axis.look[1]+ax(3)+key('arrowdown')-key('arrowup'))*2,key('d')-key('a')+ax(0)+axis.walk[0],key('w')-key('s')-ax(1)-axis.walk[1],click?ux:0,click?uy:0,bits,turn+key('e')-key('q')+Number(!!btn(5))-Number(!!btn(4)),x2,y2,second)
 was2=second===1;tap2=false;lastClick=!!(down||pending&1);pending=dx=dy=0;requestAnimationFrame(frame)
}
go.onclick=async()=>{
 go.disabled=true;go.textContent='Starting audio…'
 ctx=new AudioContext({sampleRate:32000,latencyHint:'interactive'});await ctx.resume();await ctx.audioWorklet.addModule('sound.js')
 const offset=Module._launch();if(!offset)throw Error('Unable to start WebGL 2 or audio.')
 device=new AudioWorkletNode(ctx,'stereo',{numberOfInputs:0,outputChannelCount:[2],processorOptions:{buffer:Module.HEAPU8.buffer,offset}})
 device.onprocessorerror=()=>fail('Audio worklet stopped');device.connect(ctx.destination)
 ready=true;$('rooms').disabled=$('patch').disabled=$('wav').disabled=false;$('hands').hidden=!touch;$('cover').hidden=true;requestAnimationFrame(frame);setTimeout(()=>{if(!contacts.size&&owner===null&&other===null&&!giantFingers.size)jump()},300)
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

const pw=(k,v=0)=>Module._pwWeb(k,v)
function pwText(k){
 const p=Module._pwLabel(k),a=Module.HEAPU8
 return new TextDecoder().decode(a.slice(p,a.indexOf(0,p)))
}
function pwButton(host,id,text,action){
 const el=document.createElement('button')
 el.textContent=text;el.id=id;$(host).append(el)
 if(action)el.onclick=()=>{action();pwRefresh()}
 return el
}
const pwKeys=['Sample','Seq','Pad FX','Knob FX','Shift','Bank','Erase','Repeat','Chop','Mute','Loop','16 Lvl','Select','Tap','−','+','Smp Rec','Seq Rec','Stop','Play','Trim','Tune','Files']
pwKeys.forEach((s,i)=>pwButton('pwkeys','pk'+i,s,()=>pw(34,i)))
for(let i of [12,13,14,15,8,9,10,11,4,5,6,7,0,1,2,3]){
 const pad=pwButton('pads','pp'+i,String(i+1).padStart(2,'0'))
 let voice=-1,padOwner=null
 pad.onpointerdown=e=>{
  if(padOwner!==null)return
  padOwner=e.pointerId
  pad.setPointerCapture(e.pointerId)
  voice=(!pw(23)&&!pw(15)&&pw(6)<=1)?(pw(6)===1?pw(0):pw(9)*16+i):-1
  pw(32,i);pwRefresh()
 }
 pad.onpointerup=pad.onpointercancel=pad.onlostpointercapture=e=>{if(e.pointerId!==padOwner)return;padOwner=null;if(voice>=0)pw(33,voice);voice=-1}
 pad.onclick=e=>{if(!e.detail){pw(32,i);pwRefresh()}}
}
for(let i=0;i<3;i++){
 const label=document.createElement('label')
 label.innerHTML='<span id="pl'+i+'"></span><input type="range" id="pr'+i+'" min="0" max="1000">'
 $('knobs').append(label);$('pr'+i).oninput=e=>{pw(i+37,+e.target.value);pwRefresh()}
}
$('patch').onclick=()=>{
 cancelTouches();$('sampler').showModal()
 if(!$('pwpage').length){
  $('pwpage').add(new Option('Pad controls',-1))
  for(let i=0;i<19;i++)$('pwpage').add(new Option(pwText(10+i),i))
 }
 pwRefresh()
}
$('pwclose').onclick=()=>$('sampler').close()
$('pwpage').onchange=e=>{let page=+e.target.value;if(pw(23))pw(34,22);if(page>=0)pw(35,page);else if(pw(2)>=0)pw(34,29);pwRefresh()}
$('pwload').onclick=()=>pw(34,12)
$('wavlist').onchange=e=>pw(40,+e.target.value)
$('pwdownload').onclick=()=>{
 const name=pwText(100+pw(1))
 if(!name||name.includes('/')||name.includes('\\'))return
 const data=Module.FS.readFile('/save/Pulse/'+name)
 const url=URL.createObjectURL(new Blob([data],{type:'audio/wav'}))
 const link=document.createElement('a');link.href=url;link.download=name;link.click()
 setTimeout(()=>URL.revokeObjectURL(url),30000)
}
$('pwsave').onclick=()=>{$('save').click();$('pwsave').textContent='Saving…';setTimeout(()=>$('pwsave').textContent=$('save').textContent,900)}
$('pwimport').onclick=()=>{$('sampler').close();$('wav').click()}
function pwRefresh(){
 if(!$('sampler').open)return
 const pad=pw(0),file=pw(23),mode=pw(6),page=pw(2)
 $('pwpage').value=page
 $('pwfiles').hidden=!file;$('knobs').hidden=!!file
 $('sig').textContent=String.fromCharCode(65+pw(9))+String(pad%16+1).padStart(2,'0')+'  ·  '+pw(13)+' BPM  ·  '+pwText(1)+'  ·  '+(pw(5)?'LOOP':'ONE SHOT')+'  ·  '+(pw(14)?'Exporting mix':page===8?'Song '+pw(24)+' / Seq '+(1+pw(26)):pwText(0))
 if(file){
  const list=$('wavlist')
  if(list.length!==pw(12)){list.length=0;for(let i=0;i<pw(12);i++)list.add(new Option(pwText(i+100),i))}
  list.value=pw(1);$('pwdownload').disabled=$('pwload').disabled=!list.length||pw(11)>=0
 }
 for(let j=0;j<3;j++){
  $('pl'+j).textContent=pwText(3+j)
  if(document.activeElement!==$('pr'+j))$('pr'+j).value=pw(36,j)
 }
 for(let i=0;i<16;i++){
  const cl=$('pp'+i).classList
  cl.toggle('filled',!!pw(30,i));cl.toggle('hit',mode===2?pw(7)===pw(19)*16+i:!!pw(31,i))
  cl.toggle('selected',mode===5?pw(28)===i+1:mode===2?false:pad%16===i)
 }
 const active=[-1,mode===2?1:-1,mode===5?2:-1,mode===3?9:-1,mode===1?11:-1,mode===4?6:-1,pw(5)?10:-1,pw(8)?4:-1,pw(10)?19:-1,pw(15)?12:-1,pw(16)?17:-1,pw(17)?16:-1,pw(21)?7:-1,file?22:-1]
 pwKeys.forEach((s,i)=>$('pk'+i).classList.toggle('on',active.includes(i)))
}
setInterval(pwRefresh,100)

