const lobby=(()=>{
 const topic='aveycole/giantfm1/rooms/v1', seats=new Map(),cards=[]
 const info=$('counts'),token=crypto.getRandomValues(new Uint32Array(2)).join('-')
 let online=false,here='',last=0,client,warmup
 function paint(){
  const now=Date.now()
  for(const [id,v] of seats)if(now-v.time>22000)seats.delete(id)
  for(const {b,n,entry} of cards){
   let count=0
   for(let i=0;i<4;i++)if(seats.has(n+'-'+i))count++
   const active=here.split('-')[0]===String(n)
   b.lastChild.textContent=active?'Joined':online?(count===4?'Full · 4/4':count+' / 4'):'— / 4'
   b.disabled=(entry&&go.disabled)||active||(online&&count===4)
   b.classList.toggle('occupied',online&&count>0)
  }
 }
 function send(s){if(client?.connected)client.publish(topic,s,{qos:0,retain:false})}
 function announce(){
  if(!here)return
  last=Date.now();seats.set(here,{time:last,token});send(here+' '+token+' +');paint()
 }
 function set(id){
  if(here){seats.delete(here);send(here+' '+token+' -')}
  here=id;announce();paint()
 }
 function card(b,n,entry){
  b.innerHTML='<strong>Room '+n+'</strong><span></span>';cards.push({b,n,entry});paint()
 }
 function offline(){
  clearTimeout(warmup);online=false;info.textContent='Counts unavailable · You can still join';paint()
 }
 function start(){
  if(!crossOriginIsolated)return
  if(!window.mqtt)return offline()
  client=mqtt.connect('wss://broker.emqx.io:8084/mqtt',{clientId:'gfm'+token,clean:true,connectTimeout:8000,reconnectPeriod:5000,queueQoSZero:false})
  client.on('error',offline);client.on('close',offline)
  client.on('connect',()=>client.subscribe(topic,(err,grants)=>{
   if(err||grants?.[0]?.qos===128)return offline()
   info.textContent='Checking seats…';send('?');announce()
   clearTimeout(warmup);warmup=setTimeout(()=>{online=true;info.textContent='Live seats · 4 per room';paint()},1800)
  }))
  client.on('message',(t,raw,pkt)=>{
   if(t!==topic||raw.length>48||pkt.retain)return
   const s=raw.toString()
   if(s==='?'){if(here&&Date.now()-last>400)announce();return}
   const m=/^((?:[1-9]|10)-[0-3]) ([0-9]{1,10}-[0-9]{1,10}) ([+-])$/.exec(s)
   if(!m||m[1]===here)return
   if(m[3]==='+')seats.set(m[1],{time:Date.now(),token:m[2]})
   else if(seats.get(m[1])?.token===m[2])seats.delete(m[1])
   paint()
  })
  setInterval(()=>{if(here&&Date.now()-last>5500)announce();else paint()},1000)
 }
 new MutationObserver(paint).observe(go,{attributes:true,attributeFilter:['disabled']})
 start()
 return {card,set}
})()
