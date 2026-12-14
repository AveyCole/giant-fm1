(()=>{
 const panel=$('jamPanel'),status=$('jamStatus'),btn=$('rooms')
 let peer,bus,tick,seat=-1,prefix='',epoch=0
 const members=new Map()
 const ids=i=>prefix+i
 function update(){
  if(seat>=0)status.textContent='Room '+prefix.split('-').at(-2)+' · '+(1+[...members.values()].filter(x=>x.c.open).length)+' / 4 players'
 }
 function drop(i,m){
  if(members.get(i)!==m)return
  members.delete(i)
  if(m.audio){m.audio.pause();m.audio.srcObject=null}
  m.src?.disconnect();m.gain?.disconnect();m.call?.close();m.c.close()
  new Float32Array(Module.HEAPU8.buffer,Module._jamWeb(4),22)[0]=-1
  Module._jamWeb(i);update()
 }
 function leave(message='Solo'){
  lobby.set('');epoch++;clearInterval(tick);seat=-1
  for(const [i,m] of members)drop(i,m)
  peer?.destroy();peer=null
  if(bus){device.disconnect(bus);bus.stream.getTracks().forEach(t=>t.stop());bus=null}
  status.textContent=message;btn.textContent='Rooms'
 }
 function audio(m,call){
  m.call=call
  call.on('stream',stream=>{
   if(m.src||m.call!==call||!m.c.open||!stream.getAudioTracks().length)return
   m.audio=new Audio();m.audio.muted=true;m.audio.srcObject=stream;m.audio.play().catch(()=>{})
   m.src=ctx.createMediaStreamSource(stream);m.gain=ctx.createGain()
   m.gain.gain.value=+$('jamLevel').value
   m.src.connect(m.gain).connect(ctx.destination)
  })
  call.on('close',()=>drop(m.i,m));call.on('error',()=>drop(m.i,m))
 }
 function connect(c,i){
  if(i<0||i>3||i===seat||c.peer!==ids(i)||members.has(i)||c.serialization!=='json'){c.close();return}
  const m={i,c,last:Date.now()};members.set(i,m)
  c.on('open',()=>{
   if(members.get(i)!==m)return c.close()
   update()
   if(i<seat)audio(m,peer.call(c.peer,bus.stream))
  })
  c.on('data',p=>{
   if(members.get(i)!==m||!Array.isArray(p)||p.length!==22||!p.every(Number.isFinite)||p[0]<0||p[0]>1048575||p.slice(1).some(x=>Math.abs(x)>100))return
   for(let k=4;k<22;k+=7)if(Math.abs(Math.hypot(...p.slice(k,k+4))-1)>.05)return
   m.last=Date.now()
   new Float32Array(Module.HEAPU8.buffer,Module._jamWeb(4),22).set(p);Module._jamWeb(i)
  })
  c.on('close',()=>drop(i,m));c.on('error',()=>drop(i,m))
 }
 function join(n){
  leave('Connecting…');const run=epoch
  prefix='aveycole-gfm1-v1-'+String(n).padStart(2,'0')+'-'
  function claim(i){
   if(run!==epoch)return
   if(i===4)return leave('Room full. Try another room.')
   const p=peer=new Peer(ids(i),{host:'0.peerjs.com',secure:true,port:443,config:{iceServers:[{urls:'stun:stun.cloudflare.com:3478'}]}})
   const current=()=>run===epoch&&peer===p
   p.on('error',e=>{
    if(!current()||e.type==='peer-unavailable')return
    if(e.type==='unavailable-id'){peer=null;p.destroy();claim(i+1)}
    else leave('Connection failed · '+e.type)
   })
   p.on('disconnected',()=>{if(current())leave('Disconnected. Join again to reconnect.')})
   p.on('open',()=>{
    if(!current())return
    seat=i;lobby.set(n+'-'+i);btn.textContent='Room '+n;bus=ctx.createMediaStreamDestination();device.connect(bus);update()
    let next=0
    tick=setInterval(()=>{
     const now=Date.now()
     if(now>=next){
      next=now+9500
      for(let j=0;j<seat;j++)if(!members.has(j))connect(p.connect(ids(j),{serialization:'json'}),j)
     }
     const pose=Array.from(new Float32Array(Module.HEAPU8.buffer,Module._jamWeb(-1),22))
     for(const [j,m] of members){
      if(now-m.last>15000){drop(j,m);continue}
      if(m.c.open&&m.c.bufferSize<2)m.c.send(pose)
     }
    },80)
   })
   p.on('connection',c=>{
    const j=Number(c.peer.slice(-1))
    if(!current()||seat<0||!(j>seat))return c.close()
    connect(c,j)
   })
   p.on('call',c=>{
    const m=members.get(Number(c.peer.slice(-1)))
    if(!current()||!m||m.c.peer!==c.peer||m.call||m.i<=seat)return c.close()
    audio(m,c);c.answer(bus.stream)
   })
  }
  claim(0)
 }
 $('jamLevel').oninput=e=>{for(const m of members.values())if(m.gain)m.gain.gain.setTargetAtTime(+e.target.value,ctx.currentTime,.015)}
 btn.onclick=()=>panel.showModal()
 $('jamExit').onclick=()=>leave()
 $('jamClose').onclick=()=>panel.close()
 for(let n=1;n<=10;n++){
  for(const entry of [true,false]){
   const b=document.createElement('button');lobby.card(b,n,entry)
   b.onclick=async()=>{
    if(entry){if(go.disabled)return;await go.onclick();panel.showModal()}
    join(n)
   }
   $(entry?'entries':'jamList').append(b)
  }
 }
 addEventListener('pagehide',()=>leave())
})()
